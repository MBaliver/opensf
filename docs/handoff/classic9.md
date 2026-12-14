# Classic scenarios round 9 (classic9): Plasma's wall test, the companion's blow box

Branch `worktree-agent-ab3c0b20bb315320d` (off master 4d99486). Sandbox `~/.cache/opensf-work/classic9`.

## Commits
- `fd4c660` Plasma / Earth Spears / Lightning Storm: the wall test is 0x4145b0's exact free-area test, not the cell grid.
- `6ab36a1` Companion: the leap's / explosion's blow box is its object box from the landing to one tick after the state;
  enemies measure their gaps to it.
- (this file)

## Findings (original addresses)
1. **Plasma's wall test (`0x42b540`, also `0x42e7e0` Earth Spears, `0x42e240` Lightning Storm).** Each strike's spot is
   tested with the free-area test `0x4145b0(map, -1, spot, box, only_walls 0, mask 2, mode 0)`. That test checks wall
   objects by their exact rectangles, plus the judge cells. OpenSF used `sf_nav_box_walkable`, a grid with the walls
   rasterised onto 160-unit cells. That grid blocked the shaman's second bolt in `en_caster` (frame 228), which the
   original strikes. OpenSF now calls `sf_nav_area_free(..., walls_only 1, mode 0)`. Class-0 bodies (mask 2) are not
   modelled, as in `portal_room`. Those were the only two callers of `sf_nav_box_walkable` outside nav.c.
2. **The companion's object box after a Leap / Explosion (`0x460420`, `0x45f670`, gap `0x4143c0`).** The landing sets
   `+0x20..+0x2c` to the blow box (+-250 for the Leap in this run, from table 800+k row 17 / 2; +-320 for the
   Explosion). The box stays that way for the rest of the state and one tick more: the tick after the state ends,
   `0x45f670` copies the stat block's -80..79 back. The original's `partbox.log` shows +-250 from 305 to 342 and
   -80..79 from 343. During that extra tick the companion can be targeted again (state 2), so the enemies' distance
   conditions and target search see the big box. In `partner_fight` a goblin approaching the companion switched to its
   blow at frame 343, where OpenSF walked on for 4 more steps. The companion's chase toward it then started from a
   different spot. OpenSF: `sf_partner_ai.obj_half` (set at the landing, cleared at the top of the next tick outside
   states 7 and 10) and `partner_rect()` in play_game.c, used by `sf_enemy_blow_target`, `enemy_pick`, the target rect
   of `enemy_tick` and its `cgap`.
3. **idle, windows, talk are already complete.** Every draw OpenSF makes agrees (102/102, 566/566, 110/110). The rest
   of the "total" (261, 683, 114) are draws the original makes after the script's `end`, while it is left running
   until the cleanup. OpenSF stops at `end`. There is nothing to fix there. The score's denominator counts the whole
   original trace.

## Scores (non-spark draws agreeing / total of the original run; same stored original run before and after)
| scenario | before | after | note |
|---|---|---|---|
| en_caster | 267 / 552 | **552 / 552** | fresh original run today (the stored one predated the fixture fix) |
| partner_fight | 363 / 549 | **549 / 549** | shots p00..p08 within 0.0-0.8 % world diff |
| pickup | 156 / 361 | 156 / 361 | ends on the walker (below) |
| idle | 102 / 261 | 102 / 261 | = all OpenSF draws; the rest is after `end` |
| windows | 566 / 683 | 566 / 683 | = all OpenSF draws; the rest is after `end` |
| talk | 110 / 114 | 110 / 114 | = all OpenSF draws; the rest is after `end` |

## Ends on the walker (left to the walker agent)
- **pickup frame 168**: an approaching enemy in the original stops at (90861, 5326) at frame 167, where OpenSF walks on
  (its walker draw 0x4546e8 continues). The positions already differ by 1-2 units at frame 162 (90930,5309 vs
  90931,5311), after the enemy slid along y = 5301 -> 5309 (frame 153). That is a wall slide in `sf_walk_move`
  (0x454930). Everything before it agrees (player, companion, all other enemies).

## Still open
- partner_fight pictures: the "leap drawn on the ground vs lifted/translucent" and the "corpse fade" of round 5 do not
  show in this run's shots (p06 0.0 %, p07 0.1 %, p08 0.2 %). The leap's lifted/translucent drawing is not modelled.
  It needs a shot inside state 7 to compare.
- The class-0 bodies of mask 2 in `0x4145b0` (Plasma's test, the portal probe, the companion's landing test) are still
  not modelled.

## Checks run (final build)
Zero warnings; ASan/UBSan build in a separate dir with no sanitizer reports; ctest 2/2; `timeout 6` on 00000000,
00000001, 00010001 and 01000000 gave rc 124; `--test-script`, `--test-input`, `--test-input-live GAME 00000001`,
`--test-foes` (`--crop`), `--crop f.png --crop-fight 30 GAME 00000001` (rc 0, both builds) all pass. The plain `--crop-fight 30 GAME` (no --crop and map) never ends: it hung under ASan and was killed.

## Resume
```
export DIFFTEST_WORK=$HOME/.cache/opensf-work/classic9 DIFFTEST_DISPLAY_BASE=1100 SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
cmake -S . -B build -DCMAKE_BUILD_TYPE= && cmake --build build -j3   # a RelWithDebInfo build inlines bar_step: sites.py then miscounts the sparks
tools/difftest/compare.sh tools/difftest/scenarios/pickup.in --only osf
python3 -I tools/difftest/sites.py $DIFFTEST_WORK/results/pickup build/sfplay --seq
```
