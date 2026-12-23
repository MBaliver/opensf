#!/usr/bin/env bash
# round.sh OUT JOBS [SCEN...]: OpenSF against recorded originals (record.sh), JOBS at a time; all recorded scenarios by default.
#   DIFFTEST_BASE=DIR   the recordings (game/ pfx/ seed/ results/SCEN/orig); SFPLAY = the binary (copied first, so it may be rebuilt)
# Prints one line a scenario: do all draws ask for the same rand() from the same place. Then see look/*.py OUT/*/results/*.
set -u
T=$(cd "$(dirname "$0")" && pwd); B=$(cd "${DIFFTEST_BASE:?DIFFTEST_BASE=DIR with the recordings}" && pwd)
if [ "$1" = --one ]; then
  O=$2; s=$3; D=$O/$s; IN=${DIFFTEST_SCEN:-$T/scenarios}/$s.in; rm -rf "$D"; mkdir -p "$D/results/$s"
  for d in game pfx seed; do cp -r --reflink=auto "$B/$d" "$D/"; done
  cp -r --reflink=auto "$B/results/$s/orig" "$D/results/$s/"
  run=compare.sh; grep -q '^# fixture:' "$IN" && run=enemy.sh
  OSF_END_EXTRA=${OSF_END_EXTRA:-6500} OSF_SECONDS=400 DIFFTEST_WORK=$D "$T/$run" "$IN" --only osf >"$D/compare.log" 2>&1
  echo "$s $(python3 -I "$T/sites.py" "$D/results/$s" "$SFPLAY" --seq 2>&1 | head -1)"
  rm -rf "$D/game" "$D/pfx"; exit
fi
mkdir -p "$1"; O=$(cd "$1" && pwd); J=$2; shift 2
cp "${SFPLAY:-$T/../../build/sfplay}" "$O/sfplay"; export SFPLAY=$O/sfplay
[ $# -gt 0 ] || set -- $(ls "$B/results")
printf '%s\n' "$@" | xargs -P"$J" -n1 "$0" --one "$O"
