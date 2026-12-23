#!/usr/bin/env bash
# interop.sh OUT ROLE(host|client = the ORIGINAL's) ORIGSAVE OSFSAVE ORIG.in OSF.in [secs]: the original and OpenSF in one game, no network but lo
#   INTEROP_WORK=DIR its sandbox copies (made on first use); DIFFTEST_BASE=DIR a setup.sh sandbox (game/, pfx/, seed/); BIN = sfplay;
#   SG = OpenSF's game copy. The original's typed and clicked menus come first; t = 0 of ORIG.in is the instant its HUD appears.
#   OUT/o the original's shots, OUT/s OpenSF's, OUT/wire.log every record of the protocol (interop_proxy.py).
T=$(cd "$(dirname "$0")" && pwd); W=${INTEROP_WORK:?}; B=${DIFFTEST_BASE:?}; BIN=${BIN:-$T/../../build/sfplay}
if [ -z "${IN_NS:-}" ]; then IN_NS=1 exec unshare -Urn --kill-child --fork --pid --mount-proc bash "$(realpath "$0")" "$@"; fi
ip link set lo up
D=$1; ROLE=$2; SECS=${7:-90}; mkdir -p "$D" "$W"; D=$(cd "$D" && pwd); rm -rf "$D"/*; mkdir -p "$D"/o "$D"/s/{out,Save}
cp "$3" "$D/o.Ssv"; cp "$4" "$D/s/Save/0000.Ssv"; cp "$5" "$D/o.in"; cp "$6" "$D/s.in"
K=${SLOT:-}; G=$W/game$K; PFX=$W/pfx$K # SLOT=n: a copy of its own, so that several runs go side by side
[ -d "$G" ] || cp -a --reflink=auto $B/game "$G"; [ -d "$PFX" ] || cp -a --reflink=auto $B/pfx "$PFX"
[ -d "$W/sgame" ] || cp -a --reflink=auto "$G" "$W/sgame"
rm -rf "$G/Save"; mkdir -p "$G/Save"; cp "$D/o.Ssv" "$G/Save/0000.Ssv"; cp $B/seed/0000.Bmp "$G/Save/"; cp $B/seed/SFlare.Cfg "$G/"
if [ $ROLE = host ]; then python3 -I $T/interop_proxy.py 13000 12648 "$D/wire.log" & else python3 -I $T/interop_proxy.py 12648 13000 "$D/wire.log" & fi
osf() { cd "$D/s"; env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy OPENSF_NET_LOG=2 OPENSF_REPLAY_OUT="$PWD/out" \
  OPENSF_POS_LOG="$PWD/pos.log" timeout $SECS "$BIN" --save "$PWD/Save/0000.Ssv" --save-out "$PWD/out.Ssv" --net-port 13000 "$@" --replay "$D/s.in" "${SG:-$W/sgame}" >"$PWD/log" 2>&1; echo "opensf exit $?"; }
N=$((120 + ${SLOT:-0} * 10)); while [ -e "/tmp/.X11-unix/X$N" ] || [ -e "/tmp/.X$N-lock" ]; do N=$((N+1)); done
export DISPLAY=:$N WINEPREFIX=$PFX WINEDEBUG=-all; unset WAYLAND_DISPLAY
export WINEDLLOVERRIDES="mscoree,mshtml,winemenubuilder.exe=d;winealsa.drv,winepulse.drv,winejack.drv,wineoss.drv,winecoreaudio.drv=d"
Xvfb $DISPLAY -screen 0 1024x768x24 >/dev/null 2>&1 & sleep 1
[ $ROLE = client ] && { (osf --net-host --net-bind 127.0.0.1) & }
(cd "$G"; exec wine ShadowFlare.exe /w >"$D/o/wine.log" 2>&1) &
WID=""; for _ in $(seq 120); do for w in $(xdotool search --name ShadowFlare 2>/dev/null); do g=$(xdotool getwindowgeometry --shell $w 2>/dev/null)
  case $g in *WIDTH=640*HEIGHT=480*) WID=$w; eval "$g"; OX=$X; OY=$Y;; esac; done; [ -n "$WID" ] && break; sleep 0.5; done
[ -n "$WID" ] || { echo "no window"; exit 1; }
xdotool windowfocus $WID; sleep 6
shot() { xwd -root -silent -out "$D/o/$1.xwd"; }
click() { xdotool mousemove $(($1+OX)) $(($2+OY)); sleep 0.4; xdotool mousedown 1; sleep 0.15; xdotool mouseup 1; }
click 320 402; sleep 3; click 175 225; sleep 1; click 585 456; sleep 2; click 320 213; sleep 1.5; shot m1
if [ $ROLE = host ]; then click 320 213
else click 320 247; sleep 1.5; xdotool type --delay 120 127.0.0.1; sleep 0.5; shot m2; click 387 282; fi
python3 -I $T/waitscene.py $OX $OY 40 || echo "scene never appeared"
echo "original in game"
[ $ROLE = host ] && { (osf --net-join 127.0.0.1) & }
coproc XIN { python3 -I $T/xin.py; }
now() { local t=${EPOCHREALTIME/./}; echo $((t/1000)); }; T0=$(now)
python3 -I - "$D/o.in" > "$D/o.prim" <<'P'
import sys
o=[]
for l in open(sys.argv[1]):
    p=l.split("#")[0].split()
    if not p: continue
    t=int(p[0]); op=p[1]; a=p[2:]
    if op=="click":
        b=3 if len(a)>2 and a[2]=="r" else 1
        o+=[(t,"move %s %s"%(a[0],a[1])),(t+300,"down %d"%b),(t+450,"up %d"%b)]
    elif op=="key": o+=[(t,"keydown "+a[0]),(t+150,"keyup "+a[0])]
    else: o.append((t,op+" "+" ".join(a)))
for t,s in sorted(o,key=lambda x:x[0]): print(t,s)
P
while read -r t op a b; do
  d=$((t - ($(now) - T0))); [ $d -gt 0 ] && sleep $(printf '%d.%03d' $((d/1000)) $((d%1000)))
  case $op in move) echo "move $((a+OX)) $((b+OY))" >&"${XIN[1]}"; read -r _ <&"${XIN[0]}";;
    shot) shot $a;; end) break;; *) echo "$op $a" >&"${XIN[1]}"; read -r _ <&"${XIN[0]}";; esac
done < "$D/o.prim"
for x in "$D"/o/*.xwd; do ffmpeg -loglevel error -y -i "$x" -vf "crop=640:480:$OX:$OY" "${x%.xwd}.png" && rm "$x"; done
wineserver -k; echo done
