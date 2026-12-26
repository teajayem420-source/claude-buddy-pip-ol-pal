# Compiles the real keys.h against fake storage that can fail, then "restarts" it.
$ErrorActionPreference = 'Stop'
$src = Get-Content "$PSScriptRoot\..\WateringTimer\keys.h" -Raw
$src = $src -replace '#pragma once', '' -replace 'static inline', 'public static' -replace '(?m)^static ', 'public static '
Add-Type -TypeDefinition @"
using System;
public static class Keys {
  public static string Rec = "", LSes = "", LWid = "", LPip = "", LMark = "", Mark = "0000abcd";
  public static bool FailWrite, FailErase, FailLegacy, Garble; static int seed = 0;
  static string markText() { return Mark; }
  static string randomKey() { seed++; return seed.ToString("x32"); }
  static bool storeWrite(string r) { if (FailWrite) return false; Rec = Garble ? r.Substring(1) : r; return true; }
  static string storeRead() { return Rec; }
  static void storeErase() { if (!FailErase) Rec = ""; }
  static bool legacyExists() { return LSes != "" || LWid != "" || LPip != ""; }
  static bool legacyRemove() { if (!FailLegacy) { LSes = LWid = LPip = LMark = ""; } return !legacyExists(); }
  static bool legacyLoad() { if (LSes.Length != 32 || LWid.Length != 32 || LMark != Mark) return false; session = LSes; widgetKey = LWid; pipKey = LPip; return true; }
  static int textLen(string s) { return s.Length; }
  static string textPart(string s, int at, int n) { return s.Substring(at, n); }
  public static void Restart() { session = widgetKey = pipKey = ""; keysDirty = false; keysLoad(); }
  public static void Wipe() { Rec = LSes = LWid = LPip = LMark = ""; Mark = "0000abcd"; FailWrite = FailErase = FailLegacy = Garble = false; Restart(); }
$src
}
"@
$script:fails = 0; $script:count = 0
function Assert($name, $ok) { $script:count++; if (-not $ok) { $script:fails++; "FAIL $name" } }
$K = [Keys]

# Normal use
$K::Wipe(); Assert 'off by default' ($K::pipKey -eq '')
$s = $K::session; $w = $K::widgetKey; $K::Restart()
Assert 'sign-in and widget key survive restart' ($K::session -eq $s -and $K::widgetKey -eq $w)
Assert 'turn on' ($K::keysPipOn()); $p = $K::pipKey
Assert 'key is 32 and separate' ($p.Length -eq 32 -and $p -ne $s -and $p -ne $w)
$K::Restart(); Assert 'pip key survives restart' ($K::pipKey -eq $p)
Assert 'turning on again keeps the key' ($K::keysPipOn() -and $K::pipKey -eq $p)
Assert 'turn off' ($K::keysPipOff()); $K::Restart()
Assert 'off after restart, sign-ins kept' ($K::pipKey -eq '' -and $K::session -eq $s -and $K::widgetKey -eq $w)
[void]$K::keysPipOn(); Assert 'sign out all' ($K::keysRenew()); $K::Restart()
Assert 'all three replaced' ($K::session -ne $s -and $K::widgetKey -ne $w -and $K::pipKey -eq '')

# Every mix of failures, for both ways of revoking
foreach ($how in 'off', 'signout') { foreach ($n in 0..15) {
  $K::Wipe(); [void]$K::keysPipOn(); $p = $K::pipKey; $s = $K::session; $w = $K::widgetKey
  $K::FailWrite = [bool]($n -band 1); $K::FailErase = [bool]($n -band 2); $K::Garble = [bool]($n -band 4); $K::FailLegacy = [bool]($n -band 8)
  $said = if ($how -eq 'off') { $K::keysPipOff() } else { $K::keysRenew() }
  Assert "$how $n dead at once" ($K::pipKey -ne $p)
  $dirty = $K::keysDirty; $K::FailWrite = $K::FailErase = $K::Garble = $K::FailLegacy = $false
  $rec = $K::Rec; $now = $K::session; $noww = $K::widgetKey
  $K::Restart(); $back = $K::pipKey -eq $p -or ($how -eq 'signout' -and ($K::session -eq $s -or $K::widgetKey -eq $w))
  Assert "$how $n success is never a lie" (-not ($said -and $back))
  if ($back) { Assert "$how $n returns only if write and erase both failed" (($n -band 3) -eq 3) }
  if ($dirty) { # no restart: loop() retries once storage recovers
    $K::Rec = $rec; $K::session = $now; $K::widgetKey = $noww; $K::pipKey = ''
    Assert "$how $n retry works" ($K::keysRevoke() -and -not $K::keysDirty)
    $K::Restart(); Assert "$how $n stays dead after retry" ($K::pipKey -eq '' -and $K::session -eq $now)
  }
} }

# Turning on with failing storage
foreach ($n in 1, 2, 3) {
  $K::Wipe(); $K::FailWrite = [bool]($n -band 1); $K::Garble = [bool]($n -band 2)
  Assert "on fails cleanly $n" (-not $K::keysPipOn() -and $K::pipKey -eq '')
  $K::FailWrite = $K::Garble = $false; $K::Restart(); Assert "still off $n" ($K::pipKey -eq '')
}

# Password change, even when nothing can be saved or erased
$K::Wipe(); [void]$K::keysPipOn(); $p = $K::pipKey; $s = $K::session; $w = $K::widgetKey
$K::FailWrite = $K::FailErase = $true; $K::Mark = '0000beef'
foreach ($i in 1, 2) { $K::Restart(); Assert "password change $i" ($K::pipKey -eq '' -and $K::session -ne $s -and $K::widgetKey -ne $w) }

# Damaged record
foreach ($bad in 'x', ('0000abcd' + 'a' * 63), ('0000abcd' + 'a' * 97), ('ffffffff' + 'a' * 64)) {
  $K::Wipe(); $K::Rec = $bad; $K::Restart()
  Assert "damaged $($bad.Length)" ($K::session.Length -eq 32 -and $K::session -notmatch 'aaaa' -and $K::pipKey -eq '')
}

# Upgrade from the build now on the board
function Set-Legacy { $K::Wipe(); $K::Rec = ''; $K::LSes = 's' * 32; $K::LWid = 'w' * 32; $K::LPip = 'p' * 32; $K::LMark = $K::Mark }
Set-Legacy; $K::Restart(); Assert 'upgrade keeps all keys' ($K::session -eq 's' * 32 -and $K::widgetKey -eq 'w' * 32 -and $K::pipKey -eq 'p' * 32)
$K::Restart(); Assert 'and keeps them again' ($K::session -eq 's' * 32 -and $K::LSes -eq '')
foreach ($n in 0..7) {
  Set-Legacy; $K::FailWrite = [bool]($n -band 1); $K::FailErase = [bool]($n -band 2); $K::FailLegacy = [bool]($n -band 4)
  $K::Restart(); $said = $K::keysRenew(); $K::FailWrite = $K::FailErase = $K::FailLegacy = $false; $K::Restart()
  Assert "upgrade then sign out $n" (-not ($said -and ($K::session -eq 's' * 32 -or $K::pipKey -eq 'p' * 32)))
}
# Old separate keys that cannot be removed must not be reported as gone: if the
# record were ever lost, they would come back.
Set-Legacy; $K::Restart(); $K::LSes = 's' * 32; $K::LWid = 'w' * 32; $K::LPip = 'p' * 32; $K::LMark = $K::Mark
$K::FailLegacy = $true; $said = $K::keysRenew(); $K::Rec = ''; $K::Restart()
Assert 'stuck old keys are reported' (-not ($said -and $K::pipKey -eq 'p' * 32))
"$($script:count) key checks, $($script:fails) failed"
exit [int]($script:fails -gt 0)
