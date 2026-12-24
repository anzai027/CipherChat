param(
    [string]$Build='build/course',
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Name='CipherChat-Windows-x64'
)
$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$bin=(Resolve-Path -LiteralPath $Build).Path
$cache=Get-Content (Join-Path $bin 'CMakeCache.txt')
if ($cache -notcontains 'CMAKE_BUILD_TYPE:STRING=Release' -or
    $cache -notcontains 'CIPHERCHAT_CRYPTO:BOOL=ON' -or
    $cache -notcontains 'CIPHERCHAT_CA:FILEPATH=') {
    throw 'Expected a Release client with Signal and no bundled certificate'
}
$deps=if ($env:CIPHERCHAT_DEPS) { $env:CIPHERCHAT_DEPS } else { 'build' }
$tools=(Resolve-Path (Join-Path $deps 'sdk/bin')).Path
$env:Path="$tools;$env:Path"
$folder=Join-Path $PWD 'build/desktop-premium'
$dest=Join-Path $folder $Name
$archive="$dest.zip"
if ((Test-Path -LiteralPath $dest) -or (Test-Path -LiteralPath $archive)) {
    throw 'Choose a new output name'
}
$null=New-Item -ItemType Directory -Path $dest
foreach ($file in 'cipherchat.exe','cipherchat_crypto.dll','libsodium.dll') {
    Copy-Item -LiteralPath (Join-Path $bin $file) -Destination $dest
}
& "$tools/windeployqt.exe" --release --no-compiler-runtime --no-translations --qmldir src/network --include-plugins qsqlite,qschannelbackend "$dest/cipherchat.exe"
if ($LASTEXITCODE) { throw 'windeployqt failed' }
foreach ($file in 'tls/qschannelbackend.dll','sqldrivers/qsqlite.dll','platforms/qwindows.dll','imageformats/qjpeg.dll','qml/QtQuick/qmldir') {
    if (!(Test-Path -LiteralPath (Join-Path $dest $file))) { throw "Missing $file" }
}
$null=New-Item -ItemType Directory -Path "$dest/docs"
Copy-Item -LiteralPath 'THIRD_PARTY_NOTICES.md','SECURITY.md','docs/ui-review/Lucide-LICENSE.txt' -Destination $dest
Copy-Item -LiteralPath 'docs/USER_GUIDE.md','docs/DEMO_GUIDE.md' -Destination "$dest/docs"
Copy-Item -LiteralPath 'LICENSES' -Destination $dest -Recurse
@('[Paths]','Prefix=.','Plugins=.','QmlImports=qml') | Set-Content -LiteralPath "$dest/qt.conf" -Encoding ascii
@(
    'CipherChat · Windows x64'
    ''
    '完整解压后双击 cipherchat.exe。需要微软 Visual C++ x64 运行库。'
    '请向管理员索取服务器地址和经过核对的公开证书。操作说明见 docs/USER_GUIDE.md。'
    '此包只包含客户端。单机演示指南所需的服务器和演示脚本在单独的课程包中。'
    '这是本机评审用的未签名构建。请用测试资料。授权范围见 THIRD_PARTY_NOTICES.md。'
) | Set-Content -LiteralPath "$dest/使用说明.txt" -Encoding utf8
$unexpected=Get-ChildItem -LiteralPath $dest -File -Recurse -Force | Where-Object {
    $_.Name -match '(?i)\.(key|pem|cer|crt|pfx|p12|env|db|sql|sqlite|vault|ini|pdb|log|dmp|zip)$' -or
    ($_.Extension -eq '.exe' -and $_.Name -ne 'cipherchat.exe')
}
if ($unexpected) { throw 'Unexpected files in client folder' }
python -m zipfile -c $archive $dest
if ($LASTEXITCODE) { throw 'Cannot create client archive' }
python -m zipfile -t $archive
if ($LASTEXITCODE) { throw 'Cannot read client archive' }
Get-FileHash -Algorithm SHA256 -LiteralPath $archive, "$dest/cipherchat.exe"
