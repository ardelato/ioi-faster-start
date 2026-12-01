# Samples the game's CPU time, disk reads and busiest threads about twice a second into a CSV, from the
# moment the game process appears until it exits. Start it just before launching the game.
param([Parameter(Mandatory)][string]$Out)
Add-Type -Namespace IoI -Name T -MemberDefinition @'
[DllImport("kernel32.dll")] public static extern IntPtr OpenThread(uint access, bool inherit, uint id);
[DllImport("kernel32.dll")] public static extern int GetThreadDescription(IntPtr h, out IntPtr desc);
[DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
'@
$names=@{}
function Name($id) { if (-not $id) { return '' }; if (-not $names.ContainsKey($id)) { $n='?'; $h=[IoI.T]::OpenThread(0x1000,$false,[uint32]$id); if ($h -ne [IntPtr]::Zero) { $d=[IntPtr]::Zero; if ([IoI.T]::GetThreadDescription($h,[ref]$d) -ge 0 -and $d -ne [IntPtr]::Zero) { $n=[Runtime.InteropServices.Marshal]::PtrToStringUni($d) }; $null=[IoI.T]::CloseHandle($h) }; $names[$id]=$n }; $names[$id] }
$p=$null; $t0=Get-Date
while (-not $p -and ((Get-Date)-$t0).TotalSeconds -lt 120) { Start-Sleep -Milliseconds 200; $p=Get-Process -Name 'IslandsofInsight-Win64-Shipping' -EA SilentlyContinue | Select-Object -First 1 }
if (-not $p) { exit 1 }
"utc,cpu_s,read_mb,write_mb,ws_mb,top1_id,top1_ms,top2_ms,top3_ms,threads" | Set-Content $Out
$prev=@{}
while (-not $p.HasExited) {
  try {
    $p.Refresh(); $now=[DateTime]::UtcNow.ToString('HH:mm:ss.fff')
    $io=Get-CimInstance Win32_Process -Filter "ProcessId=$($p.Id)" -Property ReadTransferCount,WriteTransferCount
    $d=@(); foreach ($t in $p.Threads) { try { $ms=$t.TotalProcessorTime.TotalMilliseconds; if ($prev.ContainsKey($t.Id)) { $d+=[pscustomobject]@{id=$t.Id;ms=$ms-$prev[$t.Id]} }; $prev[$t.Id]=$ms } catch {} }
    $top=@($d | Sort-Object ms -Descending | Select-Object -First 3)
    "{0},{1:F2},{2:F1},{3:F1},{4:F0},{5}:{10}|{11},{6:F0},{7:F0},{8:F0},{9}" -f $now,$p.TotalProcessorTime.TotalSeconds,($io.ReadTransferCount/1MB),($io.WriteTransferCount/1MB),($p.WorkingSet64/1MB),$top[0].id,$top[0].ms,$top[1].ms,$top[2].ms,$p.Threads.Count,(Name $top[0].id),("{0}:{1}" -f $top[1].id,(Name $top[1].id)) | Add-Content $Out
  } catch {}
  Start-Sleep -Milliseconds 400
}
