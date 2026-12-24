#!/bin/bash
# Linux build in WSL (/root/kc) and the Deck package, copied to dist/knightscontract-deck-linux. Same rules as
# _shared/light_build.sh: one build at a time (build.lock, held for the whole build), not during a quiet lock or a
# timing run, 30 minutes of waiting behind an open FIFA Street 3 / Mario Odyssey, lowest priority. After GRAW's
# script of the same name. Run it in the background. Then tools/deck/push_native.sh copies the package to the Deck.
cd "$(dirname "$0")/.." || exit 2
L="$(pwd)/../_shared/locks"; B="$L/build.lock"; T0=$(date +%s)
busy() {
  ls "$L"/quiet-*.lock >/dev/null 2>&1 && return 0
  [ -e "$L/timing.lock" ] && return 0
  [ $(( $(date +%s) - T0 )) -gt 1800 ] && return 1
  tasklist //FO CSV //NH 2>/dev/null | grep -i -q -E '"(SuperOdysseyRecomp|fifastreet3)[^"]*\.exe"' &&
    powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$L/../other_game.ps1")" >/dev/null
}
while :; do
  if ! busy && ( set -o noclobber; echo "Knights Contract-Linux $$ $(date +%d_%H:%M)" > "$B" ) 2>/dev/null; then break; fi
  [ $(( $(date +%s) - T0 )) -gt 5400 ] && { echo "gave up waiting"; exit 75; }
  sleep 20
done
trap 'rm -f "$B"' EXIT INT TERM
echo "build start $(date +%T)"
export MSYS_NO_PATHCONV=1
wsl.exe -d Ubuntu-24.04 -u root -- bash -c 'set -e
  bash "/mnt/f/Xbox 360 Recomps/Knights Contract/tools/wsl_sync.sh"
  cd /root/kc
  find tools -name "*.sh" -exec sed -i "s/\r$//" {} +
  # Always: a folder configured before keeps the flags it had, whatever the preset says now.
  nice -n 19 cmake --preset linux-amd64-relwithdebinfo
  for v in C CXX; do
    grep -q "^CMAKE_${v}_FLAGS:.*-march=x86-64-v3" out/build/linux-amd64-relwithdebinfo/CMakeCache.txt || { echo "$v is not configured for x86-64-v3"; exit 1; }
  done
  nice -n 19 cmake --build out/build/linux-amd64-relwithdebinfo --parallel 4
  bash tools/make_deck_package_linux.sh
  mkdir -p "/mnt/f/Xbox 360 Recomps/Knights Contract/dist/knightscontract-deck-linux"
  cp -r dist/knightscontract-deck-linux/. "/mnt/f/Xbox 360 Recomps/Knights Contract/dist/knightscontract-deck-linux/"'
rc=$?; echo "build end $(date +%T) rc=$rc"; exit $rc
