# Compiles the real rules.h (a C/C# common subset) and checks how repeaters choose what to join.
$ErrorActionPreference = 'Stop'
$src = Get-Content "$PSScriptRoot/../PipRepeater/rules.h" -Raw
$src = $src -replace '#pragma once', '' -replace 'static inline', 'public static'
Add-Type -TypeDefinition "public static class Rules {`n$src`n}"

$script:fails = 0; $script:count = 0
function Assert-Equal($name, $got, $want) {
  $script:count++
  if ($got -ne $want) { $script:fails++; "FAIL $name : got $got, want $want" }
}

# is A better than B: A is a repeater, A's signal, B is a repeater, B's signal
foreach ($c in @(@($false,-60,$false,-70,$true), @($false,-70,$false,-60,$false), @($false,-72,$true,-40,$true), @($true,-40,$false,-72,$false),
                 @($false,-73,$true,-60,$false), @($true,-60,$false,-73,$true), @($true,-60,$true,-65,$true), @($false,-80,$true,-85,$true))) {
  Assert-Equal "better $($c[0..3])" ([Rules]::betterParent($c[0], $c[1], $c[2], $c[3])) $c[4]
}
Assert-Equal 'house address'    ([Rules]::hopOf(192, 168, 0)) 0
Assert-Equal 'first repeater'   ([Rules]::hopOf(10, 77, 1)) 1
Assert-Equal 'other 10 network' ([Rules]::hopOf(10, 0, 3)) 0
Assert-Equal 'too soon'         ([Rules]::mayJoinPip(59)) $false
Assert-Equal 'quiet enough'     ([Rules]::mayJoinPip(60)) $true
# When the first one loses the house, the whole line stops one after another. All must be off before any may join a repeater.
Assert-Equal 'line goes quiet'  ([Rules]::maxHops() * [Rules]::lostSec() -lt [Rules]::quietSec()) $true
foreach ($c in @(@(-50,4), @(-60,4), @(-61,3), @(-68,2), @(-75,2), @(-76,1))) { Assert-Equal "bars $($c[0])" ([Rules]::signalBars($c[0])) $c[1] }
foreach ($c in @(@(100,-1,$false), @(100,100,$true), @(135,100,$true), @(136,100,$false), @(99,100,$false))) {
  Assert-Equal "news $($c[0]) $($c[1])" ([Rules]::newsFresh($c[0], $c[1])) $c[2]
}
Assert-Equal 'timer port'       ([Rules]::portOf(0)) 80
Assert-Equal 'last port'        ([Rules]::portOf(15)) 8095

"$script:count checks, $script:fails failed"
if ($script:fails) { exit 1 }
