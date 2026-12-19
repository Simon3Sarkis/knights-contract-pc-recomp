# Runs a test script block under the shared run lock (_shared\locks\run.lock, Round 2 rule): waits until
# the lock is free and no other project's game runs (GRAW, GRAW 2, Top Spin 3, Forza 3, by path), takes
# the lock, runs, and removes the lock afterwards, also on failure.
# Usage: & .\tools\with_run_lock.ps1 -What "installer test" -Run { ... } [-MaxWaitMinutes 120]
param([Parameter(Mandatory = $true)][string]$What, [Parameter(Mandatory = $true)][scriptblock]$Run,
      [int]$MaxWaitMinutes = 120)
$lock = 'F:\Xbox 360 Recomps\_shared\locks\run.lock'
function Get-OtherGames {
  Get-Process | Where-Object {
    $_.Path -and ($_.Path -like 'F:\Xbox 360 Recomps\GRAW\*' -or $_.Path -like 'F:\Xbox 360 Recomps\GRAW2\*' -or
                  $_.Path -like 'F:\Xbox 360 Recomps\Top Spin 3\*' -or $_.Path -like 'I:\Xbox 360 Recomp\*') -and
    $_.ProcessName -match 'graw|topspin|top_spin|forza'
  }
}
$t0 = Get-Date
while ($true) {
  if (-not (Test-Path $lock) -and -not (Get-OtherGames)) {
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
"lock taken $(Get-Date -Format 'HH:mm:ss') after $([int]((Get-Date) - $t0).TotalSeconds) s wait"
try { & $Run } finally { Remove-Item $lock -Force -ErrorAction SilentlyContinue; "lock released $(Get-Date -Format 'HH:mm:ss')" }
