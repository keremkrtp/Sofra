@echo off
rem Tripo modellerini iceri alir: once dokulari 1024'e kucultur (python + Pillow), sonra editor komut satirinda
rem Scripts\import_models.py calisir. Yalniz bazi modeller icin once: set SOFRA_ONLY=Ekmek,Tabak
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
for %%I in ("%~dp0..\Sofra.uproject") do set "PROJ=%%~fI"
for %%I in ("%~dp0import_models.py") do set "SCRIPT=%%~fI"
python "%~dp0make_model_textures.py"
if errorlevel 1 exit /b 1
start "" /belownormal /b /wait "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -run=pythonscript -script="%SCRIPT%" -unattended -nosplash -nullrhi -nopause -stdout
echo EXIT %ERRORLEVEL%
