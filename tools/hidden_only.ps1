# Owner, 2026-12-23: no game window, sound, focus or real controller on the owner's PC in a test run. Dot-sourced by every
# script that starts a game: it goes on only inside a hidden run of the shared queue, which tools/runs.sh starts
# (Top Spin 3's work/pc.py gives the run a desktop that is never shown and sets REX_TEST_RUN_HIDDEN).
#   . tools\hidden_only.ps1; Assert-HiddenRun -Bin <folder with the exe> [-GameArgs $a]     -NoHiddenMode: a program that has none
function Assert-HiddenRun {
  param([string]$Bin = '', [string[]]$GameArgs = @(), [string]$NoHiddenMode = '')
  if ($NoHiddenMode) { "refused: $NoHiddenMode would show a window on the owner's PC. It waits for a time the owner chooses (PLAN.md, 'Needs a visible window')"; exit 72 }
  if ($env:REX_TEST_RUN_HIDDEN -ne '1') { "refused: game runs only hidden and through tools/runs.sh (ORDER.md, 2026-12-23 evening)"; exit 72 }
  if ((($GameArgs -join ' ') -split '\s+') -notcontains '--test_run_hidden=true') { 'refused: --test_run_hidden=true is not among the game''s arguments'; exit 72 }
  # A build that doesn't know the switch would ignore it and show its window.
  $known = Get-ChildItem $Bin -Filter *.dll | Where-Object { [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($_.FullName)).Contains('test_run_hidden') }
  if (-not $known) { "refused: the build in $Bin doesn't know --test_run_hidden"; exit 72 }
}
