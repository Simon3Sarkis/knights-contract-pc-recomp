#!/bin/bash
# Our whole turn on the Deck under one deck.lock: turn.sh <list> <minutes>   (list lines: name script minutes flags..., PERF: before a name = with profile)
# Starts when the project before us has given the Deck back: the file work/lists/deck_go (made by hand on its message), or NOT_BEFORE
# ("YYYY-MM-DD HH:MM") has passed and the lock has been free for 3 minutes. Nothing starts that can't end within the turn. A run that somebody
# disturbed (76) goes once more. work/lists/deck_stop ends the turn after the run that is on.
cd "$(dirname "$0")/../.." || exit 2
LIST="$1"; TURN="$2"; LOCK=../_shared/locks/deck.lock; free=0
# Never on processors 0 to 15 of the PC (the owner's half while a game runs); what this starts inherits it.
powershell -NoProfile -Command "\$p = Get-Process -Id $(cat /proc/$$/winpid); \$p.ProcessorAffinity = [IntPtr]0xFF0000; \$p.PriorityClass = 'BelowNormal'" || exit 3
until [ ! -e "$LOCK" ] && { [ -e work/lists/deck_go ] || [ $free -ge 18 ]; }; do
  if [ ! -e "$LOCK" ] && [ "$(date +%s)" -ge "$(date -d "${NOT_BEFORE:-2099-01-01}" +%s)" ]; then free=$((free + 1)); else free=0; fi
  sleep 10
done
( set -o noclobber; echo "Knights Contract, the whole turn, pid $$ from $(date +%d_%H:%M), $TURN min at most; ask session \"Knights Contract\" or the coordinator" > "$LOCK" ) 2>/dev/null || { echo "somebody else was faster: $(cat "$LOCK")"; exit 75; }
trap 'rm -f "$LOCK"' EXIT INT TERM
END=$(( $(date +%s) + TURN * 60 )); echo "$(date +%T) the Deck is ours until $(date -d @$END +%T)"
while read -r name script min args; do
  case "$name" in ''|'#'*) continue;; esac
  perf=""; [ "${name#PERF:}" != "$name" ] && { perf=PERF=1; name=${name#PERF:}; }
  for try in 1 2; do
    [ -e work/lists/deck_stop ] && { echo "$(date +%T) stopped by hand"; exit 0; }
    [ $(( $(date +%s) + min * 60 )) -gt $END ] && { echo "$(date +%T) no time for $name"; break; }
    n="$name"; k=1; while [ -e "work/runs/$n.log" ]; do k=$((k + 1)); n="${name}_r$k"; done
    DECK_HELD=1 RUN_ENV="$perf" bash tools/deck/locked_run.sh "$n" "tests/input/$script" "$min" $args < /dev/null; rc=$?
    [ $rc -eq 75 ] && { echo "$(date +%T) the Deck is in use or doesn't answer: the turn ends"; exit 75; }
    [ $rc -eq 76 ] || break
  done
  sleep 20  # cools down a little, the same before every run
done < "$LIST"
echo "$(date +%T) the turn is over"
