#!/bin/bash
# Game runs one after another, each through _shared/game_run.ps1 (it waits for FIFA Street 3 / Mario Odyssey and
# the owner, and gives way to them). A run that gave way (76) is started again under a new name, up to 10 times.
#   tools/runs.sh <list file>     lines: m|r  name  script  max-minutes  game arguments...
#   m = measured (measure_pc.ps1, -Timing), r = run_script.ps1 (alone), s = the same with -Share: beside another
#   port's shared run, for menu, picture and text checks only (rules: _shared/ORDER.md, 2026-12-22 03:10). "aff=0xFF" as the first argument pins an m run,
#   then "bin=work/bins/<name>" runs a copy of a build (tools/freeze_build.sh) instead of the build folder.
# 78 = NOT IN ITS SCENE: a screen the script waits for never came, stopped at once; it counts for nothing.
# Each run starts from the after_create save. Ends with one "RUN <name> rc=<n>" line per run.
cd "$(dirname "$0")/.." || exit 2
ROOT_W="$(pwd -W)"
while read -r kind name script minutes args; do
  [ -z "$kind" ] || [ "${kind#\#}" != "$kind" ] && continue
  aff=""; case "$args" in aff=*) aff="-Affinity ${args%% *}"; aff="${aff/aff=/}"; args="${args#* }";; esac
  bin=""; case "$args" in bin=*) bin="${args%% *}"; bin="-BinDir ${bin#bin=}"; args="${args#* }";; esac
  tool=run_script.ps1; timing=(); [ "$kind" = m ] && { tool=measure_pc.ps1; timing=(-Timing); }; [ "$kind" = s ] && timing=(-Share)
  for try in 1 2 3 4 5 6 7 8 9 10; do
    n="$name"; k=1; while [ -e "work/userdata/$n" ]; do k=$((k+1)); n="${name}_$k"; done
    cmd="powershell -NoProfile -ExecutionPolicy Bypass -File \"$ROOT_W/tools/$tool\" -Script \"tests/input/$script\" -Name $n -Save work/saves/after_create -Timeout $((minutes*60-20)) $aff $bin -GameArgs \"$args\""
    powershell -NoProfile -ExecutionPolicy Bypass -File "F:\Xbox 360 Recomps\_shared\game_run.ps1" -Label "Knights Contract: $n" "${timing[@]}" -MaxMinutes "$minutes" -MaxWaitMinutes "${MAX_WAIT:-1200}" -Command "$cmd" < /dev/null
    rc=$?; echo "RUN $n rc=$rc"
    [ $rc -eq 76 ] || break
  done
done < "$1"
