# Packs the benchmark folder into one tar archive and cuts it into parts small enough for a
# GitHub release (each asset must stay under 2 GiB). Writes a manifest with the size and the
# SHA-256 of every part and of the whole archive.
#
# To put the parts back together by hand:
#   copy /b TuneMark-1.0.tar.001+...002+...003+...004 TuneMark-1.0.tar
#   tar -xf TuneMark-1.0.tar
param(
    [string]$Source = 'D:\TuneCenterBenchmark\Benchmark',
    [string]$OutDir = 'D:\TuneCenterBenchmark\github',
    [string]$Version = '1.0',
    [int]$PartMiB = 1990
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$name = "TuneMark-$Version.tar"
$tar = Join-Path $OutDir $name
Get-ChildItem $OutDir -Filter "$name*" | Remove-Item -Force
& tar.exe -cf $tar -C $Source .
if ($LASTEXITCODE -ne 0) { throw "tar failed with $LASTEXITCODE" }

$partSize = [int64]$PartMiB * 1MB
$buffer = New-Object byte[] (8MB)
$whole = [Security.Cryptography.SHA256]::Create()
$in = [IO.File]::OpenRead($tar)
$parts = @()
$index = 0
try {
    while ($in.Position -lt $in.Length) {
        $index++
        $partName = '{0}.{1:D3}' -f $name, $index
        $out = [IO.File]::Create((Join-Path $OutDir $partName))
        $sha = [Security.Cryptography.SHA256]::Create()
        $written = [int64]0
        try {
            while ($written -lt $partSize) {
                $want = [int][Math]::Min($buffer.Length, $partSize - $written)
                $read = $in.Read($buffer, 0, $want)
                if ($read -le 0) { break }
                $out.Write($buffer, 0, $read)
                [void]$sha.TransformBlock($buffer, 0, $read, $null, 0)
                [void]$whole.TransformBlock($buffer, 0, $read, $null, 0)
                $written += $read
            }
        }
        finally { $out.Dispose() }
        [void]$sha.TransformFinalBlock($buffer, 0, 0)
        $parts += [ordered]@{ name = $partName; size = $written; sha256 = ([BitConverter]::ToString($sha.Hash) -replace '-', '').ToLower() }
    }
    $total = $in.Length
}
finally { $in.Dispose() }
[void]$whole.TransformFinalBlock($buffer, 0, 0)

$manifest = [ordered]@{
    name    = 'TuneMark'
    version = $Version
    archive = $name
    size    = $total
    sha256  = ([BitConverter]::ToString($whole.Hash) -replace '-', '').ToLower()
    run     = 'TuneMark.exe'
    parts   = $parts
}
# Written without a byte order mark: JSON parsers are not required to accept one.
[IO.File]::WriteAllText((Join-Path $OutDir 'tunemark.json'), ($manifest | ConvertTo-Json -Depth 4), (New-Object Text.UTF8Encoding $false))
Remove-Item $tar -Force
Get-ChildItem $OutDir | Select-Object Name, @{ n = 'MiB'; e = { [math]::Round($_.Length / 1MB, 1) } }
