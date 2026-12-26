@echo off
setlocal

echo.
echo  KNUMATIC Workflow Daemon - Build
echo  =================================
echo.

rem ── Check for cmake ───────────────────────────────────────────────────────
where cmake >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo  [ERROR] cmake not found. Install CMake 3.20+ and add to PATH.
    pause
    exit /b 1
)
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
