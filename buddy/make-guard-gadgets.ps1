# Builds pip-gadgets.json (what surveillance gadgets look like over the air) for Pip Guard,
# from the watch's copy of SquachWatch-CYD's signature tables (watch\PipWatch\signatures.cpp, GPL-3.0).
# Run it again after updating signatures.cpp.
$src = Join-Path $PSScriptRoot 'watch\PipWatch\signatures.cpp'
$out = Join-Path $PSScriptRoot 'pip-gadgets.json'
$c = [IO.File]::ReadAllText($src)

function Get-Table($name) {
    $m = [regex]::Match($c, "$name\[\]\s*=\s*\{(.*?)\n\};", 'Singleline')
    if (-not $m.Success) { throw "table $name not found" }
    ($m.Groups[1].Value -split "`n" | ForEach-Object { ($_ -replace '//.*$', '').Trim() } | Where-Object { $_ }) -join "`n"
}

$oui = foreach ($m in [regex]::Matches((Get-Table 'kOuiTable'), '\{\{0x([0-9A-Fa-f]{2}),\s*0x([0-9A-Fa-f]{2}),\s*0x([0-9A-Fa-f]{2})\},\s*"([^"]*)",\s*DetectionType::(\w+),\s*Confidence::(\w+)_CONF\}')) {
    [ordered]@{ p = ($m.Groups[1..3] | ForEach-Object { $_.Value.ToUpper() }) -join ':'; name = $m.Groups[4].Value; type = $m.Groups[5].Value; conf = $m.Groups[6].Value }
}
$uuid = foreach ($m in [regex]::Matches((Get-Table 'kUuidTable'), '\{0x([0-9A-Fa-f]{4}),\s*"([^"]*)",\s*DetectionType::(\w+)\}')) {
    [ordered]@{ id = [Convert]::ToInt32($m.Groups[1].Value, 16); name = $m.Groups[2].Value; type = $m.Groups[3].Value }
}
$names = foreach ($m in [regex]::Matches((Get-Table 'kBtClassicNames'), '\{"([^"]*)",\s*DetectionType::(\w+)\}')) {
    [ordered]@{ name = $m.Groups[1].Value; type = $m.Groups[2].Value }
}
$ssid = foreach ($m in [regex]::Matches((Get-Table 'kSsidPrefixes'), '\{"([^"]*)",\s*"([^"]*)",\s*DetectionType::(\w+)\}')) {
    [ordered]@{ prefix = $m.Groups[1].Value; name = $m.Groups[2].Value; type = $m.Groups[3].Value }
}
$mfg = foreach ($m in [regex]::Matches((Get-Table 'kMfgIdTable'), '\{0x([0-9A-Fa-f]{4}),\s*"([^"]*)",\s*DetectionType::(\w+)\}')) {
    [ordered]@{ id = [Convert]::ToInt32($m.Groups[1].Value, 16); name = $m.Groups[2].Value; type = $m.Groups[3].Value }
}

$data = [ordered]@{
    credit = 'Signature tables from SquachWatch-CYD by skizzophrenic (https://github.com/skizzophrenic/SquachWatch-CYD), GPL-3.0, and the researchers it credits.'
    oui = @($oui); uuid = @($uuid); names = @($names); ssid = @($ssid); mfg = @($mfg)
}
[IO.File]::WriteAllText($out, ($data | ConvertTo-Json -Depth 4), (New-Object Text.UTF8Encoding $false))
"pip-gadgets.json: $(@($oui).Count) maker prefixes, $(@($uuid).Count) Bluetooth services, $(@($names).Count) names, $(@($ssid).Count) Wi-Fi names, $(@($mfg).Count) maker codes"
