# Works out which festive day (if any) it is, from pip-festive.json. Used by the widget and the status line.

function Get-EasterSunday([int]$year) {   # Gregorian Easter (Meeus/Jones/Butcher method)
    $a = $year % 19; $b = [Math]::Floor($year / 100); $c = $year % 100
    $d = [Math]::Floor($b / 4); $e = $b % 4; $f = [Math]::Floor(($b + 8) / 25); $g = [Math]::Floor(($b - $f + 1) / 3)
    $h = (19 * $a + $b - $d - $g + 15) % 30; $i = [Math]::Floor($c / 4); $k = $c % 4
    $l = (32 + 2 * $e + 2 * $i - $h - $k) % 7; $m = [Math]::Floor(($a + 11 * $h + 22 * $l) / 451)
    $month = [Math]::Floor(($h + $l - 7 * $m + 114) / 31); $day = (($h + $l - 7 * $m + 114) % 31) + 1
    New-Object DateTime $year, $month, $day
}

function Get-FestiveStarts($when, [int]$year) {   # every first day of an event near the given year
    $starts = @()
    foreach ($y in ($year - 1), $year) {
        if ($when.every) { $md = $when.every.Split('-'); $starts += New-Object DateTime $y, ([int]$md[0]), ([int]$md[1]) }
        if ($null -ne $when.easter) { $starts += (Get-EasterSunday $y).AddDays([int]$when.easter) }
    }
    foreach ($s in @($when.dates)) { if ($s) { $starts += [DateTime]::ParseExact($s, 'yyyy-MM-dd', [Globalization.CultureInfo]::InvariantCulture) } }
    $starts
}

function Get-PipFestiveAll([DateTime]$date = (Get-Date), [string]$file = (Join-Path $PSScriptRoot 'pip-festive.json')) {
    # every event on this day (some years two overlap, like Hanukkah and Christmas)
    try { $data = Get-Content -LiteralPath $file -Raw -Encoding UTF8 -ErrorAction Stop | ConvertFrom-Json } catch { return @() }
    $today = $date.Date
    @(foreach ($ev in $data.events) {
        $days = [Math]::Max(1, [int]$ev.when.days)
        foreach ($s in (Get-FestiveStarts $ev.when $today.Year)) {
            if ($today -ge $s -and $today -lt $s.AddDays($days)) { $ev; break }
        }
    })
}

function Get-PipFestive([DateTime]$date = (Get-Date), [string]$file = (Join-Path $PSScriptRoot 'pip-festive.json')) {
    # one event for right now: when two share a day, they take turns each minute
    $all = @(Get-PipFestiveAll $date $file)
    if (-not $all.Count) { return $null }
    $all[$date.Minute % $all.Count]
}
