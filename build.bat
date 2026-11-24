@echo off
setlocal

set "UCRT_BIN=C:\msys64\ucrt64\bin"
set "MSYS_BIN=C:\msys64\usr\bin"
set "PATH=%UCRT_BIN%;%MSYS_BIN%;%PATH%"
set "OUT=game"

where g++ >nul 2>nul
if errorlevel 1 (
    echo [ERROR] g++ was not found in %UCRT_BIN%.
    pause
    exit /b 1
)

if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OUT%\img" mkdir "%OUT%\img"

echo Compiling main.cpp with SDL3 and SDL3_image...
g++ -std=c++17 -O2 main.cpp -o "%OUT%\moai_game.exe" -static-libgcc -static-libstdc++ -lSDL3 -lSDL3_image -lm
if errorlevel 1 (
    echo [ERROR] Compilation failed.
    pause
    exit /b 1
)

echo Copying DLLs...
set "DLLS_COPIED=0"
where ldd >nul 2>nul
if not errorlevel 1 (
    rem Copy every MSYS2 ucrt64 DLL the exe depends on (including SDL3_image's own dependencies)
    for /f "tokens=1" %%D in ('ldd "%OUT%\moai_game.exe" ^| findstr /i /c:"/ucrt64/"') do (
        if exist "%UCRT_BIN%\%%D" (
            copy /Y "%UCRT_BIN%\%%D" "%OUT%\" >nul
            set "DLLS_COPIED=1"
        )
    )
)
if "%DLLS_COPIED%"=="0" (
    echo [WARN] Could not auto-detect DLL dependencies, copying SDL3 DLLs only.
    if exist "%UCRT_BIN%\SDL3.dll"       copy /Y "%UCRT_BIN%\SDL3.dll"       "%OUT%\" >nul
    if exist "%UCRT_BIN%\SDL3_image.dll" copy /Y "%UCRT_BIN%\SDL3_image.dll" "%OUT%\" >nul
)

echo Copying images...
if exist "img\" (
    xcopy /Y /Q /E "img\*" "%OUT%\img\" >nul
) else (
    for %%E in (png jpg jpeg bmp gif webp) do (
        if exist "*.%%E" copy /Y "*.%%E" "%OUT%\img\" >nul
    )
)

echo [SUCCESS] Built %OUT%\moai_game.exe! Starting game...
pushd "%OUT%"
moai_game.exe
popd
endlocal
