# Gercek girdi testi: paketlenmis oyunu GERCEK pencereyle acar ve isletim sistemi duzeyinde
# fare/klavye girdisi gonderir (user32 SendInput). Kanit: oyunun logundaki "GIRDI ..." satirlari.
# Calistirma: powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\real_input_test.ps1
# Bitince oyunu kapatir; zaman asiminda da sureci oldurur.
param(
    [string]$Exe = "",
    [int]$TimeoutSec = 300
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
    // Arka plandaki betik SetForegroundWindow ile pencereyi one alamaz (Windows on plan kilidi).
    // Kullanicinin yaptigi gibi pencerenin BASLIK CUBUGUNA gercek tik atilir (istemci alanina degil,
    // oyun bu tiki gormez). Tik noktasinda en ustte oyun yoksa tik atilmaz.
    public static bool ClickTitle(IntPtr h) {
        RECT r; GetWindowRect(h, out r);
        int x = r.Left + 160, y = r.Top + 14;
        if (!PointHits(h, x, y)) { return false; }
        SetCursorPos(x, y); System.Threading.Thread.Sleep(120);
        Mouse(0x0002, 0, 0); System.Threading.Thread.Sleep(60); Mouse(0x0004, 0, 0);
        System.Threading.Thread.Sleep(400);
        return GetForegroundWindow() == h;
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
# Ad 'Move' OLAMAZ: PowerShell'de takma ad (Move-Item) fonksiyondan once gelir.
function MouseMove([int]$dx, [int]$dy) {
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
# Acilis karti ile baslar (-SofraService yok): ilk tik karti gecmeli.
$proc = Start-Process -FilePath $Exe -ArgumentList "-windowed -ResX=1280 -ResY=720 -WinX=80 -WinY=60 -nosound -SofraInputLog -FORCELOGFLUSH" -PassThru
function Last-Yaw {
    $l = Read-Log | Where-Object { $_ -match 'GIRDI bakis: yaw' } | Select-Object -Last 1
    if ($l -match 'yaw (-?[0-9.]+) pitch (-?[0-9.]+)') { return [double]$Matches[1] }
    return [double]::NaN
}
# 200 sayimlik yatay fare hareketinin kac derece cevirdigi (gidip geri doner).
function Measure-Yaw {
    Start-Sleep -Milliseconds 700; $a = Last-Yaw
    for ($i = 0; $i -lt 10; $i++) { MouseMove 20 0; Start-Sleep -Milliseconds 40 }
    Start-Sleep -Milliseconds 800; $b = Last-Yaw
    for ($i = 0; $i -lt 10; $i++) { MouseMove -20 0; Start-Sleep -Milliseconds 40 }
    Start-Sleep -Milliseconds 300
    return ($b - $a)
}
function Aim-Food([string]$id) {
    for ($i = 0; $i -lt 70; $i++) {
        $last = Read-Log | Where-Object { $_ -match 'GIRDI odak:' } | Select-Object -Last 1
        if ($last -match ('GIRDI odak: ' + $id)) { return $true }
        MouseMove 0 6; Start-Sleep -Milliseconds 110
    }
    return $false
}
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
    Start-Sleep -Milliseconds 1100

    # 2) Pencere arkadayken (arka plandan baslatildi) istemci alaninin ortasina GERCEK ilk tik:
    #    pencereyi one almali VE acilis kartini gecmeli (odak icin yutulmamali).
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
        $wasFront = Game-Front
        $pressBefore = Count-Log 'GIRDI sol tus basildi'
        # Bu tik bilerek Game-Front denetimsiz: pencere arkadayken tiklamak olculen sey. PointHits yukarida dogrulandi.
        [void][SofraInput]::Mouse($LDOWN, 0, 0); Start-Sleep -Milliseconds 80; [void][SofraInput]::Mouse($LUP, 0, 0)
        Start-Sleep -Milliseconds 700
        Fg "ilk tik sonrasi"
        Note "ilk tik pencereyi one aldi" ((-not $wasFront) -and (Game-Front)) ("tik oncesi onde=" + $wasFront)
        Note "ilk tik oyuna ulasti: acilis karti gecildi" ((Count-Log 'Acilis karti tusla gecildi') -ge 1) ("sol tus logu=" + ((Count-Log 'GIRDI sol tus basildi') - $pressBefore))
        if (-not (Game-Front)) { [void][SofraInput]::ClickTitle($hwnd) }
    }
    Start-Sleep -Milliseconds 500
    Note "fare yakalandi" ((Count-Log 'GIRDI pencere: odak=1 fare yakalandi=1') -ge 1)

    # 3) Goreli fare hareketiyle bakisi tabaga indir (odak ekmege gelene kadar), sonra hassasiyet olc.
    if (Game-Front) {
        $found = Aim-Food 'Bread'
        $lastFocus = Read-Log | Where-Object { $_ -match 'GIRDI odak:|GIRDI bakis:' } | Select-Object -Last 1
        Note "fare hareketi bakisi tabaga indirdi, odak ekmekte" $found ("" + $lastFocus)
        $yaw1 = Measure-Yaw
        Note "fare hassasiyeti makul (200 sayim = 10-40 derece)" (($yaw1 -ge 10) -and ($yaw1 -le 40)) ("200 sayim = " + $yaw1 + " derece")
        # Misafire donme: saga ~45 derece (450 sayim) don, geri gel.
        for ($i = 0; $i -lt 15; $i++) { MouseMove 30 -4; Start-Sleep -Milliseconds 40 }
        Start-Sleep -Milliseconds 800; $turned = Last-Yaw
        for ($i = 0; $i -lt 15; $i++) { MouseMove -30 4; Start-Sleep -Milliseconds 40 }
        Note "misafire donme (saga ~45 derece)" ($turned -ge 30) ("yaw=" + $turned)
        [void](Aim-Food 'Bread')
    } else { Skip "fare hareketi bakisi tabaga indirdi, odak ekmekte" "oyun onde degil, girdi gonderilmedi" }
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

    # 5b) Duraklatma menusu: ESC acar, oyun durur, fare kamerayi cevirmez; S + D fare hizini artirir,
    #     W + Enter DEVAM; hiz gercek bakisa yansimali. Sonunda hiz eski haline getirilir (A).
    if (Game-Front) {
        Tap 0x1B
        Note "ESC menuyu acti" (Wait-Log 'Duraklat: acildi' 3)
        Start-Sleep -Milliseconds 700
        $lookBefore = Count-Log 'GIRDI bakis:'
        for ($i = 0; $i -lt 10; $i++) { MouseMove 25 0; Start-Sleep -Milliseconds 40 }
        Start-Sleep -Milliseconds 800
        Note "duraklatilmisken fare kamerayi cevirmedi" ((Count-Log 'GIRDI bakis:') -eq $lookBefore) ("yeni bakis satiri=" + ((Count-Log 'GIRDI bakis:') - $lookBefore))
        $speedBefore = Count-Log 'Ayar: fare hizi='
        Tap 0x53; Start-Sleep -Milliseconds 200
        for ($i = 0; $i -lt 5; $i++) { Tap 0x44; Start-Sleep -Milliseconds 150 }
        $sp = Read-Log | Where-Object { $_ -match 'Ayar: fare hizi=' } | Select-Object -Last 1
        Note "S + D ile FARE HIZI degisti" ((Count-Log 'Ayar: fare hizi=') -ge ($speedBefore + 5)) ("" + $sp)
        Tap 0x57; Start-Sleep -Milliseconds 200; Tap 0x0D
        Note "W + Enter: DEVAM" (Wait-Log 'Duraklat: kapandi' 3)
        $yaw2 = Measure-Yaw
        $ratio = 0; if ($yaw1 -gt 0) { $ratio = [math]::Round($yaw2 / $yaw1, 2) }
        # Beklenen oran: yeni hiz / eski hiz (ayar onceki kosudan kalmis olabilir).
        $v = 1.5; if ($sp -match 'fare hizi=([0-9.]+)') { $v = [double]$Matches[1] }
        $expect = [math]::Round($v / ($v - 0.5), 2)
        Note "yeni fare hizi gercek bakisa yansidi" ([math]::Abs($ratio - $expect) -le 0.2) ("200 sayim: once " + $yaw1 + ", sonra " + $yaw2 + " derece, oran " + $ratio + " (beklenen " + $expect + ")")
        # Hizi geri al (ayar kalici).
        Tap 0x1B; Start-Sleep -Milliseconds 400; Tap 0x53; Start-Sleep -Milliseconds 150
        for ($i = 0; $i -lt 5; $i++) { Tap 0x41; Start-Sleep -Milliseconds 150 }
        Tap 0x1B; Start-Sleep -Milliseconds 500
        $sp = Read-Log | Where-Object { $_ -match 'Ayar: fare hizi=' } | Select-Object -Last 1
        Write-Output ("  hiz geri alindi: " + $sp)
    } else { Skip "ESC menuyu acti" "oyun onde degil" }

    # 5c) Corba: klavye 2 ile atla; can + yasli basladiktan sonra SAG tusla (sol el) uzan -> WrongHand.
    if (Game-Front) {
        Tap 0x32
        Note "klavye 2: servise atlandi (corba)" (Wait-Log 'Servise atlandi: corba' 5)
        $elder = Wait-Log 'Yasli basladi \(corba' 40
        Start-Sleep -Milliseconds 600
        [void](Aim-Food '(?!yok)\w')
        Hold $RDOWN $RUP 1800
        Note "corbada sag tus (sol el): WrongHand" (Wait-Log 'IHLAL: WrongHand' 3) ("yasli basladi=" + $elder)
        Start-Sleep -Milliseconds 2500
    } else { Skip "corbada sag tus (sol el): WrongHand" "oyun onde degil" }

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
    # Gercek Alt+Tab: oyun ondeyken gonderilir (sistem pencere degistirir).
    Start-Sleep -Milliseconds 1500
    $closed0 = Count-Log 'Duraklat: kapandi'
    if (Game-Front) {
        [void][SofraInput]::Key(0x12, $false); Start-Sleep -Milliseconds 60
        [void][SofraInput]::Key(0x09, $false); Start-Sleep -Milliseconds 60; [void][SofraInput]::Key(0x09, $true)
        Start-Sleep -Milliseconds 120; [void][SofraInput]::Key(0x12, $true)
    }
    Start-Sleep -Milliseconds 1200
    $lost = ([SofraInput]::GetForegroundWindow() -ne $hwnd)
    Fg "alt-tab sonrasi"
    Note "alt-tab ile odak gitti" $lost
    Note "alt-tab otomatik duraklatti" (Wait-Log 'Duraklat: pencere odagi kaybedildi' 3)
    # Not: piyon duraklatilmisken tiklemedigi icin 'GIRDI pencere' satiri bu arada degismez; yakalamanin
    # kaniti asagida: DEVAM'dan sonra TIKLAMADAN gelen goreli fare hareketi bakisi cevirir.
    # Geri donus: SetForegroundWindow (kilit yoksa), olmazsa baslik cubuguna gercek tik.
    $back = [SofraInput]::Foreground($hwnd)
    if (-not $back) { $back = [SofraInput]::ClickTitle($hwnd) }
    Start-Sleep -Milliseconds 900
    Note "oyun yeniden one geldi (menu acik kaldi)" ((Game-Front) -and ((Count-Log 'Duraklat: kapandi') -eq $closed0)) ("donus=" + $back)
    $capBefore = Count-Log 'GIRDI pencere: odak=1 fare yakalandi=1'
    $closedBefore = Count-Log 'Duraklat: kapandi'
    Tap 0x0D
    Note "geri donunce Enter: DEVAM" (Wait-Log 'Duraklat: kapandi' 3 ($closedBefore + 1))
    Start-Sleep -Milliseconds 600
    $lookBefore = Count-Log 'GIRDI bakis:'
    $pressBefore = Count-Log 'GIRDI sol tus basildi'
    for ($i = 0; $i -lt 15; $i++) { MouseMove 14 -6; Start-Sleep -Milliseconds 60 }
    for ($i = 0; $i -lt 15; $i++) { MouseMove -14 6; Start-Sleep -Milliseconds 60 }
    Start-Sleep -Milliseconds 600
    Note "DEVAM sonrasi fare yeniden yakalandi (tiklamadan bakis dondu)" ((Count-Log 'GIRDI bakis:') -gt $lookBefore)
    Hold $LDOWN $LUP 300
    Start-Sleep -Milliseconds 600
    Note "geri donunce fare tusu calisti" ((Count-Log 'GIRDI sol tus basildi') -gt $pressBefore)

    # 8) BASTAN BASLA: ESC, S x4, Enter -> acilis karti; Bosluk tusu karti gecer.
    $skipBefore = Count-Log 'Acilis karti tusla gecildi'
    Tap 0x1B; Start-Sleep -Milliseconds 400
    for ($i = 0; $i -lt 4; $i++) { Tap 0x53; Start-Sleep -Milliseconds 150 }
    Tap 0x0D
    Note "BASTAN BASLA acilis kartina dondu" (Wait-Log 'Duraklat: bastan baslandi' 3)
    Start-Sleep -Milliseconds 1200
    Tap 0x20
    Note "acilis karti klavyeyle (Bosluk) gecildi" (Wait-Log 'Acilis karti tusla gecildi' 3 ($skipBefore + 1))
    Start-Sleep -Milliseconds 1500

    # 9) CIKIS: ESC, W (0 -> 5), Enter -> surec kendiliginden kapanmali.
    Tap 0x1B; Start-Sleep -Milliseconds 400
    Tap 0x57; Start-Sleep -Milliseconds 200
    Tap 0x0D
    $quitLog = Wait-Log 'Duraklat: cikis' 3
    $gone = $false
    for ($i = 0; $i -lt 40 -and -not $gone; $i++) { Start-Sleep -Milliseconds 250; $gone = (@(Own-Procs).Count -eq 0) }
    Note "CIKIS oyunu kapatti (surec kalmadi)" ($quitLog -and $gone) ("log=" + $quitLog + " surec bitti=" + $gone)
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
Read-Log | Where-Object { $_ -match 'GIRDI|Lokma|Servise atlandi|Can caldi|IHLAL|Servis basladi|Duraklat|Ayar|Acilis|Yasli basladi' } | ForEach-Object { $_ }
Write-Output "---- OZET ----"
$results | ForEach-Object { "{0,-55} {1} {2}" -f $_.Test, $_.Sonuc, $_.Detay }
$bad = @($results | Where-Object { $_.Sonuc -eq "KANITLANAMADI" }).Count
$skipped = @($results | Where-Object { $_.Sonuc -eq "OLCULEMEDI" }).Count
Write-Output ("BASARISIZ: " + $bad + "  OLCULEMEDI: " + $skipped)
# Cikis kodu: basarisiz sayisi; yalniz olculemeyen varsa 100 (gecti sayilmaz).
if ($bad -gt 0) { exit $bad }
if ($skipped -gt 0) { exit 100 }
exit 0
