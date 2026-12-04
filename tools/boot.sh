#!/bin/sh
# Start the isolated desktop instance with the local Ultra Sun dump and wait for the plugin.
R="$(cd "$(dirname "$0")/.." && pwd)"; D="$R/.local/desktop"
ROM="$(ls "$R"/game-files/*.3ds | head -1)"
# Azahar ignores SIGTERM; make sure no earlier instance shares the SD card.
pkill -9 -f "azahar-mac[^/]*/.*/MacOS/azahar" 2>/dev/null && sleep 1
: > "$D/data/azahar-emu/sdmc/usum-onescreen.log"
( "$D/run.sh" "$ROM" > "$D/run.log" 2>&1 & echo $! > "$D/run.pid" )
for i in $(seq 1 90); do grep -q "hooks: all ok" "$D/data/azahar-emu/sdmc/usum-onescreen.log" 2>/dev/null && { echo "plugin up after ${i}s"; exit 0; }; sleep 1; done
echo "plugin did not report in"; exit 1
