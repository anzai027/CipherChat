@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not defined CIPHERCHAT_DEPS set "CIPHERCHAT_DEPS=%CD%\build"
if not defined PROTOC for %%F in (protoc.exe) do set "PROTOC=%%~$PATH:F"
if not exist "%PROTOC%" exit /b 2
if not "%VSCMD_ARG_TGT_ARCH%"=="x64" call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if not "%VSCMD_ARG_TGT_ARCH%"=="x64" exit /b 3
set "PATH=%CIPHERCHAT_DEPS%\sdk\bin;%USERPROFILE%\.cargo\bin;%PATH%"
set "OUT=build\course"
if exist "%OUT%" exit /b 4
cmake -S . -B "%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=%CIPHERCHAT_DEPS%\sdk" "-DCIPHERCHAT_SODIUM_ROOT=%CIPHERCHAT_DEPS%\libsodium-1.0.22\libsodium" "-DPROTOC=%PROTOC%" || exit /b 5
cmake --build "%OUT%" -j 6 || exit /b 6
ctest --test-dir "%OUT%" -j 1 --output-on-failure --no-tests=error || exit /b 7
