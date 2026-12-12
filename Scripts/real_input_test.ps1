# Gercek girdi testi: paketlenmis oyunu GERCEK pencereyle acar ve isletim sistemi duzeyinde
# fare/klavye girdisi gonderir (user32 SendInput). Kanit: oyunun logundaki "GIRDI ..." satirlari.
# Calistirma: powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\real_input_test.ps1
# Bitince oyunu kapatir; zaman asiminda da sureci oldurur.
param(
    [string]$Exe = "",
    [int]$TimeoutSec = 150
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root "Packaged\Windows\Sofra.exe" }
$log = Join-Path (Split-Path -Parent $Exe) "Sofra\Saved\Logs\Sofra.log"

Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class SofraInput {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [StructLayout(LayoutKind.Sequential)] public struct MOUSEINPUT { public int dx, dy; public uint mouseData, dwFlags, time; public IntPtr dwExtraInfo; }
    [StructLayout(LayoutKind.Sequential)] public struct KEYBDINPUT { public ushort wVk, wScan; public uint dwFlags, time; public IntPtr dwExtraInfo; }
    [StructLayout(LayoutKind.Explicit)] public struct INPUT {
        [FieldOffset(0)] public uint type;
        [FieldOffset(8)] public MOUSEINPUT mi;
        [FieldOffset(8)] public KEYBDINPUT ki;
    }
    [DllImport("user32.dll", SetLastError = true)] public static extern uint SendInput(uint n, INPUT[] inputs, int size);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern IntPtr GetShellWindow();
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(POINT p);
    [DllImport("user32.dll")] public static extern IntPtr GetAncestor(IntPtr h, uint flags);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int max);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, System.Text.StringBuilder s, int max);
    public static string Describe(IntPtr h) {
        System.Text.StringBuilder c = new System.Text.StringBuilder(256), t = new System.Text.StringBuilder(256);
        GetClassName(h, c, 256); GetWindowText(h, t, 256);
        uint pid; GetWindowThreadProcessId(h, out pid); RECT r; GetWindowRect(h, out r);
        return "hwnd=" + h + " sinif=" + c + " baslik='" + t + "' pid=" + pid + " dikdortgen=" + r.Left + "," + r.Top + "-" + r.Right + "," + r.Bottom;
    }
    public static string AtPoint(int x, int y) {
        POINT p; p.X = x; p.Y = y; IntPtr h = WindowFromPoint(p);
        return Describe(h) + " | kok: " + Describe(GetAncestor(h, 2));
    }
    [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint mapType);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool attach);
    [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);

    static uint Send(INPUT i) { return SendInput(1, new INPUT[] { i }, Marshal.SizeOf(typeof(INPUT))); }
    public static uint Mouse(uint flags, int dx, int dy) {
        INPUT i = new INPUT(); i.type = 0; i.mi.dx = dx; i.mi.dy = dy; i.mi.dwFlags = flags; return Send(i);
    }
    public static uint Key(ushort vk, bool up) {
        INPUT i = new INPUT(); i.type = 1; i.ki.wVk = vk; i.ki.wScan = (ushort)MapVirtualKey(vk, 0);
        i.ki.dwFlags = up ? 2u : 0u; return Send(i);
    }
    // On plana alma: yalniz sade yol. Baska sureclerin giris kuyruguna baglanilmaz (AttachThreadInput yok):
    // masaustunde kullaniciyi bekleyen bir sistem penceresi varsa onun odagina karisilmasin.
    public static bool Foreground(IntPtr h) {
        if (GetForegroundWindow() == h) { return true; }
        ShowWindow(h, 9);
        return SetForegroundWindow(h) && GetForegroundWindow() == h;
    }
    // Verilen ekran noktasinda en ustteki pencerenin koku bu pencere mi (tik gercekten oyuna mi gidecek).
    public static bool PointHits(IntPtr h, int x, int y) {
        POINT p; p.X = x; p.Y = y; return GetAncestor(WindowFromPoint(p), 2) == h;
    }
}
"@

$MOVE = 0x0001; $LDOWN = 0x0002; $LUP = 0x0004; $RDOWN = 0x0008; $RUP = 0x0010
$deadline = (Get-Date).AddSeconds($TimeoutSec)
$results = New-Object System.Collections.ArrayList

function Read-Log {
    if (-not (Test-Path $log)) { return @() }
    try {
        $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
        $sr = New-Object System.IO.StreamReader($fs)
        $text = $sr.ReadToEnd(); $sr.Close(); $fs.Close()
        return ($text -split "`r?`n") | Where-Object { $_ -match 'LogSofra' }
    } catch { return @() }
}
function Count-Log([string]$pattern) { return @(Read-Log | Where-Object { $_ -match $pattern }).Count }
function Wait-Log([string]$pattern, [int]$sec, [int]$atLeast = 1) {
    $until = (Get-Date).AddSeconds($sec)
    while ((Get-Date) -lt $until -and (Get-Date) -lt $deadline) {
        if ((Count-Log $pattern) -ge $atLeast) { return $true }
        Start-Sleep -Milliseconds 150
    }
    return $false
}
function Note([string]$name, [bool]$ok, [string]$detail = "") {
    [void]$results.Add([pscustomobject]@{ Test = $name; Sonuc = $(if ($ok) { "KANITLANDI" } else { "KANITLANAMADI" }); Detay = $detail })
    Write-Output ("{0}: {1} {2}" -f $name, $(if ($ok) { "KANITLANDI" } else { "KANITLANAMADI" }), $detail)
}
function Fg([string]$where) {
    # Teshis: o an on plandaki pencere oyun mu, degilse hangi surec.
    $h = [SofraInput]::GetForegroundWindow()
    $procId = 0; [void][SofraInput]::GetWindowThreadProcessId($h, [ref]$procId)
    $name = ""; try { $name = (Get-Process -Id $procId -ErrorAction Stop).ProcessName } catch {}
    $pos = New-Object SofraInput+POINT; [void][SofraInput]::GetCursorPos([ref]$pos)
    Write-Output ("  [onplan] {0}: oyun={1} surec={2} imlec={3},{4}" -f $where, ($h -eq $script:hwnd), $name, $pos.X, $pos.Y)
}
function Skip([string]$name, [string]$why) {
    [void]$results.Add([pscustomobject]@{ Test = $name; Sonuc = "OLCULEMEDI"; Detay = $why })
    Write-Output ("{0}: OLCULEMEDI {1}" -f $name, $why)
}
# GUVENLIK: girdi yalniz oyun penceresi ondeyken gonderilir. Degilse hicbir tus/tik gonderilmez
# (masaustunde baska bir pencere, or. bir kimlik dogrulama istemi, bu girdiyi alabilir).
function Game-Front { return ([SofraInput]::GetForegroundWindow() -eq $script:hwnd) }
function Hold([int]$down, [int]$up, [int]$ms) {
    if (-not (Game-Front)) { Write-Output "  [atlandi] oyun onde degil: fare tusu gonderilmedi"; return }
    [void][SofraInput]::Mouse($down, 0, 0); Start-Sleep -Milliseconds $ms; [void][SofraInput]::Mouse($up, 0, 0)
}
function Tap([int]$vk) {
    if (-not (Game-Front)) { Write-Output "  [atlandi] oyun onde degil: klavye tusu gonderilmedi"; return }
    [void][SofraInput]::Key($vk, $false); Start-Sleep -Milliseconds 90; [void][SofraInput]::Key($vk, $true)
}
function Move([int]$dx, [int]$dy) {
    if (-not (Game-Front)) { return }
    [void][SofraInput]::Mouse($MOVE, $dx, $dy)
}
# Yalniz BU paketin surecleri (yol ile). Ada gore toplu oldurme yok: ayni makinede baska bir klonun
# (Sofra_modeller) kosulari da "Sofra" adini tasiyabilir, onlara dokunulmaz.
$pkgDir = (Split-Path -Parent $Exe).TrimEnd('\') + '\'
function Own-Procs {
    return @(Get-Process -ErrorAction SilentlyContinue | Where-Object {
        $p = $null; try { $p = $_.Path } catch {}
        $p -and $p.StartsWith($pkgDir, [System.StringComparison]::OrdinalIgnoreCase)
    })
}
function Stop-Own { Own-Procs | ForEach-Object { try { Stop-Process -Id $_.Id -Force -ErrorAction Stop } catch {} } }

Stop-Own
if (Test-Path $log) { Remove-Item $log -Force -ErrorAction SilentlyContinue }
$proc = Start-Process -FilePath $Exe -ArgumentList "-windowed -ResX=1280 -ResY=720 -WinX=80 -WinY=60 -nosound -SofraService=1 -SofraInputLog -FORCELOGFLUSH" -PassThru
try {
    # 1) Pencere ve ilk servis.
    $hwnd = [IntPtr]::Zero
    while ((Get-Date) -lt $deadline -and $hwnd -eq [IntPtr]::Zero) {
        Start-Sleep -Milliseconds 300
        $p = Own-Procs | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
        if ($p) { $hwnd = $p.MainWindowHandle }
    }
    if ($hwnd -eq [IntPtr]::Zero) { throw "Oyun penceresi bulunamadi." }
    if (-not (Wait-Log 'Servis basladi: ekmek' 60)) { throw "Ekmek servisi baslamadi (log yok)." }
    Start-Sleep -Milliseconds 1200

    # 2) One al, ortaya bir kez tikla (odak / fare yakalama).
    $fg = [SofraInput]::Foreground($hwnd)
    Start-Sleep -Milliseconds 400
    $isFg = ([SofraInput]::GetForegroundWindow() -eq $hwnd)
    Note "pencere one alindi" $isFg ("SetForegroundWindow=" + $fg)
    $rc = New-Object SofraInput+RECT; [void][SofraInput]::GetClientRect($hwnd, [ref]$rc)
    $pt = New-Object SofraInput+POINT; $pt.X = [int]($rc.Right / 2); $pt.Y = [int]($rc.Bottom / 2)
    [void][SofraInput]::ClientToScreen($hwnd, [ref]$pt)
    Write-Output ("  istemci alani {0}x{1}, orta (ekran) {2},{3}" -f $rc.Right, $rc.Bottom, $pt.X, $pt.Y)
    Write-Output ("  oyun penceresi: " + [SofraInput]::Describe($hwnd))
    # Tik atilacak noktada en ustte oyun mu var? Baska bir pencere (or. bir sistem isteminin ekrani karartan
    # katmani) varsa TIK ATILMAZ: o pencere bu betigin isi degil, kapatilmaz/asilmaz; fare tusu olcumleri atlanir.
    $clickOk = [SofraInput]::PointHits($hwnd, $pt.X, $pt.Y)
    $why = ""
    if (-not $clickOk) {
        $why = "tik noktasinda oyun yerine baska pencere var: " + [SofraInput]::AtPoint($pt.X, $pt.Y)
        Write-Output ("  ENGEL: " + $why)
        Skip "ilk tik oyuna ulasti (odak icin yutulmadi)" "engel: ekrani kaplayan baska pencere"
    } else {
        [void][SofraInput]::SetCursorPos($pt.X, $pt.Y)
        Start-Sleep -Milliseconds 200
        Fg "tik oncesi"
        $pressBefore = Count-Log 'GIRDI sol tus basildi'
        Hold $LDOWN $LUP 80
        Start-Sleep -Milliseconds 500
        Fg "ilk tik sonrasi"
        Note "ilk tik oyuna ulasti (odak icin yutulmadi)" ((Count-Log 'GIRDI sol tus basildi') -gt $pressBefore)
    }
    Note "fare yakalandi" ((Count-Log 'GIRDI pencere: odak=1 fare yakalandi=1') -ge 1)

    # 3) Goreli fare hareketiyle bakisi tabaga indir (odak ekmege gelene kadar).
    $found = $false
    if (Game-Front) {
        for ($i = 0; $i -lt 60 -and -not $found; $i++) {
            Move 0 12
            Start-Sleep -Milliseconds 120
            $last = Read-Log | Where-Object { $_ -match 'GIRDI odak:' } | Select-Object -Last 1
            if ($last -match 'GIRDI odak: Bread') { $found = $true }
        }
        $lastFocus = Read-Log | Where-Object { $_ -match 'GIRDI odak:|GIRDI bakis:' } | Select-Object -Last 1
        Note "fare hareketi bakisi cevirdi, odak ekmekte" $found ("" + $lastFocus)
    } else { Skip "fare hareketi bakisi cevirdi, odak ekmekte" "oyun onde degil, girdi gonderilmedi" }
    Fg "fare hareketi sonrasi"

    if ($clickOk) {
        # 4) Can calsin, sonra SOL tusu ~1,6 sn basili tut-birak (3 kez).
        $bell = Wait-Log 'Can caldi \(ekmek' 30
        Start-Sleep -Milliseconds 800
        for ($i = 0; $i -lt 3; $i++) { Hold $LDOWN $LUP 1600; Start-Sleep -Milliseconds 600 }
        $bitesRight = Count-Log 'Lokma yendi \(sag el\)'
        Note "sol tus basili tutma: lokma yendi (sag el)" ($bitesRight -ge 2) ("can=" + $bell + ", lokma=" + $bitesRight)

        # 5) SAG tusu ~1,6 sn basili tut: sol el oynamali.
        Hold $RDOWN $RUP 1600
        Start-Sleep -Milliseconds 600
        Fg "tus tutmalari sonrasi"
        $rightPress = Count-Log 'GIRDI sag tus basildi'
        $leftHand = (Count-Log 'GIRDI lokma basladi \(sol el') + (Count-Log 'Lokma yendi \(sol el\)')
        Note "sag tus sol eli oynatti" (($rightPress -ge 1) -and ($leftHand -ge 1)) ("sag tus=" + $rightPress + ", sol el olayi=" + $leftHand)
    } else {
        Skip "sol tus basili tutma: lokma yendi (sag el)" "engel: ekrani kaplayan baska pencere, tik atilmadi"
        Skip "sag tus sol eli oynatti" "engel: ekrani kaplayan baska pencere, tik atilmadi"
    }

    # 6) Klavye: ust sira 3, sonra numpad 4. Tus yalniz oyun ondeyken gonderilir.
    if (Game-Front) {
        Tap 0x33
        Note "klavye 3: servise atlandi (maskeli)" (Wait-Log 'Servise atlandi: maskeli' 5)
    } else { Skip "klavye 3: servise atlandi (maskeli)" "oyun onde degil, tus gonderilmedi" }
    Start-Sleep -Milliseconds 2500
    if (Game-Front) {
        Tap 0x64
        Note "numpad 4: servise atlandi (tuz)" (Wait-Log 'Servise atlandi: tuz' 5)
    } else { Skip "numpad 4: servise atlandi (tuz)" "oyun onde degil, tus gonderilmedi" }
    if (-not $clickOk) { throw ("Fare tusu ve odak kaybi olcumleri atlandi. " + $why) }

    # 7) Odak kaybi ve donus (alt-tab benzeri): baska pencere one, sonra oyun yeniden one; TIKLAMADAN girdi gelmeli.
    Start-Sleep -Milliseconds 1500
    [void][SofraInput]::Foreground([SofraInput]::GetShellWindow())
    Start-Sleep -Milliseconds 1200
    $lost = ([SofraInput]::GetForegroundWindow() -ne $hwnd)
    $jumpsBefore = Count-Log 'Servise atlandi'
    Tap 0x32
    Start-Sleep -Milliseconds 800
    $leak = (Count-Log 'Servise atlandi') -gt $jumpsBefore
    Note "odak yokken tus oyuna gitmedi" ($lost -and -not $leak) ("odak kaybi=" + $lost)
    [void][SofraInput]::Foreground($hwnd)
    Start-Sleep -Milliseconds 900
    Tap 0x32
    $j3 = Wait-Log 'Servise atlandi: corba' 5
    Note "odak donunce klavye (2) tiklamadan calisti" $j3
    $focusBefore = Count-Log 'GIRDI odak:'
    $pressBefore = Count-Log 'GIRDI sol tus basildi'
    for ($i = 0; $i -lt 25; $i++) { Move 14 -6; Start-Sleep -Milliseconds 60 }
    for ($i = 0; $i -lt 25; $i++) { Move -14 6; Start-Sleep -Milliseconds 60 }
    Hold $LDOWN $LUP 300
    Start-Sleep -Milliseconds 600
    Note "odak donunce fare bakisi tiklamadan calisti" ((Count-Log 'GIRDI odak:') -gt $focusBefore)
    Note "odak donunce fare tusu calisti" ((Count-Log 'GIRDI sol tus basildi') -gt $pressBefore)
}
catch {
    Write-Output ("HATA: " + $_.Exception.Message)
}
finally {
    # Oyun mutlaka kapanir.
    Stop-Own
    Start-Sleep -Milliseconds 800
    $left = @(Own-Procs).Count
    Write-Output ("Kalan Sofra sureci (bu paket): " + $left)
}

Write-Output "---- LOG KANITI ----"
Read-Log | Where-Object { $_ -match 'GIRDI|Lokma|Servise atlandi|Can caldi|IHLAL|Servis basladi' } | ForEach-Object { $_ }
Write-Output "---- OZET ----"
$results | ForEach-Object { "{0,-55} {1} {2}" -f $_.Test, $_.Sonuc, $_.Detay }
$bad = @($results | Where-Object { $_.Sonuc -eq "KANITLANAMADI" }).Count
$skipped = @($results | Where-Object { $_.Sonuc -eq "OLCULEMEDI" }).Count
Write-Output ("BASARISIZ: " + $bad + "  OLCULEMEDI: " + $skipped)
# Cikis kodu: basarisiz sayisi; yalniz olculemeyen varsa 100 (gecti sayilmaz).
if ($bad -gt 0) { exit $bad }
if ($skipped -gt 0) { exit 100 }
exit 0
