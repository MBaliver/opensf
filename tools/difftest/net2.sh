#!/usr/bin/env bash
# net2.sh SCEN OUT: two OpenSF on localhost in real time, the host plays SCEN, the client stands and logs where it sees the host
#   DIFFTEST_BASE=DIR (game/, seed/), OUT/SCEN gets both logs; SFPLAY = the binary. Only 127.0.0.1 is used.
T=$(cd "$(dirname "$0")" && pwd); B=${DIFFTEST_BASE:?}; S=$1; P=$((20000 + RANDOM % 20000))
D=$(mkdir -p "${2:?net2.sh SCEN OUT}" && cd "$2" && pwd)/$S; rm -rf "$D"; mkdir -p "$D"/{h,c}/out "$D/h/Save" "$D/c/Save"
SEED=$B/seed; mkdir -p $D; cp -r --reflink=auto "$B/game" "$D/game"; G=$D/game
IN=$T/scenarios/$S.in
printf '0 move 320 246\n40000 end\n' > "$D/c.in"
for r in h c; do cp "$SEED/0000.Ssv" "$D/$r/Save/"; done
run() { # role extra...
  local r=$1; shift
  env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy OPENSF_NET_LOG=2 OPENSF_REPLAY_OUT="$D/$r/out" OPENSF_POS_LOG="$D/$r/pos.log" \
    timeout 60 "${SFPLAY:-$T/../../build/sfplay}" --save "$D/$r/Save/0000.Ssv" --save-out "$D/$r/out.Ssv" --net-port $P "$@" "$G" >"$D/$r/log" 2>&1
}
(cd "$D/h"; run h --net-host --net-bind 127.0.0.1 --replay "${HOSTIN:-$IN}") & 
sleep 1.5
(cd "$D/c"; run c --net-join 127.0.0.1 --replay "$D/c.in") &
wait
