@echo off
setlocal enabledelayedexpansion
title Plug - uninstaller
rem Removes the Plug phone app and driver. Your game folder is never changed.
set "HERE=%~dp0"
set "GAME="
for %%P in ("C:\Games\Grand Theft Auto VI\game" "C:\Program Files\Rockstar Games\Grand Theft Auto VI\game" "C:\Program Files\Epic Games\GTAVI\game") do if not defined GAME if exist "%%~P\data.rpf" set "GAME=%%~P"
if not defined GAME set /p GAME="Path to your GTA VI 'game' folder: "
set "MODS="
if exist "%LOCALAPPDATA%\VODKA\mods\*" set "MODS=%LOCALAPPDATA%\VODKA\mods"
if not defined MODS set /p MODS="Path to your loader's 'mods' folder: "
set "V="
for /d %%D in ("%USERPROFILE%\Downloads\vicerpf*windows-x64*") do if exist "%%D\vicerpf.exe" set "V=%%D\vicerpf.exe"
for /d %%D in ("%USERPROFILE%\Downloads\vicerpf*windows-x64*") do for /d %%E in ("%%D\*") do if exist "%%E\vicerpf.exe" set "V=%%E\vicerpf.exe"
if defined V "%V%" mod uninstall "%GAME%" plug-phone-app --mods "%MODS%"
if exist "%MODS%\Plug.asi" del "%MODS%\Plug.asi"
echo Done. Plug removed. (plug_phone.ini and your save were left in place.)
pause
