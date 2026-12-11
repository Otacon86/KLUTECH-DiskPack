@echo off
setlocal EnableDelayedExpansion

cd /d "%~dp0"

set "BIN_DIR=bin"
set "OBJ_WIN=obj\win"
set "OBJ_DOS=obj\dos"
set "TEST_DIR=test_data"

if not exist "%BIN_DIR%" mkdir "%BIN_DIR%"
if not exist "%OBJ_WIN%" mkdir "%OBJ_WIN%"
if not exist "%OBJ_DOS%" mkdir "%OBJ_DOS%"
if not exist "%TEST_DIR%" mkdir "%TEST_DIR%"

if not defined WATCOM (
    if exist "C:\WATCOM\binnt\wcl.exe" set "WATCOM=C:\WATCOM"
    if exist "D:\watcom\binnt\wcl.exe" set "WATCOM=D:\watcom"
)

if defined WATCOM (
    set "PATH=%WATCOM%\binnt;%WATCOM%\binw;%PATH%"
    set "INCLUDE=%WATCOM%\h;%WATCOM%\h\nt;src\common;src\pack_win;%INCLUDE%"
)

echo ============================================
echo  KLUTECH-DiskPack Build Script
echo ============================================

if /I "%~1"=="clean" goto :clean
if /I "%~1"=="dos" goto :build_dos
if /I "%~1"=="win" goto :build_win

:build_win
echo.
echo [1/2] Baue Windows-Tool (%BIN_DIR%\KDPACKWIN.EXE)...
where wcl386 >nul 2>&1
if %ERRORLEVEL%==0 (
    wcl386 -bt=nt -l=nt_win -c -Isrc\common -Isrc\pack_win src\common\crc32.c -fo="%OBJ_WIN%\crc32.obj"
    if errorlevel 1 goto :fail
    wcl386 -bt=nt -l=nt_win -c -Isrc\common -Isrc\pack_win src\common\kdp_comp.c -fo="%OBJ_WIN%\kdp_comp.obj"
    if errorlevel 1 goto :fail
    wcl386 -bt=nt -l=nt_win -c -Isrc\common -Isrc\pack_win src\pack_win\kdp_pack.c -fo="%OBJ_WIN%\kdp_pack.obj"
    if errorlevel 1 goto :fail
    wcl386 -bt=nt -l=nt_win "%OBJ_WIN%\crc32.obj" "%OBJ_WIN%\kdp_comp.obj" "%OBJ_WIN%\kdp_pack.obj" -fe="%BIN_DIR%\KDPACKWIN.EXE" comctl32.lib shell32.lib user32.lib gdi32.lib
    if errorlevel 1 goto :fail
    echo OK: %BIN_DIR%\KDPACKWIN.EXE erstellt.
) else (
    where gcc >nul 2>&1
    if %ERRORLEVEL%==0 (
        gcc -O2 -Wall -Wextra -c -Isrc\common -Isrc\pack_win src\common\crc32.c -o "%OBJ_WIN%\crc32.o"
        if errorlevel 1 goto :fail
        gcc -O2 -Wall -Wextra -c -Isrc\common -Isrc\pack_win src\common\kdp_comp.c -o "%OBJ_WIN%\kdp_comp.o"
        if errorlevel 1 goto :fail
        gcc -O2 -Wall -Wextra -c -Isrc\common -Isrc\pack_win src\pack_win\kdp_pack.c -o "%OBJ_WIN%\kdp_pack.o"
        if errorlevel 1 goto :fail
        gcc -O2 "%OBJ_WIN%\crc32.o" "%OBJ_WIN%\kdp_comp.o" "%OBJ_WIN%\kdp_pack.o" -o "%BIN_DIR%\KDPACKWIN.EXE" -mwindows -lcomctl32 -lshell32 -luser32 -lgdi32
        if errorlevel 1 goto :fail
        echo OK: %BIN_DIR%\KDPACKWIN.EXE erstellt.
    ) else (
        where cl >nul 2>&1
        if %ERRORLEVEL%==0 (
            cl /nologo /O2 /W3 /c /Isrc\common /Isrc\pack_win /Fo"%OBJ_WIN%\\" src\common\crc32.c src\common\kdp_comp.c src\pack_win\kdp_pack.c
            if errorlevel 1 goto :fail
            link /nologo /SUBSYSTEM:WINDOWS /OUT:"%BIN_DIR%\KDPACKWIN.EXE" "%OBJ_WIN%\crc32.obj" "%OBJ_WIN%\kdp_comp.obj" "%OBJ_WIN%\kdp_pack.obj" comctl32.lib shell32.lib user32.lib gdi32.lib
            if errorlevel 1 goto :fail
            echo OK: %BIN_DIR%\KDPACKWIN.EXE erstellt.
        ) else (
            echo FEHLER: Weder wcl386, gcc noch cl im PATH gefunden. Windows-Build fehlgeschlagen.
            goto :fail
        )
    )
)

if /I "%~1"=="win" goto :done

:build_dos
echo.
echo [2/2] Baue MS-DOS 6.00 Tool (%BIN_DIR%\KDPACK.EXE mit Open Watcom, ab i386)...

where wcl >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo FEHLER: Open Watcom wcl.exe nicht gefunden.
    echo Bitte WATCOM-Pfad pruefen oder Open Watcom Umgebung setzen.
    goto :fail
)

wcl -bt=dos -ms -3 -k8192 -wx -DKDP_DECOMPRESS_ONLY -c -Isrc\common src\common\crc32.c -fo="%OBJ_DOS%\crc32.obj"
if errorlevel 1 goto :fail
wcl -bt=dos -ms -3 -k8192 -wx -DKDP_DECOMPRESS_ONLY -c -Isrc\common src\common\kdp_comp.c -fo="%OBJ_DOS%\kdp_comp.obj"
if errorlevel 1 goto :fail
wcl -bt=dos -ms -3 -k8192 -wx -DKDP_DECOMPRESS_ONLY -c -Isrc\common src\unpack_dos\kdp_unpack.c -fo="%OBJ_DOS%\kdp_unpack.obj"
if errorlevel 1 goto :fail
wcl -bt=dos -ms -3 -k8192 -wx "%OBJ_DOS%\crc32.obj" "%OBJ_DOS%\kdp_comp.obj" "%OBJ_DOS%\kdp_unpack.obj" -fe="%BIN_DIR%\KDPACK.EXE"
if errorlevel 1 goto :fail
echo OK: %BIN_DIR%\KDPACK.EXE erstellt.
goto :done

:clean
echo Raeume Build-Artefakte auf...
if exist "build" rmdir /s /q "build"
if exist "obj" rmdir /s /q "obj"
if exist "bin" rmdir /s /q "bin"
echo OK: Artefakte entfernt.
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