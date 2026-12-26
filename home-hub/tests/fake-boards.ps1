# Two pretend boards on this computer only, for testing the hub without touching real equipment.
# Thermostat on 9091 (name Test, password test-pass-1; or Kid, test-pass-3, not an admin), watering on 9092 (password test-pass-2).
# Run them, then: hub.ps1 -LocalOnly -Port 8099 -Thermostat 127.0.0.1:9091 -Watering 127.0.0.1:9092
$ErrorActionPreference = 'Stop'
$sid = 'a' * 32; $kid = 'c' * 32; $wt = 'b' * 32
function New-HeatZone($name, $type, $enabled, $temp, $mode) { [ordered]@{ name = $name; type = $type; enabled = $enabled; temp = $temp; fault = $false; mode = $mode; fanMode = 1; call = $false; fan = $false; emergency = $false; heat = 20.0; cool = 24.0; hyst = 1.0; offset = 0; run = 300; drop = 1.42; hours = 4; sensor = 4; knob = 0; eshut = 1 } }
# The answers include made-up extras (outdoorTest, co2Test), to check that the page shows readings it does not know.
$t = @{ zones = @((New-HeatZone 'Wood stove' 0 $true 19.2 0), (New-HeatZone 'Heat pump' 1 $false 19.2 0), (New-HeatZone 'Fan' 2 $true 19.2 0)); bme = @{ ok = $true; c = 19.2; rh = 41.0; hpa = 1002.3; kohm = 80; iaq = 46; iaqText = 'excellent'; iaqWait = 0 } }
function New-WaterZone($name, $pct) { @{ name = $name; enabled = $true; open = $false; tripped = $false; manual = $false; left = 0; start = 35; stop = 55; pct = $pct; thirsty = ($pct -ge 0 -and $pct -le 35); soaking = $false; job = 0; wait = 0; block = 0; mode = 1; drip = $true; days = 127; on = 300; off = 1200; daily = 1800; dry = 2800; wet = 1200; mv = 1950; noBudget = $false; used = 420; jobLeft = 0; win = @(@{ used = $true; start = 360; end = 600 }, @{ used = $false; start = 0; end = 0 }); slots = @(@{ used = 1; start = 1140; dur = 600; days = 42; skip = 1; extra = 0 }) } }
$w = @{ clock = 'Sat 20:00:00'; paused = $false; lux = 1200; uv = -1; harsh = $false; drought = @{ on = $true; manual = $true; days = 42; parity = 1; start = 1140; end = 420; cap = 900 }; maxLux = 30000; useUv = $true; maxUv10 = 30; eveStart = 1080; eveEnd = 1320; evening = $false; pipLink = $true; lightHold = $false; co2Test = 640; zones = @((New-WaterZone 'Tomatoes' 47), (New-WaterZone 'Herbs' 31), (New-WaterZone 'Peppers' 62), (New-WaterZone 'Zone 4' -1))
  climate = [ordered]@{ ok = $true; temp = 22.4; hum = 58; press = 987.4; gas = 112.6; fanMode = 1; fanTemp10 = 280; fanHum = 70; fanOn = $false; heatMode = 0; heatTemp10 = 150; heatOn = $false; lightMode = 1; lightStart = 360; lightEnd = 1200; lightOff = 20000; lightBack = 10000; lightOn = $true; inHours = $true; bright = $false } }

# A made-up day for /api/temps: 720 points, a gap with no reading, a target change and the stove off at night.
$hist = & {
  $t1 = @(); $s1 = @(); $o1 = @(); $t2 = @(); $s2 = @(); $o2 = @(); $v = 190.0; $on = $false
  for ($i = 0; $i -lt 720; $i++) {
    $set = if ($i -lt 260) { 200 } elseif ($i -lt 480) { $null } else { 215 }
    if ($null -eq $set) { $on = $false } elseif ($v -lt $set - 5) { $on = $true } elseif ($v -gt $set + 5) { $on = $false }
    $v += if ($on) { 0.9 } else { -0.25 }
    $t1 += if ($i -ge 330 -and $i -lt 350) { 'null' } else { [int]$v }; $s1 += if ($null -eq $set) { 'null' } else { $set }; $o1 += if ($on) { 120 } else { 0 }
    $t2 += [int](192 + 8 * [Math]::Sin($i / 110)); $s2 += 'null'; $o2 += if ($i % 180 -lt 25) { 120 } else { 0 }
  }
  '{"step":120,"age":40,"z":[{"name":"Wood stove","type":0,"enabled":1,"mode":1,"hyst":1.0,"drop":1.42,"call":0,"t":[' + ($t1 -join ',') + '],"set":[' + ($s1 -join ',') + '],"on":[' + ($o1 -join ',') + ']},{"name":"Heat pump","type":1,"enabled":0,"mode":0,"hyst":1.0,"drop":1.42,"call":0,"t":[],"set":[],"on":[]},{"name":"Fan","type":2,"enabled":1,"mode":2,"hyst":1.0,"drop":1.42,"call":0,"t":[' + ($t2 -join ',') + '],"set":[' + ($s2 -join ',') + '],"on":[' + ($o2 -join ',') + ']}]}'
}

function Get-Fields($text) { $f = @{}; foreach ($p in ($text -split '&')) { $a = $p -split '=', 2; if ($a.Count -eq 2) { $f[$a[0]] = [Uri]::UnescapeDataString($a[1].Replace('+', ' ')) } }; $f }
function Get-Answer($board, $method, $path, $h, $f) {   # code, text, cookie
  if ($board -eq 't') {
    if ($method -eq 'POST' -and $h['x-thermostat'] -ne '1') { return 403, 'Forbidden' }
    if ($path -eq '/login') { if ($f.name -eq 'Test' -and $f.pass -eq 'test-pass-1') { return 200, '{}', "sid=$sid; Path=/; HttpOnly; SameSite=Strict; Max-Age=2592000" } elseif ($f.name -eq 'Kid' -and $f.pass -eq 'test-pass-3') { return 200, '{}', "sid=$kid; Path=/; HttpOnly; SameSite=Strict; Max-Age=2592000" } else { return 401, 'Wrong name or password' } }
    $me = if ($h['cookie'] -eq "sid=$sid") { '{"name":"Test","admin":true}' } elseif ($h['cookie'] -eq "sid=$kid") { '{"name":"Kid","admin":false}' } else { return 401, 'Please sign in again' }
    if ($path -eq '/api/users') { return 200, '{"users":[{"name":"Test","admin":true,"hasPassword":true,"me":true,"birthday":"02-29"},{"name":"Second","admin":false,"hasPassword":false,"me":false}]}' }
    if ($path -eq '/api/temps') { return 200, $hist }
    if ($path -eq '/api/runtime') { return 200, '{"synced":true,"now":1797132000,"today":20261212,"ch":[{"name":"Wood stove heating","show":true,"on":true,"since":1797130000,"runSec":2000,"total":360000,"hours":[0,0,0,0,0,0,600,3600,900,0,0,0,0,0,0,0,0,1800,2100,0,0,0,0,0]},{"name":"Heat pump heating","show":false},{"name":"Heat pump cooling","show":false},{"name":"Fan running","show":true},{"name":"Wood stove, air closed","show":true}],"days":[[20261212,9000,0,0,1500,30000],[20261211,14400,0,0,0,41000]],"runs":[[0,1797120000,5400],[3,1797110000,900]],"rates":[0.14,0,0,0,0.05,6,9,0,300]}' }
    if ($path -eq '/logout') { return 200, '{}', 'sid=; Path=/; Max-Age=0' }
    if ($path -eq '/api/settings') {
      $z = $t.zones[[int]$f.z]; $z[$f.k] = if ($f.k -eq 'mode') { [int]$f.v } else { [double]$f.v }
      $z.call = if ($z.type -eq 2) { $z.mode -eq 2 } else { $z.mode -eq 1 -and $z.temp -lt $z.heat }
    }
    return 200, ('{"zones":' + (ConvertTo-Json $t.zones -Compress) + ',"bme":' + (ConvertTo-Json $t.bme -Compress) + ',"wireless":{"heard":[{"mac":"A4:C1:38:00:00:01","kind":2,"c":21.35,"rh":44.0,"hpa":null,"batt":87,"mv":2950,"rssi":-61,"age":35},{"mac":"A4:C1:38:00:00:02","kind":1,"c":4.20,"rh":null,"hpa":null,"batt":-1,"mv":3010,"rssi":-80,"age":2400}],"slots":[{"mac":"A4:C1:38:00:00:01","ok":true,"last":{"mac":"A4:C1:38:00:00:01","kind":2,"c":21.35,"rh":44.0,"hpa":null,"batt":87,"mv":2950,"rssi":-61,"age":35}},{"mac":"","ok":false,"last":null},{"mac":"","ok":false,"last":null},{"mac":"","ok":false,"last":null}],"me":"AA:BB:CC:00:00:03"},"outdoorTest":{"tempC":-3.5,"windKmh":12,"apiKey":"must-not-show"},"me":' + $me + '}')
  }
  if ($method -eq 'POST' -and $h['x-watering'] -ne '1') { return 403, 'Missing header' }
  if ($path -eq '/api/login') { if ($f.password -eq 'test-pass-2') { return 200, 'ok', "wt=$wt; Path=/; Max-Age=15552000; HttpOnly; SameSite=Strict" } else { return 401, 'Wrong password' } }
  if ($h['cookie'] -ne "wt=$wt") { return 401, 'Sign in' }
  switch ($path) {
    '/api/state' { return 200, (ConvertTo-Json $w -Depth 6 -Compress) }
    '/api/run' { $z = $w.zones[[int]$f.id]; $on = [int]$f.minutes -gt 0; $z.open = $on; $z.manual = $on; $z.left = 60 * [int]$f.minutes; return 200, 'ok' }
    '/api/pause' { $w.paused = $f.on -eq '1'; if ($w.paused) { $w.zones | ForEach-Object { $_.open = $false; $_.manual = $false } }; return 200, 'ok' }
    '/api/climate' {
      foreach ($k in 'fanMode', 'fanTemp10', 'fanHum', 'heatMode', 'heatTemp10', 'lightMode', 'lightStart', 'lightEnd', 'lightOff', 'lightBack') { if ($f[$k] -notmatch '^\d+$') { return 400, "missing $k" }; $w.climate[$k] = [int]$f[$k] }
      $w.climate.lightOn = $w.climate.lightMode -gt 0; $w.climate.fanOn = $w.climate.fanMode -eq 2; return 200, 'ok'
    }
  }
  return 404, 'not found'
}

$lt = New-Object Net.Sockets.TcpListener ([Net.IPAddress]::Loopback), 9091; $lw = New-Object Net.Sockets.TcpListener ([Net.IPAddress]::Loopback), 9092
$lt.Start(); $lw.Start(); Write-Host 'Pretend boards are running'
while ($true) {
  $board = if ($lt.Pending()) { 't' } elseif ($lw.Pending()) { 'w' } else { Start-Sleep -Milliseconds 10; continue }
  $c = if ($board -eq 't') { $lt.AcceptTcpClient() } else { $lw.AcceptTcpClient() }
  try {
    $c.ReceiveTimeout = 2000; $r = New-Object IO.StreamReader $c.GetStream(); $first = $r.ReadLine() -split ' '; $h = @{}
    while ($l = $r.ReadLine()) { $i = $l.IndexOf(':'); $h[$l.Substring(0, $i).ToLower()] = $l.Substring($i + 1).Trim() }
    $body = ''; if ([int]$h['content-length'] -gt 0) { $b = New-Object char[] ([int]$h['content-length']); [void]$r.ReadBlock($b, 0, $b.Length); $body = -join $b }
    $a = @(Get-Answer $board $first[0] $first[1] $h (Get-Fields $body))
    $out = [Text.Encoding]::UTF8.GetBytes($a[1]); $type = if ($a[1][0] -eq '{') { 'application/json' } else { 'text/plain' }
    $head = "HTTP/1.1 $($a[0]) X`r`nContent-Type: $type`r`nContent-Length: $($out.Length)`r`nConnection: close`r`n" + $(if ($a[2]) { "Set-Cookie: $($a[2])`r`n" }) + "`r`n"
    $hb = [Text.Encoding]::ASCII.GetBytes($head); $s = $c.GetStream(); $s.Write($hb, 0, $hb.Length); $s.Write($out, 0, $out.Length)
  } catch { Write-Host "fake board error: $_" } finally { $c.Close() }
}
