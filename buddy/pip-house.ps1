# Gadgets around the house: joins what this PC heard with what the boards that share with Pip heard (the
# thermostat and the watering timer, over GET /pip-gadgets, see PIP-LINK.md) into one list for the Home hub
# and the watch. It only reads. Addresses stay on this PC: the joined list has none.
# the same words as pip-guard.ps1
$GADGET_WORDS = @{ FLOCK = 'Flock plate camera'; AXON = 'police body camera'; META = 'camera glasses'; SKIMMER = 'card skimmer'
    RAVEN = 'gunshot microphone'; AIRTAG = 'AirTag'; DRONE = 'drone'; ALPR = 'plate reader'; CAMERA = 'camera'; SAMSUNG_TAG = 'Samsung SmartTag'
    GOOGLE_TAG = 'Find Hub tracker'; TILE = 'Tile tracker'; RING = 'Ring camera'; HACKER = 'hacker gadget'; LISTENER = 'smart speaker'; IBEACON = 'shop beacon'
    DEAUTH = 'Wi-Fi kicker'; EVILTWIN = 'fake Wi-Fi' }
$TRACKERS = @('AIRTAG', 'SAMSUNG_TAG', 'GOOGLE_TAG', 'TILE')
$QUIET = @('IBEACON', 'LISTENER', 'LORAWAN', 'MINE')

function ConvertTo-PlainText($t, [int]$most = 60) {
    $t = ([string]$t -replace '[^\x20-\x7E]+', ' ').Trim()
    if ($t.Length -gt $most) { $t.Substring(0, $most) } else { $t }
}
function ConvertTo-Utc($t) { if ($t -is [DateTime]) { $t.ToUniversalTime() } else { [DateTime]::Parse([string]$t, [Globalization.CultureInfo]::InvariantCulture).ToUniversalTime() } }

# A board's answer -> tidy rows. Everything in it is checked: it came over the network.
function Read-BoardGadgets($answer, [DateTime]$nowUtc) {
    $n = 0
    foreach ($g in @($answer.gadgets)) {
        if (++$n -gt 40) { break }
        if ([string]$g.mac -cnotmatch '^([0-9A-F]{2}:){5}[0-9A-F]{2}$' -or -not $GADGET_WORDS.ContainsKey([string]$g.type)) { continue }
        $rssi = 0; $age = 0; $first = 0
        if (-not ([int]::TryParse([string]$g.rssi, [ref]$rssi) -and [int]::TryParse([string]$g.age, [ref]$age) -and [int]::TryParse([string]$g.first, [ref]$first))) { continue }
        if ($rssi -lt -127 -or $rssi -gt 20 -or $age -lt 0 -or $age -gt 3600 -or $first -lt $age) { continue }
        @{ mac = [string]$g.mac; type = [string]$g.type; what = (ConvertTo-PlainText $g.what); low = ($g.conf -eq 'LOW'); ble = ($g.ble -eq $true)
           rssi = $rssi; last = $nowUtc.AddSeconds(-$age); first = $nowUtc.AddSeconds(-$first) }
    }
}
# This PC's own hour of gadgets (pip-gadgets-seen.json) -> the same rows.
function Read-PcGadgets($seen) {
    if (-not $seen) { return }
    foreach ($p in $seen.PSObject.Properties) {
        $v = $p.Value
        $mac = if ($p.Name -match '^ble (\d{1,15})$') { ('{0:X12}' -f [long]$Matches[1]) -replace '(..)(?!$)', '$1:' } elseif ($p.Name -match '^wifi ([0-9A-F:]{17})$') { $Matches[1] } else { continue }
        if ($v.type -in $QUIET -or $null -eq $v.rssi) { continue }
        try { @{ mac = $mac; type = [string]$v.type; what = (ConvertTo-PlainText $v.what); low = ($v.conf -eq 'LOW'); ble = ($v.via -eq 'Bluetooth'); rssi = [int]$v.rssi; last = (ConvertTo-Utc $v.last); first = (ConvertTo-Utc $v.first) } } catch {}
    }
}
# $sources: @( @{ name; rows } ). One entry per device, with how strongly each place hears it, strongest first.
function Join-HouseGadgets($sources, $knownKeys, [DateTime]$nowUtc) {
    $all = @{}
    foreach ($s in $sources) {
        foreach ($r in @($s.rows)) {
            if (-not $r -or ($nowUtc - $r.last).TotalMinutes -gt 60) { continue }
            $id = "$($r.type) $($r.mac)"
            if (-not $all[$id]) { $all[$id] = @{ r = $r; first = $r.first; last = $r.last; heard = @{} } }
            $d = $all[$id]
            if ($r.first -lt $d.first) { $d.first = $r.first }
            if ($r.last -gt $d.last) { $d.last = $r.last }
            $d.heard[$s.name] = @{ rssi = $r.rssi; last = $r.last }
        }
    }
    $list = foreach ($d in $all.Values) {
        $r = $d.r; $via = if ($r.ble) { 'Bluetooth' } else { 'Wi-Fi' }
        $key = if (-not $r.ble) { "$($r.type) | wifi $($r.mac)" } elseif ($r.type -in $TRACKERS) { "$($r.type) | ble" } else { "$($r.type) | ble $($r.what)" }
        # compare places by what they heard at about the same time as the newest report
        $by = @($d.heard.GetEnumerator() | Where-Object { ($d.last - $_.Value.last).TotalMinutes -le 5 } | Sort-Object { -$_.Value.rssi } | ForEach-Object { [ordered]@{ name = $_.Key; rssi = $_.Value.rssi } })
        [ordered]@{ type = $r.type; label = $GADGET_WORDS[$r.type]; what = $r.what; via = $via; rssi = $by[0].rssi; near = $by[0].name; by = $by
            quiet = $(if ($r.type -in $TRACKERS) { 'tracker' } elseif ($r.low) { 'chip maker only' } else { '' })
            known = ($key -in $knownKeys); now = (($nowUtc - $d.last).TotalMinutes -lt 5); last = $d.last.ToString('o'); first = $d.first.ToString('o') }
    }
    $sorted = @($list | Sort-Object @{ Expression = { $_.now }; Descending = $true }, @{ Expression = { $_.rssi }; Descending = $true })
    if ($sorted.Count -gt 60) { $sorted[0..59] } else { $sorted }
}
# Writes pip-house.json. $boards: name -> @{ status; rows }. Each board remembers its own last hour, so nothing is kept here.
function Save-HouseGadgets($dir, $boards) {
    $now = [DateTime]::UtcNow; $seen = $null; $known = @(); $pcAt = $null
    try { $seen = [IO.File]::ReadAllText((Join-Path $dir 'pip-gadgets-seen.json')) | ConvertFrom-Json; $pcAt = [IO.File]::GetLastWriteTimeUtc((Join-Path $dir 'pip-gadgets-seen.json')) } catch {}
    try { $known = @(([IO.File]::ReadAllText((Join-Path $dir 'guard-baseline.json')) | ConvertFrom-Json).gadgets) } catch {}
    $sources = @(@{ name = 'This PC'; rows = @(Read-PcGadgets $seen) }) + @(foreach ($n in $boards.Keys) { @{ name = $n; rows = $boards[$n].rows } })
    $places = @([ordered]@{ name = 'This PC'; ok = [bool]($pcAt -and ($now - $pcAt).TotalMinutes -lt 6); status = $(if ($pcAt) { 'ok' } else { 'off' }) }) +
        @(foreach ($n in ($boards.Keys | Sort-Object)) { [ordered]@{ name = $n; ok = ($boards[$n].status -eq 'ok'); status = $boards[$n].status } })
    $out = [ordered]@{ checked = $now.ToString('o'); places = $places; nearby = @(Join-HouseGadgets $sources $known $now) }
    $file = Join-Path $dir 'pip-house.json'
    [IO.File]::WriteAllText("$file.new", (ConvertTo-Json $out -Depth 6 -Compress), (New-Object Text.UTF8Encoding $false))
    if (Test-Path -LiteralPath $file) { [IO.File]::Replace("$file.new", $file, [NullString]::Value) } else { [IO.File]::Move("$file.new", $file) }
}
