#!/bin/bash
# Steam shortcut target (add it as a non-Steam game, so gamescope treats the game as the focused one).
# Launched from Steam it starts knightscontract.exe under Proton (run.sh). For test runs driven over SSH: write
# "<name> <script.txt> [extra --flags...]" to steam_next_run in the package folder (SAVE=1 on its own first
# line to start from save_fresh_profile), then launch the shortcut; the file is used once and removed.
cd "$(dirname "$(readlink -f "$0")")/../.." || exit 1
if [ -f steam_next_run ]; then
  mapfile -t LINES < steam_next_run
  rm -f steam_next_run
  if [ "${LINES[0]}" = "SAVE=1" ]; then
    export SAVE="$HOME/knightscontract/save_fresh_profile"
    LINES=("${LINES[@]:1}")
  fi
  read -r -a ARGS <<< "${LINES[0]}"
  exec bash tools/deck/run.sh "${ARGS[@]}" > "runs/${ARGS[0]}.out" 2>&1
fi
exec bash tools/deck/run.sh play
