@echo off
setlocal

set "MSYS_ROOT=C:\msys64"
if not exist "%MSYS_ROOT%\usr\bin\bash.exe" (
    echo [ERROR] MSYS2 was not found at %MSYS_ROOT%.
    echo Install MSYS2 first from https://www.msys2.org/ and re-run this script.
    pause
    exit /b 1
)

set "MSYSTEM=UCRT64"
set "CHERE_INVOKING=1"

echo Updating MSYS2 package database and installing required UCRT64 packages...
"%MSYS_ROOT%\usr\bin\bash.exe" -lc "pacman -Syu --noconfirm && pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sdl3 mingw-w64-ucrt-x86_64-sdl3-image mingw-w64-ucrt-x86_64-emscripten"
if errorlevel 1 (
    echo.
    echo [ERROR] Package installation failed. See messages above.
    pause
    exit /b 1
)

echo.
echo [SUCCESS] All dependencies are installed!
pause
endlocal