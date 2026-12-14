# Round 10 follow-ups of resid10 (query10): objects order, box-query order, the load frame

Branch `worktree-agent-a62ed49f7eaac7b27` (resid10 `worktree-agent-a5e041e79f782c2a4` merged first). Sandbox
`~/.cache/opensf-work/query10` (display base 1200; `wb`/`wa`/`wf`/`wd1`/`wd2` are OpenSF-only work dirs, `src-before` is the
merge state, `src-a2` the tree after the first two fixes, `src-a3` the final tree).

## Commits
- `2da6cdc` Objects pass ticks the option objects in the order made, not by slot (en_ranged 571/571).
- `995f24d` Box-query callers walk the enemies in Scenario.Mct file order (`world_enemy_order`); `query_hole.in`.
- (next) the replay clock counts the original's load frame (warp 475/475); docs, this file.

## Findings (original addresses)
1. **en_ranged frame 452 (objects pass order).** Two goblins' arrows reach the player in the same tick. `0x429ce0` ticks the
   option objects (40000000+) in the order made; OpenSF walked its missile slots, which get reused. The original rolled the
   older arrow first (hit 200 against evasion 80, 98 %) and both hit; OpenSF rolled the other one first (hit 170, 90 %) on
   the same `rand()` value 93 and missed. Nothing in walker7/combat8 broke it: the slot order matched the order made by
   chance in enemy-ai round 2's run. `game_tick_objects` now takes the live objects by `serial`, smallest first; one made
   during the pass comes last and runs in it (as in `0x429ce0`), unless `born_in_pass` says otherwise. en_ranged 450 -> 571/571.
2. **Box-query order.** In `0x45e1e0` the answer of `SetJudgementObject` is walked from index 0, and the nearest body is
   kept with a strict `<` (`0x45ecf4`): the first in block order (oldest first, Scenario.Mct file order) wins a tie. The
   enemy walks of the option tick (`game_opt_shot_hits`, the player's bolts, `game_fx_strike` and its volley arrow), the
   companion's leap (`0x460420`), dash (`0x460a00`) and Explosion (`0x461c40`) now use `world_enemy_order`: file order, then
   the enemies from no file by slot. The same helper does the volley gather and the enemies' tick order in sfplay.c.
   Where it shows: `query_hole.in` (Warrior 50, an Enemy Hole as file entry 0 beside the player, a goblin entry 1 that walks
   up to it, Explosion twice). The original rolls the hole first, then the goblin: `0x413e26`, `0x412b2a`, `0x413e26`,
   `0x412b2a`, the goblin's stagger `0x4598cb` last (frames 74 and 126). OpenSF before put the goblin first, with its stagger
   draw in the middle. The index-based score is 559/559 both before and after: the draw count is the same, only the callers
   differ. Read the callers to see it.
3. **Event lag: the cause was the load frame, not window presses.** Treating a press on the ESC window as lag 0 fixed `warp`
   but broke `en_ranged` (571 -> 568) and `walk` (406 -> 405). In `en_ranged` the YES fires at tick 585, is taken in frame 586
   and saves in frame 586, which is the same step as a world click, so it needs the same lag. `warp` differs because of its
   map load. The original loads in a frame of its own: the frame counter `+0xa0a4` moves, and that frame has only the save
   key `0x44c9b2` and the item rolls, with no world tick and no sparks (warp: frame 48 is the trigger, 49 the load, 50 the
   next sparks). OpenSF loads at the end of the trigger's tick, so after every warp or respawn its tick number was one behind
   the original's frame number, and every event after a load acted one frame late. sfplay now counts the load as a tick of
   the replay clock (`replay_ticks++` in the warp block). The game's timing and the draw indices do not change. With this,
   one lag (1) fits every press: warp 474 -> 475/475. death, female_death and boss_dusty_death now keep lag 1 instead of 0,
   with the same scores.

## Scores (non-spark draws agreeing, `sites.py --seq`, same stored original run before and after)
"before" = merge state (resid10 tip), "after" = this branch's final tree.
| scenario | original run | before | after |
|---|---|---|---|
| en_ranged | resid10 | 450/571 | 571/571 |
| warp | resid10 (input.log) | 474/475 | 475/475 |
| walk | baseline-1214 | 406 | 406/406 |
| fight | baseline-1214 | 499 | 499/499 |
| partner_fight | baseline-1214 | 549 | 549/549 |
| en_hole | resid10 | 1620 | 1620/1620 |
| en_melee | bl15-L3 (baseline-1215 in progress) | 1123 | 1123/1123 |
| mage_cast2 | baseline-1214 | 600 | 600/600 |
| hunter_volley | resid10 | 428 | 428/428 |
| query_hole (new) | query10 | 559 (callers in the wrong order at frames 74/126) | 559/559 (callers agree) |
| death | resid10 | 675 | 675/675 |
| death_w5 | resid10 | 1071 | 1071 (up to the script's end) |
| female_death | bl15-L1 | 666 | 666/666 |
| boss_dusty_death | bl15-L2 | 457 | 457/457 |
(death..boss_dusty_death "before" = the tree after the first two fixes, which leave the replay clock alone.)

## Still open
- The other ties against the box query's order are not modelled: player against companion for an enemy missile (OpenSF:
  the player wins a tie), and solid scenery against an enemy (`scenery_nearest`: the enemy wins a tie; in block order the
  scenery, 10000000+, comes first). Exact ties are rare.
- `sites.py --score` compares draw indices only. A swap of two same-sized draw groups, like query_hole before the fix, does
  not show in it. A caller check would need an address map from OpenSF's functions to the original's.
- The stored runs of other scenarios with a warp or a respawn were not rerun. Their kept lag may move from 0 to 1 (it did
  for the three death scenarios, with the same scores).
- No unit test for the objects-pass order; en_ranged in the harness covers it.

## Checks
Zero warnings (fresh build `query10/wcheck`, ASan/UBSan `query10/asan`); ctest 2/2 on both; `timeout 6` on 00000000,
00000001, 00010001, 01000000 rc 124; `--test-script` 69 PASS 0 FAIL; `--test-input` ALL PASS; `--crop o.png --test-order GAME
00000001` (effects newest first and volley gather: yes); `--test-foes --crop x.png GAME 00000001` foes: ok; `--crop f.png
--crop-fight 30 GAME 00000001` rc 0. All on both builds, with no sanitizer reports. GAME = `query10/gtest` (pristine Mct files).
