#!/bin/bash
# RecompLauncher's setup step on the Steam Deck (recomplauncher.json `prepare`): knightscontract.exe
# --kc_prepare=true with the launcher's variables and a data folder of its own (rldata-<name>, new = cold),
# its stdout as the launcher reads it in runs/<name>.prepare.txt, its time and exit code at the end.
# Usage (on the Deck, from the package folder): tools/deck/prepare.sh <name> [ignored] [extra --flags...]
# From the PC: RUN=prepare.sh tools/deck/remote_run.sh <name> - [extra --flags...]
set -u
cd "$(dirname "$0")/../.." || exit 1
PKG="$PWD"
NAME="${1:-prepare}"
shift $(( $# > 2 ? 2 : $# ))

STEAM_ROOT="${STEAM_ROOT:-$HOME/.local/share/Steam}"
PROTON="${PROTON:-$STEAM_ROOT/steamapps/common/Proton - Experimental/proton}"
[ -x "$PROTON" ] || { echo "Proton not found at $PROTON (set PROTON=...)"; exit 1; }
export STEAM_COMPAT_CLIENT_INSTALL_PATH="$STEAM_ROOT"
export STEAM_COMPAT_DATA_PATH="${STEAM_COMPAT_DATA_PATH:-$HOME/.local/share/knightscontract-proton}"
export DISPLAY="${DISPLAY:-:0}"
winpath() { echo "Z:$(echo "$1" | sed 's|/|\\|g')"; }

DATA="$PKG/rldata-$NAME"
[ -e "$DATA" ] && { echo "$DATA exists; pick another name"; exit 1; }
mkdir -p "$DATA" runs
export RECOMPLAUNCHER=1 RECOMPLAUNCHER_VERSION=0.0.0-test RECOMPLAUNCHER_DATA="$(winpath "$DATA")"
BEFORE=$(ls -1 logs 2>/dev/null)
echo "prepare $NAME: $(date +%T)"
START=$(date +%s)
"$PROTON" run "$PKG/knightscontract.exe" --kc_prepare=true --hid_rumble_enabled=false "--game_data_root=$(winpath "$PKG/game")" "$@" \
  > "runs/$NAME.prepare.txt" 2> "runs/$NAME.proton.txt"
CODE=$?
echo "exit $CODE after $(( $(date +%s) - START )) s at $(date +%T)"
echo "printed: $(wc -l < "runs/$NAME.prepare.txt") lines, last: $(tail -1 "runs/$NAME.prepare.txt")"
echo "gpu.txt: $(cat "$DATA/cache/gpu.txt" 2>/dev/null || echo missing)"
# The build's own log (the child run): copied as runs/<name>.log.
for f in $(ls -1t logs/*.log 2>/dev/null); do
  echo "$BEFORE" | grep -qx "$(basename "$f")" && continue
  grep -q "build_shaders: done\|build_shaders: failed" "$f" && cp "$f" "runs/$NAME.log" && echo "log: runs/$NAME.log" && break
done
