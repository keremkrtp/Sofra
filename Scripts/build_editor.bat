@echo off
rem Editor modulunu derler (Visual Studio gerekir). DLL repoda oldugu icin ekibin calistirmasina gerek yok.
setlocal
set "UE=C:\Program Files\Epic Games\UE_5.8"
for %%I in ("%~dp0..\Sofra.uproject") do set "PROJ=%%~fI"
start "" /belownormal /b /wait cmd /c ""%UE%\Engine\Build\BatchFiles\Build.bat" SofraEditor Win64 Development -Project="%PROJ%" -WaitMutex"
set RC=%ERRORLEVEL%
echo EXIT %RC%
exit /b %RC%
