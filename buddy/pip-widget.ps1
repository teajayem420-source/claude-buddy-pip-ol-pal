# Pip desktop widget: a little pixel cloud that floats on top of your windows.
# It listens for the same "mood|saying" message the status line sends to the watch (UDP, this PC only).
# Drag Pip to move it. Double-click for a wink. Right-click to close.
# Start it with:  powershell -STA -WindowStyle Hidden -ExecutionPolicy Bypass -File "$HOME\.claude\buddy\pip-widget.ps1"

param([string]$Snapshot, [switch]$AllHolidays, [switch]$AllBackgrounds, [string]$Colour)   # -Snapshot out.png renders every mood (-Colour cherry: in that colour; add -AllHolidays: every holiday outfit) to one image and exits

Add-Type -AssemblyName System.Windows.Forms, System.Drawing

$Port      = 4210
$TimeoutMs = 180000   # a mood from the PC lasts 3 minutes, then Pip floats on its own
$P = 4; $GW = 32; $GH = 26; $OX = 5; $OY = 4      # 4-pixel blocks on a 32 x 26 grid
$FormW = 210; $FormH = 196   # extra see-through room below Pip for longer speech bubbles
$X0 = [int](($FormW - $GW * $P) / 2); $Y0 = 2

# ---------- listen for moods (bound to this PC only, so no firewall prompt) ----------
if (-not $Snapshot) { try {
    $udp = New-Object System.Net.Sockets.UdpClient
    $udp.Client.SetSocketOption('Socket', 'ReuseAddress', $true)
    $udp.Client.Bind((New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Loopback, $Port)))
} catch {
    [System.Windows.Forms.MessageBox]::Show("Pip couldn't listen on port $Port. Is another Pip widget already running?", 'Pip') | Out-Null
    exit
} }

# ---------- colors ----------
$script:brushes = @{}
function B($hex) {
    if (-not $script:brushes.ContainsKey($hex)) {
        $c = [System.Drawing.Color]::FromArgb(255, [Convert]::ToInt32($hex.Substring(0,2),16), [Convert]::ToInt32($hex.Substring(2,2),16), [Convert]::ToInt32($hex.Substring(4,2),16))
        $script:brushes[$hex] = New-Object System.Drawing.SolidBrush $c
    }
    $script:brushes[$hex]
}
$DARK = '2b5d46'
$SKINS = @{ normal = @('6cc79a','4fa87e','93dcb7'); rain = @('86b7b4','628f8d','a8d0cd'); storm = @('5e7f78','435e58','7a9a92') }
$RAINBOW = @('e8605a','f2a541','f5d547','66bb6a','4fa3e0','8f6bd6')

# ---------- Pip's shape (same pixel art as the watch) ----------
$circles = @(@(11,9,6.2), @(5.5,11,4.3), @(16.5,11,4.3), @(14,6,4.2), @(8,6.5,3.6))
$M = New-Object 'bool[,]' 16, 22
for ($y = 0; $y -lt 16; $y++) { for ($x = 0; $x -lt 22; $x++) {
    if ($y -gt 14) { continue }
    foreach ($c in $circles) { $dx = $x + 0.5 - $c[0]; $dy = $y + 0.5 - $c[1]; if ($dx*$dx + $dy*$dy -le $c[2]*$c[2]) { $M[$y,$x] = $true } }
}}
function InM($x, $y) { $y -ge 0 -and $y -lt 16 -and $x -ge 0 -and $x -lt 22 -and $M[$y,$x] }
# body cells: x, y, shade (0 body, 1 edge, 2 highlight)
$bodyCells = New-Object System.Collections.ArrayList
for ($y = 0; $y -lt 16; $y++) { for ($x = 0; $x -lt 22; $x++) {
    if (-not $M[$y,$x]) { continue }
    $edge = -not (InM ($x-1) $y) -or -not (InM ($x+1) $y) -or -not (InM $x ($y-1)) -or -not (InM $x ($y+1))
    $shade = if ($edge) { 1 } elseif (((-not (InM $x ($y-2))) -or (-not (InM ($x-2) $y))) -and $x -lt 12 -and $y -lt 10) { 2 } else { 0 }
    [void]$bodyCells.Add(@($x, $y, $shade))
}}
$rainbowCells = New-Object System.Collections.ArrayList
$rcx = $OX + 11; $rcy = $OY + 13
for ($y = 0; $y -lt $rcy; $y++) { for ($x = 0; $x -lt $GW; $x++) {
    $b = [Math]::Floor(15.5 - [Math]::Sqrt([Math]::Pow($x + 0.5 - $rcx, 2) + [Math]::Pow($y + 0.5 - $rcy, 2)))
    if ($b -ge 0 -and $b -lt 6) { [void]$rainbowCells.Add(@($x, $y, [int]$b)) }
}}

# shapes are flat lists of x,y pairs
$EYE_N     = @(7,9, 8,9, 7,10, 8,10, 13,9, 14,9, 13,10, 14,10)
$EYE_BLINK = @(7,10, 8,10, 13,10, 14,10)
$EYE_WINK  = @(7,9, 8,9, 7,10, 8,10, 13,10, 14,10)
$EYE_HAPPY = @(7,9, 8,9, 6,10, 9,10, 13,9, 14,9, 12,10, 15,10)
$EYE_XX    = @(7,8, 8,9, 7,10, 14,8, 13,9, 14,10)
$M_FLAT    = @(10,12, 11,12, 12,12)
$M_SMILE   = @(9,11, 13,11, 10,12, 11,12, 12,12)
$M_OPEN    = @(10,12, 11,12, 12,12, 10,13, 12,13)
$M_FROWN   = @(10,12, 11,12, 12,12, 9,13, 13,13)
$M_TINY    = @(11,12)
$FEET      = @(7,15, 8,15, 13,15, 14,15)
$BOLT      = @(0,0, -1,1, -2,2, -1,2, 0,2, -1,3, -2,4, -3,5)
$SPARK     = @(0,-1, -1,0, 0,0, 1,0, 0,1)
$GLYPH_Z   = @('###', '.#.', '###')
$GLYPH_Q   = @('.##.', '#..#', '..#.', '.#..', '....', '.#..')

function Px($x, $y, $hex) {
    if ($x -lt 0 -or $y -lt 0 -or $x -ge $GW -or $y -ge $GH) { return }
    $script:g.FillRectangle((B $hex), $X0 + $x * $P, $Y0 + $y * $P, $P, $P)
}
function Shape($pts, $ox, $oy, $hex) { for ($i = 0; $i -lt $pts.Count; $i += 2) { Px ($pts[$i] + $ox) ($pts[$i+1] + $oy) $hex } }
function Glyph($rows, $x, $y, $hex) {
    for ($j = 0; $j -lt $rows.Count; $j++) { for ($i = 0; $i -lt $rows[$j].Length; $i++) { if ($rows[$j][$i] -eq '#') { Px ($x + $i) ($y + $j) $hex } } }
}

# ---------- cached sprites (drawing hundreds of blocks per frame is slow in PowerShell) ----------
$script:sprites = @{}
function New-Sprite($w, $h, $cells) {   # cells: list of @(x, y, hex)
    $bmp = New-Object System.Drawing.Bitmap ($w * $P), ($h * $P)
    $bg = [System.Drawing.Graphics]::FromImage($bmp)
    foreach ($c in $cells) { $bg.FillRectangle((B $c[2]), $c[0] * $P, $c[1] * $P, $P, $P) }
    $bg.Dispose()
    $bmp
}
# Pip's colours (Outfits > Colours) come from "skins" in pip-festive.json. Outfits go on top of any colour.
$script:skin = ''   # '' = his natural mint green
$SKIN_LIST = @()
try { $SKIN_LIST = @((Get-Content (Join-Path $PSScriptRoot 'pip-festive.json') -Raw -Encoding UTF8 | ConvertFrom-Json).skins | Where-Object { $_ }) } catch {}
function Mix-Hex($a, $b, $t) {
    -join (0, 2, 4 | ForEach-Object { '{0:x2}' -f [int][Math]::Round([Convert]::ToInt32($a.Substring($_, 2), 16) * (1 - $t) + [Convert]::ToInt32($b.Substring($_, 2), 16) * $t) })
}
# a plain loop on purpose: "Select-Object -First 1" here, asked for on every frame, leaked memory until Pip filled the PC
function Current-Skin { if ($script:skin) { foreach ($k in $SKIN_LIST) { if ($k.id -eq $script:skin) { return $k } } } }
function Skin-Cell($sk, $skinName, $shade, $y) {   # one body cell: shade 0 body, 1 edge, 2 highlight
    if ($sk.stripes) {
        $base = $sk.stripes[[Math]::Min(5, [Math]::Max(0, [Math]::Floor(($y - 1) * 6 / 14)))]
        $c = switch ($shade) { 1 { Mix-Hex $base '000000' 0.22 } 2 { Mix-Hex $base 'ffffff' 0.45 } default { $base } }
    } elseif ($shade -eq 0 -and $sk.under -and $y -ge 12) { $c = $sk.under } else { $c = $sk.body[$shade] }
    switch ($skinName) { 'rain' { Mix-Hex $c '8a9aa4' 0.5 } 'storm' { Mix-Hex $c '4a5a60' 0.55 } default { $c } }
}
function Face-Hex { $sk = Current-Skin; if ($sk) { $sk.face } else { $DARK } }
function Body-Sprite($skinName) {
    $k = "body-$($script:skin)-$skinName"
    if (-not $script:sprites.ContainsKey($k)) {
        $sk = Current-Skin
        $script:sprites[$k] = New-Sprite 22 16 ($bodyCells | ForEach-Object { ,@($_[0], $_[1], $(if ($sk) { Skin-Cell $sk $skinName $_[2] $_[1] } else { $SKINS[$skinName][$_[2]] })) })
    }
    $script:sprites[$k]
}
function Rainbow-Sprite($shift) {
    $k = "rainbow-$shift"
    if (-not $script:sprites.ContainsKey($k)) {
        $script:sprites[$k] = New-Sprite $GW $GH ($rainbowCells | ForEach-Object { ,@($_[0], $_[1], $RAINBOW[($_[2] + $shift) % 6]) })
    }
    $script:sprites[$k]
}
function Blit($bmp, $x, $y) { $script:g.DrawImage($bmp, $X0 + $x * $P, $Y0 + $y * $P, $bmp.Width, $bmp.Height) }

# ---------- weather sky behind Pip ----------
# three sky bands (top to bottom) and three ground shades (top edge, soil, tufts)
$SCENES = @{
    day     = @{ sky = @('9fd8f5','b8e3f8','d2eef9'); ground = @('7cc46b','5aa64f','4a8f42') }
    sunny   = @{ sky = @('7fcbf5','a6dcf8','ffe8a3'); ground = @('86cf6f','5aa64f','4a8f42') }
    night   = @{ sky = @('1d2747','26315a','313d6b'); ground = @('2f5a43','24402f','1c3326') }
    fnight  = @{ sky = @('1d2747','26315a','313d6b'); ground = @('2f5a43','24402f','1c3326') }   # festive night: stars, no moon
    cloudy  = @{ sky = @('a8b8c8','b8c6d4','c8d4de'); ground = @('7cb46b','5a9a4f','4a8442') }
    snow    = @{ sky = @('b8c4d6','cdd6e3','e2e8f0'); ground = @('f4f8fb','e2e8ef','c8d2dc') }
    sunset  = @{ sky = @('5a3a7a','c8607a','f2a060'); ground = @('4a6a4a','3a5a3a','2a4a2a') }
    fog     = @{ sky = @('c8ccd0','d4d8dc','e0e3e6'); ground = @('9aa8a0','8a988f','7a887f') }
    beach   = @{ sky = @('7fcbf5','a6dcf8','cdeefa'); ground = @('f2dca0','e8cc88','d8b870') }
    space   = @{ sky = @('0b0d1a','111530','181c3a'); ground = @('5a5a6a','45455a','33334a') }
    rain    = @{ sky = @('76838f','8a96a1','9fa9b3'); ground = @('6c8a74','5f7d68','4e6a57') }
    storm   = @{ sky = @('343b4e','3f475b','4b5468'); ground = @('4a5f52','3d5246','30443a') }
    flash   = @{ sky = @('6e7790','7b849c','8891a8'); ground = @('5d7566','4f6658','40564a') }
    rainbow = @{ sky = @('a9dcf2','c6e8f5','e3f3f8'); ground = @('7cc46b','5aa64f','4a8f42') }
    alert   = @{ sky = @('4a2238','6b2d3f','8f3d45'); ground = @('5a4a3a','463a30','372d25') }
    alert2  = @{ sky = @('5a2a42','7d3548','a3474d'); ground = @('5a4a3a','463a30','372d25') }
    stage   = @{ sky = @('1e1538','2a1d4a','3a2560'); ground = @('8a6a4a','5e4632','4a3626') }   # rocking out to Spotify
}
# ---------- rocking out: headphones, music notes, an equalizer and stage lights ----------
$HP_BAND = New-Object System.Collections.ArrayList   # headband arcing over Pip, from one ear cup to the other
$hpSeen = @{}
for ($ang = 0.0; $ang -le [Math]::PI; $ang += 0.02) {
    $hx = [int][Math]::Round(10.5 + 10.5 * [Math]::Cos($ang)); $hy = [int][Math]::Round(8 - 6.5 * [Math]::Sin($ang))
    if (-not $hpSeen.ContainsKey("$hx,$hy")) { $hpSeen["$hx,$hy"] = 1; [void]$HP_BAND.Add(@($hx, $hy)) }
}
$HP_CUP = @('sMM', 'sMh', 'sMM', 'sMM')   # left ear cup; the right one is its mirror image
$NOTE   = @('.##', '.#.', '##.', '##.')
$NOTE2  = @('.####', '.#..#', '##.##', '##.##')   # two notes joined by a beam
$EQ_COLS = @(0, 2, 29, 31)                     # equalizer bars beside Pip
$LIGHTS  = @('ff7ad9', '7ae0ff', 'ffe27a', '9dff7a')
function Glyph-Cells($rows, $x, $y, $map) {   # a glyph as sprite cells
    for ($j = 0; $j -lt $rows.Count; $j++) { for ($i = 0; $i -lt $rows[$j].Length; $i++) {
        $ch = [string]$rows[$j][$i]; if ($map.ContainsKey($ch)) { ,@(($x + $i), ($y + $j), $map[$ch]) } } }
}
function Headphones-Sprite([bool]$onBeat) {   # 24 x 13 cells, top-left one cell left of Pip
    $k = "phones-$onBeat"
    if (-not $script:sprites.ContainsKey($k)) {
        $cells = @(foreach ($c in $HP_BAND) { ,@(($c[0] + 1), $c[1], $(if ($c[1] -le 2) { 'e4e8f0' } else { 'a0a6b4' })) })
        $map = @{ s = 'b23a44'; M = $(if ($onBeat) { 'ff6b75' } else { 'e8505a' }); h = 'ffc2c7' }
        $cells += @(Glyph-Cells $HP_CUP 0 8 $map) + @(Glyph-Cells @($HP_CUP | ForEach-Object { -join $_[2..0] }) 21 8 $map)
        $script:sprites[$k] = New-Sprite 24 13 $cells
    }
    $script:sprites[$k]
}
function Glyph-Sprite($rows, $hex) {
    $k = "glyph-$($rows -join '/')-$hex"
    if (-not $script:sprites.ContainsKey($k)) { $script:sprites[$k] = New-Sprite 5 4 @(Glyph-Cells $rows 0 0 @{ '#' = $hex }) }
    $script:sprites[$k]
}
function Lights-Sprite($beat) {   # two dotted spotlight beams, colours changing each beat
    $k = "lights-$($beat % 4)"
    if (-not $script:sprites.ContainsKey($k)) {
        $lc = $LIGHTS[$beat % 4]; $lc2 = $LIGHTS[($beat + 2) % 4]
        $cells = @(for ($y = 0; $y -lt $HORIZON; $y += 2) { $x = [int](1 + $y * 0.55); ,@($x, $y, $lc); ,@((30 - $x), ($y + 1), $lc2) })
        $script:sprites[$k] = New-Sprite $GW $HORIZON $cells
    }
    $script:sprites[$k]
}
function Draw-Equalizer {   # green, then yellow, then red as a bar gets taller; a white peak marker falls slowly
    $mu = $script:music
    for ($i = 0; $i -lt 4; $i++) {
        $h = [int]$mu.bars[$i]; $x = $EQ_COLS[$i]
        if ($h -gt 0) { Cells $x ($HORIZON - [Math]::Min($h, 6)) 1 ([Math]::Min($h, 6)) '66bb6a' }
        if ($h -gt 6) { Cells $x ($HORIZON - [Math]::Min($h, 10)) 1 ([Math]::Min($h, 10) - 6) 'f5d547' }
        if ($h -gt 10) { Cells $x ($HORIZON - $h) 1 ($h - 10) 'e8605a' }
        if ($mu.caps[$i] -gt 0) { Px $x ($HORIZON - 1 - $mu.caps[$i]) 'ffffff' }
    }
}
# Pip's shield for security alerts: # rim, o face, ! warning mark
$SHIELD = @('#####', '#o!o#', '#o!o#', '#ooo#', '.#!#.', '..#..')
$BROWS  = @(6,7, 7,7, 8,8, 13,8, 14,7, 15,7)   # determined eyebrows
$GROWL_MOUTH = @(9,12, 10,12, 11,12, 12,12, 13,12, 9,13, 10,13, 11,13, 12,13, 13,13)
$GROWL_TEETH = @(10,12, 12,12, 11,13, 9,13, 13,13)
$RUMBLE_A = @(2,8, 3,9, 2,10, 29,16, 30,17, 29,18)   # little growl rumble marks, alternating
$RUMBLE_B = @(3,8, 2,9, 3,10, 30,16, 29,17, 30,18)
function Glyph2($rows, $x, $y, $map) {
    for ($j = 0; $j -lt $rows.Count; $j++) { for ($i = 0; $i -lt $rows[$j].Length; $i++) {
        $ch = [string]$rows[$j][$i]; if ($map.ContainsKey($ch)) { Px ($x + $i) ($y + $j) $map[$ch] } } }
}
$HORIZON = 23   # first ground row
$CLOUDLET = @('.###.', '#####')
$STARS = @(9,3, 14,1, 19,4, 28,2, 30,8, 6,8, 12,10, 23,9, 3,13, 29,14)
$MOON = @('.##', '#..', '#..', '.##')

function Cells($x, $y, $w, $h, $hex) {   # filled rectangle of grid cells, clipped to the grid
    $x1 = [Math]::Max($x, 0); $y1 = [Math]::Max($y, 0); $x2 = [Math]::Min($x + $w, $GW); $y2 = [Math]::Min($y + $h, $GH)
    if ($x2 -gt $x1 -and $y2 -gt $y1) { $script:g.FillRectangle((B $hex), $X0 + $x1 * $P, $Y0 + $y1 * $P, ($x2 - $x1) * $P, ($y2 - $y1) * $P) }
}

function Draw-Sky($m, $f) {
    $name = switch ($m) { 'sunny' {'sunny'} 'big' {'sunny'} 'sleepy' {'night'} 'rain' {'rain'} 'rainbow' {'rainbow'}
                          'guard' { if ($f % 4 -eq 0) {'alert2'} else {'alert'} }
                          'storm' { if ($f % 9 -eq 0) {'flash'} else {'storm'} } 'jam' {'stage'} default {'day'} }
    if ($script:festive -and -not $script:festiveWorn -and $m -in $CALM_MOODS) {   # festive days bring their own sky (night ones skip the moon)
        $name = switch ($script:festive.sky) { 'night' {'fnight'} 'sunny' {'sunny'} default {'day'} }
    }
    $bg = Get-Background
    if ($bg -and $m -in ($CALM_MOODS + 'sleepy')) { $name = $bg }   # your chosen background (or live weather)
    $s = $SCENES[$name]
    $band = [Math]::Ceiling($HORIZON / 3)
    for ($i = 0; $i -lt 3; $i++) { Cells 0 ($i * $band) $GW ([Math]::Min($band, $HORIZON - $i * $band)) $s.sky[$i] }
    Cells 0 $HORIZON $GW 1 $s.ground[0]
    Cells 0 ($HORIZON + 1) $GW ($GH - $HORIZON - 1) $s.ground[1]
    foreach ($x in 2, 9, 17, 25, 30) { Px $x ($HORIZON - 1) $s.ground[0]; Px ($x + 1) ($HORIZON + 2) $s.ground[2] }   # grass tufts

    if ($name -in 'day', 'sunny', 'rainbow', 'beach') {   # little clouds drifting across
        Glyph $CLOUDLET ((([int][Math]::Floor($f / 4)) + 3) % 40 - 6) 2 'f4fbff'
        Glyph $CLOUDLET ((([int][Math]::Floor($f / 6)) + 22) % 40 - 6) 8 'eaf6fb'
    }
    if ($name -eq 'cloudy') {   # a sky full of grey clouds
        foreach ($c in @(@(3, 1, 4), @(22, 3, 6), @(12, 7, 5), @(28, 10, 3))) {
            Glyph $CLOUDLET ((([int][Math]::Floor($f / $c[2])) + $c[0]) % 40 - 6) $c[1] 'e4e9ee'
            Glyph $CLOUDLET ((([int][Math]::Floor($f / $c[2])) + $c[0] + 3) % 40 - 6) ($c[1] + 1) 'd2d9e0'
        }
    }
    if ($name -eq 'fog') {   # slow grey mist drifting low
        for ($i = 0; $i -lt 6; $i++) { Cells ((([int][Math]::Floor($f / 5)) + $i * 7) % 38 - 6) (8 + $i * 2) 7 1 'eef0f2' }
    }
    if ($name -eq 'snow') {   # snowflakes drifting down
        for ($i = 0; $i -lt 11; $i++) { $sx = (1 + $i * 3 + [int][Math]::Floor($f / 4) % 2) % $GW; Px $sx (($f + $i * 5) % $HORIZON) 'ffffff' }
        foreach ($x in 3, 12, 20, 27) { Px $x ($HORIZON - 1) 'f4f8fb' }   # snow drifts
    }
    if ($name -eq 'sunset') {   # big orange sun sinking at the horizon
        Cells 0 ($HORIZON - 1) 7 1 'f2a060'; Cells 1 ($HORIZON - 2) 5 1 'f5b83a'; Cells 2 ($HORIZON - 3) 3 1 'f5c842'
    }
    if ($name -eq 'beach') {   # sun, sea and waves above the sand
        Cells 26 1 3 3 'f5c842'
        Cells 0 ($HORIZON - 3) $GW 3 '4fa3e0'
        for ($i = 0; $i -lt 6; $i++) { Px ((($f + $i * 6) % $GW)) ($HORIZON - 3 + $i % 3) 'cdeefa' }
    }
    if ($name -eq 'space') {   # stars, a ringed planet and a moon-dust ground
        for ($i = 0; $i -lt $STARS.Count; $i += 2) { if ((($f + $i) % 4) -ne 0) { Px $STARS[$i] $STARS[$i+1] 'ffffff' } }
        foreach ($pt in @(@(4,2), @(17,1), @(25,6), @(1,9), @(31,12))) { Px $pt[0] $pt[1] 'c8c8ff' }
        Cells 25 2 4 3 'b38ce8'; Cells 26 1 2 1 'b38ce8'; Cells 26 5 2 1 'b38ce8'; Cells 23 3 8 1 'f2d0a0'
        foreach ($x in 4, 15, 26) { Px $x ($HORIZON + 1) '33334a'; Px ($x + 1) ($HORIZON + 1) '33334a' }   # little craters
    }
    if ($name -in 'night', 'fnight') {
        if ($name -eq 'night') { Glyph $MOON 2 1 'f3efd0' }
        for ($i = 0; $i -lt $STARS.Count; $i += 2) { if ((($f + $i) % 5) -ne 0) { Px $STARS[$i] $STARS[$i+1] 'fff6c8' } }
    }
    if ($name -eq 'stage') {   # two spotlights that change colour on every beat, and stage boards
        Blit (Lights-Sprite $script:music.beat) 0 0
        Cells 0 ($HORIZON + 1) $GW 1 '5e4632'; Cells 0 ($HORIZON + 2) $GW 1 '4a3626'
    }
    if ($name -in 'rain', 'storm', 'flash') {   # background rain streaks and puddles
        $streak = if ($name -eq 'rain') { 'b5c0ca' } else { '8a93a8' }
        $cols = @(1,5,9,13,17,21,25,29)
        for ($i = 0; $i -lt $cols.Count; $i++) { $y = ($f * 3 + $i * 7) % $HORIZON; Px $cols[$i] $y $streak; Px $cols[$i] ($y + 1) $streak }
        Cells 4 ($HORIZON + 1) 5 1 '8fb3c9'; Cells 21 ($HORIZON + 1) 6 1 '8fb3c9'
        if ($f % 2) { Px 3 $HORIZON '8fb3c9'; Px 27 $HORIZON '8fb3c9' } else { Px 9 $HORIZON '8fb3c9'; Px 20 $HORIZON '8fb3c9' }
    }
}

# ---------- backgrounds: pick one, or let Pip show your real weather ----------
$BACKGROUNDS = [ordered]@{ auto = "Auto (follows Pip's mood)"; live = 'Live weather where I am'; day = 'Day'; sunny = 'Sunny'; cloudy = 'Cloudy'; night = 'Night'
    sunset = 'Sunset'; rain = 'Rain'; storm = 'Storm'; snow = 'Snow'; fog = 'Fog'; rainbow = 'Rainbow'; beach = 'Beach'; space = 'Space' }
$script:background = 'auto'; $script:weatherGps = $false
$script:liveScene = $null; $script:weatherPs = $null; $script:weatherJob = $null; $script:nextWeather = [DateTime]::MinValue
function Get-Background {
    switch ($script:background) { 'auto' { $null } 'live' { $script:liveScene } default { if ($SCENES.Contains($script:background)) { $script:background } else { $null } } }
}
$WeatherScript = {
    param([bool]$useGps, $savedLat, $savedLon, $savedLabel)
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $lat = $null; $lon = $null; $place = ''
    if ($useGps) {   # optional: the PC's own location (GPS if it has one, otherwise Wi-Fi)
        try {
            Add-Type -AssemblyName System.Device
            $w = New-Object System.Device.Location.GeoCoordinateWatcher 'High'
            if ($w.TryStart($false, [TimeSpan]::FromSeconds(6))) {
                $l = $w.Position.Location
                for ($t = 0; $l.IsUnknown -and $t -lt 40; $t++) { Start-Sleep -Milliseconds 150; $l = $w.Position.Location }
                if (-not $l.IsUnknown) { $lat = $l.Latitude; $lon = $l.Longitude; $place = 'where you are' }
            }
            $w.Stop(); $w.Dispose()
        } catch {}
    }
    if ($null -eq $lat -and $null -ne $savedLat) {   # home address
        $lat = [double]$savedLat; $lon = [double]$savedLon
        # the town: the first part of the address that isn't a house number or a street
        $place = @("$savedLabel" -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ -and $_ -notmatch '\d' -and $_ -notmatch '\b(Street|St|Road|Rd|Avenue|Ave|Drive|Dr|Way|Lane|Ln|Boulevard|Blvd|Crescent|Court|Place)\.?$' })[0]
        if (-not $place) { $place = 'home' }
    }
    if ($null -eq $lat) {   # rough town from your internet address
        try { $ip = Invoke-RestMethod 'https://ipinfo.io/json' -TimeoutSec 8; $ll = "$($ip.loc)".Split(','); $lat = [double]::Parse($ll[0], [Globalization.CultureInfo]::InvariantCulture); $lon = [double]::Parse($ll[1], [Globalization.CultureInfo]::InvariantCulture); $place = $ip.city } catch {}
    }
    if ($null -eq $lat) { return @{ error = 'nolocation' } }
    $inv = [Globalization.CultureInfo]::InvariantCulture
    try {
        $r = Invoke-RestMethod ("https://api.open-meteo.com/v1/forecast?latitude={0}&longitude={1}&current=temperature_2m,weather_code,is_day&timezone=auto" -f $lat.ToString($inv), $lon.ToString($inv)) -UserAgent 'PipDesktopBuddy/1.0' -TimeoutSec 15
        @{ code = [int]$r.current.weather_code; isDay = [int]$r.current.is_day; temp = [double]$r.current.temperature_2m; place = $place }
    } catch { @{ error = 'network' } }
}
function Get-WeatherScene($code, $isDay) {   # Open-Meteo weather codes -> Pip's sky, plus a word for it
    if ($code -in 95, 96, 99) { return @('storm', 'stormy') }
    if ($code -in 71, 73, 75, 77, 85, 86) { return @('snow', 'snowy') }
    if ($code -in 51, 53, 55, 56, 57) { return @('rain', 'drizzly') }
    if ($code -in 61, 63, 65, 66, 67, 80, 81, 82) { return @('rain', 'rainy') }
    if ($code -in 45, 48) { return @('fog', 'foggy') }
    if ($code -in 2, 3) { return @($(if ($isDay) { 'cloudy' } else { 'night' }), 'cloudy') }
    @($(if ($isDay) { 'sunny' } else { 'night' }), $(if ($isDay) { 'sunny' } else { 'clear' }))
}
function Poll-Weather {
    if ($script:weatherJob) {
        if (-not $script:weatherJob.IsCompleted) { return }
        $res = $null; try { $res = @($script:weatherPs.EndInvoke($script:weatherJob))[0] } catch {}
        $script:weatherPs.Dispose(); $script:weatherJob = $null
        if ($res -and -not $res.error) {
            $sc = Get-WeatherScene $res.code $res.isDay
            $script:liveScene = $sc[0]
            if ($script:background -eq 'live') { Pip-Say ("It's {0:N0}{1}C and {2} in {3}." -f $res.temp, [char]0x00B0, $sc[1], $res.place) 6 }
        } else { $script:nextWeather = [DateTime]::Now.AddMinutes(5) }   # try again a bit sooner
        return
    }
    if ($script:background -ne 'live' -or [DateTime]::Now -lt $script:nextWeather) { return }
    $script:nextWeather = [DateTime]::Now.AddMinutes(20)
    $saved = $null; try { $saved = Get-Content -LiteralPath $PlacesFile -Raw -ErrorAction Stop | ConvertFrom-Json } catch {}
    $script:weatherPs = [PowerShell]::Create()
    [void]$script:weatherPs.AddScript($WeatherScript).AddArgument([bool]$script:weatherGps).AddArgument($saved.lat).AddArgument($saved.lon).AddArgument($saved.label)
    $script:weatherJob = $script:weatherPs.BeginInvoke()
}
function Set-Skin($id) {
    $script:skin = [string]$id; Save-Settings
    foreach ($mi in $skinItem.DropDownItems) { $mi.Checked = ($mi.Tag -eq $script:skin) }
    $script:winkUntil = [DateTime]::Now.AddSeconds(3)
    $sk = Current-Skin; Pip-Say $(if ($sk -and $sk.say) { [string]$sk.say } else { "It's me, Pip! Minty fresh." }) 4
}
function Set-Background($id) {
    if (-not $BACKGROUNDS.Contains($id)) { return }
    $script:background = $id; Save-Settings
    if ($id -eq 'live') { $script:liveScene = $null; $script:nextWeather = [DateTime]::MinValue; Pip-Say 'Checking the sky where you are...' 4 }
    if ($bgItem) { foreach ($mi in $bgItem.DropDownItems) { if ($mi -is [System.Windows.Forms.ToolStripMenuItem] -and $mi.Tag -is [string]) { $mi.Checked = ($mi.Tag -eq $id) } } }
}

# ---------- festive outfits (from pip-festive.json) ----------
. (Join-Path $PSScriptRoot 'pip-festive.ps1')
$CALM_MOODS = 'idle', 'blink', 'wink', 'curious', 'drift', 'sunny', 'big', 'jam'
$script:festive = $null; $script:festiveDay = [DateTime]::MinValue; $script:festiveList = @()
$script:festiveWorn = $false   # true when Pip wears an outfit you picked (no holiday sky or greeting)
$script:allOutfits = @()
try { $script:allOutfits = @((Get-Content (Join-Path $PSScriptRoot 'pip-festive.json') -Raw -Encoding UTF8 | ConvertFrom-Json).events) } catch {}
function Update-Festive {   # look up today's events once a day; overlapping ones take turns each minute
    if ($script:festiveDay -ne [DateTime]::Today) { $script:festiveDay = [DateTime]::Today; $script:festiveList = @(Get-PipFestiveAll) }
    $script:festive = if ($script:festiveList.Count) { $script:festiveList[[DateTime]::Now.Minute % $script:festiveList.Count] } else { $null }
    $script:festiveWorn = $false
    if (-not $script:festive -and $script:outfit) {   # not a holiday: wear the outfit you picked
        foreach ($o in $script:allOutfits) { if ($o.id -eq $script:outfit) { $script:festive = $o; break } }
        $script:festiveWorn = [bool]$script:festive
    }
}
# cells just outside Pip's body, for the power-up aura
$auraCells = New-Object System.Collections.ArrayList
$auraSeen = @{}
foreach ($c in $bodyCells) {
    foreach ($n in @(@(-1,0), @(1,0), @(0,-1))) {
        $ax = $c[0] + $n[0]; $ay = $c[1] + $n[1]
        if (-not (InM $ax $ay) -and -not $auraSeen["$ax,$ay"]) { $auraSeen["$ax,$ay"] = 1; [void]$auraCells.Add(@($ax, $ay)) }
    }
}
$TWINKLES = @(3,3, 9,1, 27,2, 29,8, 2,12, 30,15, 24,0, 6,6, 28,20, 1,19, 15,0, 20,2)
function Draw-FestiveBack($ev, $f) {   # effects behind Pip
    $fx = $ev.effect; if (-not $fx) { return }
    $cols = @($fx.colors)
    if ($fx.type -eq 'fall') {
        for ($i = 0; $i -lt 11; $i++) { $x = 1 + $i * 3; $y = ($f * 2 + $i * 7) % $GH; Px $x $y $cols[($i + [int][Math]::Floor($f / 3)) % $cols.Count] }
    }
    if ($fx.type -eq 'twinkle') {
        for ($i = 0; $i -lt $TWINKLES.Count; $i += 2) {
            $k = $i / 2
            if ((($f + $k) % 3) -ne 0) { Px $TWINKLES[$i] $TWINKLES[$i+1] $cols[$k % $cols.Count] }
            if ((($f + $k) % 4) -eq 0) { Shape $SPARK $TWINKLES[$i] $TWINKLES[$i+1] $cols[$k % $cols.Count] }
        }
    }
}
function Draw-FestiveFront($ev, $f, $fx, $fy) {   # outfit and aura on and around Pip
    if ($ev.effect -and $ev.effect.type -eq 'aura') {
        $cols = @($ev.effect.colors)
        foreach ($c in $auraCells) { if ((($c[0] + $c[1] + $f) % 3) -eq 0) { Px ($c[0] + $fx) ($c[1] + $fy) $cols[($c[0] + $f) % $cols.Count] } }
    }
    foreach ($a in @($ev.art)) {
        $map = @{}; foreach ($prop in $a.colors.PSObject.Properties) { $map[$prop.Name] = $prop.Value }   # (not $p: that's $P, the pixel size)
        if ($a.at -eq 'pip') { Glyph2 @($a.rows) ($a.x + $fx) ($a.y + $fy) $map } else { Glyph2 @($a.rows) $a.x $a.y $map }
    }
}

function Draw-Pip($m, $f) {
    $sf = $f; $since = 9
    if ($m -eq 'jam') { $sf = [int][Math]::Floor($f / 2); $since = $script:music.f - $script:music.lastBeat }   # frames come twice as fast while he dances
    Draw-Sky $m $sf
    if ($script:festive -and $m -in $CALM_MOODS) { Draw-FestiveBack $script:festive $sf }
    $dx = 0; $dy = if ($f % 4 -lt 2) { 0 } else { 1 }
    if ($m -eq 'jam') {   # hop on the beat, land, then sway to the other side for the next one
        $dy = if ($since -eq 0) { -1 } elseif ($since -eq 1) { 0 } else { 1 }
        $dx = if ($script:music.beat % 2) { 1 } else { -1 }
        Draw-Equalizer
    }
    $skinName = 'normal'; $eyes = $EYE_N; $mouth = $M_FLAT
    if ($m -eq 'drift') { $dx = @(-2,-1,0,1,2,1,0,-1)[$f % 8] }
    if ($m -eq 'big')   { $dy = if ($f % 2) { -1 } else { 1 } }
    if ($m -eq 'rain')  { $skinName = 'rain' }
    if ($m -eq 'guard') { $dx = if ($f % 2) { -1 } else { 0 }; $dy = 0 }   # shaking with a growl
    if ($m -eq 'storm') { $skinName = 'storm'; $dy = $f % 2; $dx = if ($f % 3 -eq 0) { 1 } else { 0 } }

    if ($m -eq 'rainbow' -or ((Get-Background) -eq 'rainbow' -and $m -in ($CALM_MOODS + 'sleepy'))) { Blit (Rainbow-Sprite ($f % 6)) 0 0 }
    if ($m -eq 'sunny') {
        Px 26 2 'f5c842'; Px 27 2 'f5c842'; Px 26 3 'f5c842'; Px 27 3 'f5c842'
        if ($f % 2) { Px 25 1 'f2a541'; Px 28 1 'f2a541'; Px 25 4 'f2a541'; Px 28 4 'f2a541' }
        else        { Px 27 0 'f2a541'; Px 24 3 'f2a541'; Px 29 3 'f2a541'; Px 27 5 'f2a541' }
    }

    Blit (Body-Sprite $skinName) ($OX + $dx) ($OY + $dy)

    switch ($m) {
        'blink'   { if ($f % 6 -eq 0) { $eyes = $EYE_BLINK } }
        'wink'    { if ($f % 4 -lt 2) { $eyes = $EYE_WINK } }
        'curious' { $mouth = $M_TINY; Glyph $GLYPH_Q ($OX + 19 + $dx) ($OY - 3 + $f % 2) $(if (Current-Skin) { Skin-Cell (Current-Skin) 'normal' 1 5 } else { $SKINS.normal[1] }) }
        'sunny'   { $eyes = $EYE_HAPPY; $mouth = $M_SMILE }
        'big'     { $eyes = $EYE_HAPPY; $mouth = $M_OPEN }
        'sleepy'  { $eyes = $EYE_BLINK; $mouth = $M_TINY }
        'rain'    { $mouth = $M_FROWN }
        'storm'   { $eyes = $EYE_XX; $mouth = $M_OPEN }
        'rainbow' { $eyes = $EYE_HAPPY; $mouth = $M_SMILE }
        'guard'   { $mouth = $GROWL_MOUTH }
        'jam'     { $eyes = $EYE_HAPPY; $mouth = if ($since -le 1) { $M_OPEN } else { $M_SMILE } }   # eyes shut, singing along
    }
    $fx = $OX + $dx; $fy = $OY + $dy
    $face = Face-Hex
    Shape $eyes $fx $fy $face; Shape $mouth $fx $fy $face; Shape $FEET $fx $fy $face
    if ($m -eq 'big')  { Px (11 + $fx) (13 + $fy) 'e87c8a' }
    if ($m -eq 'guard') {
        Shape $BROWS $fx $fy $face
        Shape $GROWL_TEETH $fx $fy 'f4fbf7'
        if ($f % 2) { Shape $RUMBLE_A 0 0 'f0b8a0' } else { Shape $RUMBLE_B 0 0 'f0b8a0' }
        $fill = if ($f % 2) { 'f5c842' } else { 'ffe27a' }   # shield glints
        Glyph2 $SHIELD ($OX + 21) ($OY + 6 + $dy) @{ '#' = 'a8741a'; 'o' = $fill; '!' = 'c0392b' }
    }
    if ($m -eq 'rain') { Px (7 + $fx) (11 + $fy + $f % 2) '5aa7e8'; Px (14 + $fx) (11 + $fy + ($f + 1) % 2) '5aa7e8' }
    if ($m -eq 'jam') {
        if ($since -le 1) { Px (5 + $fx) (11 + $fy) 'e87c8a'; Px (16 + $fx) (11 + $fy) 'e87c8a' }   # rosy cheeks on the beat
        Blit (Headphones-Sprite ($since -le 1)) ($fx - 1) $fy
        $k = $f % 10   # notes floating up from his ears
        if ($k -lt 7) { Blit (Glyph-Sprite $NOTE $LIGHTS[($script:music.beat + 1) % 4]) ($OX - 4) ($OY + 5 - $k) }
        $k = ($f + 5) % 10
        if ($k -lt 7) { Blit (Glyph-Sprite $NOTE2 $LIGHTS[($script:music.beat + 3) % 4]) ($OX + 22) ($OY + 4 - $k) }
    }
    if ($script:festive) { Draw-FestiveFront $script:festive $f $fx $fy }   # Pip keeps his outfit on in every mood

    if ($m -eq 'sleepy') {
        $k = $f % 6
        Glyph $GLYPH_Z ($OX + 18) ($OY + 2 - $k) '7d8fa8'
        if ($k -gt 2) { Glyph $GLYPH_Z ($OX + 21) ($OY - 2 - ($k - 3)) '9aaac0' }
    }
    if ($m -eq 'rain') {
        $xs = @(3,7,11,15,19)
        for ($i = 0; $i -lt 5; $i++) { $y = $OY + 17 + (($f * 2 + $i * 3) % 6); Px ($OX + $xs[$i]) $y '5aa7e8'; Px ($OX + $xs[$i]) ($y + 1) '8cc4f0' }
    }
    if ($m -eq 'storm' -and $f % 3 -ne 2) {
        $sx = if ($f % 2) { $OX + 15 } else { $OX + 8 }; $sy = $OY + 16
        Shape $BOLT $sx $sy 'f5c842'; Px ($sx - 3) ($sy + 5) 'fff2a8'
        if ($f % 2 -eq 0) { Shape $BOLT ($OX + 19) ($OY + 15) 'f5c842' }
    }
    if ($m -eq 'big') {
        if ($f % 2) { Shape $SPARK 2 2 'f5c842'; Shape $SPARK 28 4 'f5c842' }
        else        { Shape $SPARK 3 18 'f5c842'; Shape $SPARK 27 15 'f5c842' }
    }
}

# ---------- state ----------
$script:frame = 0
$script:pcMood = 'idle'; $script:pcSay = ''; $script:lastPacket = $null
$script:winkUntil = [DateTime]::MinValue
# Rocking out to Spotify (see pip-music.ps1). bars/caps: equalizer heights; beat: beats so far; lastBeat: frame of the last one
$script:music = @{ song = ''; ids = [int[]]@(); next = [DateTime]::MinValue; nextFind = [DateTime]::MinValue; seen = [DateTime]::MinValue; heard = [DateTime]::MinValue
                   f = 0; beat = 0; lastBeat = -9; avg = 0.0; bars = @(0, 0, 0, 0); caps = @(0, 0, 0, 0) }
$script:rand = New-Object Random
$idleLooks = @(@('idle','hi! just floating'), @('curious','what are we making?'), @('wink','*wink*'), @('drift','drifting by'), @('blink','*blink*'))

# ---------- security guard: run pip-guard.ps1 in the background every 2 minutes ----------
$GuardScript = Join-Path $PSScriptRoot 'pip-guard.ps1'
$GuardFile   = Join-Path $PSScriptRoot 'guard.json'
$script:guard = $null          # last result from guard.json
$script:guardPs = $null; $script:guardJob = $null
$script:nextGuard = [DateTime]::Now.AddSeconds(5)
$script:nextForward = [DateTime]::MinValue
$script:guardRunspace = $null

function Read-Guard {
    try { $script:guard = Get-Content -LiteralPath $GuardFile -Raw -ErrorAction Stop | ConvertFrom-Json } catch { $script:guard = $null }
}
# Guard on/off switch, saved in pip-settings.json (the status line reads it too). On unless you switch it off.
$SettingsFile = Join-Path $PSScriptRoot 'pip-settings.json'
$script:guardOn = $true
$script:outfit = ''   # outfit picked in the Outfits tab ('' = Nude)
$script:phoneOn = $false   # phone link (Pip menu > Phone link)
$script:musicOn = $false   # rock out to Spotify (Pip menu), off unless you switch it on
try {
    $saved = Get-Content -LiteralPath $SettingsFile -Raw -ErrorAction Stop | ConvertFrom-Json
    if ($saved.guard -eq $false) { $script:guardOn = $false }
    if ($saved.outfit) { $script:outfit = [string]$saved.outfit }
    if ($saved.phone -eq $true) { $script:phoneOn = $true }
    if ($saved.background) { $script:background = [string]$saved.background }
    if ($saved.skin) { $script:skin = [string]$saved.skin }
    if ($saved.weatherGps -eq $true) { $script:weatherGps = $true }
    if ($saved.music -eq $true) { $script:musicOn = $true }
} catch {}
function Save-Settings {
    @{ guard = $script:guardOn; outfit = $script:outfit; phone = [bool]$script:phoneOn; background = $script:background; weatherGps = [bool]$script:weatherGps; skin = $script:skin; music = [bool]$script:musicOn } |
        ConvertTo-Json | Set-Content -LiteralPath $SettingsFile -Encoding UTF8
}

function Guard-Alert {   # true when the guard is on and the last check found something
    $script:guardOn -and $script:guard -and $script:guard.count -gt 0
}
function Start-GuardCheck([switch]$Accept) {
    if (-not (Test-Path -LiteralPath $GuardScript)) { return }
    if (-not $script:guardRunspace) { $script:guardRunspace = [RunspaceFactory]::CreateRunspace(); $script:guardRunspace.Open() }
    $script:guardPs = [PowerShell]::Create()
    $script:guardPs.Runspace = $script:guardRunspace   # reused, so Windows' security modules load only once
    $code = [IO.File]::ReadAllText($GuardScript)
    [void]$script:guardPs.AddScript("& { $code } $(if ($Accept) { '-Accept' })")
    $script:guardJob = $script:guardPs.BeginInvoke()
}
function Poll-Guard {
    if (-not $script:guardOn -and -not $script:guardJob) { return }   # guard switched off: no checks
    if ($script:guardJob) {
        if (-not $script:guardJob.IsCompleted) { return }
        try { [void]$script:guardPs.EndInvoke($script:guardJob) } catch {}
        $script:guardPs.Dispose(); $script:guardJob = $null
        Read-Guard
    }
    if ($script:guardOn -and [DateTime]::Now -ge $script:nextGuard) { $script:nextGuard = [DateTime]::Now.AddMinutes(2); Start-GuardCheck }
}
function Request-GadgetScan {   # Refresh in the Gadgets tab or window: run Pip-Guard's check now (it listens for 5 s)
    if (-not $script:guardJob) { $script:nextGuard = [DateTime]::Now; Poll-Guard }
}
# ---- Gadgets window (Guard > Gadgets nearby): every gadget heard in the last hour, its signal and when it last broadcast ----
function Format-Ago($iso) {
    try { $d = [DateTime]::Parse($iso); if ($d.Kind -eq 'Utc') { $d = $d.ToLocalTime() } } catch { return '' }   # times with a zone come back as local already
    $s = [int][Math]::Max(0, ([DateTime]::Now - $d).TotalSeconds)
    $a = if ($s -lt 60) { "${s}s" } elseif ($s -lt 3600) { "$([int][Math]::Floor($s / 60)) min" } else { "$([int][Math]::Floor($s / 3600)) h" }
    "$($d.ToString('h:mm:ss tt')) ($a ago)"
}
function Get-SignalBars($rssi) {
    if ($null -eq $rssi) { return '?' }
    $n = if ($rssi -gt -55) { 4 } elseif ($rssi -gt -67) { 3 } elseif ($rssi -gt -78) { 2 } else { 1 }
    ([string][char]0x2588 * $n) + ([string][char]0x2591 * (4 - $n)) + "  $rssi dBm"
}
function Update-GadgetWindow {
    $f = $script:gadgetForm; if (-not $f -or $f.IsDisposed) { return }
    Read-Guard
    $g = $script:guard; $list = if ($g -and $g.nearby) { @($g.nearby) } else { @() }
    $lv = $f.Tag.list; $lv.BeginUpdate(); $lv.Items.Clear()
    foreach ($x in $list) {
        $label = if ($x.label) { [string]$x.label } else { [string]$x.type }
        $note = @(); if ($x.quiet) { $note += $x.quiet } elseif ($x.known) { $note += 'known' } else { $note += 'new' }
        $it = New-Object System.Windows.Forms.ListViewItem $label
        [void]$it.SubItems.Add((Get-SignalBars $x.rssi))
        [void]$it.SubItems.Add($(if ($x.now) { 'Last broadcast ' } else { 'Not heard since ' }) + (Format-Ago $x.last))
        [void]$it.SubItems.Add([string]$x.via)
        [void]$it.SubItems.Add([string]$x.what)
        [void]$it.SubItems.Add(($note -join ', '))
        if (-not $x.now) { $it.ForeColor = [System.Drawing.Color]::Gray }
        elseif (-not $x.quiet -and -not $x.known) { $it.ForeColor = [System.Drawing.Color]::FromArgb(176, 64, 40) }
        [void]$lv.Items.Add($it)
    }
    $lv.EndUpdate()
    $here = @($list | Where-Object { $_.now }).Count
    $f.Tag.info.Text = if ($script:guardJob) { 'Listening... (about 10-20 seconds)' }
        elseif (-not $g) { "Pip hasn't listened yet. Press Refresh." }
        elseif (-not $list.Count) { "No gadgets heard in the last hour.   Last listened $(Format-Ago $g.checked)" }
        else { "$here heard just now$(if ($list.Count -gt $here) { ", $($list.Count - $here) earlier in the last hour" }).   Last listened $(Format-Ago $g.checked)" }
    $f.Tag.refresh.Enabled = -not $script:guardJob
    if (-not $script:guardOn) { $f.Tag.info.Text = "Guard is off, so Pip isn't listening. Turn it on in Pip's Guard menu." }
}
function Show-GadgetWindow {
    if ($script:gadgetForm -and -not $script:gadgetForm.IsDisposed) { $script:gadgetForm.Activate(); return }
    $f = New-Object System.Windows.Forms.Form
    $f.Text = 'Pip - gadgets nearby'; $f.Size = New-Object System.Drawing.Size(860, 420); $f.StartPosition = 'CenterScreen'; $f.Font = New-Object System.Drawing.Font('Segoe UI', 9.5)
    $info = New-Object System.Windows.Forms.Label; $info.Dock = 'Top'; $info.Height = 30; $info.Padding = New-Object System.Windows.Forms.Padding(8, 8, 8, 0)
    $lv = New-Object System.Windows.Forms.ListView; $lv.View = 'Details'; $lv.FullRowSelect = $true; $lv.Dock = 'Fill'; $lv.HeaderStyle = 'Nonclickable'
    foreach ($c in @(@('Gadget', 140), @('Signal', 120), @('When', 250), @('Heard by', 80), @('What', 200), @('', 90))) { [void]$lv.Columns.Add($c[0], $c[1]) }
    $bottom = New-Object System.Windows.Forms.Panel; $bottom.Dock = 'Bottom'; $bottom.Height = 44
    $btn = New-Object System.Windows.Forms.Button; $btn.Text = 'Refresh'; $btn.Size = New-Object System.Drawing.Size(110, 30); $btn.Location = New-Object System.Drawing.Point(8, 7)
    $btn.Add_Click({ if (-not $script:guardOn) { return }; Request-GadgetScan; Pip-Say 'Ears up! Listening...' 3; Update-GadgetWindow })
    $tip = New-Object System.Windows.Forms.Label; $tip.AutoSize = $false; $tip.Location = New-Object System.Drawing.Point(128, 6); $tip.Size = New-Object System.Drawing.Size(700, 34); $tip.ForeColor = [System.Drawing.Color]::DimGray
    $tip.Text = "More bars (closer to 0 dBm) means closer. Grey rows weren't heard in the latest listen. Pip only listens; he never contacts these gadgets.`nPip listens every 2 minutes while Guard is on; Refresh listens now."
    $bottom.Controls.AddRange(@($btn, $tip))
    $f.Controls.Add($lv); $f.Controls.Add($info); $f.Controls.Add($bottom)
    $f.Tag = @{ list = $lv; info = $info; refresh = $btn }
    $t = New-Object System.Windows.Forms.Timer; $t.Interval = 1500; $t.Add_Tick({ Update-GadgetWindow }); $f.Add_FormClosed({ $t.Stop(); $t.Dispose() }.GetNewClosure())
    $script:gadgetForm = $f; Update-GadgetWindow; $t.Start(); $f.Show()
}
function Send-ToWatch($text) {   # same Wi-Fi broadcast the status line uses
    try {
        $msg = [Text.Encoding]::UTF8.GetBytes($text)
        $u = New-Object System.Net.Sockets.UdpClient; $u.EnableBroadcast = $true
        foreach ($nic in [System.Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces()) {
            if ($nic.OperationalStatus -ne 'Up' -or $nic.NetworkInterfaceType -ne 'Wireless80211') { continue }
            foreach ($ua in $nic.GetIPProperties().UnicastAddresses) {
                if ($ua.Address.AddressFamily -ne 'InterNetwork' -or -not $ua.IPv4Mask) { continue }
                $ip = $ua.Address.GetAddressBytes(); $mask = $ua.IPv4Mask.GetAddressBytes()
                [void]$u.Send($msg, $msg.Length, ((0..3 | ForEach-Object { $ip[$_] -bor (255 -bxor $mask[$_]) }) -join '.'), $Port)
            }
        }
        $u.Close()
    } catch {}
}
Read-Guard

# ---------- growl: a low rumbling sound, made in memory (no sound file needed) ----------
function New-GrowlWav {
    $rate = 22050; $n = [int]($rate * 0.9)
    $ms = New-Object System.IO.MemoryStream
    $w = New-Object System.IO.BinaryWriter $ms
    $w.Write([Text.Encoding]::ASCII.GetBytes('RIFF')); $w.Write([int](36 + $n * 2)); $w.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt '))
    $w.Write([int]16); $w.Write([int16]1); $w.Write([int16]1); $w.Write([int]$rate); $w.Write([int]($rate * 2)); $w.Write([int16]2); $w.Write([int16]16)
    $w.Write([Text.Encoding]::ASCII.GetBytes('data')); $w.Write([int]($n * 2))
    $rnd = New-Object System.Random 7; $phase = 0.0; $noise = 0.0
    for ($i = 0; $i -lt $n; $i++) {
        $t = $i / $rate
        $freq = 62 + 10 * [Math]::Sin(2 * [Math]::PI * 3 * $t)            # pitch wobbles
        $phase += $freq / $rate
        $saw = 2 * ($phase - [Math]::Floor($phase)) - 1                    # buzzy low tone
        $noise = 0.85 * $noise + 0.15 * ($rnd.NextDouble() * 2 - 1)       # rough breathy texture
        $flutter = 0.6 + 0.4 * [Math]::Sin(2 * [Math]::PI * 28 * $t)       # throat rattle
        $env = [Math]::Min(1, $t / 0.12) * [Math]::Min(1, (0.9 - $t) / 0.25)
        $w.Write([int16]([Math]::Max(-1, [Math]::Min(1, (0.7 * $saw + 0.6 * $noise) * $flutter * $env)) * 12000))
    }
    $w.Flush(); $ms.Position = 0
    $ms
}
$script:growlPlayer = $null
$script:growledFor = ''
$script:muted = $false
function Growl {
    if ($script:muted) { return }
    try {
        if (-not $script:growlPlayer) { $script:growlPlayer = New-Object System.Media.SoundPlayer (New-GrowlWav); $script:growlPlayer.Load() }
        $script:growlPlayer.Play()   # plays in the background
    } catch {}
}

function Current-Mood {
    if ($script:notice) {
        if ([DateTime]::Now -lt $script:notice.until) { return @('curious', $script:notice.text) }
        $script:notice = $null
    }
    if ($script:joke) {   # setup first, then the punchline with a big grin
        $t = ([DateTime]::Now - $script:joke.start).TotalSeconds
        if ($t -lt 4.5) { return @('curious', $script:joke.setup) }
        if ($t -lt 11)  { return @('big', $script:joke.punch) }
        $script:joke = $null
    }
    if (Guard-Alert) { return @('guard', [string]$script:guard.say) }
    if ([DateTime]::Now -lt $script:winkUntil) { return @('wink', 'hehe') }
    if (Music-Playing) { return @('jam', $(if ($script:music.song) { "$([char]0x266A) $($script:music.song)" } else { 'rocking out!' })) }
    $linked = $script:lastPacket -and (([DateTime]::Now - $script:lastPacket).TotalMilliseconds -lt $TimeoutMs)
    if ($linked -and $script:pcMood -ne 'idle') { return @($script:pcMood, $script:pcSay) }
    $night = [DateTime]::Now.Hour -lt 6
    # Like the hub's Pip: he keeps cycling through what his friends last told him, 6 seconds each,
    # with one of his own looks in between. Anything that sounds like trouble gets a worried face.
    $lines = @($script:friends | Where-Object { $_.enabled -eq $true } | ForEach-Object {
        $n = $script:friendNews[$_.id]; if ($n -and $n.status -eq 'ok' -and $n.said) { "$($_.name): $($n.said)" } })
    if ($lines.Count) {
        $slot = [int][Math]::Floor([DateTime]::Now.TimeOfDay.TotalSeconds / 6) % ($lines.Count + 1)
        if ($slot -lt $lines.Count) {
            $line = $lines[$slot]
            $face = if ($line -match '!|thirsty|check|problem|fault|offline|stopped|shut|emergency|hot') { 'curious' } elseif ($night) { 'sleepy' } else { 'blink' }
            return @($face, $line)
        }
    }
    if ($night) { return @('sleepy', 'drifting off...') }
    $look = $idleLooks[[int]([Math]::Floor([DateTime]::Now.TimeOfDay.TotalSeconds / 4)) % $idleLooks.Count]
    if ($script:festive -and -not $script:festiveWorn) { return @($look[0], [string]$script:festive.say) }   # holiday greeting
    $look
}

# ---------- rocking out to Spotify (Pip menu > Rock out to Spotify) ----------
$script:musicLoaded = $false
function Music-Playing { $script:musicOn -and ([DateTime]::Now - $script:music.seen).TotalSeconds -lt 3 }
# Tells the home hub when Pip is dancing, so the hub's Pip can dance too. Only "dancing or not" and the
# song leave Pip, and only while Rock out to Spotify is on. The hub reads this file; nothing is sent anywhere.
$NowFile = Join-Path $PSScriptRoot 'pip-now.json'
$script:nowSaid = $null; $script:nowAt = [DateTime]::MinValue
function Save-Now {
    $jam = [bool](Music-Playing)
    $song = if ($jam) { [string]$script:music.song } else { '' }
    $key = "$jam|$song"
    if ($key -ceq $script:nowSaid -and ([DateTime]::Now - $script:nowAt).TotalSeconds -lt 30) { return }   # refreshed every 30 s so a stopped Pip goes stale
    $script:nowSaid = $key; $script:nowAt = [DateTime]::Now
    try {
        $text = [ordered]@{ jam = $jam; song = $song; at = [DateTime]::UtcNow.ToString('o') } | ConvertTo-Json -Compress
        [IO.File]::WriteAllText("$NowFile.new", $text, (New-Object Text.UTF8Encoding $false))
        if (Test-Path -LiteralPath $NowFile) { [IO.File]::Replace("$NowFile.new", $NowFile, [NullString]::Value) } else { [IO.File]::Move("$NowFile.new", $NowFile) }
    } catch {}
}
function Poll-Music {
    $mu = $script:music
    if (-not $script:musicOn) { return }
    if (-not $script:musicLoaded) {   # loaded the first time it's switched on (it's dot-sourced here, so keep its function)
        $script:musicLoaded = $true
        try { . (Join-Path $PSScriptRoot 'pip-music.ps1'); ${function:script:Get-SpotifyState} = ${function:Get-SpotifyState} } catch {}
    }
    $now = [DateTime]::Now
    if ($now -ge $mu.next) {   # what's playing, every couple of seconds
        $mu.next = $now.AddSeconds(2)
        try { $st = Get-SpotifyState; $mu.ids = $st.ids; $mu.song = $st.song } catch { $mu.ids = [int[]]@(); $mu.song = '' }
        if ($now -ge $mu.nextFind -and ('PipMusic.Meter' -as [type])) {   # which speakers Spotify is using (slow, so not often)
            $mu.nextFind = $now.AddSeconds(15); [void][PipMusic.Meter]::Find($mu.ids)
        }
    }
    if (-not $mu.ids.Count) { return }
    $v = -1.0
    if ('PipMusic.Meter' -as [type]) { $v = [PipMusic.Meter]::Peak() }
    if ($v -gt 0.02) { $mu.heard = $now }
    $real = ($now - $mu.heard).TotalSeconds -lt 2   # sound is coming out of this PC
    if ($mu.song -or $real) { $mu.seen = $now }
    if (-not (Music-Playing)) { return }
    $mu.f = $mu.f + 1
    if ($real) {   # a beat is a sudden jump above the recent loudness
        $isBeat = $v -gt $mu.avg * 1.35 -and $v -gt 0.05 -and ($mu.f - $mu.lastBeat) -ge 2
        $mu.avg = $mu.avg * 0.85 + [Math]::Max(0, $v) * 0.15
        $level = [Math]::Min(1.0, [Math]::Max(0, $v) * 1.4)
    } else {   # playing on another device (like a Jam on your phone or a speaker): Pip keeps his own beat
        $isBeat = ($mu.f % 3) -eq 0
        $level = if ($isBeat) { 0.9 } else { 0.5 }
    }
    if ($isBeat) { $mu.beat = $mu.beat + 1; $mu.lastBeat = $mu.f }
    for ($i = 0; $i -lt 4; $i++) {
        $target = [int][Math]::Round($level * 12 * (0.5 + 0.5 * $script:rand.NextDouble()))
        if ($target -gt $mu.bars[$i]) { $mu.bars[$i] = $target } else { $mu.bars[$i] = [Math]::Max(0, $mu.bars[$i] - 2) }
        if ($mu.bars[$i] -ge $mu.caps[$i]) { $mu.caps[$i] = $mu.bars[$i] + 1 } elseif ($mu.f % 2) { $mu.caps[$i] = $mu.caps[$i] - 1 }
    }
}

# ---------- friends: other widgets that agreed to share their news (see PIP-LINK.md) ----------
$FriendsFile = Join-Path $PSScriptRoot 'pip-friends.json'   # holds their keys; never shared or packed
$FriendsScript = Join-Path $PSScriptRoot 'pip-friends.ps1'
. $FriendsScript
$script:friends = @()
try { $script:friends = @((Get-Content -LiteralPath $FriendsFile -Raw -Encoding UTF8 -ErrorAction Stop | ConvertFrom-Json).friends | Where-Object { $_.id -and $_.name }) } catch {}
$script:friendNews = @{}   # id -> last status and saying
$script:friendPs = $null; $script:friendJob = $null; $script:nextFriends = [DateTime]::Now.AddSeconds(8)
$HouseFile = Join-Path $PSScriptRoot 'pip-house.json'; $script:nextHouse = [DateTime]::Now   # gadgets heard around the house (pip-house.ps1), for the hub and the watch
function Save-Friends {
    try { @{ friends = @($script:friends) } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $FriendsFile -Encoding UTF8 -ErrorAction Stop }
    catch { [System.Windows.Forms.MessageBox]::Show("Pip couldn't save his friends list.", 'Pip') | Out-Null }
}
function Add-Friend {
    Add-Type -AssemblyName Microsoft.VisualBasic
    $name = [Microsoft.VisualBasic.Interaction]::InputBox("What's this widget called?`n`nFirst turn on sharing with Pip in the widget itself and copy the key it shows.", 'Add a friend', 'Watering timer').Trim()
    if (-not $name) { return }
    if ($name.Length -gt 40) { $name = $name.Substring(0, 40) }
    $addr = [Microsoft.VisualBasic.Interaction]::InputBox("$name's address on this computer or your home Wi-Fi:", 'Add a friend', 'watering.local').Trim()
    if (-not $addr) { return }
    if (-not (Split-FriendAddress $addr)) { [System.Windows.Forms.MessageBox]::Show("That doesn't look like an address. Try watering.local or 192.168.1.50", 'Pip') | Out-Null; return }
    $key = [Microsoft.VisualBasic.Interaction]::InputBox("The Pip key that $name shows (not a password):", 'Add a friend', '').Trim()
    if (-not $key) { return }
    if (-not (Test-FriendKey $key)) { [System.Windows.Forms.MessageBox]::Show("That isn't a Pip key. It should be 16 or more letters and numbers.", 'Pip') | Out-Null; return }
    $ok = [System.Windows.Forms.MessageBox]::Show("Let Pip read news from $name at $($addr)?`n`nHe asks about every 20 seconds and can't change anything there. The key is kept in pip-friends.json on this computer and sent without encryption over your network.", 'Pip - permission', 'YesNo', 'Question')
    if ($ok -ne 'Yes') { return }
    $script:friends = @($script:friends) + [pscustomobject]@{ id = [Guid]::NewGuid().ToString('N'); name = $name; address = $addr; key = $key; enabled = $true; share = $false }
    Save-Friends; $script:nextFriends = [DateTime]::Now
    Pip-Say "Saying hi to $name..." 4
}
function Poll-Friends {
    if ($script:friendJob) {
        if (-not $script:friendJob.IsCompleted) { return }
        $results = @(); try { $results = @($script:friendPs.EndInvoke($script:friendJob)) } catch {}
        $script:friendPs.Dispose(); $script:friendJob = $null
        foreach ($r in $results) {   # ignore answers for a friend you changed or switched off meanwhile
            $fr = $script:friends | Where-Object { $_.id -eq $r.id -and $_.enabled -eq $true -and $_.address -eq $r.address -and $_.key -ceq $r.key } | Select-Object -First 1
            if (-not $fr) { continue }
            $old = $script:friendNews[$fr.id]
            $said = if ($r.status -eq 'ok') { $r.say } elseif ($old) { $old.said } else { '' }
            $script:friendNews[$fr.id] = @{ status = $r.status; said = $said }
            if ($r.status -eq 'denied') { $fr.enabled = $false; Save-Friends; Pip-Say "$($fr.name) isn't sharing with me. I've stopped asking." 6; $script:notice.local = $true }
            elseif ($r.status -eq 'ok' -and $r.say -and -not ($old -and $old.said -ceq $r.say)) { Pip-Say "$($fr.name): $($r.say)" 8; $script:notice.local = $true }   # news: said straight away; not broadcast to the watch
        }
    }
    if ([DateTime]::Now -lt $script:nextFriends) { return }
    $script:nextFriends = [DateTime]::Now.AddSeconds(20)   # quick enough to keep up with the hub, light on the boards
    $ask = @($script:friends | Where-Object { $_.enabled -eq $true })
    if (-not $ask.Count) { return }
    $mood = (Current-Mood)[0]; if ($mood -eq 'guard') { $mood = 'idle' }   # security news stays here
    $script:friendPs = [PowerShell]::Create()
    [void]$script:friendPs.AddScript([IO.File]::ReadAllText($FriendsScript)).AddParameter('AskJson', (ConvertTo-Json -InputObject $ask -Depth 4)).AddParameter('Mood', $mood)
    if ([DateTime]::Now -ge $script:nextHouse) { $script:nextHouse = [DateTime]::Now.AddSeconds(55); [void]$script:friendPs.AddParameter('HouseDir', $PSScriptRoot) }   # once a minute
    $script:friendJob = $script:friendPs.BeginInvoke()
}
function Update-FriendsMenu($item) {
    $item.DropDownItems.Clear()
    foreach ($fr in $script:friends) {
        $n = $script:friendNews[$fr.id]
        $state = if ($fr.enabled -ne $true) { 'not allowed' } elseif (-not $n) { 'checking...' } else { switch ($n.status) { 'ok' { if ($n.said) { $n.said } else { 'linked' } } 'off' { 'sharing is paused' } default { "can't reach it" } } }
        $sub = New-Object System.Windows.Forms.ToolStripMenuItem ("$($fr.name): $state" -replace '&', '&&')
        $allow = New-Object System.Windows.Forms.ToolStripMenuItem 'Allowed'; $allow.Checked = ($fr.enabled -eq $true); $allow.Tag = $fr
        $allow.Add_Click({ $this.Tag.enabled = -not ($this.Tag.enabled -eq $true); $script:friendNews.Remove($this.Tag.id); Save-Friends; $script:nextFriends = [DateTime]::Now })
        $share = New-Object System.Windows.Forms.ToolStripMenuItem "Share Pip's mood with it"; $share.Checked = ($fr.share -eq $true); $share.Tag = $fr
        $share.Add_Click({ $this.Tag.share = -not ($this.Tag.share -eq $true); Save-Friends })
        $gone = New-Object System.Windows.Forms.ToolStripMenuItem 'Remove...'; $gone.Tag = $fr
        $gone.Add_Click({ $x = $this.Tag; if ([System.Windows.Forms.MessageBox]::Show("Remove $($x.name) and forget its key?", 'Pip', 'YesNo', 'Question') -eq 'Yes') { $script:friends = @($script:friends | Where-Object { $_.id -ne $x.id }); $script:friendNews.Remove($x.id); Save-Friends } })
        [void]$sub.DropDownItems.Add($allow); [void]$sub.DropDownItems.Add($share); [void]$sub.DropDownItems.Add($gone)
        [void]$item.DropDownItems.Add($sub)
    }
    [void]$item.DropDownItems.Add('Add a friend...', $null, { Add-Friend })
}

# ---------- jokes: only ones you haven't heard ----------
$JokesFile = Join-Path $PSScriptRoot 'pip-jokes.txt'
$ToldFile  = Join-Path $PSScriptRoot 'pip-jokes-told.json'
$script:joke = $null   # @{ setup; punch; start }
function Tell-Joke {
    $all = @(Get-Content -LiteralPath $JokesFile -Encoding UTF8 -ErrorAction SilentlyContinue | Where-Object { $_ -match '\|' -and $_ -notmatch '^\s*#' })
    $told = @()
    # (Windows PowerShell hands back a JSON list as one item, so unwrap it)
    try { $told = @(Get-Content -LiteralPath $ToldFile -Raw -ErrorAction Stop | ConvertFrom-Json | ForEach-Object { $_ }) } catch {}
    $fresh = @($all | Where-Object { $_.Trim() -notin $told })
    if (-not $fresh.Count) {
        $script:joke = @{ setup = "I'm out of new jokes!"; punch = "Ask Claude to teach me more."; start = [DateTime]::Now }
        return
    }
    $pick = $fresh | Get-Random
    $parts = $pick.Split('|', 2)
    $script:joke = @{ setup = $parts[0].Trim(); punch = $parts[1].Trim(); start = [DateTime]::Now }
    ConvertTo-Json -InputObject @($told + $pick.Trim()) -Compress | Set-Content -LiteralPath $ToldFile -Encoding UTF8
}

# ---------- nearby food and gas (OpenStreetMap) ----------
# Your location comes from Windows location services, or a town you type in "Set my location".
# It is sent only to OpenStreetMap's search (Overpass) when you open the Food or Gas menu.
$PlacesFile = Join-Path $PSScriptRoot 'pip-places.json'   # saved fallback location, if you set one
$script:places = @{}        # kind -> @{ time; result }
$script:placesPs = $null; $script:placesJob = $null; $script:placesKind = $null
$LookupScript = {
    param($kind, $savedLat, $savedLon, [bool]$skipDevice, $savedLabel)   # skipDevice = home address first
    $lat = $null; $lon = $null; $source = ''
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    function Get-Dist($aLat, $aLon, $bLat, $bLon) {   # km between two points
        $dLat = ($bLat - $aLat) * [Math]::PI / 180; $dLon = ($bLon - $aLon) * [Math]::PI / 180
        $h = [Math]::Sin($dLat / 2) * [Math]::Sin($dLat / 2) + [Math]::Cos($aLat * [Math]::PI / 180) * [Math]::Cos($bLat * [Math]::PI / 180) * [Math]::Sin($dLon / 2) * [Math]::Sin($dLon / 2)
        6371 * 2 * [Math]::Atan2([Math]::Sqrt($h), [Math]::Sqrt(1 - $h))
    }
    # rough town-level location from your public internet address (ipinfo.io)
    $ipLoc = $null
    try {
        $ip = Invoke-RestMethod 'https://ipinfo.io/json' -UserAgent 'PipDesktopBuddy/1.0' -TimeoutSec 8
        $ll = "$($ip.loc)".Split(',')
        if ($ll.Count -eq 2) { $ipLoc = @{ lat = [double]::Parse($ll[0], [Globalization.CultureInfo]::InvariantCulture); lon = [double]::Parse($ll[1], [Globalization.CultureInfo]::InvariantCulture); city = $ip.city } }
    } catch {}

    if ($skipDevice -and $null -ne $savedLat) {
        # home address, unless your internet address puts you more than 25 km away (then you're probably out)
        if ($ipLoc -and (Get-Dist ([double]$savedLat) ([double]$savedLon) $ipLoc.lat $ipLoc.lon) -gt 25) {
            $lat = $ipLoc.lat; $lon = $ipLoc.lon; $source = "$($ipLoc.city) (from your internet address)"
        } else {
            $lat = [double]$savedLat; $lon = [double]$savedLon; $source = if ($savedLabel) { ($savedLabel -split ',')[0] } else { 'home' }
        }
    }
    if ($null -eq $lat) {
        try {
            Add-Type -AssemblyName System.Device
            $w = New-Object System.Device.Location.GeoCoordinateWatcher 'High'   # ask for the most accurate fix (GPS if there is one)
            if ($w.TryStart($false, [TimeSpan]::FromSeconds(6))) {
                $l = $w.Position.Location
                for ($t = 0; $l.IsUnknown -and $t -lt 40; $t++) { Start-Sleep -Milliseconds 150; $l = $w.Position.Location }
                if (-not $l.IsUnknown) { $lat = $l.Latitude; $lon = $l.Longitude; $source = 'this PC' }
            }
            $w.Stop(); $w.Dispose()
        } catch {}
    }
    if ($null -eq $lat -and $ipLoc) { $lat = $ipLoc.lat; $lon = $ipLoc.lon; $source = "$($ipLoc.city) (from your internet address)" }
    if ($null -eq $lat -and $null -ne $savedLat) { $lat = [double]$savedLat; $lon = [double]$savedLon; $source = if ($savedLabel) { ($savedLabel -split ',')[0] } else { 'your saved location' } }
    if ($null -eq $lat) { return @{ error = 'nolocation' } }

    $filter = if ($kind -eq 'gas') { '["amenity"="fuel"]' } else { '["amenity"~"^(restaurant|fast_food|cafe)$"]' }
    $la = $lat.ToString([Globalization.CultureInfo]::InvariantCulture); $lo = $lon.ToString([Globalization.CultureInfo]::InvariantCulture)
    $query = "[out:json][timeout:20];(node$filter(around:5000,$la,$lo);way$filter(around:5000,$la,$lo););out center 80;"
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    function Get-Json($uri, $body, $timeout) {   # read replies as UTF-8 so names like "Café" come out right
        $resp = if ($body) { Invoke-WebRequest -Uri $uri -Method Post -Body $body -UserAgent 'PipDesktopBuddy/1.0' -TimeoutSec $timeout -UseBasicParsing }
                else { Invoke-WebRequest -Uri $uri -UserAgent 'PipDesktopBuddy/1.0' -TimeoutSec $timeout -UseBasicParsing }
        [Text.Encoding]::UTF8.GetString($resp.RawContentStream.ToArray()) | ConvertFrom-Json
    }
    # the free OpenStreetMap search servers get busy, so try a few mirrors in turn
    $r = $null
    foreach ($server in 'https://overpass-api.de/api/interpreter', 'https://overpass.kumi.systems/api/interpreter', 'https://overpass.private.coffee/api/interpreter') {
        try { $r = Get-Json $server @{ data = $query } 8; break } catch {}
    }
    function Get-Km($plat, $plon) {   # distance in km (haversine)
        $dLat = ($plat - $lat) * [Math]::PI / 180; $dLon = ($plon - $lon) * [Math]::PI / 180
        $a = [Math]::Sin($dLat / 2) * [Math]::Sin($dLat / 2) + [Math]::Cos($lat * [Math]::PI / 180) * [Math]::Cos($plat * [Math]::PI / 180) * [Math]::Sin($dLon / 2) * [Math]::Sin($dLon / 2)
        6371 * 2 * [Math]::Atan2([Math]::Sqrt($a), [Math]::Sqrt(1 - $a))
    }

    if (-not $r) {
        # backup: Photon (another OpenStreetMap search) ranks by name, so search a few words and keep what's close
        $words = if ($kind -eq 'gas') { @('gas', 'fuel', 'Esso', 'Shell', 'Petro-Canada', 'Pioneer', 'Ultramar', 'Circle K', 'Husky', 'Co-op', 'Costco', 'Canadian Tire', 'Chevron', 'Mobil', 'Fas Gas', 'Domo') | ForEach-Object { ,@($_, 'amenity:fuel') } }
                 else { @(@('restaurant','amenity:restaurant'), @('food','amenity:fast_food'), @('cafe','amenity:cafe'), @('pizza','amenity:restaurant')) }
        $seen = @{}
        $list = foreach ($w in $words) {
            try { $pr = Get-Json "https://photon.komoot.io/api/?q=$([Uri]::EscapeDataString($w[0]))&lat=$la&lon=$lo&limit=25&osm_tag=$($w[1])" $null 10 } catch { continue }
            foreach ($f in @($pr.features)) {
                $plon = [double]$f.geometry.coordinates[0]; $plat = [double]$f.geometry.coordinates[1]
                $km = Get-Km $plat $plon
                if ($km -gt 10) { continue }
                $name = $f.properties.name
                if (-not $name -or $name -in 'Fuel', 'Gas') { $name = if ($f.properties.street) { "Gas bar on $($f.properties.street)" } else { 'Gas bar' } }
                $key = '{0:N4},{1:N4}' -f $plat, $plon
                if ($seen[$key]) { continue }; $seen[$key] = 1
                [pscustomobject]@{ name = $name; km = $km; lat = $plat; lon = $plon; extra = ($w[1].Split(':')[1] -replace '_', ' ' -replace 'fuel', '') }
            }
        }
        if (-not $seen.Count -and -not $list) { return @{ error = 'network' } }
        return @{ places = @($list | Sort-Object km | Select-Object -First 8); source = $source }
    }

    $list = foreach ($el in $r.elements) {
        $plat = if ($null -ne $el.lat) { [double]$el.lat } else { [double]$el.center.lat }
        $plon = if ($null -ne $el.lon) { [double]$el.lon } else { [double]$el.center.lon }
        $name = $el.tags.name
        if (-not $name) { $name = $el.tags.brand }
        if (-not $name) { continue }
        $km = Get-Km $plat $plon
        $extra = if ($kind -eq 'gas') { $el.tags.brand } elseif ($el.tags.cuisine) { ($el.tags.cuisine -replace '_', ' ' -split ';')[0] } else { ($el.tags.amenity -replace '_', ' ') }
        [pscustomobject]@{ name = $name; km = $km; lat = $plat; lon = $plon; extra = $extra }
    }
    @{ places = @($list | Sort-Object km | Select-Object -First 8); source = $source }
}

function Start-PlacesLookup($kind, [switch]$UseGps) {
    # normally: your home address (unless your internet address says you're elsewhere); Refresh: GPS first
    if ($script:placesJob) { return }
    $saved = $null
    try { $saved = Get-Content -LiteralPath $PlacesFile -Raw -ErrorAction Stop | ConvertFrom-Json } catch {}
    $homeFirst = [bool]($saved -and $saved.prefer -and -not $UseGps)
    $script:placesKind = $kind
    $script:placesPs = [PowerShell]::Create()
    [void]$script:placesPs.AddScript($LookupScript).AddArgument($kind).AddArgument($saved.lat).AddArgument($saved.lon).AddArgument($homeFirst).AddArgument($saved.label)
    $script:placesJob = $script:placesPs.BeginInvoke()
}
function Add-RefreshItem($item, $kind) {   # find my location again (GPS / Wi-Fi) and search afresh
    [void]$item.DropDownItems.Add('-')
    $r = Add-MenuText $item 'Refresh (find me again)' $true
    $r.Tag = $kind
    $r.ToolTipText = "Gets your location fresh from Windows (GPS if your PC has it, otherwise Wi-Fi) and searches again"
    $r.Add_Click({ Refresh-Places $this.Tag })
}
function Refresh-Places($kind) {
    if ($script:placesJob) { Pip-Say 'Hang on, still looking...' 3; return }
    $script:places.Remove($kind)
    Start-PlacesLookup $kind -UseGps
    Pip-Say $(if ($kind -eq 'gas') { 'Finding you and sniffing out gas bars...' } else { 'Finding you and sniffing out food...' }) 30
}
$script:notice = $null   # something Pip says for a few seconds, like refresh news
function Pip-Say($text, $seconds) { $script:notice = @{ text = $text; until = [DateTime]::Now.AddSeconds($seconds) } }

function Poll-Places {
    if (-not $script:placesJob -or -not $script:placesJob.IsCompleted) { return }
    $res = $null
    try { $res = @($script:placesPs.EndInvoke($script:placesJob))[0] } catch {}
    $script:placesPs.Dispose(); $script:placesJob = $null
    if (-not $res) { $res = @{ error = 'network' } }
    $script:places[$script:placesKind] = @{ time = [DateTime]::Now; result = $res }
    $what = if ($script:placesKind -eq 'gas') { 'gas bars' } else { 'places to eat' }
    $news = if ($res.error -eq 'nolocation') { "I couldn't find you. Is location on?" }
            elseif ($res.error) { "I couldn't search. No internet?" }
            else { "Found $(@($res.places).Count) $what near $($res.source)!" }
    Pip-Say $news 6
    $item = if ($script:placesKind -eq 'gas') { $gasItem } else { $foodItem }
    Update-PlacesMenu $script:placesKind $item
}
function Set-MyLocation {
    Add-Type -AssemblyName Microsoft.VisualBasic
    $where = [Microsoft.VisualBasic.Interaction]::InputBox("If Windows can't tell Pip where you are, type a town or postal code and he'll search near there.`n`nIt's saved only on this PC, in pip-places.json.", 'Set my location', '')
    if (-not $where.Trim()) { return }
    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $hit = @(Invoke-RestMethod -Uri ('https://nominatim.openstreetmap.org/search?format=json&limit=1&q=' + [Uri]::EscapeDataString($where)) -UserAgent 'PipDesktopBuddy/1.0' -TimeoutSec 15)[0]
        if (-not $hit) { [System.Windows.Forms.MessageBox]::Show("Pip couldn't find '$where'. Try a town name or postal code.", 'Pip') | Out-Null; return }
        @{ lat = [double]$hit.lat; lon = [double]$hit.lon; label = $hit.display_name; prefer = $true } | ConvertTo-Json | Set-Content -LiteralPath $PlacesFile -Encoding UTF8
        $script:places = @{}   # search again from the new spot
        [System.Windows.Forms.MessageBox]::Show("Got it: $($hit.display_name)", 'Pip') | Out-Null
    } catch { [System.Windows.Forms.MessageBox]::Show("Pip couldn't look that up right now. Check your internet and try again.", 'Pip') | Out-Null }
}
# ---------- gas prices you've seen (Pip can't look them up himself, so he remembers yours) ----------
$GasPricesFile = Join-Path $PSScriptRoot 'pip-gas-prices.json'
function Get-GasKey($place) {   # a gas bar's name plus where it is, so two Esso stations stay apart
    '{0}@{1},{2}' -f $place.name, $place.lat.ToString('F4', [Globalization.CultureInfo]::InvariantCulture), $place.lon.ToString('F4', [Globalization.CultureInfo]::InvariantCulture)
}
function Get-GasPrices {
    $h = @{}
    try { (Get-Content -LiteralPath $GasPricesFile -Raw -Encoding UTF8 -ErrorAction Stop | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $h[$_.Name] = $_.Value } } catch {}
    $h
}
function Format-GasPrice($e) {   # "154.9¢/L (2 days ago)", with "old" once it's over a week
    $days = [int][Math]::Floor(([DateTime]::Now.Date - ([DateTime]$e.time).Date).TotalDays)
    $ago = if ($days -le 0) { 'today' } elseif ($days -eq 1) { 'yesterday' } else { "$days days ago" }
    $text = '{0:N1}{1}/L ({2})' -f [double]$e.price, [char]0x00A2, $ago
    if ($days -gt 7) { $text += ', old' }
    $text
}
function Set-GasPrice($key, $name) {
    Add-Type -AssemblyName Microsoft.VisualBasic
    $prices = Get-GasPrices
    $current = if ($prices[$key]) { '{0:N1}' -f [double]$prices[$key].price } else { '' }
    $typed = [Microsoft.VisualBasic.Interaction]::InputBox("What price did you see at $name?`n`nType cents per litre, like 154.9 (or dollars, like 1.549).", 'Pip - gas price', $current)
    if (-not $typed.Trim()) { return }
    $n = 0.0
    if (-not [double]::TryParse(($typed.Trim() -replace '[^0-9.,]', '' -replace ',', '.'), [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$n)) { $n = 0 }
    if ($n -gt 0 -and $n -lt 20) { $n = $n * 100 }   # 1.549 dollars -> 154.9 cents
    if ($n -lt 30 -or $n -gt 500) { [System.Windows.Forms.MessageBox]::Show("Pip didn't understand '$typed'. Try something like 154.9", 'Pip') | Out-Null; return }
    $prices[$key] = [ordered]@{ price = [Math]::Round($n, 1); time = [DateTime]::Now.ToString('s') }
    $prices | ConvertTo-Json | Set-Content -LiteralPath $GasPricesFile -Encoding UTF8
}

function Add-MenuText($item, $text, [bool]$enabled = $false) {
    $m = New-Object System.Windows.Forms.ToolStripMenuItem ($text -replace '&', '&&')
    $m.Enabled = $enabled
    [void]$item.DropDownItems.Add($m)
    $m
}
function Update-PlacesMenu($kind, $item) {
    $item.DropDownItems.Clear()
    $cached = $script:places[$kind]
    $fresh = $cached -and (([DateTime]::Now - $cached.time).TotalMinutes -lt 10)
    if (-not $fresh) {
        [void](Add-MenuText $item 'Sniffing around nearby...')
        Start-PlacesLookup $kind
        return
    }
    $res = $cached.result
    if ($res.error -eq 'nolocation') {
        [void](Add-MenuText $item "Pip couldn't get your location")
        $loc = Add-MenuText $item 'Turn on location for Pip...' $true
        $loc.ToolTipText = "Turn on Location services and 'Let desktop apps access your location'"
        $loc.Add_Click({ Start-Process 'ms-settings:privacy-location' })
        $set = Add-MenuText $item 'Set my location...' $true
        $set.Add_Click({ Set-MyLocation })
        Add-RefreshItem $item $kind
        return
    }
    if ($res.error) {
        [void](Add-MenuText $item "Couldn't search right now (no internet?)")
        Add-RefreshItem $item $kind
        return
    }
    if (-not @($res.places).Count) { [void](Add-MenuText $item 'Nothing found within 5 km') }
    $prices = if ($kind -eq 'gas') { Get-GasPrices } else { @{} }
    $cheapest = $null   # cheapest price you've seen in the last week, among these gas bars
    if ($kind -eq 'gas') {
        foreach ($place in @($res.places)) {
            $e = $prices[(Get-GasKey $place)]
            if ($e -and ([DateTime]::Now - [DateTime]$e.time).TotalDays -le 7 -and ($null -eq $cheapest -or [double]$e.price -lt $cheapest)) { $cheapest = [double]$e.price }
        }
    }
    foreach ($place in @($res.places)) {   # (not $p: that's $P, the pixel size)
        $coords = '{0},{1}' -f $place.lat.ToString([Globalization.CultureInfo]::InvariantCulture), $place.lon.ToString([Globalization.CultureInfo]::InvariantCulture)
        $label = '{0}  -  {1:N1} km' -f $place.name, $place.km
        if ($kind -ne 'gas') {
            if ($place.extra) { $label += "  ($($place.extra))" }
            $m = Add-MenuText $item $label $true
            $m.Tag = $coords
            $m.ToolTipText = 'Get directions'
            $m.Add_Click({ Start-Process ('https://www.google.com/maps/dir/?api=1&destination=' + $this.Tag) })
            continue
        }
        # gas bar: show the last price you saw there, how old it is, and the cheapest
        $key = Get-GasKey $place
        $e = $prices[$key]
        if ($e) {
            $label += '  -  ' + (Format-GasPrice $e)
            if ($null -ne $cheapest -and [double]$e.price -eq $cheapest -and ([DateTime]::Now - [DateTime]$e.time).TotalDays -le 7) { $label += '  * cheapest' }
        } else { $label += '  -  no price yet' }
        $m = Add-MenuText $item $label $true
        $dir = Add-MenuText $m 'Get directions' $true
        $dir.Tag = $coords
        $dir.Add_Click({ Start-Process ('https://www.google.com/maps/dir/?api=1&destination=' + $this.Tag) })
        $set = Add-MenuText $m 'Set price I saw...' $true
        $set.Tag = @($key, $place.name)
        $set.Add_Click({ Set-GasPrice $this.Tag[0] $this.Tag[1] })
        $gb = Add-MenuText $m 'Check prices on GasBuddy' $true
        $gb.Add_Click({ Start-Process 'https://www.gasbuddy.com/' })
    }
    [void]$item.DropDownItems.Add('-')
    $search = if ($kind -eq 'gas') { 'gas+stations+near+me' } else { 'restaurants+near+me' }
    $more = Add-MenuText $item 'More on the map...' $true
    $more.Tag = "https://www.google.com/maps/search/$search"
    $more.Add_Click({ Start-Process $this.Tag })
    [void](Add-MenuText $item ("Near {0}, checked {1:h:mm tt}" -f $res.source, $cached.time))
    Add-RefreshItem $item $kind
}

# ---------- games: one-word story ----------
# Pip's word lists. He reads the last word, guesses what kind of word it is, and picks something that fits.
$StoryWords = @{
    article = @('a', 'the', 'one', 'every', 'some')
    adj     = @('fluffy', 'sneaky', 'giant', 'tiny', 'sparkly', 'grumpy', 'soggy', 'glowing', 'mysterious', 'wobbly', 'purple', 'brave', 'sleepy', 'noisy', 'ancient', 'cheesy')
    noun    = @('cloud', 'pizza', 'dragon', 'toaster', 'wizard', 'penguin', 'sandwich', 'robot', 'banana', 'castle', 'moose', 'rainbow', 'teacup', 'hamster', 'spaceship', 'pickle', 'lighthouse', 'raccoon')
    verb    = @('danced', 'sneezed', 'exploded', 'whispered', 'tripped', 'sang', 'wobbled', 'floated', 'borrowed', 'juggled', 'ate', 'chased', 'discovered', 'hugged', 'stole', 'painted')
    prep    = @('over', 'under', 'into', 'behind', 'beside', 'with', 'through', 'around', 'onto')
    conj    = @('and', 'but', 'then', 'because', 'so')
    adverb  = @('suddenly', 'quietly', 'happily', 'accidentally', 'bravely', 'loudly')
    pronoun = @('they', 'it', 'everyone', 'nobody', 'somebody')
}
function Get-WordKind($word) {
    $w = ($word -replace '[^A-Za-z]', '').ToLower()
    foreach ($k in $StoryWords.Keys) { if ($w -in $StoryWords[$k]) { return $k } }
    if ($w -in 'is', 'was', 'were', 'went', 'had', 'did', 'saw', 'made', 'got', 'said', 'ran', 'flew', 'fell', 'took', 'found') { return 'verb' }
    if ($w -in 'he', 'she', 'we', 'i', 'you') { return 'pronoun' }
    if ($w -in 'an', 'this', 'that', 'my', 'his', 'her', 'their', 'our', 'your') { return 'article' }
    if ($w -in 'in', 'on', 'at', 'to', 'from', 'of', 'for', 'by', 'near') { return 'prep' }
    if ($w -in 'or', 'when', 'while', 'until') { return 'conj' }
    if ($w -match 'ly$') { return 'adverb' }
    if ($w -match 'ed$') { return 'verb' }
    if ($w -match '(y|ful|ous|ish|ive)$') { return 'adj' }
    'noun'
}
function Get-PipStoryWord($words) {
    $n = $words.Count
    $opening = @('Once', 'upon', 'a', 'time,')   # a classic start
    if ($n -lt 4 -and (($n -eq 0) -or (($words -join ' ') -eq ($opening[0..($n - 1)] -join ' ')))) { return $opening[$n] }
    $last = if ($n) { $words[$n - 1] } else { '.' }
    $sentenceLen = 0
    for ($i = $n - 1; $i -ge 0 -and $words[$i] -notmatch '[.!?]$'; $i--) { $sentenceLen++ }
    $kind = if ($n -eq 0 -or $last -match '[.!?]$') { 'start' } elseif ($last -match ',$') { 'clause' } else { Get-WordKind $last }
    $r = Get-Random -Maximum 100
    $nextKind = switch ($kind) {
        'start'   { if ($r -lt 60) { 'article' } else { 'pronoun' } }
        'clause'  { if ($r -lt 75) { 'article' } else { 'pronoun' } }   # after a comma
        'article' { if ($r -lt 50) { 'adj' } else { 'noun' } }
        'adj'     { if ($r -lt 75) { 'noun' } else { 'adj' } }
        'noun'    { if ($r -lt 65) { 'verb' } elseif ($r -lt 85) { 'conj' } else { 'prep' } }
        'pronoun' { if ($r -lt 80) { 'verb' } else { 'adverb' } }
        'verb'    { if ($r -lt 35) { 'prep' } elseif ($r -lt 70) { 'article' } else { 'adverb' } }
        'prep'    { 'article' }
        'conj'    { if ($r -lt 50) { 'pronoun' } else { 'article' } }
        'adverb'  { 'verb' }
        default   { 'verb' }
    }
    $word = $StoryWords[$nextKind] | Get-Random
    if ($kind -eq 'start') { $word = $word.Substring(0, 1).ToUpper() + $word.Substring(1) }
    # wrap up long sentences on a noun or an adverb
    if ($sentenceLen -ge 7 -and $nextKind -in 'noun', 'adverb') { $word += @('.', '.', '!')[(Get-Random -Maximum 3)] }
    $word
}
function Format-Story($words) {   # join the words, capitalising the start of each sentence
    $out = @(); $cap = $true
    foreach ($w in $words) {
        if ($cap -and $w.Length) { $w = $w.Substring(0, 1).ToUpper() + $w.Substring(1) }
        $out += $w; $cap = $w -match '[.!?]$'
    }
    $out -join ' '
}

$StoriesDir = Join-Path $PSScriptRoot 'stories'
$script:sg = $null   # the story game in progress

function Show-StorySetup {
    $f = New-Object System.Windows.Forms.Form
    $f.Text = 'One-word story'; $f.FormBorderStyle = 'FixedDialog'; $f.MaximizeBox = $false; $f.MinimizeBox = $false
    $f.StartPosition = 'CenterScreen'; $f.TopMost = $true; $f.ClientSize = New-Object System.Drawing.Size(320, 330)
    $f.Font = New-Object System.Drawing.Font('Segoe UI', 9)
    $lbl = New-Object System.Windows.Forms.Label; $lbl.Text = 'How many players? (not counting Pip)'; $lbl.SetBounds(16, 16, 220, 20); $f.Controls.Add($lbl)
    $count = New-Object System.Windows.Forms.NumericUpDown; $count.Minimum = 1; $count.Maximum = 6; $count.Value = 2; $count.SetBounds(240, 13, 60, 24); $f.Controls.Add($count)
    $names = @()
    for ($i = 0; $i -lt 6; $i++) {
        $l = New-Object System.Windows.Forms.Label; $l.Text = "Player $($i + 1)"; $l.SetBounds(16, 52 + $i * 32, 70, 20); $f.Controls.Add($l)
        $t = New-Object System.Windows.Forms.TextBox; $t.Text = "Player $($i + 1)"; $t.MaxLength = 20; $t.SetBounds(90, 49 + $i * 32, 210, 24); $f.Controls.Add($t)
        $names += $t
    }
    $pip = New-Object System.Windows.Forms.CheckBox; $pip.Text = 'Pip plays too (the game gets saved)'; $pip.Checked = $true; $pip.SetBounds(16, 248, 290, 22); $f.Controls.Add($pip)
    $start = New-Object System.Windows.Forms.Button; $start.Text = 'Start the story'; $start.SetBounds(16, 284, 140, 30); $f.Controls.Add($start)
    $cancel = New-Object System.Windows.Forms.Button; $cancel.Text = 'Cancel'; $cancel.SetBounds(196, 284, 104, 30); $cancel.DialogResult = 'Cancel'; $f.Controls.Add($cancel)
    $f.AcceptButton = $start; $f.CancelButton = $cancel
    $sync = { for ($i = 0; $i -lt 6; $i++) { $names[$i].Enabled = ($i -lt $count.Value) } }.GetNewClosure()
    & $sync; $count.Add_ValueChanged($sync)
    $start.Add_Click({ $f.DialogResult = 'OK'; $f.Close() }.GetNewClosure())
    if ($f.ShowDialog() -ne 'OK') { return }
    $players = @()
    for ($i = 0; $i -lt $count.Value; $i++) { $nm = $names[$i].Text.Trim(); if (-not $nm) { $nm = "Player $($i + 1)" }; $players += $nm }
    if ($pip.Checked) { $players += 'Pip' }
    Start-StoryGame $players $pip.Checked
}

function Start-StoryGame($players, [bool]$pipPlays) {
    $g = New-Object System.Windows.Forms.Form
    $g.Text = 'One-word story'; $g.StartPosition = 'CenterScreen'; $g.ClientSize = New-Object System.Drawing.Size(460, 440)
    $g.Font = New-Object System.Drawing.Font('Segoe UI', 10); $g.MinimumSize = New-Object System.Drawing.Size(400, 380)
    $turn = New-Object System.Windows.Forms.Label; $turn.Font = New-Object System.Drawing.Font('Segoe UI', 13, [System.Drawing.FontStyle]::Bold); $turn.SetBounds(14, 10, 430, 30); $turn.Anchor = 'Top,Left,Right'; $g.Controls.Add($turn)
    $story = New-Object System.Windows.Forms.TextBox; $story.Multiline = $true; $story.ReadOnly = $true; $story.ScrollBars = 'Vertical'; $story.BackColor = [System.Drawing.Color]::FromArgb(244, 251, 247); $story.Font = New-Object System.Drawing.Font('Georgia', 12)
    $story.SetBounds(14, 46, 432, 150); $story.Anchor = 'Top,Left,Right'; $g.Controls.Add($story)
    $logLbl = New-Object System.Windows.Forms.Label; $logLbl.Text = 'Who said what'; $logLbl.SetBounds(14, 204, 200, 20); $g.Controls.Add($logLbl)
    $log = New-Object System.Windows.Forms.ListBox; $log.SetBounds(14, 226, 432, 120); $log.Anchor = 'Top,Bottom,Left,Right'; $g.Controls.Add($log)
    $word = New-Object System.Windows.Forms.TextBox; $word.MaxLength = 25; $word.SetBounds(14, 358, 270, 28); $word.Anchor = 'Bottom,Left,Right'; $g.Controls.Add($word)
    $add = New-Object System.Windows.Forms.Button; $add.Text = 'Add my word'; $add.SetBounds(292, 356, 154, 30); $add.Anchor = 'Bottom,Right'; $g.Controls.Add($add)
    $hint = New-Object System.Windows.Forms.Label; $hint.ForeColor = [System.Drawing.Color]::FromArgb(160, 60, 60); $hint.SetBounds(14, 392, 280, 20); $hint.Anchor = 'Bottom,Left'; $g.Controls.Add($hint)
    $end = New-Object System.Windows.Forms.Button; $end.Text = 'The end'; $end.SetBounds(292, 394, 154, 30); $end.Anchor = 'Bottom,Right'; $g.Controls.Add($end)
    $g.AcceptButton = $add

    $file = $null
    if ($pipPlays) {   # Pip is playing: keep a record of every word and who said it
        New-Item -ItemType Directory -Force -Path $StoriesDir | Out-Null
        $file = Join-Path $StoriesDir ('story-{0:yyyy-MM-dd-HHmm}.txt' -f [DateTime]::Now)
        "One-word story, $([DateTime]::Now.ToString('dddd d MMMM yyyy, h:mm tt'))`r`nPlayers: $($players -join ', ')`r`n" | Set-Content -LiteralPath $file -Encoding UTF8
    }
    $script:sg = @{ players = $players; turn = 0; words = New-Object System.Collections.ArrayList; file = $file; done = $false
                    form = $g; turnLbl = $turn; story = $story; log = $log; word = $word; add = $add; hint = $hint }
    $pipTimer = New-Object System.Windows.Forms.Timer; $pipTimer.Interval = 1400
    $script:sg.pipTimer = $pipTimer
    $pipTimer.Add_Tick({
        $script:sg.pipTimer.Stop()
        if ($script:sg.done) { return }
        $w = Get-PipStoryWord @($script:sg.words)
        Pip-Say "My word: $w" 4
        Add-StoryWord 'Pip' $w
    })
    $add.Add_Click({
        $s = $script:sg; $typed = $s.word.Text.Trim()
        if (-not $typed) { $s.hint.Text = 'Type a word first.'; return }
        if ($typed -match '\s') { $s.hint.Text = 'Just one word, please!'; return }
        if ($typed -notmatch "^[\p{L}\p{N}'\-]+[.,!?]?$") { $s.hint.Text = 'Letters only (you can end with . , ! or ?)'; return }
        $s.hint.Text = ''; $s.word.Text = ''
        Add-StoryWord $s.players[$s.turn] $typed
    })
    $word.Add_TextChanged({ $script:sg.hint.Text = '' })
    $end.Add_Click({ Stop-StoryGame })
    $g.Add_FormClosing({ if ($script:sg -and -not $script:sg.done) { Stop-StoryGame -Closing } })
    $g.Show()
    Update-StoryTurn
}
function Add-StoryWord($who, $w) {
    $s = $script:sg
    [void]$s.words.Add($w)
    [void]$s.log.Items.Add("${who}: $w"); $s.log.TopIndex = [Math]::Max(0, $s.log.Items.Count - 1)
    $s.story.Text = Format-Story @($s.words)
    if ($s.file) { "${who}: $w" | Add-Content -LiteralPath $s.file -Encoding UTF8 }
    $s.turn = ($s.turn + 1) % $s.players.Count
    Update-StoryTurn
}
function Update-StoryTurn {
    $s = $script:sg
    $who = $s.players[$s.turn]
    $isPip = ($who -eq 'Pip') -and ($s.file)
    $s.turnLbl.Text = if ($isPip) { "Pip's turn... thinking" } else { "$who's turn" }
    $s.word.Enabled = -not $isPip; $s.add.Enabled = -not $isPip
    if ($isPip) { $s.pipTimer.Start() } else { $s.word.Focus() | Out-Null }
}
function Stop-StoryGame([switch]$Closing) {
    $s = $script:sg; if (-not $s -or $s.done) { return }
    $s.done = $true; $s.pipTimer.Stop()
    $text = Format-Story @($s.words)
    if ($s.words.Count -and $text -notmatch '[.!?]$') { $text += '.' }
    if ($s.file) { "`r`nThe story ($($s.words.Count) words):`r`n$text" | Add-Content -LiteralPath $s.file -Encoding UTF8 }
    if ($s.words.Count) { Pip-Say 'What a story! Bravo!' 5 }
    if (-not $Closing) {
        $msg = if ($s.words.Count) { "The end!`r`n`r`n$text" } else { 'No words yet, so no story this time.' }
        if ($s.file) { $msg += "`r`n`r`nSaved in stories\$(Split-Path $s.file -Leaf)" }
        [System.Windows.Forms.MessageBox]::Show($msg, 'One-word story') | Out-Null
        $s.form.Close()
    }
}

# ---------- games: Q20 (Pip guesses what you're thinking of in 20 yes/no questions) ----------
$Q20File = Join-Path $PSScriptRoot 'pip-q20.json'
$script:q20 = $null

function Get-Q20Brain {
    $kb = Get-Content -LiteralPath $Q20File -Raw -Encoding UTF8 | ConvertFrom-Json
    $n = @($kb.questions).Count
    foreach ($it in $kb.items) { $a = ($it.a -replace '\|', ''); if ($a.Length -lt $n) { $a = $a.PadRight($n, '?') }; $it.a = $a }
    $kb
}
function Save-Q20Brain($kb) { $kb | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $Q20File -Encoding UTF8 }
function Get-Q20Score($item, $asked) {   # how badly a thing disagrees with your answers so far (lower = more likely)
    $score = 0.0
    foreach ($x in $asked) {
        if ($x.ans -eq '?') { continue }
        $c = [string]$item.a[$x.qi]
        if ($c -eq '?') { $score += 0.3 } elseif ($c -ne $x.ans) { $score += 1 }
    }
    $score
}
function Get-Q20Step {   # next question, or a guess
    $s = $script:q20
    $ranked = @($s.kb.items | Where-Object { $_.name -notin $s.rejected } | ForEach-Object { [pscustomobject]@{ item = $_; score = (Get-Q20Score $_ $s.asked) } } | Sort-Object score)
    if (-not $ranked.Count) { return @{ type = 'stumped' } }
    $best = $ranked[0].score
    $alive = @($ranked | Where-Object { $_.score -le $best + 1 })          # forgives one odd answer
    $top = @($ranked | Where-Object { $_.score -eq $best })
    $guess = @{ type = 'guess'; item = ($top | Get-Random).item }
    if ($s.used -ge 19) { return $guess }                                  # last question: must guess
    if ($top.Count -eq 1 -and ($alive.Count -eq 1 -or $s.used -ge 12)) { return $guess }
    $askedIds = @($s.asked | ForEach-Object { $_.qi })
    $bestQ = -1; $bestVal = 0
    for ($qi = 0; $qi -lt @($s.kb.questions).Count; $qi++) {
        if ($qi -in $askedIds) { continue }
        $ny = @($alive | Where-Object { $_.item.a[$qi] -eq 'y' }).Count
        $nn = @($alive | Where-Object { $_.item.a[$qi] -eq 'n' }).Count
        if ($ny -eq 0 -or $nn -eq 0) { continue }
        $val = [Math]::Min($ny, $nn) * 2 + ($ny + $nn) * 0.1                 # splits the possibilities most evenly
        if ($val -gt $bestVal) { $bestVal = $val; $bestQ = $qi }
    }
    if ($bestQ -lt 0) { return $guess }
    @{ type = 'question'; qi = $bestQ }
}
function Get-Q20Name($text) {   # "giraffe" -> "a giraffe"; keeps "the moon", "ice cream", names
    $t = $text.Trim()
    if ($t -match '^(a|an|the)\s' -or $t -match '\s' -or $t -cmatch '^[A-Z]') { return $t }
    if ($t -match '^[aeiou]') { "an $t" } else { "a $t" }
}
function Find-Q20Item($kb, $name) {
    $plain = { param($x) ($x -replace '^(a|an|the)\s+', '').Trim().ToLower() }
    $want = & $plain $name
    $kb.items | Where-Object { (& $plain $_.name) -eq $want } | Select-Object -First 1
}
function Learn-Q20($name) {   # remember your answers for this thing (adds it if Pip didn't know it)
    $s = $script:q20; $kb = $s.kb
    $item = Find-Q20Item $kb $name
    if (-not $item) {
        $item = [pscustomobject]@{ name = (Get-Q20Name $name); a = ('?' * @($kb.questions).Count) }
        $kb.items += $item
    }
    $chars = $item.a.ToCharArray()
    foreach ($x in $s.asked) { if ($x.ans -ne '?' -and $chars[$x.qi] -eq '?') { $chars[$x.qi] = [char]$x.ans } }
    $item.a = -join $chars
    Save-Q20Brain $kb
    $item
}

function Show-Q20 {
    $w = New-Object System.Windows.Forms.Form
    $w.Text = 'Q20 with Pip'; $w.StartPosition = 'CenterScreen'; $w.ClientSize = New-Object System.Drawing.Size(460, 430)
    $w.Font = New-Object System.Drawing.Font('Segoe UI', 10); $w.MinimumSize = New-Object System.Drawing.Size(420, 400)
    $intro = New-Object System.Windows.Forms.Label; $intro.Text = "Think of anything: an animal, a food, a thing, even a yeti. Pip will try to guess it in 20 yes/no questions."
    $intro.SetBounds(14, 10, 432, 40); $intro.Anchor = 'Top,Left,Right'; $w.Controls.Add($intro)
    $count = New-Object System.Windows.Forms.Label; $count.ForeColor = [System.Drawing.Color]::FromArgb(90, 110, 100); $count.SetBounds(14, 54, 300, 20); $w.Controls.Add($count)
    $ask = New-Object System.Windows.Forms.Label; $ask.Font = New-Object System.Drawing.Font('Segoe UI', 14, [System.Drawing.FontStyle]::Bold)
    $ask.SetBounds(14, 76, 432, 64); $ask.Anchor = 'Top,Left,Right'; $w.Controls.Add($ask)
    $yes = New-Object System.Windows.Forms.Button; $yes.Text = 'Yes'; $yes.SetBounds(14, 146, 130, 34); $w.Controls.Add($yes)
    $no = New-Object System.Windows.Forms.Button; $no.Text = 'No'; $no.SetBounds(154, 146, 130, 34); $w.Controls.Add($no)
    $unsure = New-Object System.Windows.Forms.Button; $unsure.Text = 'Not sure'; $unsure.SetBounds(294, 146, 130, 34); $w.Controls.Add($unsure)
    $hist = New-Object System.Windows.Forms.ListBox; $hist.SetBounds(14, 192, 432, 186); $hist.Anchor = 'Top,Bottom,Left,Right'; $w.Controls.Add($hist)
    $again = New-Object System.Windows.Forms.Button; $again.Text = 'Play again'; $again.SetBounds(316, 386, 130, 32); $again.Anchor = 'Bottom,Right'; $again.Visible = $false; $w.Controls.Add($again)

    $script:q20 = @{ form = $w; count = $count; ask = $ask; yes = $yes; no = $no; unsure = $unsure; hist = $hist; again = $again }
    $yes.Add_Click({ Answer-Q20 'y' })
    $no.Add_Click({ Answer-Q20 'n' })
    $unsure.Add_Click({ Answer-Q20 '?' })
    $again.Add_Click({ Start-Q20Round })
    $w.Show()
    Start-Q20Round
}
function Start-Q20Round {
    $s = $script:q20
    $s.kb = Get-Q20Brain; $s.asked = @(); $s.rejected = @(); $s.used = 0; $s.step = $null; $s.lastGuess = $null; $s.over = $false
    $s.hist.Items.Clear(); $s.again.Visible = $false
    $s.yes.Enabled = $true; $s.no.Enabled = $true
    Pip-Say "Got something in mind? Let's play!" 4
    Next-Q20
}
function Next-Q20 {
    $s = $script:q20
    $step = Get-Q20Step
    if ($step.type -eq 'stumped') { Lose-Q20; return }
    $s.step = $step
    $s.count.Text = "Question $($s.used + 1) of 20"
    if ($step.type -eq 'guess') {
        $s.ask.Text = "Is it $($step.item.name)?"; $s.unsure.Enabled = $false
        Pip-Say "Hmm... is it $($step.item.name)?" 6
    } else {
        $s.ask.Text = $s.kb.questions[$step.qi].text; $s.unsure.Enabled = $true
        Pip-Say $s.kb.questions[$step.qi].text 6
    }
}
function Answer-Q20($ans) {
    $s = $script:q20; if ($s.over -or -not $s.step) { return }
    $s.used++
    $label = switch ($ans) { 'y' { 'Yes' } 'n' { 'No' } default { 'Not sure' } }
    if ($s.step.type -eq 'guess') {
        [void]$s.hist.Items.Add("$($s.used). Is it $($s.step.item.name)?  $label")
        if ($ans -eq 'y') { Win-Q20; return }
        $s.rejected += $s.step.item.name; $s.lastGuess = $s.step.item.name
    } else {
        [void]$s.hist.Items.Add("$($s.used). $($s.kb.questions[$s.step.qi].text)  $label")
        $s.asked += [pscustomobject]@{ qi = $s.step.qi; ans = $ans }
    }
    $s.hist.TopIndex = [Math]::Max(0, $s.hist.Items.Count - 1)
    if ($s.used -ge 20) { Lose-Q20; return }
    Next-Q20
}
function End-Q20Round {
    $s = $script:q20; $s.over = $true
    $s.yes.Enabled = $false; $s.no.Enabled = $false; $s.unsure.Enabled = $false; $s.again.Visible = $true
}
function Win-Q20 {
    $s = $script:q20
    $name = $s.step.item.name
    [void](Learn-Q20 $name)   # fill in anything Pip wasn't sure about
    $s.ask.Text = "I got it! It's $name! ($($s.used) questions)"
    Pip-Say "Yay! It's $name!" 6
    End-Q20Round
}
function Lose-Q20 {
    $s = $script:q20
    End-Q20Round
    $s.ask.Text = 'You stumped me!'
    Pip-Say 'You stumped me!' 6
    Add-Type -AssemblyName Microsoft.VisualBasic
    $what = [Microsoft.VisualBasic.Interaction]::InputBox("You win! What were you thinking of?`n`nPip will remember it for next time.", 'Q20 - you stumped Pip', '')
    if (-not $what.Trim()) { return }
    $item = Learn-Q20 $what
    $s.ask.Text = "It was $($item.name)! I'll remember that."
    Pip-Say "Ooh, $($item.name)! I'll remember." 6
    if ($s.lastGuess -and $s.lastGuess -ne $item.name) {
        $newQ = [Microsoft.VisualBasic.Interaction]::InputBox("Teach Pip a yes/no question where the answer is YES for $($item.name) but NO for $($s.lastGuess).`n`n(Leave it blank to skip.)", 'Q20 - teach Pip', '')
        if ($newQ.Trim()) {
            $kb = $s.kb
            $text = $newQ.Trim(); if ($text -notmatch '\?$') { $text += '?' }
            $kb.questions += [pscustomobject]@{ id = ('q' + @($kb.questions).Count); text = $text }
            foreach ($it in $kb.items) {
                $mark = if ($it.name -eq $item.name) { 'y' } elseif ($it.name -eq $s.lastGuess) { 'n' } else { '?' }
                $it.a = $it.a + $mark
            }
            Save-Q20Brain $kb
            $s.ask.Text = "Thanks! Now I know a new question."
        }
    }
}

# ---------- games: Hangman ----------
$HangmanFile = Join-Path $PSScriptRoot 'pip-hangman.txt'
$script:hm = $null
$script:hmUsed = @()   # words Pip already picked this session, so he doesn't repeat

function Get-HangmanWord {
    $all = @(Get-Content -LiteralPath $HangmanFile -Encoding UTF8 -ErrorAction SilentlyContinue | Where-Object { $_ -match '^\s*[^#].*:\s*\S' })
    $fresh = @($all | Where-Object { $_ -notin $script:hmUsed })
    if (-not $fresh.Count) { $script:hmUsed = @(); $fresh = $all }
    $pick = $fresh | Get-Random
    $script:hmUsed += $pick
    $parts = $pick.Split(':', 2)
    @{ hint = $parts[0].Trim(); word = $parts[1].Trim().ToUpper() }
}
function Read-SecretWord {   # a friend types a word without it showing
    $f = New-Object System.Windows.Forms.Form
    $f.Text = 'Hangman - secret word'; $f.FormBorderStyle = 'FixedDialog'; $f.MaximizeBox = $false; $f.MinimizeBox = $false
    $f.StartPosition = 'CenterScreen'; $f.TopMost = $true; $f.ClientSize = New-Object System.Drawing.Size(320, 170); $f.Font = New-Object System.Drawing.Font('Segoe UI', 9)
    $l1 = New-Object System.Windows.Forms.Label; $l1.Text = 'Secret word (letters only, no peeking!)'; $l1.SetBounds(14, 12, 290, 20); $f.Controls.Add($l1)
    $secret = New-Object System.Windows.Forms.TextBox; $secret.UseSystemPasswordChar = $true; $secret.MaxLength = 20; $secret.SetBounds(14, 34, 290, 24); $f.Controls.Add($secret)
    $l2 = New-Object System.Windows.Forms.Label; $l2.Text = 'Hint (optional), like Animal or Food'; $l2.SetBounds(14, 66, 290, 20); $f.Controls.Add($l2)
    $hint = New-Object System.Windows.Forms.TextBox; $hint.MaxLength = 20; $hint.SetBounds(14, 88, 290, 24); $f.Controls.Add($hint)
    $ok = New-Object System.Windows.Forms.Button; $ok.Text = 'Start'; $ok.SetBounds(14, 126, 120, 30); $f.Controls.Add($ok)
    $err = New-Object System.Windows.Forms.Label; $err.ForeColor = [System.Drawing.Color]::FromArgb(160, 60, 60); $err.SetBounds(142, 132, 170, 20); $f.Controls.Add($err)
    $f.AcceptButton = $ok
    $ok.Add_Click({
        if ($secret.Text.Trim() -notmatch '^[A-Za-z]{2,20}$') { $err.Text = 'Use 2-20 letters, no spaces.'; return }
        $f.DialogResult = 'OK'; $f.Close()
    }.GetNewClosure())
    if ($f.ShowDialog() -ne 'OK') { return $null }
    @{ hint = $(if ($hint.Text.Trim()) { $hint.Text.Trim() } else { 'Secret word' }); word = $secret.Text.Trim().ToUpper() }
}

function Show-Hangman {
    $w = New-Object System.Windows.Forms.Form
    $w.Text = 'Hangman with Pip'; $w.StartPosition = 'CenterScreen'; $w.FormBorderStyle = 'FixedDialog'; $w.MaximizeBox = $false
    $w.ClientSize = New-Object System.Drawing.Size(520, 400); $w.Font = New-Object System.Drawing.Font('Segoe UI', 10); $w.KeyPreview = $true
    $pic = New-Object System.Windows.Forms.Panel; $pic.SetBounds(14, 14, 170, 200); $pic.BackColor = [System.Drawing.Color]::FromArgb(244, 251, 247); $w.Controls.Add($pic)
    $hintLbl = New-Object System.Windows.Forms.Label; $hintLbl.SetBounds(200, 18, 300, 22); $hintLbl.ForeColor = [System.Drawing.Color]::FromArgb(90, 110, 100); $w.Controls.Add($hintLbl)
    $wordLbl = New-Object System.Windows.Forms.Label; $wordLbl.Font = New-Object System.Drawing.Font('Consolas', 22, [System.Drawing.FontStyle]::Bold); $wordLbl.SetBounds(200, 46, 310, 80); $w.Controls.Add($wordLbl)
    $status = New-Object System.Windows.Forms.Label; $status.SetBounds(200, 132, 310, 44); $w.Controls.Add($status)
    $mode = New-Object System.Windows.Forms.ComboBox; $mode.DropDownStyle = 'DropDownList'; [void]$mode.Items.AddRange(@('Pip picks the word', 'A friend types a word')); $mode.SelectedIndex = 0
    $mode.SetBounds(200, 182, 180, 26); $w.Controls.Add($mode)
    $newBtn = New-Object System.Windows.Forms.Button; $newBtn.Text = 'New game'; $newBtn.SetBounds(390, 180, 120, 30); $w.Controls.Add($newBtn)
    $letters = @{}
    $i = 0
    foreach ($ch in [char[]]'ABCDEFGHIJKLMNOPQRSTUVWXYZ') {
        $b = New-Object System.Windows.Forms.Button; $b.Text = [string]$ch; $b.Tag = [string]$ch
        $b.SetBounds((14 + ($i % 13) * 38), (232 + [Math]::Floor($i / 13) * 42), 34, 36)
        $b.Add_Click({ Guess-Hangman $this.Tag })
        $w.Controls.Add($b); $letters[[string]$ch] = $b; $i++
    }
    $help = New-Object System.Windows.Forms.Label; $help.Text = 'Click a letter or just type it. 6 wrong guesses and the drawing is done!'; $help.SetBounds(14, 324, 496, 20)
    $help.ForeColor = [System.Drawing.Color]::FromArgb(90, 110, 100); $w.Controls.Add($help)

    $script:hm = @{ form = $w; pic = $pic; hint = $hintLbl; word = $wordLbl; status = $status; mode = $mode; letters = $letters }
    $pic.Add_Paint({ param($sender, $ev) Draw-Hangman $ev.Graphics })
    $w.Add_KeyPress({ $k = ([string]$_.KeyChar).ToUpper(); if ($k -match '^[A-Z]$') { Guess-Hangman $k; $_.Handled = $true } })
    $newBtn.Add_Click({ New-HangmanRound })
    $w.Show()
    New-HangmanRound
}
function New-HangmanRound {
    $s = $script:hm
    $pick = if ($s.mode.SelectedIndex -eq 1) { Read-SecretWord } else { Get-HangmanWord }
    if (-not $pick) { return }
    $s.secret = $pick.word; $s.guessed = @(); $s.wrong = 0; $s.over = $false
    $size = if ($pick.word.Length -gt 12) { 13 } elseif ($pick.word.Length -gt 8) { 17 } else { 22 }   # long answers get smaller letters
    $s.word.Font = New-Object System.Drawing.Font('Consolas', $size, [System.Drawing.FontStyle]::Bold)
    $s.hint.Text = "Hint: $($pick.hint)  ($(($pick.word -replace '[^A-Z]', '').Length) letters)"
    foreach ($b in $s.letters.Values) { $b.Enabled = $true; $b.BackColor = [System.Drawing.SystemColors]::Control }
    Update-Hangman
    $s.status.Text = 'Guess a letter!'
    Pip-Say "I've got a word! $($pick.hint), $(($pick.word -replace '[^A-Z]', '').Length) letters." 5
}
function Update-Hangman {
    $s = $script:hm
    # spaces, hyphens and digits show from the start; only letters are hidden
    $s.word.Text = (($s.secret.ToCharArray() | ForEach-Object { $c = [string]$_; if ($c -notmatch '[A-Z]' -or $c -in $s.guessed -or $s.over) { if ($c -eq ' ') { ' ' } else { $c } } else { '_' } }) -join ' ')
    $s.pic.Invalidate()
}
function Guess-Hangman($letter) {
    $s = $script:hm
    if (-not $s -or $s.over -or $letter -in $s.guessed) { return }
    $s.guessed += $letter
    $btn = $s.letters[$letter]; $btn.Enabled = $false
    if ($s.secret.Contains($letter)) {
        $btn.BackColor = [System.Drawing.Color]::FromArgb(192, 230, 200)
        $hits = ($s.secret.ToCharArray() | Where-Object { [string]$_ -eq $letter }).Count
        $s.status.Text = if ($hits -gt 1) { "Yes! There are $hits $letter's." } else { "Yes! There's one $letter." }
        Pip-Say $(@('Nice one!', 'Yes!', 'Good guess!', 'Ooh, getting closer!') | Get-Random) 3
    } else {
        $btn.BackColor = [System.Drawing.Color]::FromArgb(240, 200, 200)
        $s.wrong++
        $s.status.Text = "No $letter. $(6 - $s.wrong) wrong guesses left."
        Pip-Say $(@('Uh oh!', 'Nope!', 'Not that one!', 'Eek!') | Get-Random) 3
    }
    $missing = @($s.secret.ToCharArray() | Where-Object { [string]$_ -match '[A-Z]' -and [string]$_ -notin $s.guessed })
    if (-not $missing.Count) {
        $s.over = $true; $s.status.Text = "You got it: $($s.secret)! Well done!"
        Pip-Say "You got it! $($s.secret)!" 6
    } elseif ($s.wrong -ge 6) {
        $s.over = $true; $s.status.Text = "Out of guesses! The word was $($s.secret)."
        Pip-Say "Aww! It was $($s.secret)." 6
    }
    if ($s.over) { foreach ($b in $s.letters.Values) { $b.Enabled = $false } }
    Update-Hangman
}
function Draw-Hangman($gr) {   # a simple stick drawing, one part per wrong guess
    $s = $script:hm; if (-not $s) { return }
    $gr.SmoothingMode = 'AntiAlias'
    $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(43, 93, 70)), 4
    $gr.DrawLine($pen, 20, 185, 150, 185); $gr.DrawLine($pen, 50, 185, 50, 20); $gr.DrawLine($pen, 50, 20, 115, 20); $gr.DrawLine($pen, 115, 20, 115, 40)
    $body = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(79, 168, 126)), 4
    if ($s.wrong -ge 1) { $gr.DrawEllipse($body, 100, 40, 30, 30) }
    if ($s.wrong -ge 2) { $gr.DrawLine($body, 115, 70, 115, 120) }
    if ($s.wrong -ge 3) { $gr.DrawLine($body, 115, 82, 95, 105) }
    if ($s.wrong -ge 4) { $gr.DrawLine($body, 115, 82, 135, 105) }
    if ($s.wrong -ge 5) { $gr.DrawLine($body, 115, 120, 98, 152) }
    if ($s.wrong -ge 6) { $gr.DrawLine($body, 115, 120, 132, 152) }
    $pen.Dispose(); $body.Dispose()
}

# ---------- phone link: Pip on your Android or iPhone, over home Wi-Fi ----------
# Off until you turn it on (Pip menu > Phone link). Only answers devices on your home network,
# and everything except the page itself needs the 6-digit pairing code.
$PhonePort = 4211
$PhoneFile = Join-Path $PSScriptRoot 'pip-phone.json'
$PhonePage = Join-Path $PSScriptRoot 'pip-phone.html'
$script:phoneListener = $null
function Get-PhoneKey([switch]$New) {
    $k = $null
    if (-not $New) { try { $k = [string](Get-Content -LiteralPath $PhoneFile -Raw -ErrorAction Stop | ConvertFrom-Json).key } catch {} }
    if ($k -notmatch '^\d{6}$') {
        $bytes = New-Object byte[] 4; [System.Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
        $k = '{0:D6}' -f ([BitConverter]::ToUInt32($bytes, 0) % 1000000)
        @{ key = $k } | ConvertTo-Json | Set-Content -LiteralPath $PhoneFile -Encoding UTF8
    }
    $k
}
function Get-PhoneAddresses {   # this PC's addresses on the home network
    foreach ($nic in [System.Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces()) {
        if ($nic.OperationalStatus -ne 'Up' -or $nic.NetworkInterfaceType -notin 'Wireless80211', 'Ethernet' -or $nic.Description -match 'Virtual|VirtualBox|Hyper-V|VPN') { continue }
        foreach ($ua in $nic.GetIPProperties().UnicastAddresses) { if ($ua.Address.AddressFamily -eq 'InterNetwork') { "http://$($ua.Address):$PhonePort" } }
    }
}
function Start-PhoneLink {
    if ($script:phoneListener) { return $true }
    try {
        $l = New-Object System.Net.Sockets.TcpListener ([System.Net.IPAddress]::Any), $PhonePort
        $l.Start(); $script:phoneListener = $l; $true
    } catch { [System.Windows.Forms.MessageBox]::Show("Pip couldn't open the phone link (port $PhonePort is busy).", 'Pip') | Out-Null; $false }
}
# Wrong pairing codes: 8 different ones from a device (or 100 in all) and Pip stops listening to codes for 15 minutes.
$script:phoneMisses = @{}   # address -> @{ count; last; since }; '*' is everyone together
function Test-PhoneLocked([string]$who) {
    foreach ($w in $who, '*') {
        $m = $script:phoneMisses[$w]
        if (-not $m) { continue }
        if (([DateTime]::Now - $m.since).TotalMinutes -ge 15) { $script:phoneMisses.Remove($w); continue }
        if ($m.count -ge $(if ($w -eq '*') { 100 } else { 8 })) { return $true }
    }
    $false
}
function Add-PhoneMiss([string]$who, [string]$code) {
    if (-not $code) { return }   # no code yet: the phone just opened the page
    $m = $script:phoneMisses[$who]
    if ($m -and $m.last -eq $code) { return }   # the same old code again isn't guessing
    foreach ($w in $who, '*') {
        if (-not $script:phoneMisses[$w]) { $script:phoneMisses[$w] = @{ count = 0; last = ''; since = [DateTime]::Now } }
        $script:phoneMisses[$w].count++; $script:phoneMisses[$w].last = $code; $script:phoneMisses[$w].since = [DateTime]::Now
    }
}
function Stop-PhoneLink { if ($script:phoneListener) { try { $script:phoneListener.Stop() } catch {}; $script:phoneListener = $null } }
function Test-HomeNetwork($ip) {   # private addresses only: 10.x, 172.16-31.x, 192.168.x, this PC
    if ($ip.IsIPv4MappedToIPv6) { $ip = $ip.MapToIPv4() }
    if ($ip.AddressFamily -ne 'InterNetwork') { return [System.Net.IPAddress]::IsLoopback($ip) }
    $b = $ip.GetAddressBytes()
    ($b[0] -eq 10) -or ($b[0] -eq 127) -or ($b[0] -eq 172 -and $b[1] -ge 16 -and $b[1] -le 31) -or ($b[0] -eq 192 -and $b[1] -eq 168)
}
function Poll-Phone {
    if (-not $script:phoneListener) { return }
    for ($n = 0; $n -lt 4 -and $script:phoneListener.Pending(); $n++) {
        $client = $script:phoneListener.AcceptTcpClient()
        try { Invoke-PhoneRequest $client } catch {} finally { $client.Close() }
    }
}
function Send-PhoneResponse($stream, [int]$status, $type, $content) {
    $bytes = if ($content -is [byte[]]) { $content } else { [Text.Encoding]::UTF8.GetBytes([string]$content) }
    $reason = @{ 200 = 'OK'; 400 = 'Bad Request'; 401 = 'Unauthorized'; 404 = 'Not Found'; 429 = 'Too Many Requests' }[$status]
    $head = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 $status $reason`r`nContent-Type: $type`r`nContent-Length: $($bytes.Length)`r`nCache-Control: no-store`r`nConnection: close`r`n`r`n")
    $stream.Write($head, 0, $head.Length); $stream.Write($bytes, 0, $bytes.Length); $stream.Flush()
}
function Invoke-PhoneRequest($client) {
    if (-not (Test-HomeNetwork $client.Client.RemoteEndPoint.Address)) { return }
    $client.ReceiveTimeout = 2000; $client.SendTimeout = 2000
    $ns = $client.GetStream()
    $ms = New-Object System.IO.MemoryStream; $buf = New-Object byte[] 8192
    $headerEnd = -1; $length = 0
    while ($ms.Length -lt 262144) {   # read the request (up to 256 KB)
        $got = $ns.Read($buf, 0, $buf.Length); if ($got -le 0) { break }
        $ms.Write($buf, 0, $got)
        $text = [Text.Encoding]::ASCII.GetString($ms.ToArray())
        if ($headerEnd -lt 0) { $headerEnd = $text.IndexOf("`r`n`r`n"); if ($headerEnd -ge 0 -and $text -match '(?im)^Content-Length:\s*(\d+)') { $length = [int]$Matches[1] } }
        if ($headerEnd -ge 0 -and $ms.Length -ge $headerEnd + 4 + $length) { break }
    }
    if ($headerEnd -lt 0) { return }
    $all = $ms.ToArray()
    $head = [Text.Encoding]::ASCII.GetString($all, 0, $headerEnd)
    $body = if ($length -gt 0) { [Text.Encoding]::UTF8.GetString($all, $headerEnd + 4, [Math]::Min($length, $all.Length - $headerEnd - 4)) } else { '' }
    $first = ($head -split "`r`n")[0] -split ' '
    $method = $first[0]; $target = $first[1]
    $path = ($target -split '\?')[0]
    $query = @{}; if ($target -match '\?(.*)$') { foreach ($pair in $Matches[1] -split '&') { $kv = $pair -split '=', 2; $query[[Uri]::UnescapeDataString($kv[0])] = [Uri]::UnescapeDataString("$($kv[1])") } }
    $sentKey = if ($head -match '(?im)^X-Pip-Key:\s*(\S+)') { $Matches[1] } else { $query['key'] }

    $json = 'application/json; charset=utf-8'
    if ($path -in '/', '/index.html') { Send-PhoneResponse $ns 200 'text/html; charset=utf-8' ([IO.File]::ReadAllBytes($PhonePage)); return }
    if ($path -notlike '/api/*') { Send-PhoneResponse $ns 404 'text/plain' 'Not found'; return }
    $who = [string]$client.Client.RemoteEndPoint.Address
    if (Test-PhoneLocked $who) { Send-PhoneResponse $ns 429 $json '{"error":"wait"}'; return }
    if ($sentKey -ne (Get-PhoneKey)) { Add-PhoneMiss $who $sentKey; Send-PhoneResponse $ns 401 $json '{"error":"pair"}'; return }
    $in = $null; if ($body) { try { $in = $body | ConvertFrom-Json } catch { Send-PhoneResponse $ns 400 $json '{"error":"bad json"}'; return } }

    $out = switch ("$method $path") {
        'GET /api/state' {
            Update-Festive
            $cm = Current-Mood
            $fest = if ($script:festive) { @{ id = $script:festive.id; sky = $script:festive.sky; worn = [bool]$script:festiveWorn } } else { $null }
            @{ mood = $cm[0]; say = [string]$cm[1]; festive = $fest; outfit = $script:outfit; bg = (Get-Background); background = $script:background; skin = $script:skin }
        }
        'POST /api/background' {
            $id = [string]$in.id
            if (-not $BACKGROUNDS.Contains($id)) { Send-PhoneResponse $ns 400 $json '{"error":"unknown background"}'; return }
            Set-Background $id; @{ ok = $true }
        }
        'GET /api/guard' { Read-Guard; @{ where = 'pc'; on = [bool]$script:guardOn; guard = $script:guard } }   # read-only: changes stay on the PC
        'GET /api/gadgets' { Read-Guard; @{ where = 'pc'; checked = $(if ($script:guard) { $script:guard.checked } else { $null }); nearby = @($(if ($script:guard) { $script:guard.nearby } else { @() })) } }
        'GET /api/house' { if (Test-Path -LiteralPath $HouseFile) { Send-PhoneResponse $ns 200 $json ([IO.File]::ReadAllBytes($HouseFile)); return }; @{ checked = $null; places = @(); nearby = @() } }   # what the whole house heard
        'POST /api/gadgets/scan' { Request-GadgetScan; $script:nextHouse = [DateTime]::Now; $script:nextFriends = [DateTime]::Now.AddSeconds(8); @{ ok = $true } }   # only listens again; changes nothing
        'GET /api/friends' {   # for the watch: names and news only. Their keys and addresses never leave this PC, and nothing can be changed from here
            @{ friends = @(foreach ($fr in $script:friends) {
                $n = $script:friendNews[$fr.id]
                @{ name = [string]$fr.name; enabled = ($fr.enabled -eq $true); share = ($fr.share -eq $true); status = $(if ($n) { [string]$n.status } else { '' }); said = $(if ($n) { [string]$n.said } else { '' }) }
            }) }
        }
        'POST /api/gasprice' {   # a price you saw, typed on the watch
            $n = 0.0; $la = 0.0; $lo = 0.0
            try { $n = [double]$in.price; $la = [double]$in.lat; $lo = [double]$in.lon } catch {}
            $name = ([string]$in.name).Trim()
            if (-not $name -or $name.Length -gt 100 -or $n -lt 30 -or $n -gt 500) { Send-PhoneResponse $ns 400 $json '{"error":"bad price"}'; return }
            # use the gas bar's exact name from the last search (the watch only shows plain letters)
            $spot = @($script:places['gas'].result.places | Where-Object { $_ -and [Math]::Abs($_.lat - $la) -lt 0.00005 -and [Math]::Abs($_.lon - $lo) -lt 0.00005 })[0]
            if (-not $spot) { Send-PhoneResponse $ns 400 $json '{"error":"unknown place"}'; return }
            $prices = Get-GasPrices
            $prices[(Get-GasKey $spot)] = [ordered]@{ price = [Math]::Round($n, 1); time = [DateTime]::Now.ToString('s') }
            $prices | ConvertTo-Json | Set-Content -LiteralPath $GasPricesFile -Encoding UTF8
            @{ ok = $true }
        }
        'POST /api/joke' { Tell-Joke; @{ setup = $script:joke.setup; punch = $script:joke.punch } }
        'POST /api/wave' { $script:winkUntil = [DateTime]::Now.AddSeconds(3); Pip-Say 'Hi! Someone is waving from their phone!' 4; @{ ok = $true } }
        'GET /api/festive' { Send-PhoneResponse $ns 200 $json ([IO.File]::ReadAllBytes((Join-Path $PSScriptRoot 'pip-festive.json'))); return }
        'GET /api/hangman' { Send-PhoneResponse $ns 200 'text/plain; charset=utf-8' ([IO.File]::ReadAllBytes($HangmanFile)); return }
        'GET /api/q20' { Send-PhoneResponse $ns 200 $json ((Get-Q20Brain) | ConvertTo-Json -Depth 5 -Compress); return }
        'POST /api/q20/learn' { Learn-Q20FromPhone $in }
        'GET /api/places' {
            $kind = if ($query['kind'] -eq 'gas') { 'gas' } else { 'food' }
            $cached = $script:places[$kind]
            if ($cached -and (([DateTime]::Now - $cached.time).TotalMinutes -lt 10)) {
                $res = $cached.result
                if ($res.error) { @{ error = $res.error } }
                else {
                    $prices = if ($kind -eq 'gas') { Get-GasPrices } else { @{} }
                    $list = @(foreach ($pl in @($res.places)) {
                        $e = $prices[(Get-GasKey $pl)]
                        @{ name = $pl.name; km = [Math]::Round($pl.km, 2); lat = $pl.lat; lon = $pl.lon; extra = [string]$pl.extra; price = $(if ($e) { Format-GasPrice $e } else { '' }) }
                    })
                    @{ places = $list; source = $res.source }
                }
            } else { Start-PlacesLookup $kind; @{ pending = $true } }
        }
        'POST /api/skin' {
            $id = [string]$in.id
            if ($id -and -not ($SKIN_LIST | Where-Object { $_.id -eq $id })) { Send-PhoneResponse $ns 400 $json '{"error":"unknown colour"}'; return }
            Set-Skin $id; @{ ok = $true }
        }
        'POST /api/outfit' {
            $id = [string]$in.id
            if ($id -and -not ($script:allOutfits | Where-Object { $_.id -eq $id })) { Send-PhoneResponse $ns 400 $json '{"error":"unknown outfit"}'; return }
            $script:outfit = $id; Save-Settings; $script:festiveDay = [DateTime]::MinValue
            foreach ($mi in $outfitItem.DropDownItems) { $mi.Checked = ($mi.Tag -eq $id) }
            @{ ok = $true }
        }
        'POST /api/story' { Save-PhoneStory $in; @{ ok = $true } }
        'POST /api/poem' {
            New-Item -ItemType Directory -Force -Path $StoriesDir | Out-Null
            $out = @("$([string]$in.form) (written on a phone), $([DateTime]::Now.ToString('dddd d MMMM yyyy, h:mm tt'))", "Poets: $((@($in.players) | ForEach-Object { [string]$_ }) -join ', ')", '', [string]$in.poem, '', 'Who wrote what:')
            $ls = @($in.lines); $ws = @($in.who); for ($i = 0; $i -lt $ls.Count; $i++) { $out += "  $([string]$ws[$i]): $([string]$ls[$i])" }
            $out | Set-Content -LiteralPath (Join-Path $StoriesDir ('poem-{0:yyyy-MM-dd-HHmm}-phone.txt' -f [DateTime]::Now)) -Encoding UTF8
            Pip-Say 'A new poem from the phone!' 4
            @{ ok = $true }
        }
        default { Send-PhoneResponse $ns 404 $json '{"error":"unknown"}'; return }
    }
    Send-PhoneResponse $ns 200 $json ($out | ConvertTo-Json -Depth 6 -Compress)
}
function Learn-Q20FromPhone($in) {   # same learning as the desktop game, without disturbing a desktop game in progress
    $saved = $script:q20
    try {
        $kb = Get-Q20Brain
        $asked = @(foreach ($x in @($in.asked)) { if ($null -ne $x.qi -and [string]$x.ans -in 'y', 'n', '?') { [pscustomobject]@{ qi = [int]$x.qi; ans = [string]$x.ans } } })
        $script:q20 = @{ kb = $kb; asked = $asked }
        $item = Learn-Q20 ([string]$in.name)
        $text = ([string]$in.question).Trim()
        if ($text -and $in.lastGuess -and $in.lastGuess -ne $item.name) {
            if ($text -notmatch '\?$') { $text += '?' }
            $kb.questions += [pscustomobject]@{ id = ('q' + @($kb.questions).Count); text = $text }
            foreach ($it in $kb.items) { $it.a = $it.a + $(if ($it.name -eq $item.name) { 'y' } elseif ($it.name -eq $in.lastGuess) { 'n' } else { '?' }) }
            Save-Q20Brain $kb
        }
        Pip-Say "Someone taught me about $($item.name)!" 5
        @{ name = $item.name }
    } finally { $script:q20 = $saved }
}
function Save-PhoneStory($in) {
    New-Item -ItemType Directory -Force -Path $StoriesDir | Out-Null
    $file = Join-Path $StoriesDir ('story-{0:yyyy-MM-dd-HHmm}-phone.txt' -f [DateTime]::Now)
    $lines = @("One-word story (played on a phone), $([DateTime]::Now.ToString('dddd d MMMM yyyy, h:mm tt'))", "Players: $((@($in.players) | ForEach-Object { [string]$_ }) -join ', ')", '')
    $lines += @(foreach ($t in @($in.turns)) { "$([string]$t.who): $([string]$t.word)" })
    $lines += @('', "The story ($(@($in.turns).Count) words):", [string]$in.story)
    $lines | Set-Content -LiteralPath $file -Encoding UTF8
    Pip-Say 'A new story from the phone!' 4
}
function Show-PhoneLink {
    if (-not $script:phoneOn) {
        $ok = [System.Windows.Forms.MessageBox]::Show("Turn on the phone link?`n`nPip will be reachable from phones on your home Wi-Fi (with a pairing code), so you can play with him on Android or iPhone.`n`nWindows may ask whether to allow PowerShell on private networks: choose Allow so your phone can connect.", 'Pip - phone link', 'YesNo', 'Question')
        if ($ok -ne 'Yes') { return }
        if (-not (Start-PhoneLink)) { return }
        $script:phoneOn = $true; Save-Settings
    }
    $links = @(Get-PhoneAddresses)
    $msg = "On your phone (on the same Wi-Fi), open:`n`n    $($links -join "`n    ")`n`nPairing code:   $(Get-PhoneKey)`n`nThen use Share > Add to Home Screen to keep Pip like an app.`n`nTurn the phone link off?"
    $r = [System.Windows.Forms.MessageBox]::Show($msg, 'Pip - phone link', 'YesNo', 'Information')
    if ($r -eq 'Yes') { Stop-PhoneLink; $script:phoneOn = $false; Save-Settings }
}

# ---------- games: Haiku & poems (players and Pip take turns writing lines) ----------
$POEM_FORMS = [ordered]@{
    haiku    = @{ name = 'Haiku';            syl = @(5, 7, 5);          rhyme = '';      note = '3 lines: 5, 7 and 5 syllables' }
    tanka    = @{ name = 'Tanka';            syl = @(5, 7, 5, 7, 7);    rhyme = '';      note = '5 lines: 5, 7, 5, 7 and 7 syllables' }
    cinquain = @{ name = 'Cinquain';         syl = @(2, 4, 6, 8, 2);    rhyme = '';      note = '5 lines: 2, 4, 6, 8 and 2 syllables' }
    limerick = @{ name = 'Limerick';         syl = @(8, 8, 5, 5, 8);    rhyme = 'AABBA'; note = '5 bouncy lines that rhyme AABBA' }
    couplets = @{ name = 'Rhyming couplets'; syl = @();                 rhyme = 'pairs'; note = 'pairs of lines that rhyme (up to 12 lines)' }
    acrostic = @{ name = 'Acrostic';         syl = @();                 rhyme = '';      note = 'each line starts with the next letter of your word' }
    free     = @{ name = 'Free verse';       syl = @();                 rhyme = '';      note = 'any lines you like (up to 16)' }
}
$PoemWords = @{
    adj    = @('soft', 'bright', 'quiet', 'gentle', 'silver', 'golden', 'sleepy', 'misty', 'tiny', 'giant', 'fluffy', 'happy', 'cold', 'warm', 'wild', 'shiny', 'purple', 'rainy', 'windy', 'sparkly', 'lazy', 'brave', 'ancient', 'sneaky', 'jolly', 'velvet', 'yellow', 'icy')
    noun   = @('cloud', 'rain', 'sun', 'moon', 'star', 'sky', 'wind', 'snow', 'leaf', 'tree', 'river', 'mountain', 'bird', 'frog', 'dream', 'puddle', 'rainbow', 'pizza', 'teacup', 'dragon', 'morning', 'garden', 'ocean', 'meadow', 'lantern', 'kitten', 'robot', 'pebble')
    verb   = @('drifts', 'sings', 'sleeps', 'glows', 'dances', 'whispers', 'falls', 'shines', 'wanders', 'giggles', 'floats', 'waits', 'hums', 'sparkles', 'tumbles', 'wobbles')
    vbase  = @('sing', 'glow', 'dance', 'drift', 'sleep', 'shine', 'wander', 'float', 'hum', 'chase', 'paint', 'find')
    adverb = @('softly', 'slowly', 'gently', 'quietly', 'brightly', 'sleepily', 'happily', 'always', 'never')
    place  = @('over the hill', 'in the garden', 'across the sky', 'by the river', 'under the moon', 'through the window', 'on my roof', 'in the morning', 'near the ocean', 'past the clouds', 'in the rain')
}
$PoemTemplates = @('{adj} {noun} {verb}', 'the {noun} {verb} {adverb}', '{noun} {verb} {place}', 'a {adj} {noun} {place}', '{adverb} the {adj} {noun} {verb}',
    'the {adj} {noun} {verb} {place}', '{adj} {noun} and {adj} {noun}', 'I {vbase} the {adj} {noun}', '{adj}, {adj} {noun}', '{noun}', '{adj} {noun}',
    'the {noun} {verb}', '{noun} {verb} {adverb} {place}', 'oh {adj} {noun}, why do you {vbase}?', '{adj} {noun}', 'the {adj} {noun}')
$PoemRhymeTemplates = @('and the {noun} whispered {E}', 'a {adj} {noun} said {E}', '{adverb} the {noun} sang {E}', 'with a {adj} {noun} and a {E}', 'the {adj} {noun} {verb} like a {E}', 'the {noun} {verb} {E}')
$PoemRhymes = @(
    @('day', 'way', 'play', 'gray', 'hay', 'bay', 'stay', 'say', 'sway', 'away'), @('night', 'light', 'bright', 'flight', 'sight', 'kite', 'white', 'bite'),
    @('moon', 'soon', 'noon', 'balloon', 'spoon', 'raccoon'), @('tree', 'bee', 'free', 'sea', 'tea', 'me', 'see', 'glee', 'key'),
    @('rain', 'train', 'plain', 'again', 'brain', 'chain'), @('ball', 'fall', 'tall', 'small', 'wall', 'call', 'hall'),
    @('sing', 'spring', 'wing', 'king', 'ring', 'swing', 'thing'), @('snow', 'glow', 'slow', 'grow', 'show', 'below', 'throw', 'know'),
    @('cake', 'lake', 'snake', 'awake', 'shake', 'bake'), @('cat', 'hat', 'bat', 'flat', 'mat', 'hat', 'splat'), @('cloud', 'loud', 'proud', 'crowd'),
    @('star', 'far', 'car', 'jar', 'guitar'), @('frog', 'fog', 'log', 'dog'), @('bed', 'red', 'sled', 'bread', 'head'),
    @('blue', 'shoe', 'zoo', 'true', 'two', 'glue', 'flew', 'new', 'you'), @('sky', 'fly', 'high', 'pie', 'why', 'goodbye'),
    @('line', 'shine', 'fine', 'pine', 'nine', 'mine'), @('sleep', 'deep', 'sheep', 'keep', 'peep'), @('fun', 'sun', 'run', 'bun', 'done', 'one')
)
$PoemStarters = @{ a = 'always'; b = 'bright'; c = 'clouds'; d = 'dancing'; e = 'every'; f = 'fluffy'; g = 'gentle'; h = 'happy'; i = 'icy'; j = 'jolly'; k = 'kindly'; l = 'lazy'; m = 'misty'
    n = 'nearby'; o = 'only'; p = 'purple'; q = 'quietly'; r = 'rainy'; s = 'sleepy'; t = 'tiny'; u = 'under'; v = 'velvet'; w = 'windy'; x = 'x-rays'; y = 'yellow'; z = 'zooming' }

function Get-Syllables($text) {   # a close-enough English syllable count
    $total = 0
    foreach ($w in ($text.ToLower() -split '[\s\-]+')) {
        $w = $w -replace '[^a-z]', ''
        if (-not $w) { continue }
        if ($w.Length -le 3) { $total += 1; continue }
        $w = $w -replace '(?:[^laeiouy]es|ed|[^laeiouy]e)$', '' -replace '^y', ''
        $total += [Math]::Max(1, ([regex]::Matches($w, '[aeiouy]{1,2}')).Count)
    }
    $total
}
function Get-RhymeKey($word) {   # the sound at the end of a word, so "night" and "kite" match
    $w = ($word.ToLower() -replace '[^a-z]', '')
    if (-not $w) { return '' }
    foreach ($fam in $PoemRhymes) { if ($w -in $fam) { return $fam[0] } }
    foreach ($a in @(@('ight', 'night'), @('ite', 'night'), @('ead', 'bed'), @('ue', 'blue'), @('ew', 'blue'), @('oo', 'blue'), @('ea', 'tree'), @('ee', 'tree'), @('igh', 'sky'), @('ie', 'sky'))) { if ($w.EndsWith($a[0])) { return $a[1] } }
    if ($w -match '([aeiouy]+[^aeiouy]*)$') { return $Matches[1] -replace 'e$', '' }
    $w
}
function Get-LastWord($line) { $ws = @(($line -replace '[^A-Za-z\s''-]', ' ').Trim() -split '\s+' | Where-Object { $_ }); if ($ws.Count) { $ws[-1] } else { '' } }
function Fill-PoemTemplate($t, $topic) {
    $out = $t
    for ($guard = 0; $guard -lt 12 -and $out -match '\{(adj|noun|verb|vbase|adverb|place)\}'; $guard++) {   # {E} is the rhyme word, filled later
        $slot = $Matches[1]
        $word = if ($slot -eq 'noun' -and $topic -and (Get-Random -Maximum 2) -eq 0) { $topic } else { $PoemWords[$slot] | Get-Random }
        $out = ([regex]('\{' + $slot + '\}')).Replace($out, $word, 1)
    }
    $out
}
function Get-PipPoemLine($target, $rhymeWith, $letter, $topic, [bool]$startsRhyme) {
    # Pip tries lots of little lines and keeps the best fit: right syllables, rhyme and first letter
    $best = $null; $bestScore = 999
    $ends = @()   # words that rhyme (from the same family)
    if ($rhymeWith) { $key = Get-RhymeKey $rhymeWith; foreach ($fam in $PoemRhymes) { if ($fam[0] -eq $key) { $ends = @($fam | Where-Object { $_ -ne $rhymeWith.ToLower() }) } } }
    elseif ($startsRhyme) { $ends = @($PoemRhymes[(Get-Random -Maximum $PoemRhymes.Count)]) }   # end on a word with rhymes to spare
    for ($try = 0; $try -lt 400; $try++) {
        if ($rhymeWith -or $startsRhyme) {
            $end = if ($ends.Count) { $ends | Get-Random } else { $rhymeWith.ToLower() }
            $line = (Fill-PoemTemplate ($PoemRhymeTemplates | Get-Random) $topic).Replace('{E}', $end)
        } else { $line = Fill-PoemTemplate ($PoemTemplates | Get-Random) $topic }
        if ($letter) { $start = $PoemStarters[$letter.ToLower()]; if (-not $start) { $start = $letter }; $line = "$start $line" }
        $score = if ($target) { [Math]::Abs((Get-Syllables $line) - $target) } else { 0 }
        if ($score -lt $bestScore) { $best = $line; $bestScore = $score }
        if ($bestScore -eq 0) { break }
    }
    $best.Substring(0, 1).ToUpper() + $best.Substring(1)
}
function Get-PoemRule($form, $i, $lines, $word) {   # what line i should be: syllables, rhyme word, first letter
    $f = $POEM_FORMS[$form]
    $target = if ($i -lt $f.syl.Count) { $f.syl[$i] } else { $null }
    $rhymeWith = $null
    if ($f.rhyme -eq 'pairs' -and $i % 2 -eq 1) { $rhymeWith = Get-LastWord $lines[$i - 1] }
    elseif ($f.rhyme -and $f.rhyme -ne 'pairs' -and $i -lt $f.rhyme.Length) {
        $mark = $f.rhyme[$i]
        for ($j = 0; $j -lt $i; $j++) { if ($f.rhyme[$j] -eq $mark) { $rhymeWith = Get-LastWord $lines[$j]; break } }
    }
    $letter = if ($form -eq 'acrostic' -and $word -and $i -lt $word.Length) { [string]$word[$i] } else { $null }
    $max = switch ($form) { 'couplets' { 12 } 'free' { 16 } 'acrostic' { $word.Length } default { $f.syl.Count } }
    # does a later line need to rhyme with this one? then Pip ends it on a word he can rhyme
    $startsRhyme = ($f.rhyme -eq 'pairs' -and $i % 2 -eq 0) -or ($f.rhyme -and $f.rhyme -ne 'pairs' -and -not $rhymeWith -and $i -lt $f.rhyme.Length -and $f.rhyme.Substring($i + 1).Contains([string]$f.rhyme[$i]))
    @{ target = $target; rhymeWith = $rhymeWith; letter = $letter; max = $max; startsRhyme = [bool]$startsRhyme }
}
function Format-PoemRule($r) {
    $bits = @()
    if ($r.target) { $bits += "$($r.target) syllables" }
    if ($r.rhymeWith) { $bits += "rhyme with '$($r.rhymeWith)'" }
    if ($r.letter) { $bits += "start with $($r.letter.ToUpper())" }
    if ($bits.Count) { $bits -join ', ' } else { 'anything you like' }
}

function Show-PoemSetup {
    $f = New-Object System.Windows.Forms.Form
    $f.Text = 'Haiku & poems'; $f.FormBorderStyle = 'FixedDialog'; $f.MaximizeBox = $false; $f.MinimizeBox = $false
    $f.StartPosition = 'CenterScreen'; $f.TopMost = $true; $f.ClientSize = New-Object System.Drawing.Size(340, 420); $f.Font = New-Object System.Drawing.Font('Segoe UI', 9)
    $l0 = New-Object System.Windows.Forms.Label; $l0.Text = 'Kind of poem'; $l0.SetBounds(16, 14, 100, 20); $f.Controls.Add($l0)
    $kind = New-Object System.Windows.Forms.ComboBox; $kind.DropDownStyle = 'DropDownList'; $kind.SetBounds(120, 11, 204, 24); $f.Controls.Add($kind)
    foreach ($k in $POEM_FORMS.Keys) { [void]$kind.Items.Add($POEM_FORMS[$k].name) }; $kind.SelectedIndex = 0
    $note = New-Object System.Windows.Forms.Label; $note.ForeColor = [System.Drawing.Color]::FromArgb(90, 110, 100); $note.SetBounds(16, 40, 308, 20); $f.Controls.Add($note)
    $l1 = New-Object System.Windows.Forms.Label; $l1.Text = 'Topic (optional)'; $l1.SetBounds(16, 68, 100, 20); $f.Controls.Add($l1)
    $topic = New-Object System.Windows.Forms.TextBox; $topic.MaxLength = 20; $topic.SetBounds(120, 65, 204, 24); $f.Controls.Add($topic)
    $l2 = New-Object System.Windows.Forms.Label; $l2.Text = 'Players (not counting Pip)'; $l2.SetBounds(16, 102, 200, 20); $f.Controls.Add($l2)
    $count = New-Object System.Windows.Forms.NumericUpDown; $count.Minimum = 1; $count.Maximum = 6; $count.Value = 2; $count.SetBounds(264, 99, 60, 24); $f.Controls.Add($count)
    $names = @()
    for ($i = 0; $i -lt 6; $i++) {
        $t = New-Object System.Windows.Forms.TextBox; $t.Text = "Player $($i + 1)"; $t.MaxLength = 20; $t.SetBounds((16 + ($i % 2) * 156), (132 + [Math]::Floor($i / 2) * 32), 150, 24); $f.Controls.Add($t); $names += $t
    }
    $pip = New-Object System.Windows.Forms.CheckBox; $pip.Text = 'Pip writes lines too (the poem gets saved)'; $pip.Checked = $true; $pip.SetBounds(16, 236, 308, 22); $f.Controls.Add($pip)
    $err = New-Object System.Windows.Forms.Label; $err.ForeColor = [System.Drawing.Color]::FromArgb(160, 60, 60); $err.SetBounds(16, 266, 308, 34); $f.Controls.Add($err)
    $go = New-Object System.Windows.Forms.Button; $go.Text = 'Start the poem'; $go.SetBounds(16, 370, 150, 32); $f.Controls.Add($go)
    $cancel = New-Object System.Windows.Forms.Button; $cancel.Text = 'Cancel'; $cancel.SetBounds(224, 370, 100, 32); $cancel.DialogResult = 'Cancel'; $f.Controls.Add($cancel)
    $f.AcceptButton = $go; $f.CancelButton = $cancel
    $keys = @($POEM_FORMS.Keys)
    $sync = {
        $k = $keys[$kind.SelectedIndex]; $note.Text = $POEM_FORMS[$k].note
        $l1.Text = if ($k -eq 'acrostic') { 'Your word' } else { 'Topic (optional)' }
        for ($i = 0; $i -lt 6; $i++) { $names[$i].Enabled = ($i -lt $count.Value) }
    }.GetNewClosure()
    & $sync; $kind.Add_SelectedIndexChanged($sync); $count.Add_ValueChanged($sync)
    $go.Add_Click({
        $k = $keys[$kind.SelectedIndex]
        if ($k -eq 'acrostic' -and $topic.Text.Trim() -notmatch '^[A-Za-z]{2,12}$') { $err.Text = 'Type a word of 2-12 letters for the acrostic.'; return }
        $f.DialogResult = 'OK'; $f.Close()
    }.GetNewClosure())
    if ($f.ShowDialog() -ne 'OK') { return }
    $players = @(); for ($i = 0; $i -lt $count.Value; $i++) { $nm = $names[$i].Text.Trim(); if (-not $nm) { $nm = "Player $($i + 1)" }; $players += $nm }
    if ($pip.Checked) { $players += 'Pip' }
    $topicWord = ($topic.Text.Trim() -replace '[^A-Za-z\s-]', '')
    Start-PoemGame $keys[$kind.SelectedIndex] $topicWord $players $pip.Checked
}

$script:pg = $null
function Start-PoemGame($form, $topic, $players, [bool]$pipPlays) {
    $w = New-Object System.Windows.Forms.Form
    $w.Text = "Haiku & poems - $($POEM_FORMS[$form].name)"; $w.StartPosition = 'CenterScreen'; $w.ClientSize = New-Object System.Drawing.Size(500, 460)
    $w.Font = New-Object System.Drawing.Font('Segoe UI', 10); $w.MinimumSize = New-Object System.Drawing.Size(440, 420)
    $turn = New-Object System.Windows.Forms.Label; $turn.Font = New-Object System.Drawing.Font('Segoe UI', 12, [System.Drawing.FontStyle]::Bold); $turn.SetBounds(14, 10, 470, 26); $turn.Anchor = 'Top,Left,Right'; $w.Controls.Add($turn)
    $rule = New-Object System.Windows.Forms.Label; $rule.ForeColor = [System.Drawing.Color]::FromArgb(43, 93, 70); $rule.SetBounds(14, 38, 470, 22); $rule.Anchor = 'Top,Left,Right'; $w.Controls.Add($rule)
    $poem = New-Object System.Windows.Forms.TextBox; $poem.Multiline = $true; $poem.ReadOnly = $true; $poem.ScrollBars = 'Vertical'; $poem.Font = New-Object System.Drawing.Font('Georgia', 12)
    $poem.BackColor = [System.Drawing.Color]::FromArgb(244, 251, 247); $poem.SetBounds(14, 64, 472, 230); $poem.Anchor = 'Top,Bottom,Left,Right'; $w.Controls.Add($poem)
    $line = New-Object System.Windows.Forms.TextBox; $line.MaxLength = 80; $line.SetBounds(14, 304, 340, 28); $line.Anchor = 'Bottom,Left,Right'; $w.Controls.Add($line)
    $add = New-Object System.Windows.Forms.Button; $add.Text = 'Add my line'; $add.SetBounds(362, 302, 124, 32); $add.Anchor = 'Bottom,Right'; $w.Controls.Add($add)
    $check = New-Object System.Windows.Forms.Label; $check.SetBounds(14, 340, 470, 22); $check.Anchor = 'Bottom,Left,Right'; $w.Controls.Add($check)
    $end = New-Object System.Windows.Forms.Button; $end.Text = 'The end'; $end.SetBounds(362, 410, 124, 32); $end.Anchor = 'Bottom,Right'; $w.Controls.Add($end)
    $w.AcceptButton = $add
    $file = $null
    if ($pipPlays) {
        New-Item -ItemType Directory -Force -Path $StoriesDir | Out-Null
        $file = Join-Path $StoriesDir ('poem-{0}-{1:yyyy-MM-dd-HHmm}.txt' -f $form, [DateTime]::Now)
    }
    $script:pg = @{ form = $form; topic = $topic; players = $players; turn = 0; lines = New-Object System.Collections.ArrayList; who = New-Object System.Collections.ArrayList
                    file = $file; done = $false; win = $w; turnLbl = $turn; rule = $rule; poem = $poem; line = $line; add = $add; check = $check }
    $t = New-Object System.Windows.Forms.Timer; $t.Interval = 1600; $script:pg.pipTimer = $t
    $t.Add_Tick({
        $script:pg.pipTimer.Stop(); if ($script:pg.done) { return }
        $r = Get-PoemRule $script:pg.form $script:pg.lines.Count @($script:pg.lines) $script:pg.topic
        $l = Get-PipPoemLine $r.target $r.rhymeWith $r.letter $script:pg.topic $r.startsRhyme
        Pip-Say $l 6
        Add-PoemLine 'Pip' $l
    })
    $line.Add_TextChanged({ Update-PoemCheck })
    $add.Add_Click({
        $s = $script:pg; $text = $s.line.Text.Trim()
        if (-not $text) { $s.check.Text = 'Type a line first.'; return }
        $s.line.Text = ''; Add-PoemLine $s.players[$s.turn] $text
    })
    $end.Add_Click({ Stop-PoemGame })
    $w.Add_FormClosing({ if ($script:pg -and -not $script:pg.done) { Stop-PoemGame -Closing } })
    $w.Show()
    Pip-Say "Let's write a $($POEM_FORMS[$form].name.ToLower())!" 4
    Update-PoemTurn
}
$TICK = [string][char]0x2713   # a check mark (kept out of the file as text)
function Update-PoemCheck {   # live syllable count, rhyme and first-letter checks for your line
    $s = $script:pg; if (-not $s -or $s.done) { return }
    $text = $s.line.Text.Trim(); if (-not $text) { $s.check.Text = ''; return }
    $r = Get-PoemRule $s.form $s.lines.Count @($s.lines) $s.topic
    $n = Get-Syllables $text; $bits = @()
    $bits += if ($r.target) { if ($n -eq $r.target) { "$n syllables $TICK" } else { "$n syllables (needs $($r.target))" } } else { "$n syllables" }
    if ($r.rhymeWith) { $bits += if ((Get-RhymeKey (Get-LastWord $text)) -eq (Get-RhymeKey $r.rhymeWith)) { 'rhymes $TICK' } else { "doesn't rhyme with '$($r.rhymeWith)' yet" } }
    if ($r.letter) { $bits += if ($text.Substring(0, 1).ToLower() -eq $r.letter.ToLower()) { "starts with $($r.letter.ToUpper()) $TICK" } else { "should start with $($r.letter.ToUpper())" } }
    $s.check.Text = $bits -join '   '
}
function Show-PoemText {
    $s = $script:pg
    $title = if ($s.form -eq 'acrostic') { $s.topic.ToUpper() } elseif ($s.topic) { $s.topic.Substring(0, 1).ToUpper() + $s.topic.Substring(1) } else { $POEM_FORMS[$s.form].name }
    $s.poem.Text = "$title`r`n`r`n" + ((@($s.lines) | ForEach-Object { $_ }) -join "`r`n")
}
function Add-PoemLine($who, $text) {
    $s = $script:pg
    [void]$s.lines.Add($text); [void]$s.who.Add($who)
    Show-PoemText
    $s.turn = ($s.turn + 1) % $s.players.Count
    $r = Get-PoemRule $s.form $s.lines.Count @($s.lines) $s.topic
    if ($s.lines.Count -ge $r.max) { Stop-PoemGame; return }
    Update-PoemTurn
}
function Update-PoemTurn {
    $s = $script:pg
    $who = $s.players[$s.turn]
    $r = Get-PoemRule $s.form $s.lines.Count @($s.lines) $s.topic
    $isPip = ($who -eq 'Pip') -and $s.file
    $s.turnLbl.Text = if ($isPip) { "Pip's line... thinking" } else { "$who's line (line $($s.lines.Count + 1))" }
    $s.rule.Text = "This line: $(Format-PoemRule $r)"
    $s.line.Enabled = -not $isPip; $s.add.Enabled = -not $isPip; $s.check.Text = ''
    if ($isPip) { $s.pipTimer.Start() } else { $s.line.Focus() | Out-Null }
}
function Stop-PoemGame([switch]$Closing) {
    $s = $script:pg; if (-not $s -or $s.done) { return }
    $s.done = $true; $s.pipTimer.Stop()
    Show-PoemText
    if ($s.file -and $s.lines.Count) {
        $out = @("$($POEM_FORMS[$s.form].name), $([DateTime]::Now.ToString('dddd d MMMM yyyy, h:mm tt'))", "Poets: $($s.players -join ', ')", '', $s.poem.Text, '', 'Who wrote what:')
        for ($i = 0; $i -lt $s.lines.Count; $i++) { $out += "  $($s.who[$i]): $($s.lines[$i])" }
        $out | Set-Content -LiteralPath $s.file -Encoding UTF8
    }
    if ($s.lines.Count) { Pip-Say 'What a poem! Bravo, poets!' 5 }
    if (-not $Closing) {
        $s.turnLbl.Text = 'The end!'; $s.rule.Text = if ($s.file -and $s.lines.Count) { "Saved in stories\$(Split-Path $s.file -Leaf)" } else { '' }
        $s.line.Enabled = $false; $s.add.Enabled = $false; $s.check.Text = ''
    }
}

# ---------- window ----------
$form = New-Object System.Windows.Forms.Form
$form.FormBorderStyle = 'None'
$form.TopMost = $true
$form.ShowInTaskbar = $false
$form.StartPosition = 'Manual'
$form.Size = New-Object System.Drawing.Size($FormW, $FormH)
$area = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea
$form.Location = New-Object System.Drawing.Point(($area.Right - $FormW - 16), ($area.Bottom - $FormH - 16))
$key = [System.Drawing.Color]::FromArgb(255, 255, 0, 255)
$form.BackColor = $key
$form.TransparencyKey = $key   # everything drawn in this color is see-through
$form.GetType().GetProperty('DoubleBuffered', [Reflection.BindingFlags]'NonPublic,Instance').SetValue($form, $true, $null)

$font = New-Object System.Drawing.Font('Consolas', 8)
$bubbleFill = B 'f4fbf7'; $bubbleText = B '2b5d46'
$bubblePen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 0x4f, 0xa8, 0x7e))

$CORNERS = @(0,0, 1,0, 0,1, 31,0, 30,0, 31,1, 0,25, 1,25, 0,24, 31,25, 30,25, 31,24)
function Draw-Panel($m, $f, $cornerHex) {
    Draw-Pip $m $f
    Shape $CORNERS 0 0 $cornerHex   # stepped pixel corners on the sky panel
}

if ($Snapshot) {
    if ($Colour) { $script:skin = $Colour }
    $tiles = @(@('idle',1), @('blink',0), @('wink',1), @('curious',1), @('drift',2), @('sunny',1), @('big',1), @('sleepy',4), @('rain',1), @('storm',1), @('storm',9), @('rainbow',1), @('guard',1), @('guard',4), @('jam',0), @('jam',1), @('jam',3), @('jam',6))
    $events = @()
    if ($AllHolidays) {   # one tile per holiday, Pip in his idle look
        $events = @((Get-Content (Join-Path $PSScriptRoot 'pip-festive.json') -Raw -Encoding UTF8 | ConvertFrom-Json).events)
        $tiles = @($events | ForEach-Object { ,@('idle', 1) })
    }
    $bgList = @()
    if ($AllBackgrounds) {   # one tile per fixed background
        $bgList = @($BACKGROUNDS.Keys | Where-Object { $_ -notin 'auto', 'live' })
        $tiles = @($bgList | ForEach-Object { ,@('idle', 3) })
    }
    $tileH = $Y0 + $GH * $P + 18
    $bmp = New-Object System.Drawing.Bitmap (4 * $FormW), ([Math]::Ceiling($tiles.Count / 4) * $tileH)
    $script:g = [System.Drawing.Graphics]::FromImage($bmp)
    $script:g.Clear([System.Drawing.Color]::White)
    $X0base = $X0; $Y0base = $Y0
    for ($t = 0; $t -lt $tiles.Count; $t++) {
        $X0 = $X0base + ($t % 4) * $FormW; $Y0 = $Y0base + [Math]::Floor($t / 4) * $tileH
        $label = "$($tiles[$t][0]) f=$($tiles[$t][1])"
        if ($AllHolidays) { $script:festive = $events[$t]; $label = $events[$t].name }
        if ($AllBackgrounds) { $script:background = $bgList[$t]; $label = $BACKGROUNDS[$bgList[$t]] }
        if ($tiles[$t][0] -eq 'jam') {   # a made-up moment in a song: on the beat, just after, between beats
            $jf = $tiles[$t][1]; $script:music.f = $jf; $script:music.beat = $t; $script:music.lastBeat = $jf - @(0, 1, 2, 3)[$t % 4]
            $script:music.bars = @(@(9,5,11,7), @(7,4,9,5), @(5,8,6,10), @(12,6,4,8))[$t % 4]; $script:music.caps = @($script:music.bars | ForEach-Object { $_ + 2 })
        }
        Draw-Panel $tiles[$t][0] $tiles[$t][1] 'ffffff'
        $script:g.DrawString($label, $font, (B '444444'), $X0, $Y0 + $GH * $P + 2)
    }
    if ($AllHolidays) { $script:festive = $events | Where-Object { $_.effect -and $_.effect.type -eq 'aura' } | Select-Object -First 1 }
    $bmp.Save($Snapshot, [System.Drawing.Imaging.ImageFormat]::Png)
    $X0 = $X0base; $Y0 = $Y0base
    $sw = [Diagnostics.Stopwatch]::StartNew(); $byMood = [ordered]@{}
    foreach ($t in $tiles) { $t0 = $sw.Elapsed.TotalMilliseconds; for ($f = 0; $f -lt 5; $f++) { Draw-Panel $t[0] $f 'ffffff' }; $byMood[$t[0]] = ($sw.Elapsed.TotalMilliseconds - $t0) / 5 }
    "average frame: {0:N1} ms" -f ($sw.Elapsed.TotalMilliseconds / ($tiles.Count * 5))
    (@($byMood.Keys | ForEach-Object { "{0} {1:N0}" -f $_, $byMood[$_] })) -join ', '
    exit
}

$form.Add_Paint({
    param($s, $e)
    $script:g = $e.Graphics
    $script:g.InterpolationMode = 'NearestNeighbor'
    Update-Festive
    $mood = Current-Mood
    Draw-Panel $mood[0] $script:frame 'ff00ff'
    $say = [string]$mood[1]
    if ($say) {
        # wrap long sayings (like jokes) over up to four lines
        $maxText = $FormW - 16
        $sz = $script:g.MeasureString($say, $font, $maxText)
        $w = [int][Math]::Ceiling($sz.Width) + 10
        $h = [int][Math]::Min([Math]::Ceiling($sz.Height), 52) + 6
        $bx = [int](($FormW - $w) / 2); $by = $Y0 + $GH * $P + 6
        $script:g.FillRectangle($bubbleFill, $bx, $by, $w, $h)
        $script:g.DrawRectangle($bubblePen, $bx, $by, $w - 1, $h - 1)
        $script:g.FillRectangle($bubbleFill, [int]($FormW / 2) - 3, $by - 3, 6, 4)   # little pixel tail
        $script:g.DrawString($say, $font, $bubbleText, (New-Object System.Drawing.RectangleF(($bx + 5), ($by + 3), ($w - 8), ($h - 4))))
    }
})

# click or tap Pip for his menu; drag to move him; right-click works too
$script:drag = $false; $script:dragMoved = $false
$form.Add_MouseDown({ if ($_.Button -eq 'Left') { $script:drag = $true; $script:dragMoved = $false; $script:dragFrom = $_.Location } })
$form.Add_MouseMove({
    if ($script:drag) {
        $mx = $_.X - $script:dragFrom.X; $my = $_.Y - $script:dragFrom.Y
        if ([Math]::Abs($mx) + [Math]::Abs($my) -gt 4) { $script:dragMoved = $true }
        if ($script:dragMoved) { $form.Location = New-Object System.Drawing.Point(($form.Location.X + $mx), ($form.Location.Y + $my)) }
    }
})
$form.Add_MouseUp({
    if ($_.Button -eq 'Left' -and $script:drag -and -not $script:dragMoved) {
        $script:winkUntil = [DateTime]::Now.AddSeconds(2)   # Pip winks when you poke him
        $menu.Show($form, $_.Location)
    }
    $script:drag = $false
})

$menu = New-Object System.Windows.Forms.ContextMenuStrip
$menu.ShowItemToolTips = $true

$foodItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Food nearby'
[void]$foodItem.DropDownItems.Add('...')   # placeholder so the arrow shows; filled when opened
$foodItem.Add_DropDownOpening({ Update-PlacesMenu 'food' $foodItem })
[void]$menu.Items.Add($foodItem)

$gasItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Gas nearby'
[void]$gasItem.DropDownItems.Add('...')
$gasItem.Add_DropDownOpening({ Update-PlacesMenu 'gas' $gasItem })
[void]$menu.Items.Add($gasItem)

[void]$menu.Items.Add('Tell me a joke', $null, { Tell-Joke })
$gamesItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Games'
[void]$gamesItem.DropDownItems.Add('One-word story...', $null, { Show-StorySetup })
[void]$gamesItem.DropDownItems.Add('Q20', $null, { Show-Q20 })
[void]$gamesItem.DropDownItems.Add('Hangman', $null, { Show-Hangman })
[void]$gamesItem.DropDownItems.Add('Haiku && poems...', $null, { Show-PoemSetup })
# dice, the magic answer die, Yacht and 10,000 live in Pip's page; it opens in the browser straight from this folder
[void]$gamesItem.DropDownItems.Add('Dice, Letters, Magic, Yacht && 10,000...', $null, { Start-Process (Join-Path $PSScriptRoot 'pip-dice.html') })
$storiesItem = $gamesItem.DropDownItems.Add('Open saved stories', $null, { New-Item -ItemType Directory -Force -Path $StoriesDir | Out-Null; Start-Process explorer.exe $StoriesDir })
[void]$menu.Items.Add($gamesItem)
[void]$menu.Items.Add('Set my location...', $null, { Set-MyLocation })
[void]$menu.Items.Add('Phone link...', $null, { Show-PhoneLink })
$friendsItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Friends (other widgets)'
[void]$friendsItem.DropDownItems.Add('...')
$friendsItem.Add_DropDownOpening({ Update-FriendsMenu $friendsItem })
[void]$menu.Items.Add($friendsItem)

# Outfits tab: pick something for Pip to wear every day. Nude is the default.
# (On holidays he still wears that day's outfit.)
$outfitItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Outfits'
# Colours: Pip's body colour, first in the Outfits tab. Every outfit fits every colour.
$skinItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Colours'
$skinItem.Tag = '#colours'
foreach ($o in @(,@('', 'Pip')) + @($SKIN_LIST | ForEach-Object { ,@([string]$_.id, [string]$_.name) })) {
    $mi = New-Object System.Windows.Forms.ToolStripMenuItem ($o[1] -replace '&', '&&')
    $mi.Tag = $o[0]; $mi.Checked = ($script:skin -eq $o[0])
    $mi.Add_Click({ Set-Skin ([string]$this.Tag) })
    [void]$skinItem.DropDownItems.Add($mi)
}
[void]$outfitItem.DropDownItems.Add($skinItem)
$outfitChoices = @(,@('', 'Nude')) + @($script:allOutfits | ForEach-Object { ,@($_.id, $_.name) })   # (the comma keeps each pair together)
foreach ($o in $outfitChoices) {
    $mi = New-Object System.Windows.Forms.ToolStripMenuItem ($o[1] -replace '&', '&&')
    $mi.Tag = $o[0]
    $mi.Checked = ($script:outfit -eq $o[0])
    $mi.Add_Click({
        $script:outfit = [string]$this.Tag
        foreach ($other in $outfitItem.DropDownItems) { $other.Checked = ($other.Tag -eq $script:outfit) }
        Save-Settings
        $script:festiveDay = [DateTime]::MinValue   # re-check right away
    })
    [void]$outfitItem.DropDownItems.Add($mi)
}
$outfitItem.DropDownItems[1].ToolTipText = 'No outfit. Pip still dresses up on holidays.'
[void]$menu.Items.Add($outfitItem)

# Backgrounds tab: Auto, live weather, or a fixed scene
$bgItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Backgrounds'
foreach ($k in $BACKGROUNDS.Keys) {
    $mi = New-Object System.Windows.Forms.ToolStripMenuItem $BACKGROUNDS[$k]
    $mi.Tag = [string]$k; $mi.Checked = ($script:background -eq $k)
    $mi.Add_Click({ Set-Background $this.Tag })
    [void]$bgItem.DropDownItems.Add($mi)
    if ($k -eq 'live') { [void]$bgItem.DropDownItems.Add('-') }
}
[void]$bgItem.DropDownItems.Add('-')
$gpsItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Use GPS for live weather'
$gpsItem.CheckOnClick = $true; $gpsItem.Checked = $script:weatherGps
$gpsItem.ToolTipText = "On: this PC's location (GPS or Wi-Fi). Off: your home address, or your internet address's town."
$gpsItem.Add_Click({ $script:weatherGps = $gpsItem.Checked; Save-Settings; $script:nextWeather = [DateTime]::MinValue })
[void]$bgItem.DropDownItems.Add($gpsItem)
[void]$menu.Items.Add($bgItem)
$musicItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Rock out to Spotify'
$musicItem.CheckOnClick = $true; $musicItem.Checked = $script:musicOn
$musicItem.ToolTipText = "While Spotify plays (Jams too), Pip puts on headphones and dances. He reads only Spotify's window title and how loud it is on this PC. Nothing is sent anywhere."
$musicItem.Add_Click({ $script:musicOn = $musicItem.Checked; Save-Settings; $script:music.next = $script:music.nextFind = [DateTime]::MinValue; $script:music.seen = [DateTime]::MinValue })
[void]$menu.Items.Add($musicItem)
[void]$menu.Items.Add('-')

$secItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Guard'
[void]$menu.Items.Add($secItem)
$guardToggle = New-Object System.Windows.Forms.ToolStripMenuItem 'Guard is on'
$guardToggle.Checked = $script:guardOn
if (-not $script:guardOn) { $guardToggle.Text = 'Guard is off (click to turn on)' }
$guardToggle.ToolTipText = 'Pip checks Defender, the firewall, startup programs and Claude settings every 2 minutes'
$guardToggle.Add_Click({
    if ($script:guardOn) {
        $ok = [System.Windows.Forms.MessageBox]::Show("Turn off Pip's guard?`n`nHe'll stop checking Defender, the firewall, new startup programs and Claude settings, and won't growl about risky commands in the status line.`n`n(The blocker that stops risky commands before they run is separate and stays on.)", 'Pip', 'YesNo', 'Question')
        if ($ok -ne 'Yes') { return }
        $script:guardOn = $false
        $guardToggle.Checked = $false; $guardToggle.Text = 'Guard is off (click to turn on)'
    } else {
        $script:guardOn = $true
        $guardToggle.Checked = $true; $guardToggle.Text = 'Guard is on'
        $script:nextGuard = [DateTime]::Now   # check right away
    }
    Save-Settings
})
[void]$secItem.DropDownItems.Add($guardToggle)
[void]$secItem.DropDownItems.Add('-')
[void]$secItem.DropDownItems.Add('Security report', $null, {
    Read-Guard
    if (-not $script:guard) { $text = "Pip hasn't finished his first security check yet. Try again in a minute." }
    elseif (-not (Guard-Alert)) { $text = "All clear. No security issues found.`n`nLast checked: $($script:guard.checked)" }
    else {
        $text = "Last checked: $($script:guard.checked)`n"
        foreach ($i in @($script:guard.issues)) { $text += "`n[$($i.level)] $($i.say)`n$($i.detail)`n" }
    }
    [System.Windows.Forms.MessageBox]::Show($text, "Pip's security report") | Out-Null
})
[void]$secItem.DropDownItems.Add('Mark changes as safe', $null, {
    $ok = [System.Windows.Forms.MessageBox]::Show("Mark your current startup programs, Claude settings, shell profiles, saved Wi-Fi networks and Bluetooth devices as known-good, and threats Defender has already caught as seen?`n`nOnly do this if you made the recent changes yourself and have looked at Windows Security > Protection history. Warnings that Defender or the firewall is off stay until they're fixed.", 'Pip', 'YesNo', 'Question')
    if ($ok -eq 'Yes') {
        if ($script:guardJob) { try { [void]$script:guardPs.EndInvoke($script:guardJob) } catch {}; $script:guardPs.Dispose(); $script:guardJob = $null }
        Start-GuardCheck -Accept
        $script:nextGuard = [DateTime]::Now.AddMinutes(2)
    }
})
[void]$secItem.DropDownItems.Add('Check now', $null, { if (-not $script:guardJob) { $script:nextGuard = [DateTime]::Now } })
[void]$secItem.DropDownItems.Add('Gadgets nearby...', $null, { Show-GadgetWindow })
[void]$secItem.DropDownItems.Add('-')
$muteItem = New-Object System.Windows.Forms.ToolStripMenuItem 'Mute growl'
$muteItem.CheckOnClick = $true
$muteItem.Add_Click({ $script:muted = $muteItem.Checked })
[void]$secItem.DropDownItems.Add($muteItem)
[void]$secItem.DropDownItems.Add('Hear Pip growl', $null, { $was = $script:muted; $script:muted = $false; Growl; $script:muted = $was })
[void]$menu.Items.Add('-')
[void]$menu.Items.Add('Close Pip', $null, { $form.Close() })
$form.ContextMenuStrip = $menu

# A safety net: Pip notes his own memory once an hour (pip-memory.log, on this PC only), and if he ever grows past
# 1.5 GB he starts himself afresh, unless you have one of his windows open.
$MemoryFile = Join-Path $PSScriptRoot 'pip-memory.log'
$script:nextMemory = [DateTime]::Now.AddMinutes(1); $script:nextMemoryNote = [DateTime]::MinValue; $script:startAgain = $false
function Watch-Memory {
    $now = [DateTime]::Now; if ($now -lt $script:nextMemory) { return }
    $script:nextMemory = $now.AddMinutes(1)
    $me = [Diagnostics.Process]::GetCurrentProcess(); $mb = [int]($me.PrivateMemorySize64 / 1MB); $me.Dispose()
    $tooBig = $mb -gt 1500 -and [System.Windows.Forms.Application]::OpenForms.Count -le 1
    if ($tooBig -or $now -ge $script:nextMemoryNote) {
        $script:nextMemoryNote = $now.AddHours(1)
        try {
            $lines = @(if (Test-Path -LiteralPath $MemoryFile) { [IO.File]::ReadAllLines($MemoryFile) }) + "$($now.ToString('yyyy-MM-dd HH:mm'))  $mb MB$(if ($tooBig) { '  too big, starting afresh' })"
            if ($lines.Count -gt 500) { $lines = $lines[-500..-1] }
            [IO.File]::WriteAllLines($MemoryFile, [string[]]$lines)
        } catch {}
    }
    if ($tooBig) { $script:startAgain = $true; $form.Close() }
}

$timer = New-Object System.Windows.Forms.Timer
$timer.Interval = 320
$timer.Add_Tick({
    while ($udp.Available -gt 0) {
        $ep = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
        $text = [Text.Encoding]::UTF8.GetString($udp.Receive([ref]$ep))
        $parts = $text.Split('|', 2)
        $script:pcMood = $parts[0]; $script:pcSay = if ($parts.Count -gt 1) { $parts[1] } else { '' }
        $script:lastPacket = [DateTime]::Now
    }
    Poll-Guard
    Poll-Places
    Poll-Phone
    Poll-Weather
    Poll-Friends
    if ($script:joke -or ($script:notice -and -not $script:notice.local)) {   # jokes and news show on the watch too
        $cm = Current-Mood
        $news = "$($cm[0])|$($cm[1])"
        if ($news -ne $script:lastWatchNews) {
            $script:lastWatchNews = $news
            $wm = if ($cm[0] -eq 'big') { 'big' } else { 'sunny' }
            Send-ToWatch "$wm|$($cm[1])"
        }
    }
    $alertSay = if (Guard-Alert) { [string]$script:guard.say } else { '' }
    if ($alertSay -and $alertSay -ne $script:growledFor) { Growl }   # growl once per new alert
    $script:growledFor = $alertSay
    if ((Guard-Alert) -and [DateTime]::Now -ge $script:nextForward) {   # keep the watch's shield up too
        $script:nextForward = [DateTime]::Now.AddSeconds(30)
        Send-ToWatch "guard|$($script:guard.say)"
    }
    Poll-Music
    Save-Now
    Watch-Memory
    $want = if (Music-Playing) { 160 } else { 320 }   # quicker frames while he dances
    if ($timer.Interval -ne $want) { $timer.Interval = $want }
    $script:frame++
    $form.Invalidate()
})
if ($script:phoneOn) { [void](Start-PhoneLink) }
$form.Add_FormClosed({ $timer.Stop(); $udp.Close(); Stop-PhoneLink; if ($script:friendPs -and $script:friendJob) { [void]$script:friendPs.BeginStop($null, $null) }; if ($script:guardRunspace) { $script:guardRunspace.Dispose() } })
$timer.Start()
[System.Windows.Forms.Application]::Run($form)
if ($script:startAgain) { Start-Process powershell.exe "-NoProfile -STA -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$PSCommandPath`"" -WindowStyle Hidden }
