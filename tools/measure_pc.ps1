# Measure PC gameplay cost: GPU busy %, board W and process CPU time (+ CPU package W) sampled about once a second
# beside the game's own frame stats, over the input script. Starts the game exactly like run_script.ps1 and copies
# the log. Started by tools/runs.sh only: hidden, alone on the PC (tools/hidden_only.ps1). KC_ARGS = more arguments for the game.
# tools/meas_analyze.py reads the result.
# Usage: measure_pc.ps1 -Script tests\input\deck_2004.txt -Name meas_2004 -Save work\saves\after_create
#        -GameArgs "--kc_start_mission=2004 --kc_frame_rate=0 --log_frame_stats=true" [-Affinity 0xFF]
param([Parameter(Mandatory)][string]$Script,
      [Parameter(Mandatory)][string]$Name, [string]$Save = '', [string[]]$GameArgs = @(),
      [int]$Timeout = 600, [string]$Cache = '', [long]$Affinity = 0, [string]$BinDir = '')

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bin = if ($BinDir) { (Resolve-Path $BinDir).Path } else { Join-Path $root 'out\build\win-amd64-relwithdebinfo' }
$scriptPath = (Resolve-Path $Script).Path

& {
  # Same staging as run_script.ps1 (runtime DLLs, config, game junction).
  if (-not $BinDir) { Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | ForEach-Object {
    $dest = Join-Path $bin $_.Name
    if (-not (Test-Path $dest) -or (Get-Item $dest).LastWriteTime -ne $_.LastWriteTime -or
        (Get-Item $dest).Length -ne $_.Length) { Copy-Item $_.FullName $dest -Force }
  } }
  if (-not $BinDir) { Copy-Item (Join-Path $root 'config\knightscontract.runtime.toml') (Join-Path $bin 'knightscontract.toml') -Force }
  if (-not (Test-Path (Join-Path $bin 'game'))) { cmd /c mklink /J "$(Join-Path $bin 'game')" "$(Join-Path $root 'game')" | Out-Null }

  if ($env:KC_ARGS) { $GameArgs = @($GameArgs) + @($env:KC_ARGS -split '\s+' | Where-Object { $_ }) }
  . (Join-Path $PSScriptRoot 'hidden_only.ps1'); Assert-HiddenRun -Bin $bin -GameArgs $GameArgs
  $userData = Join-Path $root "work\userdata\$Name"
  if (Test-Path $userData) { throw "user data folder $userData exists; pick another -Name" }
  New-Item -ItemType Directory -Force $userData | Out-Null
  if ($Save) { Copy-Item (Join-Path (Resolve-Path $Save).Path '*') $userData -Recurse -Force }
  $cache = if ($Cache) { $Cache } else { Join-Path $root 'work\cache' }; New-Item -ItemType Directory -Force $cache | Out-Null

  $snapDir = Join-Path $root "work\snaps\$Name"
  $runLog = Join-Path $bin "logs\run_$Name.log"
  $args = @("--input_script=`"$scriptPath`"", "--user_data_root=`"$userData`"", "--cache_root=`"$cache`"",
            "--input_script_snap_dir=`"$snapDir`"", "--log_file=`"$runLog`"") + $GameArgs
  $proc = Start-Process (Join-Path $bin 'knightscontract.exe') -WorkingDirectory $bin -ArgumentList $args -PassThru
  $null = $proc.Handle  # without it PowerShell 5.1 forgets the exit code
  $script:proc = $proc
  # -Affinity: processors for the game alone. The shared queue pins every run off the first 8 and puts it back every 2 s, so
  # the 4 core / 8 thread test needs the queue's help first (tools/runs.sh refuses it).
  if ($Affinity) { $proc.ProcessorAffinity = [IntPtr]$Affinity }
  "run $Name (pid $($proc.Id))"

  . (Join-Path $PSScriptRoot 'gpu_guard.ps1')
  "gpu: $(Assert-Rtx4090 -ProcessId $proc.Id -LogPath $runLog)"

  # Sample nvidia-smi + process CPU + RAPL every ~500 ms until quit or timeout.
  $csv = Join-Path $root "work\meas\$Name.csv"
  New-Item -ItemType Directory -Force (Split-Path $csv) | Out-Null
  $nominal = (Get-CimInstance Win32_Processor | Select-Object -First 1).MaxClockSpeed
  $sw = [System.Diagnostics.Stopwatch]::StartNew()
  $lines = New-Object System.Collections.Generic.List[string]
  $lines.Add('t_ms,wall_ms,cpu_total_s,gpu_util,gpu_power_w,vram_mb,sm_mhz,sys_cpu_pct,cpu_pkg_w,cpu_mhz,load_8_15,load_16_31')
  $allowed = @{}  # which processors the game may use, and in how many samples (a limit from the owner's game time could be inherited)
  while (-not $proc.HasExited -and $sw.Elapsed.TotalSeconds -lt $Timeout) {
    # A wait for a screen that never came: not where it is meant to measure. Only on the way in, not during play.
    if ($sw.Elapsed.TotalSeconds -lt 150 -and
        (Select-String -Path $runLog -Pattern 'input_script: .*TIMED OUT' -Quiet -ErrorAction SilentlyContinue)) {
      Stop-Process -Id $proc.Id -Force; $null = $proc.WaitForExit(5000); $script:lost = $true; break
    }
    $t = [int]$sw.ElapsedMilliseconds
    $wall = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
    $p = Get-Process -Id $proc.Id -ErrorAction SilentlyContinue
    $nv = (nvidia-smi --query-gpu=utilization.gpu,power.draw,memory.used,clocks.sm --format=csv,noheader,nounits) -join ','
    $cput = ''; $sys = ''; $pkg = ''; $mhz = ''; $near = @(); $far = @()
    if ($p) { try { $m = '{0:X}' -f [int64]$p.ProcessorAffinity; $allowed[$m] = 1 + $allowed[$m] } catch {} }
    if ($p) { try { $cput = [math]::Round($p.TotalProcessorTime.TotalSeconds, 2) } catch {} }
    try {
      $cs = (Get-Counter '\Processor(_Total)\% Processor Time','\Energy Meter(RAPL_Package0_PKG)\Power',
        '\Processor Information(_Total)\% Processor Performance','\Processor Information(*)\% Processor Time' -ErrorAction SilentlyContinue).CounterSamples
      foreach ($s in $cs) {
        # The clock while working, and where the work is: 8-15 are the half of the 9950X3D with the big cache, 16-31 the other.
        if ($s.Path -match 'processor performance') { $mhz = [int]($s.CookedValue / 100 * $nominal) }
        elseif ($s.Path -match 'processor information') { if ($s.InstanceName -match '^0,(\d+)$') { $n = [int]$Matches[1]; if ($n -ge 16) { $far += $s.CookedValue } elseif ($n -ge 8) { $near += $s.CookedValue } } }
        elseif ($s.Path -match 'processor') { $sys = [math]::Round($s.CookedValue, 1) }
        elseif ($s.Path -match 'energy') { $pkg = [math]::Round($s.CookedValue / 1000.0, 1) }
      }
    } catch {}
    $half = @($near, $far) | ForEach-Object { if ($_) { [math]::Round(($_ | Measure-Object -Average).Average, 1) } else { '' } }
    $lines.Add("$t,$wall,$cput,$nv,$sys,$pkg,$mhz,$($half[0]),$($half[1])")
    $el = [int]$sw.ElapsedMilliseconds - $t
    if ($el -lt 450) { Start-Sleep -Milliseconds (450 - $el) }
  }
  $lines | Set-Content $csv
  "processors allowed (mask x samples): " + (($allowed.GetEnumerator() | ForEach-Object { "$($_.Key) x $($_.Value)" }) -join ', ')

  $deadline = (Get-Date).AddSeconds($Timeout)
  while (-not $proc.HasExited -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
  if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force; "timed out after ${Timeout}s" }

  $runs = Join-Path $root 'work\runs'; New-Item -ItemType Directory -Force $runs | Out-Null
  if (Test-Path $runLog) { Copy-Item $runLog (Join-Path $runs "$Name.log") -Force }
  if (Test-Path $snapDir) {
    python -c "import glob,os,sys;from PIL import Image;fs=glob.glob(os.path.join(sys.argv[1],'*.bmp'));[(Image.open(f).save(f[:-4]+'.png'),os.remove(f)) for f in fs]" $snapDir
  }
  "csv: work\meas\$Name.csv"
  "log: work\runs\$Name.log"
}
if ($script:lost) { "NOT IN ITS SCENE: $Name"; exit 78 }
. (Join-Path $PSScriptRoot 'run_end.ps1'); exit (Get-RunEnd -LogPath (Join-Path $root "work\runs\$Name.log") -ExitCode $script:proc.ExitCode)
