@echo off
rem Sahne ve isik: derle, yeni modelleri (Mumluk, Sandik, Raf, eller, kollar) ve oda dokularini iceri al, kontrol goruntulerini cek.
rem Editor kapali olmali. Kayitlar: Saved\sahne_*.log, goruntuler: Saved\Shots\m*.png
setlocal
cd /d "%~dp0.."
if not exist Saved mkdir Saved
set "UE=C:\Program Files\Epic Games\UE_5.8"
if defined SOFRA_UE set "UE=%SOFRA_UE%"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\Engine" set "UE=D:\UE_5.8"
if not exist "%UE%\Engine" if exist "D:\UE_5.8\UE_5.8\Engine" set "UE=D:\UE_5.8\UE_5.8"
echo [1/3] Derleniyor (birkac dakika)...
call "%~dp0build_editor.bat" > Saved\sahne_1_derleme.log 2>&1
if errorlevel 1 (
  echo DERLEME HATASI: Saved\sahne_1_derleme.log
  pause
  exit /b 1
)
echo [2/3] Modeller ve oda dokulari iceri aliniyor...
python "%~dp0make_model_textures.py" > Saved\sahne_2_doku.log 2>&1
set SOFRA_ONLY=Mumluk,Sandik,Raf,El_Sag,El_Sol,Kol_Koyu,Kol_Kirmizi,Room
"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Sofra.uproject" -run=pythonscript -script="%~dp0import_models.py" -unattended -nosplash -nullrhi -nopause -stdout > Saved\sahne_2_import.log 2>&1
set SOFRA_ONLY=
echo [3/3] Kontrol goruntuleri cekiliyor...
call "%~dp0run_model_shots.bat" > Saved\sahne_3_goruntu.log 2>&1
echo BITTI. Claude'a "bitti" yaz.
pause
