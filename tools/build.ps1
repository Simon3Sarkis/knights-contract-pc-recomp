# Builds KC (RelWithDebInfo), but not while both run slots are held for one timing run (queue.txt rule 6,
# coordinator 2026-12-19: compile and link load the CPU and spoil that run's numbers). Waits until they free.
# Usage: & .\tools\build.ps1 [-MaxWaitMinutes 60]
param([int]$MaxWaitMinutes = 60)
$locks = 'F:\Xbox 360 Recomps\_shared\locks'
$a = Join-Path $locks 'run.lock'; $b = Join-Path $locks 'run2.lock'
$t0 = Get-Date
function Get-Label([string]$p) {
  # The lock line without its trailing timestamp: "<game> <what> 2026-12-19T11:40:00".
  $line = (Get-Content $p -TotalCount 1 -ErrorAction SilentlyContinue) -replace '^\uFEFF', ''
  return ($line -replace '\s+\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\s*$', '').Trim()
}
while ((Test-Path $a) -and (Test-Path $b) -and (Get-Label $a) -eq (Get-Label $b)) {
  if (((Get-Date) - $t0).TotalMinutes -gt $MaxWaitMinutes) { throw "timing run still holds both slots after $MaxWaitMinutes minutes" }
  Start-Sleep -Seconds 5
}
Set-Location "F:\Xbox 360 Recomps\Knights Contract"
$d = (Resolve-Path .\devenv.bat).Path
cmd /c "`"$d`" cmake --build out/build/win-amd64-relwithdebinfo" 2>&1 |
  Select-String -Pattern "error C|error:|FAILED|Linking CXX exe" | Select-Object -Last 10 | ForEach-Object { $_.Line }
# The SDK's DLLs are copied next to the exe only when the exe links (the SDK's post-build step), so an SDK-only
# change would leave the old ones there (found 2026-12-19 18:58): copy the newer ones.
foreach ($dll in Get-ChildItem third_party\rexglue-sdk\out\win-amd64\*rd.dll) {
  $dest = Join-Path out\build\win-amd64-relwithdebinfo $dll.Name
  if ((Test-Path $dest) -and $dll.LastWriteTime -gt (Get-Item $dest).LastWriteTime) {
    Copy-Item $dll.FullName $dest -Force
    Write-Output "copied $($dll.Name)"
  }
}
