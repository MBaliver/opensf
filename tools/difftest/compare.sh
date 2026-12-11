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
  [ "$ONLY" = orig ] || "$HERE/run_osf.sh" "$IN" "$RES/osf"
fi
python3 -I "$HERE/compare.py" "$NAME" "$RES" "$ROOT/build/sfinfo" "$IN"
