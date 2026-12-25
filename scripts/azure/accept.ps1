#requires -Version 7.5
using namespace System.Security.Cryptography
param(
    [Parameter(Mandatory)][ValidateSet('exchange','resume','restored','desktop','chat')][string]$Phase,
    [ValidatePattern('^[a-f0-9]{12}$')][string]$Run,
    [string]$Directory = "$env:LOCALAPPDATA\CipherChat-Azure",
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Candidate
)
$ErrorActionPreference = 'Stop'
if (!$IsWindows -or !$env:CIPHERCHAT_DEPS) { throw 'Use Windows and set CIPHERCHAT_DEPS' }
$folder = (Resolve-Path -LiteralPath $Directory).Path
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if ($folder.StartsWith($root,[StringComparison]::OrdinalIgnoreCase)) { throw 'Use a private directory outside Git' }
$source = if ($Candidate) { Join-Path $folder $Candidate } else { $folder }
$exe = Join-Path $source 'release\remote_test.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Build remote_test first' }
$trust = Join-Path $source 'release\src\network\trust'
$address = (Get-Content -Raw -LiteralPath "$folder\azure.local.json" | ConvertFrom-Json).Address
if ((Get-Content -LiteralPath "$trust\azure.txt" -Raw).Trim() -cne $address) { throw 'Preset address mismatch' }
$ca = (Get-Content -LiteralPath "$folder\ca.pem" -Raw).Replace("`r","").Trim()
if ((Get-Content -LiteralPath "$trust\ca.pem" -Raw).Replace("`r","").Trim() -cne $ca) { throw 'Preset CA mismatch' }
& python.exe "$PSScriptRoot\probe.py" $folder
if ($LASTEXITCODE) { throw 'TLS check failed' }
if ($Phase -eq 'exchange') {
    if ($Run) { throw 'Exchange always uses three new synthetic accounts' }
    $Run = [guid]::NewGuid().ToString('N').Substring(0,12)
} elseif (!$Run) {
    throw 'Supply -Run from the exchange step'
}
$check = Join-Path $folder "checks\$Run"
$save = Join-Path $check 'synthetic.dpapi'
$log = Join-Path $check ("$Phase-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.txt')
$names = 'Path','CIPHERCHAT_CHECK','CIPHERCHAT_RUN','CIPHERCHAT_SECRET','CIPHERCHAT_PUBLIC','QT_QPA_PLATFORM','QT_QUICK_BACKEND'
$before = @{}
foreach ($name in $names) { $before[$name] = [Environment]::GetEnvironmentVariable($name) }
try {
    if ($Phase -eq 'exchange') {
        New-Item -ItemType Directory -Path $check | Out-Null
        $bytes = [Text.Encoding]::UTF8.GetBytes([Convert]::ToHexString([RandomNumberGenerator]::GetBytes(24)))
        [IO.File]::WriteAllBytes($save,[ProtectedData]::Protect($bytes,$null,'CurrentUser'))
    } else {
        $bytes = [ProtectedData]::Unprotect([IO.File]::ReadAllBytes($save),$null,'CurrentUser')
    }
    $env:Path = "$env:CIPHERCHAT_DEPS\sdk\bin;$env:Path"
    $env:QT_QPA_PLATFORM = if ($Phase -in 'desktop','chat') { 'windows' } else { 'offscreen' }
    $env:QT_QUICK_BACKEND = 'software'
    $env:CIPHERCHAT_PUBLIC = '1'
    $env:CIPHERCHAT_RUN = $Run
    $env:CIPHERCHAT_CHECK = $check
    $env:CIPHERCHAT_SECRET = [Text.Encoding]::UTF8.GetString($bytes)
    "Run $Run"
    & $exe $Phase -o "$log,txt"
    $result = $LASTEXITCODE
    Get-Content -LiteralPath $log | Select-String '^(PASS|FAIL|Totals:)' | ForEach-Object Line
    if ($result) { throw 'Check the private log' }
} finally {
    if ($bytes) { [array]::Clear($bytes) }
    foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name,$before[$name]) }
}
