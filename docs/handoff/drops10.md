# Drops round 10 (drops10): a fresh corpse still blocks, and the respawn's load tick

Branch `worktree-agent-adf03ef5677af386b`, built on master e501d0f with warrior10 (`worktree-agent-a126bbb2365d9a118`) merged.
Sandbox `~/.cache/opensf-work/drops10`; its game, pfx and seed come from baseline-1214. A second sandbox, `drops10/b`, holds
fresh original runs of `death_act`, `death`, `death_w5` and `female_death`, all with `input.log`. `batch.sh MODE TAG SCEN...`
runs the scenarios one after another (`DW=` picks the sandbox, `SFPLAY=` the binary) and keeps each OpenSF run as
`osf.TAG`. `score.sh SANDBOX TAG BIN SCEN...` scores those runs. `before/sfplay` is the binary from before the changes and
`build-final/sfplay` the one from after. `asan/` is the ASan/UBSan build.

## Commits
- 0f46363: a killed enemy blocks until its first dying tick. Harness: `OSF_SECONDS`, `SFPLAY` also used for scoring in
  `compare.sh`, `sites.py` can be imported.
- the commit that carries this file: the respawn's load tick, `load_tick`, the `death_act.in` scenario, docs.

## Findings (original addresses)
1. **The gold drop was already right.** At a kill the original makes **two** gold draws (`0x45a030`):
   - the chance, `0x45a08c`;
   - the coin item `0x462d30(4,0,0)`, which draws nothing, placed at x + `+0x28` and y + `+0x2c` + 100 (`0x4663e0`);
   - the amount, `0x45a0de`: `(rand % (max-min+1) + min) * (100 + bonus) / 100`, at least 1. The bonus is `0x44f8b0` of the
     killer player (`+0x2a4 % 10`, only when that player's `+0x2d8` is 1). A net client makes no draws.

   `sf_combat_gold_drop` and `game_enemy_spoils` already do this, and nothing else drops: `game_enemy_spoils` is the only
   caller, and `game_enemy_killed` runs only in the test hooks. The handoff's "one gold draw" came from reading the two
   addresses as alternatives. In fact every index agreed up to frame 239; the divergence starts at frame 228.
2. **A killed enemy keeps its body until its own first dying tick.** The enemy tick runs the state (`0x459290`), then the
   vtable `+0xc` slot update (`0x45924a`, which calls `0x459f60`). That update turns the judgement status off only once
   `+0x258` is set, and `0x45bec0` sets `+0x258` on the first dying tick (`0x45bf9e`). In boss_gargoyles frame 228, the
   blow kills gargoyle 5, and gargoyle 3 (which ticks earlier) still has its x step stopped by 5's box. OpenSF dropped the
   body at the blow, so gargoyle 3 was a tick ahead from there on. Fix: `game_bodies` skips a dead enemy only when its
   `death_t != 0`.
3. **The respawn now has the same load tick as a gate.** On the last frame of the fall, `0x435b60` checks
   `+0x320 >= 0x78` and sets `+0x43c = 1` (`0x435df4`), the same request a gate makes. `0x41e4f0` checks `+0x43c` at its
   start (`0x41e825`): it then loads (`0x41c9a0`) and returns, so that tick does only the load. In `death`, frame 733 asks
   for the respawn, frame 734 is the sparkless load and frame 735 is the town. OpenSF's wait (`pdie_wait >= DEATH_WAIT`) was
   already right, but OpenSF had no rest tick, which put the town one tick early. Fixes:
   - `warp_rest` now applies to the respawn too.
   - A warp still pending at the next ticked frame makes that tick the load tick (`load_tick`). Before, on a loaded
     machine, where every frame ticks, OpenSF ran load + world + rest instead of load + world.
4. **death_w5 does not test the respawn.** It never falls in the original: there is no `0x435c5f` draw in either run.

## Scores (non-spark draws index for index, `sites.py --seq`, same stored original run before and after)
| scenario | before | after | original run |
|---|---|---|---|
| boss_gargoyles | 1149 | **2056/2056** | warrior10, fresh |
| death_act (new) | 654 (lag 1) | **705/705**; the post-respawn walk matches the original's positions | drops10/b, fresh |
| death | 675/675 | 675/675; per-frame spark counts are now equal around the respawn (sparkless 734 on both sides) | resid10 |
| death (fresh) | 612/612 | 612/612 | drops10/b |
| death_w5 | 1071/1206 | 1071/1206 (up to the script's end) | resid10 |
| female_death | 666/666 | 666/666 | bl15-L1; fresh drops10/b: 666/666 both |
| fight / kill_drop / boss_dusty_death / en_melee / warp | 499 / 767 / 457 / 1130 / 480 (all) | same | baseline-1214 / field10 / traps10 / warrior10 / baseline-1214 |
| warrior_road / war_melee1 / war_axe / war_fsword / war_dagger / war_sonic / war_heal / boss_dusty | 703 / 415 / 671 / 644 / 817 / 270 / 384 / 3080 (warrior10's numbers, same binary) | all the same, all draws | warrior10, fresh |

## Open
- `compare.sh` tries event lag 0 and 1 and keeps the first on a tie. On `death_act`, both trial runs scored 705, so it kept
  lag 0, and the rerun of lag 0 then gives 654. Lag 1, which every other scenario uses, gives 705/705 in three runs. A tie
  rule that prefers lag 1 would avoid this; not changed.
- death_w5's save (`hp=1`) never dies in the original, so the scenario needs a reason or a new setup.
- Not checked: pictures of the respawn shots, and sound.

## Checks
- Zero-warning builds: `build-final` (empty `CMAKE_BUILD_TYPE`) and `asan` (ASan/UBSan).
- ctest 2/2 on both.
- `timeout 6` on 00000000, 00000001, 00010001 and 01000000 gives rc 124 on both builds.
- `--test-script` (ALL PASS), `--test-input` (ALL PASS), `--test-clock 30 --test-fall` ("player up": the respawn happens),
  `--test-foes --crop x.png GAME 00000001` (foes: ok) and `--crop f.png --crop-fight 30 GAME 00000001` all exit rc 0 on both
  builds.
- No sanitizer reports. GAME = `drops10/gsmoke`, with pristine Mct files.
