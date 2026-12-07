@echo off
setlocal
if "%~1"=="" (echo Usage: scripts\acceptance.cmd NEW_DIRECTORY & exit /b 1)
if exist "%~1" (echo Choose a new build directory & exit /b 1)
if not defined QT_ROOT set "QT_ROOT=%CD%\build\sdk"
if not defined CARGO_HOME set "CARGO_HOME=%CD%\build\registry"
if not defined PROTOC (echo Set PROTOC to protoc.exe & exit /b 1)
if not defined VSCMD_ARG_TGT_ARCH (
    call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
)
set "PATH=%USERPROFILE%\.cargo\bin;%QT_ROOT%\bin;%PATH%"
cmake -S . -B "%~1" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=%QT_ROOT%" "-DPROTOC=%PROTOC%" || exit /b 1
cmake --build "%~1" || exit /b 1
ctest --test-dir "%~1" --output-on-failure --no-tests=error
exit /b %errorlevel%
