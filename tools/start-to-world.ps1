#requires -Version 7.0
<#
Start Islands of Insight on this PC's desktop, click "Play Offline" when the menu shows, and wait
until the player has control in the world. Prints one line per milestone with seconds since launch.

It finds the game window, brings it to the front, grabs the screen, moves the real mouse and presses
its left button. So it needs the desktop: the game window takes focus and the mouse moves once.

  -Quit         close the game (a normal window close, so it saves as usual) once in the world
  -NoClick      don't look for the menu or click; for when something else enters the world (times count from engine up)
  -Direct       start the exe itself instead of through Steam; DLLs beside the exe may not load when started this way from a remote shell
  -GameArgs     with -Direct: extra launch arguments, one space-separated string
  -ShotDir      folder for a screenshot at the menu and one in the world
  -ShotEvery    with -ShotDir: also a screenshot every this many seconds from the click until control
  -Poke         experiment: change code bytes in the running game's memory at the menu, nothing on disk;
                space-separated RVA:expectedhex>newhex, e.g. 14a90b3:ff9028050000>909090909090
  -HoldSeconds  stay in the world this long after control (screenshots go on) before the last screenshot and -Quit
#>
[CmdletBinding()]
param(
    [switch]$Quit,
    [switch]$Direct,
    [switch]$NoClick,
    [string]$GameArgs = '',
    [string]$ShotDir,
    [double]$ShotEvery = 0,
    [double]$HoldSeconds = 0,
    [string]$Poke = '',
    [int]$MaximumSeconds = 150,
    [string]$GameDir = 'C:\Program Files (x86)\Steam\steamapps\common\Islands of Insight',
    [string]$Log = "$env:LOCALAPPDATA\IslandsofInsight\Saved\Logs\IslandsofInsight.log"
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace IoI -Name U -MemberDefinition @'
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
[StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
[DllImport("kernel32.dll")] public static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
[DllImport("kernel32.dll")] public static extern bool ReadProcessMemory(IntPtr h, IntPtr addr, byte[] buf, int n, out int got);
[DllImport("kernel32.dll")] public static extern bool WriteProcessMemory(IntPtr h, IntPtr addr, byte[] buf, int n, out int put);
[DllImport("kernel32.dll")] public static extern bool VirtualProtectEx(IntPtr h, IntPtr addr, IntPtr n, uint prot, out uint old);
[DllImport("kernel32.dll")] public static extern bool FlushInstructionCache(IntPtr h, IntPtr addr, IntPtr n);
[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
'@
$null = [IoI.U]::SetProcessDPIAware()
$exe = Join-Path $GameDir 'IslandsofInsight\Binaries\Win64\IslandsofInsight-Win64-Shipping.exe'
if (Get-Process -Name 'IslandsofInsight-Win64-Shipping' -ErrorAction SilentlyContinue) { throw 'The game is already running.' }

# The Play Offline button, as fractions of the game window's client area (measured at 3440x1440).
$buttonX = 0.565; $buttonY = 0.504
$probeX = 0.57   # right of the label, where the slab is plain gold

function Get-Client($h) {
    $r = [IoI.U+RECT]::new(); $null = [IoI.U]::GetClientRect($h, [ref]$r)
    $p = [IoI.U+POINT]::new(); $null = [IoI.U]::ClientToScreen($h, [ref]$p)
    [pscustomobject]@{ X = $p.X; Y = $p.Y; W = $r.R; H = $r.B }
}
function Grab($x, $y, $w, $h) {
    $bmp = [Drawing.Bitmap]::new($w, $h); $g = [Drawing.Graphics]::FromImage($bmp)
    try { $g.CopyFromScreen($x, $y, 0, 0, $bmp.Size) } finally { $g.Dispose() }
    $bmp
}
# The button is a dark gold slab, about RGB 108,88,51 (149,122,72 while the mouse rests on it); the warning screen before it is near white.
function Test-Button($c) {
    try { $bmp = Grab ([int]($c.X + $c.W * $probeX) - 20) ([int]($c.Y + $c.H * $buttonY) - 4) 40 8 } catch { $script:lastLook = "grab failed: $($_.Exception.Message)"; return $false }
    try {
        $gold = 0
        for ($i = 0; $i -lt 40; $i += 4) { $p = $bmp.GetPixel($i, 4); if (([Math]::Abs($p.R - 108) -le 20 -and [Math]::Abs($p.G - 88) -le 20 -and [Math]::Abs($p.B - 51) -le 20) -or ([Math]::Abs($p.R - 149) -le 20 -and [Math]::Abs($p.G - 122) -le 20 -and [Math]::Abs($p.B - 72) -le 20)) { $gold++ } }
        $script:lastLook = "window $($c.W)x$($c.H) at $($c.X),$($c.Y); pixel $($p.R),$($p.G),$($p.B); gold $gold/10"
        $gold -ge 8
    } finally { $bmp.Dispose() }
}
function Save-Shot($c, $name) {
    if (-not $ShotDir) { return }
    New-Item -ItemType Directory -Force -Path $ShotDir | Out-Null
    try { $bmp = Grab $c.X $c.Y $c.W $c.H; $bmp.Save((Join-Path $ShotDir $name), [Drawing.Imaging.ImageFormat]::Jpeg); $bmp.Dispose() } catch { "screenshot failed: $_" }
}
function Read-Log { try { $fs = [IO.FileStream]::new($Log, 'Open', 'Read', 'ReadWrite'); try { [IO.StreamReader]::new($fs).ReadToEnd() } finally { $fs.Dispose() } } catch { '' } }

$clock = [Diagnostics.Stopwatch]::StartNew(); $launched = Get-Date
if ($Direct) {
    # Starting the exe from an ssh session skips the proxy DLLs beside it (the base mod's dxgi.dll,
    # UE4SS's dwmapi.dll): Windows loads the system copies. Only for runs that want the bare game.
    $start = [Diagnostics.ProcessStartInfo]::new($exe)
    $start.UseShellExecute = $false; $start.WorkingDirectory = Split-Path $exe
    $start.Environment['SteamAppId'] = '2071500'; $start.Environment['SteamGameId'] = '2071500'
    foreach ($a in ($GameArgs -split ' ' | Where-Object { $_ })) { $start.ArgumentList.Add($a) }
    $game = [Diagnostics.Process]::Start($start)
} else {
    if ($GameArgs) { throw '-GameArgs needs -Direct; a Steam launch takes its arguments from the Steam launch options.' }
    # Through the desktop shell and Steam, the way the player starts it.
    Start-Process -FilePath "$env:WINDIR\explorer.exe" -ArgumentList 'steam://rungameid/2071500'
    $game = $null
    while (-not $game -and $clock.Elapsed.TotalSeconds -lt 90) { Start-Sleep -Milliseconds 250; $game = Get-Process -Name 'IslandsofInsight-Win64-Shipping' -ErrorAction SilentlyContinue | Select-Object -First 1 }
    if (-not $game) { throw 'Steam did not start the game within 90 s.' }
    $steamSeconds = $clock.Elapsed.TotalSeconds
    $clock.Restart(); $launched = Get-Date
    '{0,6:N1} s  for Steam to start the game; times below count from there' -f $steamSeconds
}
$say = { param($what) '{0,6:N1} s  {1}' -f $clock.Elapsed.TotalSeconds, $what }
$stage = 'engine'; $seen = 0; $nextFocus = 0; $nextShot = 0; $lastLook = ''; $clickAt = $null; $result = 'TIMEOUT'
while ($clock.Elapsed.TotalSeconds -lt $MaximumSeconds) {
    if ($game.WaitForExit(200)) { $result = 'EXITED'; break }
    $fresh = (Test-Path -LiteralPath $Log) -and (Get-Item -LiteralPath $Log).LastWriteTime -gt $launched
    if ($stage -eq 'engine') {
        if ($fresh -and (Read-Log) -match 'Engine Initialization\) Total time: ([\d.]+)') { & $say "engine up (its own count: $($Matches[1]) s)"; $stage = 'menu'; if ($NoClick) { $stage = 'load'; $clickAt = $clock.Elapsed.TotalSeconds } }
    } elseif ($stage -eq 'menu') {
        $game.Refresh(); $h = $game.MainWindowHandle
        if ($h -eq [IntPtr]::Zero) { $lastLook = 'no game window yet'; continue }
        $c = Get-Client $h
        if ($c.W -lt 200) { $lastLook = "game window too small ($($c.W)x$($c.H))"; continue }
        # Started behind another window the game can sit in a small, unfocused window; bring it forward.
        if ([IoI.U]::GetForegroundWindow() -ne $h -and $clock.Elapsed.TotalSeconds -ge $nextFocus) {
            $nextFocus = $clock.Elapsed.TotalSeconds + 2
            $null = [IoI.U]::ShowWindow($h, 9); $null = [IoI.U]::SetForegroundWindow($h)
        }
        if (Test-Button $c) { $seen++ } else { $seen = 0 }
        if ($seen -ge 3) {
            & $say 'menu showing'
            if (-not $Direct) {
                $game.Refresh()
                $proxy = @($game.Modules | Where-Object { $_.ModuleName -eq 'dxgi.dll' -and $_.FileName.StartsWith($GameDir, [StringComparison]::OrdinalIgnoreCase) })
                if ($proxy.Count -eq 0) { $result = 'NO_BASE_MOD'; & $say "the base mod's dxgi.dll is not loaded; not entering the world"; break }
            }
            Save-Shot $c 'menu.jpg'
            if ($Poke) {
                $ph = [IoI.U]::OpenProcess(0x38, $false, $game.Id); $base = $game.MainModule.BaseAddress
                foreach ($one in ($Poke -split ' ' | Where-Object { $_ })) {
                    $rva, $rest = $one -split ':'; $want, $new = $rest -split '>'
                    $addr = [IntPtr]($base.ToInt64() + [Convert]::ToInt64($rva, 16))
                    $newBytes = [Convert]::FromHexString($new); $have = [byte[]]::new($newBytes.Length); $got = 0; $oldProt = 0
                    $null = [IoI.U]::ReadProcessMemory($ph, $addr, $have, $have.Length, [ref]$got)
                    if ([Convert]::ToHexString($have) -ne $want.ToUpper()) { & $say "poke $rva refused: found $([Convert]::ToHexString($have))"; $result = 'POKE_MISMATCH'; break }
                    $null = [IoI.U]::VirtualProtectEx($ph, $addr, [IntPtr]$newBytes.Length, 0x40, [ref]$oldProt)
                    $ok = [IoI.U]::WriteProcessMemory($ph, $addr, $newBytes, $newBytes.Length, [ref]$got)
                    $null = [IoI.U]::VirtualProtectEx($ph, $addr, [IntPtr]$newBytes.Length, $oldProt, [ref]$oldProt)
                    $null = [IoI.U]::FlushInstructionCache($ph, $addr, [IntPtr]$newBytes.Length)
                    & $say "poke ${rva}: $ok"
                }
                if ($result -eq 'POKE_MISMATCH') { break }
            }
            $null = [IoI.U]::SetForegroundWindow($h); Start-Sleep -Milliseconds 150
            $x = [int]($c.X + $c.W * $buttonX); $y = [int]($c.Y + $c.H * $buttonY)
            # Arrive with real movement so the button sees a hover before the press.
            $null = [IoI.U]::SetCursorPos($x - 30, $y - 10); Start-Sleep -Milliseconds 80
            foreach ($i in 1..6) { [IoI.U]::mouse_event(0x0001, 5, 2, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 25 }
            $null = [IoI.U]::SetCursorPos($x, $y); Start-Sleep -Milliseconds 120
            [IoI.U]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 70
            [IoI.U]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
            $clickAt = $clock.Elapsed.TotalSeconds; & $say 'clicked Play Offline'; $stage = 'click'
        }
    } elseif ($stage -eq 'click') {
        $text = Read-Log
        if ($text -match 'sign-in to Kraken succeeded') { $stage = 'load' }
        elseif ($clock.Elapsed.TotalSeconds - $clickAt -gt 6) { & $say 'the click did not register; trying again'; $seen = 0; $stage = 'menu'; if ($NoClick) { $stage = 'load'; $clickAt = $clock.Elapsed.TotalSeconds } }
    } elseif ($stage -eq 'load') {
        if ($ShotEvery -gt 0 -and $clock.Elapsed.TotalSeconds -ge $nextShot) {
            $nextShot = $clock.Elapsed.TotalSeconds + $ShotEvery
            if (-not $c) { $game.Refresh(); if ($game.MainWindowHandle -ne [IntPtr]::Zero) { $c = Get-Client $game.MainWindowHandle } }
            if (-not $c) { continue }
            Save-Shot $c ('load-{0:000.0}.jpg' -f ($clock.Elapsed.TotalSeconds - $clickAt))
        }
        $text = Read-Log
        $at = $text.IndexOf('to LoadMap(/Game/ASophia/Maps/MainMap')
        if ($at -ge 0 -and $text.IndexOf('MouseLockMode Changed, DoNotLock -> LockOnCapture', $at) -ge 0) {
            & $say ('in the world with control ({0:N1} s after the click)' -f ($clock.Elapsed.TotalSeconds - $clickAt))
            $result = 'IN_WORLD'
            $holdUntil = $clock.Elapsed.TotalSeconds + $HoldSeconds
            while ($clock.Elapsed.TotalSeconds -lt $holdUntil -and -not $game.WaitForExit(200)) {
                if ($ShotEvery -gt 0 -and $clock.Elapsed.TotalSeconds -ge $nextShot) { $nextShot = $clock.Elapsed.TotalSeconds + $ShotEvery; Save-Shot $c ('load-{0:000.0}.jpg' -f ($clock.Elapsed.TotalSeconds - $clickAt)) }
            }
            Start-Sleep -Milliseconds 800; $game.Refresh(); Save-Shot (Get-Client $game.MainWindowHandle) 'world.jpg'; break
        }
    }
}
if ($result -ne 'IN_WORLD') { & $say "stopped at stage '$stage': $result; last look: $lastLook" }
if ($Quit -and -not $game.HasExited) {
    $null = $game.CloseMainWindow()
    if ($game.WaitForExit(30000)) { & $say 'game closed' } else { & $say 'the game did not close by itself; left running' }
}
exit ($result -eq 'IN_WORLD' ? 0 : 1)
