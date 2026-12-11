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
mkdir -p "$RES"
# a scenario may name its own start save: a line `# mksave: CLASS LEVEL [options]` (see mksave.c) builds it from the seed
MK=$(sed -n 's/^# mksave: //p' "$IN" | head -1)
if [ -n "$MK" ]; then
  "$HERE/setup.sh" >&2
  [ -x "$WORK/mksave" ] && [ "$WORK/mksave" -nt "$HERE/mksave.c" ] || cc -O1 -I"$ROOT/src/core" -o "$WORK/mksave" "$HERE/mksave.c" "$ROOT/build/libsfcore.a" -lm
  mkdir -p "$WORK/seeds/$NAME"
  # shellcheck disable=SC2086
  "$WORK/mksave" "$WORK/seed/0000.Ssv" "$WORK/seeds/$NAME/0000.Ssv" "$WORK/game/System/Game/Parameter/Table.Tbd" $MK
  cp "$WORK/seed/0000.Bmp" "$WORK/seeds/$NAME/"
  export DIFFTEST_SEED=$WORK/seeds/$NAME
fi
if [ $RUN = 1 ]; then
  [ "$ONLY" = osf ]  || "$HERE/run_original.sh" "$IN" "$RES/orig"
  if [ "$ONLY" != orig ]; then
    # OpenSF's clock starts where the original's did: its engine tick at t0 (events.log)
    T0=$(sed -n 's/^# t0 = .*engine tick at t0: \(-\?[0-9]*\).*/\1/p' "$RES/orig/events.log" 2>/dev/null | head -1)
    # the original takes an event in the frame it fires in or in the next one, run to run (see README): OpenSF runs with
    # both and the run whose rand() stream agrees with the original's for longer is kept
    # the title loop's draws before the world (10 or 11, it depends on a timer): OpenSF skips as many as the original made
    TD=$(python3 -I "$HERE/sites.py" "$RES" "$ROOT/build/sfplay" --title 2>/dev/null || true)
    [ -n "$TD" ] && [ "$TD" -gt 0 ] && export OSF_TITLE_DRAWS=$TD
    echo "compare: title loop draws ${OSF_TITLE_DRAWS:-11}" >&2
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
