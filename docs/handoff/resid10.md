# Residuals round 10 (resid10): volley target order, en_bat, warp, death

Branch `worktree-agent-a5e041e79f782c2a4` (off master e501d0f). Sandbox `~/.cache/opensf-work/resid10` (display base 1200;
`w2/` is a second work dir for OpenSF-only reruns, `before/` is e501d0f built for the before scores).

## Commits
- `3b1b0eb` Hunter volley gathers its targets in Scenario.Mct file order (SetJudgementObject answer order); `--test-order`
  checks the gather; `run_osf.sh` takes `OSF_SECONDS`.
- (last) harness note on the event lag, this file.

## Findings (original addresses)
1. **Volley target order (`0x438a90`).** `0x427ad0` is only the getter of the map's judgement block (`+0x48`). The query is
   `RKC_RPGSCRN_OBJECTBLOCK::SetJudgementObject` (RKC_RPGSCRN `0x10005cb0`), box +-2000 around the player, flags 0. It walks the
   block from its head (next `+0x3c`) and puts every object whose box (position `+4`/`+8` + rect `+0x28..+0x34`) meets the query
   box at the head of the answer (`RKC_RPGSCRN_OBJECTDISP::Insert(0)`, `0x10006890`): the answer is the block reversed, oldest
   object first. The block only changes through `OBJECTBLOCK::Insert(0)` (`0x10005820`, head) and `Delete`: at a character's
   build (`0x453aa0`), on entering a map (`0x429a40`, character list sorted by number, `0x4299e0`), the player (`0x434bb0`);
   removed when a character is freed (`0x4297e0`, `0x429b20`) or a map is left (`0x429ab0`, `0x434c10`). Enemies are built in
   Scenario.Mct file order (14000000 + n) and never rebuilt (RESSURECT reuses the object), so the gather is **file order**.
   OpenSF walked slots (bodiless enemies sit in the last slots, reversed) and tested the centre; now it sorts by `mct_idx`
   and tests the body box. The combat8 run's reversed fourth volley (frame 158) did not come back: a new original run of
   `hunter_volley2` agrees in all five volleys, up to OpenSF's Save and Exit (629 draws; the original takes the YES later and
   goes on). Other callers of the same query on the same block: `0x4145b0` (free area), `0x414990` (swept move) — any hit
   blocks, order does not matter; `0x45e1e0` (option objects: missile hits), `0x460420` / `0x460a00` / `0x461c40` (companion
   leap, dash, Explosion), `0x41f4d0` (debug overlay, second pass). OpenSF still walks slots in those; it only matters on maps
   with bodiless enemies or with more than one candidate per hit.
2. **en_bat.** A new original run (with `input.log`, so `OSF_EVENTS`) agrees in all 2327 non-spark draws, before and after.
   The 13 draws of the old run were not reproduced (that run had no `input.log`; its end is the Save and Exit).
3. **warp.** The one draw is the Save-and-Exit key draw (`0x44c9b2` in the save writer `0x44b580`). In the original the YES
   press saves in the frame it is taken, before that frame's HUD sparks; a world click acts a frame later. compare.sh picks one
   lag for the whole run, and the walk click needs lag 1, which puts the save one frame of sparks late. A hand-made replay
   (walk click lag 1, YES lag 0) gives 475/475. Harness, not game; noted in `tools/difftest/README.md`.
4. **death.in / death_w5.in.** With female9's `DEATH_WAIT - 1`, `death` agrees in all 675 non-spark draws, the save included
   (the extra draw at tick 495 is gone). `death_w5` agrees in all 1071 draws OpenSF makes up to the script's `end` (the
   original goes on past it; `OSF_END_EXTRA` would extend it).

## Scores (non-spark draws agreeing, same stored original run before (e501d0f) and after)
| scenario | original run | before | after |
|---|---|---|---|
| walk | baseline-1214 | 406 | 406 |
| fight | baseline-1214 | 499 | 499 |
| warp | baseline-1214 | 479 | (not rerun) |
| warp | resid10 (input.log) | 474/475 | 474/475 (475 with the mixed-lag replay) |
| hunter_fan1 | baseline-1214 | 416 | 416 |
| hunter_fan3 | baseline-1214 | 433 | 433 |
| hunter_volley | resid10 | 428/428 | 428/428 |
| hunter_volley2 | resid10 | 629 | 629 (to OpenSF's save) |
| en_ranged | resid10 | 450/571 | 450/571 |
| en_hole | resid10 | 1620/1620 | 1620/1620 |
| en_bat | resid10 | 2327/2327 | 2327/2327 |
| death | resid10 | 675/675 | 675/675 |
| death_w5 | resid10 | 1071 | 1071 (to the script's end) |

The fixture scenarios have no bodiless enemies, so the order fix changes no score here; it shows on maps with Enemy Holes.

## Still open
- en_ranged is 450/571 on the new original run (first mismatch frame 452, an AI choice `0x45cc2b` one tick off around a
  hit `0x444868`); enemy-ai round 2 had 579/579 on its own run. Not looked into.
- The event-lag convention (finding 3): a per-event lag (menu presses lag 0, world presses lag 1) would close warp and
  similar ends; it needs to know which presses hit a window.
- The other users of the box query (finding 1) still walk OpenSF slots.
- The machine was loaded (load average up to 27): `run_osf.sh`'s 60 s limit cut OpenSF runs short; use `OSF_SECONDS=400`.

## Checks
Zero warnings (fresh build `resid10/wcheck`, ASan/UBSan build `resid10/asan`); ctest 2/2; `timeout 6` on 00000000,
00000001, 00010001, 01000000 rc 124 with both; `--test-script` (0 FAIL), `--test-input`, `--test-foes --crop x.png GAME
00000001`, `--crop f.png --crop-fight 30 GAME 00000001`, `--crop o.png --test-order GAME 00000001` (volley gather: yes) rc 0
with both. No UBSan or ASan reports; LeakSanitizer reports only in unknown modules on the offscreen GPU path (none with
`SDL_RENDER_DRIVER=software`), as female9 saw.
