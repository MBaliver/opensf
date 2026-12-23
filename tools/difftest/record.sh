#!/usr/bin/env bash
# record.sh SCEN...: record the ORIGINAL afresh (and run OpenSF beside it) for scenarios, each in its own copy of the sandbox.
#   DIFFTEST_BASE=DIR   holds game/, pfx/ and seed/ (made by setup.sh) and receives results/SCEN; SFPLAY = the OpenSF binary
# Several can run at once: every run has its own Wine prefix and private display. `look/badrec.py DIR/results` finds stalled ones.
set -u
T=$(cd "$(dirname "$0")" && pwd); B=${DIFFTEST_BASE:?DIFFTEST_BASE=DIR with game/ pfx/ seed/}
export OSF_END_EXTRA=${OSF_END_EXTRA:-4500} OSF_SECONDS=${OSF_SECONDS:-400}
for s in "$@"; do
  D=$(mktemp -d "$B/rec.XXXXXX"); IN=${DIFFTEST_SCEN:-$T/scenarios}/$s.in
  for d in game pfx seed; do cp -r --reflink=auto "$B/$d" "$D/"; done
  run=compare.sh; grep -q '^# fixture:' "$IN" && run=enemy.sh
  export DIFFTEST_WORK=$D DIFFTEST_DISPLAY_BASE=$((2000 + RANDOM % 20000))
  "$T/$run" "$IN" ${RECORD_ONLY:+--only orig} >"$D/compare.log" 2>&1
  if [ -d "$D/results/$s" ]; then
    mkdir -p "$B/results"; rm -rf "$B/results/$s"; mv "$D/results/$s" "$B/results/"; mv "$D/compare.log" "$B/results/$s/"; echo "$s recorded"
  else echo "$s FAILED, see $D/compare.log"; continue; fi
  rm -rf "$D"
done
