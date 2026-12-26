# Compiles the real cycle.h (a C/C# common subset) and checks its timing rules.
$ErrorActionPreference = 'Stop'
$src = Get-Content "$PSScriptRoot\..\WateringTimer\cycle.h" -Raw
$src = $src -replace '#pragma once', '' -replace 'static inline', 'public static'
Add-Type -TypeDefinition "public static class Cycle {`n$src`n}"

$script:fails = 0; $script:count = 0
function Assert-Equal($name, $got, $want) {
  $script:count++
  if ($got -ne $want) { $script:fails++; "FAIL $name : got $got, want $want" }
}

# Brute force: every minute of the week, against an independent week-long model.
foreach ($w in @(@(360,420,127), @(1380,60,32), @(0,0,127), @(720,720,2), @(1439,0,64), @(0,1,1))) {
  $s, $e, $days = $w
  $len = if ($e -gt $s) { $e - $s } else { $e - $s + 1440 }
  $model = New-Object int[] 10080
  for ($m = 0; $m -lt 10080; $m++) { $model[$m] = -1 }
  for ($d = 0; $d -lt 7; $d++) {
    if ($days -band (1 -shl $d)) {
      for ($k = 0; $k -lt $len; $k++) { $model[($d * 1440 + $s + $k) % 10080] = $k * 60 }
    }
  }
  for ($m = 0; $m -lt 10080; $m++) {
    $got = [Cycle]::windowPosition([Math]::Floor($m / 1440), ($m % 1440) * 60, $days, $s, $e)
    Assert-Equal "window $s-$e days $days minute $m" $got $model[$m]
  }
}

# Exact second edges
Assert-Equal 'before start' ([Cycle]::windowPosition(1, 21599, 127, 360, 420)) -1
Assert-Equal 'last second'  ([Cycle]::windowPosition(1, 25199, 127, 360, 420)) 3599
Assert-Equal 'at end'       ([Cycle]::windowPosition(1, 25200, 127, 360, 420)) -1
foreach ($c in @(@(0,$true), @(29,$true), @(30,$false), @(929,$false), @(930,$true), @(-1,$false))) {
  Assert-Equal "cycle 30/900 at $($c[0])" ([Cycle]::cycleOpen($c[0], 30, 900)) $c[1]
}
Assert-Equal 'no off time'     ([Cycle]::cycleOpen(5000, 600, 0)) $true
Assert-Equal 'zero on time'    ([Cycle]::cycleOpen(5, 0, 900)) $false
Assert-Equal 'on zero bad'     ([Cycle]::cycleValid(0, 10, 14400)) $false
Assert-Equal 'on at limit'     ([Cycle]::cycleValid(14400, 10, 14400)) $true
Assert-Equal 'on over limit'   ([Cycle]::cycleValid(14401, 10, 14400)) $false
Assert-Equal '4h continuous'   ([Cycle]::windowValid(0, 240, 0, 14400)) $true
Assert-Equal '4h01 continuous' ([Cycle]::windowValid(0, 241, 0, 14400)) $false
Assert-Equal '24h continuous'  ([Cycle]::windowValid(0, 0, 0, 14400)) $false
Assert-Equal '24h cycled'      ([Cycle]::windowValid(0, 0, 900, 14400)) $true

# Moisture: calibrated dry 2500 mV, wet 1200 mV
foreach ($c in @(@(2500,0), @(1200,100), @(1850,50), @(2760,0), @(2761,-1), @(940,100), @(939,-1), @(0,-1), @(3300,-1))) {
  Assert-Equal "moisture $($c[0]) mV" ([Cycle]::moisturePercent($c[0], 2500, 1200)) $c[1]
}
Assert-Equal 'uncalibrated' ([Cycle]::moisturePercent(1500, 0, 0)) -1
Assert-Equal 'dry only'     ([Cycle]::moisturePercent(2500, 2500, 0)) -1
Assert-Equal 'reversed'     ([Cycle]::moisturePercent(1500, 1200, 2500)) -1
foreach ($was in $true, $false) {
  for ($p = -1; $p -le 100; $p++) {
    $want = if ($p -lt 0 -or $p -ge 55) { $false } elseif ($p -le 35) { $true } else { $was }
    Assert-Equal "thirsty $was $p" ([Cycle]::nextThirsty($was, $p, 35, 55)) $want
  }
  foreach ($c in @(@(-1,$false), @(23999,$false), @(24000,$was), @(30000,$was), @(30001,$true))) {
    Assert-Equal "harsh $was $($c[0])" ([Cycle]::nextHarsh($was, $c[0], 30000)) $c[1]
  }
}
foreach ($c in @(@(35,55,60,900,600,$true), @(35,37,60,900,600,$false), @(35,38,60,900,600,$true), @(0,55,60,900,600,$false),
    @(35,96,60,900,600,$false), @(35,55,1801,900,3600,$false), @(35,55,60,59,600,$false), @(35,55,60,900,59,$false), @(35,55,60,900,14401,$false))) {
  Assert-Equal "moisture settings $c" ([Cycle]::moistureValid($c[0], $c[1], $c[2], $c[3], $c[4], 14400)) $c[5]
}

# Drought: every hour of a 31-day month against a direct calendar check, 20:00 to 08:00
foreach ($days in 0, 72, 127) { foreach ($parity in 0, 1, 2) {
  for ($d = 1; $d -le 31; $d++) { for ($h = 0; $h -lt 24; $h++) {
    $dow = ($d + 2) % 7
    $want = [bool]($days -band (1 -shl $dow)) -and ($h -ge 20 -or $h -lt 8) -and
            ($parity -eq 0 -or ($parity -eq 1) -eq ($d % 2 -eq 1))
    Assert-Equal "drought days $days parity $parity date $d hour $h" ([Cycle]::droughtAllows($dow, $d, $h * 3600, $days, $parity, 1200, 480)) $want
  } }
} }
Assert-Equal 'drought last second' ([Cycle]::droughtAllows(1, 1, 28799, 127, 0, 1200, 480)) $true
Assert-Equal 'drought closes'      ([Cycle]::droughtAllows(1, 1, 28800, 127, 0, 1200, 480)) $false
Assert-Equal 'drought all day'     ([Cycle]::droughtAllows(1, 1, 43200, 127, 0, 0, 0)) $true

# Set times: every 10 minutes of the week, against a direct search backwards
foreach ($days in 0, 2, 72, 127) { foreach ($start in 0, 360, 1430) {
  for ($m = 0; $m -lt 10080; $m += 10) {
    $want = -1
    for ($k = 0; $k -lt 7; $k++) {
      if ($days -band (1 -shl $k)) {
        $ago = ((($m - ($k * 1440 + $start)) % 10080) + 10080) % 10080 * 60
        if ($want -lt 0 -or $ago -lt $want) { $want = $ago }
      }
    }
    Assert-Equal "since start days $days start $start at $m" ([Cycle]::secondsSinceStart([Math]::Floor($m / 1440), ($m % 1440) * 60, $days, $start)) $want
  }
} }
foreach ($drip in $true, $false) { foreach ($harsh in $true, $false) { foreach ($eve in $true, $false) {
  Assert-Equal "sun drip $drip harsh $harsh evening $eve" ([Cycle]::sunAllows($drip, $harsh, $eve)) ($drip -or ((-not $harsh) -and $eve))
} } }
foreach ($c in @(@(64799,$false), @(64800,$true), @(75599,$true), @(75600,$false))) {
  Assert-Equal "evening at $($c[0])" ([Cycle]::windowPosition(3, $c[0], 127, 1080, 1260) -ge 0) $c[1]
}
foreach ($c in @(@($false,31,$true), @($true,30,$true), @($true,24,$true), @($true,23,$false), @($false,30,$false), @($true,-1,$false))) {
  Assert-Equal "UV x10 $c" ([Cycle]::nextHarsh($c[0], $c[1], 30)) $c[2]
}
foreach ($c in @(@($false,-1,0), @($false,90,0), @($true,-1,2), @($true,35,0), @($true,36,1))) {
  Assert-Equal "dry check $c" ([Cycle]::dryCheck($c[0], $c[1], 35)) $c[2]
}
foreach ($c in @(@(32399,$false), @(32400,$true), @(71999,$true), @(72000,$false))) {
  Assert-Equal "assume harsh $($c[0])" ([Cycle]::assumeHarsh($c[0])) $c[1]
}

"$($script:count) checks, $($script:fails) failed"
exit [int]($script:fails -gt 0)
