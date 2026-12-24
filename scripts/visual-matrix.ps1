param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9_-]+$')][string]$Stage,
    [string]$Build = 'build/premium',
    [ValidateRange(50,400)][int]$Desktop = 150,
    [switch]$Software
)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$results = foreach ($scale in 100,125,150,175,200) {
    $name = "$Stage-$scale"
    & "$PSScriptRoot/visual.ps1" -Stage $name -Build $Build -Desktop $Desktop -Scale $scale -Cases matrix -Gpu:(!$Software) | Out-Host
    if ($LASTEXITCODE) { throw "Matrix $name failed. See build/ui/$name/run.txt" }
    $log = Get-Content -LiteralPath "build/ui/$name/run.txt" -Encoding utf8
    $files = @($log | Where-Object { $_ -match 'QINFO .+matrix\(.+\) \d+x\d+-.+ QSize' })
    if ($files.Count -ne 24) { throw "Missing matrix images in $name" }
    foreach ($line in $files) {
        if ($line -notmatch '\) (\d+x\d+-.+) QSize\((\d+), (\d+)\) QSize\((\d+), (\d+)\) ([0-9.]+)$') {
            throw "Invalid size log in $name"
        }
        $file = $Matches[1]
        $width = [int]$Matches[2]
        $height = [int]$Matches[3]
        $x = [int]$Matches[4]
        $y = [int]$Matches[5]
        if (!$file.StartsWith("${width}x${height}-") -or $x*100 -ne $width*$scale -or $y*100 -ne $height*$scale) {
            throw "Mismatched logical and captured pixels in $name/$file"
        }
        $png = Get-Item -LiteralPath "build/ui/$name/$file.png"
        if ($png.Length -le 0) { throw 'Empty screenshot' }
        [pscustomobject]@{ Scale=$scale; Scene=$file; Width=$width; Height=$height; Pixels="${x}x${y}"; Bytes=$png.Length }
    }
}
if ($results.Count -ne 120) { throw 'Incomplete matrix' }
$results | Export-Csv -Path "build/ui/$Stage.csv" -NoTypeInformation -Encoding utf8
Write-Host "Verified $($results.Count) captures in build/ui/$Stage.csv"
