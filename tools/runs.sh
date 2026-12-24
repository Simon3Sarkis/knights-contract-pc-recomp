#!/bin/bash
# Game runs one after another through the PC's shared queue: Top Spin 3's work/pc.py (read its head), hidden only
# (ORDER.md, 2026-12-23 evening). It waits for the owner's programs and the other projects, and gives way to them.
#   tools/runs.sh <list file>     lines: kind  name  script  max-minutes  game arguments...      CHECK=1: only looks at the list
#   m = measured (measure_pc.ps1, alone), r = run_script.ps1 (alone), s = run_script.ps1 with --share, beside other projects'
#   checks: menus, pictures, text; never speed; 9 minutes at most, and a minute's pause after each. The first argument "bin=work/bins/<name>" is needed: a copy of a build
#   (tools/freeze_build.sh) that knows the hidden switch, so that a new build doesn't change the runs that wait.
# Each run starts from the after_create save, silent, without vibration, and ends with one "RUN <name> rc=<n>" line.
# 0 = came to its end. 76 = gave way: started again under a new name, up to 5 times. 78 = NOT IN ITS SCENE, or ended early.
# 72, 73, 74, 75, 79 = this PC, no queue, waited too long, the graphics card: the list stops. None of these is a result.
cd "$(dirname "$0")/.." || exit 2
ROOT_W="$(pwd -W)"; SH="$ROOT_W/../_shared"; PCPY="$ROOT_W/../Top Spin 3/work/pc.py"; HIDDEN="--test_run_hidden=true"
export PC_QUEUE="$SH/pc" MAXWAITMIN="${MAXWAITMIN:-1200}"
[ "$(python "$PCPY" hidden 2>/dev/null | tr -d '\r')" = "$HIDDEN" ] || { echo "pc.py is gone or has another hidden switch: nothing started"; exit 72; }
bad=0; list=()
while read -r kind name script minutes args; do
  [ -z "$kind" ] || [ "${kind#\#}" != "$kind" ] && continue
  e=""
  case "$kind" in m|r|s) ;; *) e="kind $kind";; esac
  [[ $name =~ ^[A-Za-z0-9_]+$ ]] || e="the name has to be letters, digits and _"
  [[ $minutes =~ ^([2-9]|[12][0-9]|30)$ ]] || e="minutes: 2 to 30"
  [ -f "tests/input/$script" ] || e="no tests/input/$script"
  [ "$kind" = s ] && [[ $minutes =~ ^[0-9]+$ ]] && [ "$minutes" -gt 9 ] && e="a shared run has 9 minutes at most"
  case "$args" in *aff=*) e="aff= doesn't work in the shared queue: it puts the game back on its processors every 2 s";; esac
  bin="${args%% *}"; case "$bin" in bin=*) bin="${bin#bin=}";; *) e="bin=work/bins/<name> is needed";; esac
  [ -n "$e" ] || [ -f "$bin/knightscontract.exe" ] || e="no $bin"
  [ -n "$e" ] || grep -qa test_run_hidden "$bin"/*.dll "$bin"/*.exe || e="$bin doesn't know $HIDDEN"
  [ -n "$e" ] && { echo "$name: $e"; bad=1; continue; }
  list+=("$kind|$name|$script|$minutes|$bin|${args#* }")
done < "$1"
[ $bad -ne 0 ] && { echo "nothing started: $1 has mistakes"; exit 2; }
[ -n "$CHECK" ] && { printf '%s\n' "${list[@]}"; exit 0; }
fail=0
for spec in "${list[@]}"; do
  IFS='|' read -r kind name script minutes bin args <<< "$spec"
  tool=run_script.ps1; share=(); [ "$kind" = m ] && tool=measure_pc.ps1; [ "$kind" = s ] && share=(--share)
  for try in 1 2 3 4 5; do
    # An agreed quiet block (PC_BLOCK=HH:MM): pc.py looks at the end of the block only when it is called, so it may not wait longer than that.
    # END_BY="2026-12-24 02:50": the same for a list beside others that has to be over by then.
    if [ -n "${PC_BLOCK:-}${END_BY:-}" ]; then
      left=$(( ($(date -d "${PC_BLOCK:-$END_BY}" +%s) - $(date +%s)) / 60 - minutes ))
      [ $left -lt 0 ] && { echo "$name: no time left before ${PC_BLOCK:-$END_BY}"; exit 75; }
      export MAXWAITMIN=$left
    fi
    n="$name"; k=1; while [ -e "work/userdata/$n" ] || [ -e "work/runs/$n.log" ]; do k=$((k+1)); n="${name}_$k"; done
    # The switch stands on the command line too: pc.py looks for it there. Everything else goes through KC_ARGS.
    KC_ARGS="$args --audio_mute=true --hid_rumble_enabled=false" python "$PCPY" run --label "$n" --minutes "$minutes" "${share[@]}" -- \
      powershell -NoProfile -ExecutionPolicy Bypass -File "$ROOT_W/tools/$tool" -Script "$ROOT_W/tests/input/$script" -Name "$n" \
      -Save "$ROOT_W/work/saves/after_create" -Timeout $((minutes*60-60)) -BinDir "$ROOT_W/$bin" -GameArgs $HIDDEN < /dev/null
    rc=$?; echo "RUN $n rc=$rc"
    case $rc in 72|73|74|75|79) echo "the list stops here"; exit $rc;; esac
    [ $rc -eq 76 ] || break
  done
  [ $rc -eq 0 ] || fail=1
  [ "$kind" = s ] && sleep "${SEAT_PAUSE:-60}"  # the other ports' turn (ORDER.md, 2026-12-23 21:58)
done
exit $fail
