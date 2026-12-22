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
N=${DIFFTEST_DISPLAY_BASE:-90}; while [ -e "/tmp/.X11-unix/X$N" ] || [ -e "/tmp/.X$N-lock" ]; do N=$((N+1)); done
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
cp "${DIFFTEST_SEED:-$WORK/seed}/0000.Ssv" "${DIFFTEST_SEED:-$WORK/seed}/0000.Bmp" "$G/Save/"
cp "$WORK/seed/SFlare.Cfg" "$G/SFlare.Cfg"

cur_tick() { local v=-1; read -r v <"$TICKF" || true; case $v in -*|"") TICK=-1;; *) TICK=$((10#$v));; esac; }
now_ms() { local t=${EPOCHREALTIME/./}; echo $((t/1000)); }
click() { xdotool mousemove $(( $1 + OX )) $(( $2 + OY )); sleep 0.4; xdotool mousedown 1; sleep 0.15; xdotool mouseup 1; }

# tickrun.py starts wine as its own child and publishes the engine's tick counter (frame counter 0x48ce98,
# +1 per 33 ms logic tick) to $OUT/tick, so the events below can be fired by TICK, not by wall clock
TICKF=$OUT/tick
# (`unshare -Ur`: a user namespace of its own, so the reader has CAP_SYS_PTRACE over the exe's process, which is a
# child of the wineserver, not ours; without unshare the run still works but by the wall clock)
# every rand() call of the exe is recorded by the trace patch of setup.sh (patch_trace.py) and copied out by tickrun.py
rm -f "$OUT/ptgt.log" "$OUT/input.log" "$OUT/keys.log" "$OUT/npcs.log" "$OUT/pdump.log" "$OUT/partner.log" "$OUT/partbox.log" "$OUT/ehp.log" "$OUT/panim.log" "$OUT/pstat.log" "$OUT/rng.log" "$OUT/draws.bin" "$OUT/ai.log" "$OUT/enemies.log.rect"; export TICKRUN_SOUND="$OUT/sound.log" TICKRUN_TRACE="$OUT/draws.bin" TICKRUN_POS="$OUT/pos.log" TICKRUN_ENEMIES="$OUT/enemies.log" TICKRUN_AI="$OUT/ai.log" TICKRUN_PSTAT="$OUT/pstat.log" TICKRUN_PDUMP="$OUT/pdump.log" TICKRUN_NPC="$OUT/npcs.log" TICKRUN_PANIM="$OUT/panim.log" TICKRUN_PARTNER="$OUT/partner.log" TICKRUN_PARTBOX="$OUT/partbox.log" TICKRUN_EHP="$OUT/ehp.log" TICKRUN_INPUT="$OUT/input.log" ${PTGT:+TICKRUN_PTGT="$OUT/ptgt.log"}
[ -n "${MISSILE_PROBE:-}" ] && { rm -f "$OUT/missiles.log" "$OUT/missiles.log.t"; export TICKRUN_MISSILES="$OUT/missiles.log"; }
# a `# start: title` script publishes the title object's own counter (0x482770 + 0x5bc = 0x482d2c, + 0x10, +1 a tick, 0 when the title opens)
grep -q '^# start: title' "$IN" && export TICKRUN_ADDR=0x482d3c
# and logs the Character Creation page's (state 1 object 0x482770 + 0x620 = 0x482d90, step 0x423ca0) trans +0xc and portrait slide
# +0x10 with the wall clock (page.log `epoch_ms trans slide`; events.log's `# t0 epoch` line aligns it with the events)
[ -n "${TICKRUN_WATCH:-}" ] && export TICKRUN_WATCHLOG="$OUT/watch.log"   # (or any TICKRUN_WATCH the caller sets: watch.log)
grep -q '^# start: title' "$IN" && export TICKRUN_WATCH=0x482d9c,0x482da0 TICKRUN_WATCHLOG="$OUT/page.log"
KILLS=$(sed -n 's/^# kills: //p' "$IN" | head -1); [ -n "$KILLS" ] && export TICKRUN_KILLS=$KILLS   # the kill count Increased-Power Mode needs (tickrun.py)
NS=""; unshare -Ur true 2>/dev/null && NS="unshare -Ur"
$NS python3 -I "$HERE/tickrun.py" "$TICKF" "$G" -- wine ShadowFlare.exe /w >"$OUT/wine.log" 2>&1 &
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
TITLE_START=0; grep -q '^# start: title' "$IN" && TITLE_START=1   # the script starts at the Title Screen (see README)
[ $TITLE_START = 1 ] || sleep 6                      # the title's fade-in

shot() { xwd -root -silent -out "$OUT/$1.xwd"; }
# ---- prelude: Title -> LOAD GAME -> slot -> OK -> SINGLE MODE (positions from play_title.c) ----
if [ $TITLE_START = 1 ]; then
  python3 -I "$HERE/waitscene.py" "$OX" "$OY" 40 --title || echo "run_original: the title never appeared" >&2   # t = 0: the first lit frame
  T0=$(now_ms); TICK0=-1; TICK=-1      # the first lit frame, unless the title's counter says better:
  # t = 0 is the instant the title's counter was TITLE_T0 (default 0), from the instant it next changes; the events then go by the wall clock
  LASTT=-1; for _ in $(seq 1 2000); do
    cur_tick; if [ "$TICK" -ge 2 ] && [ "$LASTT" -ge 0 ] && [ "$TICK" != "$LASTT" ]; then T0=$(( $(now_ms) - (TICK - ${TITLE_T0:-0}) * 33 )); break; fi
    LASTT=$TICK; sleep 0.001
  done
  echo "run_original: title anchor: counter $TICK, t0 $(( T0 - $(now_ms) )) ms from now" >&2
else
click 320 402; sleep 3                               # LOAD GAME
click $(( (SLOT & 1) * 304 + 32 + 143 )) $(( (SLOT / 2) * 88 + 188 + 37 )); sleep 1   # the slot's card
click 585 456; sleep 2                               # OK
click 320 246                                        # SINGLE MODE
python3 -I "$HERE/waitscene.py" "$OX" "$OY" 40 || echo "run_original: scene never appeared" >&2   # LOADING is over
T0=$(( $(now_ms) + $(awk "BEGIN{printf \"%d\", $LOAD_WAIT*1000}") ))
sleep "$LOAD_WAIT"
cur_tick; TICK0=$TICK
fi
echo "# t0 = the HUD bar appears (waitscene.py) + ${LOAD_WAIT}s; engine tick at t0: $TICK0 (a script ms t fires at tick t0 + (t+16)/33)" >"$OUT/events.log"
echo "# t0 epoch ms: $T0" >>"$OUT/events.log"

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

# the resident injector (xin.py): an event reaches the game ~1 ms after the tick counter changed
coproc XIN { python3 -I "$HERE/xin.py"; }
LASTT=-9; LASTMS=$(now_ms)
while read -r t op a b; do
  if [ "$TICK0" -ge 0 ]; then     # by the engine's tick
    want=$(( TICK0 + (t + 16) / 33 ))
    # (a tick that stops for 0.4 s means the engine is not running: the load screen, or it has exited after a
    # Save and Exit; then the wall clock decides, counted from the tick's last change: a machine that stalled for
    # half a second used to get every later event at once)
    while :; do
      cur_tick; [ "$TICK" -ge "$want" ] && break
      [ "$TICK" != "$LASTT" ] && { LASTT=$TICK; LASTMS=$(now_ms); }
      idle=$(( $(now_ms) - LASTMS ))
      [ $idle -gt 400 ] && [ $idle -ge $(( t - (LASTT - TICK0) * 33 )) ] && break
      sleep 0.001
    done
    # the game takes its input at a point of the frame that sits right behind the counter's change (fired at +0..3 ms the
    # event was taken by this frame in one run and the next frame in another); fired in the idle time at +EV_DELAY it
    # is taken by the next frame, every run
    [ "$op" = shot ] || sleep "${EV_DELAY:-0.015}"
    at=$(( $(now_ms) - T0 )); atick=$(( TICK - TICK0 ))
  else                            # no tick counter (memory not readable): the wall clock
    while [ $(( $(now_ms) - T0 )) -lt "$t" ]; do sleep 0.005; done
    at=$(( $(now_ms) - T0 )); cur_tick; atick=$TICK   # (at the title: its counter)
  fi
  case $op in
    move) echo "move $(( a + OX )) $(( b + OY ))" >&"${XIN[1]}"; read -r _ <&"${XIN[0]}";;
    down|up|keydown|keyup) echo "$op $a" >&"${XIN[1]}"; read -r _ <&"${XIN[0]}";;
    shot) shot "$a";;
    end)  break;;
  esac
  echo "$t $at tick+$atick $op $a $b" >>"$OUT/events.log"
done <"$PRIM"
rm -f "$PRIM"
sleep 3   # a Save and Exit finishes here

# ---- results ----
for x in "$OUT"/*.xwd; do
  [ -e "$x" ] || continue
  ffmpeg -loglevel error -y -i "$x" -vf "crop=640:480:$OX:$OY" "${x%.xwd}.png" && rm -f "$x"
done
[ -s "$OUT/draws.bin" ] && python3 -I "$HERE/trace.py" "$OUT/draws.bin" "$OUT/rng.log"
rm -rf "$OUT/Save"; cp -a "$G/Save" "$OUT/Save"
if kill -0 "$GPID" 2>/dev/null; then echo "game_exited_by_itself=0" >>"$OUT/events.log"; else echo "game_exited_by_itself=1" >>"$OUT/events.log"; fi
echo "run_original: done -> $OUT"
