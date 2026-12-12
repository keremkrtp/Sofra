@echo off
rem Performans olcumu (-SofraBench): ekransiz 1920x1200, ses yok, vsync kapali, kare siniri yok.
rem Once "scalability 0" (Dusuk), sonra "scalability 1" (Orta) ile kosar; her kosu bolum x varyant icin
rem "LogSofra: BENCH <bolum> ort=..ms p99=..ms game=.. render=.. gpu=.." yazar ve cikar.
rem Loglar: Saved\Logs\bench_<etiket>_sc0.log ve _sc1.log (etiket: SOFRA_BENCH_TAG, yoksa "son").
rem Ek argumanlar kosulara aynen gecer: ornegin -SofraNoSkel, -SofraBenchVariants=base,dust0, -SofraBenchProfile.
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
if defined SOFRA_UE set "UE=%SOFRA_UE%"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\Engine" set "UE=D:\UE_5.8"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\UE_5.8\Engine" set "UE=D:\UE_5.8\UE_5.8"
for %%I in ("%~dp0..\Sofra.uproject") do set "PROJ=%%~fI"
set "TAG=%SOFRA_BENCH_TAG%"
if "%TAG%"=="" set "TAG=son"
set "LEVELS=%SOFRA_BENCH_LEVELS%"
if "%LEVELS%"=="" set "LEVELS=0 1"
for %%S in (%LEVELS%) do (
	start "" /belownormal /b /wait "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -game -RenderOffscreen -ResX=1920 -ResY=1200 -ForceRes -windowed -nosound -unattended -nosplash -nopause -stdout -SofraBench -ExecCmds="scalability %%S,r.VSync 0,t.MaxFPS 0" %*
	copy /y "%~dp0..\Saved\Logs\Sofra.log" "%~dp0..\Saved\Logs\bench_%TAG%_sc%%S.log" >nul
)
echo EXIT %ERRORLEVEL%
