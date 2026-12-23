#!/usr/bin/env bash
# verify.sh TREE [NAME]: the "Verify after a merge" list of docs/handoff/README.md on one source tree.
# Builds TREE (plain + ASan/UBSan) under $WORK/verify-NAME, runs every hook headless on a sandbox copy of the
# game ($GAME_SRC, never the real install), prints one line per check and FAIL lines; exit 1 on any failure.
set -u
TREE=$(realpath "$1"); NAME=${2:-$(basename "$TREE")}
WORK=${WORK:-$HOME/.cache/opensf-work}; GAME_SRC=${GAME_SRC:-$WORK/walk6/game}
V=$WORK/verify-$NAME; L=$V/logs; G=$V/game
export SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
mkdir -p "$L"; rm -rf "$G"; cp -r --reflink=auto "$GAME_SRC" "$G"
JOBS=${JOBS:-4}; BUILD_JOBS=${BUILD_JOBS:-$(nproc)} # checks at a time, compiler jobs
fail=0; ok() { echo "ok   $*"; }; bad() { echo "FAIL $*"; fail=1; }

for b in build asan; do
  flags=(-DCMAKE_BUILD_TYPE=); [ $b = asan ] && flags+=(-DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer")
  cmake -S "$TREE" -B "$V/$b" "${flags[@]}" >"$L/cmake-$b.log" 2>&1 || { bad "cmake $b"; continue; }
  cmake --build "$V/$b" -j"$BUILD_JOBS" >"$L/make-$b.log" 2>&1 || { bad "build $b"; continue; }
  grep -qi 'warning:' "$L/make-$b.log" && bad "warnings in $b (logs/make-$b.log)" || ok "build $b, no warnings"
done
(cd "$V/build" && ctest >"$L/ctest.log" 2>&1) && ok ctest || bad "ctest (logs/ctest.log)"

P=$V/asan/sfplay; cd "$V"
# run LOG RC-WANTED SECONDS args...: in the background, JOBS at a time; the verdict goes to LOG.res
run() { while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done; run1 "$@" >"$L/$1.res" & }
run1() { local log=$1 want=$2 t=$3; shift 3; timeout "$t" "$P" "$@" >"$L/$log.log" 2>&1; local rc=$?
  [ $rc = "$want" ] && ok "$log rc $rc" || bad "$log rc $rc (want $want)"; }
rm -f "$L"/*.res
for m in 00000000 00000001 00010001 01000000; do run smoke_$m 124 6 "$G" $m; done
run fight 0 300 --crop "$L/f.png" --crop-fight 30 "$G" 00000001
run foes 0 300 --test-foes --crop "$L/fo.png" "$G" 00000001
run script 0 300 --test-script "$G"
run input 0 300 --test-input "$G"
run title 0 300 --test-title "$G"
run inlive 0 300 --test-input-live "$G" 00000001
run npc 0 300 --crop "$L/n.png" --test-npc "$G" 00000000
for t in drug pet stack; do cp "$G/Save/0000.Ssv" "$L/d-$t.Ssv"; done # each check its own save
run drug 0 300 --test-drug --save "$L/d-drug.Ssv" "$G"
run loot 0 300 --crop "$L/l.png" --test-loot "$G"
for t in exit title; do rm -rf "$G-$t"; cp -r --reflink=auto "$G" "$G-$t"; done # these write their save
run flow_exit 0 120 --title --test-slot 0 --test-flow exit "$G-exit"
run flow_title 124 20 --title --test-slot 0 --test-flow title "$G-title"
run flow_warp 124 20 --test-flow warp "$G" 00000001
run extras 0 300 --test-extras "$G" 00000001
run camera 0 300 --test-camera "$G" 00000001
run pet 0 300 --crop "$L/p.png" --test-pet --save "$L/d-pet.Ssv" "$G"
run stack 0 300 --crop "$L/s.png" --test-stack --save "$L/d-stack.Ssv" "$G"
run zoom 0 300 --crop "$L/z.png" --test-zoom 2 "$G" 00000001
wait; cat "$L"/*.res; grep -q '^FAIL' "$L"/*.res && fail=1
grep -l 'loot: ok' "$L/loot.log" >/dev/null || bad "loot: no 'loot: ok'"
for f in script input title; do grep -q 'ALL PASS' "$L/$f.log" || bad "$f: no ALL PASS"; done
grep -l 'REWRITE DIFFERS' "$L"/*.log && bad "REWRITE DIFFERS"
grep -lE 'ERROR: AddressSanitizer|runtime error:|LeakSanitizer' "$L"/*.log && bad "sanitizer reports"
[ $fail = 0 ] && echo "ALL OK ($NAME)" || echo "FAILURES ($NAME), logs in $L"
exit $fail
