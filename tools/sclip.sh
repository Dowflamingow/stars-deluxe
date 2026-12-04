#!/bin/zsh
# sclip.sh NAME [SECONDS] [NOTE]: record the Thor's screen WITH the game's audio for a trailer clip
# (scrcpy: H.264 1080p60 + AAC; the game's sound is captured from playback and not played on the
# device meanwhile). Runs in the background and returns at once; the clip lands in
# .local/trailer/clips/NN-NAME.mp4 and is noted in .local/trailer/LOG.md.
#   sclip.sh --stop      ends the current recording early (it finishes the file: give it a moment).
#   sclip.sh --recover   clears a recorder that never started (no "Recording started" in its log).
cd "$(dirname "$0")/.."
SERIAL=af4731df
D=$PWD/.local/tools/scrcpy-dl/scrcpy-macos-aarch64-v5.0.1
OUT=.local/trailer/clips; LOG=.local/trailer/LOG.md
mkdir -p "$OUT"; [ -f "$LOG" ] || echo "# Trailer clip log" > "$LOG"
if [ "$1" = "--stop" ]; then pkill -INT -f "scrcpy -s $SERIAL" && echo stopped; sleep 1.5; exit 0; fi
[ -n "$1" ] || { echo "usage: sclip.sh NAME [SECONDS] [NOTE] | --stop"; exit 2; }
STATE=.local/trailer/recording.state   # "PID LOGFILE" of the recorder this script started
if [ "$1" = "--recover" ]; then
  if [ -f $STATE ] && kill -0 "$(cut -d' ' -f1 $STATE)" 2>/dev/null \
     && grep -q "Recording started" "$(cut -d' ' -f2 $STATE)" 2>/dev/null; then
    echo "a real recording is running ($(cat $STATE)): use --stop"; exit 1; fi
  pkill -f "scrcpy -s $SERIAL"; adb -s $SERIAL shell "pkill -f com.genymobile.scrcpy.Server" 2>/dev/null
  rm -f $STATE; echo recovered; exit 0
fi
if pgrep -f "scrcpy -s $SERIAL" >/dev/null; then
  # Only a recorder that is really recording blocks; a hung one (never started) is reported,
  # not killed silently: clear it with --recover.
  if [ -f $STATE ] && ! grep -q "Recording started" "$(cut -d' ' -f2 $STATE)" 2>/dev/null; then
    echo "a recorder is stuck (never started): run sclip.sh --recover"; exit 1; fi
  echo "already recording"; exit 1
fi
N=$(printf "%02d" $(( $(ls "$OUT" | wc -l) + 1 )))
NAME="$N-$1"; SECS=${2:-30}
# A recorder that never connects hangs (seen twice: no "Recording started"), so clear any
# leftover one here and on the device, then wait for the start line and retry if it doesn't come.
for try in 1 2 3; do
  pkill -f "scrcpy -s $SERIAL" 2>/dev/null
  adb -s $SERIAL shell "pkill -f com.genymobile.scrcpy.Server" 2>/dev/null
  LOGF=".local/trailer/scrcpy-$NAME.log"
  ( ADB=$(which adb) SCRCPY_SERVER_PATH=$D/scrcpy-server nohup $D/scrcpy -s $SERIAL --no-playback --no-window \
    --video-codec=h264 --video-bit-rate=24M --max-fps=60 --audio-source=playback --audio-codec=aac \
    --audio-bit-rate=192K --record="$OUT/$NAME.mp4" --time-limit="$SECS" > "$LOGF" 2>&1 < /dev/null & )
  sleep 0.5; echo "$(pgrep -f "scrcpy -s $SERIAL" | head -1) $LOGF" > $STATE
  ok=0
  for i in $(seq 1 60); do grep -q "Recording started" "$LOGF" 2>/dev/null && { ok=1; break; }; sleep 0.25; done
  [ $ok = 1 ] && break
  echo "recorder didn't start (try $try), retrying"
done
[ $ok = 1 ] || { pkill -f "scrcpy -s $SERIAL"; echo "recording FAILED"; exit 1; }
echo "- \`$NAME.mp4\` ($SECS s, $(date '+%d %b %H:%M')): ${3:-}" >> "$LOG"
echo "recording $NAME for ${SECS}s"
