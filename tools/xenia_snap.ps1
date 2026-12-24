# Reference run: launch this project's copy of Xenia Canary (work\xenia, accuracy settings) on the
# extracted game, capture its window at the given seconds, then stop it (by its process id).
# Usage: tools\xenia_snap.ps1 -At 3,6,9 [-Prefix xen] [-OutDir work\snaps\xenia] [-AudioWav work\runs\x.wav]
# -AudioWav records Xenia's own audio only (tools\proc_audio_capture.cpp, process loopback) until the
# last -At second.
# Screen copies (Xenia has no in-game snap): keep the window uncovered while it runs.
param([int[]]$At = @(5, 10, 20), [string]$OutDir = "$PSScriptRoot\..\work\snaps\xenia", [string]$Prefix = 'xen',
      [string]$AudioWav = '')
. (Join-Path $PSScriptRoot 'hidden_only.ps1'); Assert-HiddenRun -NoHiddenMode 'Xenia'

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class SnapWin {
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
  public struct RECT { public int Left, Top, Right, Bottom; }
  public struct POINT { public int X, Y; }
}
"@
[SnapWin]::SetProcessDPIAware() | Out-Null
New-Item -ItemType Directory -Force $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$root = Split-Path $PSScriptRoot -Parent
$xen = Join-Path $root 'work\xenia'
# xenia.log is rewritten each start; the old one is removed so the GPU guard reads this run's.
Remove-Item (Join-Path $xen 'xenia.log') -ErrorAction SilentlyContinue
$p = Start-Process (Join-Path $xen 'xenia_canary.exe') -WorkingDirectory $xen -ArgumentList "`"$(Join-Path $root 'game\Default.xex')`"" -PassThru
$start = Get-Date
"pid $($p.Id)"
# RTX 4090 only (owner's rule, 2026-12-19): stops this run if Xenia's log names another GPU.
. (Join-Path $PSScriptRoot 'gpu_guard.ps1')
"gpu: $(Assert-Rtx4090 -ProcessId $p.Id -LogPath (Join-Path $xen 'xenia.log'))"
$cap = $null
if ($AudioWav) {
  $capExe = Join-Path $root 'work\bin\proc_audio_capture.exe'
  $secs = ($At | Measure-Object -Maximum).Maximum + 1
  $cap = Start-Process $capExe -ArgumentList "$($p.Id) `"$AudioWav`" $secs" -PassThru -NoNewWindow
  "audio capture pid $($cap.Id) -> $AudioWav"
}
$HWND_TOPMOST = [IntPtr](-1); $HWND_NOTOPMOST = [IntPtr](-2)
$SWP_NOSIZE_NOMOVE_NOACTIVATE_ASYNC = 0x0001 -bor 0x0002 -bor 0x0010 -bor 0x4000
try {
  foreach ($t in $At) {
    while (((Get-Date) - $start).TotalSeconds -lt $t -and -not $p.HasExited) { Start-Sleep -Milliseconds 250 }
    if ($p.HasExited) { "exited before ${t}s with code $($p.ExitCode)"; break }
    $p.Refresh(); $h = $p.MainWindowHandle
    if ($h -eq [IntPtr]::Zero) { "${t}s: no window yet"; continue }
    [SnapWin]::SetWindowPos($h, $HWND_TOPMOST, 0, 0, 0, 0, $SWP_NOSIZE_NOMOVE_NOACTIVATE_ASYNC) | Out-Null
    Start-Sleep -Milliseconds 400
    $r = New-Object SnapWin+RECT; [SnapWin]::GetClientRect($h, [ref]$r) | Out-Null
    $o = New-Object SnapWin+POINT; [SnapWin]::ClientToScreen($h, [ref]$o) | Out-Null
    $w = $r.Right; $hh = $r.Bottom
    if ($w -le 0 -or $hh -le 0) { "${t}s: window has no size (minimised?)"; continue }
    $bmp = New-Object System.Drawing.Bitmap $w, $hh
    $g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($o.X, $o.Y, 0, 0, $bmp.Size); $g.Dispose()
    [SnapWin]::SetWindowPos($h, $HWND_NOTOPMOST, 0, 0, 0, 0, $SWP_NOSIZE_NOMOVE_NOACTIVATE_ASYNC) | Out-Null
    $file = Join-Path $OutDir "${Prefix}_${t}s.png"; $bmp.Save($file); $bmp.Dispose()
    "${t}s: saved $file (${w}x${hh}); window title: $($p.MainWindowTitle)"
  }
} finally {
  if ($cap) { $cap.WaitForExit(5000) | Out-Null; if (-not $cap.HasExited) { Stop-Process -Id $cap.Id -Force } }
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; "stopped after $([int]((Get-Date) - $start).TotalSeconds)s" }
}
