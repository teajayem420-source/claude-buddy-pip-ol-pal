# Compiles the real climate.h (a C/C# common subset) and checks fan, heater, light and sensor rules.
$ErrorActionPreference = 'Stop'
$src = Get-Content "$PSScriptRoot\..\WateringTimer\climate.h" -Raw
$src = $src -replace '#pragma once', '' -replace 'static inline', 'public static'
Add-Type -TypeDefinition @"
public static class Climate {
$src
}
// Bosch's separate whole-number version of the same formulas, to check ours against.
public static class Bosch {
  public static int Temp(int adc, int t1, int t2, int t3) {  // C x 100
    long a = (adc >> 3) - ((long)t1 << 1), b = (a * t2) >> 11, c = ((a >> 1) * (a >> 1)) >> 12;
    c = (c * ((long)t3 << 4)) >> 14;
    return (int)(((b + c) * 5 + 128) >> 8);
  }
  public static int Hum(int adc, int ts, int h1, int h2, int h3, int h4, int h5, int h6, int h7) {  // % x 1000
    long a = adc - h1 * 16 - (((long)ts * h3 / 100) >> 1);
    long b = ((long)h2 * (((long)ts * h4 / 100) + (((ts * ((long)ts * h5 / 100)) >> 6) / 100) + (1 << 14))) >> 10;
    long c = a * b, d = (((long)h6 << 7) + (long)ts * h7 / 100) >> 4;
    long e = ((c >> 14) * (c >> 14)) >> 10;
    long r = (((c + ((d * e) >> 1)) >> 10) * 1000) >> 12;
    return (int)(r < 0 ? 0 : r > 100000 ? 100000 : r);
  }
  public static long Press(int adc, int fine, int p1, int p2, int p3, int p4, int p5, int p6, int p7, int p8, int p9, int p10) {  // Pa
    long a = (fine >> 1) - 64000, b = ((((a >> 2) * (a >> 2)) >> 11) * p6) >> 2;
    b = ((b + ((a * p5) << 1)) >> 2) + ((long)p4 << 16);
    a = ((((((a >> 2) * (a >> 2)) >> 13) * (p3 << 5)) >> 3) + ((p2 * a) >> 1)) >> 18;
    a = ((32768 + a) * p1) >> 15;
    long p = (1048576L - adc - (b >> 12)) * 3125;
    p = p >= 1073741824 ? (p / a) << 1 : (p << 1) / a;
    long q = p >> 8;
    return p + (((p9 * (((p >> 3) * (p >> 3)) >> 13)) >> 12) + (((p >> 2) * p8) >> 13) + ((q * q * q * p10) >> 17) + (p7 << 7) >> 4);
  }
  static readonly long[] T1 = { 2147483647, 2147483647, 2147483647, 2147483647, 2147483647, 2126008810, 2147483647, 2130303777,
    2147483647, 2147483647, 2143188679, 2136746228, 2147483647, 2126008810, 2147483647, 2147483647 };
  static readonly long[] T2 = { 4096000000, 2048000000, 1024000000, 512000000, 255744255, 127110228, 64000000, 32258064,
    16016016, 8000000, 4000000, 2000000, 1000000, 500000, 250000, 125000 };
  public static long Gas(int adc, int r, int sw) {  // ohm
    long a = ((1340 + 5L * sw) * T1[r]) >> 16, b = ((long)adc << 15) - 16777216 + a;
    return (((T2[r] * a) >> 9) + (b >> 1)) / b;
  }
  public static int Heat(int target, int amb, int g1, int g2, int g3, int range, int val) {
    long a = ((long)amb * g3 / 1000) * 256, b = (g1 + 784L) * ((((g2 + 154009L) * target * 5) / 100 + 3276800) / 10);
    return (int)((((a + b / 2) / (range + 4) / (131 * val + 65536) - 250) * 34 + 50) / 100);
  }
}
"@
$script:fails = 0; $script:count = 0
function Assert($name, $ok) { $script:count++; if (-not $ok) { $script:fails++; "FAIL $name" } }
$C = [Climate]

# Fan: limits 28.0 C and 70%
Assert 'warm starts it' ($C::nextFan($false, 280, 50, 280, 70))
Assert 'humid starts it' ($C::nextFan($false, 200, 70, 280, 70))
Assert 'cool and dry stays off' (-not $C::nextFan($false, 279, 69, 280, 70))
Assert 'keeps running until cooler' ($C::nextFan($true, 266, 50, 280, 70))
Assert 'keeps running until drier' ($C::nextFan($true, 200, 66, 280, 70))
Assert 'stops when both are down' (-not $C::nextFan($true, 265, 65, 280, 70))
Assert 'cool does not hide humid' ($C::nextFan($true, 100, 90, 280, 70))
foreach ($t in -100..450) { foreach ($h in 0, 64, 65, 66, 69, 70, 100) {
  $off = $C::nextFan($false, $t, $h, 280, 70); $on = $C::nextFan($true, $t, $h, 280, 70)
  if ($off -ne ($t -ge 280 -or $h -ge 70) -or $on -ne ($t -gt 265 -or $h -gt 65)) { Assert "fan $t $h" $false }
  $script:count++
} }

# Heater: on at 15.0 C, off at 16.5 C
foreach ($was in $false, $true) { foreach ($t in -300..600) {
  $want = $t -le 150 -or ($was -and $t -lt 165)
  if ($C::nextHeat($was, $true, $t, 150) -ne $want -or $C::nextHeat($was, $false, $t, 150)) { Assert "heat $was $t" $false }
  $script:count++
} }
Assert "fan limit 3 C above is fine" ($C::heatValid(150, 180))
Assert "closer is refused" (-not $C::heatValid(150, 179))
Assert "heater limits" ($C::heatValid(10, 280) -and $C::heatValid(300, 330) -and -not $C::heatValid(9, 280) -and -not $C::heatValid(301, 400))
# Dry air, closest allowed limits, any temperature path: heat and fan never run together.
$fan = $false; $heat = $false; $rnd = New-Object Random 7; $t = 165
foreach ($n in 1..20000) {
  $t = [Math]::Max(50, [Math]::Min(300, $t + $rnd.Next(-9, 10)))
  $fan = $C::nextFan($fan, $t, 30, 180, 70); $heat = $C::nextHeat($heat, $true, $t, 150)
  if ($fan -and $heat) { Assert "fan and heater together at $t" $false }; $script:count++
}
Assert "dead sensor, warm: fan" ($C::fanWithoutSensor($true, $false) -and $C::fanWithoutSensor($false, $true))
Assert "dead sensor, cold with heater: no fan" (-not $C::fanWithoutSensor($true, $true))

# Grow light: off at 20000, back at 10000
Assert 'bright stops lamp' ($C::nextBright($false, 20000, 20000, 10000))
Assert 'between, stays on' (-not $C::nextBright($false, 15000, 20000, 10000))
Assert 'between, stays off' ($C::nextBright($true, 15000, 20000, 10000))
Assert 'dark brings it back' (-not $C::nextBright($true, 10000, 20000, 10000))
Assert 'no reading follows hours' (-not $C::nextBright($true, -1, 20000, 10000))

# Modes
Assert 'off wins' (-not $C::outputOn(0, $true))
Assert 'auto follows' ($C::outputOn(1, $true) -and -not $C::outputOn(1, $false))
Assert 'always on' ($C::outputOn(2, $false))

# Settings limits
Assert 'defaults valid' ($C::climateValid(280, 70, 360, 1200, 20000, 10000))
foreach ($bad in @(49,70,0,0,20000,10000), @(501,70,0,0,20000,10000), @(280,19,0,0,20000,10000), @(280,96,0,0,20000,10000),
                 @(280,70,-1,0,20000,10000), @(280,70,0,1440,20000,10000), @(280,70,0,0,99,10), @(280,70,0,0,100001,10),
                 @(280,70,0,0,20000,16001), @(280,70,0,0,20000,20000), @(280,70,0,0,20000,-1)) {
  Assert "refused $bad" (-not $C::climateValid($bad[0], $bad[1], $bad[2], $bad[3], $bad[4], $bad[5]))
}

# Sensor formulas against Bosch's whole-number version, over several made-up calibrations
$worstT = 0; $worstH = 0; $low = 999; $high = -999
foreach ($k in @(26000,26400,3,780,1010,0,45,20,120,-100), @(26150,26200,-5,800,1030,2,40,25,110,-90), @(25800,26500,10,760,990,-3,50,15,130,-110)) {
  for ($adc = 420000; $adc -le 560000; $adc += 5000) {
    $t = $C::bmeTemp($adc, $k[0], $k[1], $k[2]); $ti = [Bosch]::Temp($adc, $k[0], $k[1], $k[2])
    $worstT = [Math]::Max($worstT, [Math]::Abs($t - $ti / 100)); $low = [Math]::Min($low, $t); $high = [Math]::Max($high, $t)
    for ($ha = 12000; $ha -le 34000; $ha += 1000) {
      $h = $C::bmeHum($ha, $t, $k[3], $k[4], $k[5], $k[6], $k[7], $k[8], $k[9])
      $hi = [Bosch]::Hum($ha, $ti, $k[3], $k[4], $k[5], $k[6], $k[7], $k[8], $k[9]) / 1000
      $worstH = [Math]::Max($worstH, [Math]::Abs($h - $hi)); Assert "humidity range $ha" ($h -ge 0 -and $h -le 100)
    }
  }
}
Assert "temperature matches (worst $worstT C)" ($worstT -lt 0.05)
Assert "humidity matches (worst $worstH %)" ($worstH -lt 0.5)
Assert "covers real temperatures ($low to $high)" ($low -lt 5 -and $high -gt 35)

# Pressure, gas and gas heater against Bosch's whole-number versions
$worstP = 0; $seen = 0
foreach ($k in @(36500,-10400,88,7000,-130,30,40,-1200,-2300,30), @(35900,-10250,88,9200,-60,30,28,-600,-2600,30)) {
  foreach ($temp in -10, 5, 22, 40) { for ($adc = 250000; $adc -le 600000; $adc += 5000) {
    $p = $C::bmePress($adc, $temp, $k[0], $k[1], $k[2], $k[3], $k[4], $k[5], $k[6], $k[7], $k[8], $k[9])
    if ($p -lt 300 -or $p -gt 1100) { continue }
    $i = [Bosch]::Press($adc, $temp * 5120, $k[0], $k[1], $k[2], $k[3], $k[4], $k[5], $k[6], $k[7], $k[8], $k[9]) / 100
    $worstP = [Math]::Max($worstP, [Math]::Abs($p - $i)); $seen++; $script:count++
  } }
}
Assert "pressure matches over $seen points (worst $worstP hPa)" ($worstP -lt 0.5 -and $seen -gt 100)
$worstG = 0
foreach ($sw in -8, 0, 7) { foreach ($r in 0..15) { foreach ($adc in 100, 400, 512, 700, 1023) {
  $g = $C::bmeGas($adc, $r, $sw, $false) * 1000; $i = [Bosch]::Gas($adc, $r, $sw)
  $worstG = [Math]::Max($worstG, [Math]::Abs($g - $i) / $g); $script:count++
} } }
Assert "gas matches (worst $worstG)" ($worstG -lt 0.005)
# Bosch's whole-number version barely uses room temperature, so the two only meet at 0 C.
# Our decimal version does use it: check that it adds a few steps at most.
foreach ($amb in 0, -10, 25, 45) { foreach ($k in @(-30,-11000,20,1,40), @(-60,-5000,20,0,-20), @(20,-14000,20,3,90)) {
  $h = $C::bmeHeat(320, $amb, $k[0], $k[1], $k[2], $k[3], $k[4]); $i = [Bosch]::Heat(320, $amb, $k[0], $k[1], $k[2], $k[3], $k[4])
  Assert "gas heater $h against $i" ([Math]::Abs($h - $i) -le $(if ($amb) { 4 } else { 1 }) -and $h -gt 0 -and $h -lt 255)
} }
"$($script:count) climate checks, $($script:fails) failed"
exit [int]($script:fails -gt 0)
