# Handoff: items round 3 (town item flows, kill drops), 2026-12-14

Branch `worktree-agent-ae1e686c181fdfc4e` (off master 24fb361). Sandbox `~/.cache/opensf-work/items4` (display base 400).

## Commits
- e7cb30a mksave `gold=` / `fillbag=`; `shop_full.in`; tooltip one blank row; text box frame under the shade; talk-menu Shift-JIS bullet
- 9186b30 mksave `save=N:V`; `dye.in`; pick box over the dye window; CLOSE tab over the quick-spell strip
- 30f1b4d `sell.in`; item and STATUS tooltips over the game's arrow; belt top row back on the 0x407400 box
- 93dd519 `kill_drop.in` (enemy fixtures), mkfix drop-table field; formats.md "Round 7 (items 3)", catalog rows
- (last) this file

## Tools
- `tools/difftest/mksave.c`: `gold=N` (the one bag pile, N <= 10000; a pile is added row by row if there is none), `fillbag=ID`
  (every free 9x4 bag cell gets consumable ID; sizes from Item.Ibn beside Table.Tbd), `save=N:V` (SAVEn).
- `tools/difftest/mkfix.py`: SPEC `AINAME:char:index:dx:dy[:capatk[:drop]]`; drop = word 15 (Table.Tbd 0x1E row); capatk 0 = keep.
- `enemy.sh` leaves the fixture in the sandbox's `Scenario/00000001/Scenario.Mct`; restore it from `.orig` before other field scenarios.

## Findings (fixed, confirmed against the original)
- Quick-buy with a full pack: nothing bought, no draws, in both (`shop_full`). Selling (worn weapon, shield and boots off the body,
  pill, right click on a bag potion during the trade): saves byte-identical (`sell`, `shop_full`).
- Item tooltip (0x409160): ONE blank row under the title (OpenSF had two since round 5).
- Text box frame (four 500 line packets (x-1,y-1)..(x+w-1,y+h-1), callers of 0x456550): under the 600 shade, so the right and
  bottom lines sit on the box's last column/row at 40 %. Fixed for the item tooltip and the STATUS sheet box.
- Item and STATUS tooltips are drawn over the game's arrow (render_frame defers them; sfplay draws them after the arrow).
- Talk menus: 0x8140 / 0x8145 are two-cell double-byte glyphs; OpenSF now keeps the pair with the engine's font (draws the font's
  12x12 glyph) and two cells with Latin-1 Accents.
- Dye window (0x40f9e0): agrees (draws, pictures, save tags; save byte-identical). Pick box (0x416bb0) is drawn over it; the CLOSE
  tab (0x4088b0) covers the quick-spell strip (0x404ee0) when the strip sits at x 224.
- Belt icons: the round-6 "top row 1 px up" was wrong in every shot of equip/sell/dye/shop_full; removed (0x407400 boxes y 413 / 445).
- Kill drops (0x417550, 0x45a000, 0x45a030, attribute/rarity rolls 0x465816 / 0x46667c): 3 Goblins killed by one blow at
  frame 51: 388 draws index for index; the 4th kill's 12 draws (frame 62) too.

## Scores (non-spark draws index for index; pictures world %; same stored original run before and after)
| scenario | draws | pictures before -> after |
|---|---|---|
| shop_full (new) | 87/87 before and after | f01 1.2 -> 0.0 (talk bullet), f03 1.7 -> 0.0 (tooltip), f05 0.7 -> 0.2; HUD 0.7 -> 0.0 later (belt) |
| dye (new) | 242/242 | d00..d04 0.1-0.2 -> 0.0 (pick box, CLOSE tab); d05 0.2 (idle frame phase) |
| sell (new) | 88/88 | e06 cursor/tooltip and HUD 0.3 -> 0.0; all shots 0.0 but e00 (walk, 0.5) |
| kill_drop (new) | 604/604 to frame 56, then walker | pictures not comparable (player approach differs from tick 47) |
| shop_services (rerun, new original) | 214/214 | v02 tooltip shot 0.0 (an older original run had 0.6/7.6 HUD) |
| shop_buy (rerun, new original) | 86/86 | s01..s07 0.0 (s00 walk 0.5) |
| equip (rerun) | 13 (walk, not items) | belt top row checked only |

## Still open (not items, or not reachable)
- kill_drop: the player's step toward the right-clicked Goblin goes (90,-40) in the original, (42,-86) in OpenSF from tick 47
  (player combat / walker agents); an enemy walker goal draw at frame 56 (0x45cb2b) is absent from OpenSF's order. Ground-item
  pictures and goblin corpses could not be compared because of it.
- A pick box over a scenery object (winch) is bright (300) in the original and dim in OpenSF (the first kill_drop run, k03):
  `g_box_any` does not count that object. Not traced.
- dye d05: the player's idle frame phase after OK differs slightly.
- Tabbed storage: unreachable (all shipped scripts call `STORAGE 0`); not tested.
- Drugs in combat, wear/repair over a fight, Syria: not done this round.
