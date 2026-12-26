# Claude Code status line buddy (PowerShell, no Node needed).
# Claude Code pipes session info as JSON on stdin; whatever we print becomes the status line.

$Name = 'Pip'   # rename your buddy here

[Console]::InputEncoding  = [Text.Encoding]::UTF8
[Console]::OutputEncoding = [Text.Encoding]::UTF8

$data = $null
try { $data = [Console]::In.ReadToEnd() | ConvertFrom-Json } catch {}

$e = [char]27
function C($code, $text) { "$e[${code}m$text$e[0m" }

# --- session info (every field optional) ---
$model  = if ($data.model.display_name) { $data.model.display_name } else { 'Claude' }
$dir    = if ($data.workspace.current_dir) { Split-Path $data.workspace.current_dir -Leaf } else { '' }
$added  = [int]($data.cost.total_lines_added)
$removed= [int]($data.cost.total_lines_removed)
$cost   = [double]($data.cost.total_cost_usd)

# --- how did the most recent tool call go? (read the end of the session transcript) ---
# raining = it failed; rainbow = it was a test run and it passed
$TestCommand = '(npm|pnpm|yarn|bun)\s+(run\s+)?test|npx\s+(jest|vitest|playwright)|\b(jest|vitest|pytest|rspec|phpunit|mocha)\b|python\s+-m\s+(pytest|unittest)|\b(go|cargo|dotnet|mvn|gradle|gradlew)\s+test|Invoke-Pester|\bmake\s+test'
# downloads piped into an interpreter, encoded PowerShell, and Windows tools often abused to fetch code
$RiskyCommand = '(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(bash|sh|zsh|dash|iex|Invoke-Expression|powershell|pwsh)\b|(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(node|python3?|perl|ruby)(\s+-[uBsSI]+)*\s*($|[|;&)"\''\\\r\n]|-(\s|$|["\''\\]))|(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(node|python3?|perl|ruby)\s[^|\r\n]*\b(exec|eval)\b|\b(bash|sh|zsh|dash|eval|source)\s+(-\w+\s+)*[\\"\'']*(\$\(|`|<\()\s*(curl|wget)\b|(^|[\s;&"\\])\.\s+<\(\s*(curl|wget)\b|\b(iex|Invoke-Expression)\b[^|;\r\n]*(\b(iwr|irm|curl|wget|Invoke-WebRequest|Invoke-RestMethod)\b|Net\.WebClient)|\[scriptblock\]::Create\([^|;\r\n]*\b(iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b|\b(powershell|pwsh)(\.exe)?\b[^|;\r\n]*\s-e[a-z]*\s+[\\"\'']*[A-Za-z0-9+/=]{40,}|certutil(\.exe)?\s+[^\r\n]*-urlcache|bitsadmin(\.exe)?\s+[^\r\n]*/transfer|mshta(\.exe)?\s+[\\"\'']*https?:'
$risky = $false
$raining = $false
$rainbow = $false
$transcript = $data.transcript_path
if ($transcript -and (Test-Path -LiteralPath $transcript)) {
    try {
        $tail = @(Get-Content -LiteralPath $transcript -Tail 40 -Encoding UTF8 -ErrorAction Stop)
        for ($i = $tail.Count - 1; $i -ge 0; $i--) {
            $line = $tail[$i]
            if ($line -match '"type"\s*:\s*"tool_result"') {
                $raining = $line -match '"is_error"\s*:\s*true'
                if (-not $raining -and $line -match '"tool_use_id"\s*:\s*"([^"]+)"') {
                    $id = $Matches[1]
                    # find the tool call that produced this result and check its command
                    for ($j = $i; $j -ge 0; $j--) {
                        if ($tail[$j].Contains("""$id""") -and $tail[$j] -match '"type"\s*:\s*"tool_use"') {
                            foreach ($block in ($tail[$j] | ConvertFrom-Json).message.content) {
                                if ($block.id -eq $id -and $block.input.command -match $TestCommand) { $rainbow = $true }
                            }
                            break
                        }
                    }
                }
                break
            }
        }
        # did Claude just run a risky command, like a download piped straight into a shell?
        for ($i = $tail.Count - 1; $i -ge 0; $i--) {
            if ($tail[$i] -match '"type"\s*:\s*"tool_use"') { $risky = $tail[$i] -match '"name"\s*:\s*"(Bash|PowerShell)"' -and $tail[$i] -match $RiskyCommand; break }
        }
    } catch {}
}

# --- security: Pip's guard checks (written by pip-guard.ps1, which the desktop widget runs) ---
$guardSay = ''
$guardOn = $true   # switched in Pip's Guard menu, saved in pip-settings.json
try { if ((Get-Content -LiteralPath (Join-Path $PSScriptRoot 'pip-settings.json') -Raw -ErrorAction Stop | ConvertFrom-Json).guard -eq $false) { $guardOn = $false } } catch {}
if (-not $guardOn) { }
elseif ($risky) { $guardSay = 'risky command: download run as code' }
else {
    try {
        $gj = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'guard.json') -Raw -ErrorAction Stop | ConvertFrom-Json
        if ($gj.count -gt 0 -and ((Get-Date) - [datetime]$gj.checked).TotalMinutes -lt 15) { $guardSay = [string]$gj.say }
    } catch {}
}

# --- wireless traffic rate (Wi-Fi, plus Bluetooth network adapters if any) ---
$StormMBps = 2   # lightning above this many megabytes per second
$storm = $false
$mbps = 0
try {
    $bytes = [double]0
    foreach ($nic in [System.Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces()) {
        if ($nic.OperationalStatus -ne 'Up') { continue }
        if ($nic.NetworkInterfaceType -eq 'Wireless80211' -or $nic.Description -match 'Bluetooth') {
            $st = $nic.GetIPStatistics()
            $bytes += $st.BytesReceived + $st.BytesSent
        }
    }
    $stateFile = Join-Path $PSScriptRoot 'net-state.txt'
    $now = [DateTime]::UtcNow.Ticks
    if (Test-Path -LiteralPath $stateFile) {
        $prev = (Get-Content -LiteralPath $stateFile -Raw).Trim() -split ' '
        $secs = ($now - [double]$prev[0]) / 1e7
        $diff = $bytes - [double]$prev[1]
        if ($secs -gt 0.5 -and $secs -lt 120 -and $diff -ge 0) {
            $mbps = $diff / $secs / 1MB
            $storm = $mbps -ge $StormMBps
        }
    }
    Set-Content -LiteralPath $stateFile -Value "$now $bytes" -Encoding ASCII
} catch {}

# --- mood ---
$hour = (Get-Date).Hour
$tick = [int]((Get-Date).Second / 4)

# Pip is a little cloud: puffy .oO( )Oo. edges around the face
$faceColor = '97'
if ($guardSay) {
    $shield = @('[!]', '[ ]')   # shield blinks each refresh
    $face = $shield[$tick % 2] + '.oO(>w<)Oo.'
    $say = "grrr! $guardSay"
    $faceColor = '91'
}
elseif ($rainbow) {
    $face = '.oO(^v^)Oo.~=~=~=~'
    $say = 'tests passed, rainbow time!'
    $faceColor = 'rainbow'
}
elseif ($storm) {
    $bolt = @('-/\/\>', '=\/\/>')   # zap flickers each refresh
    $face = '.oO(>o<)Oo.' + $bolt[$tick % 2]
    $say = ('zap! {0:N1} MB/s of wireless traffic' -f $mbps)
    $faceColor = '93'
}
elseif ($raining) {
    $rain = @(",',',", "',',',")   # drizzle that shifts each refresh
    $face = '.oO(;_;)Oo. ' + $rain[$tick % 2]
    $say = 'uh oh, raining errors'
    $faceColor = '94'
}
elseif ($hour -ge 0 -and $hour -lt 6)   { $face = '.oO(-.-)Oo. zZ';  $say = 'drifting off...' }
elseif ($added + $removed -ge 200)  { $face = '.oO(^o^)Oo.~*';  $say = 'stormy! big changes!' }
elseif ($added + $removed -gt 0)    { $face = '.oO(^-^)Oo.';    $say = 'sunny, nice work' }
else {
    $idle = @(
        @('.oO(o.o)Oo.',   'hi! just floating'),
        @('.oO(o.o)Oo.?',  'what are we making?'),
        @('.oO(-.o)Oo.',   '*wink*'),
        @('~.oO(o.o)Oo.',  'drifting by'),
        @('.oO(-.-)Oo.',   '*blink*')
    )
    $pick = $idle[$tick % $idle.Count]
    $face = $pick[0]; $say = $pick[1]
}

# holiday greeting on festive days (from pip-festive.json), when nothing more urgent is going on
try {
    . (Join-Path $PSScriptRoot 'pip-festive.ps1')
    $fest = Get-PipFestive
    if ($fest -and -not ($guardSay -or $rainbow -or $storm -or $raining)) { $say = [string]$fest.say; $face = '*' + $face + '*' }
} catch {}

# mood name shared with Pip's watch and desktop widget
$mood = if ($guardSay) { 'guard' } elseif ($rainbow) { 'rainbow' } elseif ($storm) { 'storm' } elseif ($raining) { 'rain' }
        elseif ($hour -ge 0 -and $hour -lt 6) { 'sleepy' } elseif ($added + $removed -ge 200) { 'big' }
        elseif ($added + $removed -gt 0) { 'sunny' } else { 'idle' }

# --- render ---
$parts = @()
if ($faceColor -eq 'rainbow') {
    # red, yellow, green, cyan, blue, magenta; the colors slide along each refresh
    $hues = @('91', '93', '92', '96', '94', '95')
    $shown = ''
    for ($k = 0; $k -lt $face.Length; $k++) { $shown += "$e[$($hues[($k + $tick) % $hues.Count])m$($face[$k])" }
    $shown += "$e[0m"
} else {
    $shown = C $faceColor $face
}
$parts += $shown + ' ' + (C '1;96' $Name) + (C '2' ": $say")
$parts += C '36' $model
if ($dir) { $parts += C '33' $dir }
if ($added -or $removed) { $parts += (C '32' "+$added") + ' ' + (C '31' "-$removed") }
if ($cost -gt 0) { $parts += C '2' ('${0:N2}' -f $cost) }

Write-Output ($parts -join (C '2' '  |  '))

# --- tell Pip's watch and desktop widget (UDP "mood|saying", fire and forget) ---
$PipPort = 4210
$WatchIp = ''   # leave empty to broadcast on your Wi-Fi network, or set the watch's IP, e.g. '192.168.1.42'
try {
    $targets = @('127.0.0.1')   # desktop widget on this PC
    if ($WatchIp) { $targets += $WatchIp }
    else {
        foreach ($nic in [System.Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces()) {
            if ($nic.OperationalStatus -ne 'Up' -or $nic.NetworkInterfaceType -ne 'Wireless80211') { continue }
            foreach ($ua in $nic.GetIPProperties().UnicastAddresses) {
                if ($ua.Address.AddressFamily -ne 'InterNetwork' -or -not $ua.IPv4Mask) { continue }
                $ip = $ua.Address.GetAddressBytes(); $mask = $ua.IPv4Mask.GetAddressBytes()
                $targets += (0..3 | ForEach-Object { $ip[$_] -bor (255 -bxor $mask[$_]) }) -join '.'
            }
        }
    }
    $msg = [Text.Encoding]::UTF8.GetBytes("$mood|$say")
    $udp = New-Object System.Net.Sockets.UdpClient
    $udp.EnableBroadcast = $true
    foreach ($t in $targets) { [void]$udp.Send($msg, $msg.Length, $t, $PipPort) }
    $udp.Close()
} catch {}
