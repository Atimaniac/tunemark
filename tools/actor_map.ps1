# Draws the level's actors from above, coloured by how near the camera route passes them.
# Input: Saved\TuneBenchSeenActors.txt, written by a benchmark run started with -TCBenchSeen.
param([string]$Out = 'actor_map.png')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$source = Join-Path (Split-Path $PSScriptRoot -Parent) 'Saved\TuneBenchSeenActors.txt'
$points = New-Object System.Collections.Generic.List[double[]]
foreach ($line in [IO.File]::ReadAllLines($source)) {
    $f = $line.Split('|')
    if ($f.Length -lt 6) { continue }
    $ci = [Globalization.CultureInfo]::InvariantCulture
    $points.Add([double[]]@(([double]::Parse($f[2], $ci) / 100), ([double]::Parse($f[3], $ci) / 100), ([double]::Parse($f[4], $ci) / 100)))
}
$x0 = -150; $y0 = -450; $w = 1500; $h = 800; $s = 1.2
$bmp = New-Object System.Drawing.Bitmap ([int]($w * $s)), ([int]($h * $s))
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.Clear([System.Drawing.Color]::FromArgb(24, 26, 30))
$far = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(230, 150, 40))
$mid = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(200, 200, 90))
$near = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(70, 150, 235))
$drawn = 0
# Far ones first, so the near ones are painted on top.
foreach ($band in 2, 1, 0) {
    foreach ($p in $points) {
        $b = if ($p[0] -le 30) { 0 } elseif ($p[0] -le 100) { 1 } else { 2 }
        if ($b -ne $band) { continue }
        $px = ($p[1] - $x0) * $s; $py = ($p[2] - $y0) * $s
        if ($px -lt 0 -or $py -lt 0 -or $px -ge $bmp.Width -or $py -ge $bmp.Height) { continue }
        $drawn++
        $brush = @($near, $mid, $far)[$b]
        $size = if ($b -eq 0) { 2 } else { 4 }
        $g.FillRectangle($brush, [float]$px, [float]$py, [float]$size, [float]$size)
    }
}
$count = $points.Count
$n0 = @($points | Where-Object { $_[0] -le 30 }).Count
$n1 = @($points | Where-Object { $_[0] -gt 30 -and $_[0] -le 100 }).Count
$n2 = $count - $n0 - $n1
$f1 = New-Object System.Drawing.Font 'Arial', 15, ([System.Drawing.FontStyle]::Bold)
$f2 = New-Object System.Drawing.Font 'Arial', 12
$white = [System.Drawing.Brushes]::White
$g.DrawString('Obiekty mapy widziane z gory (1 punkt = 1 obiekt)', $f1, $white, 14, 12)
$g.FillRectangle($near, 16, 48, 12, 12)
$g.DrawString(('do 30 m od trasy kamery: {0} ({1:P0})' -f $n0, ($n0 / $count)), $f2, $white, 34, 44)
$g.FillRectangle($mid, 16, 70, 12, 12)
$g.DrawString(('30-100 m: {0} ({1:P0})' -f $n1, ($n1 / $count)), $f2, $white, 34, 66)
$g.FillRectangle($far, 16, 92, 12, 12)
$g.DrawString(('ponad 100 m: {0} ({1:P0}), glownie teren i tlo' -f $n2, ($n2 / $count)), $f2, $white, 34, 88)
$pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::White), 2
$bx = 40; $by = $bmp.Height - 40
$g.DrawLine($pen, $bx, $by, [int]($bx + 200 * $s), $by)
$g.DrawString('200 m', $f2, $white, $bx, $by - 24)
$g.Dispose()
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
"actors: $count, drawn on the sheet: $drawn, near/mid/far: $n0/$n1/$n2"
