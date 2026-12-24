#!/bin/bash
# Run a test script on the Steam Deck from the PC and fetch its log and snaps (Git Bash).
# Usage: tools/deck/remote_run.sh <name> <script.txt> [extra --flags...]
#   SAVE=1 starts from the package's save_fresh_profile folder (a copy of a work/saves/ folder).
#   CACHE_ROOT=<dir> a shader cache of its own (relative to the package; a new one = a cold run).
#   RUN_ENV=NAME=value one more variable for the game (e.g. MESA_SHADER_CACHE_DISABLE=true: no driver cache).
# The run is a transient user service (systemd-run --user), so it survives the SSH session ending
# (setsid nohup does not). Results land in work/runs/<name>.log and work/snaps/<name>/.
# Waits first while any game or compiler runs on the Deck (30 minutes, then exit 75). One that starts during the
# run gives OVERLAP lines: such a run is not a result. CHECK_ONLY=1 does the check alone.
# The input script is copied over each time. WAIT_STEPS x 3 s (default 400) is the run's time limit: the Deck ends the
# game itself then, even with this PC gone, and a TIMEOUT line says so: not a result either.
set -eu
cd "$(dirname "$0")/../.."
[ -f tools/deck/deck.local ] && . tools/deck/deck.local
DECK="${DECK:-deck@steamdeck}"
DEST="${DEST:-knightscontract}"
NAME="$1"; SCRIPT="$2"; shift 2
[ "$SCRIPT" = - ] || [ -f "$SCRIPT" ] || { echo "no $SCRIPT here"; exit 2; }
LIMIT=$(( ${WAIT_STEPS:-400} * 3 ))
EXTRA=$(printf ' %q' "$@")
SAVE_ENV=""
[ "${SAVE:-}" = "1" ] && SAVE_ENV="-E SAVE=\$HOME/knightscontract/save_fresh_profile"
# Before every run: nobody's game or build on the Deck, ours included (it may be the owner's). Two games at once ran
# it out of graphics memory and hung its driver (2026-12-21). By program name (15 characters at most: ours is just
# that long, with or without .exe), not by command line: a helper script that only mentions a game isn't one.
# From Forza 3's remote_run.sh; here a Deck that doesn't answer counts as busy.
OTHERS='SuperOdyssey|fifastreet|forza3(\.exe)?$|topspin|graw|clang|cc1plus|ld\.lld'
for i in $(seq 1 121); do
  # Anything started from Steam counts too, whatever it is: that is the owner with the Deck in hand.
  if procs=$(ssh -n -o ConnectTimeout=8 "$DECK" 'ps -eo comm=; { pgrep -x reaper || pgrep -f "[S]teamLaunch AppId="; } >/dev/null && echo steam-game; true') && [ -n "$procs" ]; then
    other=$(echo "$procs" | grep -E "^($OTHERS|knights|steam-game)" | sort -u | tr '\n' ' ') || true
  else
    other="no answer over SSH"
  fi
  [ -z "$other" ] && break
  [ "$i" -eq 121 ] && { echo "the Deck is busy: $other"; exit 75; }
  [ "$i" -eq 1 ] && echo "waiting for the Deck: $other"
  sleep 15
done
[ "${CHECK_ONLY:-}" = "1" ] && { echo "the Deck is free"; exit 0; }
# The run scripts and the monitor as they are here: the package on the Deck may be older, and every test run must
# have vibration off (--hid_rumble_enabled=false in run.sh, run_native.sh and prepare.sh).
scp -q tools/deck/{monitor,run,run_native,run_nested,post_input,prepare}.sh "$DECK:$DEST/tools/deck/"
[ "$SCRIPT" = - ] || scp -q "$SCRIPT" "$DECK:$DEST/$(dirname "$SCRIPT")/"
# Leftover wineserver/winedevice/xalia from the previous run in our own prefix keep ~50% of a core busy
# and skew benchmarks: kill only processes whose environment names our prefix (knightscontract-proton).
ssh "$DECK" 'for p in $(pgrep -u "$(id -u)"); do tr "\0" "\n" 2>/dev/null < /proc/$p/environ | grep -q "^STEAM_COMPAT_DATA_PATH=.*knightscontract-proton" && kill -9 $p 2>/dev/null; done; sleep 2' || true
ssh "$DECK" "cd ~/$DEST && rm -rf userdata-$NAME snaps/$NAME && \
  systemd-run --user --unit=kc-$NAME --collect --property=RuntimeMaxSec=$((LIMIT + 60)) --working-directory=\$HOME/$DEST \
    -E DISPLAY=:0 -E XDG_RUNTIME_DIR=/run/user/\$(id -u) $SAVE_ENV -E TIME_LIMIT=$LIMIT ${CACHE_ROOT:+-E CACHE_ROOT=$CACHE_ROOT} ${RUN_ENV:+-E $RUN_ENV} \
    bash -c 'tools/deck/${RUN:-run.sh} $NAME $SCRIPT$EXTRA > runs/$NAME.out 2>&1' >/dev/null && \
  end=\$((\$(date +%s) + $((LIMIT + 75)))); while [ \$(date +%s) -lt \$end ]; do systemctl --user is-active -q kc-$NAME || break; \
    o=\$(ps -eo comm= | grep -E '^($OTHERS)' | sort -u | tr '\\n' ' '); \
    [ -n \"\$o\" ] && echo \"OVERLAP \$(date +%T) \$o\"; \
    { pgrep -x reaper || pgrep -f '[S]teamLaunch AppId='; } >/dev/null && { echo \"OVERLAP \$(date +%T) a game from Steam: ours stops\"; systemctl --user stop kc-$NAME; break; }; sleep 3; done; \
  systemctl --user is-active -q kc-$NAME && { echo \"TIMEOUT: stopped kc-$NAME\"; systemctl --user stop kc-$NAME; }; \
  cat runs/$NAME.out"
mkdir -p work/runs "work/snaps/$NAME"
scp -q "$DECK:$DEST/runs/$NAME.log" "work/runs/$NAME.log" || true
scp -q "$DECK:$DEST/runs/$NAME.mon.txt" "work/runs/$NAME.mon.txt" 2>/dev/null || true
[ "${RUN_ENV:-}" = PERF=1 ] && scp -q "$DECK:$DEST/runs/$NAME."{perf.txt,callers.txt,perf.log} work/runs/ || true
scp -q -r "$DECK:$DEST/snaps/$NAME/." "work/snaps/$NAME/" 2>/dev/null || true
python -c "import glob,os;from PIL import Image;fs=glob.glob('work/snaps/$NAME/*.bmp');[(Image.open(f).save(f[:-4]+'.png'),os.remove(f)) for f in fs];print(f'snaps: {len(fs)}')"
