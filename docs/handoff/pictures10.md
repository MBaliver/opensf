# Pictures round 10 (2026-12-14)

Branch `worktree-agent-a2f27ecceefcf990f`, starting from master e501d0f. Commits:

- `5af34e8` Character creation: the portrait slide draws its counter before counting it (0x423ca0); harness page/watch logs, leap shots
- `7770200` docs: pictures round 10 findings; README: TICKRUN_WATCH
- `b40c744` Enemies with no live target and the companion of a fallen player are not drawn or picked (0x458f70 -> 0x45921d, 0x45f670 -> 0x45f8d0)
- (this file)

Renders (not in the repo): `~/Projects/opensf-renders/2026-12-14-pictures10/` (LEIAME.md).

## Findings

1. **The portrait slide (fixed; `0x423ca0`, the page `0x482d90`, slide counter `0x482da0`).** The portrait click (`0x42426e`..`0x4242cf`) sets 1000 only after that tick's draw. Each later tick draws the counter (`0x424731`) and then counts it (`0x424883`); 1020 (`0x3fc`) draws the full `0x61` px and clears it. ESC or BACK sets 2000 (`0x42402e`) before the draw at `0x4241b3`; `0x424608` counts it while below `0x7e4`. Confirmed with the new `page.log` (1000 is held for one tick). OpenSF counted before drawing, so the slide ran 2 ticks (10 px) ahead. The picture7 anchor (`0x482d2c+0x10`) was not needed: the title t0 already lines up, and the page's own counter showed the order.
2. **The companion's Leap (no change; `0x460420`).** The original draws it on the ground, the same as OpenSF. The draw is SetObject at GetHeight of `[esi+0x58]`, with no lift. New tick-synced shots `l1`..`l6` (state 7, ticks 290..341) give 0.0..0.3 %. The female9 note came from unsynced shots.
3. **war_dur `d01` (no change).** The golem is the same: 0.2 % of the world. The rest is blood.
4. **Behind the gate in 00000005: enemies and the companion while the player lies fallen (fixed).**
   - Enemies (`0x458f70`): with no live target within 5000 (`0x459500`; a passive companion does not count), the tick takes the idle default at `0x45921d`. It skips the state dispatch `0x459290`, which holds the SetObject, so the enemy is not drawn and not picked.
   - The companion (`0x45f670`): when the owner's HP is ≤ 0, it jumps from `0x45f6cc` to `0x45f8d0`, past its state `0x45f960`.
   - OpenSF already modelled the AI side. It now also leaves these actors out of the draw and the pick (`enemy_t.asleep`, `partner_t.asleep`).
   - Ruled out: the occluder fade (the door *is* faded) and the view map (`[0x48ce04]+0xc` keeps 00000005's runner until the respawn, tick 734, `watch.log`).
5. **Harness.**
   - `TICKRUN_WATCH=ADDR,[PTR]+OFF,..` logs dwords to `orig/watch.log` whenever they change.
   - Title scripts log the creation page to `orig/page.log`; `events.log` records the t0 epoch.
   - `partner_fight` has the leap shots.

## Before / after

Draws: OpenSF-only reruns of master e501d0f ("before") and of this branch ("after"), both against the same stored original runs, scored with `sites.py --score` using the matching binary.

| scenario | draws before | draws after | pictures changed (world %) |
|---|---|---|---|
| partner_fight | 549 | 549 | none |
| title_new | 20 title draws | 20 | n_slide_mid 8.9 -> 0.0 |
| title_female | 20 title draws | 20 | n_slide_mid 8.0 -> 0.0 |
| credits | 26 | 26 | none |
| death | 675 | 675 | d01 0.8 -> 0.4, d02 0.8 -> 0.3, d03 0.8 -> 0.3 |
| windows | 683 | 683 | none |

With the hidden-actors fix (against the 5af34e8 sweep), draws are unchanged:

| scenario | shot | world % before | after |
|---|---|---|---|
| area_00000005 (650) | s19000 / s22000 | 0.8 / 0.9 | 0.4 / 0.5 |
| area_00000003 (1468) | s16000 | 7.2 | 5.7 |
| area_00010001 (916) | s13000 / s16000 | 2.1 / 1.7 | 1.2 / 0.8 |
| area_01000004 (12163) | s10000 / s13000 | 2.1 / 11.3 | 0.3 / 9.9 |

## Sweep (all 43 scenarios with shots, OpenSF-only against the baseline-1214 originals, binary 5af34e8)

Shots above 0.5 % of the world, grouped by cause:

- **Fixed in this round (hidden actors):** area_00000003 s16000, area_00000005 s19000/s22000, area_00010001 s13000/s16000, area_01000004 s10000/s13000, area_01000003 s10000/s13000 (5.6/5.4; the enemy at the top left is the same case, not rerun).
- **Open, the biggest remaining cause: big scenery over the player.** The original fades whole buildings, arches and gates over the player, but OpenSF sorts them before the player or fades less:
  - area_00000004 s4000/s7000 6.3/6.5 and s10000/s13000 2.1;
  - area_01000004 s13000 (the 9.9 that remains);
  - warehouse w00/w01 4.6/7.7;
  - area_01000003 (the gate pillar);
  - probably area_00010002 1..2 %, area_00010005 s19000/s22000 2.5/2.9, area_01000002 s7000 5.9 (not inspected one by one).

  In area 4, the arch objects 1268/1316/1308/1284/1307 (slot 14) have world rects at y 4100..4400, while the player is at 5208..5367. Either the original's rects or its per-layer display cells sort differently.
- **Scroll offset / gameplay divergence:** warrior_road w01/w02 27/23 % (camera offset (31,-14); 6.4 % after the offset), pickup p05 16.3 (offset (-6,4); 3.4 after), area_00000003 s16000/s19000 (the player dies in the original).
- **Talk box:** talk t04..t07 ~3 %: the original shows an empty talk box at the bottom that OpenSF does not.
- **First-frame compass:** the x00 shots of cast, equip, fight, fight_w5, hunter_*, idle, inventory, mage_cast*, partner_fight p00, walk, warp and warrior_road w00, at 1.0..1.3 %. The compass's start animation is one step apart (known).
- **Small (0.5..1.5 %), not classified:** area_00000001 (blow/blood), area_00010000, area_01020000, area_01020001 s22000, mage_cast1 s06 1.5, mage_cast2 s02/s05 1.9/2.5, cast c02 1.5, hunter_fire1 f04, shop_services v06, partner_fight p02.
- Still open from earlier rounds: title n_title_again 2.3/1.7 (the rebuilt title's delay).

## Checks

Both builds below have an empty CMAKE_BUILD_TYPE: the normal one, and ASan/UBSan (`-fsanitize=address,undefined`) in a separate sandbox directory.

- Zero warnings on both builds.
- ctest: 2/2 on both.
- `timeout 6` on 00000000, 00000001, 00010001 and 01000000: rc 124 on both.
- `--test-script` ALL PASS, `--test-input` ALL PASS, `--test-title` (title and select) ALL PASS, `--test-foes --crop x.png GAME 00000001` rc 0, `--crop f.png --crop-fight 30 GAME 00000001` rc 0. All on both builds.
- No sanitizer reports in any log.
- GAME is a sandbox copy with a pristine `00000001/Scenario.Mct`.
- Regression: draws did not drop on partner_fight, title_new, title_female, credits, windows or death (table above).
