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
if [ $RUN = 1 ]; then
  [ "$ONLY" = osf ]  || "$HERE/run_original.sh" "$IN" "$RES/orig"
  if [ "$ONLY" != orig ]; then
    # OpenSF's clock starts where the original's did: its engine tick at t0 (events.log)
    T0=$(sed -n 's/^# t0 = .*engine tick at t0: \(-\?[0-9]*\).*/\1/p' "$RES/orig/events.log" 2>/dev/null | head -1)
    "$HERE/run_osf.sh" "$IN" "$RES/osf" ${T0:+--t0 "$T0"}
  fi
fi
python3 -I "$HERE/compare.py" "$NAME" "$RES" "$ROOT/build/sfinfo" "$IN"
