# Builds Pip's Android app (Pip.apk) with no Android Studio: just Java and Android's command-line tools.
#   powershell -ExecutionPolicy Bypass -File build-apk.ps1
# Re-run it after changing Pip's page, jokes, outfits, Q20 brain or Hangman words.
param([string]$Root = "$HOME\pip-android-build", [string]$Out = (Join-Path ([Environment]::GetFolderPath('Desktop')) 'Pip.apk'))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing, System.IO.Compression, System.IO.Compression.FileSystem
$here = $PSScriptRoot; $buddy = Split-Path $here -Parent
$env:JAVA_HOME = (Get-ChildItem "$Root\jdk-extract" -Directory | Select-Object -First 1).FullName
$env:Path = "$env:JAVA_HOME\bin;$env:Path"
$bt = "$Root\sdk\build-tools\34.0.0"; $androidJar = "$Root\sdk\platforms\android-34\android.jar"
$work = "$Root\work"
Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$work\assets", "$work\res\drawable-nodpi", "$work\classes", "$work\dex" | Out-Null
function Run($exe, [string[]]$argList) { & $exe @argList; if ($LASTEXITCODE) { throw "$(Split-Path $exe -Leaf) failed ($LASTEXITCODE)" } }

# 1. Pip's page with all his data bundled in, so the app works without the PC
$js = { param($text) (ConvertTo-Json -InputObject ([string]$text) -Compress).Replace('</', '<\/') }   # [string]: plain text, not Get-Content's extra details
$festive = (Get-Content "$buddy\pip-festive.json" -Raw -Encoding UTF8 | ConvertFrom-Json) | ConvertTo-Json -Depth 8 -Compress
$q20 = (Get-Content "$buddy\pip-q20.json" -Raw -Encoding UTF8 | ConvertFrom-Json) | ConvertTo-Json -Depth 8 -Compress
$data = "<script>window.PIP_LOCAL = { festive: $($festive.Replace('</', '<\/')), q20: $($q20.Replace('</', '<\/')), hangman: $(& $js (Get-Content "$buddy\pip-hangman.txt" -Raw -Encoding UTF8)), jokes: $(& $js (Get-Content "$buddy\pip-jokes.txt" -Raw -Encoding UTF8)) };</script>"
$page = Get-Content "$buddy\pip-phone.html" -Raw -Encoding UTF8
$at = $page.IndexOf('<script>'); if ($at -lt 0) { throw 'no <script> in pip-phone.html' }
$page = $page.Substring(0, $at) + $data + "`n" + $page.Substring($at)
[IO.File]::WriteAllText("$work\assets\index.html", $page, (New-Object Text.UTF8Encoding $false))
Copy-Item "$buddy\pip-jokes.txt" "$work\assets\"        # the home-screen widget tells jokes too
Copy-Item "$buddy\pip-gadgets.json" "$work\assets\"     # gadget signatures for Pip-Guard (from SquachWatch-CYD, GPL-3.0)
Copy-Item "$here\res\*" "$work\res\" -Recurse -Force     # widget layout, shapes and settings

# 2. app icon: Pip on a blue sky
$size = 192; $cell = 8
$bmp = New-Object System.Drawing.Bitmap $size, $size
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.Clear([System.Drawing.Color]::FromArgb(255, 159, 216, 245))
$fill = { param($x, $y, $hex) $c = [System.Drawing.ColorTranslator]::FromHtml("#$hex"); $br = New-Object System.Drawing.SolidBrush $c; $g.FillRectangle($br, $x * $cell, $y * $cell, $cell, $cell); $br.Dispose() }
$circles = @(@(11,9,6.2), @(5.5,11,4.3), @(16.5,11,4.3), @(14,6,4.2), @(8,6.5,3.6))
$inM = { param($x, $y) if ($y -lt 0 -or $y -gt 14 -or $x -lt 0 -or $x -gt 21) { return $false }; foreach ($c in $circles) { if ([Math]::Pow($x + 0.5 - $c[0], 2) + [Math]::Pow($y + 0.5 - $c[1], 2) -le $c[2] * $c[2]) { return $true } }; $false }
$ox = 1; $oy = 4
for ($y = 0; $y -le 14; $y++) { for ($x = 0; $x -le 21; $x++) {
    if (-not (& $inM $x $y)) { continue }
    $edge = -not (& $inM ($x-1) $y) -or -not (& $inM ($x+1) $y) -or -not (& $inM $x ($y-1)) -or -not (& $inM $x ($y+1))
    & $fill ($x + $ox) ($y + $oy) $(if ($edge) { '4fa87e' } elseif ($x -lt 12 -and $y -lt 10 -and (-not (& $inM $x ($y-2)) -or -not (& $inM ($x-2) $y))) { '93dcb7' } else { '6cc79a' })
}}
foreach ($pt in @(@(7,9),@(8,9),@(7,10),@(8,10),@(13,9),@(14,9),@(13,10),@(14,10),@(9,11),@(13,11),@(10,12),@(11,12),@(12,12),@(7,15),@(8,15),@(13,15),@(14,15))) { & $fill ($pt[0] + $ox) ($pt[1] + $oy) '2b5d46' }
$g.Dispose(); $bmp.Save("$work\res\drawable-nodpi\ic_launcher.png", [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()

# 3. compile resources, link the manifest and assets
Run "$bt\aapt2.exe" @('compile', '--dir', "$work\res", '-o', "$work\res.zip")
Run "$bt\aapt2.exe" @('link', '-o', "$work\base.apk", '-I', $androidJar, '--manifest', "$here\AndroidManifest.xml", '-A', "$work\assets", '--java', "$work\gen",
    '--min-sdk-version', '24', '--target-sdk-version', '34', '--version-code', '10', '--version-name', '1.9', "$work\res.zip")

# 4. compile the Java wrapper and convert it for Android
Run "$env:JAVA_HOME\bin\javac.exe" (@('-nowarn', '-source', '8', '-target', '8', '-bootclasspath', $androidJar, '-d', "$work\classes") + @(Get-ChildItem $here, "$work\gen" -Filter *.java -Recurse | ForEach-Object { $_.FullName }))
$classFiles = @(Get-ChildItem "$work\classes" -Recurse -Filter *.class | ForEach-Object { $_.FullName })
Run "$bt\d8.bat" (@('--lib', $androidJar, '--min-api', '24', '--output', "$work\dex") + $classFiles)

# 5. add the code to the package, align and sign it
$zip = [IO.Compression.ZipFile]::Open("$work\base.apk", 'Update')
[void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, "$work\dex\classes.dex", 'classes.dex')
$zip.Dispose()
Run "$bt\zipalign.exe" @('-f', '-p', '4', "$work\base.apk", "$work\aligned.apk")
$ks = "$Root\pip-signing.keystore"   # your own signing key for Pip (keep it to install updates over the top)
if (-not (Test-Path $ks)) {
    Run "$env:JAVA_HOME\bin\keytool.exe" @('-genkeypair', '-keystore', $ks, '-alias', 'pip', '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-storepass', 'pip-buddy', '-keypass', 'pip-buddy', '-dname', 'CN=Pip Buddy')
}
Run "$bt\apksigner.bat" @('sign', '--ks', $ks, '--ks-pass', 'pass:pip-buddy', '--key-pass', 'pass:pip-buddy', '--out', $Out, "$work\aligned.apk")
Run "$bt\apksigner.bat" @('verify', $Out)
"Built $Out ($([Math]::Round((Get-Item $Out).Length / 1KB)) KB)"
