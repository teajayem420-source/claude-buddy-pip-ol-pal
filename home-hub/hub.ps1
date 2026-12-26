# Home hub: serves the smart home page and passes its requests to the two boards.
#
# - Passwords are never stored here. Each board makes its own sign-in cookie, and your browser keeps it.
# - Only the requests listed in $Allowed get through. Wi-Fi, users, calibration and firmware stay on
#   each board's own page.
# - Home network only: other addresses are refused. Do not port-forward this.
param(
  [int]$Port = 80,
  [string]$Thermostat = 'thermostat.local',   # or a number address, such as 192.168.0.141
  [string]$Watering = 'watering.local',
  [switch]$LocalOnly,                         # this computer only, for testing
  [string]$Pip = (Join-Path (Split-Path $PSScriptRoot) 'buddy'),   # desktop Pip's folder, only ever read
  [string]$Data = (Join-Path $PSScriptRoot 'data')
)
$ErrorActionPreference = 'Stop'
try { [Diagnostics.Process]::GetCurrentProcess().PriorityClass = 'AboveNormal' } catch {}   # still answers while something else uses the whole processor

$shared = [hashtable]::Synchronized(@{
  web     = Join-Path $PSScriptRoot 'web'
  festive = Join-Path $Pip 'pip-festive.json'
  pipSet  = Join-Path $Pip 'pip-settings.json'
  pipNow  = Join-Path $Pip 'pip-now.json'      # whether desktop Pip is dancing to Spotify, and the song
  house   = Join-Path $Pip 'pip-house.json'    # gadgets heard by the boards and this PC, joined by desktop Pip
  look    = @{ skin = ''; outfit = ''; background = 'auto' }   # the last good answer from Pip's settings
  layouts = Join-Path $Data 'layouts.json'   # each person's widget layout, by thermostat name
  keyFile = Join-Path $Data 'pip-link.json'
  pipKey  = ''                               # lets Pip read one line of news. Empty = sharing off
  news    = ''                               # that line, in memory only
  newsAt  = [datetime]::MinValue
  saving  = New-Object Threading.SemaphoreSlim 1
  boards  = @{
    thermostat = [hashtable]::Synchronized(@{ name = $Thermostat; ip = $null; missUntil = [datetime]::MinValue; cookie = 'sid'; header = 'X-Thermostat'; gate = New-Object Threading.SemaphoreSlim 1 })
    watering   = [hashtable]::Synchronized(@{ name = $Watering; ip = $null; missUntil = [datetime]::MinValue; cookie = 'wt'; header = 'X-Watering'; gate = New-Object Threading.SemaphoreSlim 1 })
  }
})

try { $k = [string](ConvertFrom-Json ([IO.File]::ReadAllText($shared.keyFile))).key; if ($k -cmatch '^[0-9a-f]{32}$') { $shared.pipKey = $k } } catch {}

$worker = {
  param($client, $shared)
  $ErrorActionPreference = 'Stop'

  $Files = @{
    '/'              = @('index.html', 'text/html; charset=utf-8')
    '/app.js'        = @('app.js', 'text/javascript; charset=utf-8')
    '/pip.js'        = @('pip.js', 'text/javascript; charset=utf-8')
    '/style.css'     = @('style.css', 'text/css; charset=utf-8')
    '/manifest.json' = @('manifest.json', 'application/manifest+json')
  }
  # page request = board, path on the board
  $Allowed = @{
    'GET /thermostat/status'    = @('thermostat', '/api/status')
    'POST /thermostat/login'    = @('thermostat', '/login')
    'POST /thermostat/logout'   = @('thermostat', '/logout')
    'POST /thermostat/settings' = @('thermostat', '/api/settings')
    'GET /thermostat/users'     = @('thermostat', '/api/users')     # the thermostat only answers admins
    'GET /thermostat/runtime'   = @('thermostat', '/api/runtime')
    'GET /thermostat/temps'     = @('thermostat', '/api/temps')
    'GET /watering/state'       = @('watering', '/api/state')
    'POST /watering/login'      = @('watering', '/api/login')
    'POST /watering/run'        = @('watering', '/api/run')
    'POST /watering/pause'      = @('watering', '/api/pause')
    'POST /watering/climate'    = @('watering', '/api/climate')
  }
  $Reason = @{ 200 = 'OK'; 400 = 'Bad Request'; 401 = 'Unauthorized'; 403 = 'Forbidden'; 404 = 'Not Found'; 413 = 'Too Large'; 429 = 'Too Many Requests'; 500 = 'Error'; 502 = 'Bad Gateway' }

  function Send-Reply($code, $type, [byte[]]$body, $cookie) {
    $why = if ($Reason.ContainsKey([int]$code)) { $Reason[[int]$code] } else { 'Reply' }
    $head = "HTTP/1.1 $code $why`r`nContent-Type: $type`r`nContent-Length: $($body.Length)`r`nConnection: close`r`nCache-Control: no-store`r`n" +
      "X-Content-Type-Options: nosniff`r`nX-Frame-Options: DENY`r`nReferrer-Policy: no-referrer`r`nContent-Security-Policy: default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; frame-ancestors 'none'`r`n"
    if ($cookie) { $head += "Set-Cookie: $cookie`r`n" }
    $h = [Text.Encoding]::ASCII.GetBytes($head + "`r`n")
    $stream.Write($h, 0, $h.Length)
    if ($body.Length) { $stream.Write($body, 0, $body.Length) }
    $stream.Flush()
  }
  function Send-Text($code, $text, $cookie) { Send-Reply $code 'text/plain; charset=utf-8' ([Text.Encoding]::UTF8.GetBytes($text)) $cookie }

  function Test-HomeAddress($ip) {
    if ($ip.IsIPv4MappedToIPv6) { $ip = $ip.MapToIPv4() }
    if ([Net.IPAddress]::IsLoopback($ip)) { return $true }
    $b = $ip.GetAddressBytes()
    if ($b.Length -ne 4) { return $false }
    ($b[0] -eq 10) -or ($b[0] -eq 192 -and $b[1] -eq 168) -or ($b[0] -eq 172 -and $b[1] -ge 16 -and $b[1] -le 31)
  }
  # A web site can point its own name at this computer. Only a number address or this
  # computer's name is accepted, so such a site gets nothing.
  function Test-HostName($text) {
    $name = ($text -replace ':\d+$', '').ToLowerInvariant()
    $pc = $env:COMPUTERNAME.ToLowerInvariant()
    ($name -match '^\d{1,3}(\.\d{1,3}){3}$') -or ($name -in @('localhost', 'hub.local', 'hub.home.local', $pc, "$pc.local"))
  }

  # Finds a board's address, and remembers it until it stops answering.
  function Find-Board($b) {
    if ($b.ip) { return $b.ip }
    if ($b.name -match '^\d{1,3}(\.\d{1,3}){3}(:\d+)?$') { return $b.name }
    if ([datetime]::UtcNow -lt $b.missUntil) { return $null }
    try { $found = [Net.Dns]::GetHostAddresses($b.name) | Where-Object { $_.AddressFamily -eq 'InterNetwork' } | Select-Object -First 1 } catch { $found = $null }
    if ($found -and (Test-HomeAddress $found)) { $b.ip = $found.ToString() }
    else { $b.missUntil = [datetime]::UtcNow.AddSeconds(15) }
    $b.ip
  }

  function Get-BoardReply($board, $method, $path, [string]$body, [string]$cookies) {
    $b = $shared.boards[$board]
    # The boards answer one request at a time, so requests wait their turn here.
    if (-not $b.gate.Wait(15000)) { return @{ code = 502; text = 'busy'; type = 'text/plain'; set = $null } }
    $resp = $null
    try {
      $ip = Find-Board $b
      if (-not $ip) { $code = 502; $text = 'offline'; $type = 'text/plain'; $set = $null }
      else {
        $q = [Net.HttpWebRequest]::Create("http://$ip$path")
        $q.Method = $method; $q.Timeout = 8000; $q.ReadWriteTimeout = 8000
        $q.Proxy = $null; $q.KeepAlive = $false; $q.AllowAutoRedirect = $false
        $q.ServicePoint.Expect100Continue = $false
        $q.Headers[$b.header] = '1'
        if ($cookies -match "(?:^|;\s*)$($b.cookie)=([0-9a-fA-F]{32})(?:;|$)") { $q.Headers['Cookie'] = "$($b.cookie)=$($Matches[1])" }
        try {
          if ($method -eq 'POST') {
            $bytes = [Text.Encoding]::UTF8.GetBytes($body)
            $q.ContentType = 'application/x-www-form-urlencoded'; $q.ContentLength = $bytes.Length
            $out = $q.GetRequestStream(); $out.Write($bytes, 0, $bytes.Length); $out.Close()
          }
          $resp = $q.GetResponse()
        } catch {
          $e = $_.Exception
          while ($e -isnot [Net.WebException] -and $e.InnerException) { $e = $e.InnerException }
          if ($e -is [Net.WebException] -and $e.Response) { $resp = $e.Response }
        }
        if ($resp) {
          $code = [int]$resp.StatusCode; $type = $resp.ContentType; $set = $resp.Headers['Set-Cookie']
          if (-not $type) { $type = 'text/plain' }
          $text = (New-Object IO.StreamReader($resp.GetResponseStream(), [Text.Encoding]::UTF8)).ReadToEnd()
        } else { $b.ip = $null; $code = 502; $text = 'offline'; $type = 'text/plain'; $set = $null }
      }
    } catch { $b.ip = $null; $code = 502; $text = 'offline'; $type = 'text/plain'; $set = $null }
    finally { if ($resp) { $resp.Close() }; [void]$b.gate.Release() }
    @{ code = $code; text = $text; type = $type; set = $set }
  }
  function Send-ToBoard($board, $method, $path, [string]$body, [string]$cookies) {
    $r = Get-BoardReply $board $method $path $body $cookies
    Send-Reply $r.code $r.type ([Text.Encoding]::UTF8.GetBytes($r.text)) $r.set
  }

  # Asks the thermostat who is signed in. Sends the refusal itself and returns nothing if nobody is.
  function Get-Person([string]$cookies) {
    $r = Get-BoardReply 'thermostat' 'GET' '/api/status' '' $cookies
    if ($r.code -ne 200) { Send-Text $r.code $r.text; return }
    $me = (ConvertFrom-Json $r.text).me
    if (-not $me.name) { Send-Text 403 'The thermostat did not say who you are'; return }
    @{ name = ([string]$me.name).ToLowerInvariant(); admin = ($me.admin -eq $true) }
  }
  function Save-File($file, $text) {
    [void][IO.Directory]::CreateDirectory((Split-Path $file))
    [IO.File]::WriteAllText("$file.new", $text)
    if (Test-Path -LiteralPath $file) { [IO.File]::Replace("$file.new", $file, [NullString]::Value) } else { [IO.File]::Move("$file.new", $file) }
  }

  # How desktop Pip looks. Only these three settings leave Pip's file; the rest is private.
  function Send-Look {
    try {
      $p = ConvertFrom-Json ([IO.File]::ReadAllText($shared.pipSet))
      $new = @{}
      foreach ($k in 'skin', 'outfit', 'background') {
        $v = [string]$p.$k
        if ($v -cnotmatch '^[A-Za-z0-9_-]{0,30}$') { throw 'odd value' }
        $new[$k] = $v
      }
      if ($p) { $shared.look = $new }
    } catch {}   # missing or half written: keep the last good answer
    # Dancing: only while the file is fresh (rewritten every 30 s). Missing, odd or stale = not dancing.
    # Desktop Pip leads: its own words ("say"), when the file has them, show on the hub too.
    $jam = $false; $song = ''; $said = ''
    try {
      $n = ConvertFrom-Json ([IO.File]::ReadAllText($shared.pipNow))
      $at = if ($n.at -is [datetime]) { $n.at.ToUniversalTime() } else { [DateTimeOffset]::Parse([string]$n.at, [Globalization.CultureInfo]::InvariantCulture).UtcDateTime }
      $age = ([datetime]::UtcNow - $at).TotalSeconds
      if ($age -lt 90 -and $age -gt -60) {
        $clean = { param($t) $t = ([string]$t -replace '[\p{C}\p{Zl}\p{Zp}]+', ' ').Trim(); if ($t.Length -gt 100) { $t.Substring(0, 99) + [char]0x2026 } else { $t } }
        if ($n.jam -eq $true) { $jam = $true; $song = & $clean $n.song }
        $said = & $clean $n.say
      }
    } catch {}
    $l = $shared.look
    $text = ConvertTo-Json -Compress ([ordered]@{ skin = $l.skin; outfit = $l.outfit; background = $l.background; sharing = [bool]$shared.pipKey; jam = $jam; song = $song; say = $said })
    Send-Reply 200 'application/json' ([Text.Encoding]::UTF8.GetBytes($text))
  }

  # Gadgets nearby, only for people signed in. The file holds no device addresses.
  function Send-Gadgets([string]$cookies) {
    if (-not (Get-Person $cookies)) { return }
    try { $bytes = [IO.File]::ReadAllBytes($shared.house); [void](ConvertFrom-Json ([Text.Encoding]::UTF8.GetString($bytes))) }
    catch { $bytes = [Text.Encoding]::ASCII.GetBytes('{"checked":null,"places":[],"nearby":[]}') }
    Send-Reply 200 'application/json; charset=utf-8' $bytes
  }

  # Pip's friend link, as in buddy\PIP-LINK.md. The key reads one line of news and nothing else.
  function Test-SameText([string]$a, [string]$b) {
    if (-not $b -or $a.Length -ne $b.Length) { return $false }
    $diff = 0
    for ($i = 0; $i -lt $a.Length; $i++) { $diff = $diff -bor ([int]$a[$i] -bxor [int]$b[$i]) }
    $diff -eq 0
  }
  function Send-PipNews([string]$given) {
    if (-not (Test-SameText $given $shared.pipKey)) { Send-Text 403 'Not allowed'; return }
    $fresh = $shared.news -and ([datetime]::UtcNow - $shared.newsAt).TotalMinutes -lt 5
    $text = if ($fresh) { ConvertTo-Json -Compress ([ordered]@{ pip = 1; on = $true; say = $shared.news }) } else { '{"pip":1,"on":false}' }
    Send-Reply 200 'application/json' ([Text.Encoding]::UTF8.GetBytes($text))
  }
  function Set-PipNews([string]$body, [string]$cookies) {   # from an open page of someone signed in
    if (-not $shared.pipKey) { Send-Text 403 'Sharing with Pip is off'; return }
    if ($body -cnotmatch '^say=([^&]*)$') { Send-Text 400 'Bad news'; return }
    $say = ([Uri]::UnescapeDataString($Matches[1].Replace('+', ' ')) -replace '[\p{C}\p{Zl}\p{Zp}]+', ' ').Trim()
    if (-not $say -or $say.Length -gt 120) { Send-Text 400 'Bad news'; return }
    if (-not (Get-Person $cookies)) { return }
    $shared.newsAt = [datetime]::UtcNow; $shared.news = $say
    Send-Text 200 'ok'
  }
  # on=1 makes (or shows) the key, on=0 erases it. Everyone signed in to the thermostat gets the same say.
  function Set-PipShare([string]$body, [string]$cookies) {
    if ($body -cnotmatch '^on=([01])$') { Send-Text 400 'Bad value'; return }
    $on = $Matches[1] -eq '1'
    if (-not (Get-Person $cookies)) { return }
    if (-not $shared.saving.Wait(5000)) { Send-Text 500 'busy'; return }
    try {
      if (-not $on) {
        $shared.pipKey = ''; $shared.news = ''
        if (Test-Path -LiteralPath $shared.keyFile) { [IO.File]::Delete($shared.keyFile) }
      } elseif (-not $shared.pipKey) {
        $raw = New-Object byte[] 16
        $rng = [Security.Cryptography.RandomNumberGenerator]::Create(); $rng.GetBytes($raw); $rng.Dispose()
        $new = -join ($raw | ForEach-Object { $_.ToString('x2') })
        Save-File $shared.keyFile (ConvertTo-Json @{ key = $new })
        $shared.pipKey = $new
      }
      $text = ConvertTo-Json -Compress @{ key = $shared.pipKey }
    } finally { [void]$shared.saving.Release() }
    Send-Reply 200 'application/json' ([Text.Encoding]::UTF8.GetBytes($text))
  }

  # A person's layout, the same on all their devices. The thermostat says who they are, so
  # nobody can read or change someone else's.
  function Sync-Layout($method, [string]$body, [string]$cookies) {
    $who = Get-Person $cookies
    if (-not $who) { return }
    $name = $who.name
    $ids = '\[("[a-z0-9]{1,12}"(,"[a-z0-9]{1,12}"){0,40})?\]'
    if ($method -eq 'POST' -and $body -cnotmatch "^\{`"order`":$ids,`"hidden`":$ids\}$") { Send-Text 400 'That layout is not valid'; return }
    if (-not $shared.saving.Wait(5000)) { Send-Text 500 'busy'; return }
    try {
      $file = $shared.layouts
      $all = if (Test-Path -LiteralPath $file) { ConvertFrom-Json ([IO.File]::ReadAllText($file)) } else { New-Object psobject }
      if ($method -eq 'POST') {
        $all | Add-Member -NotePropertyName $name -NotePropertyValue $body -Force
        Save-File $file (ConvertTo-Json $all)
      }
      $saved = $all.PSObject.Properties[$name]
      $text = if ($saved) { [string]$saved.Value } else { 'null' }
    } finally { [void]$shared.saving.Release() }
    Send-Reply 200 'application/json' ([Text.Encoding]::UTF8.GetBytes($text))
  }

  try {
    $client.NoDelay = $true; $client.ReceiveTimeout = 4000; $client.SendTimeout = 8000
    $stream = $client.GetStream()
    if (-not (Test-HomeAddress $client.Client.RemoteEndPoint.Address)) { return }

    $buf = New-Object byte[] 16384; $n = 0; $end = -1
    while ($end -lt 0 -and $n -lt $buf.Length) {
      $got = $stream.Read($buf, $n, $buf.Length - $n)
      if ($got -le 0) { return }
      $n += $got
      $end = [Text.Encoding]::ASCII.GetString($buf, 0, $n).IndexOf("`r`n`r`n")
    }
    if ($end -lt 0) { Send-Text 413 'too large'; return }
    $lines = [Text.Encoding]::ASCII.GetString($buf, 0, $end) -split "`r`n"
    $parts = $lines[0] -split ' '
    if ($parts.Count -ne 3) { Send-Text 400 'bad request'; return }
    $method = $parts[0]; $path = ($parts[1] -split '\?')[0]
    $h = @{}
    foreach ($l in ($lines | Select-Object -Skip 1)) { $i = $l.IndexOf(':'); if ($i -gt 0) { $h[$l.Substring(0, $i).Trim().ToLowerInvariant()] = $l.Substring($i + 1).Trim() } }
    if (-not (Test-HostName ([string]$h['host']))) { Send-Text 403 'Open this page by its number address'; return }

    $body = ''
    if ($method -eq 'POST') {
      # Other web sites cannot add this header, so they cannot send commands.
      if ($h['x-home'] -ne '1') { Send-Text 403 'Forbidden'; return }
      $len = 0
      if (-not [int]::TryParse([string]$h['content-length'], [ref]$len) -or $len -lt 0 -or $len -gt 4096) { Send-Text 413 'too large'; return }
      $start = $end + 4
      while ($n - $start -lt $len) {
        $got = $stream.Read($buf, $n, $buf.Length - $n)
        if ($got -le 0) { return }
        $n += $got
      }
      $body = [Text.Encoding]::UTF8.GetString($buf, $start, $len)
    }

    $key = "$method $path"
    if ($method -eq 'GET' -and $Files.ContainsKey($path)) {
      Send-Reply 200 $Files[$path][1] ([IO.File]::ReadAllBytes((Join-Path $shared.web $Files[$path][0])))
    } elseif ($key -ceq 'GET /pip-festive.json') {
      if (Test-Path -LiteralPath $shared.festive) { Send-Reply 200 'application/json; charset=utf-8' ([IO.File]::ReadAllBytes($shared.festive)) }
      else { Send-Reply 200 'application/json' ([Text.Encoding]::ASCII.GetBytes('{"events":[]}')) }
    } elseif ($key -ceq 'GET /pip-look') { Send-Look
    } elseif ($key -ceq 'GET /gadgets') { Send-Gadgets ([string]$h['cookie'])
    } elseif ($key -ceq 'GET /pip-link') { Send-PipNews ([string]$h['x-pip-key'])
    } elseif ($key -ceq 'POST /pip-news') { Set-PipNews $body ([string]$h['cookie'])
    } elseif ($key -ceq 'POST /pip-share') { Set-PipShare $body ([string]$h['cookie'])
    } elseif ($key -ceq 'POST /watering/forget') {
      # The board's own sign-out signs out every device. This one only forgets this browser.
      Send-Text 200 'ok' 'wt=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict'
    } elseif ($key -ceq 'GET /me/layout' -or $key -ceq 'POST /me/layout') {
      Sync-Layout $method $body ([string]$h['cookie'])
    } elseif ($Allowed.ContainsKey($key)) {
      if ($key -eq 'POST /thermostat/settings' -and $body -notmatch '^z=[0-2]&k=(mode|heat|cool)&v=[0-9.]{1,6}$') { Send-Text 400 'not allowed from this page'; return }
      Send-ToBoard $Allowed[$key][0] $method $Allowed[$key][1] $body ([string]$h['cookie'])
    } else { Send-Text 404 'not found' }
  } catch [IO.IOException] {   # the browser went away, or opened a spare connection and said nothing
  } catch { try { Send-Text 500 'hub error' } catch {} }
  finally { $client.Close() }
}

$bind = if ($LocalOnly) { [Net.IPAddress]::Loopback } else { [Net.IPAddress]::Any }
$listener = New-Object Net.Sockets.TcpListener $bind, $Port
try { $listener.Start() } catch { Write-Host "Port $Port is already in use. Is the hub already running? Otherwise try: -Port 8080"; exit 1 }

$pool = [runspacefactory]::CreateRunspacePool(2, 16)
$pool.Open()
$jobs = New-Object Collections.Generic.List[object]

# Answers "who is hub.local?" on the home network, so nobody has to type a number address.
function Get-HomeAddress {   # the address this computer uses on the network. Nothing is sent.
  $u = New-Object Net.Sockets.UdpClient
  try { $u.Connect('192.0.2.1', 9); $u.Client.LocalEndPoint.Address } catch { $null } finally { $u.Close() }
}
$group = [Net.IPAddress]::Parse('224.0.0.251'); $names = $null; $latin = [Text.Encoding]::GetEncoding(28591)
$asked = [ordered]@{ "$([char]3)hub$([char]5)local$([char]0)" = 'hub.local'; "$([char]3)hub$([char]4)home$([char]5)local$([char]0)" = 'hub.home.local' }
function Start-Names {
  if ($script:names) { $script:names.Close(); $script:names = $null }
  $script:address = Get-HomeAddress
  if (-not $script:address) { return }
  try {
    $n = New-Object Net.Sockets.Socket 'InterNetwork', 'Dgram', 'Udp'
    $n.SetSocketOption('Socket', 'ReuseAddress', $true)
    $n.Bind((New-Object Net.IPEndPoint ([Net.IPAddress]::Any), 5353))
    $n.SetSocketOption('IP', 'AddMembership', (New-Object Net.Sockets.MulticastOption $group, $script:address))
    $n.SetSocketOption('IP', 'MulticastInterface', $script:address.GetAddressBytes())
    $script:names = $n
  } catch { Write-Host 'The hub.local name is not available. Use the number address.' }
}
function Update-Names {
  $now = [datetime]::UtcNow
  if ($now -gt $script:nextLook) {   # the address can change, for example after sleep
    $script:nextLook = $now.AddSeconds(30)
    $a = Get-HomeAddress
    if ("$a" -ne "$($script:address)" -or -not $script:names) { Start-Names }
  }
  $buf = New-Object byte[] 1500
  while ($script:names -and $script:names.Available -gt 0) {
    try { $n = $script:names.Receive($buf) } catch { continue }
    if ($n -lt 17 -or ($buf[2] -band 0x80)) { continue }
    $text = $latin.GetString($buf, 12, $n - 12).ToLowerInvariant()
    foreach ($q in $asked.Keys) {
      if ($text.IndexOf($q, [StringComparison]::Ordinal) -lt 0) { continue }
      # The address, and a note that there is no IPv6 one, so phones do not wait for it.
      $r = [byte[]](@(0, 0, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 1) + $latin.GetBytes($q) + @(0, 1, 0x80, 1, 0, 0, 0, 120, 0, 4) + $script:address.GetAddressBytes() +
        @(0xC0, 12, 0, 47, 0x80, 1, 0, 0, 0, 120, 0, 5, 0xC0, 12, 0, 1, 0x40))
      try { [void]$script:names.SendTo($r, (New-Object Net.IPEndPoint $group, 5353)) } catch { $script:nextLook = [datetime]::MinValue }
    }
  }
}
$nextLook = [datetime]::MinValue; $address = $null

$at = if ($Port -eq 80) { '' } else { ":$Port" }
Write-Host "Home hub is running. Keep this window open."
Write-Host "  On this computer:  http://localhost$at/"
if (-not $LocalOnly) {
  Write-Host "  On your phone:     http://hub.local$at/  or  http://$(Get-HomeAddress)$at/"
}

try {
  while ($true) {
    if ($listener.Pending()) {
      $ps = [powershell]::Create()
      $ps.RunspacePool = $pool
      [void]$ps.AddScript($worker.ToString()).AddArgument($listener.AcceptTcpClient()).AddArgument($shared)
      $jobs.Add(@{ ps = $ps; run = $ps.BeginInvoke() })
    } else { Start-Sleep -Milliseconds 15 }
    if (-not $LocalOnly) { Update-Names }
    for ($i = $jobs.Count - 1; $i -ge 0; $i--) {
      if ($jobs[$i].run.IsCompleted) {
        try { [void]$jobs[$i].ps.EndInvoke($jobs[$i].run) } catch {}
        $jobs[$i].ps.Dispose(); $jobs.RemoveAt($i)
      }
    }
  }
} finally { $listener.Stop(); $pool.Close() }
