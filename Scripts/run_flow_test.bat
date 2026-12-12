@echo off
rem Bes servisi ekransiz bastan sona oynatir (corbada ve maskelide birer kez bilerek kural bozar).
rem "run_flow_test.bat -SofraService=4" tuzdan baslar ve tuzda/kadehte de bilerek kural bozar.
rem Her iki kosuda
rem Saved\Shots altina goruntu birakir ve cikar. Sonuc: Saved\Logs\Sofra.log icinde LogSofra satirlari.
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
rem Motor baska yere kuruluysa: set SOFRA_UE=D:\UE_5.8 (ya da D:\UE_5.8 kendiliginden bulunur).
if defined SOFRA_UE set "UE=%SOFRA_UE%"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\Engine" set "UE=D:\UE_5.8"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\UE_5.8\Engine" set "UE=D:\UE_5.8\UE_5.8"
for %%I in ("%~dp0..\Sofra.uproject") do set "PROJ=%%~fI"
start "" /belownormal /b /wait "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -game -RenderOffscreen -ResX=1280 -ResY=720 -windowed -nosound -unattended -nosplash -nopause -stdout -SofraFlow %*
echo EXIT %ERRORLEVEL%
