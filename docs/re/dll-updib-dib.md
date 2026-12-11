# RE: RKC_UPDIB.dll and RKC_DIB.dll (the sprite drawing libraries)

Source: Ghidra decomp of `RKC_UPDIB.dll` and `RKC_DIB.dll` (the pristine DLLs, matching
`RKC_UPDIB.dll.orig.bak`), objdump of the same files where a decompiler line was in doubt,
read 2026-12-10. `confirmed` = read in the function; `guess` = inferred; `not read` = the
code exists and was skimmed only. Where OpenSF differs: `dll-updib-dib-divergences.md`.
Row-by-row names and one-line summaries: `catalog.csv` (rows with `bin` = `RKC_UPDIB.dll` /
`RKC_DIB.dll`). Related: `docs/formats.md` ("Pattern files", "Layers", "Screen shots").

Contents: 0 what the two DLLs are; 1 UPDIB objects and layouts; 2 the pattern file (`UPD::Read`);
3 the draw queue and its order; 4 `VSPACKET::Render` (flags, rects, palettes); 5 text packets;
6 `RKC_DIB` (bitmap object, alignment, files); 7 the transfer routines (formulas); 8 the
primitives (point, line, box, fill); 9 the HISPEEDMODE tables; 10 the small and library rows;
11 the patched DLL in the game folder.

---

## 0. What they are

* `RKC_DIB.dll` is a software bitmap class (`RKC_DIB`: BITMAPINFO pointer, palette pointer,
  pixel pointer; 12 bytes) with every pixel operation the engine uses: copy, colour-keyed
  copy, alpha, additive, multiply, scaled copy, flips, points, lines, boxes, fills, file I/O.
  The game only ever creates 24-bit (`0x18`) screen DIBs and 8-bit ones; the 1/4/8/16/24-bit
  code paths of the transfer routines are all present, and this document gives the 24-bit
  destination in full, the 8-bit destination in outline, and notes the 16-bit one as present
  but unused (every `RKC_DIB::Create` call in the exe passes 8 or 24).
* `RKC_UPDIB.dll` is the sprite layer on top: it loads pattern files (`UnitePatData`,
  `NJudgeUniPat`, `ShadowLowPat`), keeps a **draw queue** (blocks of virtual screens of
  packets) and renders the queue into a DIB. The game creates it with
  `Initialize(2 blocks, 32 virtual screens per block, 9000 file slots, hispeed = 1)`
  (`ShadowFlare.exe` 0x4023.. start-up code, decomp line ~281). So **2 x 32 layers**, and the
  multiply / add tables of section 9 are always present.

Colours: a 24-bit DIB is B, G, R bytes in memory, rows bottom-up, stride
`((w + 1) * 3 + 3) & ~3` (see 6.2: the `+ 1` is real). All arithmetic below is per channel,
on 0..255, with C integer division (truncation toward zero; every operand in the formulas
below is non-negative, so that is a floor).

---

## 1. UPDIB object layouts (confirmed)

Sizes from the `operator new` calls.

**`RKC_UPDIB`** (at least 0x30 bytes; the exe allocates it): `+0` head block (list), `+4` number of file slots, `+8` array of slot
pointers (`GlobalAlloc` zeroed), `+0x14`/`+0x18` largest part width / height over all
loaded files (set by `CreateTemporaryDIB`, 0 until then), `+0x1c` the **temporary DIB**
(an `RKC_DIB`, 8-bit, `maxw x maxh`, made by `CreateTemporaryDIB`; it holds mirrored copies
of parts), `+0x28` pointer to the `RKC_DIBHISPEEDMODE` tables (0x11a300 bytes) or 0,
`+0x2c` pointer to a scratch 1x1 8-bit `RKC_DIB` (made in the constructor with
`Create(1, 1, 8, 0)`: a palette only, no pixels; it is the "palette carrier" of section 4.4).

**`RKC_UPDIB_VSBLOCK`** (0x14): `+0` owner, `+4` virtual-screen count, `+8` array of
`RKC_UPDIB_VS`, `+0xc` previous block, `+0x10` next block. Block 0 is the list head.
**`RKC_UPDIB_VS`** (8): `+0` owner, `+4` head packet. **`RKC_UPDIB_VSPACKET`** (0x54):

| off | field | notes |
|---|---|---|
| +0x00 | owner `RKC_UPDIB*` | set by `InsertVSPacket` |
| +0x04 | flags | section 4.1 |
| +0x08 | palette index offset | added to the part's own offset (default 0) |
| +0x0c, +0x10 | x, y | anchor on the DIB |
| +0x14, +0x18 | x scale, y scale | per mille, default 1000 |
| +0x1c | opacity ("level") | per mille, default 1000; add mode allows up to 2000 |
| +0x20 | unused | default 1000; `Render` never reads it |
| +0x24, +0x28 | file slot, pattern number | |
| +0x2c | palette number | -1 = the pattern's default |
| +0x30, +0x32, +0x34 | tint R, G, B | `short`, per mille, 1000 = neutral; for primitives and text the low **byte** is the colour (0..255) |
| +0x38, +0x3c | previous, next in the VS list | head = newest |
| +0x40..+0x4c | clip rectangle l, t, r, b | inclusive; used with flag 0x20 |
| +0x50 | `RKC_DIB*` | for flag 0x1000 packets |

**`RKC_UPDIB_UPD`** (0x30, one loaded pattern file): `+0` kind (1 `UnitePatData`, 2
`NJudgeUniPat`, 4 `ShadowLowPat`), `+4` file name copy, `+8` status (free word), `+0xc` part
count, `+0x10` part array (0x10 each: `+0` bits per pixel, `+4` w, `+8` h, `+0xc` pixel
pointer), `+0x14` pattern count, `+0x18` pattern array (0x28 each), `+0x1c` palette count,
`+0x20` palette array (`RKC_DIB`, 12 bytes each: an 8-bit 1x1 DIB whose palette is the
file's 256-entry palette), `+0x24` file version (0..3), `+0x28` / `+0x2c` pools used by version
3 files (all parts' pixels, all part lists, each in one block).
**`RKC_UPDIB_PATTERN`** (0x28): `+0` entry count, `+4` entry array (0x1c each), `+8` judgement
block (0xa8 bytes, `UnitePatData` only), `+0xc..+0x1b` **build rect** `(x, y, w, h)` (the
last two are a width and a height, not right/bottom: `ReadUpd` creates a DIB of
`(+0x14, +0x18)`), `+0x1c` default palette number (-1 when the file has none), `+0x20` name
string, `+0x24` icon DIB (made by `ReadUpd` with a size, never used when the game passes 0 x 0).
**Entry** (0x1c, `RKC_UPDIB_PARTSLIST`): `+0` flags (bit 30 mirrors in x, bit 31 in y; both
XORed with the packet's flags), `+4` x offset, `+8` y offset, `+0xc` palette index offset, `+0x10`
x scale, `+0x14` y scale (per mille of the part size), `+0x18` pointer to the part (0 when the
file's part index is out of range).

Slot and block bookkeeping (all confirmed, trivial):
`CreateUpdBlock(n)` allocates `n` zeroed slot pointers (n <= 0 fails), moves the old ones, frees
the extra; `GetUpd(i)` is 0 outside `0..count-1`; `DeleteUpd(i, recreate)` frees the file's data but keeps
the slot object (and calls `CreateTemporaryDIB` when `recreate == 1`); `ExchangeUpd(a, b)` swaps two
slot pointers (fails for equal or out-of-range indices); `InsertVSBlock(i)` inserts a new block at
list position `i` (valid `0..count`); `Release` frees every file, the slot array, every block
and the tables. `GetVScreen(i)` only checks `i < count` (a negative index is not caught).

---

## 2. The pattern file as `RKC_UPDIB_UPD::Read` reads it (confirmed)

```
char[12] kind      "UnitePatData" | "NJudgeUniPat" | "ShadowLowPat"   (anything else: fails)
char[3]  version   ASCII digits, parsed with atoi; 0..3 accepted
u8       0
i32 npart                    (>= 0)
[version >= 3] i32 pixel_total   (a sizing hint: the reader pre-scans the file to size the pools)
per part:  i32 bpp, i32 w, i32 h, i32 packed
           ShadowLowPat: bpp is forced to 1 whatever the file says
           stride = 4-aligned row: bpp 4 -> (w+1)/2, 1 -> (w+7)/8 (then +3 &~3),
                    any other bpp is treated as 8: w
           packed == 0: stride*h raw bytes (rows bottom-up, like a DIB)
           packed != 0: a 16-byte LZ header (dword 3 = compressed length) + that many bytes,
                        decoded by RK_LzDecodeMemoryToMemory
i32 npattern
[version >= 3] i32 entry_total
per pattern: i32 nentries (>= 0), i32 x, i32 y, i32 w, i32 h      (the build rect)
             UnitePatData only: 0xa8 bytes (the judgement block)
             [version >= 1] i32 default_palette
             per entry: i32 flags, i32 part, i32 x, i32 y, i32 palette_offset,
                        i32 xscale, i32 yscale       (part out of range -> entry's part = null)
i32 npalette
per palette: 256 x { u8 R, G, B, pad }   (stored in memory as RGBQUAD B, G, R, 0)
[version >= 2] per pattern: i32 length + that many bytes (the name)   (the first length is read
               before the loop, so each pattern has exactly one)
```

OpenSF's `sf_upd_parse` reads exactly this. Facts it does not use: entry `flags`, `palette_offset`,
`xscale`, `yscale` (fields `a`, `b`, `c`, `d`); **across all 484 shipped pattern files none of them is
ever set** (flags 0, offset 0, scales 1000: checked with a scan of every `.njp/.Njp/.sdw/.upd`), so
that is not visible with the shipped data. `Font01.njp`: 65 parts (part 0 = 96 x 192, 8-bit, pixel values 0
and 1 only), 65 patterns, one palette whose entries 0, 1, 2 are black, white, black.

Errors: any short read returns 0 and leaves the slot half-filled (`Release` is called first on
the next `Read`).

---

## 3. The draw queue and the order things are drawn in (confirmed)

* **Queueing**: `UPDIB::SetPacket(block, vs, ...)` builds a packet, `VS::SetPacket` /
  `InsertVSPacket(0)` puts it at the **head** of that virtual screen's list. Block or VS out of
  range: nothing is queued, returns 0.
* **Rendering** `UPDIB::Render(dib, block, reverse, a, b, clip)`; the game calls it as
  `Render(dib, -1, 0, 0, 0, NULL)` everywhere (also at the end of the frame, the save-picture
  and the loading screens):
  1. blocks are visited from the **last block to block 0** (block 0 is on top);
  2. inside a block, virtual screens from **index 31 down to 0** (VS 0 is on top);
  3. inside a virtual screen, packets from the **oldest to the newest** (the list tail first), so
     later calls draw over earlier ones.
  With `reverse != 0` all three would run the other way; the game never asks. `Render(dib, k,
  ...)` with one block draws just that block, in the same (reversed) order.
  There is no depth sorting, no batching and no clipping beyond what the packet carries: the
  clip rectangle argument is `NULL` for the game's frame.
* `FlushVSBlock(-1)` empties every virtual screen of every block (the frame routine calls it
  after rendering); a flushed queue costs nothing to reuse.
* The game renders to its own 640x480 24-bit DIB and presents it with `TransferToDDB`
  (`SetDIBitsToDevice`, no scaling) at the end of the frame.
* The pre-render in `ReadUpd` (when given a size) draws each pattern into a temporary
  `w x h` 24-bit DIB with a flag-1 packet at `(-rect.x, -rect.y)` and shrinks it with
  `ZoomToDIB` into the pattern's icon; the temporary DIB is not cleared first. The game
  passes 0 x 0, so none of it runs.

Layer facts that `docs/formats.md` already gives (screen layers 20, 19, 18 = world, darkness
multiply on 18; lower number = on top) are exactly this order.

---

## 4. `RKC_UPDIB_VSPACKET::Render` (confirmed, decompiler read and objdump of the compare/branch sites)

Dispatch on the flags word, first match wins:

| flag | meaning |
|---|---|
| 0x100 | point (`DrawPoint` at x, y) |
| 0x200 | line (x, y) to (+0x14, +0x18) read as the second corner |
| 0x400 | box outline, corners (x, y) and (+0x14, +0x18) |
| 0x800 | filled rectangle |
| 0x1000 | draw the packet's DIB (+0x50) |
| none of those | draw a pattern (+0x24 file, +0x28 pattern) |

For points, lines, boxes and fills the mode word given to `RKC_DIB` is
`(flags & 2 ? 4 : 0) | (flags & 0x40 ? 8 : 0)` (flag 2 = additive, flag 0x40 = "shade", see 8);
the colour is the low byte of the three tint shorts (R, G, B), the opacity is `+0x1c`, and
**flag 4 drops the clip rectangle** (the clip argument becomes `NULL`).
For lines and boxes the packet's `x, y` and `+0x14, +0x18` are the two corners (so `+0x14`/`+0x18` are
not scales there).

### 4.1 Pattern flags

| bit | effect |
|---|---|
| 0x0001 | **no colour key**: key = -1 (every pixel is drawn, index 0 included); otherwise key = 0 (index 0 is transparent) |
| 0x0002 | additive transfer (mode bit 4) |
| 0x0004 | do not clip to the Render clip rectangle |
| 0x0008 | multiply transfer (mode bit 0x10); combined with 2 the mode is 0x14 |
| 0x0010 | invert the palette (255 - c, after tinting); **see 4.4** |
| 0x0020 | clip to the packet's own rectangle `+0x40..+0x4c` (inclusive) |
| 0x0040 | primitives only: shade mode |
| 0x0080 | **text palette**: entry 1 of the palette gets the packet's colour (section 5) |
| 0x2000 | grey: every palette entry becomes `max(R, G, B)` in all three channels (after tint and invert) |
| 0x40000000 | mirror in x (XOR the part's own bit 30) |
| 0x80000000 | mirror in y (XOR the part's own bit 31) |

(The `RKC_RPGSCRN` status bits of `docs/formats.md` are a different word; the UPDIB flags above
are what `RKC_RPGSCRN` builds from them.)

### 4.2 Which palette, which carrier

1. `UPD = GetUpd(+0x24)`, `pattern = GetPattern(+0x28)`: either missing, returns 0.
2. Palette number `+0x2c`; -1 means the pattern's default (`pattern+0x1c`). `GetPalette` is
   null outside `0..npalette-1` and then the packet is not drawn (returns 0).
3. The pattern is drawn only if its build rect has `w != 0` and `h != 0`. Entries are visited in
   file order; **an entry whose part pointer is null aborts the whole pattern** (returns 0,
   earlier entries stay drawn).
4. Palette carrier DIB `local_40`: normally the UPDIB's scratch 1x1 DIB (`+0x2c`); but if the
   three tint shorts are all 1000 **and flag 0x10 is set**, the UPD's own palette DIB
   (`GetPaletteDIB`) (see 4.4). Per entry the carrier gets: bits per pixel = part's `bpp`,
   width, height from the part, bitmap pointer = the part's pixels (`SetBitmap`), restored to null
   after the entry.
5. Number of palette entries touched: 16 for 4-bit parts, 256 for the rest (`(bpp != 4) ? 256 : 16`).

### 4.3 Mirroring, scaling, rectangles

Per entry, with `part.w`, `part.h`, `ox = entry.x`, `oy = entry.y`, `sx = entry.xscale`,
`sy = entry.yscale`, packet anchor `(px, py)`, packet scale `(psx, psy)`:

```
flipbits = ((entry.flags ^ pkt.flags) & 0x40000000 ? 1 : 0) | ((entry.flags ^ pkt.flags) & 0x80000000 ? 2 : 0)
if flipbits: copy the part into the UPDIB's temporary 8-bit DIB with TransferToDIBEx(mode = flipbits)
             and use that copy as the source (the palette then goes onto the copy)
pal_off = entry.palette_offset + pkt[+8]                (int)
wscaled = sx * part.w / 1000        hscaled = sy * part.h / 1000
if pkt mirrors x:  ox' = -wscaled - ox        else ox' = ox      (the same for y with hscaled, oy)
dst.left   = psx * ox' / 1000 + px
dst.top    = psy * oy' / 1000 + py
dst.right  = (wscaled + ox') * psx / 1000 - 1 + px          (inclusive)
dst.bottom = (hscaled + oy') * psy / 1000 - 1 + py
src = (0, 0, part.w - 1, part.h - 1)
```

All divisions truncate. **Clipping happens only for unscaled packets** (`psx == psy == 1000`;
the entry's own scale is already in `wscaled`, so entry scales are clipped as ordinary 1:1 draws
once `dst` and `src` sizes agree): (a) flag 0x04 clear and a clip rectangle given: dst is
clipped to it and src moved by the same amount; (b) flag 0x20: dst clipped to the packet's rectangle, src moved
by the amount cut at the left/top, shortened at the right/bottom by the amount cut. After
clipping, `w = right - left + 1`, `h = bottom - top + 1` for dst and src; the entry is skipped
unless all four are `> 0`. Then:

* dst size equals src size: `TransferToDIBFast` (opaque copy, no key; also used for bpp 1/4 which
  go through `TransferToDIB(key = -1)`) when opacity is 1000, `pal_off == 0`, flags & 10 == 0 and
  flag 1 is set; `TransferToDIB(key = 0)` when flag 1 is clear; otherwise
  `TransferToDIBEx(dst, left, top, w, h, src, sl, st, pal_off, key, opacity, mode, hispeed)`.
* sizes differ (scaled): `ZoomToDIB` (the same two shortcuts) or `ZoomToDIBEx`. **Scaled draws
  support 8-bit and 24-bit sources only** (see 7.7): scaled 1-bit shadows and 4-bit parts draw
  nothing. No clipping is done in this function for them; `ZoomToDIB` clips to the destination
  DIB's bounds.

### 4.4 Palette preparation, per entry, 8-bit and 4-bit parts (flag 0x80 clear)

`SetPalette(carrier, palette)` copies all entries (256, or 16 for the 4-bit carrier). If the tint
shorts are not all 1000, with `d = tint - 1000` for R, G, B respectively:

```
c' = c + (d <= 0 ? c * d / 1000 : (255 - c) * d / 1000)            (per channel, truncating, no clamp needed)
```

then flag 0x10: `c' = 255 - c'`; then flag 0x2000: all three = `max(R', G', B')`.
OpenSF's `apply_tint` is this formula.

**Flag 0x10 bug (confirmed in objdump, 0x100037b6)**: the palette DIB of the UPD itself is used as
the carrier exactly when the tints are neutral **and flag 0x10 is set**; the invert then runs
on the file's stored palette in place, so every draw with this flag flips it back and forth for all
later users. Whether the game ever sets 0x10 was not checked (no packet in the shipped data
gives a hint); in normal use the carrier is the scratch DIB and the file palette is untouched.

**1-bit parts** (`ShadowLowPat`): the carrier palette entry 1 (bytes +4, +5, +6 of the palette = B, G, R) is set; all-neutral tints
give entry 1 = black (and entry 0 is not touched: it is never drawn). With a non-neutral tint:
`R = (tintR < 1000 ? 0 : (tintR - 1000) * 255 / 1000)`, and **G and B are both computed from tintR
as well, when their own tint is >= 1000** (else 0) (decompiled as written; confirmed there is no
`+0x32`/`+0x34` read in those two expressions). With the transfer's opacity this makes the shadow
colour a black that is lightened only by a red tint above 1000; shadows in the game are
black.

### 4.5 DIB packets (flag 0x1000)

No pattern: the packet's DIB (+0x50) is drawn at `(x, y)` with size from the DIB, **ignoring the
Render clip rectangle**, honouring flag 0x20 (clip to the packet rect), flag 1 (key -1, else
key 0: for a 24-bit source the key is the packed colour `(b0 << 16) | (b1 << 8) | b2`, so key 0 is
**pure black**, and black is transparent unless flag 1 is set), `+8` as palette offset, opacity, flag 2
(add) and flag 8 (multiply). The darkness sheet (`formats.md`) is exactly this: flags `0x1009`.
Fast copy when opacity 1000, `+8 == 0`, flags & 10 == 0 (key -1 -> `TransferToDIBFast`,
key 0 -> `TransferToDIB`).

---

## 5. Text packets: `SetStringsPacket` and `GetFontParam` (confirmed)

`SetStringsPacket(block, vs, file, x, y, text, r, g, b, flags, maxcount, charspace, linespace, opacity)`:

* font file `file`, pattern 0 is the single-byte sheet: cell size `cw = part_w / 16`, `ch =
  part_h / 16` (`GetFontParam` returns them; division rounds toward zero for positive sizes:
  `Font01.njp` 96 x 192 -> 6 x 12). `maxcount == 0` means 2,000,000.
* Text is **Shift-JIS**: a byte `0x80..0x9f` or `>= 0xe0` is a lead byte (two bytes, counted as
  two characters against `maxcount`); anything else is one character, including bytes `0xa0..0xdf`.
* single byte `c`: newline (10) -> `y += ch + linespace`, `x` back to the start; space (0x20) ->
  `x += cw + charspace`, nothing drawn; every other byte -> one packet and `x += cw + charspace`.
  The packet: pattern 0 drawn at `(x - (c & 15) * cw, y - (c >> 4) * ch)` (so cell `(c & 15, c >> 4)`
  lands on the pen), `flags = flags | 0xa0` (text palette + clip rect), clip rect = the cell
  `(x, y, x + cw - 1, y + ch - 1)`, palette = the pattern's default, tints = `(r, g, b)`,
  opacity as given. Control bytes below 0x20 other than 10 draw their (usually blank) cell.
* double byte `lead, trail`: pattern `lead - 0x7f` (lead < 0xa0) or `lead - 0xbf` (lead >= 0xe0); the
  cell `(trail & 15, trail >> 4)` of **double-width** cells (`2 * cw` wide) lands on the pen; clip
  rect `(x, y, x + 2 * cw - 1, y + ch - 1)`; pen advance `2 * cw + charspace`; palette -1. The trail
  byte is read even at a string's end (a lone lead byte reads the terminator).
* Render of such a packet (flag 0x80): entries 0 and 2 of the carrier palette come from the font's
  palette, **entry 1 is the packet colour** (R, G, B = the low bytes of the three tint shorts);
  the other entries are whatever the scratch carrier held. `Font01.njp` has values 0 and 1 only, so
  text is "transparent where 0, the packet colour where 1".
* The packet does the clipping through flag 0x20 (section 4.3 (b)), which is where the left-edge
  artefact of 7.1 matters.

---

## 6. `RKC_DIB`

### 6.1 Object

`+0` pointer to a `BITMAPINFOHEADER` (0x28 bytes) followed by the palette (`GlobalAlloc` zeroed),
`+4` pointer to the palette (null for 16 and 24-bit), `+8` pixel pointer. `Create(w, h, bpp,
alloc)`: bpp 1, 4, 8, 16, 24 only (else 0); `w == 0 || h == 0` only allowed with `alloc != 1`;
header size 0x28, planes 1, compression 0, `biSizeImage = stride * h`, clr used/important 0; the
palette (2, 16, 256 entries) is zero. With `alloc == 1` the pixels are allocated **uninitialised**
(`GlobalAlloc(0, ...)`): the game calls `FillByte(0)` right after for its screens.
`SetBitmap(p)` swaps the pixel pointer and returns the old one (nothing is freed): this is how
parts are borrowed as DIBs. `GetRect` = `(0, 0, w, h)`. `Release` frees both blocks.
`Copy(src)` = `Create` with the same size and bpp, memcpy, `CopyPalette`.

### 6.2 `GetAlignWidth` (confirmed): the stride

| bpp | stride |
|---|---|
| 1 | `(((w + 7) / 8 + 3) / 4) * 4` |
| 4 | `((((w + 1) / 2) + 3) / 4) * 4` |
| 8 | `((w + 3) / 4) * 4` |
| 16 | `((w * 2 + 3) / 4) * 4` |
| 24 | `(((w + 1) * 3 + 3) / 4) * 4` |
| other | -1 |

**24-bit rows carry one extra pixel**: for `w` a multiple of 4 the stride is `3 * w + 4`, not
`3 * w`. Every 24-bit buffer (the 640 x 480 screen: 1924 bytes a row) is laid out like that, and
`WriteFile` / `ReadFile` use the same stride (6.3). `GetPaletteCount`: 2, 16, 256 by bpp, 0 for
16/24, or the header's colours-used field when it is not 0.

### 6.3 Files

* `WriteFile(path)` (1/4/8/16/24 bpp): `BITMAPFILEHEADER` (`BM`, size = `stride*h + 0x36 +
  palette*4`, offset = `0x36 + palette*4`, reserved 0), the 0x28-byte header **as stored**
  (so `biSizeImage = stride * h` with the odd stride), the palette, then `stride * h` bytes. For a
  24-bit DIB, `bfSize = stride * h + 0x36`. For widths where `3 * w` is already a multiple of 4
  (640, 516, 4 k ...) the file's rows are 4 bytes longer than a standard reader expects, so such BMPs
  appear sheared in ordinary viewers; widths like 391 (the save picture) are unaffected, which is
  why the load screen works. Confirmed from the shipped `Save/0000.Bmp`: 134,118 bytes = 54 +
  1176 * 114.
* `ReadFile(path, mask)`: reads 14 + 40 header bytes, accepts a bpp only when the mask has its bit
  (1 -> 1-bit, 2 -> 4-bit, 4 -> 8-bit, 8 -> 16-bit, 0x10 -> 24-bit), palette size from the bpp (clrUsed
  forced to 0), seeks to `bfOffBits`, reads `stride * h` bytes with the same odd stride (a
  shorter file fails the read and the DIB is released).
* `Convert(src, bpp)`: 8 -> 1 (nonzero pixels become 1, MSB first), 8 -> 4 (high nibble = even
  pixel), 1/4/8 -> 24 (palette expansion), 1/4 -> 8 (unpack) and the palette copy for 8-bit
  destinations; 8 -> 8 and anything above 8 bits in the source are refused.
* `AddOffset(rgbquad, mode)`: adds the quad's 4th byte (`rgbReserved`) to every 8-bit pixel index,
  mod 256; mode 0 all pixels, otherwise only nonzero ones. `ClearUnusedArea`: zeroes the pad bytes
  and pad bits at the end of each row. `PaintArea(x, y, colour)` is a scanline flood fill
  (`ScreenPaintLineScan`, `CompareBitmapColor`) for 8-bit (compares the index to `rgbRed`) and 24-bit
  DIBs, writing with `DrawPoint` at opacity 1000. None of these five is called by the game; they
  are editor tools (confirmed: no reference in `ShadowFlare.exe` or the other engine DLLs for
  `AddOffset`, `PaintArea`, `ClearUnusedArea`, `Copy`).
* `Fill(colour)` per bpp: 1-bit nonzero -> 0xff bytes; 4-bit nibble repeated; 8-bit byte; 16-bit high
  byte first; 24-bit `colour` as a `COLORREF` (`0x00BBGGRR`: bytes B, G, R in memory). `FillByte(v)`
  sets every byte of `stride * h`.
* `TransferToDDB(hdc, x, y)`: `SetDIBitsToDevice` of the whole image; the 7-argument
  overload (zoom 1, 2, 3, 4, 6, 8, 12, 16) tiles the image through `StretchDIBits` in 0x480-pixel
  blocks (an editor view); the game's final present uses the first.

---

## 7. The transfer routines (24-bit destination; confirmed unless marked)

`TransferToDIBEx(dst, dx, dy, w, h, src, sx, sy, paloff, key, level, mode, hispeed)`:
`mode` bit 0 = mirror x, bit 1 = mirror y, bit 2 (4) = additive, bit 4 (0x10) = multiply.
The 9-argument overload is the same for the whole source starting at (0, 0), and the 8-argument
`(dst, dx, dy, src, paloff, key, level, mode, hispeed)` overload takes the size from the source.

### 7.1 Entry checks and clipping (all `TransferToDIB*` and `Ex`)

* `Ex` rejects `level < 0`, `level > 1000` without add, `level > 2000` with add (returns 0, draws nothing);
  rejects a null pixel pointer on either side; the destination must be 4, 8, 16 or 24 bit and
  **at least as many bits as the source** (a 24-bit source into an 8-bit DIB fails); the source 1, 4, 8, 24.
* Clip, in this order: if `dx < 0`: `sx -= dx; dx = 0`; if `dy < 0`: `sy -= dy; dy = 0`; if
  `sx < 0`: `dx -= sx; sx = 0`; if `sy < 0`: `dy -= sy; sy = 0`. Then fail if `dx >= dst.w` or
  `sx >= src.w` (there is no such test for y; the size clamps cover it). Then
  `w = min(w, dst.w - dx, src.w - sx)`, `h = min(h, dst.h - dy, src.h - sy)`; fail if `w < 1`
  or `h < 1`.
* **The width is not reduced when the left edge was cut** (`dx < 0` moves the source start but
  not `w`): the copy is then bounded only by `src.w - sx`. For a whole part drawn from `sx = 0` this
  is exact. For a source that continues to the right of the wanted area (a text cell
  taken from a sheet, flag 0x20 clipping), a draw that starts left of the DIB reads
  `|dx|` extra columns of the next cell and puts them at `dx + w ... w - 1`. The same at the top.
  Right and bottom edges are clipped exactly.
* Mirroring: the source pointer walks backwards in x (mode 1) and/or the rows go the other
  way (mode 2). Only the 8-bit source paths of the 24-bit destination implement the mirror
  modes with all blends; 1-bit and 4-bit sources with a nonzero mirror bit **return 1 without
  drawing**; the game gets them through the temporary DIB copy of 4.3 instead.

### 7.2 8-bit source into a 24-bit destination

`i = (src_index + paloff) & 0xff` (the key test uses the raw source index, `index != key`, so
`key = -1` never matches and `key = 0` hides index 0), `P = palette[i]` = (B, G, R).
Per pixel that passes the key test, per channel `c` (`d` = destination, `p` = palette colour),
`L` = level:

| mode | level | result |
|---|---|---|
| 0 | 1000 | `d = p` |
| 0 | < 1000 | `d = d * (1000 - L) / 1000 + p * L / 1000` (two truncating divisions, summed; with hispeed the same two values come from the tables, section 9) |
| 4 (add) | 1000 | `d = min(255, d + p)` |
| 4 | < 1000 | `d = min(255, d + p * L / 1000)` |
| 4 | > 1000 | `d = min(255, d + p + (255 - p) * (L - 1000) / 1000)` (hispeed: `satadd[d][T_L[p][L]]`, section 9) |
| 0x10 (multiply) | any | `d = p * d / 255` — **the level is ignored** |
| 0x14 (add and multiply) | | checked 2026-12-11 in `TransferToDIBEx` (`0x10005260`): the three 24-bit-destination blocks for an 8-bit source test (add, multiply) = (0, 0), (1, 0), (0, 1), so 0x14 matches none of them and control falls to the final 8-bit-source block of the function, which has no mode test (it is the add form). Whether the game ever sends flags 0x2 + 0x8 together was not checked |

8-bit source into an **8-bit destination**: the **level is ignored**. Without add: index copy with
the key test, `d = (s + paloff) & 0xff` when `s != key`. With add: `d = satadd[(s + paloff) & 0xff][d]`
(`min(255, ...)` of the two indices; this is the "added" light sheet of `formats.md`, mode 4 level
1000 into an 8-bit DIB); it **needs the hispeed object** (null: returns 1 without drawing).

### 7.3 4-bit and 1-bit sources into a 24-bit destination

Mirror bit set: nothing is drawn (returns 1). `paloff` is ignored. Nibble order: **even pixel = high
nibble**; 1-bit: **MSB = left pixel**. Index test `index != key`.

* 4-bit, mode 0: level 1000 -> copy of `palette[index]`; level < 1000 needs the hispeed object (**without it nothing is drawn**) and
  uses the same two-term blend via the tables; modes 4 and 0x10 exist (hispeed required) and
  were not read line by line (assumed to follow 7.2).
* 1-bit: same structure; index 1 is the only index drawn with key 0; its colour is carrier palette
  entry 1 (black by default).

### 7.4 24-bit source into a 24-bit destination

Key test on the packed source colour `(b0 << 16) | (b1 << 8) | b2` (`key = 0`: black is transparent;
`key = -1`: never), no palette offset. Mode 0: level 1000 copy; level < 1000 the two-term blend per channel;
mode 4: `min(255, d + s * L / 1000)` for L <= 1000, `min(255, d + s + (255 - s) * (L - 1000) / 1000)`
above; multiply (0x10) is **not** implemented for 24-bit sources (falls through; no draw).

### 7.5 `TransferToDIB` and `TransferToDIBFast`

`TransferToDIB(dst, dx, dy, w, h, src, sx, sy, key)`: same clipping as 7.1, opaque colour-keyed copy
for every source/destination pair (the key test as above; mirror not available). `TransferToDIBFast` is
the same without a key for 8- and 24-bit sources (a row copy), and sends 1- and 4-bit sources to
`TransferToDIB(key = -1)`. Neither returns an error for a clip-out (returns 0, harmless).

### 7.6 Scaled copies: `ZoomToDIB` and `ZoomToDIBEx` (confirmed formula, rest read in outline)

`ZoomToDIB(dst, &drect, src, &srect, key)` and `ZoomToDIBEx(dst, &drect, src, &srect, paloff, key, level, mode)`
take rectangles as `(x, y, w, h)`. Nearest-neighbour, inverse-mapped:

```
for dy in max(drect.y, 0) .. min(drect.y + drect.h, dst.h) - 1:
  for dx in max(drect.x, 0) .. min(drect.x + drect.w, dst.w) - 1:
     sx = srect.x + (dx - drect.x) * srect.w / drect.w
     sy = srect.y + (dy - drect.y) * srect.h / drect.h
```

(top-left origin, no half-pixel offset, no filtering, truncating division.) Fails if the
destination rectangle starts at or beyond the DIB's right/bottom or ends at or before 0. `key < 0` skips
the key test. `Ex` blends with the **same per-pixel formulas** as 7.2/7.4 for 8-bit (palette) and 24-bit
sources; its only mode test is `(mode & 4)`: **multiply (0x10) is ignored** (the draw is a normal blend),
and 1-bit and 4-bit sources are **not handled at all** (nothing is drawn). 8 -> 8 (index copy with key
and `paloff`), 8 -> 16, 8 -> 24 and 24 -> 24 exist for mode 0 and for add; the add
paths also exist at level 1000 and above (not read in detail).

### 7.7 Not read in detail

16-bit destinations (555 packing: the same formulas on `(v >> 7) & 0xf8`, `(v >> 2) & 0xf8`, `(v << 3) & 0xf8`
channels, rebuilt with `& 0xfc1f`-style masks), the 4-bit destination, and the 8-bit
destination blends other than the index add of 7.2: present, structurally parallel to the 24-bit
ones, never reached by the game (no 16-bit DIB is created).

---

## 8. The primitives (confirmed)

Every primitive takes `(r, g, b, level, mode, clip)`. 8, 16 and 24-bit destinations; other bpp -> 0.

* `DrawPoint(x, y, r, g, b, level, mode, clip)`: the clip rectangle is **inclusive** on all four
  sides, then the DIB bounds; the row is `h - 1 - y` (bottom-up). 8-bit: writes `r` as the palette
  **index** (level and mode ignored). 24-bit:
  * mode 0, level 1000: `(B, G, R) = (b, g, r)`; level != 1000:
    `d = d * (1000 - L) / 1000 + c * L / 1000` per channel (two truncating divisions);
  * mode 8 ("shade"): `L < 1000`: `d = d - d * (1000 - L) / 1000`; `L > 1000`:
    `d = d + (255 - d) * (L - 1000) / 1000`; `L == 1000`: no change;
  * mode 4 (add): **bug, confirmed in objdump**: the three saturated sums are computed, but
    the stores are `[p+0] = B'` (0x1000179e), `[p+1] = G'` (0x100017b9) and then `[p+1] = R'`
    (0x100017c7): byte 2 is never written and the green byte ends up holding the red sum.
    So an additive point on a 24-bit DIB gives `B' = min(255, B + b*L/1000)`,
    `G' = min(255, R_dst + r*L/1000)` and leaves R as it was. Lines, boxes and the 24-bit
    corner pixels drawn with flag 2 inherit it. The 16-bit additive point has the same double
    store (0x100013cb, 0x100013dc, 0x100013ec). `DrawFill`'s add does not have the bug.
* `DrawLine(x1, y1, x2, y2, ...)`: endpoints inclusive, drawn by `DrawPoint`. Let `n = |dx| + 1`,
  `m = |dy| + 1`. If `m < n` the line runs along x: for `i = 0 .. n - 1` the pixel is `(x1 + s_x * i,
  y1 + s_y * (i * m / n))`; otherwise along y symmetrically: `(x1 + s_x * (i * n / m), y1 + s_y * i)`
  for `i = 0 .. m - 1` (`s` = +1 / -1 by direction). Horizontal and vertical lines are the
  `n == 1` / `m == 1` cases and are handled by their own branches with the same result.
* `DrawBox(x1, y1, x2, y2, ...)` outline: normalises the corners, then four `DrawLine` calls:
  top and bottom rows (each only if its row is inside the DIB, clamped in x to `0..w-1`), then the
  left and right columns (each only if its column is inside, clamped in y). **Each corner pixel is drawn twice**
  (matters for alpha and add: a box at opacity 300 has its four corners darker/brighter). A box
  whose top row is off the DIB still draws its sides.
* `DrawFill(x1, y1, x2, y2, r, g, b, level, mode, clip, hispeed)`: corners normalised, inclusive;
  rejected (returns 0) when it does not intersect the clip rectangle (given) or the DIB; clipped to
  both. 8-bit: writes `r` as an index, ignores level and mode. 24-bit, in the order of the tests:
  mode & 0xc == 0 and `L == 1000` -> solid colour; else mode & 4 == 0:
  mode & 8 == 0: alpha, `d = d * (1000 - L) / 1000 + c * L / 1000` (hispeed: the two table lookups,
  same values); mode & 8: shade as in `DrawPoint` (applied to all three bytes of every pixel);
  else (mode & 4): add: `L <= 1000`: `d = min(255, d + c * L / 1000)`, `L > 1000`:
  `d = min(255, d + c + (255 - c) * (L - 1000) / 1000)`; with hispeed the first term comes from table T_L.
  There is a third hispeed branch in the add (table `0x7d200`, `L` up to 2000).
* Packets built by the engine (`RKC_UPDIB_VSPACKET::RenderPoint/Line/Box/Fill`) pass the packet's
  clip only if flag 4 is clear. The "Check Targets" box of `formats.md` (four line packets, 0x204) is flag
  0x200 | 4 = lines with no clip.

---

## 9. `RKC_DIBHISPEEDMODE`: the lookup tables (confirmed)

Size 0x11a300 bytes, built once by the constructor (`Initialize(..., 1)` makes one; the game
always does). All per-channel values are bytes.

| offset | size | content |
|---|---|---|
| `0x00000` | 256 x 1001 | `T_src[v][k] = v * k / 1000`, k = 0..1000 |
| `0x3e900` | 256 x 1001 | `T_dst[v][k] = v * (1000 - k) / 1000` |
| `0x7d200` | 256 x 2001 | `T_lvl[v][k] = v * k / 1000` for k <= 1000, else `(k - 1000) * (255 - v) / 1000 + v` (clamped 0..255) |
| `0xfa300` | 256 x 256 | `satadd[s][d] = min(255, s + d)` |
| `0x10a300` | 256 x 256 | `mul[s][d] = s * d / 255` |

The constructor adjusts `T_src`/`T_dst` when a pair would sum above 255 (decrement the larger);
because both are floors of fractions of `v`, `T_src[v][k] + T_dst[v][k] <= v <= 255` always
holds, so the adjustment never fires. **Hence the hispeed alpha blend is exactly
`T_dst[d][L] + T_src[s][L] = d * (1000 - L) / 1000 + s * L / 1000`** (two truncations), the same as the
code path without the object. The additive paths use `satadd[d][T_lvl[s][L]]`; the multiply
table is built but the transfer code multiplies with an inline `/ 255`.

---

## 10. The small and library rows

All of these rows are in `catalog.csv`.

* `RKC_UPDIB.dll` 0x10004216 .. 0x10007f4e and `RKC_DIB.dll` 0x1000ff10 .. 0x10013910 (about
  95 + 86 rows that the catalog first listed as game code) are the Visual C++ 2003 C runtime and the C++
  exception-handling runtime statically linked into each DLL: heap (`_malloc`, `_free`,
  `HeapAlloc` wrappers, `__sbh_*` small-block heap), TLS, `_atoi`/`_atol`, locale and ctype tables,
  `memcpy` / `memmove` (the two 305-line routines), `GetStringTypeA/W`, `LCMapStringA/W`, `__DllMainCRTStartup`,
  `__CxxFrameHandler`, `_CxxThrowException` support, `__ehvec_ctor/dtor`. None of them draws; they
  were reclassified `library`. One of them matters when reading the pattern format:
  `0x10004807` (`FUN_10004807`, `atoi` on the three version digits).
* `RKC_UPDIB.dll` `operator=` rows (0x100015b0 .. 0x10001630) are member-wise copies of the objects
  (`PATTERN` 0x28 bytes, `VSPACKET` 0x54, `VS` 8, `VSBLOCK` 0x14, `UPDIB`/`UPD` 0x30 bytes
  (one function: identical code), `HISPEEDMODE` `rep movsd` of 0x11a300 bytes). Copying a
  `VSPACKET` also copies its list links, which is why `SetPacket(VSPACKET*)` copies field by field
  and skips `+0x38/+0x3c`.
* Accessors with the same code are folded by the linker: 0x10002070 is both
  `PATTERN::GetDefaultPaletteNo` and `UPD::GetPaletteCount` (returns `+0x1c`, which for a UPD is the
  palette count), 0x10002090 is `PATTERN::GetIcon` and `UPD::GetVersionNo` (`+0x24`), 0x10002de0 is
  `UPD::GetFilename`, `UPDIB::GetUpdCount` and `VSBLOCK::GetVSCount` (`+4`), 0x10002e00
  `PATTERN::GetJudgement` / `UPD::GetStatus` (`+8`), 0x10002e10 `PATTERN::GetPartsListCount` /
  `UPD::GetType` (`+0`).

---

## 11. The patched DLL in the game folder

The `RKC_UPDIB.dll` that is installed differs from `RKC_UPDIB.dll.orig.bak` in four places (all confirmed by
`cmp -l` and objdump): two bytes at file offset 0x1e0 (not decoded), and the three
`call VSPACKET::Render` sites in `RKC_UPDIB_VS::Render` (0x100030ab, 0x100030d2, 0x100030ff)
redirected to a 0x103-byte hook at **0x100080f0**. The hook: if the target DIB is null or **narrower
than 0x500 (1280) pixels it jumps straight to the original `VSPACKET::Render`**; otherwise it adds
**(+320, +60)** to the packet's x, y (and to `+0x14`/`+0x18` when flags & 0xe00 is set (primitives
that use a second corner), and to the packet rect `+0x40..+0x4c` when flag 0x20 is set) and to the
clip rectangle argument, calls the original, and subtracts the same offsets afterwards. That is a
centring shim for a 1280 x 600+ target (a 640 x 480 picture centred), not original behaviour. The
Ghidra decomp is of the pristine file: every statement above is about the original.

`RKC_DIB.dll` has no backup next to it; whether it was patched was not checked (its modification
time, Nov 19 14:00, equals the untouched files of the install, `RKC_UPDIB.dll` is Nov 19 19:03).
