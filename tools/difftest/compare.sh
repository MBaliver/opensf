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
# enemy.sh leaves its fixture in the sandbox's 00000001 Scenario.Mct: any other scenario gets the pristine file back
M=$WORK/game/Scenario/00000001/Scenario.Mct; [ -n "${FIXTURE:-}" ] || { [ -f "$M.orig" ] && cp "$M.orig" "$M"; }
# so does every map a `# spawnat:` scenario patched (mctpatch.py keeps the pristine file as .orig)
for M in "$WORK"/game/Scenario/*/Scenario.Mct.orig; do
  case $M in */00000001/*) ;; *) [ -f "$M" ] && cp "$M" "${M%.orig}";; esac
done
# "# spawnat: SCENARIO X Y" moves spawn 0 of that map's sandbox copy to (X, Y); "# bosspatch: ATK HP" also weakens its
# rank-100 enemies (melee and spell powers ATK, HP HP) so a level-20 player lives to fight them
SA=$(sed -n 's/^# spawnat: //p' "$IN" | head -1); BP=$(sed -n 's/^# bosspatch: //p' "$IN" | head -1)
PK=$(sed -n 's/^# park: //p' "$IN" | head -1)   # "# park: R": the enemies within R of the new spawn sleep far away (mctpatch.py)
if [ -n "$SA" ]; then
  "$HERE/setup.sh" >&2
  # shellcheck disable=SC2086
  set -- $SA; python3 -I "$HERE/mctpatch.py" "$WORK/game/Scenario/$1/Scenario.Mct" --spawn "$2" "$3" ${BP:+--boss $BP} ${PK:+--park $PK}
  # the original's memory probe waits for this many enemy objects (default 20): a boss map has fewer
  TICKRUN_MINENEMIES=${TICKRUN_MINENEMIES:-$(python3 -I "$HERE/mctpatch.py" "$WORK/game/Scenario/$1/Scenario.Mct" --list | grep -c '^enemy')}
  export TICKRUN_MINENEMIES
fi
RES=$WORK/results/$NAME
mkdir -p "$RES"
# "# seed SCENARIO SPAWN [MINES]" in the script: start from the seed save moved to that area (build/sfsetscen)
SD=$(sed -n 's/^# seed \([0-9]*\) *\([0-9]*\) *\([0-9]*\).*/\1 \2 \3/p' "$IN" | head -1)
if [ -n "$SD" ]; then
  set -- $SD; DIFFTEST_SEED=$WORK/seeds/$1_${2:-0}_${3:-keep}; mkdir -p "$DIFFTEST_SEED"
  cp "$WORK/seed/0000.Bmp" "$WORK/seed/SFlare.Cfg" "$DIFFTEST_SEED/"
  "$ROOT/build/sfsetscen" "$WORK/seed/0000.Ssv" "$DIFFTEST_SEED/0000.Ssv" "$1" "${2:-0}" ${3:-}
  export DIFFTEST_SEED
fi
# a scenario may name its own start save: a line `# mksave: CLASS LEVEL [options]` (see mksave.c) builds it from the seed
MK=$(sed -n 's/^# mksave: //p' "$IN" | head -1)
if [ -n "$MK" ]; then
  "$HERE/setup.sh" >&2
  [ -x "$WORK/mksave" ] && [ "$WORK/mksave" -nt "$HERE/mksave.c" ] || cc -O1 $(sed -n 's/^CMAKE_C_FLAGS:STRING=//p' "$ROOT/build/CMakeCache.txt") -I"$ROOT/src/core" -o "$WORK/mksave" "$HERE/mksave.c" "$ROOT/build/libsfcore.a" -lm
  mkdir -p "$WORK/seeds/$NAME"
  # shellcheck disable=SC2086
  ASAN_OPTIONS=detect_leaks=0 "$WORK/mksave" "$WORK/seed/0000.Ssv" "$WORK/seeds/$NAME/0000.Ssv" "$WORK/game/System/Game/Parameter/Table.Tbd" $MK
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
    # the title loop before a --save start draws 10 or 11 times in the original, run to run (the original's first
    # tick starts at 256 or 257 draws): OpenSF is run with both
    # the events at the ticks they fired at in the original (run_osf.sh OSF_EVENTS; OSF_EVENTS= turns it off)
    export OSF_EVENTS=${OSF_EVENTS-$RES/orig/events.log}
    BEST=-1; BESTLAG=0; BESTTD=11
    for TD in $(python3 -I "$HERE/titledraws.py" "$RES"); do # the title loop's draws, read from the original's trace (falls back to 11)
    for LAG in 0 1; do
      OSF_TITLE_DRAWS=$TD OSF_LAG=$LAG "$HERE/run_osf.sh" "$IN" "$RES/osf" ${T0:+--t0 "$T0"} >/dev/null
      SC=$(python3 -I "$HERE/sites.py" "$RES" "$ROOT/build/sfplay" --score 2>/dev/null || echo 0)
      echo "compare: OpenSF title draws $TD, event lag $LAG: $SC non-spark draws agree" >&2
      [ "$SC" -gt "$BEST" ] && { BEST=$SC; BESTLAG=$LAG; BESTTD=$TD; }
    done
    done
    OSF_TITLE_DRAWS=$BESTTD OSF_LAG=$BESTLAG "$HERE/run_osf.sh" "$IN" "$RES/osf" ${T0:+--t0 "$T0"}
    echo "compare: kept title draws $BESTTD, event lag $BESTLAG" >&2
  fi
fi
python3 -I "$HERE/compare.py" "$NAME" "$RES" "$ROOT/build/sfinfo" "$IN"
