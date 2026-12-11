#!/usr/bin/env bash
# Run the ORIGINAL ShadowFlare headless in a private Xvfb + Wine and drive it with an input script.
#   run_original.sh INPUT OUTDIR [--slot N] [--load-wait SEC (extra delay after the scene appears)]
# Writes OUTDIR/<shot>.png (640x480 game area), OUTDIR/Save/ (the original's save after the run),
# OUTDIR/events.log (planned vs actual ms of every input), OUTDIR/wine.log.
# Input format: see README.md (times in ms from "gameplay started", mouse in 640x480 game pixels).
# Never uses your DISPLAY or WAYLAND_DISPLAY; only kills the Xvfb and wine it started.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=${DIFFTEST_WORK:-/tmp/opensf-difftest}
SLOT=0; LOAD_WAIT=${LOAD_WAIT:-0}
IN=${1:?usage: run_original.sh INPUT OUTDIR [--slot N] [--load-wait SEC (extra delay after the scene appears)]}
OUT=${2:?outdir}; shift 2
while [ $# -gt 0 ]; do
  case $1 in --slot) SLOT=$2; shift 2;; --load-wait) LOAD_WAIT=$2; shift 2;; *) echo "unknown $1" >&2; exit 2;; esac
done
"$HERE/setup.sh" >&2   # idempotent
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); rm -f "$OUT"/*.xwd "$OUT"/*.png "$OUT/events.log"
G=$WORK/game

# ---- a free display of our own ----
N=90; while [ -e "/tmp/.X11-unix/X$N" ] || [ -e "/tmp/.X$N-lock" ]; do N=$((N+1)); done
export DISPLAY=:$N WINEPREFIX=$WORK/pfx WINEDEBUG=-all
unset WAYLAND_DISPLAY
# audio drivers off: Wine falls back to its null driver
export WINEDLLOVERRIDES="mscoree,mshtml,winemenubuilder.exe=d;winealsa.drv,winepulse.drv,winejack.drv,wineoss.drv,winecoreaudio.drv=d"
Xvfb "$DISPLAY" -screen 0 1024x768x${XDEPTH:-24} >"$OUT/xvfb.log" 2>&1 & XPID=$!
cleanup() { wineserver -k 2>/dev/null || true; kill "$XPID" 2>/dev/null || true; }
trap cleanup EXIT
sleep 1

# ---- a fresh Save/ and config in our copy ----
rm -rf "$G/Save"; mkdir -p "$G/Save" "$G/ScreenShot"
cp "$WORK/seed/0000.Ssv" "$WORK/seed/0000.Bmp" "$G/Save/"
cp "$WORK/seed/SFlare.Cfg" "$G/SFlare.Cfg"

now_ms() { local t=${EPOCHREALTIME/./}; echo $((t/1000)); }
click() { xdotool mousemove $(( $1 + OX )) $(( $2 + OY )); sleep 0.4; xdotool mousedown 1; sleep 0.15; xdotool mouseup 1; }

( cd "$G" && exec wine ShadowFlare.exe /w ) >"$OUT/wine.log" 2>&1 &
GPID=$!
# the window: 640x480, placed by Wine (no window manager here)
WID=""
for _ in $(seq 1 120); do
  for w in $(xdotool search --name 'ShadowFlare' 2>/dev/null); do
    g=$(xdotool getwindowgeometry --shell "$w" 2>/dev/null || true)
    case $g in *WIDTH=640*HEIGHT=480*) WID=$w; eval "$g"; OX=$X; OY=$Y;; esac
  done
  [ -n "$WID" ] && break; sleep 0.5
done
[ -n "$WID" ] || { echo "run_original: the game window never appeared (see $OUT/wine.log)" >&2; exit 1; }
xdotool windowfocus "$WID" 2>/dev/null || true
sleep 6                                              # the title's fade-in

shot() { xwd -root -silent -out "$OUT/$1.xwd"; }
# ---- prelude: Title -> LOAD GAME -> slot -> OK -> SINGLE MODE (positions from play_title.c) ----
click 320 402; sleep 3                               # LOAD GAME
click $(( (SLOT & 1) * 304 + 32 + 143 )) $(( (SLOT / 2) * 88 + 188 + 37 )); sleep 1   # the slot's card
click 585 456; sleep 2                               # OK
click 320 246                                        # SINGLE MODE
python3 -I "$HERE/waitscene.py" "$OX" "$OY" 40 || echo "run_original: scene never appeared" >&2   # LOADING is over
T0=$(( $(now_ms) + $(awk "BEGIN{printf \"%d\", $LOAD_WAIT*1000}") ))
echo "# t0 = the HUD bar appears (waitscene.py) + ${LOAD_WAIT}s" >"$OUT/events.log"

# ---- expand the script to primitives (same constants as play_replay.c) ----
PRESS=300; HOLD=150; KHOLD=150
PRIM=$(mktemp)
while read -r t op a b c _; do
  case ${t:-#} in \#*) continue;; esac
  case $op in
    move)    echo "$t move $a $b";;
    click)   bt=1; [ "${c:-l}" = r ] && bt=3
             echo "$t move $a $b"; echo "$((t+PRESS)) down $bt"; echo "$((t+PRESS+HOLD)) up $bt";;
    down|up) bt=1; [ "${a:-l}" = r ] && bt=3; echo "$t $op $bt";;
    key)     echo "$t keydown $a"; echo "$((t+KHOLD)) keyup $a";;
    keydown|keyup) echo "$t $op $a";;
    shot)    echo "$t shot $a";;
    end)     echo "$t end";;
    *) echo "run_original: bad op $op" >&2; exit 2;;
  esac
done < <(sed 's/#.*//' "$IN") | sort -s -n -k1,1 >"$PRIM"

while read -r t op a b; do
  while [ $(( $(now_ms) - T0 )) -lt "$t" ]; do sleep 0.005; done
  at=$(( $(now_ms) - T0 ))
  case $op in
    move) xdotool mousemove $(( a + OX )) $(( b + OY ));;
    down) xdotool mousedown "$a";;
    up)   xdotool mouseup "$a";;
    keydown) xdotool keydown "$a";;
    keyup)   xdotool keyup "$a";;
    shot) shot "$a";;
    end)  break;;
  esac
  echo "$t $at $op $a $b" >>"$OUT/events.log"
done <"$PRIM"
rm -f "$PRIM"
sleep 3   # a Save and Exit finishes here

# ---- results ----
for x in "$OUT"/*.xwd; do
  [ -e "$x" ] || continue
  ffmpeg -loglevel error -y -i "$x" -vf "crop=640:480:$OX:$OY" "${x%.xwd}.png" && rm -f "$x"
done
rm -rf "$OUT/Save"; cp -a "$G/Save" "$OUT/Save"
if kill -0 "$GPID" 2>/dev/null; then echo "game_exited_by_itself=0" >>"$OUT/events.log"; else echo "game_exited_by_itself=1" >>"$OUT/events.log"; fi
echo "run_original: done -> $OUT"
