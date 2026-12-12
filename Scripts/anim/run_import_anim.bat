@echo off
rem Iskelet govdeleri ve Mixamo animasyonlarini ekransiz Content/Sofra/Characters/Anim altina alir.
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
if defined SOFRA_UE set "UE=%SOFRA_UE%"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\Engine" set "UE=D:\UE_5.8"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\UE_5.8\Engine" set "UE=D:\UE_5.8\UE_5.8"
for %%I in ("%~dp0..\..\Sofra.uproject") do set "PROJ=%%~fI"
for %%I in ("%~dp0import_anim.py") do set "SCRIPT=%%~fI"
start "" /belownormal /b /wait "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -run=pythonscript -script="%SCRIPT%" -unattended -nosplash -nullrhi -nopause -stdout
echo EXIT %ERRORLEVEL%
exit /b %ERRORLEVEL%
