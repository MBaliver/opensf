# Handoff: order10 (the objects pass beyond the enemies; the class-0 bodies)

Branch: `worktree-agent-ad13d23969f6fbd0a` (merged walker10, b335eea). Sandbox: `~/.cache/opensf-work/order10`.
Details and addresses: docs/formats.md, "Differential run, order round 10".

## Findings
- `0x429ce0` walks the list sorted by `0x4298c0`, which inserts before the first larger number, so equal numbers keep
  their creation order. The numbers come from the Mct loader `0x427b50`:
  - scenery 10000000 + id;
  - NPCs 12000000 + id;
  - enemies 14000000 + id;
  - the companion 16000000 + player (`0x450211`);
  - Mct items 18000000 + id (none in the shipped maps);
  - the options (`0x429dd0`) and the dropped items (`0x427970`) share one counter at map `+0x14`, from 40000000.
- The type → class and constructor table is in `0x429600`. The scenery tick `0x45ddd0` and the item tick `0x458930` draw
  no `rand()`.
- NPC ids are in file order in every shipped map (`tools/difftest/mctorder.py GAMEDIR`), so no sort is needed. OpenSF
  now ticks the NPCs before the enemies. No map has both wandering NPCs and enemies.
- `game_tick_objects` now visits the options and missiles by creation serial, not by slot.
- Class 0 in `0x4145b0` is the solid Mct scenery (EXST status plus the Mct rect, `0x45e080`; `SetJudgementObject`
  `0x10005cb0`). OpenSF already had it as `nav->dyn`. Every only_walls 0 caller passes kind bit 2, and no caller uses
  mode 1. The portal probe and the companion's dash now pass walls_only 0, as the engine does; neither passes
  characters, so nothing changes in practice.
- mage_scenery (new): the Plasma lane stops at the bench in both games. 727, no non-spark difference.

## Score table (OpenSF-only reruns against the same stored original runs; before = b335eea, after = this branch)
Every scenario scores the same before and after:

| scenario | score |
|---|---|
| walk | 406 |
| talk | 114 |
| shop_buy | 86 |
| shop_services | 214 |
| warehouse | 142 |
| area_00000000 | 30 |
| area_00000001 | 898 |
| mage_cast2 | 600 |
| partner_fight | 549 |
| en_caster | 553 |
| fight | 499 |
| cast | 257 |
| hunter_fire1 | 461 |
| en_arrow0 / 1 / 2 / 3 | 74 / 97 / 86 / 64 |
| en_ranged | 579 |
| hunter_fan3 | 433 |
| boss_tower | 192 |
| boss_frost | 950 |
| bolt_wear | 461 |
| area_00000006 | 13771 |
| drug_fight | 288 |
| female_hunter | 461 |
| female_mage | 446 |
| harley | 109 |
| hunter_scenery (new) | 448 |
| mage_scenery (new) | 727 |
| hunter_volley | 408 |
| hunter_volley2 | 251 |
| mine | 297 |
| kill_drop | 605 |

## Open
- A bolt and the scenery. The disassembly says the option flight (`0x45f0d8`, only_walls 1) skips the character
  block. But the original's bolt ends on the bench on the tick a walls-only sweep that includes `dyn` would end it
  (hunter_scenery h04, h05). OpenSF keeps `dyn` in walls-only tests, which matches the pictures. A walls-only flight
  plus a touch of the box at the old spot ends the bolt one tick late. The scenery may also sit in the wall block
  `+0x40`; that is not checked.
- 00010003 id 55002 has rect 0,0,0,0. OpenSF gives it a -40..39 box; the engine would test a 1x1 point.
- Shots with target flags 4 would not stop on scenery. OpenSF does not keep the flags.
- The original's hover highlight on scenery is not drawn by OpenSF.

## Checks
- Zero-warning build and ASan/UBSan build; ctest 2/2 on both.
- Smoke 00000000, 00000001, 00010001, 01000000 → rc 124 on both builds.
- `--test-script`, `--test-input`, `--test-nav` (0 wrong), `--test-npc`, `--test-foes --crop`, `--crop --crop-fight 30`
  and `--test-order` pass on both builds.
- No sanitizer reports.
