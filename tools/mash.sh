#!/bin/sh
# mash.sh KEY COUNT SHOTNAME : press KEY COUNT times (0.5 s apart), then report position and take a shot.
R="$(cd "$(dirname "$0")/.." && pwd)"; T="$R/tools/psd.py"
i=0; while [ $i -lt "$2" ]; do python3 "$T" send "press $1 3" >/dev/null; sleep 0.5; i=$((i+1)); done
python3 "$T" send where party | grep -E "^where|^party" | cut -c1-150
python3 "$T" send scene | head -1
python3 "$T" shot "$3" >/dev/null
