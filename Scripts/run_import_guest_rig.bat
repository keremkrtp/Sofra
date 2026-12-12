@echo off
rem Iskeletli govdeleri (SK_Misafir, SK_Maskeli) iceri alir. FBX'leri yeniden uretmek icin once Blender'da:
rem   blender -b --factory-startup --python Scripts\rig\rig_guest.py -- <Misafir_Govde.fbx> <SK_Misafir.fbx> <Misafir_Rig.blend>
rem   (maskeli: set SOFRA_RIG_HEIGHT=2.0 ve SOFRA_RIG_NAME=SK_Maskeli; Maskeli_Govde.fbx -> SK_Maskeli.fbx). Yalniz biri: set SOFRA_ONLY=SK_Maskeli
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
rem Motor baska yere kuruluysa: set SOFRA_UE=D:\UE_5.8 (ya da D:\UE_5.8 / D:\Epic Games\UE_5.8 kendiliginden bulunur).
if defined SOFRA_UE set "UE=%SOFRA_UE%"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\Engine" set "UE=D:\UE_5.8"
if not exist "%UE%\Engine" if exist "D:\Epic Games\UE_5.8\Engine" set "UE=D:\Epic Games\UE_5.8"
for %%I in ("%~dp0..\Sofra.uproject") do set "PROJ=%%~fI"
for %%I in ("%~dp0import_guest_rig.py") do set "SCRIPT=%%~fI"
start "" /belownormal /b /wait "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -run=pythonscript -script="%SCRIPT%" -unattended -nosplash -nullrhi -nopause -stdout
echo EXIT %ERRORLEVEL%
