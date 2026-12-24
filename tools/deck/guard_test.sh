#!/bin/bash
# Does remote_run.sh stop our run when a game is started from Steam? guard_test.sh <file with turn.sh's output>
# Only within our own turn: 40 s after the turn's first run has begun, a stand-in for Steam's "reaper" lives for 10 s; that run must end with 76
# and is then done again by turn.sh. As a user service, because SteamOS ends whatever a closed SSH connection leaves (Forza 3's finding).
cd "$(dirname "$0")/../.." || exit 2
. tools/deck/deck.local; DECK="${DECK:-deck@steamdeck}"
for i in $(seq 1 2400); do grep -q " start " "$1" && break; sleep 10; done
grep -q " start " "$1" || { echo "no run began"; exit 75; }
grep -q "Knights Contract" ../_shared/locks/deck.lock || { echo "not our turn"; exit 75; }
sleep 40
ssh -n "$DECK" 'pgrep -x knightscontract >/dev/null || { echo "our game is not on"; exit 1; }
  w="Steam""Launch AppId=0"  # in two parts, or the shell own command line would be what the guard finds
  d=$HOME/knightscontract-native/guardtest; mkdir -p $d && cp /usr/bin/sleep $d/reaper &&
  systemd-run --user --collect --quiet --unit=kc-guardtest /bin/bash -c "exec -a \"reaper $w\" $d/reaper 10"
  sleep 1; echo "$(date +%T) stand-in: $(pgrep -x -a reaper)"
  for i in $(seq 1 15); do pgrep -x knightscontract >/dev/null || { echo "$(date +%T) our game is gone"; exit 0; }; sleep 1; done
  echo "OUR GAME STILL RUNS: the guard does not work"; exit 1'
