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
# PERF=1: where the CPU time goes from the script's "phase: play" on (perf is part of SteamOS; user code of our own process
# only, so no setting changes): 60 s of samples by thread and function, then 8 s with callers. Reports: runs/<name>.perf.txt
# and .callers.txt. Not for measuring speed.
if [ -n "${PERF:-}" ] && [ -n "$SCRIPT" ]; then
  (
    while kill -0 $GAME_PID 2>/dev/null; do
      L=$(find "$PKG" "$PKG/userdata-$NAME" -maxdepth 2 -name "*.log" -newermt "@$START" 2>/dev/null | grep -v "/runs/" | head -1)
      [ -n "$L" ] && grep -q "phase: play" "$L" && break
      sleep 1
    done
    P=$(pgrep -x knightscontract | head -1); [ -n "$P" ] || exit 0
    perf record -q -e cycles:u -F 497 -p "$P" -o "runs/$NAME.perf.data" -- sleep 60
    perf record -q -e cycles:u -F 97 --user-callchains --call-graph dwarf,16384 -p "$P" -o "runs/$NAME.callers.data" -- sleep 8
    while kill -0 "$P" 2>/dev/null; do sleep 1; done
    M=$(perf report -i "runs/$NAME.perf.data" --stdio --sort comm 2>/dev/null | grep -o "\[HX\] Main.*" | head -1 | sed 's/ *$//')
    { echo "== threads"; perf report -i "runs/$NAME.perf.data" --stdio --sort comm --percent-limit 0.3
      echo "== main thread ($M), % of its own time"
      timeout 60 perf report -i "runs/$NAME.perf.data" --stdio --comm "$M" --percentage relative --sort dso,sym --percent-limit 0.15
      echo "== every thread"
      timeout 60 perf report -i "runs/$NAME.perf.data" --stdio --sort comm,dso,sym --percent-limit 0.03
    } > "runs/$NAME.perf.txt" 2>&1
    timeout 200 perf report -i "runs/$NAME.callers.data" --stdio --no-inline --children --comm "$M" --percentage relative \
      --sort sym -g none --percent-limit 0.7 > "runs/$NAME.callers.txt" 2>&1
    ls -t runs/*.perf.data runs/*.callers.data | tail -n +5 | xargs -r rm -f  # the last two runs' samples stay for another look
  ) > "runs/$NAME.perf.log" 2>&1 &
  PERF_PID=$!
fi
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
[ -n "${PERF_PID:-}" ] && wait $PERF_PID
[ -n "$SCRIPT" ] && { [ $rc -eq 124 ] || [ $rc -eq 137 ]; } && echo "TIMEOUT: ended after ${TIME_LIMIT:-1200} s"
LOG=$(find "$PKG" "$PKG/userdata-$NAME" -maxdepth 2 -name "*.log" -newermt "@$START" 2>/dev/null | grep -v "/runs/" | head -1)
[ -n "$LOG" ] && cp "$LOG" "runs/$NAME.log" && echo "log: runs/$NAME.log ($LOG)"
grep -E "input_script:.*(phase|quit)|critical|FATAL|frame stats" "runs/$NAME.log" 2>/dev/null | tail -5
