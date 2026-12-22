#!/bin/bash
# Run the native Linux build of knightscontract on the Steam Deck (no Proton), optionally with a test
# input script. Same interface as run.sh:
#   tools/deck/run_native.sh [name] [input_script.txt] [extra --flags...]
# Game files: game/ next to the binary, or a link to the Proton package's copy (GAME=<dir>, default
# ~/knightscontract/game). Saves/caches go to userdata-<name>/ (fresh per run unless SAVE=<folder>), snaps
# to snaps/<name>/, the log to runs/<name>.log. Needs a display (DISPLAY=:0).
# CACHE_ROOT=<dir> uses another shader/pipeline cache (default cache/ in the package).
set -u
cd "$(dirname "$0")/../.." || exit 1
PKG="$PWD"
NAME="${1:-play}"
SCRIPT="${2:-}"
shift $(( $# > 2 ? 2 : $# ))
[ -e game ] || ln -s "${GAME:-$HOME/knightscontract/game}" game
mkdir -p runs snaps
export DISPLAY="${DISPLAY:-:0}"
export LD_LIBRARY_PATH="$PKG${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

# Test runs have vibration off (owner, 2026-12-21): the Deck must not shake while they go. Playing without a script
# keeps the player's setting.
ARGS=()
if [ -n "$SCRIPT" ]; then
  ARGS+=(--hid_rumble_enabled=false)
  # A script that isn't there would leave the game running for ever, and so would one that never gets to its quit.
  [ -f "$SCRIPT" ] || { echo "no $SCRIPT on the Deck"; exit 2; }
  UD="$PKG/userdata-$NAME"
  [ -e "$UD" ] && { echo "$UD exists; pick another name"; exit 1; }
  mkdir -p "$UD" "snaps/$NAME"
  [ -n "${SAVE:-}" ] && cp -r "$SAVE"/. "$UD"/
  ARGS+=("--input_script=$PKG/$SCRIPT" "--user_data_root=$UD" "--cache_root=${CACHE_ROOT:-$PKG/cache}"
         "--input_script_snap_dir=$PKG/snaps/$NAME")
fi
echo "run $NAME (native): $(date +%T)"
rm -f "runs/$NAME.mon.txt"
# NO_MONITOR=1: skip the thread monitor (its /proc reads every few s can stall the game).
[ -z "${NO_MONITOR:-}" ] && bash tools/deck/monitor.sh "runs/$NAME.mon.txt" 4 &
# Keys, clicks and window sizes from the script (snaps called do_...): only on a display of its own (run_nested.sh).
[ -n "$SCRIPT" ] && grep -q "snap do_" "$SCRIPT" && bash tools/deck/post_input.sh "$NAME" > "runs/$NAME.post.txt" 2>&1 &
START=$(date +%s)
LIMIT=(); [ -n "$SCRIPT" ] && LIMIT=(timeout -k 10 "${TIME_LIMIT:-1200}")
"${LIMIT[@]}" "$PKG/knightscontract" "${ARGS[@]}" "$@" > "runs/$NAME.stdout.txt" 2>&1 &
GAME_PID=$!
# A wait for a screen that never came: the run is not where its checks are. End it now instead of playing on.
LOST=""
if [ -n "$SCRIPT" ]; then
  while kill -0 $GAME_PID 2>/dev/null; do
    L=$(find "$PKG" "$PKG/userdata-$NAME" -maxdepth 2 -name "*.log" -newermt "@$START" 2>/dev/null | grep -v "/runs/" | head -1)
    [ -n "$L" ] && grep -q "input_script: .*TIMED OUT" "$L" && { LOST=1; kill $GAME_PID; break; }
    sleep 2
  done
fi
wait $GAME_PID; rc=$?; [ -n "$LOST" ] && echo "NOT IN ITS SCENE: $NAME"; echo "exit $rc at $(date +%T)"
[ -n "$SCRIPT" ] && { [ $rc -eq 124 ] || [ $rc -eq 137 ]; } && echo "TIMEOUT: ended after ${TIME_LIMIT:-1200} s"
LOG=$(find "$PKG" "$PKG/userdata-$NAME" -maxdepth 2 -name "*.log" -newermt "@$START" 2>/dev/null | grep -v "/runs/" | head -1)
[ -n "$LOG" ] && cp "$LOG" "runs/$NAME.log" && echo "log: runs/$NAME.log ($LOG)"
grep -E "input_script:.*(phase|quit)|critical|FATAL|frame stats" "runs/$NAME.log" 2>/dev/null | tail -5
