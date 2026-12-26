# Pip's security checks. Read-only: this only looks, it never changes or removes anything.
#   powershell -ExecutionPolicy Bypass -File pip-guard.ps1           check now and print a report
#   powershell -ExecutionPolicy Bypass -File pip-guard.ps1 -Accept   mark today's startup programs and Claude settings as known-good
# The desktop widget runs this every minute and Pip raises his shield when something needs a look.
param([switch]$Accept)

$dir = if ($PSScriptRoot) { $PSScriptRoot } else { Join-Path $HOME '.claude\buddy' }
$baseFile = Join-Path $dir 'guard-baseline.json'
$outFile  = Join-Path $dir 'guard.json'
$issues = New-Object System.Collections.ArrayList
function Add-Issue($level, $say, $detail) { [void]$issues.Add([ordered]@{ level = $level; say = $say; detail = $detail }) }
function Get-Sha($text) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    -join ($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes([string]$text)) | ForEach-Object { $_.ToString('x2') })
}

# ---- 1. Microsoft Defender switched on and up to date ----
try {
    $mp = Get-MpComputerStatus -ErrorAction Stop
    if (-not $mp.AntivirusEnabled) { Add-Issue 'high' 'Defender antivirus is off' 'Microsoft Defender antivirus is turned off. Open Windows Security > Virus & threat protection. (If you use a different antivirus, this is expected.)' }
    elseif (-not $mp.RealTimeProtectionEnabled) { Add-Issue 'high' 'Defender real-time protection is off' 'Real-time protection is off, so new files are not scanned as they arrive. Turn it back on in Windows Security > Virus & threat protection > Manage settings.' }
    if ($mp.AntivirusSignatureAge -gt 7) { Add-Issue 'warn' "virus definitions are $($mp.AntivirusSignatureAge) days old" 'Defender has not updated its virus definitions for over a week. Run Windows Update or click Check for updates in Windows Security.' }
} catch {}   # another antivirus may be in charge; nothing to report

# ---- 2. Threats Defender caught in the last 24 hours ----
# "Mark changes as safe" also counts threats caught so far as seen, so they stop showing.
$threatsSeen = [DateTime]::MinValue
if ($Accept) { $threatsSeen = Get-Date }
elseif (Test-Path -LiteralPath $baseFile) {
    try { $t = (Get-Content -LiteralPath $baseFile -Raw | ConvertFrom-Json).threatsSeen; if ($t) { $threatsSeen = [DateTime]::Parse($t) } } catch {}
}
try {
    $since = (Get-Date).AddHours(-24)
    if ($threatsSeen -gt $since) { $since = $threatsSeen }
    $recent = @(Get-MpThreatDetection -ErrorAction Stop | Where-Object { $_.InitialDetectionTime -gt $since })
    if ($recent.Count) {
        $names = foreach ($d in $recent) { try { (Get-MpThreat -ThreatID $d.ThreatID -ErrorAction Stop).ThreatName } catch { "threat $($d.ThreatID)" } }
        Add-Issue 'high' "Defender caught $($recent.Count) threat(s) today" ("Detected in the last 24 hours: " + (($names | Sort-Object -Unique) -join ', ') + ". See Windows Security > Protection history.")
    }
} catch {}

# ---- 3. Windows Firewall on for every network type ----
try {
    $off = @(Get-NetFirewallProfile -ErrorAction Stop | Where-Object { -not $_.Enabled })
    if ($off.Count) { Add-Issue 'high' "firewall is off ($(($off.Name) -join ', '))" "Windows Firewall is off for: $(($off.Name) -join ', '). Turn it on in Windows Security > Firewall & network protection." }
} catch {}

# ---- 4. Programs set to start with Windows (a common way malware sticks around) ----
function Get-StartupItems {
    $items = @()
    $keys = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run', 'HKCU:\Software\Microsoft\Windows\CurrentVersion\RunOnce',
            'HKLM:\Software\Microsoft\Windows\CurrentVersion\Run', 'HKLM:\Software\Microsoft\Windows\CurrentVersion\RunOnce',
            'HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Run'
    $skip = 'PSPath', 'PSParentPath', 'PSChildName', 'PSDrive', 'PSProvider'
    foreach ($k in $keys) {
        try {
            $p = Get-ItemProperty -Path $k -ErrorAction Stop
            foreach ($prop in $p.PSObject.Properties) { if ($prop.Name -notin $skip) { $items += "$k | $($prop.Name) | $($prop.Value)" } }
        } catch {}
    }
    foreach ($f in [Environment]::GetFolderPath('Startup'), [Environment]::GetFolderPath('CommonStartup')) {
        if ($f -and (Test-Path -LiteralPath $f)) {
            Get-ChildItem -LiteralPath $f -File -ErrorAction SilentlyContinue | Where-Object Name -ne 'desktop.ini' | ForEach-Object { $items += "$f | $($_.Name)" }
        }
    }
    @($items | Sort-Object -Unique)
}

# ---- 5. Claude Code settings that can run commands, plus shell startup files ----
# Only fingerprints are stored, never the values (settings can hold keys or tokens).
function Get-ClaudeFingerprints {
    $fp = [ordered]@{}
    foreach ($f in "$HOME\.claude\settings.json", "$HOME\.claude\settings.local.json") {
        if (-not (Test-Path -LiteralPath $f)) { continue }
        try {
            $j = Get-Content -LiteralPath $f -Raw -ErrorAction Stop | ConvertFrom-Json
            foreach ($key in 'hooks', 'statusLine', 'permissions', 'env', 'apiKeyHelper', 'mcpServers', 'enabledPlugins') {
                if ($null -ne $j.$key) { $fp["$f | $key"] = Get-Sha ($j.$key | ConvertTo-Json -Depth 20 -Compress) }
            }
        } catch { $fp["$f | (could not read)"] = 'unreadable' }
    }
    $docs = [Environment]::GetFolderPath('MyDocuments')
    foreach ($f in "$docs\WindowsPowerShell\profile.ps1", "$docs\WindowsPowerShell\Microsoft.PowerShell_profile.ps1",
                   "$docs\PowerShell\profile.ps1", "$docs\PowerShell\Microsoft.PowerShell_profile.ps1",
                   "$HOME\.bashrc", "$HOME\.bash_profile", "$HOME\.profile", "$HOME\.zshrc") {
        if (Test-Path -LiteralPath $f) { $fp["$f | file"] = (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash }
    }
    $fp
}

# ---- 6. Wi-Fi: open networks, look-alike "evil twin" networks, new saved networks ----
function Get-WifiState {
    $state = @{ ssid = $null; auth = $null; nearby = @(); profiles = @() }
    try {
        foreach ($line in (netsh wlan show interfaces)) {
            if ($line -match '^\s*SSID\s*:\s*(.+)$') { $state.ssid = $Matches[1].Trim() }
            if ($line -match '^\s*Authentication\s*:\s*(.+)$') { $state.auth = $Matches[1].Trim() }
        }
        $cur = $null
        foreach ($line in (netsh wlan show networks mode=bssid)) {
            if ($line -match '^SSID \d+\s*:\s*(.*)$') { $cur = @{ ssid = $Matches[1].Trim(); auth = $null; bssids = @() }; $curB = $null; $state.nearby += $cur }
            elseif ($cur -and $line -match '^\s*Authentication\s*:\s*(.+)$') { $cur.auth = $Matches[1].Trim() }
            elseif ($cur -and $line -match '^\s*BSSID \d+\s*:\s*([0-9a-fA-F:]{17})') { $curB = @{ mac = $Matches[1].ToUpper(); rssi = $null }; $cur.bssids += $curB }
            elseif ($cur -and $curB -and $line -match '^\s*Signal\s*:\s*(\d+)%') { $curB.rssi = [int]$Matches[1] / 2 - 100 }   # Windows gives a percentage; this is its usual dBm
        }
        $state.profiles = @(netsh wlan show profiles | ForEach-Object { if ($_ -match 'All User Profile\s*:\s*(.+)$') { $Matches[1].Trim() } } | Sort-Object -Unique)
    } catch {}
    $state
}
$wifi = Get-WifiState
if ($wifi.ssid -and $wifi.auth -match '^(Open|WEP)') {
    Add-Issue 'high' "open Wi-Fi: $($wifi.ssid)" "You're connected to '$($wifi.ssid)', which uses $($wifi.auth) security, so others nearby may be able to see your traffic. Avoid signing in to anything important, or use your phone's hotspot or a VPN."
}
# A fake copy has no password (or old WEP). WPA2 next to WPA3 is just how many routers work, so that's fine.
$safeTwins = @()   # copies you marked as safe, like your own guest network
try { $safeTwins = @((Get-Content -LiteralPath $baseFile -Raw -ErrorAction Stop | ConvertFrom-Json).safeTwins | Where-Object { $_ }) } catch {}
if ($wifi.ssid -and $wifi.auth -and $wifi.auth -notmatch '^(Open|WEP)') {
    $twins = @(foreach ($net in $wifi.nearby) {
        if ($net.ssid -ne $wifi.ssid -or $net.auth -notmatch '^(Open|WEP)') { continue }
        $macs = @($net.bssids | ForEach-Object { $_.mac }); if (-not $macs.Count) { $macs = @('unknown') }
        foreach ($mac in $macs) { @{ auth = $net.auth; key = "$($net.ssid) | $mac" } }
    })
    if ($Accept) { $safeTwins = @(@($safeTwins) + @($twins | ForEach-Object { $_.key }) | Sort-Object -Unique) }
    $twins = @($twins | Where-Object { $_.key -notin $safeTwins })
    if ($twins.Count) {
        Add-Issue 'high' "possible fake copy of your Wi-Fi" "There's another network nearby called '$($wifi.ssid)' using $($twins[0].auth) security instead of $($wifi.auth). That can be an 'evil twin' trying to trick devices into joining. Don't connect to it; if your devices drop off your Wi-Fi, check which one they rejoin. If it's your own (like a guest network), choose 'Mark changes as safe' in Pip's Guard menu."
    }
}

# ---- 7. Bluetooth: devices paired to this PC ----
function Get-BluetoothDevices {
    @(Get-PnpDevice -Class Bluetooth -ErrorAction SilentlyContinue |
        Where-Object { $_.InstanceId -match '^(BTHENUM|BTHLE)\\DEV_' } |
        ForEach-Object { "$($_.FriendlyName) | $(($_.InstanceId -split '\\')[1])" } | Sort-Object -Unique)
}
$bluetooth = Get-BluetoothDevices

# ---- 8. Gadgets nearby: cameras, plate readers, camera glasses, skimmers, hacker tools, trackers ----
# What each gadget looks like over the air comes from SquachWatch-CYD by skizzophrenic (GPL-3.0),
# turned into pip-gadgets.json by make-guard-gadgets.ps1. Only listens; nothing is sent to the gadgets.
$GADGET_WORDS = @{ FLOCK = 'Flock plate camera'; AXON = 'police body camera'; META = 'camera glasses'; SKIMMER = 'card skimmer'
    RAVEN = 'gunshot microphone'; AIRTAG = 'AirTag'; DRONE = 'drone'; ALPR = 'plate reader'; CAMERA = 'camera'; SAMSUNG_TAG = 'Samsung SmartTag'
    GOOGLE_TAG = 'Find Hub tracker'; TILE = 'Tile tracker'; RING = 'Ring camera'; HACKER = 'hacker gadget'; LISTENER = 'smart speaker'; IBEACON = 'shop beacon' }
$TRACKERS = @('AIRTAG', 'SAMSUNG_TAG', 'GOOGLE_TAG', 'TILE')
$QUIET = @('IBEACON', 'LISTENER', 'LORAWAN', 'MINE')

function Get-BleAdverts {
    try {
        $src = Join-Path $dir 'pip-ble.cs'
        if (-not (Test-Path -LiteralPath $src)) { return @() }
        $hash = (Get-Sha ([IO.File]::ReadAllText($src))).Substring(0, 12)
        $dir = Join-Path $env:LOCALAPPDATA 'PipGuard'; $dll = Join-Path $dir "pip-ble-$hash.dll"
        if (-not (Test-Path -LiteralPath $dll)) {
            New-Item -ItemType Directory -Force $dir | Out-Null
            $fw = [Runtime.InteropServices.RuntimeEnvironment]::GetRuntimeDirectory(); $gac = "$env:windir\Microsoft.NET\assembly\GAC_MSIL"; $wm = "$env:windir\System32\WinMetadata"
            $sr = (Get-ChildItem "$gac\System.Runtime" -Recurse -Filter System.Runtime.dll | Select-Object -First 1).FullName
            $wr = (Get-ChildItem "$gac\System.Runtime.InteropServices.WindowsRuntime" -Recurse -Filter *.dll | Select-Object -First 1).FullName
            & "$fw\csc.exe" /nologo /target:library "/out:$dll" "/r:$wm\Windows.Devices.winmd" "/r:$wm\Windows.Foundation.winmd" "/r:$wm\Windows.Storage.winmd" "/r:$fw\System.Runtime.WindowsRuntime.dll" "/r:$sr" "/r:$wr" $src | Out-Null
            if (-not (Test-Path -LiteralPath $dll)) { return @() }
        }
        if (-not ('PipBle.Listen' -as [type])) { Add-Type -Path $dll }
        @([PipBle.Listen]::Run(5000))
    } catch { @() }
}

# What one Bluetooth advert is, or $null. Mirrors the watch's detect.cpp.
function Test-BleGadget($adv, $sig) {
    $p = $adv.Raw; $n = $p.Length; $hex = ($p | ForEach-Object { $_.ToString('X2') }) -join ''
    if ($hex -match '4C0012(19|02)' -or $hex -match '1EFF4C00' -or $hex -match '4C000719..0055') {
        $away = $hex -match '4C001219'; return @{ type = 'AIRTAG'; what = $(if ($away) { 'away from its owner' } else { 'Find My' }) }
    }
    $i = 0
    while ($i + 1 -lt $n) {
        $l = $p[$i]; if (-not $l -or $i + 1 + $l -gt $n) { break }
        $ty = $p[$i + 1]; $v = $i + 2; $vl = $l - 1
        if ($ty -eq 2 -or $ty -eq 3) {
            for ($k = 0; $k + 1 -lt $vl; $k += 2) { $u = $p[$v + $k] + 256 * $p[$v + $k + 1]; $m = $sig.uuid | Where-Object { $_.id -eq $u } | Select-Object -First 1; if ($m) { return @{ type = $m.type; what = $m.name } } }
        } elseif ($ty -eq 0x16 -and $vl -ge 2) {
            $u = $p[$v] + 256 * $p[$v + 1]
            if ($u -eq 0xFFFA) { return @{ type = 'DRONE'; what = 'Remote ID' } }
            if ($u -eq 0xFEAA -and $vl -ge 3 -and ($p[$v + 2] -eq 0x40 -or $p[$v + 2] -eq 0x41)) { return @{ type = 'GOOGLE_TAG'; what = 'Find Hub' } }
            $m = $sig.uuid | Where-Object { $_.id -eq $u } | Select-Object -First 1; if ($m) { return @{ type = $m.type; what = $m.name } }
        } elseif ($ty -eq 0xFF -and $vl -ge 2) {
            $id = $p[$v] + 256 * $p[$v + 1]
            $m = $sig.mfg | Where-Object { $_.id -eq $id -and $_.type -ne 'AIRTAG' } | Select-Object -First 1   # Apple's code alone is every iPhone
            if ($m) { return @{ type = $m.type; what = $m.name } }
        }
        $i += 1 + $l
    }
    if ($adv.Name) {
        $m = $sig.names | Where-Object { $adv.Name.StartsWith($_.name, 'OrdinalIgnoreCase') } | Select-Object -First 1
        if ($m) { return @{ type = $m.type; what = $adv.Name } }
        if ($adv.Name -match '^\d{10}$' -or $adv.Name -match '^FS-[0-9A-Fa-f]+$') { return @{ type = 'FLOCK'; what = $adv.Name } }
    }
    if ($adv.Public) {
        $pre = ('{0:X12}' -f $adv.Addr).Substring(0, 6) -replace '(..)(..)(..)', '$1:$2:$3'
        $m = $sig.oui | Where-Object { $_.p -eq $pre } | Select-Object -First 1
        if ($m) { return @{ type = $m.type; what = $m.name; conf = $m.conf } }
    }
    $null
}

function Get-Gadgets($wifiState) {
    $sigFile = Join-Path $dir 'pip-gadgets.json'
    if (-not (Test-Path -LiteralPath $sigFile)) { return @() }
    $sig = Get-Content -LiteralPath $sigFile -Raw | ConvertFrom-Json
    $found = @{}
    foreach ($net in $wifiState.nearby) {
        $t = $null; $what = $net.ssid; $conf = 'HIGH'
        if ($net.ssid -eq 'Flock') { $t = 'FLOCK' }
        else { $m = $sig.ssid | Where-Object { $net.ssid -and $net.ssid.StartsWith($_.prefix, 'OrdinalIgnoreCase') } | Select-Object -First 1; if ($m) { $t = $m.type; $what = "$($m.name) ($($net.ssid))" } }
        foreach ($bb in $net.bssids) {
            $b = $bb.mac; $tt = $t; $ww = $what; $cc = $conf
            if (-not $tt) { $m = $sig.oui | Where-Object { $_.p -eq $b.Substring(0, 8) } | Select-Object -First 1; if ($m) { $tt = $m.type; $ww = "$($m.name) Wi-Fi '$($net.ssid)'"; $cc = $m.conf } }
            if ($tt) { $found["wifi $b $tt"] = [ordered]@{ type = $tt; what = $ww; conf = $cc; via = 'Wi-Fi'; key = "$tt | wifi $b"; rssi = $bb.rssi; last = [DateTime]::UtcNow; id = "wifi $b" } }
        }
    }
    foreach ($a in (Get-BleAdverts)) {
        $g = Test-BleGadget $a $sig
        if (-not $g) { continue }
        $conf = if ($g.conf) { $g.conf } else { 'HIGH' }
        # Bluetooth addresses change, so a gadget is known by its kind and name; trackers by kind only
        $key = if ($g.type -in $TRACKERS) { "$($g.type) | ble" } else { "$($g.type) | ble $($g.what)" }
        $found["ble $($a.Addr)"] = [ordered]@{ type = $g.type; what = $g.what; conf = $conf; via = 'Bluetooth'; key = $key; rssi = [int]$a.Rssi; last = $(if ($a.Last.Year -gt 2000) { $a.Last } else { [DateTime]::UtcNow }); id = "ble $($a.Addr)" }
    }
    # one row per device heard (the Gadgets tab lists them all), with why Pip keeps quiet about some
    foreach ($g in $found.Values) {
        $g.quiet = if ($g.type -in $QUIET) { 'not a worry' } elseif ($g.type -in $TRACKERS) { 'tracker' } elseif ($g.conf -eq 'LOW') { 'chip maker only' } else { '' }
    }
    @($found.Values | Sort-Object { if ($null -eq $_.rssi) { -999 } else { -$_.rssi } })
}
$gadgets = Get-Gadgets $wifi

# Pip's short memory of gadgets (last hour), so the Gadgets tab can say when each one last broadcast.
# Kept on this computer only (pip-gadgets-seen.json), never shared or packed.
$seenFile = Join-Path $dir 'pip-gadgets-seen.json'
$seen = @{}
try { (Get-Content -LiteralPath $seenFile -Raw -ErrorAction Stop | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $seen[$_.Name] = $_.Value } } catch {}
$nowUtc = [DateTime]::UtcNow
foreach ($g in $gadgets) {
    $old = $seen[$g.id]
    $first = if ($old -and $old.first) { $old.first } else { $g.last.ToString('o') }
    $seen[$g.id] = [ordered]@{ type = $g.type; what = $g.what; via = $g.via; conf = $g.conf; key = $g.key; quiet = $g.quiet; rssi = $g.rssi; last = $g.last.ToString('o'); first = $first }
}
foreach ($k in @($seen.Keys)) { try { if (($nowUtc - [DateTime]::Parse($seen[$k].last).ToUniversalTime()).TotalMinutes -gt 60) { $seen.Remove($k) } } catch { $seen.Remove($k) } }
try { [IO.File]::WriteAllText($seenFile, ($seen | ConvertTo-Json -Depth 4), (New-Object Text.UTF8Encoding $false)) } catch {}
$heardNow = @{}; foreach ($g in $gadgets) { $heardNow[$g.id] = $true }

$startup = Get-StartupItems
$fingerprints = Get-ClaudeFingerprints

if ($Accept -or -not (Test-Path -LiteralPath $baseFile)) {
    [ordered]@{ saved = (Get-Date).ToString('s'); threatsSeen = $threatsSeen.ToString('s'); startup = $startup; claude = $fingerprints; wifiProfiles = $wifi.profiles; safeTwins = @($safeTwins); bluetooth = $bluetooth; gadgets = @($gadgets | ForEach-Object { $_.key } | Sort-Object -Unique) } | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $baseFile -Encoding UTF8
}
$base = Get-Content -LiteralPath $baseFile -Raw | ConvertFrom-Json
if ($null -eq $base.wifiProfiles -or $null -eq $base.bluetooth) {
    # first run with the wireless checks: today's Wi-Fi networks and Bluetooth devices count as known
    $base | Add-Member -NotePropertyName wifiProfiles -NotePropertyValue $wifi.profiles -Force
    $base | Add-Member -NotePropertyName bluetooth -NotePropertyValue $bluetooth -Force
    $base | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $baseFile -Encoding UTF8
}
if ($null -eq $base.gadgets) {
    # first run with the gadget check: what's around today counts as known (your own cameras, speakers, boards)
    $base | Add-Member -NotePropertyName gadgets -NotePropertyValue @($gadgets | ForEach-Object { $_.key } | Sort-Object -Unique) -Force
    $base | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $baseFile -Encoding UTF8
}
$raised = @{}
foreach ($g in $gadgets) {
    # Trackers rotate their addresses and chip-maker prefixes are shared by every ESP32, so those are only listed
    if ($g.quiet -or $g.key -in @($base.gadgets) -or $raised[$g.key]) { continue }
    $raised[$g.key] = $true
    $word = if ($GADGET_WORDS[$g.type]) { $GADGET_WORDS[$g.type] } else { 'gadget' }
    $level = if ($g.type -in @('SKIMMER', 'HACKER')) { 'high' } else { 'warn' }
    Add-Issue $level "$word nearby" "Pip heard a $word over $($g.via): $($g.what). It's new since you last marked things safe. It may be a neighbour's or something passing by. If it's yours or expected, choose 'Mark changes as safe' in Pip's Guard menu."
}
foreach ($p in $wifi.profiles) {
    if ($p -notin @($base.wifiProfiles)) {
        Add-Issue 'warn' "new saved Wi-Fi: $p" "Windows now has a saved Wi-Fi network called '$p' that it can join automatically. If you didn't add it, remove it in Settings > Network & internet > Wi-Fi > Manage known networks. If it's yours, choose 'Mark changes as safe' in Pip's Guard menu."
    }
}
foreach ($d in $bluetooth) {
    if ($d -notin @($base.bluetooth)) {
        $name = ($d -split ' \| ')[0]
        Add-Issue 'warn' "new Bluetooth device: $name" "A new Bluetooth device, '$name', is paired with this PC. If it isn't yours, remove it in Settings > Bluetooth & devices. If it is, choose 'Mark changes as safe' in Pip's Guard menu."
    }
}

$known = @($base.startup)
foreach ($item in $startup) {
    if ($item -notin $known) {
        $name = ($item -split ' \| ')[1]
        Add-Issue 'high' "new startup program: $name" "Something new was set to run when Windows starts: $item. If you didn't add it, look it up before restarting. If it's yours, choose 'Mark changes as safe' in Pip's menu."
    }
}
foreach ($k in $fingerprints.Keys) {
    $old = $base.claude.$k
    if ($old -ne $fingerprints[$k]) {
        $what = ($k -split ' \| ')[1]; $file = Split-Path ($k -split ' \| ')[0] -Leaf
        $say = if ($what -eq 'file') { "shell startup file changed: $file" } else { "Claude settings changed: $what" }
        Add-Issue 'warn' $say "$k is new or changed since you last marked things safe. Hooks, status lines, MCP servers and shell profiles can run commands, so check the change is one you made. If it is, choose 'Mark changes as safe' in Pip's menu."
    }
}

$sorted = @($issues | Sort-Object { if ($_.level -eq 'high') { 0 } else { 1 } })
$result = [ordered]@{ checked = (Get-Date).ToString('s'); count = $sorted.Count; say = ''; issues = $sorted
    nearby = @($seen.GetEnumerator() | ForEach-Object { $v = $_.Value; [ordered]@{ type = $v.type; label = $(if ($GADGET_WORDS[$v.type]) { $GADGET_WORDS[$v.type] } else { 'gadget' })
        what = $v.what; via = $v.via; conf = $v.conf; rssi = $v.rssi; quiet = $v.quiet; known = [bool]($v.key -in @($base.gadgets)); now = [bool]$heardNow[$_.Key]; last = $v.last; first = $v.first } } |
        Sort-Object @{ Expression = { $_.now }; Descending = $true }, @{ Expression = { if ($null -eq $_.rssi) { -999 } else { $_.rssi } }; Descending = $true }) }
if ($sorted.Count) {
    $result.say = $sorted[0].say
    if ($sorted.Count -gt 1) { $result.say += " (+$($sorted.Count - 1) more)" }
}
$result | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $outFile -Encoding UTF8

if ($Host.Name -eq 'ConsoleHost') {
    if ($Accept) { "Marked current startup programs and Claude settings as known-good." }
    if ($sorted.Count) { foreach ($i in $sorted) { "[$($i.level)] $($i.say)`n    $($i.detail)" } } else { 'All clear: no security issues found.' }
}
