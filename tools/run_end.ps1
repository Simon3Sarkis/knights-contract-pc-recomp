# How did a test run end? 0 = the script's own quit is in the log, or the game closed by itself after the script chose Quit to
# Desktop ("own: Quit to Desktop, Yes"); 78 = neither: a crash or an early end is no result.
function Get-RunEnd {
  param([string]$LogPath, $ExitCode)
  $lines = @(Select-String -Path $LogPath -Pattern 'input_script:' -ErrorAction SilentlyContinue | ForEach-Object Line)
  $quit = @($lines | Where-Object { $_ -match 'input_script: .*\): quit' }).Count -gt 0
  $own = @($lines | Select-Object -Last 3 | Where-Object { $_ -match 'own: Quit to Desktop, Yes' }).Count -gt 0
  if ($quit -and ($null -eq $ExitCode -or $ExitCode -ge 0)) { return 0 }
  if ($own -and $ExitCode -eq 0) { return 0 }
  Write-Host "ENDED EARLY: the script's quit is $(if ($quit) { '' } else { 'not ' })in the log, exit code $ExitCode"
  return 78
}
