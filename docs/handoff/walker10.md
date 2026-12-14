# Handoff: walker10 (the enemy walker's "wall slide")

Branch: `worktree-agent-a260caecb751229c6` (off master e501d0f). Sandbox: `~/.cache/opensf-work/walker10`.
Details and addresses: docs/formats.md, "Differential run, walker round 10".

## Finding
The walker (`0x454930`, and the jitter in `0x454310`) is not the cause in any of the four cases. It is unchanged.

1. **area_01000002: the enemies' tick order** (`0x429ce0`).
   - The objects pass ticks enemies by number, 14000000 + the Scenario.Mct record **id**. OpenSF used the file order.
   - 01000002 lists its nests' groups (ids 30000.., 30100..) before ids 0..35, so the wander-goal draws
     (`0x4545d5`, `0x4545eb`) went to the wrong enemies.
   - Enemy 47 (id 32) took the last pair instead of the second. In the original it walks +14/+15 x to (86848,24131);
     in OpenSF it walked -14 x to (86315,24050).
   - Fix: sfplay.c sorts the enemy pass by id (bats without a record go last, in slot order).
2. **pickup, boss_earth, boss_purgatory: event timing of the stored runs.**
   - pickup: the "slide" at y 5309 is a straight approach (its y step truncates to 0). The enemy aims at the player,
     who starts walking 1..2 ticks later in the original than OpenSF fired the click.
   - baseline-1214's run has no `orig/input.log`, so OpenSF used its `tick+N`.
   - Fresh original runs with `input.log` match fully, on master as well as on this branch.

## Scores (non-spark draws index for index; before = master e501d0f, after = this branch, same original run)
| scenario | original run | before | after |
|---|---|---|---|
| area_01000002 | baseline-1214 | 118 | **1480/1480** |
| pickup | baseline-1214 (no input.log) | 156 | 156 |
| pickup_n | fresh, walker10/results/pickup_n | 361/361 | 361/361 |
| boss_earth_n | fresh, walker10/results/boss_earth_n | 3171/3171 | 3171/3171 |
| boss_purgatory_n | fresh, walker10/results/boss_purgatory_n | 1426/1426 | 1426/1426 |
| walk | baseline-1214 | 406 | 406 |
| fight | baseline-1214 | 499 | 499 |
| cast | baseline-1214 | 283 | 283 |
| warehouse | baseline-1214 | 142 | 142 |
| partner_fight | baseline-1214 | 549 | 549 |
| warrior_road | baseline-1214 | 663 | 663 |
| mage_cast3 | baseline-1214 | 370 | 370 |

`_n` = the same `.in` run again on both sides in this sandbox, so the result dir has a new name. area_01000002 was
run with `OSF_END_EXTRA=4500`.

## Open
- pickup on baseline-1214 stays at 156 until the scenario is run again with `input.log` (baseline-1215 will do that).
- Not checked:
  - whether NPCs (12000000+) also tick by id rather than file order;
  - the class-0 bodies of mask 2 in `0x4145b0` (no case needed them).

## Checks
- Zero-warning build (empty CMAKE_BUILD_TYPE) and ASan/UBSan build; ctest 2/2 on both.
- Maps 00000000, 00000001, 00010001, 01000000 give rc 124 on both builds.
- `--test-script` and `--test-input` pass on both; `--test-foes --crop` and `--crop --crop-fight 30 GAME 00000001`
  give rc 0.
- No sanitizer reports.
