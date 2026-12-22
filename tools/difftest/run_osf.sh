#!/usr/bin/env bash
# Run OpenSF (build/sfplay) on the same save and input script, offscreen, no sound.
#   run_osf.sh INPUT OUTDIR [--slot N] [--seconds S] [--t0 TICK]
# --t0: the original's engine tick at its script t0 (events.log of run_original.sh): the events fire at the same
#       world state (OPENSF_REPLAY_T0, see sfplay.c); without it t = 0 is OpenSF's first frame.
# Writes OUTDIR/<shot>.png, OUTDIR/Save/0000.Ssv (what Save and Exit wrote), OUTDIR/osf.log.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
WORK=${DIFFTEST_WORK:-/tmp/opensf-difftest}
SFPLAY=${SFPLAY:-$ROOT/build/sfplay}
SLOT=0; SECS=${OSF_SECONDS:-60}; T0=""
IN=${1:?usage: run_osf.sh INPUT OUTDIR [--slot N] [--seconds S]}
OUT=${2:?outdir}; shift 2
while [ $# -gt 0 ]; do
  case $1 in --slot) SLOT=$2; shift 2;; --seconds) SECS=$2; shift 2;; --t0) T0=$2; shift 2;; *) echo "unknown $1" >&2; exit 2;; esac
done
"$HERE/setup.sh" >&2
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); IN=$(cd "$(dirname "$IN")" && pwd)/$(basename "$IN")
rm -rf "$OUT/Save" "$OUT"/*.ppm "$OUT"/*.png; mkdir -p "$OUT/Save"
O=$WORK/osf/game
rm -rf "$O/Save"; mkdir -p "$O/Save"; cp "${DIFFTEST_SEED:-$WORK/seed}/0000.Ssv" "${DIFFTEST_SEED:-$WORK/seed}/0000.Bmp" "$O/Save/"
cp "$WORK/seed/SFlare.Cfg" "$O/SFlare.Cfg"
# the slot loaded is always Save/0000.Ssv of the seed (the original's Title picks its slot SLOT)
[ "$SLOT" = 0 ] || cp "${DIFFTEST_SEED:-$WORK/seed}/0000.Ssv" "$O/Save/$(printf %04d "$SLOT").Ssv"
cd "$WORK/osf/cwd"
# `# start: title` scripts begin at the Title Screen (menus); the others at the loaded save, in the world
if grep -q '^# start: title' "$IN"; then START_ARGS="--title"
else START_ARGS="--skip-draws ${OSF_TITLE_DRAWS:-11} --save $O/Save/$(printf %04d "$SLOT").Ssv --save-out $OUT/Save/0000.Ssv"; fi
KILLS=$(sed -n 's/^# kills: //p' "$IN" | head -1)   # `# kills: N`: the kill count at the start (Increased-Power Mode)
# OSF_EVENTS=events.log of the original's run: the events fire at the tick they fired at (or, for the mouse, were taken
# at) in the original instead of their planned time (osf_events.py), so the probe's jitter is not a difference here
REPLAY=$IN
if [ -n "${OSF_EVENTS:-}" ] && [ -s "$OSF_EVENTS" ] && [ "$START_ARGS" != "--title" ]; then
  REPLAY=$OUT/replay.in
  python3 -I "$HERE/osf_events.py" "$IN" "$(dirname "$OSF_EVENTS")" >"$REPLAY"
fi
# OSF_VCLOCK= runs on real time; by default the replay runs on virtual time, as fast as the CPU allows (OPENSF_REPLAY_VCLOCK)
VC=${OSF_VCLOCK-1}
set +e
env -u WAYLAND_DISPLAY -u DISPLAY ${VC:+OPENSF_REPLAY_VCLOCK=1} OPENSF_REPLAY_MENU_AHEAD="${OSF_MENU_AHEAD:-2}" SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy OPENSF_REPLAY_OUT="$OUT" OPENSF_RNG_LOG="$OUT/rng.log" OPENSF_RNG_TRACE="$OUT/draws.txt" OPENSF_SOUND_LOG="$OUT/sound.log" OPENSF_POS_LOG="$OUT/pos.log" OPENSF_PSTAT_LOG="$OUT/pstat.log" OPENSF_PANIM_LOG="$OUT/panim.log" OPENSF_ENEMY_LOG="$OUT/enemies.log" OPENSF_AI_LOG="$OUT/ai.log" OPENSF_NPC_LOG="$OUT/npcs.log" OPENSF_PARTNER_LOG="$OUT/partner.log" OPENSF_EHP_LOG="$OUT/ehp.log" ${KILLS:+OPENSF_KILLS=$KILLS} ${T0:+OPENSF_REPLAY_T0=$T0} ${OSF_LAG:+OPENSF_REPLAY_LAG=$OSF_LAG} ${OSF_END_EXTRA:+OPENSF_REPLAY_END_EXTRA=$OSF_END_EXTRA} \
  timeout "$SECS" "$SFPLAY" $START_ARGS --fps 60 "$O" --replay "$REPLAY" >"$OUT/osf.log" 2>&1
echo "rc=$?" >>"$OUT/osf.log"
set -e
python3 -I - "$OUT" <<'PY'
import glob, os, sys
from PIL import Image
for p in glob.glob(os.path.join(sys.argv[1], "*.ppm")):
    Image.open(p).save(p[:-4] + ".png", compress_level=1); os.remove(p)
PY
echo "run_osf: done -> $OUT"
