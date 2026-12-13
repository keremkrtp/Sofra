@echo off
rem Oyunu ekransiz calistirir, ekmek ihlalini dener, Saved\Shots altina goruntu birakir ve cikar.
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
rem Motor baska yere kuruluysa: set SOFRA_UE=D:\UE_5.8 (ya da D:\UE_5.8 kendiliginden bulunur).
if defined SOFRA_UE set "UE=%SOFRA_UE%"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\Engine" set "UE=D:\UE_5.8"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\UE_5.8\Engine" set "UE=D:\UE_5.8\UE_5.8"
if not exist "%UE%\Engine" if exist "D:\Epic Games\UE_5.8\Engine" set "UE=D:\Epic Games\UE_5.8"
for %%I in ("%~dp0..\Sofra.uproject") do set "PROJ=%%~fI"
start "" /belownormal /b /wait "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -game -RenderOffscreen -ResX=1280 -ResY=720 -windowed -nosound -unattended -nosplash -nopause -stdout -SofraShot %*
echo EXIT %ERRORLEVEL%
