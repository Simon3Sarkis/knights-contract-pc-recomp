# Run the game with a test input script, take screenshots, and wait for the script's quit.
# Started by tools/runs.sh only: hidden, through the shared queue (tools/hidden_only.ps1). KC_ARGS = more arguments for the game
# (powershell -File breaks one with a colon, like --aspect_ratio=21:9, in two).
# Usage: & .\tools\run_script.ps1 -Script tests\input\press_start.txt [-Name run1] [-Timeout 180]
#        [-Save work\saves\main_menu]   start from a copy of this user-data folder (default: empty)
# Every run gets its own user-data folder, work\userdata\<Name> (saves, profiles), so runs repeat;
# the shader cache is shared (work\cache). Your normal Documents\knightscontract folder is not used.
# Pictures come from `snap` lines in the script (the game's own output); the game's log
# is copied to work\runs\<Name>.log.
param([Parameter(Mandatory = $true)][string]$Script, [string]$Name = '',
      [int]$Timeout = 300, [string]$Save = '', [string[]]$GameArgs = @(), [string]$Cache = '', [string]$BinDir = '')

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bin = if ($BinDir) { (Resolve-Path $BinDir).Path } else { Join-Path $root 'out\build\win-amd64-relwithdebinfo' }
$scriptPath = (Resolve-Path $Script).Path
if ($env:KC_ARGS) { $GameArgs = @($GameArgs) + @($env:KC_ARGS -split '\s+' | Where-Object { $_ }) }
if (-not $Name) { $Name = [IO.Path]::GetFileNameWithoutExtension($scriptPath) + '_' + (Get-Date -Format 'HHmmss') }

# Same staging as iterate.ps1: runtime DLLs, config, game junction.
# A DLL that is already current is left alone: another run of this game may have it open.
# -BinDir: a copy of a build (tools/freeze_build.sh), run as it is, so a build can go on meanwhile.
if (-not $BinDir) { Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | ForEach-Object {
  $dest = Join-Path $bin $_.Name
  if (-not (Test-Path $dest) -or (Get-Item $dest).LastWriteTime -ne $_.LastWriteTime -or (Get-Item $dest).Length -ne $_.Length) {
    Copy-Item $_.FullName $dest -Force
  }
} }
if (-not $BinDir) { Copy-Item (Join-Path $root 'config\knightscontract.runtime.toml') (Join-Path $bin 'knightscontract.toml') -Force }
if (-not (Test-Path (Join-Path $bin 'game'))) { cmd /c mklink /J "$(Join-Path $bin 'game')" "$(Join-Path $root 'game')" | Out-Null }

. (Join-Path $PSScriptRoot 'hidden_only.ps1'); Assert-HiddenRun -Bin $bin -GameArgs $GameArgs
$userData = Join-Path $root "work\userdata\$Name"
if (Test-Path $userData) { throw "user data folder $userData exists; pick another -Name" }
New-Item -ItemType Directory -Force $userData | Out-Null
if ($Save) { Copy-Item (Join-Path (Resolve-Path $Save).Path '*') $userData -Recurse -Force; "save: $Save" }
$cache = if ($Cache) { $Cache } else { Join-Path $root 'work\cache' }; New-Item -ItemType Directory -Force $cache | Out-Null

$before = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log -ErrorAction SilentlyContinue | ForEach-Object FullName
# Start-Process joins arguments with spaces, so a path with spaces needs its own quotes.
# `snap <name>` lines in the script save the game's own frames to work\snaps\<Name>\<name>.bmp
# (converted to .png at the end). They can't be covered by other windows, unlike -At screen copies.
$snapDir = Join-Path $root "work\snaps\$Name"
# Its own log file: with two runs at once the newest log can be the other run's (2026-12-18).
$runLog = Join-Path $bin "logs\run_$Name.log"
$args = @("--input_script=`"$scriptPath`"", "--user_data_root=`"$userData`"", "--cache_root=`"$cache`"",
          "--input_script_snap_dir=`"$snapDir`"", "--log_file=`"$runLog`"") + $GameArgs
$proc = Start-Process (Join-Path $bin 'knightscontract.exe') -WorkingDirectory $bin -ArgumentList $args -PassThru
$null = $proc.Handle  # without it PowerShell 5.1 forgets the exit code
"run $Name (pid $($proc.Id))"
# RTX 4090 only (owner's rule, 2026-12-19): stops this run if its log names another GPU.
. (Join-Path $PSScriptRoot 'gpu_guard.ps1')
"gpu: $(Assert-Rtx4090 -ProcessId $proc.Id -LogPath $runLog)"

# Keys and clicks from the script (snaps called do_...), posted to this game's window only: no focus needed.
if (Select-String -Path $scriptPath -Pattern 'snap do_' -Quiet) {
  $post = Start-Process powershell -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $root "work\runs\$Name.post.txt") -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\post_input.ps1`"", '-Name', $Name
}

$deadline = (Get-Date).AddSeconds($Timeout); $lost = $false
while (-not $proc.HasExited -and (Get-Date) -lt $deadline) {
  Start-Sleep -Milliseconds 1500
  # A wait for a screen that never came: the run is not where its checks are, so it says nothing (exit 78).
  if (Select-String -Path $runLog -Pattern 'input_script: .*TIMED OUT' -Quiet -ErrorAction SilentlyContinue) {
    $lost = $true; Stop-Process -Id $proc.Id -Force; $null = $proc.WaitForExit(5000); break
  }
}
if (-not $proc.HasExited) {
  # Only the process this script started, by its id (other games may be running on this PC).
  Stop-Process -Id $proc.Id -Force; "timed out after ${Timeout}s (script had no quit, or the game hung)"
}

$log = if (Test-Path $runLog) { Get-Item $runLog } else { $null }
if (-not $log) { $log = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log | Where-Object { $before -notcontains $_.FullName } |
  Sort-Object LastWriteTime | Select-Object -Last 1 }
if (-not $log) { $log = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log | Sort-Object LastWriteTime | Select-Object -Last 1 }
$runs = Join-Path $root 'work\runs'; New-Item -ItemType Directory -Force $runs | Out-Null
Copy-Item $log.FullName (Join-Path $runs "$Name.log") -Force
"log: work\runs\$Name.log"
if (Test-Path $snapDir) {
  python -c "import glob,os,sys;from PIL import Image;fs=glob.glob(os.path.join(sys.argv[1],'*.bmp'));[(Image.open(f).save(f[:-4]+'.png'),os.remove(f)) for f in fs];print(f'snaps: {len(fs)} in work/snaps/{os.path.basename(sys.argv[1])}')" $snapDir
}
Select-String -Path $log.FullName -Pattern 'input_script|critical|FATAL|\[error\]' | ForEach-Object { $_.Line.Substring([Math]::Min(26, $_.Line.Length)) }
if ($lost) { "NOT IN ITS SCENE: $Name"; exit 78 }
. (Join-Path $PSScriptRoot 'run_end.ps1'); exit (Get-RunEnd -LogPath (Join-Path $runs "$Name.log") -ExitCode $proc.ExitCode)
