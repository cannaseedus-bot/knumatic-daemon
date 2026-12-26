@echo off
setlocal

echo.
echo  KNUMATIC Workflow Daemon - Build
echo  =================================
echo.

rem ── Locate cmake ─────────────────────────────────────────────────────────
set "CMAKE_VERSION=3.28.1"
set "CMAKE_CACHE=%~dp0tools\cmake"
set "CMAKE_AUTO=%CMAKE_CACHE%\cmake-%CMAKE_VERSION%-windows-x86_64\bin"

rem First check PATH and common install locations
set "PATH=C:\Program Files\CMake\bin;C:\Program Files (x86)\CMake\bin;%PATH%"
where cmake >nul 2>&1
if %ERRORLEVEL% EQU 0 goto :cmake_ok

rem Check local cached download
if exist "%CMAKE_AUTO%\cmake.exe" (
    set "PATH=%CMAKE_AUTO%;%PATH%"
    goto :cmake_ok
)

rem Download cmake automatically
echo  [INFO] cmake not found -- downloading cmake %CMAKE_VERSION% (one-time setup)...
if not exist "%CMAKE_CACHE%" mkdir "%CMAKE_CACHE%"
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    "$v='%CMAKE_VERSION%';" ^
    "$u='https://github.com/cmake/cmake/releases/download/v'+$v+'/cmake-'+$v+'-windows-x86_64.zip';" ^
    "$z=[IO.Path]::Combine($env:TEMP,'cmake-dl.zip');" ^
    "Write-Host '  Downloading cmake $v...';" ^
    "Invoke-WebRequest -Uri $u -OutFile $z -UseBasicParsing;" ^
    "Write-Host '  Extracting...';" ^
    "Expand-Archive -Path $z -DestinationPath '%CMAKE_CACHE%' -Force;" ^
    "Remove-Item $z;" ^
    "Write-Host '  cmake ready.'"
if %ERRORLEVEL% NEQ 0 (
    echo  [ERROR] cmake download failed. Install cmake 3.20+ from https://cmake.org/download/
    pause
    exit /b 1
)
if not exist "%CMAKE_AUTO%\cmake.exe" (
    echo  [ERROR] cmake extraction failed. Install cmake 3.20+ from https://cmake.org/download/
    pause
    exit /b 1
)
set "PATH=%CMAKE_AUTO%;%PATH%"

:cmake_ok
echo  [OK] cmake found.

rem ── Build type ────────────────────────────────────────────────────────────
set BUILD_TYPE=Release
if /i "%1"=="debug" set BUILD_TYPE=Debug

rem ── Configure ────────────────────────────────────────────────────────────
if not exist build mkdir build
cmake -S . -B build -DCMAKE_BUILD_TYPE=%BUILD_TYPE%
if %ERRORLEVEL% NEQ 0 ( echo [ERROR] CMake configure failed. & pause & exit /b 1 )

rem ── Compile ───────────────────────────────────────────────────────────────
cmake --build build --config %BUILD_TYPE% --parallel
if %ERRORLEVEL% NEQ 0 ( echo [ERROR] Build failed. & pause & exit /b 1 )

echo.
echo  [OK] Build complete: build\%BUILD_TYPE%\knumatic-daemon.exe
echo.
echo  Usage:
echo    knumatic-daemon.exe --knumatic-corpus --http 9032
echo    knumatic-daemon.exe --aiml-corpus your-corpus.jsonl --http 9032
echo    knumatic-daemon.exe --chat "create agent for gameday"
echo.
pause
