# Runs a test script block under the shared run slots (_shared\locks\run.lock and run2.lock) with the fair
# queue (_shared\locks\queue.txt, coordinator 2026-12-19; second slot 08:10): while waiting it keeps
# wait\knightscontract.txt; it takes a slot only when no other wait file is older than ours (wait files older
# than 60 min are stale). -Slots 1 (picture, menu, input, function checks) takes whichever slot is free,
# run.lock first; -Slots 2 (timing: frame time, stutter, stopwatch speed) waits until both are free and no
# other project's game runs, then takes both. It deletes its wait file when it takes the slot(s) and removes
# them afterwards, also on failure. At most 2 runs per hold (rule 5). A second call right after a release
# queues again behind anyone already waiting (rule 4).
# -Since keeps an earlier wait start (a re-queued batch that was already waiting from then).
# Usage: & .\tools\with_run_lock.ps1 -What "installer test" -Run { ... } [-Slots 1|2] [-MaxWaitMinutes 120]
param([Parameter(Mandatory = $true)][string]$What, [Parameter(Mandatory = $true)][scriptblock]$Run,
      [ValidateSet(1, 2)][int]$Slots = 1, [int]$MaxWaitMinutes = 120, [Nullable[datetime]]$Since = $null)
$locks = 'F:\Xbox 360 Recomps\_shared\locks'
$slotFiles = @((Join-Path $locks 'run.lock'), (Join-Path $locks 'run2.lock'))
$waitDir = Join-Path $locks 'wait'
$mine = Join-Path $waitDir 'knightscontract.txt'
function Get-OtherGames {
  Get-Process | Where-Object {
    $_.Path -and ($_.Path -like 'F:\Xbox 360 Recomps\GRAW\*' -or $_.Path -like 'F:\Xbox 360 Recomps\GRAW2\*' -or
                  $_.Path -like 'F:\Xbox 360 Recomps\Top Spin 3\*' -or $_.Path -like 'I:\Xbox 360 Recomp\*') -and
    $_.ProcessName -match 'graw|topspin|top_spin|forza'
  }
}
# The time a wait file started: the earlier of its creation and last write (a waiter may rewrite its line).
function Get-WaitStart([System.IO.FileInfo]$f) {
  if ($f.CreationTime -lt $f.LastWriteTime) { $f.CreationTime } else { $f.LastWriteTime }
}
function Test-OlderWaiter([datetime]$since) {
  $now = Get-Date
  foreach ($f in Get-ChildItem $waitDir -Filter '*.txt' -File -ErrorAction SilentlyContinue) {
    if ($f.FullName -eq $mine) { continue }
    $start = Get-WaitStart $f
    if (($now - $start).TotalMinutes -gt 60) { continue }  # stale (rule 5)
    if ($start -lt $since) { return $true }
  }
  return $false
}
function New-Slot([string]$path, [string]$line) {
  try {
    $stream = [System.IO.File]::Open($path, 'CreateNew', 'Write')
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($line)
    $stream.Write($bytes, 0, $bytes.Length); $stream.Close()
    return $true
  } catch { return $false }  # someone else took it first
}

New-Item -ItemType Directory -Force $waitDir | Out-Null
$t0 = Get-Date
$start = if ($Since) { [datetime]$Since } else { $t0 }
Remove-Item $mine -Force -ErrorAction SilentlyContinue  # a fresh file
Set-Content -Path $mine -Value "Knights Contract $What, waiting since $(Get-Date $start -Format 'yyyy-MM-ddTHH:mm:ss')" -Encoding utf8
(Get-Item $mine).CreationTime = $start  # Windows may give a recreated file its old creation time
$myStart = Get-WaitStart (Get-Item $mine)
$taken = @()
try {
  while ($true) {
    if (-not (Test-OlderWaiter $myStart)) {
      $line = "Knights Contract $What $(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss')`n"
      if ($Slots -eq 2) {
        if (-not (Test-Path $slotFiles[0]) -and -not (Test-Path $slotFiles[1]) -and -not (Get-OtherGames)) {
          if (New-Slot $slotFiles[0] $line) {
            if (New-Slot $slotFiles[1] $line) { $taken = $slotFiles; break }
            Remove-Item $slotFiles[0] -Force -ErrorAction SilentlyContinue  # the other slot went first: retry
          }
        }
      } else {
        foreach ($s in $slotFiles) {
          if (-not (Test-Path $s) -and (New-Slot $s $line)) { $taken = @($s); break }
        }
        if ($taken.Count) { break }
      }
    }
    if (((Get-Date) - $t0).TotalMinutes -gt $MaxWaitMinutes) { throw "run slot busy for $MaxWaitMinutes minutes" }
    Start-Sleep -Milliseconds 3000
  }
} finally {
  Remove-Item $mine -Force -ErrorAction SilentlyContinue  # taken (rule 2), or given up
}
"lock taken $(Get-Date -Format 'HH:mm:ss') ($(($taken | ForEach-Object { Split-Path $_ -Leaf }) -join ' + ')) after $([int]((Get-Date) - $t0).TotalSeconds) s wait"
try { & $Run } finally { foreach ($s in $taken) { Remove-Item $s -Force -ErrorAction SilentlyContinue }; "lock released $(Get-Date -Format 'HH:mm:ss')" }
