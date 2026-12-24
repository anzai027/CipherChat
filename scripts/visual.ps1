param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9_-]+$')][string]$Stage,
    [string]$Build = 'build/premium',
    [ValidateRange(50,400)][int]$Desktop = 150,
    [ValidateRange(50,400)][int]$Scale = 100,
    [string[]]$Cases = @('scenes'),
    [switch]$Gpu,
    [switch]$Smoke
)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$bin = (Resolve-Path $Build).Path
$folder = (New-Item -Path "build/ui/$Stage" -ItemType Directory -Force).FullName
$env:Path = "$PWD\build\sdk\bin;$env:Path"
$env:CIPHERCHAT_SCENES = $folder
$env:CIPHERCHAT_SCALE = [string]$Scale
$env:CIPHERCHAT_PROFILE = Join-Path $folder 'isolated'
$env:QT_SCALE_FACTOR = ($Scale / $Desktop).ToString('G12', [CultureInfo]::InvariantCulture)
$env:QT_QUICK_BACKEND = if ($Gpu) { $null } else { 'software' }
& "$bin\visual_test.exe" @Cases -o "$folder/run.txt,txt" -o -,txt
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if ($Smoke) {
    $env:QT_SCALE_FACTOR = $null
    $env:QT_QUICK_BACKEND = $null
    ctest --test-dir $bin -j 1 -R '^cipherchat\.(startup|desktop|panel)$' --output-on-failure --no-tests=error --output-log "$folder/tests.log"
    $result = $LASTEXITCODE
    if (Test-Path "$bin/panel-results.txt") { Copy-Item "$bin/panel-results.txt" "$folder/panel-results.txt" }
    exit $result
}
