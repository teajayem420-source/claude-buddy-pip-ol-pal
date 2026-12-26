# Makes PipRepeater\config.h from the watering timer's config.h, so you don't type the Wi-Fi details again.
# It never shows a password. Example, for a Seeed XIAO ESP32S3:
#   .\setup.ps1 -Number 1 -TimerMac 'AA:BB:CC:DD:EE:FF' -Xiao
param([ValidateRange(1, 15)][int]$Number = 1, [string]$TimerMac = '', [switch]$Xiao,
      [string]$TimerConfig = "$PSScriptRoot/../watering-timer/WateringTimer/config.h")
$ErrorActionPreference = 'Stop'
if ($TimerMac -and $TimerMac -notmatch '^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$') { throw 'TimerMac must look like AA:BB:CC:DD:EE:FF' }
if (-not (Test-Path $TimerConfig)) { throw "The timer's config.h is not at $TimerConfig. Give its place with -TimerConfig." }
$from = Get-Content $TimerConfig
$to = Get-Content "$PSScriptRoot/PipRepeater/config.example.h"
foreach ($name in 'WIFI_SSID', 'WIFI_PASSWORD', 'PAGE_PASSWORD') {
  $line = @($from -match "^\s*#define\s+$name\s")
  if ($line.Count -ne 1) { throw "Expected one $name line in the timer's config.h" }
  $to = $to | ForEach-Object { if ($_ -match "^#define\s+$name\s") { $line[0] } else { $_ } }
}
$to = $to -replace '^#define REPEATER_NUMBER .*', "#define REPEATER_NUMBER $Number" -replace '^#define TIMER_MAC .*', "#define TIMER_MAC `"$TimerMac`""
if ($Xiao) { $to = $to -replace '^// (#define LIGHT_)', '$1' }
[IO.File]::WriteAllLines("$PSScriptRoot/PipRepeater/config.h", [string[]]$to)
"Repeater $Number is ready to upload. Its config.h holds your Wi-Fi password, so keep it private."
if (-not $TimerMac) { 'No TimerMac given: it will pass on Wi-Fi, but watering.local will not work from the house.' }
