# Warrior round 10 (warrior10): the "blow a tick early"

Branch `worktree-agent-a126bbb2365d9a118` (from master e501d0f). Sandbox `~/.cache/opensf-work/warrior10`: game, pfx and
seed come from baseline-1214. Fresh original runs are in `results/`. The master OpenSF runs are in `results/*/osf.before`,
and the master binary is `before/sfplay`. A second sandbox, `osb/`, holds the OpenSF-only reruns of stored baseline
runs (warp, warrior_road_b14). `batch.sh full|osf SCEN...` runs scenarios one after another (`DW=` picks the sandbox).

## Findings (original addresses)
1. **boss_dusty, boss_gargoyles and war_heal: the harness.** On fresh original runs (with `input.log` and `OSF_EVENTS`),
   master already gets boss_dusty 3080/3080 and war_heal 384/384. boss_gargoyles gets past its old frame 227 and now
   stops at frame 239 (finding 5).
2. **warrior_road was not the harness.** A fresh run still gave 663 with master. At frame 249 the chain's lunge (step 2,
   state 0x11, `0x4372b0`) carries the Warrior into a gate of 00000001. The warp (`0x426200`, both branches, the
   map change at `0x42739d`) resets the player: busy `+0x2dc = 0`, state `+0x314 = 1` (stand, `0x434ef0`), pending
   `+0x318 = 0`, counter `+0x308 = 0`. OpenSF kept playing the chain after the load. Fix: `sfplay.c`'s warp block makes
   the player stand and clears the blow flags and the queued blow.
3. **The original's load takes an engine tick of its own.** The warp is asked for in tick 249. Tick 250 is only the
   load (item builds, no HUD sparks, no world). OpenSF loaded at the end of 249 and ran the world in its next tick, so
   input-timed events after a warp met the world one tick later than in the original. Fix: after a gate's load, the
   next tick is a rest tick (`warp_rest`: `wtick = 0`). A respawn still loads one frame ahead (`DEATH_WAIT - 1`,
   female9) and gets no rest tick. That case is not changed, because no stored run was available to check it.
4. **The next-blow rule (no code change).** `0x449a40` queues a right press even while busy: it writes the target
   `+0x1264`, the angle `+0x1268` and the pending state `+0x318`. The dispatcher runs `+0x314` while `+0x2dc` is 1,
   otherwise it takes `+0x318`. Step 0 (`0x4364e0`) writes `+0x318 = 0xe` on entry. The last step (`0x4372b0`) and the
   swings (`0x435e60`) end with `+0x318 = 1`. So a press made during a chain is lost when the chain ends, which is what
   OpenSF does.
5. **Open: boss_gargoyles frame 239.** At the kill the original makes one gold draw (`0x45a08c`/`0x45a0de`) before the
   death effect (`0x45bfba`); OpenSF makes two (`sf_combat_gold_drop`). This was not investigated (drop code, not the
   Warrior).

## Scores (non-spark draws agreeing, `sites.py --score`, same stored original run before and after)
| scenario | master | this branch | original run |
|---|---|---|---|
| warrior_road | 663 | **703/703** | fresh (warrior10) |
| warp | 479 (memory) | **480/480** | baseline-1214 |
| boss_dusty | 3080 | 3080/3080 | fresh |
| boss_gargoyles | 1149 | 1149 | fresh (old run: 721) |
| war_heal | 384 | 384/384 | fresh |
| war_melee1 / war_axe / war_fsword / war_dagger / war_sonic | 415 / 671 / 644 / 817 / 270 | same | fresh |
| en_melee | 1130 | 1130 | fresh |
| fight / fight_w5 / cast / walk / pickup | 499 / 494 / 283 / 406 / 156 (memory) | same | baseline-1214 |

## Checks
Release build (empty `CMAKE_BUILD_TYPE`) and ASan/UBSan build (`warrior10/asan`), both with zero warnings. ctest 2/2.
`timeout 6` on 00000000, 00000001, 00010001 and 01000000 gives rc 124 on both builds. `--test-script`, `--test-input`,
`--test-foes --crop` and `--crop f.png --crop-fight 30 GAME 00000001` exit 0 on both builds. No sanitizer reports.
