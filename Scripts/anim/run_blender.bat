@echo off
setlocal
set "BLENDER=C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"
start "" /belownormal /b /wait "%BLENDER%" -b --python %*
echo EXIT %ERRORLEVEL%
exit /b %ERRORLEVEL%
