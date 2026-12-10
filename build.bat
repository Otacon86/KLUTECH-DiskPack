@echo off
setlocal EnableDelayedExpansion

cd /d "%~dp0"

set "BUILD_WIN=build\win"
set "BUILD_DOS=build\dos"
set "TEST_DIR=test_data"

if not exist "%BUILD_WIN%" mkdir "%BUILD_WIN%"
if not exist "%BUILD_DOS%" mkdir "%BUILD_DOS%"
if not exist "%TEST_DIR%" mkdir "%TEST_DIR%"

echo ============================================
echo  KLUTECH-DiskPack Build Script
echo ============================================

if /I "%~1"=="clean" goto :clean
if /I "%~1"=="dos" goto :build_dos
if /I "%~1"=="win" goto :build_win

:build_win
echo.
echo [1/2] Baue Windows-Tool (kdp_pack.exe)...
where gcc >nul 2>&1
if %ERRORLEVEL%==0 (
    gcc -O2 -Wall -Wextra -Isrc\common src\common\crc32.c src\pack_win\kdp_pack.c -o "%BUILD_WIN%\kdp_pack.exe"
    if errorlevel 1 goto :fail
    echo OK: %BUILD_WIN%\kdp_pack.exe erstellt.
) else (
    where cl >nul 2>&1
    if %ERRORLEVEL%==0 (
        cl /nologo /O2 /W3 /Isrc\common src\common\crc32.c src\pack_win\kdp_pack.c /Fe:"%BUILD_WIN%\kdp_pack.exe"
        if errorlevel 1 goto :fail
        echo OK: %BUILD_WIN%\kdp_pack.exe erstellt.
    ) else (
        echo WARNUNG: Weder gcc noch cl im PATH gefunden. Windows-Build uebersprungen.
    )
)

if /I "%~1"=="win" goto :done

:build_dos
echo.
echo [2/2] Baue MS-DOS 6.00 Tool (KDPACK.EXE mit Open Watcom)...

if not defined WATCOM (
    if exist "C:\WATCOM\binnt\wcl.exe" set "WATCOM=C:\WATCOM"
)

if defined WATCOM (
    set "PATH=%WATCOM%\binnt;%WATCOM%\binw;%PATH%"
    set "INCLUDE=%WATCOM%\h;%WATCOM%\h\nt;src\common"
)

where wcl >nul 2>&1
if errorlevel 1 (
    echo FEHLER: Open Watcom (wcl.exe) nicht gefunden.
    echo Bitte WATCOM-Pfad pruefen oder Open Watcom Umgebung setzen.
    goto :fail
)

rem -bt=dos : Zielsystem MS-DOS
rem -ms   : Small Memory Model (kompakt fuer 16-bit DOS)
rem -0    : 8086-kompatibler Code (laeuft auch auf aelterer CPU)
rem -wx   : Warnungen anzeigen
wcl -bt=dos -ms -0 -wx -Isrc\common src\common\crc32.c src\unpack_dos\kdp_unpack.c -fe="%BUILD_DOS%\KDPACK.EXE"
if errorlevel 1 goto :fail
echo OK: %BUILD_DOS%\KDPACK.EXE erstellt.
goto :done

:clean
echo Raeume Build-Artefakte auf...
if exist "build" rmdir /s /q "build"
echo OK: build\ entfernt.
goto :end

:fail
echo.
echo FEHLER beim Build-Vorgang!
exit /b 1

:done
echo.
echo ============================================
echo  Build abgeschlossen.
echo ============================================

:end
endlocal