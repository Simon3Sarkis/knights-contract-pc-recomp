# Owner's rule (2026-12-19): every game run, shader build, tour and measurement uses the RTX 4090,
# never the integrated Radeon 780M ("it can stress a small gpu"). Both the port and Xenia pick the
# 4090 by themselves on this PC (auto selection prefers the discrete GPU; checked in all 152 run
# logs and xenia.log, NOTES 30), so nothing is pinned by index (indices can change with drivers).
# This guard reads the log a run is writing and stops that run, by its process id, as soon as the
# log names any other GPU.
#
# Usage (dot-source): . tools\gpu_guard.ps1; $gpu = Assert-Rtx4090 -ProcessId $p.Id -LogPath $log
function Assert-Rtx4090 {
  param([Parameter(Mandatory)][int]$ProcessId, [Parameter(Mandatory)][string]$LogPath,
        [int]$Seconds = 30)
  # Port (Vulkan): "Vulkan device 'NAME': API ..."; port (D3D12): "DXGI adapter: NAME (vendor ...";
  # Xenia (Vulkan): "Vulkan device 'NAME': ...".
  $pattern = "Vulkan device '([^']+)'|DXGI adapter: (.+?) \(vendor"
  $deadline = (Get-Date).AddSeconds($Seconds)
  while ((Get-Date) -lt $deadline) {
    # Checked before the log, so a run that wrote its GPU line and quit is still read once more.
    $exited = -not (Get-Process -Id $ProcessId -ErrorAction SilentlyContinue)
    if (Test-Path -LiteralPath $LogPath) {
      $m = Select-String -LiteralPath $LogPath -Pattern $pattern | Select-Object -First 1
      if ($m) {
        $g = $m.Matches[0].Groups
        $name = if ($g[1].Success) { $g[1].Value } else { $g[2].Value }
        if ($name -notmatch 'RTX 4090') {
          Stop-Process -Id $ProcessId -Force -ErrorAction SilentlyContinue
          throw "GPU guard: the run picked '$name', not the RTX 4090; stopped pid $ProcessId."
        }
        return $name
      }
    }
    if ($exited) { return '(exited before naming a GPU)' }
    Start-Sleep -Milliseconds 250
  }
  "GPU guard: no GPU line in $LogPath after ${Seconds}s" | Write-Warning
  return '(not named)'
}
