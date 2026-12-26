# Builds WateringTimer.apk. Needs JDK 17 and Android SDK platform 34 / build-tools 34.0.0.
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$sdk = Join-Path $env:LOCALAPPDATA 'Android\Sdk'
$bt = Join-Path $sdk 'build-tools\34.0.0'
$jar = Join-Path $sdk 'platforms\android-34\android.jar'
$jdk = (Get-ChildItem 'C:\Program Files\Microsoft' -Directory -Filter 'jdk-17*' | Select-Object -Last 1).FullName
if (-not $jdk -or -not (Test-Path $jar) -or -not (Test-Path "$bt\aapt2.exe")) { throw 'JDK or Android SDK missing' }
$env:JAVA_HOME = $jdk
$env:Path = "$jdk\bin;$env:Path"
function Test-Step($name) { if ($LASTEXITCODE -ne 0) { throw "$name failed ($LASTEXITCODE)" } }

$work = Join-Path $env:TEMP ('watering-build-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory "$work\gen", "$work\classes", "$work\dex" | Out-Null
try {
  Copy-Item "$here\res" "$work\res" -Recurse
  New-Item -ItemType Directory "$work\res\drawable" -Force | Out-Null
  Copy-Item "$here\..\icon.png" "$work\res\drawable\icon.png"
  & "$bt\aapt2.exe" compile --dir "$work\res" -o "$work\res.zip"; Test-Step 'aapt2 compile'
  & "$bt\aapt2.exe" link -o "$work\app.apk" -I $jar --manifest "$here\AndroidManifest.xml" --java "$work\gen" `
    --min-sdk-version 26 --target-sdk-version 34 --version-code 1 --version-name 1.0 "$work\res.zip"; Test-Step 'aapt2 link'
  $java = @(Get-ChildItem "$here\src", "$work\gen" -Recurse -Filter *.java | ForEach-Object FullName)
  & javac --release 8 -encoding UTF-8 -Xlint:-options -classpath $jar -d "$work\classes" $java; Test-Step 'javac'
  $classes = @(Get-ChildItem "$work\classes" -Recurse -Filter *.class | ForEach-Object FullName)
  & "$bt\d8.bat" --release --min-api 26 --lib $jar --output "$work\dex" $classes; Test-Step 'd8'
  Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
  $zip = [IO.Compression.ZipFile]::Open("$work\app.apk", 'Update')
  [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, "$work\dex\classes.dex", 'classes.dex')
  $zip.Dispose()
  & "$bt\zipalign.exe" -f 4 "$work\app.apk" "$work\aligned.apk"; Test-Step 'zipalign'

  # The signing key lives outside the project, so backups and copies never include it.
  # Keep this folder: Android only accepts updates signed with the same key.
  $keys = Join-Path $HOME '.watering-timer'
  if (-not (Test-Path "$keys\sign.p12")) {
    New-Item -ItemType Directory $keys -Force | Out-Null
    $pass = [guid]::NewGuid().ToString('N') + [guid]::NewGuid().ToString('N')
    [IO.File]::WriteAllText("$keys\sign.pass", $pass)
    & keytool -genkeypair -keystore "$keys\sign.p12" -storetype PKCS12 -storepass:file "$keys\sign.pass" `
      -alias app -keyalg RSA -keysize 3072 -validity 10950 -dname 'CN=Watering timer'; Test-Step 'keytool'
  }
  & "$bt\apksigner.bat" sign --ks "$keys\sign.p12" --ks-pass "file:$keys\sign.pass" --out "$here\WateringTimer.apk" "$work\aligned.apk"; Test-Step 'apksigner'
  & "$bt\apksigner.bat" verify --verbose "$here\WateringTimer.apk"; Test-Step 'verify'
  Remove-Item "$here\WateringTimer.apk.idsig" -ErrorAction SilentlyContinue
  & "$bt\aapt2.exe" dump badging "$here\WateringTimer.apk" | Select-String '^package|sdkVersion|targetSdk|permission|launchable'
} finally {
  Remove-Item $work -Recurse -Force
}
