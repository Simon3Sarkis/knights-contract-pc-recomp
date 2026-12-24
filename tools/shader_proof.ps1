# Owner's item 1 proof, under _shared\locks\perf.lock (the caller has taken it; this script refreshes it
# and removes it, and Knights Contract's line in queue.txt, at the end):
#   1. capture the shaders the game compiles itself (tests\input\capture_made.txt, --kc_dump_created_shaders);
#   2. regenerate src\kc_shader_prep.inc with them and build;
#   3. cold tour, first start: empty cache, driver cache off, preparation on (<Prefix>1);
#   4. the same tour again on that cache: a second start (<Prefix>2).
# -SkipCapture: steps 3-4 only, on the current build. Usage: & .\tools\shader_proof.ps1 [-Prefix coldon] [-SkipCapture]
param([string]$Prefix = 'coldon', [switch]$SkipCapture)
. (Join-Path $PSScriptRoot 'hidden_only.ps1'); Assert-HiddenRun -NoHiddenMode 'this script builds and runs in one; its steps have to go through tools/build.sh and tools/runs.sh, which'
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$locks = Join-Path (Split-Path $root -Parent) '_shared\locks'
$lock = Join-Path $locks 'perf.lock'
$games = 'knights|xenia|graw|topspin|forza|fifa|top ?spin'
function Set-Lock([string]$step) { "Knights Contract shader proof: $step $(Get-Date -Format s)" | Out-File -Encoding utf8 $lock }
# Owner, 2026-12-18: no waiting for other games; each result names the games that were running.
function Wait-Slot { }
try {
  if (-not $SkipCapture) {
  Set-Lock 'capture'
  "capture at $(Get-Date -Format HH:mm), other games: $((Get-Process | Where-Object { $_.ProcessName -match $games } | ForEach-Object ProcessName) -join ',')"
  $dump = Join-Path $root 'work\made_shaders.xsh'
  Remove-Item $dump -ErrorAction SilentlyContinue
  $capCache = Join-Path $root 'work\cache_capmade'
  & .\tools\run_script.ps1 -Script tests\input\capture_made.txt -Name capmade1 -Save work\saves\after_create -Timeout 300 -Cache $capCache -GameArgs @("--kc_dump_created_shaders=`"$dump`"") | Select-Object -Last 1
  "dump: $((Get-Item $dump).Length) bytes"
  python tools\make_shader_prep.py game work\xexdump\Default_82000000_00E80000.bin work\cache work\cache_cold\coldoff2 work\cache_capmade --made work\made_shaders.xsh | Select-Object -Last 3
  if ($LASTEXITCODE) { throw 'make_shader_prep failed' }
  Set-Lock 'build'
  $build = cmd /c "`"$root\devenv.bat`" cmake --build out/build/win-amd64-relwithdebinfo 2>&1" | Select-String -Pattern 'error|FAILED|Linking CXX executable knights'
  $build
  if ($build -match 'error|FAILED') { throw 'build failed' }
  }
  Wait-Slot
  Set-Lock 'cold tour, first start'
  & .\tools\cold_run.ps1 -Script tests\input\tour_play.txt -Name "${Prefix}1" -Save work\saves\after_create -Timeout 1200 -HaveLock
  Wait-Slot
  Set-Lock 'cold tour, second start'
  & .\tools\cold_run.ps1 -Script tests\input\tour_play.txt -Name "${Prefix}2" -Save work\saves\after_create -Timeout 1200 -HaveLock -KeepCache -CacheName "${Prefix}1"
} finally {
  Remove-Item $lock -Force -ErrorAction SilentlyContinue
  $queue = Join-Path $locks 'queue.txt'
  if (Test-Path $queue) {
    $lines = Get-Content $queue | Where-Object { $_ -notmatch '^Knights Contract' }
    Set-Content -Encoding utf8 $queue $lines
  }
  "done at $(Get-Date -Format HH:mm); lock released"
}
