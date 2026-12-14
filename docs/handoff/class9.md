# Handoff: class9 (Magician and Hunter scenarios)

Branch: `worktree-agent-a343c5cfe0b0380fb` (merge-walker7 merged first). Sandbox: `~/.cache/opensf-work/class9`.

## Findings
1. **Plasma (`0x42b540`), Earth Spears (`0x42e7e0`), Lightning Storm (`0x42e240`)** test each lane's spot with
   `0x4145b0(map, -1, spot, box, 0, mask 2, mode 0)`: exact wall rectangles, scenery, judge cells. OpenSF used the
   rasterised 160-unit grid (`sf_nav_box_walkable`) and dropped a Lightning Storm lane near a wall that the original
   kept (one `rand() & 3` at `0x42e3c1`, frames 363/367 of `mage_cast2`). Now `sf_nav_area_free` (play_game.c run_step).
2. **HUD bar sparks (`0x4039f0`) depend on HP/MP** (target width `cur*206/max`, test `n*n*s/200 < w - 3`): a spark
   difference is a real HP/MP difference or a stream already apart. Re-read from the disassembly: OpenSF's bar_sparks agrees.
3. **The remaining "cast timing" differences were the harness**: the original took some presses 2..3 frames after they
   were fired (`mage_cast3` 400 -> 403, `hunter_fire1` 300 -> 303, repeatable in one batch) or fired them late
   (`mage_cast1` tick+402 for 400, the same in two runs). Seen in the player's input block (`+0x3f8`: `+0x8/+0x10` left
   held/press, `+0x24/+0x2c` right).
4. **Lost trace record**: the rand() cave reserves its ring slot before writing it; tickrun.py could copy an all-zero
   record, which dropped out of the logic thread and shifted every later index by one (`mage_cast3` fresh run, frame 130).

## Harness changes (tools/difftest)
- `tickrun.py`: `TICKRUN_INPUT` (always on via run_original.sh -> `orig/input.log`): the input block's mouse words per
  change; copies trace records only once written; `PTGT=1` also logs the input block, busy flag, hovered object.
- `osf_events.py` + `run_osf.sh OSF_EVENTS` (compare.sh sets it to `orig/events.log`; `OSF_EVENTS=` turns it off): OpenSF
  replays each event at the original's firing tick, a mouse press/release at the frame the game took it minus one.
- `trace.py`: an all-zero record of an older run stays in the logic stream (frame 0).

## Scores (non-spark draws agreeing / total, `sites.py --seq`)
| scenario | set A (today's given runs) before -> after | set B (fresh runs with input.log) before -> after |
|---|---|---|
| mage_cast1 | 368 -> 442/442 | 368 -> 442/442 |
| mage_cast2 | 422 -> 600/600 | 422 -> 600/600 |
| mage_cast3 | 370 -> 370/549 | 116 -> 532/532 |
| hunter_fire1 | 292 -> 292/461 | 162 -> 498/498 |
"before" = merge-walker7 HEAD with its own harness, "after" = this branch, each against the same stored original run.
Set A's mage_cast3/hunter_fire1 stay at 370/292: those runs have no input.log, so the late press (403, 303) cannot be
placed; on set B (same scenarios, new runs) every draw agrees.

## Open
- Set A runs without input.log keep the late-press divergence; rerun the original to compare.
- Why the original's probe fires/takes some events late at the same spots run after run (tick+402 in mage_cast1 twice)
  is not known (probe load at that frame?); the input.log route makes it irrelevant for the comparison.
- Other scenarios were not rerun with the new OSF_EVENTS default (it only moves events to where the original had them;
  title-start scripts are left alone).
