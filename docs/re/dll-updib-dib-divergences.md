# OpenSF against RKC_UPDIB.dll / RKC_DIB.dll: where it differs, most visible first

Compared: `src/core/blit.c`, `src/core/upd.c`, the drawing helpers of `src/platform/sdl3`
(`play_ui.c`, `play_game.c`, `play_title.c`). The original's behaviour is in
`dll-updib-dib.md` (section numbers below point there). "Impact" is what a player sees with every
OpenSF switch off. Evidence marked *data* was measured on the shipped game files.

Not a divergence (checked and equal): tint formula (`apply_tint`, `blit.c:6`, section 4.4);
grey flag order tint -> grey (`blit.c:75`); additive with level <= 1000 (`blit.c:31`); text cell
geometry (cell = sheet / 16: `play_ui.c:174`, 6 x 12 of `Font01.njp`, which has pixel values 0 and 1 only);
the pattern file parser (`upd.c`, section 2: same fields, same strides, same version gates);
the darkness multiply `c * v / 255` (`draw_darkness`, `play_ui.c:2791-2860`, against the multiply of 7.2); 1-bit shadow
masks MSB-first (`sf_part_pixel`, `upd.c`).

---

## 1. Patterns drawn "without colour key" are drawn with a hole where index 0 is  (HIGH) -- DONE

**DONE (2026-12-10).** `sf_draw_pattern_nokey` (`blit.c`, `MODE_NOKEY`) paints index 0 of 4- and 8-bit parts
with `palette[0]`, tinted and blended like the rest (1-bit masks keep their key). All the 59 exe
`SetPacket` sites with flags 5 and the two with flags 1 were listed (`ShadowFlare.exe.c` lines 1762 ..
27493) and mapped by (file, pattern): Status.njp 0-10, 13-15, 32, 58-66, 71, 73, 95-102, 106, 109-113, 119,
Bar.njp 8-11, Select.njp 36-38, 40-47, 41, the card table and BLACKJACK/BUST (Card.Njp 57, 58, 65) now use it;
the (12, 8, 8) rectangles are gone. Patterns the exe draws with flag 4 stay keyed. *Not drawn by OpenSF
(nothing to port):* the scaled glows (flag 7, item 2). (The "loading screen" pattern of line 18393 is not one: it is the STARTVISUAL / epilogue picture `Waiting.njp` 4, which OpenSF draws; DONE 2026-12-10, now with no colour key and the engine's fade counter. The original has no loading screen on map loads; see formats.md "There is no loading screen".) Only
patterns that actually have index-0 pixels change anything (Status 0-10, 13-15, 66, 71, 73, 101, 102, 109,
119; Bar 8): the rest were already identical.

* **Original** (4.1, 4.5; `VSPACKET::Render` 0x10003550): packet flag `0x0001` passes key `-1` to the
  transfer, so palette index 0 is a normal colour and is painted. The exe sets it a lot: of the 214
  direct `RKC_UPDIB::SetPacket` calls in `ShadowFlare.exe`, **59 use flags 5** (= no key, no clip)
  and 6 use 1: window and HUD plates (`Status.njp` patterns 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 101, 102 ... at x = 0, y = 0
  on virtual screens 0xb..0xe). The key-less draw is the only draw for them.
* **OpenSF**: `draw_pattern_mode` skips index 0 for every pattern (`blit.c:63`, `if (!v) continue`);
  there is no key-less variant, and `docs/formats.md:73` states "Palette index 0 is transparent" as a
  rule. `draw_window` papers over the biggest case with a flat fill
  `fill_rect(WIN_X + 8, 8, WIN_W - 16, WIN_H - 16, 0xFF0C0808)` (`play_ui.c:1064`).
* **Visible impact**: *data* (`Status.njp`): pattern 2 (the right half of the STATUS window, 320 x 416)
  is 78.7 % index 0 (112,835 of 143,395 pixels), whose colour in its palette 19 is (2, 2, 2); pattern 3 5 %, 8 / 15
  (store frames) 6.1 % (4187 px), 4 2.3 %, 101 2.8 %, 102 0.5 %, 6 0.2 %. In the original all of
  these are opaque near-black or the palette's own entry 0 (palette 2: 30, 10, 11; palette 60: 227, 56, 60).
  In OpenSF they show the world through them, except the rectangle the fill above covers, which is
  (12, 8, 8) and not (2, 2, 2) and leaves the 8-px border and every other pattern open.
  Fix: a `nokey` argument to `draw_pattern_mode` (index 0 painted with `palette[pal][0]`, tinted
  and blended like the rest) used by every call the exe makes with flag 1.

## 2. Scaled sprites: there is no scaled blit  (HIGH where used) -- DONE

**DONE (2026-12-10).** `sf_draw_pattern_ex` (`blit.c`) places every entry by the packet's and the entry's scale
(4.3) and samples 8-bit parts nearest-neighbour `src = (dx - x) * sw / w`; 1-bit and 4-bit parts draw nothing when
scaled; entry scales and palette offsets (`upd.h`: fields `b`, `c`, `d`) are honoured. Call sites checked
in the exe: `0x403950` (the level digits: scale `param_5` both axes, keyed) and `0x4039f0` (the sparks: Bar 6,
flags 7, scale 1000 / 2000, opacity `(22 - 7 (s & 1)) * s`, replacing OpenSF's guessed grey dot) are now exact.
**Entry corrected:** `0x40ee70` does *not* scale: the packet at line 12605 passes scale 1000, 1000, opacity 1000,
flags 4, palette -1 (the element icon of the name tag), so there is nothing to port there. Entry mirror flags
(bits 30/31) are not honoured (0 in every shipped file).

* **Original** (4.3, 7.6): entry scales and the packet's `+0x14/+0x18` scale the picture;
  nearest neighbour, `src = srect.x + (dx - drect.x) * srect.w / drect.w` (and y), top-left origin,
  no half-pixel offset; 8-bit and 24-bit sources only, **1-bit and 4-bit sources draw nothing**;
  multiply is ignored. The exe passes a scale other than 1000 from three places:
  `0x403950` (upd 5 pattern `param_4 + 0x13`, flags 4, opacity 1000: scale `param_5` on both axes), `0x4039f0` (upd 5 pattern 6, flags 7 = no key + add + no clip, scale
  `iVar6/iVar3`, opacity `iVar4`: an additive glow), `0x40ee70` (line 12605 of the decomp: upd 0xb,
  pattern `+3`, flags, scales and opacity all variables). *Not verified:*
  which of them OpenSF reproduces.
* **OpenSF**: `blit.c` has no scaling at all; entry scales are read and ignored (`upd.c:88-89`, fields
  `c`, `d`), and `sf_draw_pattern*` has no scale argument. Any scaled draw OpenSF makes must be
  done by a separate path; check those three call sites against the formula in 7.6 (sample point
  `(dx - x) * sw / w` with truncation, not centre sampling).
* **Visible impact**: wrong size or position of those effects; resampling differences (OpenSF,
  if it filters or centres the sample) shift the glyph edges by up to one source pixel.

## 3. Packets other than patterns are drawn per pixel, with different rounding  (MEDIUM, everywhere) -- DONE

**DONE (2026-12-10).** `sf_blend_ch(d, s, L) = d * (1000 - L) / 1000 + s * L / 1000` (`blit.h`) replaces every blend
of the drawing code: `mix` (`blit.c`), `glyph_px`, `blend_rect_alpha`, `blend_rect` and the compass text
(`play_ui.c`), `blend_px` (`play_game.c`) and `blend_rect` of `play_select.c`. The title and select fades that
scale a colour towards black (`c * alpha / 1000`, `play_title.c`) are the same formula with `d = 0`.
Measured: the ESC menu's translucent panel changes by one level on 40,872 pixels; black fills are unchanged.

* **Original** (7.2, 7.4, 8, 9): every translucent blend is
  `d' = d * (1000 - L) / 1000 + s * L / 1000`, two truncating divisions added (also what the hispeed
  tables hold), per channel; `L` is the per-mille opacity. Add is `min(255, d + s * L / 1000)`.
* **OpenSF**: `mix` (`blit.c:12`) is `d + (s - d) * L / 1000` with the division of the *difference*;
  `glyph_px` (`play_ui.c:166`), `blend_rect_alpha` (`play_ui.c:774`), `blend_rect` (`play_ui.c:3868`) use
  `(s * L + d * (1000 - L)) / 1000` (one division of the sum); `blend_px` (`play_game.c:5039`) uses the
  `blit.c` form.
* **Visible impact**: up to 1/255 per channel on every translucent pixel, in both directions
  (example: `d = 201, s = 100, L = 500`: original 150, `mix` 151; `d = 1, s = 1, L = 500`: original 0,
  one-division form 1). Black fills (`s = 0`, the shadow rectangles of the HUD) are identical. This is
  the only reason a pixel diff of a translucent window against the original is not zero.

## 4. Opacity above 1000 and the "level" of add  (MEDIUM when it occurs) -- DONE

**DONE (2026-12-10).** `draw_pattern_mode` returns without drawing when the level is above 1000 (above 2000 when
added); `add_px` turns the source towards white above 1000, `d + s + (255 - s) * (L - 1000) / 1000`. *Measured:* no cell of
the 170 shipped `.Caf` has `trans` above 1000 (so nothing changes with the shipped data); the exe's own variable
opacities are the bar sparks (at most 264) and the card/fade packets (at most 1000). Points, lines and fills keep
OpenSF's clamp (no caller passes above 1000).

* **Original** (7.1): a non-additive transfer with `L > 1000` or `L < 0` **draws nothing**
  (`TransferToDIBEx` returns 0 at its first test); an additive one is defined up to 2000:
  `d + s + (255 - s) * (L - 1000) / 1000` (towards white), and the points/fills give the same
  for the shade mode (`d + (255 - d) * (L - 1000) / 1000`).
* **OpenSF**: `mix` returns the source for `L >= 1000` (clamps), `add_px` (`blit.c:31`) scales linearly
  `d + s * L / 1000` for any `L` (no turn towards white above 1000), `alpha <= 0` returns
  (`blit.c:45`).
* **Visible impact**: a packet the original leaves out (`L > 1000`, not add) is shown by OpenSF; an
  additive glow driven above 1000 (the exe passes variables as opacity in the scaled calls above) brightens differently: original `s + (255 - s) * t` of the colour
  (converging on white), OpenSF `s * (1 + t)` (clipped at 255 per channel, keeps the hue). *Not
  measured:* whether any shipped value exceeds 1000.

## 5. Shadows (1-bit) tinting and strength  (LOW-MEDIUM) -- DONE

**DONE (2026-12-10).** What `RKC_RPGSCRN` passes (`OBJECT::SetPacket`, `0x10004e40`, re-read): the shadow level is
**500 when the screen's flag `+0x28` is 1, else 1000**, tint 1000 / 1000 / 1000, never the cell's or the object's opacity.
`put_px` (`blit.c`) now draws a 1-bit pixel as black at that level (`sf_blend_ch`), with the engine's tint quirk (G and B
from the R tint) for a caller that passes a tint; `sf_draw_caf_frame_fx` no longer passes the cell's `trans`. The shipped
data gives the same picture as before (every shadow cell has opacity 1000); the difference shows only for a cell
with `trans` below 1000. The tint quirk is unreachable from the game (the shadow packet's tints are always 1000).

* **Original** (4.4, 7.3): a `ShadowLowPat` pixel is drawn with palette entry 1 of the carrier at opacity `L`
  (black by default, so `d * (1000 - L) / 1000` with the three-way truncation; solid black at
  `L = 1000`). A non-neutral tint colours that entry, with a bug: G and B are computed from the **R**
  tint (when their own tint is >= 1000).
* **OpenSF**: `blit.c:66`: `mix(c, c / 2 per channel, alpha)` when "translucent shadows" is on, black
  otherwise, tint ignored for shadows.
* **Visible impact**: equal when the engine's level is 500 and the cell's own `trans` is 1000 (the
  default, which `formats.md` calls 50 %); for a cell with `trans` below 1000 OpenSF gives
  `1 - trans / 2000` of the ground colour, the original (if RPGSCRN passes the same level)
  `1 - L / 1000`: different curves, equal at the endpoints only. *Needs* a read of what
  `RKC_RPGSCRN` passes as the shadow packet's opacity before it can be called a bug. Tinted
  shadows (hit flash on an enemy) stay black in OpenSF, red-lifted in the original if a tint >= 1000 reaches
  the shadow packet.

## 6. Text partly outside the left or top edge  (LOW) -- DONE

**DONE (2026-12-10).** `font_cell` (`play_ui.c`) copies the cell the way `TransferToDIBEx` does: a cell starting left of or above the surface moves the source start and keeps the width / height (`sfplay --crop-text` shows it).

* **Original** (7.1, 5): a glyph packet is clipped by flag `0x20` to its own cell, then by the DIB;
  because `TransferToDIB*` does not shorten `w` when it moves the source start for a
  negative destination, a glyph whose cell starts left of x = 0 copies `|x|` columns of the **next
  cell** of the font sheet to its own right side (same at the top with rows of the next row of cells).
* **OpenSF**: `font_cell` clips exactly (`play_ui.c:174-184`).
* **Visible impact**: only text starting at negative x or y (long tooltips and names that overflow the
  left edge): the original smears a few stray pixels of the following character into the line.

## 7. Additive points, lines and boxes lose a colour channel in the original  (LOW)

* **Original** (8; objdump 0x1000179e / 0x100017b9 / 0x100017c7): `DrawPoint` with flag 2 on a
  24-bit DIB stores B, then G, then **R into the G byte**; the R byte is never written. An additive
  line or box (packet flags 0x202, 0x402) therefore adds blue and writes `R_dst + r * L / 1000` into green.
  The additive fill is correct.
* **OpenSF**: no additive line/box exists; the engine's own line packets in the exe are 0x200 / 0x204
  (opaque or alpha) and 0x400 (alpha), so the bug has no visible user in the shipped flows;
  none of the literal flag values of the 214 direct call sites combines flag 2 with a primitive (a few
  call sites pass the flags in a variable).
* **Visible impact**: none known; listed so nobody "fixes" it into OpenSF's additive line.

## 8. Box outlines draw their corners twice  (LOW) -- DONE

**DONE (2026-12-10).** `blend_frame` (`play_ui.c`): four full-length blended lines; used by the tooltip and text-box frames, the "Check Targets" box (`0x416bb0` is four `0x204` line packets over the full sides), the name tag frame (`0x400`), the help picture frame and the dye cell (`0x404`), the Next Level strip. Opaque `stroke_rect` frames are unchanged (a double write of an opaque colour is invisible).

* **Original** (8): `DrawBox` is four `DrawLine` calls over the full side lengths: each corner
  is blended twice, and a box whose top or bottom row lies off the DIB still draws its sides clamped
  to the DIB.
* **OpenSF**: `stroke_rect` (`play_ui.c:315`) draws each corner once; the "Check Targets" box
  (`play_ui.c:2204`) is made of line packets of the engine's (0x204), at opacity 100..500.
* **Visible impact**: with a translucent box (opacity 300 / 100 / 500 in the exe) the four corner
  pixels are darker/brighter by one more blend in the original. Only visible zoomed in.

## 9. Screenshot BMP row stride  (LOW, file level)

* **Original** (6.2, 6.3): `RKC_DIB::WriteFile` writes 24-bit rows of `((w + 1) * 3 + 3) & ~3` bytes. For
  widths where `3 * w` is a multiple of 4 (640: 1924 bytes a row, not 1920) the file is 4 bytes per
  row longer than a standard reader assumes, `biSizeImage` and `bfSize` included. The 391 x 114 save
  picture (1176-byte rows) is unaffected: `Save/0000.Bmp` of the install is 134,118 bytes = 54 + 1176 * 114.
* **OpenSF**: `write_bmp24` (`play_ui.c:2142`) uses the standard `(w * 3 + 3) & ~3`;
  `load_bmp_rgba` (`play_title.c:126`) reads the standard stride.
* **Visible impact**: PrintScreen files differ in size and in how other viewers show them (the
  original's 640 x 480 shot is sheared by one pixel every 80 rows in a standard viewer); the OpenSF files
  are the correct bitmap. No gameplay or load-screen difference. (Deliberate improvement, keep.)

## 10. Entry flags, palette offsets and part validity  (NONE with shipped data)

**DONE (2026-12-11).** Entry mirror bits 30 / 31 are honoured (`blit.c`, `draw_pattern_mode`): the part is sampled flipped (8-bit only; 1-/4-bit parts with a mirror bit draw nothing); the packet-level mirror bits are never set by the game, so there is no argument for them. Palette offsets and scales were done earlier (items 2, 14).

* **Original** (4.3): entry flag bits 30/31 mirror a part, entry `+0xc` / packet `+8` shift the palette
  index (mod 256), entry `+0x10/+0x14` scale; an out-of-range part index aborts the pattern at that
  entry, a pattern whose build rect has `w == 0` or `h == 0` draws nothing.
* **OpenSF**: reads `a`, `b`, `c`, `d` and ignores them (`upd.c:82-89`); `part < 0` skips the one
  entry (`blit.c:53`); the build-rect test exists only for map objects (`blit.c` object loop).
* **Impact**: none today: a scan of all 484 `.njp/.sdw/.upd` files in the install finds 339,189 entries
  with flags 0, offset 0, scale 1000 (and 90,117 empty placeholder patterns with rect 0 x 0 and no
  usable part). Becomes visible with modded files, and entry scales are what 2 above needs.

## 11. Invert (0x10) and the palette it corrupts  (NONE known)

* **Original** (4.4): flag `0x10` inverts the palette; with neutral tints the invert runs in place on the
  file's stored palette (objdump 0x100037b6), flipping it on every draw and for every other user of
  that palette. Whether any packet sets it: none of the 214 direct exe calls does; not checked in
  `RKC_RPGSCRN.dll` (it never calls `RKC_UPDIB::SetPacket` directly: 0 matches).
* **OpenSF**: no invert flag.
* **Visible impact**: none known.

## 12. Draw order, clipping and the queue  (structural)

* **Original** (3): everything is queued per layer and rendered by layer (block 1 then 0, virtual
  screen 31 down to 0, oldest packet first inside a layer), against one 640 x 480 24-bit DIB, with the clip
  rectangle `NULL`; DIB packets ignore any clip; packets flag-clipped to their own rectangle (text cells,
  `0x24`/`0x25`) are cut exactly.
* **OpenSF**: immediate-mode per call in the order the code calls, on a surface of any size; the
  layer order of `docs/formats.md` ("Layers") is kept by call order in `sfplay`/`play_*`. No queue
  means no reordering, so any frame where two layers are drawn in the wrong order in the code is wrong.
* **Impact**: none by itself (the layer table is followed); the risk is in the call order, which the
  per-window RE of the exe rows must pin down (not this file's scope).

## 13. The installed `RKC_UPDIB.dll` is not the original  (note for comparisons)

`RKC_UPDIB.dll` in the game folder has a centring hook (11) that moves every packet by (+320, +60)
when the target DIB is 1280 pixels wide or more; a capture from it is not a capture of the original
unless the target is 640 x 480 (then the hook is a pass-through). Compare against
`RKC_UPDIB.dll.orig.bak`.

## 14. Pattern validity checks of `VSPACKET::Render`  -- DONE

**DONE (2026-12-11).** `draw_pattern_mode` (`blit.c`) now draws nothing when the palette number (explicit or the pattern's default)
is outside `0..npalettes-1`, when the build rect has `w == 0` or `h == 0`, and stops the pattern at an entry whose part index is out of
range (earlier entries stay drawn). *Measured on the install:* no pattern has art after a null entry or a zero build rect; only the shadow
files `Map/Pattern/Ex_obj.sdw` (8 patterns) and `Sstone.sdw` (19) have a default palette outside their one palette, so those shadows are
no longer drawn (as in the original).
