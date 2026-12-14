# Bosses, round 9 (2026-12-14): handoff

Branch `worktree-agent-a5e67b799eef1b311`. Sandbox `~/.cache/opensf-work/bosses9` (game copy, Wine prefix, stored
original runs in `results/boss_*`, the pre-change OpenSF build in `build-old/`, `tmp/oldscore.sh NAME` scores it on a
stored run). Details and addresses: docs/formats.md "Differential run, round 9 (2026-12-14): the bosses".

## Harness
- `tools/difftest/mctpatch.py MCT [--spawn X Y] [--boss ATK HP] [--list]`: patches only the sandbox copy, keeps the
  pristine file as `.orig` and always patches from it; writes through a new file and a rename.
- `compare.sh`: `# spawnat: SCENARIO X Y` and `# bosspatch: ATK HP` lines; every `.orig` but 00000001's (enemy.sh's fixture,
  unchanged rule) is restored before each scenario; `TICKRUN_MINENEMIES` defaults to the patched map's enemy count (the
  original's probe waited for 20 and logged no enemies on a 7-enemy map).
- `sites.py --cnt` also skips OpenSF's `sf_walker_start` draws (the original side already skipped them).
- Scenarios: `boss_dusty`, `boss_dusty_death` now carry the directives; new `boss_frost` (01020002), `boss_purgatory`
  (01030002), `boss_earth` (01040002), `boss_gargoyles` (01050002), `boss_tower` (99000006): mksave Warrior 25, bosses'
  powers 3 and HP 40.
- mksave `partner=` (branch ab334d2d93c2f6545) not taken: no boss scenario needed it.

## Fixes (original addresses)
1. Player stagger push (`0x435870`, mover call `0x435994`): not walls only, kind mask -1; bodies stop it.
2. Drop tables (`0x417550`): each picked item is made and rolled before the next roll (loot hook in `game_drop_table`).
3. GETNEARPLAYERPOS (`0x430b30` -> `0x4143c0`): box-to-box gap with the player's 160 x 160 box.

## Scores (non-spark draws index for index, before -> after, same original run)
| scenario | before | after | ends at |
|---|---|---|---|
| boss_dusty_death | 64 | all 470 | - |
| boss_dusty | 183 | 183 | counts agree to frame 228; Warrior blow a tick early at 229 (combat) |
| boss_frost | 99 | 950 | frame 342: a script trap shot hits the player only in OpenSF |
| boss_gargoyles | 315 | 721 | frame 227: Warrior blow a tick early (combat) |
| boss_earth | 1090 | 1090 | frame 224: Golem position 8 units off (walker) |
| boss_purgatory | 255 | 255 | one-spark index drift at 100; counts agree to 229, then 1-2 unit enemy drift (walker) |
| boss_tower | 192 | 192 | frame 34: script trap shot hits the player only in OpenSF |

## Open
- Trap shots (`CREATEOPTIONANGLE` kind 0, `0x42a300`) hurt the player in OpenSF, never seen in the original (tower
  turret 10051002 at 262 units, frost turret 10051001 at 1840). Look at what stops the shot in the original: walls or
  the turret scenery at the start point, the option's box, its target flags 0x13.
- Enemy walker drifts (earth, purgatory) and the companion follow draw (purgatory tick 240): walker agent.
- Warrior first-blow timing (dusty, gargoyles): combat agent.
- Not looked at: the screenshots of the boss runs (pictures), boss death animations beyond the draw trace.
