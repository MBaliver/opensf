#!/usr/bin/env bash
# reg.sh TAG SCENARIO...: the OpenSF side only, from this tree's build/, against a stored baseline
# ($BASE, default $WORK/baseline-1215: game pfx seed results/<scen>/orig). Each scenario gets its own
# reflinked work dir $WORK/reg-TAG/<scen>; prints "TAG scen score" (non-spark draws agreeing, sites.py --score).
# Build with an empty CMAKE_BUILD_TYPE first: RelWithDebInfo inlines bar_step and breaks spark counting.
set -u
# as the stored baseline scores were made: run on past `end` like the original, and do not cut a run on a loaded machine
export OSF_END_EXTRA=${OSF_END_EXTRA-4500} OSF_SECONDS=${OSF_SECONDS:-400}
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
WORK=${WORK:-$HOME/.cache/opensf-work}; BASE=${BASE:-$WORK/baseline-1215}; TAG=$1; shift
for s in "$@"; do
  W=$WORK/reg-$TAG/$s; rm -rf "$W"; mkdir -p "$W/results/$s"
  for d in game pfx seed; do cp -r --reflink=auto "$BASE/$d" "$W/"; done
  cp -r --reflink=auto "$BASE/results/$s/orig" "$W/results/$s/"
  run=compare.sh; grep -q '^# fixture:' "$HERE/scenarios/$s.in" && run=enemy.sh   # enemy.sh places the fixture's enemies
  DIFFTEST_WORK=$W "$HERE/$run" "$HERE/scenarios/$s.in" --only osf >"$W/compare.log" 2>&1
  echo "$TAG $s $(python3 -I "$HERE/sites.py" "$W/results/$s" "${SFPLAY:-$ROOT/build/sfplay}" --score 2>/dev/null || echo 0)"
  rm -rf "$W/game" "$W/pfx"
done
