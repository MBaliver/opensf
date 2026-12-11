# Where OpenSF ignores or misuses a data field the original uses

Companion to `data-unknowns.md` (same round, 2026-12-10). Sorted by impact on play and looks, highest first. Every item names the original's
reader, the OpenSF file and line (as of master `137c14b`), and what a fix would have to do. Items that are **not** divergences (fields the
original also ignores) are listed at the end so nobody "fixes" them.

## 1. DONE. Enemy and player death/fall layers are drawn at normal depth (cell status `0x100`, `0x20`)

Done in `blit.c` (one list entry per underlay class of an actor; `sfplay --crop-corpse K`). Text below is the original finding.

* Original: `CHARANIMBLOCK::SetObject` ORs the cell status into the screen object's status (`dll-rpgscrn-function.md` section 8, item 5).
  In `OBJECT` status, `0x20`, `0x80`, `0x100` are the underlay layers 3, 2, 1 drawn in the pass **below** standing objects
  (`flags & 0x01A0`). Every enemy's **anim 3** (the death animation, 25 shipped files) has `0x100` on its layers, and the player's fall
  (`Player/Male` anim 4), the companion (00000001 anim 7), enemy 00000000 anim 3 and two options have `0x20`: a corpse or a fallen body is drawn
  under whatever stands, then the living on top.
* OpenSF: `src/core/blit.h:42-47` defines only `SF_CELL_SHADOW`, `SF_CELL_ADD`, `SF_CELL_EVENT`; `src/core/blit.c:477` and `:512` pick the
  underlay pass from `sf_actor.floor`, which `src/platform/sdl3/play_ui.c:3481` sets only for scenery floor objects. A dying enemy is sorted by
  y like a standing one, so a player or a later spawn can be drawn *under* a corpse that the original puts below everything.
* Fix: treat a cell with `0x20/0x80/0x100` as an underlay cell of its actor in `sf_draw_caf_frame*` (draw it in the pass of the lowest set bit's layer).
  Confidence: the flow is read from the code; the on-screen effect was not compared in a window.

## 2. DONE. Scenery objects with the additive status (`Scenario.Mct` `status_bits = 16`) are drawn opaque

Done: `play_ui.c` sets `.add`; `blit.c` has `SF_DRAW_ADD` for animated ones. Crop: `--crop-obj 204 --crop-cmd "SETCHARTRANS,10000204,1000"` on 00000000.

* Original: the Mct object's `+0xf0` (tail word 3) is the screen-object status, ORed with 8 at the draw tick (`0x45ddd0`). `OBJECT::SetPacket`
  turns `0x10` into the **additive blend** (`dll-rpgscrn-function.md` section 7). 12 shipped objects carry 16 (the glow sprites), so the original
  adds them to the picture.
* OpenSF: `src/platform/sdl3/play_world.c:587` stores `so->blend`; `src/platform/sdl3/play_ui.c:3475-3484` builds the actor without `.add`, and uses
  `blend` only for the `0x2000` fade test (line 3482). The glows are alpha-blended or opaque.
* Fix: set `.add = (so->blend & 0x10) != 0` (and the `0x04` multiply, `0x200`, `0x4000` bits when the blitter has them; none ship).

## 3. DONE. Names are drawn in a fixed colour; the original uses the colour stored in `Scenario.Mct`

Done: `rgba` kept in `sf_mct_char` / `sf_mct_obj`, `play_ui.c` `mct_rgb`. Crop: `--crop-enemy 0` on 00000001 (prints the colour).

* Original: the 4 bytes after a name in the Mct (scenery, NPC, enemy) are stored at the object's `+0xbc..+0xbe` (R, G, B) and `0x40ee70`
  (the hover tag) draws the name in that colour after a black shadow. Shipped enemies use `e0e0e0` (1,171), `80e080` (116), `e08080` (24), `80c0e0` (37)
  and 9 more combinations; NPCs `e0e0e0` and `80c0e0`; scenery `80c0e0`.
* OpenSF: `src/core/mct.c:49` and `:142` skip the four bytes; `src/platform/sdl3/play_ui.c:3707` fixes the text colour at `0xFFE0E0E0`
  (`fg`, line 11 of the hover-tag block), except ground drops (rarity colour). So tinted enemy names (green, red) show grey.
* Fix: keep `rgba[0..2]` in `sf_mct_char` / `sf_mct_obj`, pass them as `fg` for enemies, NPCs and named objects.

## 4. DONE. Scenery with opacity below 500 is not drawn at all

Done: the object's opacity is its alpha, only 0 skips it. Crop: as item 2 with `SETCHARTRANS,10000204,300`.

* Original: the object's opacity (Mct `opacity`, then `SETCHARTRANS`, ramped by scripts) multiplies into the packet; 0..999 draws translucent, 0 draws nothing.
* OpenSF: `src/platform/sdl3/play_ui.c:3465` skips `so->trans < 500`, so 1..499 vanish instead of fading in the 1..499 band. The 18 shipped objects
  that start at 0 are consistent; the ramps in scripts jump from invisible to half-visible.
* Fix: draw with `trans` as the alpha for any value above 0.

## 5. DONE. NPC tail record is discarded

Done: `sf_mct_npc_tail_get`; the balloon uses t11. The box t5..t8 is stored on `npc_t.box`; its consumer in the original is the NPC's wander area (random walk targets, `0x4545cd`), see `data-unknowns.md` NPC tail row; OpenSF does not make NPCs wander yet.

* Original: after the header, an NPC entry carries 12 words (`data-unknowns.md` section 5): a box (`t5..t8`, relative to the position unless `t4` is non-zero) and,
  last, `t11 = -65` (-65 in all 25 shipped NPCs), plus flags and three small numbers. The engine hands the 44-byte block to the object's init as its box and balloon offset.
* OpenSF (historical): `src/core/mct.c:171-172` read the 48 bytes with `tail_out = NULL` and threw them away; the talk balloon offset was
  guessed from `label_y` (`formats.md:2780` "Guess: +0xe8 is minus the entry's label_y"). Settled 2026-12-11 from the exe: the guess was wrong.
  `label_y` (object `+0x34`) is the **name tag height** (`0x40ee70` subtracts it from the label's screen y); the balloon's default y offset is the speaker's
  `+0xe8`, which the NPC class init `0x45d120` fills from `t11` (`0x430f80` op 2 reads it). All 25 NPCs share `t11 = -65`, so balloons sit at one height
  while name tags use `label_y`.
* Fix: keep the tail (as `enemy_tails` does) and use `t5..t8` as the NPC's wander area (not the pick box) and `t11` as the balloon y offset.

## 6. DONE. Inventory icon palette (`Item.Ibn common[14]`) is never read

Done: `sf_item.icon_palette`, passed in `draw_icon_ex` and `draw_icon_pressed`. Crop: `--crop-icon`.

* Original: `item_icon_draw` (`0x465cb0`) passes object `+0x3c` (= `common[14]`) as the icon's palette; -1 = the pattern's own.
* OpenSF: `src/core/ibn.c:108-129` reads all 25 words but does not keep `common[14]` (`src/core/ibn.h` has no field), so every icon uses palette -1.
  Only **weapon 80000098** carries 93 (the odd record with price 35000 and `0xCDCDCDCD` fillers); one item, low impact, but the icon will have the wrong colours.
* Fix: add `icon_palette` and pass it in the inventory and shop icon draws.

## 7. Item dyes: checked, no divergence

* Original: the tag selects row `(L - 18 * sex) * 16 + tag` of a table at `0x475bf0` (3 values per row, `0x444d2f`). The table in the exe holds the
  **same 16 rows for each of layers 0..22** (dumped from the exe), identical to `EQUIP_DYE` in `src/platform/sdl3/play_game.c:364-369`.
  OpenSF's per-tag lookup (`set_equip_layer_tint`, line 373) is therefore exact. Listed so nobody re-checks it.

## 8. Mct tail words and revive entry are parsed and unused (matches the original)

Not a divergence: `src/core/mct.c:198` keeps `tail[3]`; the original stores them (`+0x2c`, `+0x70`, `+0x68` of the map slot) and **never reads them**
(`data-unknowns.md` section 5). `revive_entry` likewise. Do not give them behaviour.

## Fields the original ignores too (do not "fix")

* `.Map` trailing `i32`; `.Gnd` plane 0 and judge bit `0x8000`; `UnitePatData` 0xA8 block; `SFlare.Cfg` word 4 (`src/core/sfcfg.c:22` keeps it, unused: right);
  `Mct` `unused` word; `Save` stats 7 and 9; `Table.Tbd` 50..53.
* Judge value `2` alone blocks nothing; value `3` blocks walkers but not missiles: `src/core/nav.c:131-133` already does exactly that.
* The `.Caf` animation-status bits other than bit 0 are not read.

## DONE. Stale statements in `docs/formats.md` (for the apply round)

Applied to `docs/formats.md` on 2026-12-10: every field below now has its meaning in the format tables, marked confirmed or guess as in `data-unknowns.md`.

`formats.md` lines (as of `137c14b`): 58-64 (pattern entry fields now known), 85 and 95-96 (Caf status, priority, extra), 121 (Map int), 143 (plane 0), 169-171 (judge values),
336 (status_bits = additive), 405-406 (common/tail unmapped), 719 (spell arrays: flag, level, experience), 851 and 904 (tag = dye index; attributes and elements named),
`Mct` char_header `unk[4]` (= `nflags 3, SHOW, MEAN, EXST`), 529 (`CCHECKc`), 710-711 (Ssv stat table: 1, 2, 38, 39, 47, 48, 77-81 and 49-73 are named in the character sheet section), 1064-1066 (Control.aid actions and params),
1731 (`SFlare.Cfg` word 4 is read by nothing), 1915-1917 ("Still to map").
