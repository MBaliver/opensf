# Handoff: traps10 (script trap shots), 2026-12-14

Branch `worktree-agent-a1c7453f8471006dc` (off master e501d0f). Sandbox `~/.cache/opensf-work/traps10` (display base 1000):
fresh original runs in `results/` (boss_tower, boss_frost, mage_cast1, female_mage, boss_dusty_death; walk, fight, cast, warp,
mage_cast2 copied from baseline-1214), pre-change OpenSF results in `stored/*-old`, binaries `sfplay-old` (e501d0f) and
`sfplay-new2` (this branch), `run.sh SCEN [--only osf]`, `reg.sh TAG BIN SCEN...`, `chk.sh` (the checks).

## Findings (original addresses)
1. **CREATEOPTIONANGLE op 4 is the speed and op 6 the draw height** (`0x430f80` op 30 -> `0x42fdc0` args 6/7 -> record `+0x20`/`+0x24`
   -> `0x42a300` creation words `+0x48`/`+0x54` -> option object `[0x46]`, the step that `0x45e1e0` multiplies by the age). The turret scripts pass
   80 and 350. OpenSF flew the shots at 350 (and drew them at height 0). Same layout as a bolt (speed at `+0x48`, 350 = height).
2. **A trap shot's first tick is the tick after the command.** Op 30 only queues the record; the object is made in the effects pass
   (`0x42fd60`, after the object pass `0x429ce0`). OpenSF now sets `born_in_pass`, as for an enemy's arrow.
3. **The original's trap shots do hit the player.** The "never hits in the original" note was wrong: in `boss_tower` the original's hit is in
   frame 36 (OpenSF 35), in `boss_frost` frame 384 (OpenSF 383, and at 342 the 350-speed shot reached a player 1840 units away).
   Nothing about walls, the turret scenery, the box (-30..30) or the target flags (0x13) differs; `0x45e1e0`'s strike window for kind 0 opens
   at age 0 and never closes (`+0x15c` 0, `+0x160` -1).
4. **The 00000001 trap (mage_cast1 / female_mage) is no longer a divergence** on fresh original runs (with `input.log`): both agree on every
   draw with master and with this branch (412/412, 451/451). It was the late-press harness issue class9 fixed. Trap jets (kind 2) unchanged.

## Scores (non-spark draws index for index, `sites.py --score` / `--seq`, same stored original run before and after)
| scenario | master e501d0f | this branch | original run |
|---|---|---|---|
| boss_tower | 196 (frame 34/35: trap hit a tick early) | **258** (frame 43: walker goal pair) | fresh (traps10) |
| boss_frost | 950 (frame 342) | **1970/1970** | fresh (traps10) |
| mage_cast1 | 412/412 | 412/412 | fresh (traps10) |
| female_mage | 451/451 | 451/451 | fresh (traps10) |
| boss_dusty_death | 457/457 | 457/457 | fresh (traps10) |
| walk | 406/406 | 406/406 | baseline-1214 |
| fight | 499/499 | 499/499 | baseline-1214 |
| cast | 283/283 | 283/283 | baseline-1214 |
| warp | 479 | 479 | baseline-1214 |
| mage_cast2 | 600/600 | 600/600 | baseline-1214 |

Speed alone (without the first-tick delay) gave boss_tower 199 (hit at 35 against 36) and boss_frost 1140 (hit at 383 against 384).

## Open
- `boss_tower` frame 43: an enemy's walker-goal pair (`0x4545d5`/`0x4545eb`) a tick early in OpenSF, then small enemy position drifts
  (frame 85: 5 enemies 10..200 units apart): walker area (handoff15 item 1). The player's position after the trap's stagger push agrees.
- Trap jets (kind 2) also go through the queue; they agree where they fire in 00000001, so they were left alone. Not checked on other maps.

## Checks
Zero-warning build (`build/`, empty CMAKE_BUILD_TYPE) and ASan/UBSan build (`build-asan/`), ctest 2/2, `timeout 6` on 00000000, 00000001,
00010001, 01000000 rc 124 with both, `--test-script` and `--test-input` ALL PASS, `--test-foes --crop x.png GAME 00000001` and
`--crop f.png --crop-fight 30 GAME 00000001` rc 0 with both; no sanitizer report in any log.
