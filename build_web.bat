@echo off
rem Launcher: runs build_web.sh inside MSYS2 UCRT64 so Emscripten always sees
rem the same paths (mixing cmd.exe and MSYS2 makes it wipe its cache).
setlocal

set "MSYS_ROOT=C:\msys64"
if not exist "%MSYS_ROOT%\usr\bin\bash.exe" (
    echo [ERROR] MSYS2 not found at %MSYS_ROOT%
    pause
    exit /b 1
)

set "MSYSTEM=UCRT64"
set "CHERE_INVOKING=1"
"%MSYS_ROOT%\usr\bin\bash.exe" -lc "./build_web.sh"
if errorlevel 1 (
    echo.
    echo Build failed - see the messages above.
    pause
    exit /b 1
)
endlocal
