#!/bin/zsh
# clip.sh NAME [SECONDS] [NOTE]: record the Thor's screen (1080p, high bitrate) for a trailer clip.
# Starts recording in the background and returns at once, so the caller can play the moment;
# `tools/clip.sh --pull` (or the next clip) fetches finished recordings into
# .local/trailer/clips/ and notes them in .local/trailer/LOG.md. Max 180 s per clip.
cd "$(dirname "$0")/.."
SERIAL=af4731df
OUT=.local/trailer/clips; LOG=.local/trailer/LOG.md
mkdir -p "$OUT"; [ -f "$LOG" ] || echo "# Trailer clip log" > "$LOG"

pull() {
  for f in $(adb -s $SERIAL shell "ls /sdcard/sd-clip-*.mp4 2>/dev/null"); do
    pgrep -f "adb -s $SERIAL shell screenrecord.*${f##*/}" >/dev/null && continue   # still recording
    adb -s $SERIAL pull "$f" "$OUT/${${f##*/}#sd-clip-}" >/dev/null && adb -s $SERIAL shell rm "$f"
    echo "pulled $OUT/${${f##*/}#sd-clip-}"
  done
}
[ "$1" = "--pull" ] && { pull; exit 0; }
[ -n "$1" ] || { echo "usage: clip.sh NAME [SECONDS] [NOTE] | --pull"; exit 2; }
pull
N=$(printf "%02d" $(( $(ls "$OUT" | wc -l) + 1 )))
NAME="$N-$1"; SECS=${2:-30}
(adb -s $SERIAL shell screenrecord --time-limit "$SECS" --bit-rate 20000000 "/sdcard/sd-clip-$NAME.mp4" &) >/dev/null 2>&1
echo "- \`$NAME.mp4\` ($SECS s, $(date '+%d %b %H:%M')): ${3:-}" >> "$LOG"
echo "recording $NAME for ${SECS}s"
