# A stutter measurement from a cold start: empty shader cache, NVIDIA driver shader cache off
# (__GL_SHADER_DISK_CACHE=0, as Forza 3), per-frame timing logged. Takes _shared\locks\perf.lock
# (waits while another game holds it; other games may run: the owner allows it, 2026-12-18, and the
# result names them), runs tools\run_script.ps1 and
# writes tools\hitch_report.py's numbers to work\runs\<Name>.hitch.txt.
# Usage: & .\tools\cold_run.ps1 -Script tests\input\first_stage.txt -Name coldA -Save work\saves\after_create
#        [-Timeout 600] [-GameArgs @('--kc_prepare_shaders=false')] [-HaveLock] [-KeepCache]
# -HaveLock: the caller already holds perf.lock (no wait; the lock is left for the caller to remove).
# -KeepCache: keep work\cache_cold\<CacheName> from an earlier run (a second start); -CacheName defaults to -Name.
param([Parameter(Mandatory = $true)][string]$Script, [Parameter(Mandatory = $true)][string]$Name,
      [string]$Save = '', [int]$Timeout = 600, [string[]]$GameArgs = @(), [switch]$HaveLock, [switch]$KeepCache,
      [string]$CacheName = '')
if (-not $CacheName) { $CacheName = $Name }
# Before the lock is taken or a cache deleted (run_script.ps1 checks the rest): hidden runs only, ORDER.md 2026-12-23.
if ($env:REX_TEST_RUN_HIDDEN -ne '1') { 'refused: game runs only hidden and through tools/runs.sh'; exit 72 }
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$lock = Join-Path (Split-Path $root -Parent) '_shared\locks\perf.lock'
$games = 'knights|xenia|graw|topspin|forza|fifa|top ?spin'
$t0 = Get-Date
while (-not $HaveLock) {
  $busy = $false
  if (Test-Path $lock) {
    $age = (Get-Date) - (Get-Item $lock).LastWriteTime
    if ($age.TotalMinutes -lt 60) { $busy = $true }
  }
  if (-not $busy) { break }
  if (((Get-Date) - $t0).TotalMinutes -gt 120) { throw 'perf lock or two other games busy for 2 hours' }
  Start-Sleep 30
}
# The previous run's game may still be closing (it holds the GPU DLL that run_script copies).
$t1 = Get-Date
# Only this project's exe (the SDK session runs its own knightscontract.exe elsewhere).
while ((Get-Process knightscontract -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$root\*" }) -and
       ((Get-Date) - $t1).TotalSeconds -lt 120) { Start-Sleep 2 }
if (-not $HaveLock) { "Knights Contract $Name $(Get-Date -Format s)" | Out-File -Encoding utf8 $lock }
try {
  $cache = Join-Path $root "work\cache_cold\$CacheName"
  if ((Test-Path $cache) -and -not $KeepCache) { Remove-Item -Recurse -Force $cache }
  $env:__GL_SHADER_DISK_CACHE = '0'
  $others = @(Get-Process | Where-Object { $_.ProcessName -match $games } | ForEach-Object ProcessName) -join ','
  "other games at start: $(if ($others) { $others } else { 'none' })"
  $a = @('--log_frame_stats=true', '--debug_log_frame_timing=200000', '--log_max_file_size_mb=1000', '--kc_log_shader_create=true') + $GameArgs
  if ($Save) { & (Join-Path $PSScriptRoot 'run_script.ps1') -Script $Script -Name $Name -Save $Save -Timeout $Timeout -Cache $cache -GameArgs $a | Select-Object -Last 2 }
  else { & (Join-Path $PSScriptRoot 'run_script.ps1') -Script $Script -Name $Name -Timeout $Timeout -Cache $cache -GameArgs $a | Select-Object -Last 2 }
} finally {
  if (-not $HaveLock) { Remove-Item $lock -Force -ErrorAction SilentlyContinue }
  Remove-Item Env:\__GL_SHADER_DISK_CACHE -ErrorAction SilentlyContinue
}
python (Join-Path $PSScriptRoot 'hitch_report.py') (Join-Path $root "work\runs\$Name.log") | Tee-Object (Join-Path $root "work\runs\$Name.hitch.txt")
