#!/bin/bash
# One native Deck run under _shared/locks/deck.lock (shared by all the ports): waits for the lock (3 hours at most,
# then 75), runs remote_run.sh with the native package and the fresh save, and gives the lock back at the end.
#   tools/deck/locked_run.sh <name> <tests/input/x.txt> <minutes> [--flags...]   (in the background)
#   RUN=run_nested.sh gives the game a display of its own (1280x800) for keys and clicks (post_input.sh); not for timing.
#   DECK_HELD=1: turn.sh holds the lock for the whole turn already.
#   PUSH=1 copies the package (dist/knightscontract-deck-linux) to the Deck first, under the same lock.
# A run with OVERLAP lines (someone else's game started on the Deck meanwhile) ends with 76: not a result;
# 77 = over its time limit and stopped, 1 = the script never got to its quit.
cd "$(dirname "$0")/../.." || exit 2
LOCK="$(pwd)/../_shared/locks/deck.lock"; NAME="$1"; SCRIPT="$2"; MIN="$3"; shift 3
T0=$(date +%s); last=""
if [ "${DECK_HELD:-}" != 1 ]; then
sleep 6  # others waiting get the lock first, between two runs of a list
until ( set -o noclobber; echo "Knights Contract $NAME, pid $$ $(date +%d_%H:%M), $MIN min" > "$LOCK" ) 2>/dev/null; do
  now="$(cat "$LOCK" 2>/dev/null)"; [ "$now" != "$last" ] && echo "$(date +%T) waiting: $now"; last="$now"
  [ $(( $(date +%s) - T0 )) -gt 10800 ] && { echo "gave up waiting"; exit 75; }
  sleep 2
done
trap 'rm -f "$LOCK"' EXIT INT TERM
fi
echo "$(date +%T) start $NAME"
if [ "${PUSH:-}" = 1 ]; then
  CHECK_ONLY=1 bash tools/deck/remote_run.sh check - || exit $?
  bash tools/deck/push_native.sh > work/runs/push.txt 2>&1 || { echo "push failed"; tail -3 work/runs/push.txt; exit 1; }
fi
OUT="work/runs/$NAME.remote.txt"; mkdir -p work/runs
SAVE="${SAVE:-1}" RUN="${RUN:-run_native.sh}" DEST=knightscontract-native WAIT_STEPS=$((MIN * 20)) \
  bash tools/deck/remote_run.sh "$NAME" "$SCRIPT" "$@" > "$OUT" 2>&1
rc=$?; tail -8 "$OUT"
grep -q "^OVERLAP" "$OUT" && rc=76
grep -q "^TIMEOUT" "$OUT" && rc=77
grep -q "^NOT IN ITS SCENE" "$OUT" && rc=78  # a screen the script waits for never came
# Never got to its end, unless the end was the game's own Quit to Desktop ("own: Quit to Desktop, Yes") and it closed cleanly.
if [ $rc -eq 0 ] && ! grep -q "input_script:.*: quit" "work/runs/$NAME.log" 2>/dev/null; then
  grep -q "^exit 0" "$OUT" && grep "input_script:" "work/runs/$NAME.log" | tail -3 | grep -q "own: Quit to Desktop, Yes" || rc=1
fi
echo "$(date +%T) RUN $NAME rc=$rc"; exit $rc
