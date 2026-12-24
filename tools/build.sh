#!/bin/bash
# The Windows build, in turn with GRAW, GRAW 2 and Forza 3 (ORDER.md, 2026-12-23 20:10). In the background.
#   tools/build.sh <label> [more arguments for cmake --build]     log: work/lists/<label>.log
# To stop one: tools/build_stop.sh <label>. Stopping this script alone leaves its python alive, which builds later on its own.
# Exit 0 only if ninja itself said how it ended: a command that never started also ends with 0.
cd "$(dirname "$0")/.." || exit 2
L="$1"; shift; LOG="work/lists/$L.log"; mkdir -p work/lists
for try in 1 2 3 4 5 6 7 8; do  # 76 = gave way to the owner's programs or another game: queue again, ninja goes on where it stopped
  MSYS2_ARG_CONV_EXCL='*' python "F:/Xbox 360 Recomps/_shared/build_turn.py" --label "$L" -- cmd /c "$(cygpath -w "$PWD/tools/build_win.bat")" "$@" > "$LOG" 2>&1
  rc=$?; [ $rc -eq 76 ] || break
  echo "$(date +%T) $L gave way (try $try)"; sleep 5
done
grep -aq "kc build: cmake rc=0" "$LOG" || { [ $rc -eq 0 ] && rc=1; }
grep -a "error:\|FAILED:\|pc.py: .*exit\|kc build:" "$LOG" | tail -15 | cut -c1-240; echo "BUILD $L rc=$rc"; exit $rc
