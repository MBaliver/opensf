#!/usr/bin/env bash
# Run the original and OpenSF on the same save and input script, then compare.
#   compare.sh INPUT [--no-run] [--only orig|osf]
# Results: $DIFFTEST_WORK/results/<name>/{orig,osf}/ and results/<name>/report.md
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
WORK=${DIFFTEST_WORK:-/tmp/opensf-difftest}
IN=${1:?usage: compare.sh INPUT [--no-run] [--only orig|osf]}; shift
RUN=1; ONLY=""
while [ $# -gt 0 ]; do
  case $1 in --no-run) RUN=0; shift;; --only) ONLY=$2; shift 2;; *) echo "unknown $1" >&2; exit 2;; esac
done
NAME=$(basename "$IN" .in)
RES=$WORK/results/$NAME
# "# seed SCENARIO SPAWN [MINES]" in the script: start from the seed save moved to that area (build/sfsetscen)
SD=$(sed -n 's/^# seed \([0-9]*\) *\([0-9]*\) *\([0-9]*\).*/\1 \2 \3/p' "$IN" | head -1)
if [ -n "$SD" ]; then
  set -- $SD; SEED_DIR=$WORK/seeds/$1_${2:-0}_${3:-keep}; mkdir -p "$SEED_DIR"
  cp "$WORK/seed/0000.Bmp" "$WORK/seed/SFlare.Cfg" "$SEED_DIR/"
  "$ROOT/build/sfsetscen" "$WORK/seed/0000.Ssv" "$SEED_DIR/0000.Ssv" "$1" "${2:-0}" ${3:-}
  export SEED_DIR
fi
mkdir -p "$RES"
if [ $RUN = 1 ]; then
  [ "$ONLY" = osf ]  || "$HERE/run_original.sh" "$IN" "$RES/orig"
  if [ "$ONLY" != orig ]; then
    # OpenSF's clock starts where the original's did: its engine tick at t0 (events.log)
    T0=$(sed -n 's/^# t0 = .*engine tick at t0: \(-\?[0-9]*\).*/\1/p' "$RES/orig/events.log" 2>/dev/null | head -1)
    # the original takes an event in the frame it fires in or in the next one, run to run (see README): OpenSF runs with
    # both and the run whose rand() stream agrees with the original's for longer is kept
    OSF_TITLE_DRAWS=$(python3 -I "$HERE/titledraws.py" "$RES"); export OSF_TITLE_DRAWS
    BEST=-1; BESTLAG=0
    for LAG in 0 1; do
      OSF_LAG=$LAG "$HERE/run_osf.sh" "$IN" "$RES/osf" ${T0:+--t0 "$T0"} >/dev/null
      SC=$(python3 -I "$HERE/sites.py" "$RES" "$ROOT/build/sfplay" --score 2>/dev/null || echo 0)
      echo "compare: OpenSF event lag $LAG: $SC non-spark draws agree" >&2
      [ "$SC" -gt "$BEST" ] && { BEST=$SC; BESTLAG=$LAG; }
    done
    OSF_LAG=$BESTLAG "$HERE/run_osf.sh" "$IN" "$RES/osf" ${T0:+--t0 "$T0"}
    echo "compare: kept event lag $BESTLAG" >&2
  fi
fi
python3 -I "$HERE/compare.py" "$NAME" "$RES" "$ROOT/build/sfinfo" "$IN"
