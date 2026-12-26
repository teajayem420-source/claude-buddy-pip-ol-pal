# Keeps the home hub running: starts it, then checks once a minute that it still answers.
# If it is missing, or fails two checks in a row, it is restarted. Started at sign-in by the
# Windows task "Home Hub". Nothing leaves this computer: it only asks http://localhost/.
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$launcher = Join-Path $here 'Start Home Hub.cmd'
$log = Join-Path $here 'data\keep-running.log'

function Write-Log($text) {
  try {
    [void][IO.Directory]::CreateDirectory((Split-Path $log))
    if ((Test-Path $log) -and (Get-Item $log).Length -gt 100KB) { Move-Item $log "$log.old" -Force }
    Add-Content -Path $log -Value "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')  $text" -Encoding UTF8
  } catch {}
}
function Get-Hub {   # only this folder's hub, never anything else
  @(Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.CommandLine -like "*$here\hub.ps1*" })
}
function Test-Hub {
  try {
    $r = Invoke-WebRequest -Uri 'http://localhost/manifest.json' -UseBasicParsing -TimeoutSec 20
    $r.StatusCode -eq 200
  } catch { $false }
}
function Stop-Hub {
  foreach ($h in Get-Hub) {
    $c = Get-CimInstance Win32_Process -Filter "ProcessId=$($h.ParentProcessId)"
    if ($c -and $c.Name -eq 'cmd.exe' -and $c.CommandLine -like '*Start Home Hub.cmd*') { Stop-Process -Id $c.ProcessId -Force -ErrorAction SilentlyContinue }
    Stop-Process -Id $h.ProcessId -Force -ErrorAction SilentlyContinue
  }
}
function Start-Hub {
  Start-Process -FilePath 'cmd.exe' -ArgumentList "/c start `"Home hub`" /min `"$launcher`"" -WorkingDirectory $here -WindowStyle Hidden
}

# Only one helper at a time.
$one = New-Object Threading.Mutex $false, 'Local\HomeHubKeepRunning'
if (-not $one.WaitOne(0)) { exit 0 }

Write-Log 'helper started'
$fails = 0
while ($true) {
  if ((Get-Hub).Count -eq 0) {
    Write-Log 'hub not running: starting it'
    Start-Hub; $fails = 0; Start-Sleep 30
  } elseif (Test-Hub) {
    $fails = 0
  } elseif (++$fails -ge 2) {
    Write-Log 'hub stopped answering: restarting it'
    Stop-Hub; Start-Sleep 3; Start-Hub; $fails = 0; Start-Sleep 30
  }
  Start-Sleep 60
}
