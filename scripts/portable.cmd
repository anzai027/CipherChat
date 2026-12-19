@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not defined CIPHERCHAT_DEPS set "CIPHERCHAT_DEPS=%CD%\build"
set "PATH=%CIPHERCHAT_DEPS%\sdk\bin;%PATH%"
set "dest=build\CipherChat-1.0.0"
if exist "%dest%" exit /b 2
mkdir "%dest%" || exit /b 3
for %%F in (cipherchat.exe chat_server.exe cipherchat_crypto.dll libsodium.dll) do copy "build\course\%%F" "%dest%\" >nul || exit /b 4
"%CIPHERCHAT_DEPS%\sdk\bin\windeployqt.exe" --release --no-compiler-runtime --no-translations --qmldir src\network --include-plugins qsqlite,qschannelbackend "%dest%\cipherchat.exe" "%dest%\chat_server.exe" || exit /b 5
for %%F in (tls\qschannelbackend.dll sqldrivers\qsqlite.dll platforms\qwindows.dll qml\QtQuick\qmldir) do if not exist "%dest%\%%F" exit /b 6
for %%F in (scripts\demo.cmd scripts\certs.py src\network\brand.ico docs\ui-review\Lucide-LICENSE.txt README.md THIRD_PARTY_NOTICES.md SECURITY.md) do copy "%%F" "%dest%\" >nul || exit /b 7
mkdir "%dest%\docs"
copy docs\*GUIDE.md "%dest%\docs\" >nul || exit /b 8
xcopy LICENSES "%dest%\LICENSES\" /E /I /Q || exit /b 9
(echo [Paths]& echo Prefix=.& echo Plugins=.& echo QmlImports=qml)>"%dest%\qt.conf"
python -m zipfile -c "%dest%.zip" "%dest%" || exit /b 10
