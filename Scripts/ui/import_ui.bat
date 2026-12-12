@echo off
rem Arayuz PNG'lerini editor penceresi acmadan /Game/Sofra/UI altina doku olarak alir (Scripts\ui\import_ui.py).
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
rem Motor baska yere kuruluysa: set SOFRA_UE=D:\UE_5.8 (ya da D:\UE_5.8 kendiliginden bulunur).
if defined SOFRA_UE set "UE=%SOFRA_UE%"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\Engine" set "UE=D:\UE_5.8"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\UE_5.8\Engine" set "UE=D:\UE_5.8\UE_5.8"
for %%I in ("%~dp0..\..\Sofra.uproject") do set "PROJ=%%~fI"
for %%I in ("%~dp0import_ui.py") do set "SCRIPT=%%~fI"
start "" /belownormal /b /wait "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -run=pythonscript -script="%SCRIPT%" -unattended -nosplash -nullrhi -nopause -stdout
echo EXIT %ERRORLEVEL%
