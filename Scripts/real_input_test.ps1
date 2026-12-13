# Gercek girdi testi: paketlenmis oyunu GERCEK pencereyle acar ve isletim sistemi duzeyinde
# fare/klavye girdisi gonderir (user32 SendInput). Kanit: oyunun logundaki "GIRDI ..." satirlari.
# Calistirma: powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\real_input_test.ps1
# Bitince oyunu kapatir; zaman asiminda da sureci oldurur.
param(
    [string]$Exe = "",
    [int]$TimeoutSec = 480,
    # -Title: oyun acilis ekraniyla acilir; once gercek fareyle BASLA'ya tiklanir.
    [switch]$Title,
    # -IntroWatch: BASLA sonrasi acilis sahnesine hic dokunulmaz (yalniz ortada ESC ile duraklat/devam);
    #  sahne kendiliginden bitmeli. Yoksa sahne 2. saniyede gercek tikla atlanir.
    [switch]$IntroWatch,
    # -ExtraArgs: oyuna ek arguman (or. '-ExecCmds="scalability 0"'); scalability verilirse menudeki Grafik secimi
    #  geri alinmaz ve komut satiri degerinin onu sonradan EZMEDIGI dogrulanir.
    [string]$ExtraArgs = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root "Packaged\Windows\Sofra.exe" }
$log = Join-Path (Split-Path -Parent $Exe) "Sofra\Saved\Logs\Sofra.log"
$sav = Join-Path (Split-Path -Parent $Exe) "Sofra\Saved\SaveGames\SofraSettings.sav"
$savHad = Test-Path $sav
$savBak = $null
if ($savHad) { $savBak = "$sav.testbak"; Copy-Item $sav $savBak -Force }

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
    [StructLayout(LayoutKind.Sequential)] public struct CURSORINFO { public int cbSize; public int flags; public IntPtr hCursor; public POINT pt; }
    [DllImport("user32.dll")] public static extern bool GetCursorInfo(ref CURSORINFO ci);
    // Isletim sistemi imleci gercekten ciziyor mu (gizli ya da bos imlec = false).
    public static bool CursorVisible() {
        CURSORINFO c = new CURSORINFO(); c.cbSize = Marshal.SizeOf(typeof(CURSORINFO));
        if (!GetCursorInfo(ref c)) { return true; }
        return (c.flags & 1) != 0 && c.hCursor != IntPtr.Zero;
    }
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
        return ($text -split "`r?`n") | Where-Object { $_ -match 'LogSofra|LogTemp: GIRDI' }
    } catch { return @() }
}
# Duraklatma menusunde secimi DEVAM'a getirir: imlec gercekten DEVAM satirina tasinir (menu fareyle secer).
function Menu-Home {
    $r = Read-Log | Where-Object { $_ -match 'GIRDI menu satirlari \(DEVAM' } | Select-Object -Last 1
    if ($r -match 'ekran ([0-9]+)x([0-9]+)\): \[([0-9]+) ([0-9]+)\]') {
        $rc = New-Object SofraInput+RECT; [void][SofraInput]::GetClientRect($hwnd, [ref]$rc)
        $p = New-Object SofraInput+POINT; $p.X = [int]([double]$Matches[3] * $rc.Right / [double]$Matches[1]); $p.Y = [int]([double]$Matches[4] * $rc.Bottom / [double]$Matches[2])
        [void][SofraInput]::ClientToScreen($hwnd, [ref]$p)
        [void][SofraInput]::SetCursorPos($p.X, $p.Y - 3); Start-Sleep -Milliseconds 120
        MouseMove 0 3; Start-Sleep -Milliseconds 200
    }
}
# 'Menu duzeni: <ekran> WxH ad=x,y,w,h ...' satirindan ogenin ekran noktasi (fx, fy: oge icinde oran).
function Menu-Pt([string]$screen, [string]$name, [double]$fx = 0.5, [double]$fy = 0.5) {
    $l = Read-Log | Where-Object { $_ -match ('Menu duzeni: ' + $screen + ' ') } | Select-Object -Last 1
    if (-not $l -or $l -notmatch ' ([0-9]+)x([0-9]+) ') { return $null }
    $cw = [double]$Matches[1]; $ch = [double]$Matches[2]
    if ($l -notmatch (' ' + $name + '=([0-9-]+),([0-9-]+),([0-9]+),([0-9]+)')) { return $null }
    $x = [double]$Matches[1] + [double]$Matches[3] * $fx; $y = [double]$Matches[2] + [double]$Matches[4] * $fy
    $rc = New-Object SofraInput+RECT; [void][SofraInput]::GetClientRect($hwnd, [ref]$rc)
    $p = New-Object SofraInput+POINT; $p.X = [int]($x * $rc.Right / $cw); $p.Y = [int]($y * $rc.Bottom / $ch)
    [void][SofraInput]::ClientToScreen($hwnd, [ref]$p)
    return $p
}
# Imlec ogenin ustune gelir (son adim gercek goreli hareket), sol tik.
function Click-Pt($p) {
    if (-not $p -or -not (Game-Front)) { return $false }
    [void][SofraInput]::SetCursorPos($p.X, $p.Y - 3); Start-Sleep -Milliseconds 120
    MouseMove 0 3; Start-Sleep -Milliseconds 200
    [void][SofraInput]::Mouse($LDOWN, 0, 0); Start-Sleep -Milliseconds 90; [void][SofraInput]::Mouse($LUP, 0, 0)
    Start-Sleep -Milliseconds 250
    return $true
}
# Menu acilinca yerlesim satiri yeniden loglanir; yenisini bekle.
function Wait-Layout([string]$screen, [int]$before) { return (Wait-Log ('Menu duzeni: ' + $screen + ' ') 4 ($before + 1)) }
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
$proc = Start-Process -FilePath $Exe -ArgumentList "-windowed -ResX=1280 -ResY=720 -WinX=80 -WinY=60 -nosound -SofraInputLog -FORCELOGFLUSH$(if ($Title) { ' -SofraTitle' }) $ExtraArgs" -PassThru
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
# Goz temasi: 'GIRDI goz: yon <sag|sol|ust|alt> yuz (y, p) bakis (y, p)' satirindan yuzu okur ve
# GERCEK fare hareketiyle uzaga bakar: yanda yana, ustte ASAGI, altta YUKARI (dikey gecis).
# Baskin: ilgili satirlarin SONUNCUSU haberci/egilme ise (Maskeli cikmadi, servis degismedi).
# Sayac karsilastirmasi yanlisti: servise tusla atlaninca 'Maskeli cikti' hic gelmiyor.
function Raid-Active {
    $last = Read-Log | Where-Object { $_ -match 'Baskin habercisi|Misafirler basini egdi|Maskeli cikti|Servise atlandi|Servis basladi|YANDIN' } | Select-Object -Last 1
    return ($last -match 'Baskin habercisi|Misafirler basini egdi')
}
# Bakisi asagi indir (pitch <= -30); baskin boyunca orada tut.
function Look-Down([int]$sec) {
    $cpd = 10.0; if ($script:yaw1 -gt 2) { $cpd = 200.0 / $script:yaw1 }
    $t0 = Get-Date
    do {
        $b = Read-Log | Where-Object { $_ -match 'GIRDI bakis: yaw (-?[0-9.]+) pitch (-?[0-9.]+)' } | Select-Object -Last 1
        if ($b -match 'GIRDI bakis: yaw (-?[0-9.]+) pitch (-?[0-9.]+)') {
            $pp = [double]$Matches[2]
            if ($pp -gt -30) { MouseMove 0 ([int]([math]::Min(150, (38 + $pp) * $cpd))) }
        }
        Start-Sleep -Milliseconds 120
    } while ($sec -gt 0 -and ((Get-Date) - $t0).TotalSeconds -lt $sec -and (Raid-Active) -and (Game-Front))
}

# Bakisi verilen pitch'e getir (fare y: arti = asagi).
function Look-Pitch([double]$target) {
    $cpd = 10.0; if ($script:yaw1 -gt 2) { $cpd = 200.0 / $script:yaw1 }
    # Yari kazanc: fare hizi ayari degisince tam kazanc salinim yapiyordu (+1 / -26 / +4 / -32).
    for ($k = 0; $k -lt 24; $k++) {
        $b = Read-Log | Where-Object { $_ -match 'GIRDI bakis: yaw (-?[0-9.]+) pitch (-?[0-9.]+)' } | Select-Object -Last 1
        if ($b -match 'GIRDI bakis: yaw (-?[0-9.]+) pitch (-?[0-9.]+)') {
            $d = [double]$Matches[2] - $target
            if ([math]::Abs($d) -lt 3) { return }
            MouseMove 0 ([int][math]::Max(-150, [math]::Min(150, 0.45 * $d * $cpd)))
        }
        Start-Sleep -Milliseconds 180
    }
}

function Eye-Dodge([int]$sec) {
    $cpd = 10.0; if ($script:yaw1 -gt 2) { $cpd = 200.0 / $script:yaw1 }
    $t0 = Get-Date; $done = $false; $moves = 0; $dirs = @{}
    $endBefore = Count-Log 'Goz temasi bitti'
    while (-not $done -and ((Get-Date) - $t0).TotalSeconds -lt $sec -and (Game-Front)) {
        $l = Read-Log | Where-Object { $_ -match 'GIRDI goz:' } | Select-Object -Last 1
        if ($l -match 'yon (\w+) yuz \((-?[0-9.]+), (-?[0-9.]+)\) bakis \((-?[0-9.]+), (-?[0-9.]+)\)') {
            $dir = $Matches[1]; $fy = [double]$Matches[2]; $fp = [double]$Matches[3]; $ly = [double]$Matches[4]; $lp = [double]$Matches[5]
            $rel = $fy - $ly; $relp = $fp - $lp
            $dx = 0; $dy = 0
            if ($dir -eq 'ust' -or $dir -eq 'alt') {
                if ([math]::Abs($rel) -lt 38 -and (($dir -eq 'ust' -and $relp -lt 25) -or ($dir -eq 'alt' -and $relp -gt -25))) {
                    # Ekranda fare asagi = bakis asagi. Ustten gelen yuzden asagi, alttan gelenden yukari; biraz da yana.
                    $dy = $(if ($dir -eq 'ust') { 30 } else { -30 })
                    $dx = $(if ($rel -ge 0) { -14 } else { 14 })
                }
            } elseif ([math]::Abs($rel) -lt 34) {
                $away = $(if ($rel -ge 0) { -1 } else { 1 })
                $dx = $(if ($away * $ly -gt 88) { ($fy - $away * 60) - $ly } else { $away * 30 })
            }
            if ($dx -ne 0 -or $dy -ne 0) {
                $dirs[$dir] = 1
                $cx = [int]($dx * $cpd); $cy = [int]($dy * $cpd)
                $steps = [math]::Max(1, [math]::Ceiling([math]::Max([math]::Abs($cx), [math]::Abs($cy)) / 60))
                for ($k = 0; $k -lt $steps; $k++) { MouseMove ([int]($cx / $steps)) ([int]($cy / $steps)); Start-Sleep -Milliseconds 12 }
                $moves++
            }
        }
        Start-Sleep -Milliseconds 60
        $done = (Count-Log 'Goz temasi bitti') -gt $endBefore
    }
    return @{ Done = $done; Moves = $moves; Dirs = (($dirs.Keys | Sort-Object) -join '+') }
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

    if ($Title) {
        # 0) ACILIS EKRANI: gercek fareyle BASLA'ya tik. Menu kapaninca imlec gizlenmeli, fare yeniden yakalanmali,
        #    oyun sirasinda imlec gorunmemeli. Satir yeri oyunun 'GIRDI menu satirlari' logundan okunur.
        $open = Wait-Log 'Acilis ekrani: acildi' 60
        $rows = $null
        for ($i = 0; $i -lt 40 -and -not $rows; $i++) { Start-Sleep -Milliseconds 250; $rows = Read-Log | Where-Object { $_ -match 'GIRDI menu satirlari \(BA.{1,2}LA' } | Select-Object -Last 1 }
        if (-not (Game-Front)) { [void][SofraInput]::ClickTitle($hwnd) }
        Start-Sleep -Milliseconds 600
        if ($rows -match 'ekran ([0-9]+)x([0-9]+)\): \[([0-9]+) ([0-9]+)\]' -and (Game-Front)) {
            $cw = [double]$Matches[1]; $ch = [double]$Matches[2]; $bx = [double]$Matches[3]; $by = [double]$Matches[4]
            $rc0 = New-Object SofraInput+RECT; [void][SofraInput]::GetClientRect($hwnd, [ref]$rc0)
            $bp = New-Object SofraInput+POINT; $bp.X = [int]($bx * $rc0.Right / $cw); $bp.Y = [int]($by * $rc0.Bottom / $ch)
            [void][SofraInput]::ClientToScreen($hwnd, [ref]$bp)
            if ([SofraInput]::PointHits($hwnd, $bp.X, $bp.Y)) {
                # Imlec once yanina, sonra gercek goreli hareketle BASLA'nin ustune gelir (fare uzerine gelme de olculur).
                [void][SofraInput]::SetCursorPos($bp.X - 120, $bp.Y + 40); Start-Sleep -Milliseconds 300
                for ($k = 0; $k -lt 6; $k++) { MouseMove 20 -7; Start-Sleep -Milliseconds 40 }
                [void][SofraInput]::SetCursorPos($bp.X, $bp.Y); Start-Sleep -Milliseconds 400
                $shown = [SofraInput]::CursorVisible()
                Note "acilis ekrani: imlec gorunur (menude)" ($open -and $shown) ("log imlec satiri=" + (Count-Log 'imlec=1'))
                [void][SofraInput]::Mouse($LDOWN, 0, 0); Start-Sleep -Milliseconds 80; [void][SofraInput]::Mouse($LUP, 0, 0)
                Note "acilis ekrani: gercek fareyle BASLA tiklandi" (Wait-Log 'Acilis ekrani: basla' 4) ("BASLA ekran " + $bp.X + "," + $bp.Y)
                # BASLA sonrasi yazisiz acilis sahnesi (~10 sn) oynar.
                $go = Wait-Log 'Acilis sahnesi: basladi' 15
                Note "BASLA sonrasi acilis sahnesi basladi" $go ""
                if ($IntroWatch) {
                    # Dokunmadan izle; ortada ESC ile duraklat, sonra devam: sahne yarim kalmamali.
                    Start-Sleep -Milliseconds 3000
                    $pz0 = Count-Log 'Duraklat: acildi'
                    Tap 0x1B
                    Note "sahne sirasinda ESC duraklatti" (Wait-Log 'Duraklat: acildi' 3 ($pz0 + 1)) ""
                    Start-Sleep -Milliseconds 1500
                    $pk0 = Count-Log 'Duraklat: kapandi'
                    Tap 0x1B
                    Note "sahne sirasinda ikinci ESC devam ettirdi" (Wait-Log 'Duraklat: kapandi' 3 ($pk0 + 1)) ""
                    $done = Wait-Log 'Acilis sahnesi: bitti \(' 25
                    $line = Read-Log | Where-Object { $_ -match 'Acilis sahnesi: bitti' } | Select-Object -Last 1
                    Note "dokunmadan acilis sahnesi kendiliginden bitti" ($done -and ((Count-Log 'Acilis sahnesi: atlandi') -eq 0)) ("" + $line)
                    Note "sahne bitince ekmek servisi basladi" (Wait-Log 'Servis basladi: ekmek' 5) ""
                } else {
                    # 2. saniyede GERCEK sol tik ile atla; tus sahne bitip servis baslayana kadar BASILI kalir
                    # (gecikmis/basili tik): oyuna gecmemeli, ilk dalgada el uzatmamali.
                    Start-Sleep -Milliseconds 2000
                    $pr0 = Count-Log 'GIRDI sol tus basildi'
                    $erk0 = Count-Log 'Ekmek dalgasi: erken'
                    [void][SofraInput]::Mouse($LDOWN, 0, 0)
                    $skipped = Wait-Log 'Acilis sahnesi: atlandi' 3
                    $srv = Wait-Log 'Servis basladi: ekmek' 8
                    Start-Sleep -Milliseconds 600
                    [void][SofraInput]::Mouse($LUP, 0, 0)
                    Note "acilis sahnesi gercek tikla atlandi" $skipped ""
                    Note "atlamadan sonra ekmek servisi basladi" $srv ""
                    Start-Sleep -Milliseconds 800
                    $leak = (Count-Log 'GIRDI sol tus basildi') - $pr0
                    Note "atlama tiki (sahne sonuna kadar basili) oyuna gecmedi" ($leak -eq 0 -and ((Count-Log 'Ekmek dalgasi: erken') -eq $erk0)) ("yeni 'sol tus basildi'=" + $leak)
                }
                Start-Sleep -Milliseconds 1500
                $look0 = Count-Log 'GIRDI bakis:'
                for ($k = 0; $k -lt 10; $k++) { MouseMove 25 0; Start-Sleep -Milliseconds 40 }
                Start-Sleep -Milliseconds 700
                for ($k = 0; $k -lt 10; $k++) { MouseMove -25 0; Start-Sleep -Milliseconds 40 }
                Start-Sleep -Milliseconds 500
                $hidden = -not [SofraInput]::CursorVisible()
                $cap = Read-Log | Where-Object { $_ -match 'GIRDI pencere:' } | Select-Object -Last 1
                Note "menu kapaninca fare yakalandi, imlec gizli" ($go -and ($cap -match 'fare yakalandi=1 imlec=0')) ("" + $cap)
                Note "oyun sirasinda imlec gorunmuyor (isletim sistemi)" ($go -and $hidden) ("imlec cizili=" + (-not $hidden))
                Note "BASLA sonrasi fare bakisi ceviriyor" (((Count-Log 'GIRDI bakis:') - $look0) -ge 1) ("yeni bakis satiri=" + ((Count-Log 'GIRDI bakis:') - $look0))
            } else { Skip "acilis ekrani: gercek fareyle BASLA tiklandi" ("BASLA noktasinda baska pencere: " + [SofraInput]::AtPoint($bp.X, $bp.Y)) }
        } else { Skip "acilis ekrani: gercek fareyle BASLA tiklandi" ("satir logu yok ya da oyun onde degil: " + $rows) }
    }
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
        if (-not $Title) { Note "ilk tik pencereyi one aldi" ((-not $wasFront) -and (Game-Front)) ("tik oncesi onde=" + $wasFront) }
        # Kart 4 sn'de kendiliginden kapanabilir: kart acikken tik onu gecer, kapanmissa tik oyuna sol tus olarak ulasir.
        $skipCard = Count-Log 'Acilis karti tusla gecildi'; $press1 = (Count-Log 'GIRDI sol tus basildi') - $pressBefore
        if (-not $Title) { Note "ilk tik oyuna ulasti (acilis karti gecildi ya da kendiliginden kapanmisti)" (($skipCard -ge 1) -or ($press1 -ge 1)) ("kart tusla gecildi=" + $skipCard + ", sol tus logu=" + $press1) }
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
        # 4) Ekmek sira dalgasi: can calsin, ilk dalga (once izle) bitsin, sonra SAG tusla tek tik.
        #    Zamanlama tutmayabilir; kanitlanan, gercek tikin dalgaya SAG el olarak ulasmasi.
        $bell = Wait-Log 'Can caldi \(ekmek' 30
        [void](Wait-Log 'Ekmek dalgasi 1:' 20)
        Start-Sleep -Milliseconds 2500
        Hold $RDOWN $RUP 120
        Start-Sleep -Milliseconds 1500
        $waveRight = Count-Log 'Ekmek dalgasi: \w+ \([^)]*sag el\)'
        Note "sag tus tiki ekmek dalgasina ulasti (sag el)" ($waveRight -ge 1) ("can=" + $bell + ", dalga sag el=" + $waveRight)

        # 5) SOL tusla tek tik: dalgaya SOL el olarak ulasmali.
        $waves = Count-Log 'Ekmek dalgasi \d+:'
        [void](Wait-Log 'Ekmek dalgasi \d+:' 15 ($waves + 1))
        Start-Sleep -Milliseconds 2000
        Hold $LDOWN $LUP 120
        Start-Sleep -Milliseconds 1500
        Fg "tus tiklari sonrasi"
        $rightPress = Count-Log 'GIRDI sol tus basildi'
        $leftHand = (Count-Log 'Ekmek dalgasi: \w+ \([^)]*sol el\)') + (Count-Log 'GIRDI lokma basladi \(sol el')
        Note "sol tus sol eli oynatti" (($rightPress -ge 1) -and ($leftHand -ge 1)) ("sol tus=" + $rightPress + ", sol el olayi=" + $leftHand)
    } else {
        Skip "sag tus basili tutma: lokma yendi (sag el)" "engel: ekrani kaplayan baska pencere, tik atilmadi"
        Skip "sol tus sol eli oynatti" "engel: ekrani kaplayan baska pencere, tik atilmadi"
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
        # Duraklatma: 0 Devam, 1 Ayarlar, 2 Bastan basla, 3 Ana menu. Ayarlar paneli: Ses, Fare, Grafik, Y ekseni, FPS, Geri.
        Menu-Home
        $set0 = Count-Log 'Ayarlar: acildi \(duraklatma\)'
        Tap 0x53; Start-Sleep -Milliseconds 200; Tap 0x0D
        Note "S + Enter: AYARLAR paneli acildi" (Wait-Log 'Ayarlar: acildi \(duraklatma\)' 3 ($set0 + 1))
        Start-Sleep -Milliseconds 300
        Tap 0x53; Start-Sleep -Milliseconds 200
        for ($i = 0; $i -lt 5; $i++) { Tap 0x44; Start-Sleep -Milliseconds 150 }
        $sp = Read-Log | Where-Object { $_ -match 'Ayar: fare hizi=' } | Select-Object -Last 1
        Note "Ayarlarda S + D x5 ile FARE HIZI degisti" ((Count-Log 'Ayar: fare hizi=') -ge ($speedBefore + 5)) ("" + $sp)
        $back0 = Count-Log 'Ayarlar: geri'
        Tap 0x1B
        Note "ESC: Ayarlar'dan geri" (Wait-Log 'Ayarlar: geri' 3 ($back0 + 1))
        Start-Sleep -Milliseconds 300
        Tap 0x57; Start-Sleep -Milliseconds 200; Tap 0x0D
        Note "W + Enter: DEVAM" (Wait-Log 'Duraklat: kapandi' 3)
        $yaw2 = Measure-Yaw
        $ratio = 0; if ($yaw1 -gt 0) { $ratio = [math]::Round($yaw2 / $yaw1, 2) }
        # Beklenen oran: yeni hiz / eski hiz (ayar onceki kosudan kalmis olabilir).
        $v = 1.5; if ($sp -match 'fare hizi=([0-9.]+)') { $v = [double]$Matches[1] }
        $expect = [math]::Round($v / ($v - 0.5), 2)
        Note "yeni fare hizi gercek bakisa yansidi" ([math]::Abs($ratio - $expect) -le 0.2) ("200 sayim: once " + $yaw1 + ", sonra " + $yaw2 + " derece, oran " + $ratio + " (beklenen " + $expect + ")")
        # Hiz sonda (adim 9) gercek fareyle kaydiricidan geri alinir; kayit dosyasi da finally'de geri yuklenir.
        $script:speedOrig = $v - 0.5
    } else { Skip "ESC menuyu acti" "oyun onde degil" }

    # 5c) Corba: klavye 2 ile atla; can + yasli basladiktan sonra SOL tusla (sol el) uzan -> WrongHand.
    if (Game-Front) {
        Tap 0x32
        Note "klavye 2: servise atlandi (corba)" (Wait-Log 'Servise atlandi: corba' 5)
        $elder = Wait-Log 'Yasli basladi \(corba' 40
        Start-Sleep -Milliseconds 600
        [void](Aim-Food '(?!yok)\w')
        # Servisteki ilk yanlis el yalniz uyari (can gitmez); ikincisi mum sondurur.
        Hold $LDOWN $LUP 1800
        Note "corbada ilk sol tus (sol el): uyari, can gitmedi" ((Wait-Log 'Uyari: WrongHand \(can gitmedi\)' 3) -and ((Count-Log 'IHLAL: WrongHand') -eq 0)) ("yasli basladi=" + $elder)
        Start-Sleep -Milliseconds 2200
        [void](Aim-Food '(?!yok)\w')
        Hold $LDOWN $LUP 1800
        Note "corbada ikinci sol tus: WrongHand (mum sondu)" (Wait-Log 'IHLAL: WrongHand' 3)
        Start-Sleep -Milliseconds 3000
        # Kasik: SAG tus basili, fare yatay oynar (kasik egimi); kalkis ve fare logu kanit.
        [void](Aim-Food '(?!yok)\w')
        if (Game-Front) { [void][SofraInput]::Mouse($RDOWN, 0, 0) }
        for ($i = 0; $i -lt 40; $i++) { MouseMove $(if (($i % 10) -lt 5) { 6 } else { -6 }) 0; Start-Sleep -Milliseconds 70 }
        [void][SofraInput]::Mouse($RUP, 0, 0)
        Start-Sleep -Milliseconds 800
        $spoon = Read-Log | Where-Object { $_ -match 'Kasik (agza vardi|: corba dokuldu|erken birakildi)' } | Select-Object -Last 1
        Note "corba: sag tus basili kasik kalkti, fare kasigi oynatti" (((Count-Log 'Kasik kalkiyor') -ge 1) -and ($spoon -match 'fare toplam [1-9]')) ("" + $spoon)
        Start-Sleep -Milliseconds 1500
    } else { Skip "corbada ilk sol tus (sol el): uyari, can gitmedi" "oyun onde degil" }

    # 5d) DUA (servis 3, klavye 3): Yasli'nin hareketini log satirindan okuyup GERCEK tik/fareyle taklit et;
    #     Maskeli yaparsa kipirdama. Ayna: hareket=sol -> SOL tus, sag -> SAG tus, iki el -> ikisi, bas -> fareyi asagi.
    if (Game-Front) {
        Tap 0x33
        Note "klavye 3: servise atlandi (dua)" (Wait-Log 'Servise atlandi: dua' 5)
        # Bas egme gercek asagi hareketle olculsun: once bakis Yasli hizasina (pitch ~ -8).
        Start-Sleep -Milliseconds 400; Look-Pitch -8
        $seen = @{}; $t0 = Get-Date; $acts = 0; $ok0 = Count-Log 'Dua: dogru \('; $bas0 = Count-Log 'Dua: (dogru|kacti|yanlis)[^\n]*\(bas'
        $basOk0 = Count-Log 'Dua: dogru \(bas'; $basN = 0; $basZ0 = Count-Log 'Dua: bas zaten egik'; $db0 = Count-Log 'Servis tamam: dua|Dua: bitti'
        $cpdD = 10.0; if ($yaw1 -gt 2) { $cpdD = 200.0 / $yaw1 }
        while (((Get-Date) - $t0).TotalSeconds -lt 45 -and (Game-Front) -and (Count-Log 'Servis tamam: dua|Dua: bitti') -le $db0) {
            $mv = Read-Log | Where-Object { $_ -match 'Dua: hareket (\d+)/\d+ \(kim=(yasli|maskeli), hareket=([^,]+),' } | Select-Object -Last 1
            if ($mv -and $mv -match 'Dua: hareket (\d+)/\d+ \(kim=(yasli|maskeli), hareket=([^,]+),' -and -not $seen.ContainsKey($Matches[1])) {
                $seen[$Matches[1]] = 1; $who = $Matches[2]; $what = $Matches[3]
                if ($who -eq 'yasli') {
                    Start-Sleep -Milliseconds 350
                    if ($what -eq 'sol') { Hold $LDOWN $LUP 90 }
                    elseif ($what -eq 'sag') { Hold $RDOWN $RUP 90 }
                    elseif ($what -eq 'iki el') { [void][SofraInput]::Mouse($LDOWN, 0, 0); [void][SofraInput]::Mouse($RDOWN, 0, 0); Start-Sleep -Milliseconds 90; [void][SofraInput]::Mouse($LUP, 0, 0); [void][SofraInput]::Mouse($RUP, 0, 0) }
                    else { $basN++; $n = [int](22 * $cpdD / 6); for ($i = 0; $i -lt 6; $i++) { MouseMove 0 $n; Start-Sleep -Milliseconds 25 }; Start-Sleep -Milliseconds 300; for ($i = 0; $i -lt 6; $i++) { MouseMove 0 (-$n); Start-Sleep -Milliseconds 25 } }
                    $acts++
                }
            }
            Start-Sleep -Milliseconds 60
        }
        $dok = (Count-Log 'Dua: dogru \(') - $ok0
        $dl = Read-Log | Where-Object { $_ -match 'Dua: (dogru|yanlis|kacti|taklit)' } | Select-Object -Last 3
        Note "dua: gercek tik/fareyle Yasli'nin hareketi taklit edildi" ($dok -ge 2) ("hamle=" + $acts + ", dogru=" + $dok + ", son: " + ($dl -join ' | '))
        $basOk = (Count-Log 'Dua: dogru \(bas') - $basOk0
        $basZaten = (Count-Log 'Dua: bas zaten egik') - $basZ0
        Note "dua: bas egme gercek fareyle (asagi hareket) sayildi" ($basN -ge 1 -and $basOk -ge $basN -and $basZaten -lt $basOk) ("bas hamlesi=" + $basN + ", bas dogru=" + $basOk + ", zaten egik kabul=" + $basZaten + ", kacti=" + ((Count-Log 'Dua: kacti \(bas') ))
    } else { Skip "dua: gercek tik/fareyle Yasli'nin hareketi taklit edildi" "oyun onde degil" }

    # 5e) RITIM (servis 5, klavye 5): her olcu satirinin log zaman damgasindan vuruslari hesapla, GERCEK tikla vur:
    #     zayif = SOL tus, guclu = SAG tus; sessiz olcude dokunma. (Log saati UTC.)
    if (Game-Front) {
        Tap 0x35
        Note "klavye 5: servise atlandi (ritim)" (Wait-Log 'Servise atlandi: ritim' 5)
        $seenR = @{}; $t0 = Get-Date; $hitsR = 0; $bitti0 = Count-Log 'Ritim: bitti'
        $rx = '\[(\d{4}\.\d\d\.\d\d-\d\d\.\d\d\.\d\d:\d{3})\].*Ritim: olcu (\d+)/16 \(kalip=([^,]+), tempo=(\d+) vurus/dk, sessiz=(evet|hayir)\)'
        while (((Get-Date) - $t0).TotalSeconds -lt 50 -and (Count-Log 'Ritim: bitti') -le $bitti0 -and (Game-Front)) {
            $ln = Read-Log | Where-Object { $_ -match $rx } | Select-Object -Last 1
            if ($ln -and $ln -match $rx -and -not $seenR.ContainsKey($Matches[2])) {
                $seenR[$Matches[2]] = 1
                $ts = [DateTime]::ParseExact($Matches[1], 'yyyy.MM.dd-HH.mm.ss:fff', $null)
                $alt = $Matches[3] -ceq 'tak-TAK-tak'; $bb = 60.0 / [double]$Matches[4]
                if ($Matches[5] -eq 'hayir') {
                    for ($j = 0; $j -lt 3; $j++) {
                        $target = $ts.AddSeconds($j * $bb + 0.01)
                        $wait = ($target - [DateTime]::UtcNow).TotalMilliseconds
                        if ($wait -lt -90) { continue }
                        if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]$wait) }
                        $strong = $(if ($alt) { $j -eq 1 } else { $j -eq 2 })
                        if ($strong) { Hold $RDOWN $RUP 45 } else { Hold $LDOWN $LUP 45 }
                        $hitsR++
                    }
                }
            }
            Start-Sleep -Milliseconds 15
        }
        $rb = Read-Log | Where-Object { $_ -match 'Ritim: bitti \((\d+)/(\d+) vurus\)' } | Select-Object -Last 1
        $okR = $false; if ($rb -match 'Ritim: bitti \((\d+)/(\d+) vurus\)') { $okR = [int]$Matches[1] -ge [int]([int]$Matches[2] * 0.5) }
        $sap = Read-Log | Where-Object { $_ -match 'Ritim: vurus sapma' } | Select-Object -Last 3
        Note "ritim: gercek tikla zamanli vuruslar (en az yarisi dogru)" $okR ("tik=" + $hitsR + ", " + $rb + " | uyari/hata: " + ((Read-Log | Where-Object { $_ -match 'Ritim: (yanlis el|sessiz|ritimden)' }).Count) + " | son: " + ($sap -join ' | '))
    } else { Skip "ritim: gercek tikla zamanli vuruslar (en az yarisi dogru)" "oyun onde degil" }

    # 6) Klavye: ust sira 4 (maskeli), sonra numpad 6 (tuz). Tus yalniz oyun ondeyken gonderilir.
    if (Game-Front) {
        Tap 0x34
        Note "klavye 4: servise atlandi (maskeli)" (Wait-Log 'Servise atlandi: maskeli' 5)
    } else { Skip "klavye 4: servise atlandi (maskeli)" "oyun onde degil, tus gonderilmedi" }
    Start-Sleep -Milliseconds 2500

    # 6b) Goz temasi: bas tabakta, eller bos; Maskeli enseye gelince yuzu log satirindan okuyup
    #     GERCEK fare hareketiyle yuzden uzaga bakilir. Kanit: ihlal yok ve oyun bitti.
    if (Game-Front) {
        [void](Aim-Food '(?!yok)\w')
        $eyeOn = Wait-Log 'Goz temasi basladi' 100
        $cpd = 10.0; if ($yaw1 -gt 2) { $cpd = 200.0 / $yaw1 }
        if ($eyeOn) { $r = Eye-Dodge 25 } else { $r = @{ Done = $false; Moves = 0; Dirs = '' } }
        $done = $r.Done; $moves = $r.Moves
        $end = Read-Log | Where-Object { $_ -match 'Goz temasi bitti' } | Select-Object -Last 1
        Note "goz temasi: gercek fareyle yuzden kacildi" ($done -and ((Count-Log 'IHLAL: EyeContact') -eq 0)) ("basladi=" + $eyeOn + ", fare hamlesi=" + $moves + ", yonler=" + $r.Dirs + ", " + $end)
        [void](Aim-Food '(?!yok)\w')
        Start-Sleep -Milliseconds 3000
    } else { Skip "goz temasi: gercek fareyle yuzden kacildi" "oyun onde degil" }
    if (Game-Front) {
        Tap 0x66
        Note "numpad 6: servise atlandi (tuz)" (Wait-Log 'Servise atlandi: tuz' 5)
    } else { Skip "numpad 6: servise atlandi (tuz)" "oyun onde degil, tus gonderilmedi" }

    # 6c) TUZ (servis 4): gercek fareyle uzatilan tuzluga bak, SAG tus (sol el) ile al, tabaga bakip
    #     SAG tusla bir kez silk, saga bakip SOL tusla (obur el) ver. Goz temasi gelirse once ondan kac.
    $cpd = 10.0; if ($yaw1 -gt 2) { $cpd = 200.0 / $yaw1 }
    if (Game-Front) {
        $sDone0 = Count-Log 'Tuz turlari bitti'
        $t0 = Get-Date; $tries = 0; $stage = 0; $eyeRuns = 0
        $raids = 0
        while (((Get-Date) - $t0).TotalSeconds -lt 200 -and (Count-Log 'Tuz turlari bitti') -le $sDone0 -and (Game-Front)) {
            if ((Count-Log 'Goz temasi basladi') -gt (Count-Log 'Goz temasi bitti')) { [void](Eye-Dodge 20); $eyeRuns++; Look-Down 0; continue }
            if (Raid-Active) { Look-Down 25; $raids++; $stage = 0; continue }
            $l = Read-Log | Where-Object { $_ -match 'GIRDI el isi:' } | Select-Object -Last 1
            if ($l -match 'tuz (\d) tutuyor (\d) faz \d+ E \S+ H \S+ tuzluk \((-?[0-9.]+), (-?[0-9.]+)\) bakis \((-?[0-9.]+), (-?[0-9.]+)\)') {
                $offer = $Matches[1] -eq '1'; $hold = $Matches[2] -eq '1'
                $ty = [double]$Matches[3]; $tp = [double]$Matches[4]; $ly = [double]$Matches[5]; $lp = [double]$Matches[6]
                # Tuzluk yemek eli OLMAYAN elle: 'el=sol' -> SAG tus (sol el), 'el=sag' -> SOL tus.
                $tl = Read-Log | Where-Object { $_ -match 'Tuz turu \d/\d \(yon=sag, el=(sol|sag)\)' } | Select-Object -Last 1
                $sLeft = -not ($tl -match 'el=sag')
                $hD = $(if ($sLeft) { $LDOWN } else { $RDOWN }); $hU = $(if ($sLeft) { $LUP } else { $RUP })
                $oD = $(if ($sLeft) { $RDOWN } else { $LDOWN }); $oU = $(if ($sLeft) { $RUP } else { $LUP })
                if ($offer -and -not $hold) {
                    $stage = 0
                    $dy = $ty - $ly; $dp = $tp - $lp
                    if ([math]::Abs($dy) -lt 4 -and [math]::Abs($dp) -lt 4) { Hold $hD $hU 90; $tries++; Start-Sleep -Milliseconds 250 }
                    else { MouseMove ([int]([math]::Max(-120, [math]::Min(120, $dy * $cpd)))) ([int]([math]::Max(-120, [math]::Min(120, -$dp * $cpd)))) }
                } elseif ($hold -and $stage -eq 0) {
                    # Tabaga: bakis asagi (-35) ve orta.
                    MouseMove ([int](-$ly * $cpd)) ([int]((35 + $lp) * $cpd)); Start-Sleep -Milliseconds 200
                    $stage = 1
                } elseif ($hold -and $stage -eq 1) {
                    if ($lp -lt -18) { Hold $hD $hU 90; $stage = 2; Start-Sleep -Milliseconds 300 } else { MouseMove 0 ([int](10 * $cpd)) }
                } elseif ($hold -and $stage -eq 2) {
                    MouseMove ([int]((45 - $ly) * $cpd)) ([int](($lp + 8) * $cpd)); Start-Sleep -Milliseconds 200
                    $stage = 3
                } elseif ($hold -and $stage -eq 3) {
                    if ($ly -gt 26) { Hold $oD $oU 90; $stage = 4; Start-Sleep -Milliseconds 300 } else { MouseMove ([int](12 * $cpd)) 0 }
                }
            }
            Start-Sleep -Milliseconds 40
        }
        $silk = Count-Log 'Tuz: silkildi'; $pass = Count-Log 'Tuz: gecirildi'; $th = Count-Log 'Tuz: hata'
        Note "tuz: gercek fareyle tuzluk alindi, silkildi, saga verildi" (((Count-Log 'Tuz turlari bitti') -gt $sDone0) -and $pass -ge 1) ("tik=" + $tries + ", silk=" + $silk + ", gecirildi=" + $pass + ", tuz hatasi=" + $th + ", goz kacisi=" + $eyeRuns + ", baskinda egildi=" + $raids)
    } else { Skip "tuz: gercek fareyle tuzluk alindi, silkildi, saga verildi" "oyun onde degil" }

    # 6d) KADEH (servis 5, klavye 5): dogru elin tusunu BASILI tut, fareyi yukari/asagi surerek kadehi yaslinin
    #     kadehinin hemen altinda tut, yasli icince birak.
    if (Game-Front) {
        Tap 0x37
        Note "klavye 7: servise atlandi (kadeh)" (Wait-Log 'Servise atlandi: kadeh' 5)
        $kDone0 = Count-Log 'Kadeh: uc kadeh bitti'
        $t0 = Get-Date; $down = $false; $btn = 0; $eyeRuns = 0; $moves = 0
        while (((Get-Date) - $t0).TotalSeconds -lt 150 -and (Count-Log 'Kadeh: uc kadeh bitti') -le $kDone0 -and (Game-Front)) {
            if ((Count-Log 'Goz temasi basladi') -gt (Count-Log 'Goz temasi bitti')) {
                if ($down) { [void][SofraInput]::Mouse($(if ($btn -eq 1) { $LUP } else { $RUP }), 0, 0); $down = $false }
                [void](Eye-Dodge 20); $eyeRuns++; Look-Down 0; continue
            }
            if (Raid-Active) {
                if ($down) { [void][SofraInput]::Mouse($(if ($btn -eq 1) { $LUP } else { $RUP }), 0, 0); $down = $false }
                Look-Down 25; continue
            }
            $l = Read-Log | Where-Object { $_ -match 'GIRDI el isi:' } | Select-Object -Last 1
            if ($l -match 'faz (\d) E (-?[0-9.]+) H (-?[0-9.]+)') {
                $ph = [int]$Matches[1]; $e = [double]$Matches[2]; $h = [double]$Matches[3]
                if ($ph -eq 1 -and -not $down) {
                    $k = Read-Log | Where-Object { $_ -match 'Kadeh \d/3: kaldir \((sag|sol) el' } | Select-Object -Last 1
                    $btn = $(if ($k -match 'kaldir \(sol el') { 1 } else { 2 })
                    [void][SofraInput]::Mouse($(if ($btn -eq 1) { $LDOWN } else { $RDOWN }), 0, 0); $down = $true
                } elseif ($ph -eq 2 -and $down) {
                    $want = $e - 2.5; $dh = $want - $h
                    if ([math]::Abs($dh) -gt 0.8) { MouseMove 0 ([int]([math]::Max(-80, [math]::Min(80, -$dh * 2 * $cpd * 0.6)))); $moves++ }
                } elseif ($ph -eq 4 -and $down) {
                    Start-Sleep -Milliseconds 300
                    [void][SofraInput]::Mouse($(if ($btn -eq 1) { $LUP } else { $RUP }), 0, 0); $down = $false
                } elseif ($ph -eq 0 -and $down) {
                    [void][SofraInput]::Mouse($(if ($btn -eq 1) { $LUP } else { $RUP }), 0, 0); $down = $false
                }
            }
            Start-Sleep -Milliseconds 40
        }
        if ($down) { [void][SofraInput]::Mouse($(if ($btn -eq 1) { $LUP } else { $RUP }), 0, 0) }
        $kh = Count-Log 'Kadeh: hata'; $ki = Count-Log 'Kadeh: icildi'
        Note "kadeh: gercek fareyle basili tutup hizalandi, uc kadeh icildi" ((Count-Log 'Kadeh: uc kadeh bitti') -gt $kDone0) ("icildi=" + $ki + ", kadeh hatasi=" + $kh + ", fare hamlesi=" + $moves + ", goz kacisi=" + $eyeRuns)
    } else { Skip "kadeh: gercek fareyle basili tutup hizalandi, uc kadeh icildi" "oyun onde degil" }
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

    # 8) BASTAN BASLA: ESC, DEVAM'dan W x2 (0 -> 3 ANA MENU -> 2 BASTAN BASLA), Enter -> dogrudan ekmek servisi
    #    (acilis sahnesi bir kez oynar; bastan baslayinca ne sahne ne eski acilis karti gelir).
    $srvBefore = Count-Log 'Servis basladi: ekmek'
    Tap 0x1B; Start-Sleep -Milliseconds 400; Menu-Home
    for ($i = 0; $i -lt 2; $i++) { Tap 0x57; Start-Sleep -Milliseconds 150 }
    Tap 0x0D
    $sc0 = Count-Log 'Acilis sahnesi: basladi'
    Note "BASTAN BASLA acilis kartina dondu" (Wait-Log 'Duraklat: bastan baslandi' 3)
    Note "BASTAN BASLA ekmek servisini yeniden baslatti" (Wait-Log 'Servis basladi: ekmek' 5 ($srvBefore + 1))
    Start-Sleep -Milliseconds 2500
    Note "BASTAN BASLA sonrasi acilis sahnesi YENIDEN OYNAMADI" ((Count-Log 'Acilis sahnesi: basladi') -eq $sc0) ""

    # 9) GERCEK FAREYLE AYARLAR: ESC; fareyle AYARLAR; fare kaydiricisina tik + SURUKLEME; Grafik secenegine tik;
    #    GERI; fareyle ANA MENU -> acilis ekrani; BASLA; sonra acilis ekranindan CIK.
    $lay0 = Count-Log 'Menu duzeni: duraklatma '
    Tap 0x1B
    [void](Wait-Layout 'duraklatma' $lay0); Start-Sleep -Milliseconds 400
    $set0 = Count-Log 'Ayarlar: acildi \(duraklatma\)'
    $slay0 = Count-Log 'Menu duzeni: duraklatma_ayarlar '
    [void](Click-Pt (Menu-Pt 'duraklatma' 'ayarlar'))
    Note "fareyle AYARLAR tiklandi" (Wait-Log 'Ayarlar: acildi \(duraklatma\)' 3 ($set0 + 1))
    [void](Wait-Layout 'duraklatma_ayarlar' $slay0); Start-Sleep -Milliseconds 400
    # Kaydirici: izin %20'sine tik (deger oraya atlar), basili tutup %80'e surukle (deger adim adim artar).
    $sp0 = Count-Log 'Ayar: fare hizi='
    $a = Menu-Pt 'duraklatma_ayarlar' 'fare_iz' 0.2 0.5; $z = Menu-Pt 'duraklatma_ayarlar' 'fare_iz' 0.8 0.5
    if ($a -and $z -and (Game-Front)) {
        [void][SofraInput]::SetCursorPos($a.X, $a.Y); Start-Sleep -Milliseconds 200
        [void][SofraInput]::Mouse($LDOWN, 0, 0); Start-Sleep -Milliseconds 250
        $tick = Count-Log 'Ayar: fare hizi='
        for ($k = 1; $k -le 12; $k++) { [void][SofraInput]::SetCursorPos([int]($a.X + ($z.X - $a.X) * $k / 12), $a.Y); Start-Sleep -Milliseconds 60 }
        Start-Sleep -Milliseconds 200
        [void][SofraInput]::Mouse($LUP, 0, 0); Start-Sleep -Milliseconds 300
        $vals = @(Read-Log | Where-Object { $_ -match 'Ayar: fare hizi=' } | Select-Object -Skip $sp0 | ForEach-Object { if ($_ -match 'fare hizi=([0-9.]+)') { [double]$Matches[1] } })
        Note "kaydirici izine TIK degeri atlatti" ($tick -gt $sp0) ("tik sonrasi=" + ($vals | Select-Object -First 1))
        Note "kaydirici SURUKLEME degeri adim adim artirdi" (($vals.Count -ge 4) -and ($vals[-1] -gt $vals[0])) ("degerler: " + ($vals -join ' '))
        # Ozgun hiza geri: izde ozgun degerin oranina tik.
        if ($script:speedOrig) {
            $t = ([double]$script:speedOrig - 0.3) / 2.2
            [void](Click-Pt (Menu-Pt 'duraklatma_ayarlar' 'fare_iz' $t 0.5))
            $sp = Read-Log | Where-Object { $_ -match 'Ayar: fare hizi=' } | Select-Object -Last 1
            Write-Output ("  hiz geri alindi (kaydirici): " + $sp + " hedef " + $script:speedOrig)
        }
    } else { Skip "kaydirici izine TIK degeri atlatti" "fare_iz yerlesimi okunamadi ya da oyun onde degil" }
    # Grafik secenegi: simdiki disinda bir secenege tik, sonra eskisine don.
    $q = Read-Log | Where-Object { $_ -match 'Ayar: (yuklendi.*)?goruntu=' } | Select-Object -Last 1
    $qi = 1; if ($q -match 'goruntu=dusuk') { $qi = 0 } elseif ($q -match 'goruntu=yuksek') { $qi = 2 }
    $other = 0; if ($qi -eq 0) { $other = 2 }
    $g0 = Count-Log 'Ayar: goruntu='
    [void](Click-Pt (Menu-Pt 'duraklatma_ayarlar' ('grafik_' + $other)))
    $gOk = Wait-Log 'Ayar: goruntu=' 4 ($g0 + 1)
    $g1 = Read-Log | Where-Object { $_ -match 'Ayar: goruntu=' } | Select-Object -Last 1
    Note "fareyle GRAFIK secenegine tik" $gOk ("" + $g1)
    Start-Sleep -Milliseconds 600
    $qNames = @('dusuk', 'orta', 'yuksek')
    $keepQ = $ExtraArgs -match 'scalability'
    $ku = Read-Log | Where-Object { $_ -match 'Ayar: kalite uygulandi' } | Select-Object -Last 1
    Note "menuden Grafik: kalite ayni yoldan uygulandi" ($ku -match ('goruntu=' + $qNames[$other])) ("" + $ku)
    if (-not $keepQ) { [void](Click-Pt (Menu-Pt 'duraklatma_ayarlar' ('grafik_' + $qi))) }
    Start-Sleep -Milliseconds 600
    # PARLAKLIK: izin %25'ine (varsayilan) bas, basili tutup %75'e surukle; deger kayda gecer.
    $br0 = Count-Log 'Ayar: parlaklik='
    $a = Menu-Pt 'duraklatma_ayarlar' 'parlaklik_iz' 0.25 0.5; $z = Menu-Pt 'duraklatma_ayarlar' 'parlaklik_iz' 0.75 0.5
    $script:brightLast = $null
    if ($a -and $z -and (Game-Front)) {
        [void][SofraInput]::SetCursorPos($a.X, $a.Y - 3); Start-Sleep -Milliseconds 120; MouseMove 0 3; Start-Sleep -Milliseconds 200
        [void][SofraInput]::Mouse($LDOWN, 0, 0); Start-Sleep -Milliseconds 250
        for ($k = 1; $k -le 12; $k++) { [void][SofraInput]::SetCursorPos([int]($a.X + ($z.X - $a.X) * $k / 12), $a.Y); Start-Sleep -Milliseconds 70 }
        Start-Sleep -Milliseconds 200
        [void][SofraInput]::Mouse($LUP, 0, 0); Start-Sleep -Milliseconds 400
        $bv = @(Read-Log | Where-Object { $_ -match 'Ayar: parlaklik=' } | Select-Object -Skip $br0 | ForEach-Object { if ($_ -match 'parlaklik=([0-9.]+) \(EV ([-+0-9.]+)\)') { $Matches[1] + '/' + $Matches[2] } })
        if ($bv.Count -gt 0) { $script:brightLast = ($bv[-1] -split '/')[0] }
        Note "fareyle PARLAKLIK kaydiricisi suruklendi, log degisti" (($bv.Count -ge 3) -and ([double]$script:brightLast -gt 0.5)) ("degerler (0..1/EV): " + ($bv -join ' '))
    } else { Skip "fareyle PARLAKLIK kaydiricisi suruklendi, log degisti" "parlaklik_iz yerlesimi okunamadi ya da oyun onde degil" }
    $b0 = Count-Log 'Ayarlar: geri'
    [void](Click-Pt (Menu-Pt 'duraklatma_ayarlar' 'geri'))
    Note "fareyle GERI tiklandi" (Wait-Log 'Ayarlar: geri' 3 ($b0 + 1))
    Start-Sleep -Milliseconds 400
    $t0 = Count-Log 'Acilis ekrani: acildi'
    $tl0 = Count-Log 'Menu duzeni: acilis '
    [void](Click-Pt (Menu-Pt 'duraklatma' 'ana_menu'))
    Note "fareyle ANA MENU: acilis ekranina dondu" ((Wait-Log 'Duraklat: ana menu' 3) -and (Wait-Log 'Acilis ekrani: acildi' 5 ($t0 + 1))) ""
    [void](Wait-Layout 'acilis' $tl0); Start-Sleep -Milliseconds 800
    $bs0 = Count-Log 'Acilis ekrani: basla'; $kc0 = Count-Log 'Kart: acilis'
    [void](Click-Pt (Menu-Pt 'acilis' 'basla'))
    Note "ana menuden fareyle BASLA" (Wait-Log 'Acilis ekrani: basla' 4 ($bs0 + 1)) ""
    $sc1 = Count-Log 'Acilis sahnesi: basladi'
    [void](Wait-Log 'Kart: acilis' 30 ($kc0 + 1))
    Start-Sleep -Milliseconds 1500
    Note "ANA MENU -> BASLA sonrasi acilis sahnesi YENIDEN OYNAMADI" ((Count-Log 'Acilis sahnesi: basladi') -eq $sc1) ""
    if ($keepQ) {
        $ku2 = Read-Log | Where-Object { $_ -match 'Ayar: kalite uygulandi' } | Select-Object -Last 1
        $cmdN = @(Read-Log | Where-Object { $_ -match 'komut satiri scalability' }).Count
        Note "komut satiri scalability menudeki secimi EZMEDI (ana menu + BASLA sonrasi)" (($ku2 -match ('goruntu=' + $qNames[$other])) -and $cmdN -le 1) ("" + $ku2 + " / komut satiri satiri=" + $cmdN)
    }
    # Yeniden acilis ekranina don ve oradan CIK (duraklatmada CIK yok).
    Tap 0x1B; Start-Sleep -Milliseconds 500
    $t0 = Count-Log 'Acilis ekrani: acildi'
    $tl0 = Count-Log 'Menu duzeni: acilis '
    Menu-Home; Tap 0x57; Start-Sleep -Milliseconds 200; Tap 0x0D
    [void](Wait-Log 'Acilis ekrani: acildi' 5 ($t0 + 1)); [void](Wait-Layout 'acilis' $tl0); Start-Sleep -Milliseconds 800
    [void](Click-Pt (Menu-Pt 'acilis' 'cik'))
    $quitLog = Wait-Log 'Acilis ekrani: cikis' 3
    $gone = $false
    for ($i = 0; $i -lt 40 -and -not $gone; $i++) { Start-Sleep -Milliseconds 250; $gone = (@(Own-Procs).Count -eq 0) }
    Note "acilis ekraninda fareyle CIK oyunu kapatti (surec kalmadi)" ($quitLog -and $gone) ("log=" + $quitLog + " surec bitti=" + $gone)
    # Kalicilik: oyunu yeniden ac, acilistaki parlaklik satiri son surukleme degeriyle ayni mi.
    if ($script:brightLast -and $gone) {
        $logMain = "$log.ana"; Copy-Item $log $logMain -Force; Remove-Item $log -Force -ErrorAction SilentlyContinue
        $p2 = Start-Process -FilePath $Exe -ArgumentList "-windowed -ResX=1280 -ResY=720 -WinX=80 -WinY=60 -nosound -FORCELOGFLUSH" -PassThru
        $okB = Wait-Log 'Ayar: parlaklik=' 60
        $first = Read-Log | Where-Object { $_ -match 'Ayar: parlaklik=' } | Select-Object -First 1
        Stop-Own; Start-Sleep -Milliseconds 1500
        Copy-Item $log "$log.yeniden" -Force; Copy-Item $logMain $log -Force; Remove-Item $logMain -Force
        Note "PARLAKLIK oyun kapatilip acilinca korundu" ($okB -and ($first -match ('parlaklik=' + [regex]::Escape($script:brightLast) + ' '))) ("son=" + $script:brightLast + " | acilista: " + $first)
    } else { Skip "PARLAKLIK oyun kapatilip acilinca korundu" "surukleme olculemedi ya da oyun kapanmadi" }
}
catch {
    Write-Output ("HATA: " + $_.Exception.Message)
}
finally {
    # Oyun mutlaka kapanir.
    Stop-Own
    # Test ayarlari (fare hizi, goruntu) kalici kaydi bozmasin: once nasilsa oyle birak.
    if ($savBak -and (Test-Path $savBak)) { Copy-Item $savBak $sav -Force; Remove-Item $savBak -Force }
    elseif (-not $savHad -and (Test-Path $sav)) { Remove-Item $sav -Force }
    Start-Sleep -Milliseconds 800
    $left = @(Own-Procs).Count
    Write-Output ("Kalan Sofra sureci (bu paket): " + $left)
}

Write-Output "---- LOG KANITI ----"
Read-Log | Where-Object { $_ -match 'GIRDI|Lokma|Servise atlandi|Can caldi|IHLAL|Uyari|Goz temasi|Servis basladi|Duraklat|Ayar|Acilis|Yasli basladi' } | Where-Object { $_ -notmatch 'GIRDI goz:' } | ForEach-Object { $_ }
Write-Output "---- OZET ----"
$results | ForEach-Object { "{0,-55} {1} {2}" -f $_.Test, $_.Sonuc, $_.Detay }
$bad = @($results | Where-Object { $_.Sonuc -eq "KANITLANAMADI" }).Count
$skipped = @($results | Where-Object { $_.Sonuc -eq "OLCULEMEDI" }).Count
Write-Output ("BASARISIZ: " + $bad + "  OLCULEMEDI: " + $skipped)
# Cikis kodu: basarisiz sayisi; yalniz olculemeyen varsa 100 (gecti sayilmaz).
if ($bad -gt 0) { exit $bad }
if ($skipped -gt 0) { exit 100 }
exit 0
