# Imitates RecompLauncher starting the release build (packaging/recomplauncher.json), two runs in one
# run slot, and checks where everything lands. Local only.
#   & .\tools\test_recomplauncher.ps1 [-Zip dist\knightscontract-v0.1.0-windows-x64.zip]
# The zip is unpacked into work\rltest\install ({install}); the launcher's variables are set as it sets
# them (RECOMPLAUNCHER=1, RECOMPLAUNCHER_VERSION, RECOMPLAUNCHER_MODE, RECOMPLAUNCHER_PAD,
# RECOMPLAUNCHER_DATA = {install}\recompdata) for the started game only.
#   0. "prepare": the manifest's prepare step (--kc_prepare=true --game_data_root=<the disc>), its stdout
#      read as the launcher reads it (progress lines, exit 0), gpu.txt next to the cache in {data}\cache.
#   1. "save": tests\input\save_create.txt (title, START, create the save), the game given on the command
#      line (a scripted run leaves the player's settings file out): saves, cache and logs.
#   2. "play": the launcher's own start: knightscontract.user.toml written as its `config` writes it
#      in {data} (game_data_root = the disc image, kc_frame_rate from a `settings` row), no arguments (start has
#      none), no script; stopped by its process id after 60 s: the settings file is read, the game found,
#      and no shader window (the prepare step's gpu.txt matches).
# One run slot (tools\with_run_lock.ps1).
# Logs and the settings file are in {data} (logs\, knightscontract.user.toml).
# Then: nothing new outside {install} (Documents, AppData, LocalAppData, the desktop, the Start menu).
param([string]$Zip = '', [string]$Iso = 'F:\Xbox 360 Recomps\Knights Contract (Europe).iso')
. (Join-Path $PSScriptRoot 'hidden_only.ps1'); Assert-HiddenRun -NoHiddenMode 'the launcher test'

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (-not $Zip) { $Zip = Get-ChildItem (Join-Path $root 'dist') -Filter 'knightscontract-v*-windows-x64.zip' | Sort-Object LastWriteTime | Select-Object -Last 1 -ExpandProperty FullName }
$test = Join-Path $root 'work\rltest'
$install = Join-Path $test 'install'
$data = Join-Path $install 'recompdata'
if (Test-Path $test) { Remove-Item -Recurse -Force $test }
New-Item -ItemType Directory -Force $install | Out-Null
Expand-Archive -Path $Zip -DestinationPath $install
# The launcher makes {data} before the game or its setup step starts.
New-Item -ItemType Directory -Force $data | Out-Null
"unpacked: $Zip -> $install"
. (Join-Path $PSScriptRoot 'gpu_guard.ps1')

# Places a game must not write to under the launcher (its name in them).
$outside = @(
  [Environment]::GetFolderPath('MyDocuments'), $env:APPDATA, $env:LOCALAPPDATA,
  (Join-Path $env:LOCALAPPDATA 'Programs'), [Environment]::GetFolderPath('Desktop'),
  (Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'))
function Get-Outside {
  foreach ($o in $outside) {
    Get-ChildItem -LiteralPath $o -Force -ErrorAction SilentlyContinue |
      Where-Object { $_.Name -match 'knight|rexglue' } |
      ForEach-Object { "{0}|{1:o}" -f $_.FullName, $_.LastWriteTime }
  }
}
$outsideBefore = @(Get-Outside)

function Start-AsLauncher([string[]]$GameArgs, [string]$Name) {
  $env:RECOMPLAUNCHER = '1'; $env:RECOMPLAUNCHER_VERSION = '0.0.0-test'; $env:RECOMPLAUNCHER_MODE = 'desktop'
  $env:RECOMPLAUNCHER_PAD = 'xbox'; $env:RECOMPLAUNCHER_DATA = $data
  try {
    $logsBefore = @(Get-ChildItem (Join-Path $data 'logs') -Filter *.log -ErrorAction SilentlyContinue | ForEach-Object FullName)
    $exe = Join-Path $install 'knightscontract.exe'
    $p = if ($GameArgs.Count) { Start-Process $exe -WorkingDirectory $install -ArgumentList $GameArgs -PassThru }
         else { Start-Process $exe -WorkingDirectory $install -PassThru }
  } finally {
    foreach ($v in 'RECOMPLAUNCHER', 'RECOMPLAUNCHER_VERSION', 'RECOMPLAUNCHER_MODE', 'RECOMPLAUNCHER_PAD', 'RECOMPLAUNCHER_DATA') {
      Remove-Item "env:$v" -ErrorAction SilentlyContinue
    }
  }
  Write-Host "run $Name (pid $($p.Id))"
  $log = $null
  for ($i = 0; $i -lt 60 -and -not $log; $i++) {
    Start-Sleep -Milliseconds 500
    $log = Get-ChildItem (Join-Path $data 'logs') -Filter *.log -ErrorAction SilentlyContinue |
      Where-Object { $logsBefore -notcontains $_.FullName } | Select-Object -First 1 -ExpandProperty FullName
  }
  if (-not $log) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; throw "$Name wrote no log in $data\logs" }
  Write-Host "gpu: $(Assert-Rtx4090 -ProcessId $p.Id -LogPath $log)"
  Write-Host "log: $log"
  return @{ Process = $p; Log = $log }
}

# 0. The prepare step, as Easy Setup runs it (no window, stdout read).
$env:RECOMPLAUNCHER = '1'; $env:RECOMPLAUNCHER_VERSION = '0.0.0-test'; $env:RECOMPLAUNCHER_DATA = $data
$prepOut = Join-Path $test 'prepare.stdout.txt'
$t0 = Get-Date
try {
  $p = Start-Process (Join-Path $install 'knightscontract.exe') -WorkingDirectory $install -PassThru -NoNewWindow `
    -ArgumentList @('--kc_prepare=true', "--game_data_root=`"$Iso`"") -RedirectStandardOutput $prepOut
} finally {
  foreach ($v in 'RECOMPLAUNCHER', 'RECOMPLAUNCHER_VERSION', 'RECOMPLAUNCHER_DATA') { Remove-Item "env:$v" -ErrorAction SilentlyContinue }
}
$null = $p.Handle  # keeps the exit code readable after the process ends
Write-Host "run prepare (pid $($p.Id))"
if (-not $p.WaitForExit(900000)) { Stop-Process -Id $p.Id -Force; throw 'prepare timed out' }
$prepSeconds = [int]((Get-Date) - $t0).TotalSeconds
$prepLines = @(Get-Content $prepOut -ErrorAction SilentlyContinue)
$buildLog = Get-ChildItem (Join-Path $data 'logs') -Filter *.log | Where-Object { (Get-Content $_.FullName -Raw) -match 'build_shaders: done' } |
  Select-Object -First 1 -ExpandProperty FullName
$buildGpu = if ($buildLog) { (Select-String -Path $buildLog -Pattern 'NVIDIA GeForce RTX 4090|Radeon' | Select-Object -First 1).Line } else { '' }
if ($buildGpu -notmatch 'RTX 4090') { throw "prepare's shader build did not run on the RTX 4090: $buildGpu" }

# 1. Saves, cache and logs.
$snaps = Join-Path $test 'snaps'
$r = Start-AsLauncher @('--kc_setup=false', "--game_data_root=`"$Iso`"",
  "--input_script=`"$(Join-Path $root 'tests\input\save_create.txt')`"", '--input_script_clock_from_first_poll=true',
  "--input_script_snap_dir=`"$snaps`"") 'save'
if (-not $r.Process.WaitForExit(200000)) { Stop-Process -Id $r.Process.Id -Force; throw 'save run timed out' }
"save run exit code $($r.Process.ExitCode)"
Copy-Item $r.Log (Join-Path $root 'work\runs\rltest_save.log') -Force

# 2. The launcher's own start: its config entry writes the settings file, then Play with start.args.
$toml = Join-Path $data 'knightscontract.user.toml'
[IO.File]::WriteAllText($toml, "game_data_root = '$Iso'`nkc_frame_rate = 30`n")
$r = Start-AsLauncher @() 'play'
Start-Sleep -Seconds 60
$alive = -not $r.Process.HasExited
if ($alive) { Stop-Process -Id $r.Process.Id -Force }
"play run: $(if ($alive) { 'still running after 60 s, stopped (pid ' + $r.Process.Id + ')' } else { 'ended, exit code ' + $r.Process.ExitCode })"
Copy-Item $r.Log (Join-Path $root 'work\runs\rltest_play.log') -Force

# Results.
''
'--- {install} after both runs (files, newest first) ---'
Get-ChildItem $install -Recurse -File | Where-Object { $_.FullName -notmatch '\\licenses\\' } |
  Sort-Object LastWriteTime -Descending | Select-Object -First 40 |
  ForEach-Object { "{0,10}  {1}" -f $_.Length, $_.FullName.Substring($install.Length + 1) }
''
'--- checks ---'
$saveFiles = @(Get-ChildItem $data -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notmatch '\\(cache|logs)\\' })
"prepare: exit code $($p.ExitCode) after $prepSeconds s, $($prepLines.Count) lines printed, " +
  "$(@($prepLines | Where-Object { $_ -match '^progress [0-9.]+ ' }).Count) progress lines"
"prepare: last line: $($prepLines | Select-Object -Last 1)"
"prepare: gpu.txt in {data}\cache: $(Test-Path (Join-Path $data 'cache\gpu.txt')), the build on $(if ($buildGpu -match 'RTX 4090') { 'the RTX 4090' } else { '?' })"
"saves in {data}: $($saveFiles.Count) files"
"cache in {data}\cache: $(@(Get-ChildItem (Join-Path $data 'cache') -Recurse -File -ErrorAction SilentlyContinue).Count) files"
"logs in {data}\logs: $(@(Get-ChildItem (Join-Path $data 'logs') -File).Count)"
"portable userdata used: $(Test-Path (Join-Path $install 'userdata'))"
$playLog = Get-Content $r.Log -Raw
$gameLine = ($playLog -split "`n") | Where-Object { $_ -match 'Setup: game ' } | Select-Object -First 1
"play: $($gameLine.Trim())"
"play: game from the settings file: $([bool]($gameLine -and $gameLine.Contains($Iso)))"
"play: first prompts: $((($playLog -split "`n") | Where-Object { $_ -match 'Input: now' } | Select-Object -First 1).Trim())"
"play: shader window shown: $([bool]($playLog -match 'Setup: graphics card or driver changed'))"
$outsideAfter = @(Get-Outside)
$new = @($outsideAfter | Where-Object { $outsideBefore -notcontains $_ })
"written outside {install}: $(if ($new) { $new -join '; ' } else { 'nothing' })"
