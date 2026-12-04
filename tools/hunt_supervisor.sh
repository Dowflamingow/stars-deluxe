#!/bin/zsh
# hunt_supervisor.sh NAME: keeps the SOS hunt NAME going. Waits for the running tools/sos_hunt.py to
# exit; if it stopped for something that is not about a shiny (code 3: a menu that did not open,
# a lost press...) or its time ran out (2), it starts it again in the same battle (the game's chain
# goes on; the runner backs out of a left-open menu with B, never Run). It never restarts after a
# shiny stop (9), a caught shiny (0) or an app it cannot see, and gives up after 6 restarts in an
# hour. Every restart is written to the hunt's log.
cd "$(dirname "$0")/.."
NAME=${1:?hunt name}; L=.local/hunt/$NAME/log.txt
restarts=();
while true; do
  while pgrep -f "sos_hunt.py --hours [0-9.]* --name $NAME" >/dev/null; do sleep 15; done
  last=$(grep -E "STOPPED \(|SHINY CAUGHT AND VERIFIED|summary" $L | tail -2)
  if echo "$last" | grep -q "SHINY CAUGHT AND VERIFIED"; then echo "supervisor: shiny caught, done"; exit 0; fi
  if echo "$last" | grep -q "STOPPED (9)"; then echo "supervisor: shiny stop (9): leaving it for a person"; exit 9; fi
  code=$(echo "$last" | grep -o "STOPPED ([0-9])" | tail -1 | tr -dc 0-9)
  [ -z "$code" ] && code=2
  now=$(date +%s); kept=(); for r in $restarts; do [ $r -gt $((now-3600)) ] && kept+=($r); done; restarts=($kept)
  if [ ${#restarts} -ge 6 ]; then echo "$(date '+%m-%d %H:%M:%S') supervisor: 6 restarts within an hour, giving up" >> $L; exit 3; fi
  restarts+=($now)
  echo "$(date '+%m-%d %H:%M:%S') note: supervisor restarts the runner after exit code $code (restart ${#restarts} this hour); same battle, chain goes on" >> $L
  python3 tools/sos_hunt.py --hours 48 --name $NAME >> .local/hunt-$NAME-supervised.out 2>&1
done
