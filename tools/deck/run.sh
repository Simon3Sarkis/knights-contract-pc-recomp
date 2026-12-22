#!/bin/bash
# Run knightscontract.exe on the Steam Deck under Proton, optionally with a test input script.
# Usage (on the Deck, from the package folder):
#   tools/deck/run.sh [name] [input_script.txt] [extra --flags...]
# Without an input script it just starts the game. With one, saves/caches go to userdata-<name>/ (fresh
# per run unless SAVE=<folder> is given), in-game snaps to snaps/<name>/, and the log is copied to
# runs/<name>.log. CACHE_ROOT=<dir> (relative to the package) for a cache of its own, e.g. a cold run.
# Needs a display: run from Desktop Mode (DISPLAY=:0) or via a Steam shortcut.
# Proton: PROTON=<path to the proton script>, default Proton - Experimental.
set -u
cd "$(dirname "$0")/../.." || exit 1
PKG="$PWD"
NAME="${1:-play}"
SCRIPT="${2:-}"
shift $(( $# > 2 ? 2 : $# ))

STEAM_ROOT="${STEAM_ROOT:-$HOME/.local/share/Steam}"
PROTON="${PROTON:-$STEAM_ROOT/steamapps/common/Proton - Experimental/proton}"
[ -x "$PROTON" ] || { echo "Proton not found at $PROTON (set PROTON=...)"; exit 1; }
export STEAM_COMPAT_CLIENT_INSTALL_PATH="$STEAM_ROOT"
export STEAM_COMPAT_DATA_PATH="${STEAM_COMPAT_DATA_PATH:-$HOME/.local/share/knightscontract-proton}"
mkdir -p "$STEAM_COMPAT_DATA_PATH" runs snaps
export DISPLAY="${DISPLAY:-:0}"

winpath() { echo "Z:$(echo "$1" | sed 's|/|\\|g')"; }

# Test runs have vibration off (owner, 2026-12-21): the Deck must not shake while they go. Playing without a script
# keeps the player's setting.
ARGS=()
if [ -n "$SCRIPT" ]; then
  ARGS+=(--hid_rumble_enabled=false)
  # A script that isn't there would leave the game running for ever, and so would one that never gets to its quit.
  [ -f "$SCRIPT" ] || { echo "no $SCRIPT on the Deck"; exit 2; }
  UD="$PKG/userdata-$NAME"
  [ -e "$UD" ] && { echo "$UD exists; pick another name"; exit 1; }
  mkdir -p "$UD" "snaps/$NAME" "$PKG/${CACHE_ROOT:-cache}"
  [ -n "${SAVE:-}" ] && cp -r "$SAVE"/. "$UD"/
  ARGS+=("--input_script=$(winpath "$PKG/$SCRIPT")" "--user_data_root=$(winpath "$UD")"
         "--cache_root=$(winpath "$PKG/${CACHE_ROOT:-cache}")" "--input_script_snap_dir=$(winpath "$PKG/snaps/$NAME")")
fi
BEFORE=$(ls -1 logs 2>/dev/null)
echo "run $NAME: $(date +%T)"
rm -f "runs/$NAME.mon.txt"
# NO_MONITOR=1: skip the thread monitor (its /proc reads every few s can stall the game).
[ -z "${NO_MONITOR:-}" ] && bash tools/deck/monitor.sh "runs/$NAME.mon.txt" 4 &
LIMIT=(); [ -n "$SCRIPT" ] && LIMIT=(timeout -k 10 "${TIME_LIMIT:-1200}")
"${LIMIT[@]}" "$PROTON" run "$PKG/knightscontract.exe" "${ARGS[@]}" "$@" > "runs/$NAME.proton.txt" 2>&1
rc=$?; echo "exit $rc at $(date +%T)"
[ -n "$SCRIPT" ] && { [ $rc -eq 124 ] || [ $rc -eq 137 ]; } && echo "TIMEOUT: ended after ${TIME_LIMIT:-1200} s"
LOG=$(ls -1t logs/*.log 2>/dev/null | head -1)
[ -n "$LOG" ] && cp "$LOG" "runs/$NAME.log" && echo "log: runs/$NAME.log"
grep -E "input_script:.*(phase|quit)|critical|FATAL|frame stats" "runs/$NAME.log" 2>/dev/null | tail -5
