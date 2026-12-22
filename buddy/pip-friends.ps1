# Pip's friends: asks other widgets on this computer or home network for their news (see PIP-LINK.md).
# Pip only reads. Both sides must allow it: the widget gives out a key, and you add it in Pip > Friends.
param([string]$AskJson, [string]$Mood)

function Test-HomeAddress($ip) {   # this computer or a private home network only, never the internet
    if ($ip.AddressFamily -ne 'InterNetwork') { return $false }
    $b = $ip.GetAddressBytes()
    ($b[0] -eq 127) -or ($b[0] -eq 10) -or ($b[0] -eq 172 -and $b[1] -ge 16 -and $b[1] -le 31) -or ($b[0] -eq 192 -and $b[1] -eq 168)
}
function Split-FriendAddress([string]$text) {   # "watering.local" or "192.168.1.50:8080" -> host and port, or nothing
    $t = $text.Trim() -replace '^http://', '' -replace '/$', ''
    if ($t -notmatch '^([A-Za-z0-9][A-Za-z0-9.\-]{0,99})(?::(\d{1,5}))?$') { return }
    $name = $Matches[1]; $port = if ($Matches[2]) { [int]$Matches[2] } else { 80 }
    if ($port -lt 1 -or $port -gt 65535) { return }
    @{ host = $name; port = $port }
}
function Test-FriendKey([string]$key) { $key -cmatch '^[A-Za-z0-9_\-]{16,128}$' }
function Get-FriendNews($friend, [string]$mood) {   # status: ok, denied (they said no), off (they paused) or away
    $res = $null
    try {
        $a = Split-FriendAddress $friend.address
        if (-not $a -or -not (Test-FriendKey $friend.key)) { return @{ status = 'away'; say = '' } }
        $lookup = [System.Net.Dns]::GetHostAddressesAsync($a.host)
        if (-not $lookup.Wait(4000)) { return @{ status = 'away'; say = '' } }
        $ip = $lookup.Result | Where-Object { Test-HomeAddress $_ } | Select-Object -First 1
        if (-not $ip) { return @{ status = 'away'; say = '' } }
        # connect to the checked address itself, so the name can't change to somewhere else
        $req = [System.Net.HttpWebRequest]::Create("http://$($ip):$($a.port)/pip-link")
        $req.Host = if ($a.port -eq 80) { $a.host } else { "$($a.host):$($a.port)" }
        $req.Proxy = $null; $req.AllowAutoRedirect = $false; $req.KeepAlive = $false; $req.Timeout = 4000; $req.ReadWriteTimeout = 2000
        $req.Headers['X-Pip-Key'] = [string]$friend.key
        if ($friend.share -eq $true) { $req.Headers['X-Pip-Mood'] = $mood }
        $res = $req.GetResponse()
        if ([int]$res.StatusCode -ne 200) { return @{ status = 'away'; say = '' } }
        $s = $res.GetResponseStream(); $buf = New-Object byte[] 4097; $n = 0
        $clock = [Diagnostics.Stopwatch]::StartNew()
        while ($n -lt 4097 -and ($got = $s.Read($buf, $n, 4097 - $n)) -gt 0) { $n += $got; if ($clock.ElapsedMilliseconds -gt 5000) { throw 'slow' } }
        if ($n -gt 4096) { throw 'too long' }
        $d = [Text.Encoding]::UTF8.GetString($buf, 0, $n) | ConvertFrom-Json
        if ($d.pip -isnot [int] -or $d.pip -ne 1) { return @{ status = 'away'; say = '' } }
        if ($d.on -isnot [bool] -or -not $d.on) { return @{ status = 'off'; say = '' } }
        $say = if ($d.say -is [string]) { ($d.say -replace '[\p{C}\p{Zl}\p{Zp}]+', ' ').Trim() } else { '' }
        if ($say.Length -gt 120) { $say = $say.Substring(0, 120) }
        @{ status = 'ok'; say = $say }
    } catch {
        $e = $_.Exception; while ($e -and $e -isnot [System.Net.WebException]) { $e = $e.InnerException }
        $code = if ($e -and $e.Response) { $c = [int]$e.Response.StatusCode; $e.Response.Close(); $c } else { 0 }
        @{ status = $(if ($code -in 401, 403) { 'denied' } else { 'away' }); say = '' }
    } finally { if ($res) { $res.Close() } }
}
if ($AskJson) {
    foreach ($f in (ConvertFrom-Json $AskJson)) { $r = Get-FriendNews $f $Mood; [pscustomobject]@{ id = $f.id; address = $f.address; key = $f.key; status = $r.status; say = $r.say } }
}
