# Handoff: loot round 10 (2026-12-14)

Branch `worktree-agent-a6ebd64eea2320148`, off field round 10 (`worktree-agent-a7022f150fc8d42a5`, 8e12fd8, merged first).
Sandbox `~/.cache/opensf-work/loot10` (display base 1300; original memory probes in `loot10/probe`; OpenSF-only
regression in `loot10/reg-{before,after,after2}`, before = a detached worktree of 8e12fd8 in `loot10/before`).

## Commits
- 14fe99e Enemy Hole: loot and scenario tell on its dying tick (0x45bec0), after the blow's wear roll; tickrun `TICKRUN_ITEMS`
- 6c9ab17 Jet puff 20009: script effect box relative to its spot; empty-box scenery sorts as its point
- d5dfaca docs (formats.md, catalog rows, tickrun README)
- 2f1a5b6 Trap jets sort by their strike strip; tickrun `TICKRUN_SCENERY`; docs: boxes confirmed from memory
- (last) this file

## Findings (confirmed against the original)
- **The Enemy Hole's drop was never an empty candidate list.** The item manager's template lists (`[0x48ce14] + cat*4`,
  linked by `+0x8c`, built once by `0x462f80`, freed by `0x462a60`) were dumped from the original in `breakable`: full
  (1264 / 1281 / 239 / 31 / 45), and pool 103 finds the same weights as OpenSF (weapons 302000, accessories 222000).
  Nothing filters them by map, level or class, so `kill_drop`, `shop_*` and `sell` need no change.
  `0x465500` reads the level at `+0xc0` for weapons and armour, `+0x90` otherwise (jump table `0x46562c`).
- The real difference is the draw order in frame 98: the original's blow draws hit, spark `& 3` (`0x4361cd`), absorption
  (`0x44fa77`), damage (`0x412cf3`), **the weapon wear roll (`0x4362d5`)**, and only then the hole's drop table
  (`0x4175ff`, `0x41763d`) and gold (`0x45a08c`, `0x45a0de`). A bodiless enemy (`+0x14` 0) rolls its loot on its own
  dying tick in `0x45bec0` (no effect 21010: `0x45bf9b`; scenario told on the same tick: `0x45c297`). OpenSF rolled the
  hole's loot inside the blow, one draw early, so it took slot 2 (pool 103, an item: 60 draws) where the original took
  slot 6 (pool 0: misc id 1, fixed, no draws). Fixed in `game_enemy_dies` / `game_corpse_tick` / sfplay's enemy pass.
- **Jet puff 20009** (`OPTION 11000007`, 11 additive cells fading 1000..50: the streak and the floor puff): OpenSF drew it
  but sorted it under the jet machine. Memory dumps: the puff's option box is `(op5+1, op6+1)` *relative* to its spot
  (`(2,2,2,2)` / `(0,0,0,0)`); the nozzle sceneries 58000/58001/56000/56001 (vtable `0x476de8`, built at `0x45dca8`) have the
  box `(0,0,0,0)` (OpenSF used a +-40 stand-in for empty Mct boxes; kept for walking/picking, the sort now uses the point);
  a kind-2 jet's box is its strike strip.

## Scores (non-spark draws in order, `sites.py --score`, same stored original run before/after)
| scenario | before (8e12fd8) | after |
|---|---|---|
| breakable | 218 | **310** |
| kill_drop | 767 | 767 |
| shop_buy | 86 | 86 |
| shop_full | 87 | 87 |
| sell | 194 | 194 |
| chest | 718 | 718 |
| trap | 998 | 998 |
| boss_dusty_death | 457 | 457 |
| area_00010002 | 1585 | 1585 |
| area_00000001 | 898 | 898 |

Pictures: `trapfx` (a probe script, `loot10/scen/trapfx.in`, not committed: a shot a tick at Dusty Ruins spawn 0) world
0.5 % -> 0.3 % on every shot with a puff. trap, chest, area_00000001 unchanged; breakable the same to the break.
area_00010002 four shots +0.1 % (see open items). Originals: kill_drop/breakable/chest/trap from field10, sell/shop_full/
shop_buy/boss_dusty_death from the baseline-1215 batches (bl15-L1..L3), the areas from baseline-1214.

## Still open
- `breakable` frame 178: the companion keeps walking in OpenSF (`exec_move`) where the original's walker (`0x4546e8`) stopped at
  169: walker/companion work, not loot.
- `area_00010002` pictures: with the confirmed boxes a jet is drawn under a corpse and under a piece of the machine where the
  original draws it over them; the corpse and map-object boxes in those sorts were not dumped (`TICKRUN_SCENERY` and
  `MISSILE_PROBE` cover scenery and options, not corpses or map pieces).
- The puff in `trapfx` starts at other ticks than the original's (the jets' GETRANDAM timing in that probe run), so its frame
  phase was judged by eye only.

## Checks
Zero-warning build (empty CMAKE_BUILD_TYPE) and ASan/UBSan build (`loot10/asan`); ctest 2/2 on both; `timeout 6` on
00000000, 00000001, 00010001, 01000000 rc 124 on both; `--test-script`, `--test-input`, `--test-loot`, `--test-drug`,
`--test-corpse`, `--test-foes --crop x.png GAME 00000001`, `--crop f.png --crop-fight 30 GAME 00000001` pass on both; no
sanitizer reports (`loot10/smoke.sh`, GAME = `loot10/smokegame`, a pristine copy).
