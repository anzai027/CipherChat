@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "root=%LOCALAPPDATA%\CipherChatCourse\1"
set "cert=%root%\certs"
set "port=18443"
if /i "%~1"=="Carol" goto carol
if /i "%~1"=="Bob" goto bob
if /i "%~1"=="Alice" goto alice
if not exist "%root%" mkdir "%root%" || goto fail
if not exist "%cert%" python certs.py "%cert%" || goto fail
openssl verify -CAfile "%cert%\ca.pem" -purpose sslserver -verify_ip 127.0.0.1 "%cert%\server.pem" || goto fail
set "CIPHERCHAT_SERVER_DATA=%root%\server"
start "CipherChat Server" "%CD%\chat_server.exe" "%cert%\server.pem" "%cert%\server.key" %port%
echo Use 127.0.0.1 port %port%
echo CA: %cert%\ca.pem
call :client Alice
call :client Bob
pause
exit /b
:carol
call :client Carol
exit /b
:alice
call :client Alice
exit /b
:bob
call :client Bob
exit /b
:client
set "CIPHERCHAT_PROFILE=%root%\%1"
start "CipherChat %1" "%CD%\cipherchat.exe"
exit /b
:fail
echo Check Python, OpenSSL and certificate expiry.
pause
exit /b 1
