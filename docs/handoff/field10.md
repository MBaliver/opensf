# Handoff: field objects, round 10 (2026-12-14)

Branch `worktree-agent-a7022f150fc8d42a5` (off master e501d0f). Sandbox `~/.cache/opensf-work/field10` (display base 1300; a
second sandbox `field10/w2` at 1310; OpenSF-only regression reruns at 1330).

## Commits
- 2cc6209 Field objects: hovered object lighter, tag plate, pick list, walk facing; `chest.in`, `automap.in`; `# park:` (mctpatch `--park`)
- 3527038 Script trap shots: speed op 4, height op 6, arrow layers, queued first tick; `trap.in`, `breakable.in`
- (last) docs: formats.md, catalog rows, this file

## New scenarios (`tools/difftest/scenarios`)
| scenario | what | non-spark draws agreeing | saves | pictures (world %) |
|---|---|---|---|---|
| `chest` | 00000001, `# spawnat: 00000001 81121 1510` beside the road's three chests: opens the west one, the gold one, the south one, Save and Exit | 718 / 718 (whole run) | identical | 0.0 .. 1.6 |
| `trap` | Dusty Ruins 00010002 (lit dungeon): walks into the strip of fire jet 58001, stands through three jets | 998 / 998 (whole run) | identical | 0.7 .. 1.7 |
| `automap` | 00000001: `n` opens the automap, arrows scroll, Return, a click on it, `n` closes | 287 / 287 | identical; explored mask `M0000000100.msk` byte for byte | 0.0 .. 1.2 |
| `breakable` | 00010003 (`# mksave: 6 30 scenario=10003:0`, `# spawnat: 00010003 83383 3466`, `# park: 7000`): breaks Enemy Hole 30100 through scenery 30104 | 218 (to frame 97; was 83) | identical | 0.0 .. 0.5 up to the break |

`# park: R` (compare.sh -> `mctpatch.py --park R`): every enemy with a body within R of spawn 0 is moved onto the spot of the
farthest one, so a scenario reaches its object without fights (without it `breakable` diverged at frame 21 in the enemy walker,
`0x4546e8`, another round's area).

## Findings (fixed, confirmed against the original)
- Hovered object drawn lighter (tail of `0x40ee70`, `0x40f836..0x40f8eb`): every display cell with the hovered object's number
  gets R/G/B +300 (`0.70 c + 76` measured on the 00000001 chest). Enemy, person, scenery (the hole's stand-in scenery itself),
  ground item; not the local player; not while the gold amount box is open. OpenSF: `render_frame` `hl` / `hl_tint` /
  `hl_layers`; the old "usable 18 % brighter" tint is gone (Highlight Usable Objects keeps only the "Use" tag).
  shortcut: kind 5 (stand-in whose enemy is gone) not brightened.
- Tag plate (`0x40f012`, `0x40f15d`, `0x40f3e2`, `0x40f6f5`): `half = 6 strlen / 2`, plate `2 half + 6` by 16 from
  `x - half - 4`; ground item at `x + 2`, `top = y - 24` (`0x40f241..0x40f26f`). OpenSF's was 2 px wider, 1 px shorter.
- Check Targets square (`0x416bb0`): MEAN-0 scenery is not in the pick list (`sf_actor.nopick`; the jet nozzle 58000).
- Walk end (`0x435371`): a walker answer other than 1 leaves the player's position and facing (OpenSF kept the last step's facing).
- Script trap shots (`CREATEOPTIONANGLE` -> `0x42fdc0` -> `0x42a300` -> `0x45e1a0`): op 4 is the speed (option `+0x118`), op 6
  the height (`+0x124`); kinds 0 and 7 hide layers 2 and 3 of OPTION 00000000 (`0x42a818`): the original draws a grey arrow at
  100 units a tick, OpenSF drew the fire bolt at 350 (the bosses9 open item "trap shots hit only in OpenSF": they hit in both,
  the original's 7 ticks later). Queued objects (shots and the kind-2 jet) first move on the next tick (`born_in_pass`):
  `breakable`'s arrow hits at frame 43 in both, `trap`'s first jet hit at 117 in both.

## Still open
- **The Enemy Hole's drop** (`breakable` frame 98): table 20 slot 2 -> pool 103 (any category, levels 1..4, rarities 0/1,
  mask 1). The original draws the roll (`0x4175ff`) and the slot (`0x41763d`) and then nothing: `0x465500` counted no
  candidate. OpenSF finds 921000 weight and makes an item (60 draws). In `kill_drop` (00000001, table 21, same pool) the
  original did find candidates. What empties the template lists (scenario, level-30 Warrior, ...) is not found. Next: read
  the builders of the item manager's per-category lists (`[0x48ce14] + cat*4`, linked by `+0x8c`) or dump them from the
  original's memory in both sessions.
- Jet puff (effect 20009, `0x42b860` via `0x42a039`): the original shows a bright streak from the nozzle for ~12 ticks; OpenSF only the cloud.
- `chest` c02: the original's tag stays on the chest while OpenSF's goes to a Goblin passing in front (1.4 %).
- Darkness: not comparable (Wine draws no overlay, the harness runs OpenSF without it); `trap` covers a lit dungeon (draws and saves).

## Regression (OpenSF-only reruns against stored original runs; master e501d0f vs this branch)
| scenario | master | branch |
|---|---|---|
| walk | 406 | 406 |
| pickup | 156 | 156 |
| kill_drop | 767 | 767 |
| warp | 479 | 479 |
| area_00000001 | 898 | 898 |
| area_01000004 | 12163 | 12163 |
| area_00000003 | 1468 | 1468 |
| area_00010002 | 1585 | 1585 |
| area_00010003 | 472 | 472 |
| area_00010005 | 1368 | 1368 |

Nothing dropped (sites.py `--score`, same stored original run per scenario: baseline-1214, kill_drop from field10/results).

## Checks
Zero-warning build (empty CMAKE_BUILD_TYPE) and ASan/UBSan build (`field10/asan`), ctest 2/2 on both; `timeout 6` on 00000000,
00000001, 00010001, 01000000 rc 124 on both; `--test-script`, `--test-input`, `--test-foes --crop x.png GAME 00000001`,
`--crop f.png --crop-fight 30 GAME 00000001` rc 0 on both; no sanitizer reports (GAME = sandbox game with pristine Mct files).
