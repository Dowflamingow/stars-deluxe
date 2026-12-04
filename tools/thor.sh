#!/bin/sh
# Drive Azahar + the plugin on the AYN Thor over adb.
#   thor.sh start                 launch Ultra Sun directly in Azahar
#   thor.sh stop                  close Azahar
#   thor.sh send "press a" ...    send plugin commands, print the new log lines
#   thor.sh shot NAME             save the Thor's real display to .local/shots/NAME.png
#   thor.sh log [N]               last N plugin log lines
#   thor.sh fps                   frame times of Azahar's game surface over the last ~2 s
# Azahar's user folder on this device is /sdcard/roms/3ds (set THOR_USER to change).
R="$(cd "$(dirname "$0")/.." && pwd)"
S="${THOR_SERIAL:-af4731df}"; PKG="${THOR_PKG:-io.github.starsdeluxe.emu}"
[ "$PKG" = org.azahar_emu.azahar ] && DU=/sdcard/roms/3ds || DU=/sdcard/StarsDeluxe
U="${THOR_USER:-$DU}"
A="adb -s $S"
cmd="$1"; [ $# -gt 0 ] && shift
case "$cmd" in
  start)
    ROM='primary%3Aroms%2F3ds%2FPokemon%20Ultra%20Sun%20(USA)%20(En%2CJa%2CFr%2CDe%2CEs%2CIt%2CZh%2CKo).3ds'
    $A shell "rm -f $U/sdmc/usum-onescreen.log; am start -n $PKG/org.citra.citra_emu.activities.EmulationActivity -a android.intent.action.VIEW -t application/octet-stream -d 'content://com.android.externalstorage.documents/tree/primary%3Aroms%2F3ds/document/$ROM'" >/dev/null
    i=0; while [ $i -lt 60 ]; do $A shell "grep -q 'hooks: all ok' $U/sdmc/usum-onescreen.log 2>/dev/null" && { echo "plugin up after ${i}s"; exit 0; }; sleep 1; i=$((i+1)); done
    echo "plugin did not report in"; exit 1;;
  stop) $A shell am force-stop $PKG;;
  send)
    before=$($A shell "wc -l < $U/sdmc/usum-onescreen.log 2>/dev/null" | tr -d '\r ')
    t="$(mktemp)"; for c in "$@"; do echo "$c"; done > "$t"
    $A push "$t" "$U/sdmc/usum-cmd.txt" >/dev/null 2>&1; rm -f "$t"
    i=0; while [ $i -lt 100 ]; do $A shell "[ -e $U/sdmc/usum-cmd.txt ]" || break; sleep 0.05; i=$((i+1)); done
    sleep 0.1; $A shell "tail -n +$((before+1)) $U/sdmc/usum-onescreen.log";;
  shot) mkdir -p "$R/.local/shots"; $A exec-out screencap -p > "$R/.local/shots/$1.png"; echo "$R/.local/shots/$1.png";;
  bshot)  # the hidden 3DS bottom screen, through the plugin: .local/shots/NAME-bottom.png (and -top)
    "$0" send status >/dev/null   # the plugin looks for shot requests only while the harness talks to it
    mkdir -p "$R/.local/shots"; $A shell "rm -f $U/sdmc/usum-shot-*.ppm; touch $U/sdmc/usum-shot.req"
    i=0; while [ $i -lt 50 ]; do $A shell "[ -e $U/sdmc/usum-shot.req ]" || break; sleep 0.2; i=$((i+1)); done; sleep 0.5
    for s in top bottom; do $A pull "$U/sdmc/usum-shot-$s.ppm" "$R/.local/shots/$1-$s.ppm" >/dev/null 2>&1 && sips -s format png "$R/.local/shots/$1-$s.ppm" --out "$R/.local/shots/$1-$s.png" >/dev/null 2>&1 && rm "$R/.local/shots/$1-$s.ppm"; done
    ls "$R/.local/shots/$1-"*.png;;
  log) $A shell "tail -n ${1:-20} $U/sdmc/usum-onescreen.log";;
  fps)
    $A shell "dumpsys SurfaceFlinger --list" | tr -d '\r' | grep -E "^SurfaceView.*$PKG.*BLAST" | while read -r L; do
      $A shell "dumpsys SurfaceFlinger --latency-clear '$L'" >/dev/null; sleep 2
      $A shell "dumpsys SurfaceFlinger --latency '$L'" | awk -v l="$L" 'NR>1 && $2>0 && $2<9e18 {if(p) {d=($2-p)/1e6; s+=d; n++; if(d>m)m=d} p=$2} END {if(n) printf "%s: %d frames, mean %.1f ms (%.1f fps), worst %.1f ms\n", substr(l,length(l)-6), n, s/n, 1000*n/s, m; else printf "%s: no frames\n", substr(l,length(l)-6)}'
    done;;
  *) sed -n 2,9p "$0";;
esac
