@echo off
rem Uc servisi ekransiz bastan sona oynatir (corbada ve maskelide birer kez bilerek kural bozar),
rem Saved\Shots altina goruntu birakir ve cikar. Sonuc: Saved\Logs\Sofra.log icinde LogSofra satirlari.
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
for %%I in ("%~dp0..\Sofra.uproject") do set "PROJ=%%~fI"
start "" /belownormal /b /wait "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -game -RenderOffscreen -ResX=1280 -ResY=720 -windowed -nosound -unattended -nosplash -nopause -stdout -SofraFlow %*
echo EXIT %ERRORLEVEL%
