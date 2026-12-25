@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "root=%LOCALAPPDATA%\CipherChatCourse\Local"
set "cert=%root%\cert"
set "CIPHERCHAT_BIND="
if not exist "%cert%" python certs.py "%cert%" || goto fail
openssl verify -purpose sslserver -verify_ip 127.0.0.1 -CAfile "%cert%\ca.pem" "%cert%\server.pem" || goto fail
set "CIPHERCHAT_SERVER_DATA=%root%\server"
set "CIPHERCHAT_LOCAL_CA=%cert%\ca.pem"
start "CipherChat local server" "%CD%\chat_server.exe" "%cert%\server.pem" "%cert%\server.key" 18443
for %%U in (Alice Bob) do call :launch %%U
exit /b 0
:launch
set "CIPHERCHAT_PROFILE=%root%\%1"
start "CipherChat local" "%CD%\cipherchat.exe" --local
exit /b 0
:fail
echo Check Python, OpenSSL and the local test certificate. See azure-client.md.
pause
exit /b 1
