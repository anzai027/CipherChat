@echo off
setlocal
cd /d "%~dp0..\.." || exit /b 1
if not defined CIPHERCHAT_SITE exit /b 2
if not defined CIPHERCHAT_DEPS set "CIPHERCHAT_DEPS=%CD%\build"
if not defined PROTOC for %%F in (protoc.exe) do set "PROTOC=%%~$PATH:F"
if not exist "%PROTOC%" exit /b 3
if not "%VSCMD_ARG_TGT_ARCH%"=="x64" call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if not "%VSCMD_ARG_TGT_ARCH%"=="x64" exit /b 4
set "PATH=%CIPHERCHAT_DEPS%\sdk\bin;%USERPROFILE%\.cargo\bin;%PATH%"
set "out=%CIPHERCHAT_SITE%\release"
for %%F in (azure.txt ca.pem server.pem) do if not exist "%CIPHERCHAT_SITE%\%%F" exit /b 5
python -c "import ipaddress,os,pathlib,subprocess; p=pathlib.Path(os.environ['CIPHERCHAT_SITE']); ip=ipaddress.IPv4Address((p/'azure.txt').read_text().strip()); subprocess.run(['openssl','verify','-purpose','sslserver','-verify_ip',str(ip),'-CAfile',p/'ca.pem',p/'server.pem'],check=True)" || exit /b 7
cmake -S . -B "%out%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release ^
 "-DCMAKE_PREFIX_PATH=%CIPHERCHAT_DEPS%\sdk" "-DCIPHERCHAT_SODIUM_ROOT=%CIPHERCHAT_DEPS%\libsodium-1.0.22\libsodium" ^
 "-DPROTOC=%PROTOC%" "-DCIPHERCHAT_CA=%CIPHERCHAT_SITE%\ca.pem" "-DCIPHERCHAT_AZURE=%CIPHERCHAT_SITE%\azure.txt" || exit /b 8
cmake --build "%out%" -j 4 --target cipherchat chat_server remote_test || exit /b 9
if /i not "%~1"=="pack" exit /b 0
set "dest=%CIPHERCHAT_SITE%\CipherChat-Windows-x64"
if exist "%dest%" exit /b 10
if exist "%dest%.zip" exit /b 10
mkdir "%dest%" || exit /b 11
for %%F in (cipherchat.exe chat_server.exe cipherchat_crypto.dll libsodium.dll) do copy "%out%\%%F" "%dest%\" >nul || exit /b 12
"%CIPHERCHAT_DEPS%\sdk\bin\windeployqt.exe" --release --no-compiler-runtime --no-translations --qmldir src\network --include-plugins qsqlite,qschannelbackend "%dest%\cipherchat.exe" "%dest%\chat_server.exe" || exit /b 13
for /d %%D in ("%VCToolsRedistDir%x64\Microsoft.VC*.CRT") do copy "%%~fD\*.dll" "%dest%\" >nul || exit /b 14
for %%F in (tls\qschannelbackend.dll sqldrivers\qsqlite.dll platforms\qwindows.dll imageformats\qjpeg.dll qml\QtQuick\qmldir msvcp140.dll vcruntime140.dll) do if not exist "%dest%\%%F" exit /b 15
for %%F in (scripts\azure\local.cmd scripts\certs.py docs\azure-client.md docs\USER_GUIDE.md docs\ui-review\Lucide-LICENSE.txt THIRD_PARTY_NOTICES.md) do copy "%%F" "%dest%\" >nul || exit /b 16
xcopy LICENSES "%dest%\LICENSES\" /E /I /Q || exit /b 17
copy "%CIPHERCHAT_SITE%\ca.pem" "%dest%\ca.pem" >nul || exit /b 18
(echo [Paths]& echo Prefix=.& echo Plugins=.& echo QmlImports=qml)>"%dest%\qt.conf"
python -m zipfile -c "%dest%.zip" "%dest%" || exit /b 19
python -m zipfile -t "%dest%.zip" || exit /b 20
