# Runs a test script block under the shared run lock (_shared\locks\run.lock) with the fair queue
# (_shared\locks\queue.txt, coordinator 2026-12-19 06:27): while waiting it keeps wait\knightscontract.txt;
# it takes the lock only when the lock is free, no other project's game runs (GRAW, GRAW 2, Top Spin 3,
# Forza 3, by path) and no other wait file is older than ours (wait files older than 60 min are stale);
# it deletes its wait file when it takes the lock and removes the lock afterwards, also on failure.
# A second call right after a release queues again behind anyone already waiting (rule 4).
# Usage: & .\tools\with_run_lock.ps1 -What "installer test" -Run { ... } [-MaxWaitMinutes 120]
param([Parameter(Mandatory = $true)][string]$What, [Parameter(Mandatory = $true)][scriptblock]$Run,
      [int]$MaxWaitMinutes = 120)
$locks = 'F:\Xbox 360 Recomps\_shared\locks'
$lock = Join-Path $locks 'run.lock'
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

New-Item -ItemType Directory -Force $waitDir | Out-Null
$t0 = Get-Date
Remove-Item $mine -Force -ErrorAction SilentlyContinue  # a fresh file, so its creation time is now
Set-Content -Path $mine -Value "Knights Contract $What, waiting since $(Get-Date $t0 -Format 'yyyy-MM-ddTHH:mm:ss')" -Encoding utf8
(Get-Item $mine).CreationTime = $t0  # Windows may give a recreated file its old creation time
$myStart = Get-WaitStart (Get-Item $mine)
try {
  while ($true) {
    if (-not (Test-Path $lock) -and -not (Test-OlderWaiter $myStart) -and -not (Get-OtherGames)) {
      try {
        $stream = [System.IO.File]::Open($lock, 'CreateNew', 'Write')
        $bytes = [System.Text.Encoding]::UTF8.GetBytes("Knights Contract $What $(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss')`n")
        $stream.Write($bytes, 0, $bytes.Length); $stream.Close()
        break
      } catch { }  # someone else took it first
    }
    if (((Get-Date) - $t0).TotalMinutes -gt $MaxWaitMinutes) { throw "run lock busy for $MaxWaitMinutes minutes" }
    Start-Sleep -Milliseconds 3000
  }
} finally {
  Remove-Item $mine -Force -ErrorAction SilentlyContinue  # taken (rule 3), or given up
}
"lock taken $(Get-Date -Format 'HH:mm:ss') after $([int]((Get-Date) - $t0).TotalSeconds) s wait"
try { & $Run } finally { Remove-Item $lock -Force -ErrorAction SilentlyContinue; "lock released $(Get-Date -Format 'HH:mm:ss')" }
