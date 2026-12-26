# Compiles the real probes.h (a C/C# common subset) and checks the rules for Landmark soil probes.
$ErrorActionPreference = 'Stop'
$src = Get-Content "$PSScriptRoot\..\WateringTimer\probes.h" -Raw
$src = $src -replace '#pragma once', '' -replace 'static inline', 'public static'
Add-Type -TypeDefinition "public static class Probes {`n$src`n}"

$script:fails = 0; $script:count = 0
function Assert-Equal($name, $got, $want) {
  $script:count++
  if ($got -ne $want) { $script:fails++; "FAIL $name : got $got, want $want" }
}

# number, mV, battery
foreach ($c in @(@(1,0,0,$true), @(15,3300,100,$true), @(3,1500,255,$true), @(0,1500,50,$false), @(40,1500,50,$true), @(41,1500,50,$false),
                 @(1,-1,50,$false), @(1,3301,50,$false), @(1,1500,101,$false), @(1,1500,254,$false), @(1,1500,-1,$false))) {
  Assert-Equal "valid $($c[0]) $($c[1]) $($c[2])" ([Probes]::probeReportValid($c[0], $c[1], $c[2])) $c[3]
}

# now, readAt: good for 50 minutes
foreach ($c in @(@(100,-1,$false), @(100,100,$true), @(2500,100,$true), @(3100,100,$true), @(3101,100,$false),
                 @(3700,100,$false), @(100,101,$false), @(2000000000,100,$false))) {
  Assert-Equal "fresh now $($c[0]) read $($c[1])" ([Probes]::probeFresh($c[0], $c[1])) $c[2]
}

# readAt, closedAt, soak
foreach ($c in @(@(-1,-1,900,$false), @(5,-1,900,$true), @(1000,1000,900,$false), @(1899,1000,900,$false),
                 @(1900,1000,900,$true), @(500,1000,900,$false), @(-1,1000,0,$false), @(1000,1000,0,$true))) {
  Assert-Equal "settled read $($c[0]) closed $($c[1]) soak $($c[2])" ([Probes]::probeSettled($c[0], $c[1], $c[2])) $c[3]
}

Assert-Equal 'same board'        ([Probes]::probeClash($true, 7, 7)) $false
Assert-Equal 'second board'      ([Probes]::probeClash($true, 7, 8)) $true
Assert-Equal 'replaced old one'  ([Probes]::probeClash($false, 7, 8)) $false

Assert-Equal 'next report'       ([Probes]::probeCountNew($true, 7, 8)) $true
Assert-Equal 'same report again' ([Probes]::probeCountNew($true, 7, 7)) $false
Assert-Equal 'old recording'     ([Probes]::probeCountNew($true, 7, 3)) $false
Assert-Equal 'swapped board'     ([Probes]::probeCountNew($false, 7, 1)) $true

"$script:count checks, $script:fails failed"
if ($script:fails) { exit 1 }
