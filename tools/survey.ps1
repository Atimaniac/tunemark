# Test helper: optionally builds the project, runs a picture survey of a stretch of the route
# and puts the pictures on one sheet.
param([switch]$Build, [int]$Start = 25, [int]$Seconds = 5, [int]$Count = 4, [string]$Extra = '', [string]$Sheet = 'sheet.jpg')
$proj = Split-Path $PSScriptRoot -Parent
$engine = 'D:\UE\UE_5.8\Engine'
if ($Build) {
    & "$engine\Build\BatchFiles\Build.bat" TuneMarkEditor Win64 Development "-Project=$proj\TuneMark.uproject" -WaitMutex -NoHotReload 2>&1 |
        Select-String -Pattern 'error|Result:' | Select-Object -First 20
    if ($LASTEXITCODE -ne 0) { return }
}
$games = (Get-Process | Where-Object { $_.Path -like 'D:\steam\steamapps\common\*' -or $_.Path -like 'D:\Call of Duty\*' }).Count
if ($games -gt 0) { 'a game is running - not started'; return }
Remove-Item -LiteralPath "$proj\Saved\TuneBenchSurvey" -Recurse -ErrorAction SilentlyContinue
$list = @("`"$proj\TuneMark.uproject`"", '/Game/Levels/ElectricDreams_Env', '-game', '-TCBench', "-TCBenchSurvey=$Count",
    "-TCBenchStart=$Start", "-TCBenchSeconds=$Seconds", '-windowed', '-ResX=1920', '-ResY=1080', '-nosplash', '-nosound')
if ($Extra) { $list += $Extra.Split(' ') }
$p = Start-Process "$engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList $list -PassThru
"exited=$($p.WaitForExit(480000))"
Select-String -LiteralPath "$proj\Saved\Logs\TuneMark.log" -Pattern 'Critical error|Assertion failed' |
    Select-Object -First 3 | ForEach-Object { $_.Line.Substring(0, [math]::Min(220, $_.Line.Length)) }
Get-Process CrashReportClientEditor -ErrorAction SilentlyContinue | Stop-Process -Force
$files = Get-ChildItem -LiteralPath "$proj\Saved\TuneBenchSurvey" -Filter *.png -ErrorAction SilentlyContinue | Sort-Object Name
if (-not $files) { 'no pictures'; return }
Add-Type -AssemblyName System.Drawing
$cols = if ($files.Count -le 2) { $files.Count } else { 2 }
$rows = [math]::Ceiling($files.Count / $cols)
$bmp = New-Object System.Drawing.Bitmap (960 * $cols), (540 * $rows)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.InterpolationMode = 'HighQualityBicubic'
$font = New-Object System.Drawing.Font 'Arial', 16
for ($i = 0; $i -lt $files.Count; $i++) {
    $img = [System.Drawing.Image]::FromFile($files[$i].FullName)
    $x = ($i % $cols) * 960; $y = [math]::Floor($i / $cols) * 540
    $g.DrawImage($img, $x, $y, 960, 540)
    $g.DrawString($files[$i].BaseName.Substring(4), $font, [System.Drawing.Brushes]::Yellow, $x + 4, $y + 4)
    $img.Dispose()
}
$g.Dispose()
$bmp.Save($Sheet, [System.Drawing.Imaging.ImageFormat]::Jpeg)
$bmp.Dispose()
$files.Name -join ' '
