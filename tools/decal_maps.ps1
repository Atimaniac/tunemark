# Makes the decal textures from the front-face pictures of the Tune rock model.
# The decal projects a picture upside down, so the pictures are stored flipped.
$here = $PSScriptRoot
Add-Type -AssemblyName System.Drawing
foreach ($pair in @(@('T_TuneRock_Front.png', 'T_TuneDecal_Color.png'), @('T_TuneRock_Glow.png', 'T_TuneDecal_Glow.png'))) {
    $img = [System.Drawing.Image]::FromFile((Join-Path $here $pair[0]))
    $copy = New-Object System.Drawing.Bitmap $img
    $img.Dispose()
    $copy.RotateFlip([System.Drawing.RotateFlipType]::RotateNoneFlipY)
    $copy.Save((Join-Path $here $pair[1]), [System.Drawing.Imaging.ImageFormat]::Png)
    $copy.Dispose()
}
# Round area the logo covers, soft at the rim so there is no visible edge on the rock.
$n = 512
$mask = New-Object System.Drawing.Bitmap $n, $n
for ($y = 0; $y -lt $n; $y++) {
    for ($x = 0; $x -lt $n; $x++) {
        $dx = ($x - $n / 2) / ($n / 2); $dy = ($y - $n / 2) / ($n / 2)
        $r = [math]::Sqrt($dx * $dx + $dy * $dy)
        $t = [math]::Min(1, [math]::Max(0, (0.98 - $r) / 0.16))
        $v = [int](255 * $t * $t * (3 - 2 * $t))
        $mask.SetPixel($x, $y, [System.Drawing.Color]::FromArgb(255, 0, $v, 0))
    }
}
$mask.Save((Join-Path $here 'T_TuneDecal_Mask.png'), [System.Drawing.Imaging.ImageFormat]::Png)
$mask.Dispose()
Get-ChildItem $here -Filter 'T_TuneDecal_*.png' | Select-Object Name, Length
