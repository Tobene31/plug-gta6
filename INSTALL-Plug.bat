@echo off
setlocal enabledelayedexpansion
title Plug - one-click installer for GTA VI
rem ===========================================================================
rem  Plug installer. Run this AFTER extracting the zip. It will:
rem    1. read the phone's layouts from YOUR copy of the game (read-only)
rem    2. build the Plug phone screen
rem    3. install it, plus the Plug.asi driver and default settings
rem
rem  You need, one time:
rem    - GTA VI (PC) with ViceHook + a loader (larp / VODKA)
rem    - vicerpf (x64) unzipped in your Downloads  (github.com/0x000NULL/vicerpf/releases)
rem    - Python  (python.org  - tick "Add Python to PATH" when installing)
rem  CLOSE THE GAME before running.
rem ===========================================================================

set "HERE=%~dp0"
if "%HERE:~-1%"=="\" set "HERE=%HERE:~0,-1%"

echo(
echo   ==== Plug installer ====
echo(

rem --- 1) find your GTA VI "game" folder (has data.rpf). Edit GAME below if it isn't found. ---
set "GAME="
for %%P in (
  "C:\Games\Grand Theft Auto VI\game"
  "C:\Program Files\Rockstar Games\Grand Theft Auto VI\game"
  "C:\Program Files\Epic Games\GTAVI\game"
  "C:\Program Files (x86)\Steam\steamapps\common\Grand Theft Auto VI\game"
  "D:\Grand Theft Auto VI\game"
  "D:\Games\Grand Theft Auto VI\game"
  "D:\SteamLibrary\steamapps\common\Grand Theft Auto VI\game"
) do if not defined GAME if exist "%%~P\data.rpf" set "GAME=%%~P"
if not defined GAME (
  echo Could not find your GTA VI game folder automatically.
  set /p GAME="Paste the full path to your GTA VI 'game' folder (the one with data.rpf): "
)
if not exist "%GAME%\data.rpf" ( echo No data.rpf at "%GAME%". Open this file in Notepad and set GAME by hand. & pause & exit /b 1 )

rem --- 2) find your loader's mods folder (where ViceHook + plugins live) ---
set "MODS="
if exist "%LOCALAPPDATA%\VODKA\mods\*" set "MODS=%LOCALAPPDATA%\VODKA\mods"
if not defined MODS for /d %%D in ("%USERPROFILE%\OneDrive\Documents\GTA 6 PC\larp*") do if exist "%%D\mods" set "MODS=%%D\mods"
if not defined MODS for /d %%D in ("%USERPROFILE%\Documents\GTA 6 PC\larp*") do if exist "%%D\mods" set "MODS=%%D\mods"
if not defined MODS (
  echo Could not find your loader's mods folder automatically.
  set /p MODS="Paste the full path to your loader's 'mods' folder: "
)
if not exist "%MODS%" ( echo "%MODS%" doesn't exist. & pause & exit /b 1 )

rem --- 3) find vicerpf (x64) ---
set "V="
if exist "%HERE%\vicerpf.exe" set "V=%HERE%\vicerpf.exe"
if not defined V if exist "%USERPROFILE%\Downloads\vicerpf.exe" set "V=%USERPROFILE%\Downloads\vicerpf.exe"
if not defined V for /d %%D in ("%USERPROFILE%\Downloads\vicerpf*windows-x64*") do if exist "%%D\vicerpf.exe" set "V=%%D\vicerpf.exe"
if not defined V for /d %%D in ("%USERPROFILE%\Downloads\vicerpf*windows-x64*") do for /d %%E in ("%%D\*") do if exist "%%E\vicerpf.exe" set "V=%%E\vicerpf.exe"
if not defined V ( echo Could not find the x64 vicerpf. Unzip vicerpf-*-windows-x64.zip into Downloads and run this again. & pause & exit /b 1 )

rem --- 4) Python present? ---
where python >nul 2>&1 || ( echo Python isn't installed. Get it from python.org ^(tick "Add to PATH"^), then run this again. & pause & exit /b 1 )

rem --- 5) game must be closed ---
tasklist /fi "imagename eq larp.exe" | find /i "larp.exe" >nul && ( echo Close GTA first, then run this again. & pause & exit /b 1 )

echo Using these:
echo    game:    %GAME%
echo    mods:    %MODS%
echo    vicerpf: %V%
echo(
echo Press a key to install, or close this window to stop.
pause >nul

set "UI=%MODS%\plug_ui"
set "MOD=%MODS%\plug_mod"
if not exist "%UI%" mkdir "%UI%"

echo [1/5] Reading the phone layouts from your game (read-only)...
for %%F in (9645f8a2a96c09f2 f1a2138fa194fa06 a7e0bb0b4392d007) do "%V%" convert "%GAME%\data.rpf\7586dd004de05e68.rpf\%%F.zmt" -o "%UI%" || ( echo Could not read the game layouts. & pause & exit /b 1 )

echo [2/5] Building the Plug screen...
if not exist "%MOD%\data\ttdb\ui\ttdb_ui.ttpf" mkdir "%MOD%\data\ttdb\ui\ttdb_ui.ttpf"
copy /y "%HERE%\phone-ui\app_icon_plug.png" "%MOD%\data\ttdb\ui\ttdb_ui.ttpf\app_icon_plug.png" >nul
python "%HERE%\tools\make_plug_mod.py" "%UI%" "%MOD%" || ( echo Screen build failed. & pause & exit /b 1 )

echo [3/5] Installing the phone app (first run backs up your data.rpf once, ~480 MB)...
set "BACKUP=%USERPROFILE%\Documents\GTA 6 PC\backup"
if not exist "%BACKUP%" mkdir "%BACKUP%" 2>nul
if not exist "%BACKUP%\data.rpf" copy /y "%GAME%\data.rpf" "%BACKUP%\data.rpf" >nul
if not exist "%MOD%\vicerpf-mod.json" "%V%" mod init "%MOD%" --name plug-phone-app --game "%GAME%"
"%V%" mod check "%GAME%" "%MOD%" --mods "%MODS%"
if not exist "%MODS%\vicerpf_mods.dll" "%V%" mod loader --yes --mods "%MODS%"
"%V%" mod install "%GAME%" "%MOD%" --mods "%MODS%" || ( echo Phone-app install failed. & pause & exit /b 1 )

echo [4/5] Installing the Plug driver and default settings...
copy /y "%HERE%\release\Plug.asi" "%MODS%\Plug.asi" >nul || ( echo Could not copy Plug.asi. & pause & exit /b 1 )
if not exist "%MODS%\plug_phone.ini" copy /y "%HERE%\config\plug_phone.ini" "%MODS%\plug_phone.ini" >nul
if exist "%HERE%\plug_lines" ( echo   Adding NPC voices... & xcopy "%HERE%\plug_lines\*" "%MODS%\plug_lines\" /e /i /y /q >nul )
if exist "%HERE%\plug_cash.wav" copy /y "%HERE%\plug_cash.wav" "%MODS%\plug_cash.wav" >nul

echo [5/5] Done!
echo(
echo Start GTA, open the phone, scroll to the Plug tile and press A.
echo F6 opens Plug anywhere. Settings: plug_phone.ini in your mods folder.
echo(
pause
