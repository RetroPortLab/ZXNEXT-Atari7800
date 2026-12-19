@echo off
setlocal enabledelayedexpansion
rem NEXT7800 (KS3): builds the core in a fresh Vivado, then copies the
rem bitstream to any Next SD card it finds (TBBLUE.FW or \machines), into
rem \machines\a7800 (made if missing, with its core.cfg and core.nxi), and
rem makes \a7800 for the games (and the BIOS, boot0.rom, if you have one).
rem This file is named for the version (build_all_0.18.bat now) and is renamed
rem with every one.
rem It also makes a release named after the version in fw\main.c:
rem release\ZXNEXT-Atari7800 v0.18\ (the files as they go on the SD card) and
rem release\ZXNEXT-Atari7800 v0.18.zip.
rem Vivado's output goes to vivado\build\vivado.log too.
rem If the build fails, vivado\build\utilization_synth_hier.rpt says how
rem big each part came out (it is written before placing).
rem Made by Claude for Tyke's Retro Port Lab builds.
cd /d "%~dp0vivado"

rem ---- find Vivado (PATH first, then the usual install folders)
set VIV=
where vivado.bat >nul 2>&1 && set VIV=vivado
if not defined VIV for /d %%D in (D:\AMDDesignTools\* C:\AMDDesignTools\* E:\AMDDesignTools\* C:\Xilinx\Vivado\* D:\Xilinx\Vivado\* C:\Xilinx\* D:\Xilinx\*) do (
	if exist "%%D\Vivado\bin\vivado.bat" set "VIV=%%D\Vivado\bin\vivado.bat"
	if exist "%%D\bin\vivado.bat" set "VIV=%%D\bin\vivado.bat"
)
if not defined VIV (
	echo Vivado not found. Run this from a Vivado command prompt, or add its bin folder to PATH.
	pause & exit /b 1
)
echo Vivado: !VIV!

rem ---- the release name: VERSION in fw\main.c ("NEXT7800 0.18" -> ZXNEXT-Atari7800 v0.18)
set REL=
for /f tokens^=2^ delims^=^" %%V in ('findstr /c:"#define VERSION " "..\fw\main.c"') do set "REL=%%V"
if not defined REL set "REL=NEXT7800 0.0"
rem ("NEXT7800 0.18" -> ZXNEXT-Atari7800 v0.18: every release zip is ZXNEXT-<Machine> v<version>.zip)
for /f "tokens=2" %%A in ("!REL!") do set "VER=%%A"
set "REL=ZXNEXT-Atari7800 v!VER!"
echo Release: !REL!
set FAILED=

echo.
echo ===== Atari 7800 / 2600 =====
if not exist "build\" mkdir "build"
if exist "build\next7800.bit" del "build\next7800.bit"
call "!VIV!" -mode batch -nojournal -log build\vivado.log -source build.tcl
if not exist "build\next7800.bit" ( echo *** 7800 FAILED *** & set "FAILED=!FAILED! 7800" )

if exist "build\next7800.bit" (
	echo.
	echo ===== release\!REL! =====
	if exist "..\release\!REL!\" rmdir /s /q "..\release\!REL!"
	if not exist "..\release\!REL!\machines\a7800\" mkdir "..\release\!REL!\machines\a7800"
	if not exist "..\release\!REL!\a7800\" mkdir "..\release\!REL!\a7800"
	copy /y "build\next7800.bit" "..\release\!REL!\machines\a7800\core3.bit" >nul
	copy /y "..\sdcard\machines\a7800\core.cfg" "..\release\!REL!\machines\a7800\" >nul
	copy /y "..\sdcard\machines\a7800\core.nxi" "..\release\!REL!\machines\a7800\" >nul
	copy /y "..\sdcard\a7800\readme.txt" "..\release\!REL!\a7800\" >nul
	copy /y "..\README.md" "..\release\!REL!\" >nul
	if exist "..\release\!REL!.zip" del "..\release\!REL!.zip"
	powershell -NoProfile -Command "Compress-Archive -Path '..\release\!REL!\*' -DestinationPath '..\release\!REL!.zip' -Force" && echo   release\!REL!.zip
)

echo.
echo ===== copying to SD cards =====
set FOUND=
rem (a Next card: TBBLUE.FW at its root, or a \machines folder)
for %%L in (D E F G H I J K L M N O P Q R S T U V W X Y Z) do (
 set CARD=
 if exist "%%L:\TBBLUE.FW" set CARD=1
 if exist "%%L:\machines\" set CARD=1
 if "!CARD!"=="1" (
	set FOUND=1
	echo SD card on %%L:
	if exist "build\next7800.bit" (
		if not exist "%%L:\machines\a7800\" mkdir "%%L:\machines\a7800"
		copy /y "build\next7800.bit" "%%L:\machines\a7800\core3.bit" >nul && echo   machines\a7800\core3.bit
		copy /y "..\sdcard\machines\a7800\core.cfg" "%%L:\machines\a7800\" >nul
		if not exist "%%L:\machines\a7800\core.nxi" copy /y "..\sdcard\machines\a7800\core.nxi" "%%L:\machines\a7800\" >nul
		if not exist "%%L:\a7800\" mkdir "%%L:\a7800"
		if not exist "%%L:\a7800\readme.txt" copy /y "..\sdcard\a7800\readme.txt" "%%L:\a7800\" >nul
	)
) )
if not defined FOUND echo No Next SD card found: copy vivado\build\next7800.bit to \machines\a7800\core3.bit by hand.
echo.
if defined FAILED ( echo FAILED:!FAILED!  -- tell Claude, and send vivado\build\ reports if asked ) else echo Build OK: !REL!
pause
