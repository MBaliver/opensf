#!/usr/bin/env bash
# enemy.sh SCENARIO.in [compare.sh args]: build the scenario's fixture, then compare.sh.
# The .in file's "# fixture: SPEC SPEC ..." line(s) say which enemies stand near the spawn of 00000001
# (see mkfix.py); the sandbox copy of Scenario/00000001/Scenario.Mct is replaced (the pristine file is kept as .orig).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=${DIFFTEST_WORK:-/tmp/opensf-difftest}
IN=${1:?usage: enemy.sh SCENARIO.in}; shift
"$HERE/setup.sh" >/dev/null
SPECS=$(sed -n 's/^# fixture: //p' "$IN" | tr '\n' ' ')
# shellcheck disable=SC2086
GAME=$WORK/game python3 -I "$HERE/mkfix.py" "$WORK/game/Scenario/00000001/Scenario.Mct" $SPECS
N=$(echo "$SPECS" | wc -w); export TICKRUN_MINENEMIES=${TICKRUN_MINENEMIES:-$N}   # tickrun.py waits for this many enemy objects (default 20)
export TMPDIR=${TMPDIR:-$WORK/tmp}; mkdir -p "$TMPDIR"
FIXTURE=1 exec "$HERE/compare.sh" "$IN" "$@"
