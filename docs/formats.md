# ShadowFlare data formats

Notes from reading the original engine (`RK_FUNCTION.dll`, `RKC_UPDIB.dll`,
`RKC_RPGSCRN.dll`) and checking against the shipped files. All integers are
little-endian.
Status: **confirmed** = parsed and rendered correctly across every shipped file;
**guess** = plausible but unverified.

## Install layout

The Steam/installer copy unpacks `Data.sma` into loose files:

| Folder | Contents |
|---|---|
| `Character/{ENEMY,ITEM,OBJECT,OPTION,PARTNER,PEOPLE}/<id>/` | `Animation.Caf`, `Animation.Njp`, `Animation.Sdw` |
| `Player/{Male,Female,Common}/` | player sprites (`Animation00.Njp/.Sdw`), UI bits |
| `Map/` | `*.Map` (36 bytes each), `Ground/`, `Object/`, `Animation/`, `Pattern/` |
| `Scenario/<id>/` | scenario scripts (`ScenaScriptV000`) |
| `Save/` | `.Ssv` saves, `.Bmp` thumbnails, `.msk` map reveal masks |

## RCLIB-L compression (confirmed)

Used inside other files, not as a standalone file.

```
0   char[7]  "RCLIB-L"   (byte 7 varies, ignored by the loader)
8   u32      decoded size
12  u32      packed payload size
16  payload
```

LZSS with a 4 KiB ring, zero-filled, write position starting at `0xFEE`.
Each flag byte covers 8 tokens, most significant bit first:

* bit **0**: one literal byte.
* bit **1**: two bytes `b0 b1`; offset `b0 | (b1 & 0xF0) << 4`, length `(b1 & 0x0F) + 3`.

Note the flag polarity is the reverse of Okumura's LZSS.

## Pattern files (confirmed)

Signatures: `UnitePatData`, `NJudgeUniPat` (`.Njp`), `ShadowLowPat` (`.Sdw`),
followed by a three-digit version (`000`–`003`) and a NUL: 16 bytes in all.

```
i32 nparts
[v>2] i32 total part bytes (allocation hint)
part[nparts]:
    i32 bpp        4 or 8; ignored in ShadowLowPat, which is always 1
    i32 w, h
    i32 packed     0: raw pixels follow; else an RCLIB-L block follows
    pixels         stride*h bytes, stride = row bytes rounded up to 4
i32 npatterns
[v>2] i32 total entries (allocation hint)
pattern[npatterns]:
    i32 nentries
    i32 rect[4]    x, y, w, h relative to the anchor
    [UnitePatData] 0xA8 bytes: read only when the file's signature is `UnitePatData` (the map editor's own kind), kept
                   and never used by the engine (confirmed, `upd_read`); no shipped file has that signature
    [v>0] i32 default palette (version 0: -1, no default, so a draw without a palette draws nothing; confirmed, PATTERN constructor 0x10001fb0)
    entry[nentries]:
        i32 a          entry flags (confirmed, `vspacket_render`): bit 30 mirrors the entry in x, bit 31 in y, XORed with the packet's
                       own flags (the game sets none); honoured by `draw_pattern_mode` on 8-bit parts (1-/4-bit parts with a mirror bit draw nothing); 0 in all 339,189 shipped entries
        i32 part       index, or out of range for "nothing"
        i32 x, y       offset of the part's top-left from the anchor
        i32 b, c, d    palette offset (added to the index, mod 256; 0 everywhere seen), x and y
                       scale per mille (1000 everywhere seen) -- confirmed, `RKC_UPDIB_UPD::Read` / `Render`
i32 npalettes
palette[npalettes]: 256 × {u8 r, g, b, unused}
[v>1] name[npatterns]: i32 len, char[len]   (optional trailer)
```

* Pixel rows are stored **bottom-up** (Windows DIB order).
* 4 bpp: high nibble is the left pixel; the value indexes the first 16 palette entries.
* 1 bpp (shadows): MSB is the left pixel; 1 = shadow.
* Palette index 0 is transparent **unless the draw says "no colour key"** (confirmed, `RKC_UPDIB`
  packet flag `0x0001`, `dll-updib-dib.md` 4.1): then it is an ordinary colour, painted with
  `palette[0]` (tinted and blended like the rest). The exe uses the key-less draw for 59 of its 214
  `SetPacket` calls (flags 5): the window plates (Status.njp 0-10, 13-15, 66, 71, 73, 101, 102, 109,
  119 and more), the HUD plates (Bar.njp 8-11), the card table, the Select.njp backdrops. 1-bit
  shadow masks always key out their 0. OpenSF: `sf_draw_pattern_nokey`.
* **Translucent blend** (confirmed, `RKC_DIB` 7.2): per channel `d' = d * (1000 - L) / 1000 + s * L / 1000`, two
  truncating divisions added (not one division of the difference or of the sum: they differ by 1 in up to a third of the
  cases). Add: `min(255, d + s * L / 1000)`. OpenSF: `sf_blend_ch`.
* **Level range** (confirmed, `RKC_DIB` 7.1/7.2): a transfer refuses a level below 0 or above 1000 (above 2000 when
  added) and draws nothing; an added draw above 1000 is `min(255, d + s + (255 - s) * (L - 1000) / 1000)`. No shipped
  `.Caf` cell has `trans` above 1000. OpenSF: `draw_pattern_mode`, `add_px`.
* **Scaled draws** (confirmed, `dll-updib-dib.md` 4.3 and 7.6): an entry's scale and the packet's
  scale (per mille) place each part at `left = psx * x / 1000 + ax`, `right = (w * sx / 1000 + x) * psx / 1000 - 1 + ax`
  (the same for y). A part whose destination size equals its own is copied 1:1; any other is sampled
  nearest-neighbour from the top-left, `src = (dx - left) * sw / dw` (truncating, no half-pixel offset, no
  filter). Only 8-bit (and 24-bit) parts can be scaled: a scaled 1-bit or 4-bit part draws **nothing**.
  The exe scales in two places: the level digits of the bar (`0x403950`, Bar 0x13 + d, scale `s` on both axes,
  keyed) and the bar's sparks (`0x4039f0`, Bar 6, additive, scale 1000/2000). OpenSF: `sf_draw_pattern_ex`.
* The anchor is the character's feet for sprites, the top-left for map tiles.
* Character `.Njp` files start with empty slots, one per shadow pattern (see `.Caf` below).

## Animation tables, `.Caf` (confirmed)

Signature `CHRAnimation` + three-digit version + NUL (16 bytes). All 170
shipped files are version 2 and parse to the last byte.

```
i32 nanims
anim[nanims]:
    i16 status            bit 0 = loop (confirmed, `SetObject` / `SetPacket`): with it set and the facing's frame count m != 0 the frame
                          drawn is `frame % m`, else the frame is used as is; the other 15 bits are never read (one shipped file has bit 15)
    chart[9]:             one per facing; the 9th is empty in every file seen
        i32 nlayers
        i16 frames        frame count of the chart
        layer[nlayers]:
            i32 ncells
            cell[ncells]: one per frame
                i16 status    bit flags, see below
                i16 trans     opacity per mille, multiplied into the object's opacity whatever the bits (cells without bit 16 carry
                              800 and 700 too; confirmed, `obj_set_packet`)
                [v<2] i16 / [v>=2] i32 object   pattern index
                i16 priority  bucket (confirmed): buckets are drawn from the highest number down, so a higher priority is drawn first
                              (behind) and 0 is on top; two cells of one priority overwrite each other, one >= the table size is not drawn
[v>0] i32 extra[2]        confirmed, `SetObject` only: extra[0] != 0 makes every layer object's palette `extra[1] * animation + bucket`
                          instead of -1 (extra[0]: 0 in 162 files, 1 in 8); extra[1] is that stride (1..7, 23, 24)
```

Cell status bits:

| Bit | Meaning |
|---|---|
| 8 | shadow: `object` indexes the `.Sdw` file, not the `.Njp` |
| 16 | added to the screen (slash trails, glows); the cell's opacity is `trans`, which applies to every cell |
| 64 | the blow (confirmed): an attack or cast lands when the frame just played, or one skipped since the last check, has this bit on a **layer-0** cell; several marks mean several blows (enemy 00000004's attack 5 strikes on frames 3, 11 and 21). Player attack 5: frame 7; cast 13: frame 9. |
| 32, 128, 256 | underlay layers 3, 2, 1 (confirmed): carried into the screen object's status, drawn in the pass below the standing objects; `0x100` on every enemy's animation 3 (the death), `0x20` on the player's fall, the companion's animation 7 and two options. Not read by any tick code |
| 1024, 2048, 4096 | sound slot 0, 1, 2 of the cell crossed this tick (confirmed, `0x45a2a0`; shipped data has only `0x400` and `0x800`) |

* Sprite patterns in a `.Njp` are numbered after the shadow patterns: the
  first N entries of the `.Njp` are empty placeholders, N = shadow count.
* Frame timing is not in the file; the engine's tick rate is still to find.
* Facing order of the 8 charts is still to pin down against the original.

## Maps (confirmed for `.Map`, `.Lst`, `.Gnd`, `.Obl`)

A map is named by its base name (`3rd_1-1`). All 165 shipped maps load.

### `Map/<name>.Map`

```
char[16] "MAPED_FILE v000\x1a"
i32 has[4]    Pattern, Object, Animation, Ground: 1 if that layer exists
i32           never read (confirmed: `ReadMapFile` stops after `has`); an editor COLORREF-like value, 6 distinct values in 165 maps
```

Each layer lives in `Map/<Layer>/<name>.<ext>`:
`Pattern/.Lst`, `Object/.Obl`, `Animation/.Anm` (unused: `Map/Animation/` is
empty in the shipped game and `RKC_RPGSCRN::ReadMapFile` skips layer 2),
`Ground/.Gnd`. File names inside the data do not match the files' case; look
them up case-insensitively.

### `Map/Pattern/<name>.Lst`

Plain text, one pattern file name per line (in `Map/Pattern/`). The line
number is the slot that `.Gnd` and `.Obl` refer to. `?` marks an empty slot.

### `Map/Ground/<name>.Gnd`

```
char[16] "RPGSCRN_GNDv000\x1a"
i32 w, h            grid size in chips
i32 chip_w, chip_h  64x48 (72x48 in a few maps)
i32 mag_x, mag_y    percent, 160 everywhere
block cells         w*h*6 bytes: three planes of w*h u16, row-major
                      plane 0: never read in play (confirmed: the draw tests only planes 1 and 2); 0, or 0x8000 on whole maps (editor flag)
                      plane 1: .Lst slot (0xFFFF = none)
                      plane 2: pattern index in that file
block judge         judge_w*judge_h u16, walkability
```

A *block* is one flag byte, then the raw bytes (flag 0) or an RCLIB-L
block decoding to them (flag 1).

**The loader's strictness (confirmed, `GROUNDBLOCK::ReadFile` `0x10004270`; OpenSF `sf_gnd_parse`).** The signature is compared as
a C string with byte 15 ignored. The six `i32` each fail the load when **negative** and are otherwise taken as they are: `w` or
`h` of **0** is a valid file (the grid stays empty, the judge grid is 0 x 0, and both blocks are read with size 0), and there is
**no upper limit** (OpenSF only refuses a block whose size would not fit the engine's `int`; a map whose `mag` makes the judge
base 0 divides by zero in the engine and fails here). The judge block is **required**: a missing, truncated or broken judge
block fails the whole load (`sf_nav_build`'s "no judge grid" case therefore only arises for a 0-sized grid). Bytes after the
judge block are ignored. The LZ decoder allocates the *header's* decoded size and never compares it with the size the reader
expects: the first `size` decoded bytes are used (a shorter stream leaves the rest unset, zeros in OpenSF; a stream longer than
its own header overruns the engine's buffer, a failure in OpenSF). The 165 shipped `.Gnd` all load.

Chips form a plain rectangular grid: chip (x, y) is drawn with its pattern's
top-left at (x*chip_w, y*chip_h). Only walkability is isometric.

**Which chips are drawn (confirmed, `GroundBlock::SetPacket` `0x100035c0`, exe frame `0x4030f0`).** The view rect (scroll .. scroll + view size - 1)
gives columns `max(left,0)/chip_w .. right/chip_w` and rows likewise (a negative bound counts as 0, far bounds clamp to the grid, an empty
range draws nothing); a chip whose slot field is negative is skipped. A chip outside that range is not drawn even when its pattern spills into the
view: 3472 chips of `ruin4_04` (72-wide patterns on a 64-wide chip) would show 8 px at the left edge otherwise. OpenSF follows this exactly.

**Cells outside the judge grid (confirmed, `GetGroundRect` `0x100038d0`).** Every caller (`0x4145b0`, `0x414990`, and a third scan that goes through `CalcGroundPos`) passes the clamp
flag, so the scanned cell range is pulled into the judge grid and a cell outside it is never read: it does not block. (OpenSF used to treat it as blocking.)

**Judge grid.** Map pixel (px, py) maps to judge cell

```
jx = floor((bx*py + by*px) / (2*bx*by))
jy = floor((bx*py - by*px) / (2*bx*by))
```

with bx = 15*mag_x/100, by = 10*mag_y/100 (24 x 16 at mag 160), so each cell
is a 48x32 px diamond. (15, 10) is not stored in the data; it is the only
pair that reproduces the judge grid size of all 165 maps. The grid spans the
transformed corners of the map: `judge_w = jx(W,H) - jx(0,0) + 2`,
`judge_h = jy(0,H) - jy(W,0) + 2`, with element [0] at
(jx(0,0) - 1, jy(W,0) - 1).

Judge values (confirmed, `0x4145b0` area-free test and `0x414990` swept move): bit 0 blocks walking and ground-level missiles; bit 1 is
conditional: in `mode == 1` tests a cell with bit 1 does not block, and missiles pass it. So 0 = walkable, 1 = solid for all, 3 = lake (blocks
walkers, not missiles), 2 alone blocks nothing; bit 15 (0x8000) is never tested (an editor mark). Shipped: 0 on paths, 1 on grass borders and
islands, 3 on lakes.

Known data quirk: 15 chips of `4th_d03` point at slot 1023, which does not
exist; they are left undrawn.

### `Map/Object/<name>.Obl`

Placed static map objects (trees, rocks, walls, bridges, and invisible
collision blockers). All 165 shipped `.Obl` files (229,900 objects total) are
version 1 and parse to the last byte.

```
char[16] "RPGSCRN_OBJv001\x1a"     (version = the 3 ASCII digits)
i32 count
record[count], 42 bytes each in v001 (36 bytes in v000):
    i32 x, y          position in world units
    i16 slot          .Lst slot (-1 = none / invisible judgement box)
    i16 pattern       pattern index inside slots[slot]
    i16 palette       palette override (-1 = pattern default)
    i16 trans         opacity per mille (1000 = opaque)
    u16 flags         status bits (see below)
    i16 height        elevation in world units
    [v>0] i16 tint[3] R, G, B strength per mille (1000 = unchanged)
    i32 rect[4]       world-space sort/judgement rect relative to (x, y): l, t, r, b
```

**World-to-pixel projection** (confirmed from `RKC_RPGSCRN` constructor defaults
`(15, 10, 10)` and `CalcRealPos`):

```
px = (x - y) * 15 / 100
py = (x + y) * 10 / 100
```

Sprite anchors are shifted vertically by `-height * 10 / 100` pixels; shadows
are drawn at `(px, py)` without the height offset.

**Object status bits** (confirmed from `RKC_RPGSCRN_OBJECT` / `SetPacket`):

| Bit | Meaning |
|---|---|
| `0x0001` | participates in object collision/judgement |
| `0x0002` | conditional judgement flag |
| `0x0008` | has shadow: draw matching `pattern` from `slot + 1` (must be `ShadowLowPat`) |
| `0x0020` | underlay layer 3 (bottom-most) |
| `0x0080` | underlay layer 2 |
| `0x0100` | underlay layer 1 |
| `0x2000` | do not fade when occluding the player |

**Draw order and tinting** (confirmed from `ShadowFlare.exe`,
`RKC_RPGSCRN_OBJECTDISP::InsertSort` / `SortDisplayObject`, and
`RKC_UPDIB_VSPACKET::Render`):

1. Four passes: underlay shadows (`flags & 0x01A0`), underlay objects, normal
   shadows, normal objects. Underlay objects are ordered by layer `3 -> 2 -> 1`.
   **The class is per cell** (confirmed, `CHARANIMBLOCK::SetObject` `0x10001e50` ORs the cell's status into the screen object's
   status; `SetPacket` `0x10006b30` draws a cell in the standing pass only if `status & 0x1a0 == 0`): a `.Caf` cell with `0x100`
   (every enemy's animation 3, the death; the player's fall, `Player/Male` animation 4 facing 8, also carries it) or `0x20` (that
   fall's last frame facing 0..7, the companion, some options) is drawn in the underlay pass, below everything that stands, shadows
   included; the same actor's other cells stay in the standing pass. OpenSF queues an actor once for its standing cells and once per
   underlay class it has (`blit.c` `actor_classes`, `sf_cell_class`).
   **The pre-order (✔ 2026-12-22, machine code of `InsertSort` `0x10006a40`):** the class it compares is word 0 of the LIST CELL
   (`mov cx,[esi]`), which the constructor zeroes and nothing ever fills (`Set` `0x100025f0` stores only the object). So every
   cell in the list counts as class 0: an object of an underlay class (a floor piece, a corpse) never meets its equal and goes to
   the END of the list, in queue order (map objects in map order, then the frame's own objects, the newest first); an object of
   class 0 goes before the first cell, of any class, with a greater key. Only standing things are ordered by the key; floor pieces
   that no box rule separates are drawn in the order of the map file (`boss_earth`: piece 153 over the corpse pile 31;
   `boss_gargoyles`: the whole heap). Until then OpenSF ordered the underlay by key too. The live list of the original can be read
   with `TICKRUN_SCENE=FILE` (tickrun.py).
   **Sort rewritten literally (2026-12-11, `sort_obj_list`, blit.c):** after the pre-order, `SortDisplayObject` takes for each position the first candidate no cell of the remaining list blocks
   (a higher class always blocks, a same-class cell by the rule below); a cycle leaves the position as it was. Before, the
   groups were sorted per class separately, which differs only in a cycle (confirmed `0x10006d00`).
2. Standing objects are pre-ordered by `py0 = ((x + rect.l) + (y + rect.t)) * 10 / 100`
   ascending, then topologically ordered so object `b` precedes `a` whenever
   `b.x + b.l < a.x + a.r && b.y + b.t < a.y + a.b && (b.x + b.r < a.x + a.r || b.y + b.b < a.y + a.b)`.
   **An exact tie of the key** (same layer, same `py0`): the pre-order puts a new cell after every cell of the same class
   and key and the frame queues the map objects first, then the dynamic list, so the **map object is earlier (behind) and the
   actor later (in front)** (confirmed `InsertSort` `0x10006a40`; OpenSF `insert_sort`).
   Among map objects the map order stays; among actors the higher object number first (the engine inserts at the head of the frame's block, and the objects run in ascending number).
   **An actor's rect is its own box** (✔ 2026-12-14): the exe's `CHARANIMBLOCK::SetObject` (import `0x4733bc`) takes a `RECT*` as its
   9th argument, copied to the screen object's `+0x28` that `SetDisplayObject` (`0x10005a00`) hands to `InsertSort`: the enemy, the
   person, the companion and the option object pass their own box `+0x20` (`0x45abcc`, `0x45d6b8`, `0x4603a5`, `0x45e02b`), the player
   `+0x2e8` (`0x4354cd`). OpenSF used a made-up +-80 / +-60 square for enemies, people and the companion; a wide square made
   cycles in the sort and let scenery slip in front of the player (`area_00000004`). The miss text (option `11000011`) is made
   with the box `(r + 1, b + 1, r + 1, b + 1)` of its target's box (`0x42c80a`), so it sorts as a point just past the target's
   corner; OpenSF had a 1-unit box at the target's centre, which blocked the player and put the arch in front.
      **Palettes of `Animation.Caf` layers** (confirmed, `CHARANIMBLOCK::SetObject` `0x10001e50`; the exe's object states call it:
   world items `0x45d620` / `0x45d710` / `0x45d850`, the enemies' `0x45a2f0` ...): when the file's first trailer int is
   non-zero, every sprite layer takes the palette `trailer2 * animation + bucket` (the bucket is the cell's priority), and a
   palette outside the file's range draws nothing; otherwise -1 (the pattern's own). Eight shipped files have the trailer: `Character/ITEM/00000000..00000006`
   (1, 2) and `OPTION/11000031` (1, 1). For ITEM 0..6 the computed palette is always in range (checked on all 271 sprite cells) and
   differs from the pattern's default in 264 of them (the item looks: steel, gold, colours), so ground items were drawn in the wrong
   colours; OPTION 11000031 computes palette 0, the default. Shadows (palette -1) are unaffected. OpenSF: `sf_draw_caf_frame_fx`.
   *Settled 2026-12-10:* the states `0x45d620` / `0x45d710` / `0x45d850` are **not** the dropped item: their class (vtable
   `0x476dc0`, node type 1, id 10000000) is the **people** class (the NPCs, `12000000 + id`, created by the Mct loader `0x427b50` with type selector `10000000`; corrected 2026-12-11, they were once called the stateful scenery: the Mct scenery objects are the class-0 effect object `0x45dca0`). They pass animation 0, 2, n + 3; see "The people's state machine".
   The dropped item is node type 3 (id 30000000, `0x429600` allocates 0xe4 bytes; created by `0x427970` with the item
   pointer at `+0xcc`), vtable `0x476d70`, whose tick `0x458930` (missing from the decompiler export, read from the
   disassembly) is the section "The dropped item" below.
   **Frame wrap** (confirmed, `SetObject` `0x10001e50`, `SetPacket` `0x10002260`): when the animation's status bit 0 is set and the
   facing's frame count is not 0 the frame drawn is `frame % count`; otherwise it is used as it is (a frame past a layer's cells
   draws that layer as nothing, no clamp). OpenSF: `sf_caf_wrap_frame`, applied by every `sf_draw_caf_*` call and by the culling.
   Of the 2319 non-empty facings of the shipped `.Caf`, 1137 loop. The game-side callers (`play_game.c:1218-1225`, `play_ui.c:3458-3505`,
   `sfplay.c:3433`) still wrap or clamp by the chart length themselves (their rules are the AI's / the walker's, left as they are); the draw-side wrap is idempotent with them.
**Which actors are queued** (confirmed, `RKC_RPGSCRN` `CheckClip` `0x100055e0` / `SetObject` `0x10001e50`): by the sprite's
   **build rect**, not the anchor: each layer of the current frame is queued only if its cell's pattern rect, placed at the
   pixel position and lifted by the height (the shadow's rect is not lifted), overlaps the view (the view rect is scroll .. scroll + size - 1; `CheckClip` lets its edge pixel in, but `SetDisplayObject` / `SetShadowObject` (`0x10005a00`, `0x10005b60`) test `left + px < rect.right` and `top - lift + py < rect.bottom` strictly, and every queued object, the map's and the actors', goes through them: a pattern whose left (top) edge is the last column (row) of the view is dropped; fixed 2026-12-11); the actor is queued if any layer is, and its shadow if the shadow rect is. OpenSF: `actor_in_view`
   (it was "anchor within 200 px of the view", which dropped big sprites early and kept small ones that were far off).
3. Per-channel RGB tinting (`s = tint[c]`, `d = s - 1000`):
   `c + c * d / 1000` for `d <= 0`, `c + (255 - c) * d / 1000` for `d > 0`.
   The result is kept as a byte: a strength past 2000 wraps round instead of stopping at 255 (confirmed, `RKC_UPDIB`
   `Render` `0x10003550`: a Wisp, blue 2000, plus the cursor's highlight of 300 is orange).

## Audio banks, `.Voc` (confirmed)

Signature `VoiceData  V003\0` (16 bytes). Used for BGM (`System/Game/Music/BGM00..06.Voc`,
`System/Title/Music/BGM00.Voc`; the game also asks for `BGM07..10`, which do not ship) and SFX (`System/Game/Voice/Voice00.Voc`,
160 clips). All 9 shipped files parse to the last byte.

```
char[16] "VoiceData  V003\0"
i32 count
i32 extra               copies: each clip is loaded extra + 1 times (0 in BGM files, 4 in Voice00.Voc)
clip[count]:
    i32 flags           0 in all shipped files; bit 0 set = an alias (only the name follows,
                        and the clip shares the sound of the other clip with that name)
    char[512] name      NUL-terminated clip name
    u16 wFormatTag      1 (PCM)
    u16 nChannels       1 (mono) or 2 (stereo)
    u32 nSamplesPerSec  5000..22050 Hz
    u32 nAvgBytesPerSec
    u16 nBlockAlign
    u16 wBitsPerSample  8 (unsigned) or 16 (signed little-endian)
    u16 cbSize          0
    u32 size            PCM payload size in bytes
    u8[size] pcm        raw uncompressed PCM samples
```

### How the original plays them (`RKC_DSOUND.dll`, confirmed)

The library loads a bank into one slot (the game uses slot 0 for
`Voice00.Voc`, slot 500 for the music) and makes `extra + 1` DirectSound
buffers of every clip (the extra ones are duplicates of the first). A bank
whose signature is the older `VoiceData V001` has no `extra` word and one copy.
Buffers are created with volume and pan control only.

`Play(slot, clip, loop, pan, volume)` looks at the copies of `clip` in order
and starts the first one that is not playing, rewound to the start; when
every copy is playing the call does nothing and returns -1 (the code
compares play cursors to pick a copy to steal, but its starting value makes
that comparison never succeed, so nothing is ever cut off). So at most five
copies of one `Voice00.Voc` clip sound at once, and different clips do not
limit each other.

ShadowFlare.exe passes pan 0 and the effect volume (option 14, in 1/100 dB)
on every sound-effect call, and the music volume (option 15) with loop = 1 for
the music. There is no distance attenuation and no stereo pan anywhere.
Sounds tied to the world go through one helper `(clip, position, scenario,
global)`: it plays only when the scenario is the one the local player is in
(or -1) and, unless `global` is set or no position is given, when the
straight-line distance from the player to the position, truncated to an
integer, is at most 3000 units. The player's own sounds pass the player's
position, so they always play; enemies, effects, missiles and the town
portal pass their own (portal: 0x4f when it opens, 0x33 at each flare).

OpenSF plays every effect at the effect volume, as the original. Its own
per-sound mix (a gain of 0.5 to 1.0 per call) is an optional improvement the
player turns on in the ESC menu ("Per-sound Volume" on the "OpenSF Options" page, off by default;
`opensf-video.cfg` second line, 12th number).

The music table lists `System/Game/Music/BGM00.Voc` .. `BGM10.Voc`, indexed
by the `.Mct` `bgm_id` without a range check; the shipped game has only
00..06. Every scenario load sets the music's play counter back to zero and
the next frame calls `Play` again, which rewinds it, so the track restarts
from the beginning even when it does not change (the file is reread only
when the index changes). A missing file leaves the slot empty (the original
then has nothing to play; OpenSF stays silent).

## Scenario map control, `Scenario.Mct` (confirmed)

Signature `MCED DATA v0000\x1a` (16 bytes). Lives in `Scenario/<id>/Scenario.Mct`
and names the map, area title, BGM track, placed triggers/objects, NPCs,
enemies, and player spawn points for one scenario. All 36 shipped `Scenario.Mct`
files parse to the last byte.

```
char[16]  "MCED DATA v0000\x1a"
char[260] aid_path             parameter .aid path
char[260] map_path             e.g. "Map\f00_02.map"
i32       parent_id            the town this map belongs to (Transport, respawn)
i32       revive_entry         stored at map slot +0x64 and never read back (confirmed: unread, `0x427b50`; 0 in all 36; nothing in the game gives it a meaning,
                                   so none is claimed); OpenSF gives it no behaviour
i32       bgm_id               BGM track index (BGM00..10; the game ships 00..06)
char[256] area_name            display name, e.g. "Near the Remote Town"

3 × id_list:                   used object, people/partner, and enemy model IDs
    i32 count
    i32 ids[count]

i32 nobjs                      placed objects / portal trigger zones
obj[nobjs]:
    i32 id, model_id, name_len
    char[name_len] name
    [name_len > 0] u8 rgba[4]  name colour B, G, R (confirmed 2026-12-14, see round 11; `0x40ee70`: the hover name is drawn in it over a black shadow;
                               the 4th byte is unused). Shipped: e0e0e0 for most, 80e080, e08080, 80c0e0 and 9 more. OpenSF: sf_mct_*.rgba
    i32 label_y, x, y, rect[4]
    i32 dir                    8 = none, in every object shipped
    i32 nflags                 3
    i32 flags[nflags]          SHOW, MEAN, EXST: initial state flags (see Scenario.Scs)
    i32 has_layers             0 everywhere (1: per-layer mask and tint lists follow)
    i32 light                  sprite of Dark.njp punched into the darkness overlay, -1 = none
    i32 use_pattern            1: static pattern `pattern_id`; else animation `anim_id`
    i32 pattern_id, anim_id
    i32 floor                  1 = floor layer: queued before every other object and character
    i32 height
    i32 partner_use            the engine's +0xe8: 1 = the companion may operate it (a lever): TAB + click
                               sends it there, see "Destructible scenery and levers"
    i32 linked_enemy           the engine's +0xec: clicking or striking it means enemy 14000000 + this,
                               -1 = none (the scenery stands in for an invisible "Enemy Hole")
    i32 status_bits            screen-object status, ORed with 8 at the draw tick (confirmed, `0x45ddd0`); 16 = added to the
                               screen (12 shipped objects, the glow sprites; OpenSF draws them additive, any animated layer too),
                               0x2000 = does not fade when it occludes the player
    i32 opacity                initial SETCHARTRANS value, 0..1000: 0 draws nothing, 1..999 is drawn at that opacity
                               (OpenSF: the sprite's alpha, or the level of an additive one), 1000 opaque
    i32 pass_shots             the engine's +0xf8: 1 = missiles (`0x45e1e0`) and the mode-1 area and sweep tests
                               (`0x4145b0`, `0x414990`) go through it although it is solid for walkers
                               (24 objects, chapter 4 only); 0 everywhere else
    i32 strength[3]            R, G, B per mille (+0x10c, +0x110, +0x114), 1000 = as painted; other values only in
                               03000404, 04000006, 04060003, 04060005 and 04900002

i32 nnpcs                      NPCs / partners
npc[nnpcs]:  char_header + tail, 12 x i32 (confirmed structure, `0x427b50`; t1..t3, t9 and `1 - t10` land in the object's `+0xc4`, `+0xc8`, `+0xcc`, `+0xd4`, `+0xd0` (`0x45d120` copies the ten block words; t1 = the pace of the walk, t2 = its tick limit, t3 = the idle ticks, `1 - t10` = wanders, t9 only for C_SETANGLETO, see "The people's state machine": the wander, confirmed 2026-12-11):
    t0   class, read first (1 for NPCs)
    t1   8..12 (mostly 10): the walking pace, units a tick   t2   20..60 (mostly 30): the walk's tick limit   t3   0, 20..240 (mostly 30): idle ticks between walks
    t4   0: the box t5..t8 is relative to (x, y); else absolute
    t5..t8   the judgement box handed to the object's init, e.g. -124, -156, 125, 154 (OpenSF: npc_t.box, kept, not used; for a wanderer it is the walk area, see "The people's state machine")
    t9, t10  two 0/1 flags (the object receives t9 and 1 - t10); t10 = 0 -> the NPC wanders inside the box t5..t8 (eight shipped NPCs)
    t11  -65 in all 25 shipped NPCs: the talk balloon's y offset, the character's +0xe8, added to the screen y
         when TALK's operand is -1 (confirmed: TALKPARTNERSTATUS passes the same -65). OpenSF: sf_mct_npc_tail_get

i32 nenemies                   enemies
enemy[nenemies]: char_header + u8[320]

i32 nitems                     items lying on the ground from the start (class 30000000, object number 18000000 + id); 0 in chapter 1, 84 in twelve maps of chapters 2 to 4
item[nitems]:  char_header (char_id 0) + 5 x i32 (confirmed, `0x4292d0..0x4293da`):
    t0       read and dropped (-1 or 0)
    t1, t2   Item.Ibn category and number: the item factory `0x462d30` makes a new one (weapons, armor and accessories roll as any drop)
    t3, t4   min and max gold, only for category 4 number 0: rand() % (max - min + 1) + min (`0x429390`); 0, 0 in all shipped records
             A network client (`0x482db0` == 2) makes none of them: they come with the host's snapshot.
i32 nspawns
spawn[nspawns]:
    i32 id, x, y, dir          player entry/spawn points: id = entry * 4 + player
i32 tail[3]                    all three are stored by the loader (map slot +0x2c, +0x70, +0x68). tail[1] IS read back (`0x466460`, confirmed): 0 refuses the Transport spell (casts at `0x4423ac`/`0x4427fd`; OpenSF `game_can_cast_ex`); [0] and [2] are unread (confirmed: unread,
                               `0x426200` copies [0] and [2] to globals nothing reads). [0]: 0 for the 17 outdoor maps and towns, 1 for the
                               19 dungeons and towers (unread: any meaning is the editor's); [1]: 0 for the two towns and 99000000, 1 elsewhere (read: Transport refusal);
                               [2]: 2000 outdoors and in towns, 1000 in dungeons (unread: the darkness level in the game, `+0xa9f8`, is not fed from it). OpenSF keeps them; only [1] has behaviour (Transport)
```

where `char_header` is:

```
i32 id, char_id, name_len
char[name_len] name
[name_len > 0] u8 rgba[4]   name colour B, G, R, as above (confirmed)
i32 label_y                   stored at object +0x34; NPC 32..90, enemy 60..120, scenery 0. Not the NPC balloon's offset (that is tail t11).
                               Confirmed (`0x40ee70`): the hover name tag of a named character is drawn with its text top at
                               the character's screen y minus this (the tag code subtracts object `+0x34` from the y it
                               takes from the object's position). TALK with y operand -1 reads object `+0xe8`
                               instead (`0x430f80` op 2): the NPC's t11, but for an enemy a stat-block word and for the
                               player the experience, and no shipped script talks as anything but an NPC (all 211
                               TALKs are in `[CHECK]`/`[TALKEND]` of NPC ids 12000000+)
i32 x, y, rect[4], dir
i32 nflags, flags[3]             nflags = 3, then SHOW, MEAN, EXST: the same three initial flags as a scenery object's (confirmed, `0x427b50`; the 24
                               model-less trigger enemies have SHOW 0 and EXST 0, MEAN is 1 in all). Replaces the old `unk[4]`
i32 has_layers
[has_layers != 0] i32 nlayers, 10 bytes per layer (i32 mask + 3×i16 tint)
```

`char_id >= 1000000` indexes `Character/PARTNER/<char_id - 1000000>/`; smaller
IDs index `Character/PEOPLE/<char_id>/` (for NPCs) or `Character/ENEMY/<char_id>/`.

## Item database, `Item.Ibn` (confirmed container/records; tail offsets partially mapped)

Signature `SFItemDataV0000\x1a` (16 bytes) at `System/Game/Parameter/Item.Ibn`.
Parses the shipped file (2,860 items across 5 categories; 2,271,332 decoded bytes)
to the exact last byte with checksum validation.

```
char[16] "SFItemDataV0000\x1a"
i32      checksum          sum of decoded bytes interpreted as signed int8_t
u32      compressed        0 = u32 size + raw payload; non-zero = RCLIB-L
                           (each packed byte after the 16-byte RCLIB-L header
                            is passed through a fixed 256-byte S-box first)
```

Decoded stream (`uncomp_size` bytes):

```
5 × section (0=Weapon, 1=Armor/Shield, 2=Accessory, 3=Consumable, 4=Misc):
    u32 count
    item[count]:
        u32 name_len, u8[name_len] inv_name             (bitwise ~b, NUL-terminated)
        u32 base_len, u8[base_len] inv_base_name        (bitwise ~b, NUL-terminated)
        i32 common[25]
            [0]=subtype  [1]=id  [2]=rarity  [4]=drop_weight  [5]=price
            [7..8]=inv_w,h  [9]=weight  [10..11]=icon_file,pat (Item%04d.njp)
            [12..13]=ground_file,pat  [14]=icon palette  [15..17]=tint[3]
            [14] (confirmed, `item_icon_draw` `0x465cb0`): the palette the inventory icon is drawn with, -1 = the pattern's own; -1 in
            4,399 records, 93 only for weapon 80000098. OpenSF: sf_item.icon_palette, used by the inventory, shop and belt icon draws
        tail bytes (category-dependent fixed size):
            sec 0 (Weapon):     704 bytes (i32[0]=durability, [1]=attack, [11]=level,
                                           [12]=req_level, [17]=equip_layer, [18..20]=equip_tint)
            sec 1 (Armor):      664 bytes (i32[0]=durability, [3]=defense, [11]=level,
                                           [12]=req_level, [13]=equip_layer, [14..16]=equip_tint)
            sec 2 (Accessory):  572 bytes (i32[0]=level, [1]=req_level)
            sec 3 (Consumable):  40 bytes (i32[0]=level, [1]=effect_type, [2]=effect_value)
            sec 4 (Misc):         0 bytes
```

`common[25]` is now fully mapped (confirmed, loader `0x462f80`, object dwords in brackets): [0] subtype `+0x10`, [1] id `+0x14`, [2] rarity
`+0x18`, [3] class mask `+0x88` (ANDed with the shop's and the drop pickers' request mask; 1 almost everywhere, 2 for a few; the consumables and
weapon 80000098 hold `0xCDCDCDCD` in [18..21], uninitialised fill in the file), [4] drop weight `+0x78`, [5] price `+0x40`, [6] fixed-price flag `+0x44`,
[7..8] inventory size `+0x20/+0x24`, [9] weight `+0x28`, [10..11] icon `+0x2c/+0x30`, [12..13] ground sprite `+0x34/+0x38`, [14] icon palette `+0x3c`,
[15..17] tint `+0x50..+0x58`, [18] second equipment layer (-1 none; weapons only) and [19..21] its tint `+0x68..+0x74`, [22] special list `+0x7c`
(-1 ordinary, 0..3), [23..24] its fixed cell `+0x80/+0x84`.

Tail words beyond the weapon's (confirmed against `0x44ea60` and the tooltip `0x40aed0`): armour 0 durability, 1..10 the base block in the weapon's
order (attack, hit, defense, evasion, the magical four, attack speed, walk speed: weapons and armour go through the same accessor, which adds words
0..7 to the eight combat stats and 8, 9 to the two speeds), 11 level, 12 required level, 13 equipment layer, 14..16 tint, 17..24 the eight fixed
elemental values (-3..5), 25.. the 39 attribute triples, then the 8 elemental triples (25 + 117 + 24 = 166 words). Accessory: 0 level, 1 required level,
2..118 the 39 attribute triples, 119..142 the 8 elemental triples (no fixed elementals, no durability). The base-block order of armour is inferred from
the shared loader branch and the adder, not from a side-by-side check.

The 39 attributes (triple `k` = save option `k`; confirmed by the tooltip routine `0x40aed0` and `SF_OPT_*`): 0 attack, 1 defense, 2 hit, 3 evasion,
4 magical attack, 5 magical defense, 6 magical hit, 7 magical evasion, 8 attack speed, 9 walk speed, 10 max HP, 11 max MP, 12 strength, 13 spell
level, 14 stiffness chance, 15 stiffness time, 16 weapon: "High damage attack" when 0 / armour and accessory: "Avoidance of counter attacks" when
non-zero, 17 HP recovery (tenths of a percent), 18 MP recovery, 19 spell cost (taken off), 20 reflection chance, 21 reflection rate, 22 HP-medicine
effect %, 23 MP-medicine effect %, 24 absorption chance, 25 absorption rate, 26 gold amount %, 27 mine power, 28 mine count, 29 cast speed, 30
companion HP, 31..38 companion attack, hit, defense, evasion, magical attack, magical hit, magical defense, magical evasion. The 8 elements, in the
order of the status screen's rows: Fire, Water, Earth, Thunder, Holy, Dark, Gel, Metal.

**The whole weapon tail (confirmed against the loader, 0x462f80's weapon
branch, and the accessors that read the item object back).** The loader
spreads the 176 words over the item object; its accessors give the meaning:

| tail i32 | Meaning |
|---|---|
| 0 | durability |
| 1–10 | base block: attack, hit, defense, evasion, the magical four, attack speed, walk speed |
| 11, 12 | level, required level |
| 13 | **hit effect**: effect id (20000+) put on a body the weapon hits, -1 = none. It is the attack's word 0x4a for melee blows and bolts alike, and plays on blows that land (a miss never reaches the body). Shipped values: 20005, 21013, 22000 (OPTION 12000000) |
| 14–16 | slash trail tint |
| 17, 18–20 | layer on the player's animation, its tint |
| 21 | **bolt kind** 0..3, -1 = not a bowgun: picks the bolt object/layers (`0` → `00000001` sling stone on chart 8; `1..3` → `00000000` on facing chart with layers `0+1`, `0+1+2` flame, `0+1+3` ice) and its hit sparks (kind 0: 21000 + rand % 4, the melee ones; 1–3: 21007 + rand % 3) |
| 22 | **bolt pattern** 0..8 (below) |
| 23 | **bolt speed**: 60..120 on bowguns, 100 elsewhere; handed to every bolt as speed in world units per 33 ms tick (`+0x48` / `0x42a300`, whereas `350` is the draw height) |
| 24 | **homing turn rate**: handed as `(double)tail[24]` deg/tick (`+0x0c` / `0x42a300`); 0 everywhere in shipped `Item.Ibn` |
| 25 | **pierce**: 1 = handed to every bolt (object word 0xe9); the bolt strikes each body once and flies on |
| 26 | two-handed |
| 27–34 | the 8 fixed elemental values |
| 35–151, 152–175 | the 39 attribute and 8 elemental `{min, max, chance}` triples |

Patterns (0x437fe0): 0 one bolt; 1 two bolts side by side (offset ±8° at radius 200); 3, 5, 7 a fan of
that many (spawned 200 units ahead along each ray); 2, 4, 6, 8 the same as 0, 3, 5, 7 with the homing flag set and
the target handed over. No shipped weapon uses an even pattern above 0. The
tooltip (0x409a60) prints "Orbit Efficiency" between Durability and Weight
when tail[21] >= 0 and there is a pattern name or pierce: names indexed by
the pattern are 2WAY, 2WAY+homing, 3WAY, 3WAY+homing, 5WAY, 5WAY+homing,
7WAY, 7WAY+homing ("homing" in Japanese), so pattern 2 is labelled "2WAY
homing" though it fires one bolt; "Pierce" is appended with no space.
**Item tooltip option lines (confirmed, `0x40aed0`, 2026-12-10):** after the 30 shared lines come the eight *Companion* lines (option triples 31..38: Attack, Hit Rate, Defense, Evasion Rate, Magical Attack, Magical Hit Rate, Magical Defense, Magical Evasion Rate, after *Companion HP* = 30), `%+d`, red when negative. Then option 16's word: a **weapon** whose word is **0** gets the label-only line `High damage attack`; **armour or an accessory** whose word is **non-zero** gets `Avoidance of counter attacks`. *Reflection Rate* (21) and *Absorption Rate* (25) are printed only when 20 / 24 are non-zero. (`ui.tt_comp_*`, `ui.tt_high_damage`, `ui.tt_no_counter` in the language file.)

One record (misc-looking weapon 80000098, subtype -1) holds values that do
not fit this layout; nothing reads it as a bowgun's.

OpenSF (`sf_item`: `hit_fx`, `bolt_kind`, `bolt_pattern`, `bolt_range`,
`bolt_arg`, `bolt_pierce`) spawns `00000001` (kind 0) or `00000000` with
per-kind layer masks (kinds 1–3) at draw height 350 and unlimited flight range
until hit or wall, uses `tail[23]` as speed (60..120), uses `tail[24]` as the
homing turn rate in deg/tick (`0` in shipped data), plays the hit sparks and
the weapon's effect on blows and bolts that land, lets piercing bolts fly
through, and shows the tooltip line (with a space before "Pierce").

**A forgotten barrel (2026-12-16).** 13 shipped maps (d01_01..06, f00_01..07) place `00f_obj00.njp` pattern 11 at world 999507,13032,
about 130000 pixels past their ground. `sf_map_load` skips objects more than 20000 pixels outside the ground (`drop_strays`); only these 13 are.

## Parameter tables, `Table.Tbd` (confirmed)

Signature `TABLE DATA V000\x1a` (16 bytes) at `System/Game/Parameter/Table.Tbd`.
Tables 50..53 (13 x 100, all zeros) are unused: no `GetFromTableNo` call can reach them (confirmed). Tables 100..103 are the spell-point weights per
class, 104..107 the spell unlock thresholds per list (99999 = never), 901..907 the growth tables per class and sex (all confirmed, `0x412fb0`, `0x44cac0`).
Parses the shipped file (138 tables; 460,385 decoded bytes) to the exact last byte.

```
char[16] "TABLE DATA V000\x1a"
u32      compressed        0 = u32 size + raw payload; non-zero = RCLIB-L (no S-box)
```

Decoded stream:

```
u32 ntables
table[ntables]:
    i32 table_no, rows, cols
    i32 values[rows * cols]            row-major numeric cells
    string[rows * cols]:
        u32 slen
        [slen > 0] u8[slen] inv_str    bitwise ~b, NUL-terminated
```

## Scenario scripts, `Scenario.Scs` (container and core commands confirmed)

Signature `ScenaScriptV000\0` (16 bytes) at `Scenario/<id>/Scenario.Scs`.
The game's reader (confirmed, `ReadBinary` `0x10005590`) compares only the first 12
bytes (`ScenaScriptV`, so any version number passes), checks no count or index, and a
short read keeps what it had read. OpenSF's reader does the same (`sf_scs.truncated`); it
only refuses what would read past the end of the file. The runner's caps (64 nested
sentences, 200000 commands a run) are safety nets the original lacks: the worst case over
the 36 shipped scripts is 243 commands and 7 nested sentences, with no recursion
(`--test-script` proves it).
Uncompressed little-endian. All 36 shipped files parse to the exact last byte.
It is the compiled form of a text script; `RKC_RPG_SCRIPT.dll` still contains
the compiler, which is where every name below comes from.

```
char[16] "ScenaScriptV000\0"
u32 n_temp_flags,  (i32 id, i32 init_val)[n_temp_flags]     TEMPn
u32 n_net_flags,   (i32 id, i32 init_val)[n_net_flags]      NETn
u32 n_strings
string[n_strings]:
    i32 id
    u32 slen
    u8[slen] inv_text              bitwise ~b, CP932, NUL-terminated
u32 n_status
status[n_status]:
    i32 param, type, target, sentence
u32 n_sentences
sentence[n_sentences]:
    u32 n_cmds
    cmd[n_cmds]:
        i32 opcode, u32 n_ops
        (i32 type, i32 value)[n_ops]
```

A **status** is a trigger block: it names what starts a script and the
sentence that runs. `sfinfo -v` prints every block as source.

| `type` | Source header | Runs when |
|---|---|---|
| 0 | `[CHECK c]` (`param` 1: `[CHECKNET c]`) | the player interacts with character `c` |
| 1 | `[TALKEND c]` | a `TALK` opened for `c` is dismissed |
| 2 | `[RECVNETFLAG f]` | a net flag arrives (multiplayer) |
| 3 | `[ONJUDGE c]` | every tick in which the player's 160 x 160 box (-80, -80, 79, 79) overlaps `c`'s rect (confirmed, `0x4305d0`, `0x414350`: closed intervals, no entry latch) |
| 4 | `[ENEMYDEAD c]` | enemy `c` dies |
| 5 | `[EXECFUNCTION]` | every tick, all such blocks in file order, before the `[ONJUDGE]` ones |
| 6 | `[ROUTIN n]` | called by `ROUTIN n` |
| 7 | `[ENTRYSCENARIO]` | the scenario loads |
| 8 | `[ENDCARDGAME]` | the card game ends |

Block selection (confirmed, `STATUSBLOCK::Get(type, character)` `0x10006940`;
exe `0x4308c0`, `0x430940`, `0x4309a0`, `0x4309f0`): for types 0, 1, 2, 4 and
6 only the **first** block in file order with that type and character runs;
a later block with the same header is dead code (`Scenario/01020001` has
`[CHECKNET 10040001]` twice; only the first, which opens chest `10040000`,
runs). Types 3, 5, 7 and 8 run every block in file order. `--test-script`
checks the `01020001` case.

Character numbers: `0` the player, `10000000 + id` objects, `12000000 + id`
NPCs, `14000000 + id` enemies, `16000000 + player number` that player's companion (ids from `Scenario.Mct`).

Operand types (reading one that finds nothing gives **-1**, not 0: a TEMP or NET id never
declared, `ELIVn` of an enemy the map lacks, `CPOSXc`/`CPOSYc` of a missing character, an unknown
type; confirmed, `0x4346b0` ends in `or eax, -1`. `--test-script` finds 10 NET and 124 CPOS reads
in the 36 shipped scripts that hit it, e.g. `CPOSX10058000` in `01050000`, where the map has
objects `5800..5807`):

| `type` | Source | Value |
|---|---|---|
| 0 | — | comparison operator or sentence index (internal) |
| 1 | number or character | the number |
| 2 | `MSGn` | string id |
| 3 | `ELIVn` | 1 while enemy `14000000 + n` is alive, 0 once dead |
| 4 | `TEMPn` | scenario-local variable, reset on load |
| 5 | `NETn` | networked variable; `SHOWc`, `EXSTc`, `MEANc` are `NET(c + 1, 2, 3 x 100000000)` |
| 6, 7 | `CPOSXc`, `CPOSYc` | world position of character `c` |
| 8 | `PLAYMODE` | 0 single player |
| 9 | `CCHECKc` | 1 while the left mouse button is held on object `c` within the player's reach (159), else 0 (confirmed, `0x4346b0` case 9; see "Hold-to-use levers") |
| 10 | `WARPn` | persistent, the save's second variable array |
| 11 | `SAVEn` | persistent, the save's third variable array |
| 12 | `QUESTn` | persistent, the save's first variable array; 0 new, 1 taken, 2 done |
| 13 | `EXSTRGn` | persistent, the save's ten storage values |

Commands. Semantics marked ✔ were read in the engine's executor and are what
`src/core/scr.c` implements; the rest are known by name and operand count only.

| Op | Name and operands | |
|---|---|---|
| 0 | `IF a op b` + body sentence in `ops[3]` (`op`: 0 `=`, 1 `!`, 2 `>`, 3 `<`) | ✔ structured, no else |
| 1 | `SETFLAG dst src` | ✔ |
| 2 | `TALK msg result window cancel speaker y` (`TALKPARTNER`: window 1) | ✔ see below |
| 3 | `TALKPARTNERSTATUS a b` | |
| 4–9 | `IDENTIFY`, `TRADE a`, `INITTRADE a b`, `HEALLIFE`, `HEALMENTAL`, `REPAIR a` | |
| 10 | `CREATEITEM cat id x y lo hi` | ✔ drops an item; category 4 id 0 is gold, amount `lo + rand() % (hi - lo + 1)` (the C runtime `rand`) split into piles of at most 10000: pile k at angle `k * 0.3141592` and radius 200 from (x, y), y up on screen, the first too (confirmed, `0x430f80` op 10) |
| 11–15 | `ADD`, `SUB`, `MUL`, `DIV`, `REM dst src` | ✔ `dst = dst op src` |
| 16 | `PLAYSOUND a b x y` | |
| 17 | `CHANGESCENARIO scenario spawn` | ✔ |
| 18–21 | `C_STOP c`, `C_MOVABLE c`, `C_ACTIONREQ ...`, `C_SETANGLETO c target` | |
| 22, 23 | `SETACTIVE c`, `SETINACTIVE c` | ✔ set `SHOWc`, `EXSTc`, `MEANc` to 1 / 0 |
| 24–27 | `CREATEITEMTABLE`, `RESSURECT`, `MESSAGEBOXVALUE`, `MESSAGEBOX` | |
| 28, 29 | `ROUTIN n`, `ROUTINNET n` | ✔ `ROUTIN` calls `[ROUTIN n]` |
| 30 | `CREATEOPTIONANGLE` | |
| 31, 32 | `CHECKENEMYLIVE first last dst`, `CHECKENEMYDEAD first last dst` | ✔ the first enemy in the range that is alive / dead, or -1 |
| 33 | `GETNEARPLAYERPOS` | |
| 34 | `CALCMYPLAYERDIST c dst` | ✔ the gap between the player's box and `c`'s own (`0x4143c0`, any kind of character, where it stands now); -1 if `c` does not exist or the player is on another map |
| 35–38 | `CALCANGLE`, `CREATEEFFECT`, `WARPGATE`, `DELETEWARPGATE` | |
| 39 | `GETRANDAM lo hi dst` | ✔ `lo + rand() % (hi - lo + 1)` on the C runtime's `rand` stream (confirmed, `0x430f80` case 0x27; OpenSF draws from `sf_crt`, the one stream below); a span of 0 would divide by zero, OpenSF gives `lo`; a negative span takes the modulus of its magnitude |
| 40–45 | `CREATEEFFECTCHAR`, `STORAGE`\*, `GETPLAYERLIFE`, `GETPLAYERMENTAL`, `GETPARTNERKIND`, `CHANGEPARTNER` | |
| 46 | `SETCHARTRANS c opacity` | confirmed (`0x430f80` case 0x2e): scenery only (anything else is ignored); the value is stored unclamped in the object's `+0xf4`; the draw (`0x45dca0` region) skips the object when it is 0 and passes it as the opacity. The 50-per-tick ramp between 0 and 1000 is the shipped script's own (`01000000`: `ADD`/`SUB TEMP 50`); no shipped script leaves 0..1000 |
| 47–49 | `GETCHARTRANS`\*, `DRAWQUESTNAME`, `SETCOMPASSES` | |
| 50 | `GETENTRYPOINT dst` | ✔ spawn id the scenario was entered at |
| 51 | `SETMSGDEFINE a0 .. a19` | ✔ arguments for the next messages' `%d` |
| 52 | `GETREPAIRPRICE slot dst` | |
| 53, 54 | `GETTOTALGOLD dst`, `PAYGOLD n` | ✔ |
| 55, 56 | `CHECKUNOPINIONITEM`, `ABSOLUTEOBJECTFLAG` | |
| 57 | `GETPLAYERSEX dst` | ✔ save header value 0 |
| 58, 59 | `CHECKITEMEXIST cat id dst`, `DELETEITEM cat id` | ✔ |
| 60 | `SETUNLOCKSW a` | |
| 61 | `GETPLAYERLEVEL dst` | ✔ |
| 62 | `SETQUESTFLAG quest value net` | ✔ a quest is set to 2 only once and only from 1 |
| 63–65 | `GETPARTNERLIFE`, `STARTVISUAL`, `SETTINGRAIN` | |
| 66 | `GETMYPLAYERNO dst` | ✔ |
| 67–75 | `MEMORIZEMAGIC`, `GETEXPERIENCE`, `CHECKMEMORIZEDMAGIC`, `ENABLECLASSCHANGE`, `GETCLASS`, `CHANGECOLOR`, `STARTCARDGAME`, `GETCARDGAMERESULT`, `SETITEMDIRECT` | |

\* 41 and 47 are the two opcodes whose name comparison the decompiler lost;
`STORAGE` and `GETCHARTRANS` are the two names left over. Confirmed from the
executor (`0x430f80`): case 0x29 (41) is the window toggle (operand 0 selects the
item window or the storage window), case 0x2f (47) reads a scenery object's
`+0xf4` into its second operand, the counterpart of case 0x2e.

How a conversation runs (confirmed by executing the scripts):

1. `[CHECK c]` picks a message from the quest state and calls `TALK`.
2. `TALK` only opens the box; the script goes on. When the player dismisses
   it, `[TALKEND c]` runs, usually a state machine on a `TEMP` flag that
   issues the next `TALK` or ends with `C_MOVABLE c`.
3. A message with `~item~` spans is a menu. The chosen item's index (from 0)
   is stored in `TALK`'s `result` operand before `[TALKEND c]` runs. `cancel`
   is the value stored in `result` when the player backs out of the menu
   (right click or the cancel key: `0x457fa0` and `0x458080` store it and close the
   box); -1 means backing out does nothing. Every menu shipped passes the index of
   its last item. A box with no menu items always closes with -1 on a right click.
4. Message text goes through `printf` with the `SETMSGDEFINE` arguments
   (`%d` and `%9d` are the only directives used).

Character state flags (confirmed in the engine's scenario loader). When a
scenario loads, the engine appends three net flags per placed character to
the list the script declares: `SHOWc = NET(c + 100000000)`,
`EXSTc = NET(c + 200000000)` and `MEANc = NET(c + 300000000)`. For objects
their initial values are `rest[2]`, `rest[4]` and `rest[3]` of the
`Scenario.Mct` record. `SETACTIVE` / `SETINACTIVE` write all three, and
scripts also write them directly (`SETFLAG NET110030000 0`). A chest is two
objects on the same spot, closed (1,1,1) and open (0,0,0), and its
`[CHECKNET]` block swaps them. `SHOW` decides whether the object is drawn
and `MEAN` whether the mouse can pick it; `EXST` becomes the status word of its judgement
object (confirmed, `0x459f60` / `0x45d420`: `SetStatus(EXST != 0)`), and the characters' movement sweep (`0x414990`) only stops at objects whose status has bit 0 set; solid scenery is 1,0,1.
NPC and enemy records carry the same three initial values in their header:
after `dir`, `i32 nflags` (3 in every file) and `SHOW, MEAN, EXST`, the
layout of the object records. Shipped values: 1,1,1 for every enemy and
person except the four kennel companions of Remote Town (0,0,0: its entry
script shows the ones the player keeps there with `SETACTIVE`) and 24
model-less trigger enemies (char −1) in the dungeons (0,1,0). OpenSF draws an
NPC only while its SHOW is set and lets it be picked or talked to only while
MEAN is.
`ABSOLUTEOBJECTFLAG c show mean exst` replaces all three with a local,
non-networked override. The engine also keeps one alive flag per enemy, read
by `ELIVn` and `CHECKENEMYLIVE` / `CHECKENEMYDEAD`.

Labels: `MESSAGEBOX c x y msg r g b opacity` and `MESSAGEBOXVALUE c x y
value r g b` are issued again on every tick the text should stay up; `x`, `y`
offset it from the character's screen position in pixels and `opacity` runs
0..1000 (confirmed, `0x430f80` ops 26 and 27). Only the scenario the local
player is in draws them; a character below 4 is that player. `MESSAGEBOX` uses the
message text as stored (no `SETMSGDEFINE` substitution; OpenSF still looks up
its translation), 6 px a character and 12 px a line; its width is that of the
widest `\n`-ended line and its height the count of `\n`-ended lines (a last line
without `\n` counts for neither; every shipped message ends in `\n`). The label's
bottom is at the anchor, centred on its width; a black box with 3 px of padding
is drawn behind at `opacity / 2`, then the text in black at `(+1, +1)` and in
`(r, g, b)` at `(0, 0)`, both at `opacity`. `MESSAGEBOXVALUE` prints the number
with `%d`, centred on `6 * digits` pixels (`>> 1`), at `y - 12` in colour with a
black copy at `(+1, +1)` from that, opacity 1000, no box.

Hold-to-use levers (confirmed in the executor, `0x4346b0` case 9, including the picking: it walks the mouse pick list `0x48d54c` from its top, takes the first entry that passes `0x417070` (the object's `+8` has bit 0x80000000, i.e. MEAN), and only that one counts. The list is the game object's `+0xa758` (an `RKC_RPGSCRN_OBJECTDISP`), emptied and rebuilt every tick by `0x4165d0` from the screen's object list; confirmed): `CCHECKc` is 1 when the local player's mouse object has
its `+8` (button held) at 1, the topmost object of the pick list under the
cursor is `c` (it needs MEAN set) and the gap between its box and the player's
160 x 160 box (`0x4143c0`) is at most the reach `+0x3f4` = 159. The 27 uses in
11 scenarios (`00000004`, `00010000`, `00010001`, `00010003`, `01020000`,
`01020001`, `01030000`, `01030001`, `01040000`, `01040001`, `01050000`) are all
the same mechanism on the lever objects `10041000..10041003`: an
`[EXECFUNCTION]` copies the value into a TEMP, and while it is 1 counts a TEMP
down from 90 (`MESSAGEBOXVALUE` shows the seconds-like counter above the
lever, `SETUNLOCKSW 1` draws the lock-picking pose, a clip plays every 30
ticks); at 0 it plays a clip and `ROUTIN 41000..41003` toggles the lever's
state flag, which swaps the two scenery objects `42000 + n` / `43000 + n`
(a gate or bars). Letting go resets the counter. OpenSF reads the pointer
each frame (`game_set_pointer`): the pick is the screen box of `find_hover`
(without the click-range option or the picture hit test), the lowest on screen
wins. `sfplay --crop-ops H<id>` runs the 90-tick hold headless.

Timing (confirmed in `RKC_DBFCONTROL.dll`): the logic thread runs one tick
every 33 ms (about 30.3 a second) with no catch-up. Each tick runs the
character updates, then every `[EXECFUNCTION]` block, then `[ONJUDGE]` for
the zones the player's rect overlaps. A talk box does not hold the scripts.

Talk window (confirmed): dismissing a plain message stores -1 in `result`;
in a menu a left click on an item stores its index and a right click stores
`cancel` (nothing happens when `cancel` is -1). A `TALK` issued while a box
is open is dropped.

Warp gates (confirmed; the window is the original's since 2026-12-11, 0x40c950): `WARPGATE n` (0x25) closes every
window (0x4170f0), sets the window flag 0x48ce50 and goes on (the script is not stopped; nothing happens while the trade
window 0x48ce44 or the card game 0x48ce6c is up). The list is **a left-half window, not a dialogue**: `Table.Tbd` table 40
(51 rows), row `i` shown when `WARPi` is non-zero, column 0 the name, 1 the scenario id, 2 the spawn id, **ten to a page**
(the page, +0xa934, is kept between openings). Drawing: Status.njp 13 at (0, 0); each row is pattern 22 at (52, 59 + 30 k)
(24 with the mouse over it, 23 with the left button held too, the name then 1 px down and right), the name at (79, 65 + 30 k)
in grey 0x80, 0xE0 when hovered, black shadow at (+1, +1); page arrows 11 (page > 0) and 12 (more pages) at (0, 0); the
counter `"%2d / %2d"` (page, pages; the slash a full-width Shift-JIS one) centred in 153 px from x 85 at y 370, shadow at
y 371, colour 0xE0. **Clicks** (the pass that draws reads the mouse): a row's box is x 32..288, y 63 + 30 k .. 85 + 30 k
(inclusive): clip 0x3a, `Pl+0x440 / 0x444` = column 1 / 2, `Pl+0x43c = 1` (the warp request; OpenSF `warp_pending`), every
window closed. Arrows: x 28..92 and 224..288 by y 368..386, clip 0x3a. A left click anywhere in the left half above the
bar (x < 320, y < 412: 0x448490) is the window's; a **right click** there closes it, silently (0x44acd0); in the right half
both buttons act as on the world. `DELETEWARPGATE n` (0x26, issued when the player walks away) closes it when `n` is the
number `WARPGATE` stored. `Pl+0x2dc = 0` and `Pl+0x454 = -1` of the click are not modelled (the warp itself is OpenSF's
`warp_pending`). Not kept from the old dialogue: the "(stay here)" item, the keyboard choice, the speaker line.
The gates' `[EXECFUNCTION]` blocks set `WARPi` when the player first stands in the gate; `WARP0` is forced to 1.

Other commands (confirmed in the executor): `PLAYSOUND snd global x y` plays
clip `snd` of `Voice00.Voc` when `global` is non-zero or the player is
within 3000 units of (x, y); `C_STOP`, `C_MOVABLE`, `C_ACTIONREQ` and
`C_SETANGLETO` act on NPCs only (stop for a talk, resume, play animation
chart `action - 1`, face a character); `CALCANGLE dx dy dst` gives
`atan2(-dy, dx)` in whole degrees; `GETNEARPLAYERPOS c min max dstPlayer
dstX dstY` finds the nearest living player within the distance bounds;
`CREATEEFFECT effect x y h dir a b` and `CREATEEFFECTCHAR effect c` spawn a
purely visual effect; `CREATEOPTIONANGLE` (14 operands) spawns a damaging
trap shot or flame jet; `SETCOMPASSES msg` shows the area-name banner;
`DRAWQUESTNAME q` shows row `q` of table 41 for 600 ticks; `STARTVISUAL id`
shows a full-screen still; `SETTINGRAIN r g b n` adds `n` rain drops per
tick; `SETUNLOCKSW a` draws the lock-picking animation on the player for one
tick; opcode 41 is `STORAGE a` (toggles the storage window) and opcode 47
`GETCHARTRANS c dst`; `GETPARTNERKIND`, `CHANGEPARTNER kind` and
`GETPARTNERLIFE cur max` deal with the companion, which is character
`16000000 + player number`.

OpenSF differences: NPC and enemy state flags start at 1 instead of the record's
values (effects and traps: see "Scenario effects and traps"; rain and
pictures: "Rain and full-screen pictures").
`CHANGEPARTNER` swaps the companion (each keeps its own level and
experience); `GETPARTNERLIFE` reports its current and maximum HP, or `(-1, -1)` while its HP is below 1 (a knocked-out companion; confirmed, `0x430f80` op 63); with no companion at all it writes nothing.

## Saved games, `Save/NNNN.Ssv` (container confirmed; many fields unnamed)

Signature `ShadowFlare0005\0`. Only one save was available to test against
(a level-5 character in Remote Town): it decodes with a matching checksum and
the body is consumed to its exact last byte. Other saves may exercise paths
this one does not (the three empty lists, the ten stores).

```
char[16]  "ShadowFlare0005\0"
u8[0x160] header, in the clear (what the load menu shows)
i32       body_len
u8        key           random per save
i32       checksum      sum of the plain body bytes taken as signed chars
u8[body_len] body       plain[i] = SBOX[stored[i]] ^ key
```

`SBOX` is the same 256-byte table `Item.Ibn` uses (`src/core/sbox.c`).

**When the engine writes it (confirmed, round 4, `0x426200`).** Besides the ESC menu's "Save and ..." rows, the
local player's move to **another map** (portal, Transport, warp gate, scenario door, respawn) writes the explored
mask of the map being left (`0x4181d0`) and then calls the save writer `0x44b580` for the local player, before the
new map is read: the `.Ssv` of the running character is rewritten at every map change. **The scenario it holds is
NOT the map being left but that map's `parent_id` (the Scenario.Mct int, map slot `+0x60`) and its `revive_entry`
(`+0x64`)** (confirmed by running the original, 2026-12-11: Save and Exit on Scenario 00000001 wrote 00000000:0;
`0x44b580` stores `FUN_00466430(player+0x458)` and `FUN_00427ab0(...)` at `+0x15a4` / `+0x15a8`). So a save made in
a field map resumes in its town. OpenSF writes `mct.parent_id` / `mct.revive_entry` (`game_save`). A move that stays on the same map (the "same
map" branch, which only places the player) writes nothing. OpenSF (`game_load_world` -> `game_autosave`,
play_world.c) does the same, over the session's own file only: `--save-out`, OpenSF's own `opensf*.Ssv`, or the
slot picked on the Title Screen (the same targets as F5); a save given with `--save` is never overwritten and
then nothing is written. No `.Bmp` photo is made (the original's map-change save has none; the photo is the
confirmation's). The first load of a game and the debug scenario-cycle key do not save.
Hook: `--test-flow warp|same` (a door one second into the game).

Header (0x160 bytes; the body starts with an identical copy):

```
char[24] name
i32[82]  stats
```

| `stats[]` | Meaning | Status |
|---|---|---|
| 3 | character level | confirmed (level-up screen) |
| 4, 5 | attack speed, walking speed | confirmed |
| 6, 8 | HP, MP (maximum) | confirmed |
| 7, 9 | stale copies of HP and MP (confirmed: `0x44cac0` writes them; the rebuild `0x44ea60` copies the base block into the effective one and then restores the effective block's own current HP and MP words, so these two are never read as live HP or MP) | confirmed |
| 10 | strength | confirmed |
| 11–14 | attack, defense, hit rate, evasion rate | confirmed |
| 15–18 | magical attack, defense, hit rate, evasion rate | confirmed |
| 74, 75, 76 | current profession index, its level, its experience | confirmed (status screen) |
| 0 | what `GETPLAYERSEX` returns (1 in the male test save) | confirmed |
| 1, 2 | class, and the class offered in the status window (16 novice, 6 warrior, 9 wizard, 5 hunter; `0x448740`, `0x430f80`) | confirmed |
| 19, 20 | alignment point (x, y) on the affinity compass | confirmed |
| 21–37 | 17 words copied verbatim into every melee attack record (`0x435e60`); all 0 in the shipped save, meaning of the words unknown | confirmed (flow), meaning unknown |
| 38, 39–46, 47, 48 | kills since the last level-up; kills by weapon subtype 0..7; kills by spell or staff; experience inside the current level (`0x4134a0`) | confirmed |
| 49–73 | 100 bytes, one per level: the class held at each level (0x10 = novice; `0x44cac0`) | confirmed |
| 77 | companion respawn countdown in ticks, 0 = not knocked out (`0x461a2a..0x461a67` sets 900, or 600 with special item 98000002; `0x45f6d2..0x45f6de` counts it down while the owner has HP; `0x440c6d`, `0x450565`, `0x441202` write 0) | confirmed |
| 78, 79, 80, 81 | mines carried, mine power bonus, spell level bonus, cast speed | confirmed |

Body, after the header copy:

```
equip[11]:  i32 present; if present: item (without cell)
list[3]:    i32 count, item[count] (with cell)      0 = backpack, 1 = quick-use belt, 2 = ?
vars[3]:    i32 n, i32[n]                           the scripts' QUESTn (48), WARPn (51), SAVEn (1000)
i32 nspells (22), then 3 x i32[nspells]             per spell: [0] flag (3 = learned / usable), [1] level (1..20), [2] experience (the use
                                                    counter) (confirmed, `0x44f6f0`; shipped `[3,0,0,3,..]`, all 1, `[5,0,0,22,..]`)
i32 quick[8]                                        spell quick slots, -1 = empty
i32 nprofs (6), i32 level[nprofs], i32 exp[nprofs]  per-profession progress
i32 mines                                           the mines carried
i32 run                                             1 = RUN, 0 = WALK (the bar's toggle)
i32 scenario_id, i32 spawn_id                       passed to the scenario loader after a load
i32 nstores (10), i32[nstores] (the scripts' EXSTRGn), then nstores x (i32 count, item[count])
4 x (i32 count, item[count])                        the special-item lists
i32 weapon_set                                      0 = set I in use, 1 = set II
i32 lock[4]                                         weapon I, weapon II, shield I, shield II

item:
    i32 cat, id         Item.Ibn category and id
    i32                 1 in every item seen
    [with cell] i32 gx, gy      cell in the list's grid
    i32 data_len, u8[data_len]  200 bytes for weapons/armor (per-instance state, see the table below),
                                4 for gold (i32 amount), 0 for consumables
```

* Equipment slots, in the writer's order (`ShadowFlare.exe` 0x44b580, the
  player object's slot words): 0 weapon (+0x4f4), 1 helmet (+0x4e8), 2 body
  (+0x4ec), 3 shield (+0x4f8), 4 boots (+0x4f0), 5–8 accessories
  (+0x4fc..+0x508), 9 the other set's weapon (+0x50c), 10 its shield (+0x510).
  Confirmed.
* **Weapon sets (confirmed).** Slots 0 and 3 always hold the set in use and
  slots 9 and 10 the other one. The swap (0x451930, the only caller is the
  CapsLock key, acted on once the player is not busy) exchanges slot 0 with 9
  unless `lock[0]` or `lock[1]` is set, slot 3 with 10 unless `lock[2]` or
  `lock[3]` is set, and flips `weapon_set`. While `lock[weapon_set]`
  (weapon) or `lock[2 + weapon_set]` (shield) is set, the item window refuses
  to put anything into or take anything out of that slot. The original
  writes the five words only from a save (load, write, reset to 0 for a new
  game and for an older save version without them); re-read in full: no code in
  the executable sets a lock, **Correction (2026-12-11, `0x406aa0`, confirmed):** `0x406aa0` draws the four I / II buttons
  (item window, Status.njp patterns 95..100) and is the left-click (mode 1, called from the item
  window's click routine) and right-click (mode 2) handler of their 21x7 hot spots: a click on the
  other set's button swaps (as CapsLock) and plays clip `0x3a`, a right click on the active set's
  button sets or clears the lock of its slot (moving a stored item in or out). So the original's
  locks come from those clicks as well as from a save, and OpenSF has the buttons always on (the
  "Weapon Set Buttons" switch is gone from the OpenSF Options page and the 19th number of
  `opensf-video.cfg` is read and ignored; written 0). OpenSF refuses to put
  an item in or take one out of a locked weapon or shield slot (the right and
  left clicks, the double click and the equip helpers).
* **`run` (confirmed):** the engine's global at 0x48ce80. The RUN/WALK
  buttons on the bar set it to 1/0 and the run key toggles it; a walking
  order runs (chart 3, the run speed) when it or the held run key is 1. It
  lives in the executable's zeroed data, so a new character walks.
* **`mines` (confirmed):** the player object's +0x328, the stock the mine key
  lays from (a new character has 5).
* Gold is an ordinary backpack item (`cat` 4, `id` 0) whose data is the amount.
* The profession experience counts from the start of the current level: the
  engine subtracts the level's requirement (`Table.Tbd` table `0x12`) on level-up.
  A profession's level is capped at `character level / 3 + 2`.
* The ten "stores" after the variables are the **storage** tabs: list *n*
  is tab *n*, `EXSTRGn` non-zero makes it usable (a new game sets 0 and 1).
  Each tab is a 9 × 10 grid; its items carry their cell like the backpack's.
* The writer skips null list entries without adjusting `count`. No such gap
  exists in the test save; the parser assumes there is none.

### What the loader accepts, and the death drop across a map change (confirmed by running the original, 2026-12-14)

Probes for state OpenSF may want to keep beside a save (`<save>.osx`, below). Each start save was built by
`tools/difftest/mksave.c` from the seed save (`consdata=`, `additem=`, `goldraw=`), loaded by the original under
`tools/difftest` (Remote Town, item window open, the cells hovered), then Save and Exit; the written save read back
with `sfinfo -v`. Scripts: `tools/difftest/scenarios/osx_*.in` (`compare.sh X.in --only orig`).

- **A consumable record with `data_len` 8** (`osx_consdata`): the save loads, every later record and list is read
  right (the loader skips `data_len` bytes, whatever the kind), the pill is in its cell, and the bytes are
  dropped: Save and Exit writes the record back with `data_len` 0 (kind 3 has no record loader or exporter,
  `0x465f80`). So extra bytes in a consumable record do not break the original but do not survive it either.
- **Two records on one cell, and a record inside a bigger item** (`osx_overlap`: a Tablet+ on the HP potion's cell
  (0,0), a Capsule on (3,1) inside the 1x4 Bastard Sword at (3,0)): accepted, no record is moved or dropped. Both draw
  on the grid (the sword over the Capsule), the hover tooltip names the record that comes last in the file (the list
  is rebuilt head first, so it is the first one the pick finds), and Save and Exit writes all 19 records back at their
  cells (in the reverse order, as every load-save round does).
- **A gold pile of 50000** (`osx_gold`): not clamped and not split. The item window shows Total Gold 50000 and the
  pile's tooltip 50000; Save and Exit writes the one pile back as 50000. The 10000 a pile limit is only the merge
  rule of the clicks (and the drop splitter), not a check of the loader.
- **The death drop stays on the map for the rest of the session** (`osx_deathdrop`): a level-1 Novice killed at
  spawn 0 of 00000001 threw his Speed Short Sword beside the winches, respawned in the Remote Town (a map change, the
  save is written), walked back through the town's exit zone (`[ONJUDGE 10000000] CHANGESCENARIO 1 0`) and found
  the sword still on the ground at the same spot (seen and hovered, tooltip "Speed Short Sword"); his second death
  there added the boots beside it. The map's object blocks belong to its map slot (`0x426050`), allocated once for the game; whatever the
  map change tears down (`docs/re/exe-netmsg.md` section 8), it is not the ground items. A ground item is never written to the `.Ssv`, so it is gone only when the game is quit. **OpenSF**
  keeps every visited map the same way since 2026-12-22 (round 12), off-line; a network game still builds a map anew.

### `<save>.osx`: OpenSF's sidecar beside a save (OpenSF only; not read by the original)

State the `.Ssv` cannot hold (OpenSF extras behind switches) goes to a file beside the save with the extension
replaced: `Save/0000.Ssv` -> `Save/0000.osx`. It is written only together with the `.Ssv` (F12 / the ESC menu's save,
the map-change save; never when an item moves) and only when it has entries, so with every switch off nothing is
written (a sidecar left from before is removed when a save has none). Code: `src/core/osx.[ch]` (`sf_osx_load_for`
after a `.Ssv` is loaded, `sf_osx_put` / `sf_osx_remove_tag` for a feature's entries, `sf_osx_save_for` after a `.Ssv`
is written; sfplay keeps one in `sf_game.side`, loaded with `--save` or the Title Screen's slot and written by
`game_save`), test `tests/osx_test.c` (ctest).

```
char[4]  "OSX\x1a"
u32      version (1)
u32      ssv_hash      FNV-1a 32 of the whole .Ssv file written with it
u32      count
count x entry:
  u32    tag           four characters, the feature's (unknown tags are kept as they are)
  i32    list          -1 = not tied to an item; 0 worn slot (gx = slot), 1 backpack, 2 belt, 3 warehouse,
                       4..13 storage tabs 0..9, 14..17 special lists 0..3 (the .Ssv's order)
  i32    gx, gy, cat, id    the item it belongs to (its cell and Item.Ibn category and id)
  u32    len, u8[len]  the feature's data
u32      file_hash     FNV-1a 32 of every byte before it
```

All little-endian. On load a bad magic, version, length or `file_hash` makes the whole file count as empty (a
warning; the file is left alone until the next save replaces it). Then the entries are checked against the `.Ssv`
just loaded: when `ssv_hash` differs (the original, or anything else, wrote the slot since) a warning is printed,
and an entry tied to an item is dropped, with a warning, unless that list still holds a record of its `cat` and `id`
at its cell. Entries not tied to an item are kept.

A slot written by another program with its items in place (an entry's record still at its cell) keeps the entry:
the tie is to the item's cell, category and id, not to the instance, so a consumable used up in the original and a
new one of the same id put back on the same cell would take over its entry. A feature that cannot accept that
should drop its own entries when `sf_osx.rewritten` is set (the hash differed).

## Shop stock and drop tables, `Table.Tbd` 0x1E–0x21 (confirmed)

Implemented in `src/core/loot.c`. Random items come from one weighted pick
over `Item.Ibn`. A candidate is an item of the requested category (0..3; misc
is never picked at random) whose rarity (`common[2]`, 0..3) is enabled, whose
group mask (`common[3]`) ANDed with the request mask is non-zero, and whose
level lies in `[min, max]` (-1 = unbounded). Its weight is `common[4]`.
`target = R9 % total`, where `total` is the sum of the weights and R9 is nine
decimal digits, each from `rand() % 10`; the winner is the first item, in file
order, whose running weight exceeds `target`. Category -1 means weapon, armor
or accessory: the three totals are added, one target is drawn and the
categories are walked in order.

Table 0x20 (shop stock lists; row = `INITTRADE`'s table argument): 20 cells,
each a row of table 0x21 or -1, processed left to right.

Table 0x21 (shop stock lines):

```
[0] category     0..4, or -1 = any of weapon/armor/accessory
[1] max level    -1 = none
[2] min level    -1 = none
[3] item id      fixed item (with [0] as category); -1 = random pick
[4] count        number of items; -1 = rand() % 30
[5] [6]          first column / row tried when placing (-1 = 0)
[7] [8] [9]      1 = allow rarity 0 / 1 / 2 (rarity 3 is always allowed)
```

The shop window is a 9 × 10 cell grid. Each item is placed at the first free
spot, scanning rows top to bottom and columns left to right from the start
cell, using its `inv_w` × `inv_h`; one that does not fit is discarded. Shop
picks use mask 0xFFFFFFFF. No price is computed at stock time.

Table 0x1E (drop tables; row = `CREATEITEMTABLE`'s table argument):

```
[0] rolls        0 = one roll per active party member (max 4)
[1] chance       a roll succeeds when rand() % 100 <= chance
10 × { [2+2s] pool    row of table 0x1F, -1 = nothing
       [3+2s] gates   decimal digits: ones = allow rarity 0, tens = rarity 1,
                      hundreds = rarity 2 (rarity 3 always allowed) }
```

A successful roll takes slot `s = rand() % 10`. Two engine quirks are
reproduced: the rarity switches are never cleared within one call, and a roll
that finds no candidate reuses the previous roll's item id. The k-th item of n
rolls lands 200 units from the target at angle 2πk/n. Drop tables never yield
gold.

Table 0x1F (drop pools): `[0]` category, `[1]` max level, `[2]` min level,
`[3]` fixed item id or -1, `[4]` mask ANDed with the item's group mask.

A new weapon, armor or accessory then rolls 47 `{i32 min, i32 max, i32
chance%}` attribute triples stored in its `Item.Ibn` tail at byte offset 140
(weapon), 100 (armor) or 8 (accessory): `rand() % 100 < chance` gives
`min + rand() % (max − min + 1)`, else 0. What each of the 47 slots means is
not mapped, and OpenSF does not roll them yet (items carry no instance
attributes).

The generator is the MSVC `rand()` (confirmed, `0x467c6e`; see "The random stream"). `common[3]` is the item's group
mask (confirmed, see below).

Confirmed: the generator is the MSVC C runtime's `rand()` (`0x467c6e`:
`state = state * 214013 + 2531011`, result `(state >> 16) & 0x7fff`; the state is
kept per thread). `common[3]` is the item's mask at `+0x88` and the pickers
(`0x4653a0` and `0x465500`, via `0x4664a0`) keep an item only when the request mask ANDed with it
is non-zero (1 for nearly every item, 2 for six special ones). OpenSF uses each
item's own mask since 2026-12-11 (it treated every mask as 1 before, so the six
mask-2 items could come out of pools that exclude them). Not settled from the binary: the
seed the original's logic thread starts its `rand` stream with (a run-time value).

## Item instances and the item economy (confirmed)

Implemented in `src/core/econ.c`.

The third i32 of every save item record is the **identified flag**
(0 = unidentified). The record's `data` depends on the category:

| Category | Bytes | Layout (i32) |
|---|---|---|
| weapon, armor | 200 | `[0..38]` attribute values, `[39..46]` elemental values, `[47]` durability, `[48]` identified (wins over the record's flag), `[49]` the dye tag (confirmed, `0x444d2f`): the dye index 0..15 chosen in the CHANGECOLOR window, -1 = the item's own tint; saves older than version 3 get -1. The dye table at `0x475bf0` repeats the same 16 rows for every layer, so only the tag matters. `[0..46]` are the rolled values, clamped to the item's `[min, max]` (`0x467310`) |
| accessory | 192 | `[0..38]` attributes, `[39..46]` elementals, `[47]` identified |
| misc | 4 | the item's value; for gold (`id` 0) the amount in the pile, at most 10000 per pile |
| consumable | 0 | |

Equipment slots in save order: 0 weapon, 1 helmet (armor subtype 0), 2 body
(1), 3 shield (2), 4 boots (3), 5–8 accessories, 9 and 10 the alternate
weapon and shield.

In `Item.Ibn` every weapon, armor and accessory tail holds 39 attribute
triples and 8 elemental triples `{min, max, chance %}` (tail i32 offsets
35/152 weapon, 25/142 armor, 2/119 accessory; weapons and armor also have 8
fixed elemental values at 27 / 17). A new instance rolls each triple (see the
previous section), starts at full durability and is unidentified when its
rarity is 1 or 2, so shops sell unidentified items too. On load each value
is clamped to `[min, max]`, attribute 16 is reset to the bank's value and
durability is capped. An unidentified item is shown under its base name,
hides its bonuses and cannot be equipped.

**Records and lists in the engine (`0x465f80`..`0x467590`, confirmed 2026-12-11).** The item
factory (`0x462d30`) makes an instance by copying the template of the kind (`0x467590` weapon,
`0x466810` armor, `0x465900` accessory, `0x4669b0` consumable, `0x466a50` coin stack: plain member
copies of the Item.Ibn entry, so `sf_item` is the copy) and then loading the record (`0x465f80`:
kind 0 `0x467310`, kind 1 `0x466570`, kind 2 `0x465730`, kind 4 `0x466a70`; kind 3 has none).
With no record the values are rolled (see above; only the weapon skips the second draw for a fixed
range, and the identified flag starts at 0, the dye tag at -1, durability at full). With a record
(a save) the 39 attributes and 8 elementals are raised to the template's `min` then cut to its
`max`, attribute 16 (the two-hand flag) is set to the template's, the durability is cut to the
full one, and the record's flag and dye tag are kept; a save before version 3 has no tag word, so
it is -1. OpenSF does all of this on load (`load_state` in play_game.c, `sf_econ_state_clamp`); it
used to keep out-of-range values as they were. The export (`0x4674d0` / `0x466720`) writes the
same 50 words back (39, 8, durability, flag, tag); a coin stack exports its count (`+0x40`).
`0x467550` (wear, `sf_econ_lose_durability`) subtracts, answers 1 while above 0, and 0 at or
below it (a negative result is cut to 0); the callers draw the chance first and, for the weapon
only, test the durability for non-zero before it (the armor pieces do not).
`0x467590` copies a weapon template (an item layout: 39 + 8 triples, durability at `+0xbc`), not
the Mct scenery entry; the scenery's `+0xe8` / `+0xec` are a separate class.

The item lists (backpack `+0x514`, belt `+0x518`, warehouse `+0x51c`, storage tabs, the special
lists `+0x548`) are singly linked: `0x466bc0` pushes at the **head**, `0x466be0` unlinks, `0x466c40`
unlinks and deletes, `0x4671c0` finds the first match of kind and number from the head, and the
save writer walks the list from the head. Loading pushes each record in file order, so the list
comes back reversed (and a save written by the engine reverses it again at its next load).
OpenSF keeps the lists in one array in the engine's order, head first (`inv_put` inserts at 0), so
"the first pile", "the first match" and the order of a written save are the engine's.
`0x466b60` counts the items whose cell rectangle meets a rectangle (inclusive corners; an
omitted second corner is the first), `0x466b00` returns the first such item, and `0x466f80` scans
for a free `w x h` spot: rows first (y outer) when its last-but-one argument is 0, columns first
(x outer) when it is not, from an optional start cell (`pack_find`, `shop_fit`).

Prices. `common[5]` is the base price, `common[6]` a "fixed price" flag, and
`Table.Tbd` table 0x22 (47 rows) the price weight of the 8 elementals (rows
0–7) and the 39 attributes (rows 8–46):

```
value  = price                              (misc items: the instance value)
       + sum |elem[i]| * T[i] + sum |attr[i]| * T[8+i]    unless common[6] != 0
         (weapons: attr[16] counts as 1 - attr[16])
buy    = value
sell   = value * durability / max_durability    weapons and armor; 1 when broken
         then / 4, never below 1
repair = (max - durability) * (value / 10) / max, never below 1; 0 when full
```

All divisions truncate. Gold cannot be sold, nor anything whose value is not
positive; sold items are destroyed. Re-read against `0x4661c0` (item value; its
second argument 0 = value, 1 = sale price) and its callers: the formula above is
confirmed, including the weapons' `1 - attr[16]`, the table-0x22 row `0x18` for it, the
durability scaling for weapons and armor only (accessories, consumables and
misc go straight to `/ 4`), `1` for a broken weapon or armor, and the final `/ 4`
with a floor of 1 for the sale price only. The value itself (the buy price) has
no floor: the engine compares it with the gold carried; OpenSF used to show and
charge at least 1 (the shipped data has no price at or under 0, so nothing
changed in play).

| Command | Behaviour |
|---|---|
| `TRADE shop` | opens the trade window on the stock `INITTRADE` generated |
| `GETREPAIRPRICE slot dst` | 0 weapon + alternate weapon, 1 helmet, 2 body armor, 3 shield + alternate shield, 4 boots; anything else (the scripts use -1): every weapon and armor in the backpack |
| `REPAIR slot` | same slots, durability = max; only -1 repairs the backpack. The script charges with `PAYGOLD` |
| `IDENTIFY` | sets the flag on the nine worn items, the backpack (+0x514) and the warehouse (+0x51c, the save's `lists[2]`), not the belt (+0x518), the ten storage tabs (+0x520) nor the alternate set — confirmed (op 4) |
| `CHECKUNOPINIONITEM dst` | 1 when any of those items is unidentified — confirmed (op 0x37, same lists) |
| `HEALLIFE`, `HEALMENTAL` | current HP / MP = maximum |

Not known: whether the prices match the game's trade window on screen (they come
from the decompiled formula, not from a side-by-side check).

## Enemy records and combat rules (confirmed unless noted)

Implemented in `src/core/combat.c`. There is no shared bestiary: the 320
bytes after an enemy's `char_header` in `Scenario.Mct` are its whole stat
block, 80 little-endian i32 words (validated on the 1794 enemies of the 36
scenarios). `Table.Tbd` only supplies curves (tables 7, 11, 13, 14, 24, 25).

| word | meaning |
|---|---|
| 0 | group/flag (-1, 0, 1, 3, 4; unknown) |
| 2–5 | wander rect relative to the spawn point (-800, -800, 799, 799) |
| 7 | element 0–5 (attack and defense); element `e` opposes `e ^ 1` |
| 8 | rank: 1, or 100 for bosses |
| 9 | HP |
| 10, 11 | defense, evasion (50 everywhere) |
| 12, 13 | magic defense, magic evasion |
| 14 | experience |
| 15 | drop table (`Table.Tbd` 0x1E row) rolled on death |
| 16–23 | char[32] AI behaviour name (Shift-JIS), a list in `Control.aid` |
| 24–26, 27–29, 30–32 | per melee slot: attack power, range (159 melee / 1800 archer), hit rate |
| 33–35, 36–38, 39–41, 42–44 | per spell slot: spell id (-1 none), power, level, hit bonus |
| 45, 46–48, 49 | missile effect id (-1 none), its parameters (unknown), the melee slot that fires it |
| 50, 51, 52 | gold: chance %, minimum, maximum |
| 53–55, 56–58, 59–61 | per melee slot: stagger chance, stagger time (-1 = table 25), hold flag (non-zero = no push and stagger time may pass 15 ticks) |
| 62, 63, 64 | own stagger chance / time resistance (999 = immune), push-immune flag (1 = never pushed) |
| 65–67, 68–70 | attack / spell animation chart (4 + n, 7 + n) |
| 71–73, 74–76, 77 | animation speed index for attacks, spells, walking into 0.3, 0.4, 0.6, 0.8, 1, 1.5, 2, 2.5, 3, 4 frames per tick. **Confirmed** from the loader (`0x427b50`, the enemy section): the 80 words are read as one 4-byte word (to the object's `+0xc0`) and 0x13c bytes; word `d` of this table is the loader's word `d - 1` of the 0x13c block, which the loader copies into a parameter block that the enemy's init (`0x458f40`, vtable `+4`) copies as 0x48 dwords to enemy `+0xc4`. So words 65–67 land at `+0x11c`, 68–70 at `+0x164`, **71–73 at `+0x128 + 4 * slot`** (attack speeds, read by `0x45a2f0`), **74–76 at `+0x170 + 4 * slot`** (spell speeds, `0x45ac90`), **77 at `+0x1d8`** (walk speed, read by `0x45b7c0`), 78 at `+0x1dc` (move speed) and 79 at `+0x1e0`. Nothing was a guess after all |
| 78 | move speed, permille of the AI's walking speed |
| 1, 6, 79 | unused (0) |

Rules:

* Hit: `rand() % 100 < clamp(hit - evasion, 20, 98)`.
* Player hits enemy: `attack * (rand() % 3 + 9) * T7[elem + 10] / 100 - defense`,
  minimum 1 (`elem` = the player's level in the element opposing the enemy's;
  table 7 is in tenths).
* Enemy hits player: `(rand() % 3 + 9) * attack / 10 - defense * T11[resist + 10] / 10`,
  minimum 1.
* No critical hits. Stagger: row `min(damage * 50 / max HP, 49)` of table 25
  gives (chance %, ticks).
* Kill: the player gets `T14[dealt * 10 / max HP]` % of the enemy's experience
  (`dealt` = own damage), kept in save `stats[48]`; reaching `T13[level - 1]`
  raises the level by one and resets the experience to 0.
* Save `stats[38]` = kills, `stats[39 + weapon type]` = kills per weapon type,
  `stats[47]` = magic kills. Save `stats[11..18]` are the character's own
  values; combat uses them plus the equipment.
* Death: the drop table at the enemy's position, then gold
  `(rand() % (max - min + 1) + min) * (100 + gold bonus) / 100` with the given
  chance (✔ `0x45a030`, 2026-12-10: the bonus is the killer's option 26 ("Amount of Gold") summed over the worn items; the coin lies at `(x + box right, y + box bottom + 100)` of the corpse; `--crop X --test-loot` checks both). `[ENEMYDEAD]` fires, and `ELIVn` turns 0, when the corpse's counter reaches
  `anim length + 119` (✔ `0x45bec0`, re-read 2026-12-10): the death animation (anim 3, chart 8 when it has one) plays one frame per
  33 ms tick, the body fades over the last 120 ticks, then `0x430750(id, 0)` and `0x4309a0(-1, id)`. Effect 21010 on the first tick.
  `--crop X --test-corpse` checks the count headless.
  Enemies do not respawn on a timer; a script command (opcode 25) revives one.
* **Facing octants (✔ 2026-12-10, `0x413ec0` / `0x4140f0`):** every facing and every blow-sector test classifies the raw
  **world** delta: `t = int(atan2(-dy, dx) in tenths of a degree, wrapped to 0..3599)`, `< 226` -> 1, `< 676` -> 2, `< 1126` -> 3,
  `< 1576` -> 4, `< 2026` -> 5, `< 2476` -> 6, `< 2926` -> 7, `< 3376` -> 0, else 1 (a zero delta gives 1). OpenSF used the
  screen projection of the delta with tan(22.5 deg) bands until then (`sf_world_dir8`); `sfplay --test-sector` checks the table.
* Targets and the blow (✔ 2026-12-10, `0x4593f0`, `0x459500`, `0x45a2f0`, `0x453d50`, `0x453fa0`): every
  "who is my target" search (the chooser's distance conditions, approach, retreat, spells, the facing at
  the start of a blow) takes the nearest living **player** at any distance; the companion only when no
  player qualifies. The blow itself is found at the strike frame: the player within `range[slot]` whose
  octant from the enemy is its facing or one off (±1 mod 8); else the companion within range in
  **exactly** the facing octant (not an INACTIVE one). The facing is fixed when the attack starts. No
  sector, no hit. `--crop X --test-sector` prints the sectors.
  **The AI's own target (✔ 2026-12-10, `0x459500`, `0x4593f0`).** `enemy_tick` takes its target from `enemy_pick`:
  the nearest living player, else the companion that can be targeted (out, HP above 0, not INACTIVE), else nobody.
  While the player lies fallen (HP 0, `player_down`) the enemy therefore approaches, retreats from, faces and casts
  at the companion, and the chooser's player distance is "none" (-1) with the companion's as the second
  chance; with neither alive it has nobody to see (it goes home). Before, the AI looked only at the player and a
  fallen player was faked as a spot 1000000 units off. `--crop X --test-foes` stands the player far off and down
  with the companion 250 units from an enemy, and checks that the enemy goes for it and not for nobody.
  **Spawning (confirmed 2026-12-10).** The scenario's enemy list *is* the spawn
  list: there are no spawn areas, counts or timers in `Scenario.Mct`. Every
  entry of the list exists from the moment the scenario loads, at its `x, y`
  (the shipped maps hold 7..127 each: `00000001`, "Near the Remote Town",
  127), wandering inside its own rect (words 2..5). A dead one stays dead until
  a script `RESSURECT`s it (only 8 scenarios use the command: the goblin
  spawners of the Enemy Holes, see below; `00000001` has none) or until the
  scenario is entered again, which rebuilds the whole list from the file. OpenSF
  used a 32-slot array and kept only the 32 enemies nearest the entry point, so
  after clearing the entrance the rest of the map was empty; it now places them
  all (`MAX_ENEMIES` 160; `sfplay` prints `enemies: N of M placed`). Far-away enemies
  tick like near ones (confirmed: the object loop `0x429ce0` calls every object's tick with
  no distance cull; the enemy tick `0x458f70` itself only changes what it does: with no
  living player within 5000 (`0x459500`) it is idle (single player; the walk-home branch is for a network client, see round 4).
* A weapon loses a durability point on 30 % of the hits it lands. Each
  blow, missile, spell or trap that hurts the player rolls the head and
  feet on 20 %, the body on 30 % and the shield on 30 % (skipped under a
  two-handed weapon), one point each, never below 0; the engine rebuilds the
  stats when a piece reaches 0 (confirmed). OpenSF reads the engine's
  in-memory slots 0x4e8/0x4ec/0x4f0/0x4f4/0x4f8 as head/body/feet/weapon/shield
  (confirmed: the equipment region switch `0x408a80` maps regions 0..4 to exactly those
  offsets, and the two-handed test `0x4138b0` pairs `+0x4f8` with `+0x4f4`).

**Elemental levels (confirmed).** The player's level in element `e` is its
affinity `e`: the alignment point's distance to pole `e` plus the worn items'
values, clamped to -10..10. These are the same eight poles, and the same sum
the engine builds (FUN_0044fca0), and the same values that scale the combat
stats. The six elements are the first six poles; opposite poles are the
opposed pairs `e`/`e ^ 1`. The player's blows use
`T7[aff[enemy.element ^ 1] + 10]`. **The player's spells on an enemy do not** (confirmed, `0x412a40` word 1 = 3, fixed 2026-12-10, `sf_combat_spell_hits_enemy`): `(rand % 3 + 9) * attack * m / 100 - magic defense` with `m = 10 + (rand & 3)` when the spell's element (table 19) is `enemy.element ^ 1`, `7 + (rand & 3)` when it equals the enemy's, else 10; the `rand() & 3` is drawn before the damage roll (and not at all for an unrelated element); the player's elemental levels are not consulted; enemy blows, missiles and spells use
`T11[aff[enemy.element] + 10]`; the stagger roll gets the attacking level.
Traps carry element -1; the companion's own element (table `800 + k` row 13) is used against it, see "The companion" below.

OpenSF applies the hit, damage, experience, gold and drop rules (with the
elemental levels above), follows `Control.aid` (below) with spells, and
staggers both enemies and the player with full resistances, element curves
(tables 24, 26), spell stagger tables (70–78), and tick-by-tick knockback.

**New characters (confirmed against `0x440f70`):** `sf_ssv_new` builds a save from nothing with
flags clear, profession levels 1, empty stores of value 0, 5 mines, WALK
(`run` = 0, the engine's starting value), weapon set I and no locks; `sf_newchar_build`
adds what the engine's new-character routine adds (Leather Cloth on the body, four HP and four MP
Potions in the backpack and the belt, the novice base block, `WARP0`, `EXSTRG0/1`). OpenSF reads these
files back unchanged. Not done: loading one in the original game (needs running it; the writer's
encoding is the original's, `0x44b580`).

## Enemy behaviour (`System/Game/Parameter/Control.aid`)

Loader and chooser: `src/core/aid.c`. The layout is **confirmed**: the one
shipped file parses to its last byte and every behaviour name of the 1794
enemies in the 36 scenarios is found in it.

```
char magic[16]            "RKC_AIDATA v001", 0x1A
i32  nlists               64
i32  nevents              18
list * nlists
    i32  name_len
    char name[name_len]   Shift-JIS
    i32  walk_speed       (version >= 1) units per tick on the way home
                          a list starts as "No ActionList Name" with walk speed 10 (AILIST
                          constructor 0x10001dc0, confirmed): a version 0 file keeps 10
    event * nevents
        i32 n
        entry * n         i32 action, i32 param[9], i32 cond[6]
```
The game's reader (confirmed, `ReadFile` `0x10001600`) compares the first 12 bytes only and
reads the version as an `atoi`; checks no count (an event number past 17 reads nothing, so the
rest desynchronises); ignores trailing bytes; and keeps the lists read before a short read.
OpenSF's does the same (`sf_aid.truncated`) and caps nothing; a name of 1024 bytes or more
(which overruns the original's buffer) ends the read.


`cond` = use hit points?, minimum %, maximum %, use distance?, minimum,
maximum (-1 = open). `param` = priority, ticks, weight, speed, walk ticks,
pause ticks, then (✔ `0x45b7c0`, `0x454310`, 2026-12-10) `param[6]` non-zero = the walk
state draws the run animation 9 instead of 1, `param[7]` = approach/retreat jitter interval in ticks (0 = 1),
`param[8]` = its chance in percent. Every `param[7]` ticks (or when the last goal is reached) the walker rolls
`rand % 100 < param[8]` and aims at the target turned by `(rand % 2001 - 1000) * 0.0010472` rad (-60..+60
degrees) about itself, keeping the distance; between rolls it keeps its goal. A retreat aims at the point
10001 away from the target. A wander picks its random point in the stat block's rect plus the position where the
wander action **began** (the enemy's position then, re-anchored whenever the previous action was not a wander;
not the spawn point). `--crop X --test-walker` checks the jitter numbers.

Each tick (33 ms) the enemy picks, from the list of its current event, an
entry whose conditions hold: only the highest priority competes (entries of
lower priority listed *after* it still join, as in the game), by weight
(confirmed, `0x45c9f0`: every passing entry is inserted at the head of a scratch
list, so `rand() % sum` is walked cumulatively over the candidates in
**reverse file order**; the weights are summed as they are, and a sum of 0 rolls
-1 and takes no random number, which the first one walked, the last listed,
beats; `--test-script` checks it). A "use distance" condition (`0x459500`, confirmed) passes when the nearest living player of the four slots is
inside `[min, max]` (edge to edge, `0x4143c0`) **or**, when none is, a companion is: out, HP above 0, its
owner not INACTIVE (`+0x15a0` 0). OpenSF passes both gaps (`sf_ai_think`'s `gap` and `cgap`).
Nothing filters the entries by what the enemy has (confirmed, `0x459340`): a melee or spell
entry starts state `slot + 1` / `slot + 4` even when the stat block has no attack power or no
spell in that slot (the shipped lists never do: `--test-script` surveys all 1794 enemies of the
36 scenarios; their actions are 0..7, 9 and 10 only). With no spell the cast makes no object,
with no attack the blow rolls as usual. An action number the starter does not know (8, 12...)
starts nothing and raises no event, so the enemy waits for its next flinch.
If nothing applies it goes on with what it was doing.

| action | meaning | | event | raised |
|---|---|---|---|---|
| 0 | wait | | 0–10 | action *n* finished |
| 1 | wander | | 11, 12 | still waiting, wandering |
| 2–4 | melee slot 0–2 | | 14, 15 | still retreating, approaching |
| 5–7 | spell slot 0–2 | | 16 | flinch over |
| 9 | retreat | | 17 | its blow reached the target |
| 10 | approach | | | |

Events 1–10, 16 and 17 fall back to event 0 when they offer nothing. Event 17
is what makes "hit and away" enemies back off. Distance is measured between
the two bodies' boxes, edge to edge, minus 1; the player's box is
(-80, -80, 79, 79). A melee blow reaches `range` (159) and there is no
cooldown: the attack animation's speed sets the pace. An enemy only thinks
with a living player within 5000; otherwise it stands idle (single player; round 4).

**Gaps in OpenSF:** actions 9 and 10 are retreat and approach (confirmed: `0x45c600` and
`0x45c780` start the same walker `0x454210`, in mode 5 (move away until the gap is at least
the 10000 it is given) and mode 4 (move closer until the gap is 0), raising events 14 and 15 while
they last); bits 0x400/0x800/0x1000 of a cell fire three side effects
not reproduced yet; action 8 freezes the enemy's AI until a stagger and no data uses it, and the three trailing params are the run flag,
the approach/retreat jitter interval and the jitter chance (confirmed, `dll-ai-script.md` "Settled open points"). The
blow's moment follows the cell bit 0x40 (see `.Caf`).

## Missiles (`Character/OPTION`)

Implemented in `src/core/missile.c`.

**Confirmed.** Every folder of `Character/OPTION` is registered under the
number its name spells (`00000003` = 3) and holds an `Animation.Caf/.Njp`
(sometimes `.Sdw`). A missile is an object that carries the id of the
character it is drawn with, its owner and a launch angle. The engine gives
shots 0, 1, 3, 4, 5 and 7 a box of -30..30 around their position. Shot 1 uses
the non-directional chart 8; shot 3 takes its chart from the facing of its
motion. Effects 20000 and up name other `OPTION` folders
(10000000+, 11000000+, 12000000).

| id | what (seen in the sprites) |
|---|---|
| 0 | `00000000`: layered bolt (`Animation.Caf` layers 0 shadow, 1 bolt, 2 flame, 3 ice) on facing chart `0..7` |
| 1 | small stone, chart 8, 40 frames: what goblins with `missile_id` 1 throw and `bolt_kind == 0` slings fire |
| 3 | Hunter volley bolt (`0x438a90`), one frame, a chart per facing, draw height 400 |

The player's bowgun (weapon subtype 5) passes `350` as draw height (`int 9`),
`tail[23]` (60..120) as speed in world units per 33 ms tick, and `life = -1`
(unlimited range until hit or wall), spawning 200 units ahead along the ray
(`0x437fe0` / `0x42a300`).

**An enemy's missile (confirmed, round 4: `0x45a2f0` -> `0x42fdc0` -> `0x429ec0` -> `0x42a300`).** The
kind of the effect record is the slot's `missile_id` (w45, 0..7); the OPTION folder it draws is
`{0, 1, 2, 3, 0, 0, 4, 0}[kind]`. It is made at the strike cell, owner = the enemy (source type 4), target
flags `0x13`, draw height `missile_arg[0]` (w46: 250), speed `missile_arg[1]` (w47: 50, Phantoms 60), **start
distance `missile_arg[2]` (w48: 200)** from the enemy's spot (corrected 2026-12-11 from the arrow object read in the
original's memory; the earlier order was rotated) along the angle `+0x260` that the attack's
first tick found toward its target (not the angle at the strike), flies `start + speed x n` (n from 0) with no
life limit until a wall or a body, box -30..30 (kind 6: -160..159, hit effect 21023, light 0; kind 3 light 0;
kind 2 a strip, chart-length life), landed-blow sound clip 7 (kind 6: 20), body effect (attack word `0x22`)
`21007 + rand % 3` (kinds 0, 4, 5, 7), else `21000 + rand % 4`; the record's second body effect (word `0x4a`) is
20000 for kind 4 and 21013 for kind 5, and its word 3 (the mark) is 1 (ice) for kind 5 and 2 (stone) for kind 7.
`0x42a300` sets the object's light (`+0xc0`) to 0 for kinds 3, 4, 5 and 6 (kinds 0, 1, 2, 7 get none). It also
writes two words of the object's `+0x3c` list, `(+8, +0xc)` = `(1, 0)` for kind 4, `(0, 1)` for kind 5 and `(0, 0)` for kinds 0
and 7: which of the arrow's layers 2 (flame) and 3 (ice) show (confirmed, k0010_1, 2026-12-22; OpenSF: `arrow_layers`). Kind 2: the strip's box is set only for the
directions 1, 3, 5, 7 and the enemy's record passes direction 8 (`0x45a2f0` -> `0x42fdc0`, the `+0x40` word), so the
strip **stands and draws its chart but** its four box words are never written on that path (`0x42a300`
leaves them as uninitialised stack), so what it strikes is indeterminate in the original and cannot be reproduced;
OpenSF makes it strike nothing. Every shipped enemy that throws (Goblins and their kin, 168 of them) has kind 1.
OpenSF (`game_enemy_throw`, `enemy_t.aim`): all of the above (folder, start, angle, speed, height, endless
flight, box, sound, light, sparks and both body effects, the marks, kind 2's standing strip, kind 6's landing
effect 21023, which the original stores as the record's word `0x4a`, the second body effect, set by `0x42a300` as
`local_34 = 0x521f`, i.e. played on the body it hits, where OpenSF plays it where the missile lands: the
fix is in `docs/re/guess-fixes-pending.md`; no shipped enemy throws kind 6). **The aim** (confirmed, `0x45a2f0` first tick, `0x459500`): at the start
of the attack the nearest living target inside `[0, range[slot]]`, players first and the companion (not
INACTIVE) only when no player is in range, gives the facing and, for the missile slot, the angle `+0x260`; with
nobody in range the facing stays and the angle is that facing's own octant (`0x413fd0`: 0, 45, .. degrees, facing
1 = east). `enemy_pick` (play_game.c); `--crop X --test-foes` checks it and every kind's record. The body spark on the player: see "The hurt routine's tail" under the player's stagger.

**Confirmed.** Bowgun speeds `60..120` and enemy `missile_arg[1]` (50)
act in units per 33 ms tick. The arrow is built through the `0x42fdc0` queue, i.e. in the effects pass, so its
first flight tick is the **next** tick (OpenSF: `missile_t.born_in_pass`). Enemy thrown missiles (before round 4 they used `SF_MISSILE_RANGE`
= 1800 units, slot range + 200; now they fly on) stop on the projectile wall grid (`judge & 1`
excluding `judge & 2` and `SF_OBJ_PASSABLE`) or first body touched. An enemy's
missile is a blow of kind 0 like a melee one (only a spell's kind is 3), so the
object tick (0x45e1e0) rolls its hit rate against the **physical** evasion
(the engine's `+0x1c0` on the player, `+0x10c` on the companion; the magic
one, `+0x1d0` / `+0x11c`, is only for kind 3) and it hurts like that slot's
melee blow (corrected 2026-12-10; earlier versions used the magical evasion).
`missile_arg[0]` and `[2]` (250, 200) are the draw height and the start distance, as above.

## The character sheet (confirmed against the engine and one save)

Implemented in `src/core/pstat.c`. The save header's 82 values are the
character's **base** block: what level-ups built, without equipment. The
engine rebuilds an effective block in memory from the base block and the
worn items; it is never saved and it owns the current HP and MP (a load
resumes at full HP and MP).

**Loading rebuilds twelve base values** (`0x44cac0`, confirmed; `sf_pstat_rebuild_base`).
After reading a save the engine drops the saved stats 4, 5, 6, 8, 10..14 and 15..17 and recomputes them:
level 1 takes column 0 of the sex's novice table (900 male, 901 female, rows 0..12), then
each level gained (history entries 1..level-1) adds that class's table (902/903 warrior,
904/905 wizard, 906/907 hunter; male is the even number) column = how many earlier levels
were spent in that class (the novice's level 1 counts). Row to stat: 0 attack speed, 1 walk
speed, 2 HP max, 3 MP max, 4 strength, 5 attack, 6 defense, 7 magic attack, 8 magic
defense, 9 hit, 10 evasion, 11 magic hit, **12 evasion again** (the level-1 row 12
replaces row 10; later rows 10 and 12 are both added). Stat 18 (magic evasion) is never
touched by the loader and keeps its saved value; the in-play level-up (`0x412fb0`) feeds row
12 into stat 18 instead. Stats 7 and 9 are not set. In the shipped tables rows 10 and 12 are
equal at column 0 and zero after, so an unmodified save loads unchanged; a hand-edited save
or a mod's tables show the difference.

**Level-up sounds (confirmed, `0x412fb0`, fixed 2026-12-10):** every level-up ends with clip `0x3f` played at the player; the forced switch to Warrior at level 5 plays clip `0x40` first. (OpenSF played the menu's click `0x38` and nothing for the switch.) `sfplay --test-levelup` with `OPENSF_SFX_LOG=1` lists them.

| `stats[]` | Meaning |
|---|---|
| 0 | sex: 1 male, 0 female (picks `Player/Male` or `Player/Female`, the growth tables 900 + 2·slot + (female), and the class names: the engine's status text calls the female wizard "Witch"; classes 5 Hunter, 6 Warrior, 9 Wizard/Witch, 16 Mercenary) |
| 1, 2 | class, and the class offered in the status window (16 novice, 6 warrior, 9 wizard, 5 hunter; the names are the engine's own, confirmed: the status code's name array holds "Mercenary" at 16, "Warrior" at 6, "Hunter" at 5 and "Wizard" (female "Witch") at 9, `0x405750`, `0x421e10`) |
| 3 | level (1..100) |
| 4, 5 | attack speed, walking speed |
| 6, 8 | HP max, MP max |
| 7, 9 | stale (HP and MP at creation; never read as live values, see the save-header table) |
| 10 | strength = the weight the character can wear |
| 11–14, 15–18 | attack, defense, hit, evasion; then the magical four |
| 19, 20 | alignment point on the affinity compass (the engine's word is "compass": the opcode `SETCOMPASSES`, the art `Player\Common\Compasses`; "alignment point" is OpenSF's label) |
| 21–37 | block copied into every attack (unmapped) |
| 38 | kills since the last level-up |
| 39–46, 47 | of those: by weapon subtype 0..7; by spell or staff |
| 48 | experience inside the current level |
| 49–73 | 100 bytes: the class held at each level (0x10 = novice) |
| 74–76 | active companion (row of table 60), its level, its experience |
| 77 | companion respawn countdown in ticks (see the save-header table) |
| 78, 79 | mines that can be carried; bonus to mine power |
| 80, 81 | spell level bonus; cast speed |

The save's six "professions" are the six companions, and the first unknown
value after their arrays is the number of mines carried.

**Mines (confirmed unless noted).** With mines carried and a 10-tick pause since the last one, the player's mine key lays `OPTION/00001000` at the player's feet (one mine spent). It waits with a -150..150 trigger box (armed from its tick 45) and a 300-tick life. When it goes off, it spawns the blast `00001001`, then for 80 ticks the debris `00001002`..`00001008` thrown around (see "The landmine" in the last section):
- The blast covers -600..600.
- Its attack is `T23[level - 1]` plus the mine power (save stat 79 and options).
- Its hit is 9999, so it never misses.

OpenSF, with what is confirmed:
- The key is B (confirmed: the shipped manual, `manual/control.html` and `shortcut.html`; the engine reads its state every tick).
- Only enemies are hurt (confirmed, `0x42bd40`: the blast's target flags are 0x14, enemies and breakable scenery; breakable scenery is not modelled).
- Damage uses the player's formula against the enemy's physical defense: the blast's hit is 9999 and its power `T23[level - 1]` plus the mine power (confirmed, `0x42bd40`); the blast's attack record has word 1 (the kind word) at 0, so the generic hit routine takes the target's physical defense (confirmed).

Level-up: table 13 row `level - 1` is the experience needed; on reaching it
the level rises by one, experience returns to 0 and HP and MP are refilled.
The growth table `900 + 2 * slot + (male ? 0 : 1)` (slot: novice 0, warrior
1, wizard 2, hunter 3) adds its rows 0..12 to stats 4, 5, 6, 8, 10, 11, 12,
15, 16, 13, 14, 17, 18, using column `levels spent in that class - 1`;
column 0 of tables 900 / 901 is the level-1 character. At level 5 the class
becomes warrior; from then on the kill counters choose the offered class
(magic >= 20 % wizard; subtype 5 >= 30 % hunter; subtypes 0 + 1 + 3 >= 50 %
warrior). **Kill counters (`0x4134a0`, confirmed):** only the player's own kills count (`kills`, and the total); a spell kill, or a kill with a staff or rod (kinds 8, 9), adds to the magic counter; any other kill adds to the counter of the wielded weapon's subtype, and an **unarmed kill adds to no subtype counter** (OpenSF counted it as subtype 0 until 2026-12-10). The companion gains 1 experience per kill only while its HP is above 0.
A new character plus four level-ups reproduces the sample save's
header exactly (68 of 68 comparable values), spells and quick slots included.

Spells: points per list = sum over classes of `T(100 + list)[slot] * levels
in class`; each level-up learns the first unknown spell whose
`T(104 + list)[spell]` is met. `T27[spell][level - 1]` uses raise a spell's
level (max 20).

Effective block: for slots 0 weapon, 1 head, 2 body, 3 shield, 4 feet, 5–8
accessories (the spare weapon and shield count for nothing; the shield is
ignored with a two-handed weapon), a weapon or armor with durability above 0
adds its base block (`Item.Ibn` tail i32[1..10]: attack, hit, defense,
evasion, the magical four, attack speed, walk speed) and its rolled options;
an accessory adds its options. Options: 0 attack, 1 defense, 2 hit,
3 evasion, 4–7 magical, 8 attack speed, 9 walk speed, 10 HP max, 11 MP max,
12 strength, 13 spell level, 17 / 18 HP / MP regeneration, 19 spell cost,
27 mine power, 28 mine max, 29 cast speed. Eight affinity percentages
(-10..10: compass, worn items, charms in the backpack) then scale the eight
combat values. Worn weight above strength stops the character. These
effective values come from the code and have not been compared with the
game's status screen (for the sample save: attack 46, defense 60, hit 140,
evasion 80).

New game: scenario 0, spawn 0; a Leather Cloth worn; four each of
consumables 0 and 10000000 in the backpack and again in the belt; 5 mines;
`WARP0`, `EXSTRG0` and `EXSTRG1` set.

## Spells (confirmed unless noted)

Implemented in `src/core/spell.c`. 22 spells; their numbers are rows of
`Table.Tbd` tables with one column per spell level (1..30), read at the
cast level (own level + bonus):

| table | read as | used by |
|---|---|---|
| 17 | power | players: added to the magic attack |
| 18 | hit rate | added to the caster's magic hit (players) or the slot's `m_hit` (enemies) |
| 16 | MP cost (read by the click that starts a cast, 0x441c00) | players |
| 35 | speed of what it launches, units a tick | both casters (spell object int 8) |
| 21 | 1 = its missiles pierce | both casters (int 0xe9; option struct +0x1f0) |
| 19 | spell element (`0..7`), also copied into attack word `0x28` | both casters (0x417410 / 0x443cb0 / 0x459690) |
| 70–78 | per-level spell stagger `(chance, time, hold)` at columns `level * 3 - 3..level * 3 - 1` (slot = enemy element `0..5` on enemies, or `elem` / `elem ^ 1` / `8` by player affinity on players) | both casters (0x4174b0, 0x443cb0, 0x459690) |

The name and help text of spell *n* are the lines of table 600 + *n*:
0 Transport, 1 Fire Ball, 2 Ice Bolt, 3 Plasma, 4 Hell Fire, 5 Ice Blast,
6 Heal, 7 Moon, 8 Berserker, 9 Energy Shield, 10 Earth Spears, 11 Flame
Strike, 12 Dread Deathscythe, 13 Lightning Storm, 14 Medusa, 15 Sonic Blade,
16 Mud Javelin, 17 Identify, 18 Magic Shield, 19 Counter Burst,
20 Explosion, 21 Elemental Strike.

A player's cast plays chart 13 (then holds chart 14) for Fire Ball, Ice
Bolt, Hell Fire, Flame Strike, Dread Deathscythe, Medusa, Mud Javelin and
Elemental Strike, and chart 11 (then 12) for every other spell (the cast
states 0x439730..0x440530); Sonic Blade is a weapon swing. Enemies play
`7 + spell_anim[slot]`. The spell object `10000 + spell` (0x429ec0 picks its
handler) spawns `Character/OPTION` graphics; see "Spell objects and their
hits" for when and how each one strikes:

| spell | handler | spawned (OPTION ids) |
|---|---|---|
| 1 Fire Ball | 0x42ae40 | flash 10000012 on the caster, then missile 10000010 |
| 2 Ice Bolt | 0x42b1c0 | flash 11000027, then missile 10000040 |
| 3 Plasma | 0x42b540 | N bolts 10000030 (with 10000031, 10000032) along the aim |
| 4 Hell Fire | 0x42a860 | flash 10000002, then 10000000 (animations 1 and 0) and an unseen blow around the caster |
| 5 Ice Blast | 0x42cd70 | 10000051, 10000050, an unseen blow, 10000052, all on the caster's spot |
| 10 Earth Spears | 0x42e7e0 | N spears 10000060 along the aim |
| 11 Flame Strike | 0x42d6e0 | flash 10000012, then N homing fire balls 10000010 around the aim |
| 12 Dread Deathscythe | 0x42db10 | flash 11000027; N scythes 10000080; N blades 10000081 |
| 13 Lightning Storm | 0x42e240 | four rings of N bolts 10000030 (with 10000031, 10000032) |
| 14 Medusa | inline (10014) | missile 10000070 |
| 15 Sonic Blade | 0x42a300 | a blade 10000090 |
| 16 Mud Javelin | inline (10016) | missile 10000110, then the blast 10000111 where it ends |
| 17 Identify | — | identifies everything carried, as the `IDENTIFY` command |
| 21 Elemental Strike | 0x42eeb0 | flash 11000210; N homing orbs 10000100; where each ends 12000000, 11000033, 10000030–32, 10000060 |

Damage: an enemy's spell uses the slot's `m_attack` against the player's
magic defense, with `T18 + m_hit` against the magic evasion, through the
same formulas as melee; the player's uses `T17 + magic attack` against the
enemy's `m_defense`, `T18 + magic hit` against its `m_evasion`.

Heal (0x43ca60) restores `T17` percent of the maximum HP, at most what is
missing, at the cast chart's blow frame, and plays effect 21020 on the
player. MP is taken when the click starts the cast (0x441c00: the cost
`T16` through the equipment's MP cut, refused if short).

**Confirmed in OpenSF:** MP is spent when the right click
starts the cast (`0x441c00`) for all spells, pre-checked for Heal (`hp < max_hp`),
Transport (`parent_id != here`), and Explosion (`partner.active`); Heal plays
effect 21020 (`11000060`) at height 0 (2026-12-11: the record passes 0; it was drawn at 200) and sound `0x11` on the blow frame
(`0x43ca60`). F1 to F8 pick the spell a right click casts and F9 the plain attack (the shipped manual, `manual/shortcut.html`; OpenSF binds exactly those).

effect 21020 (`11000060`) at height 200 and sound `0x11` on the blow frame
(`0x43ca60`). F1 to F8 pick the spell a right click casts and F9 the plain attack (the shipped manual, `manual/shortcut.html`; OpenSF binds exactly those).
(The "MP comes back 1 point every 1.5 s" guess is gone: the original has no such regeneration,
see "Regeneration" below.)

### Transport's portal (confirmed unless noted)

- Cast (state 0x16, 0x43a260, anim 11 then 12): not in a town (a map whose
  `Scenario.Mct` parent_id is itself). The portal goes 500 units from the
  player along the axis nearer the aim (order -y, +y, -x, +x; the others
  tried if that spot's -80..79 box is blocked). One per player
  (0x48d768 + player × 0x6c); a new cast replaces it.
- Ends: the field spot, and the town's entry 100 (point 400 + player).
  Each end draws OPTION 10000020 (0x4201b0): its shared chart plays as a
  flare every 30..89 ticks (sound 0x33; the first after 1..90), sound 0x4f
  when it opens, and the four patterns of its `Pattern.njp` stand at the
  spot as map objects: `SetParam(slot, pattern i, palette -1, x, y,
  trans 1000, status 0x90, height, rect -50..50, r, g, b)`. Status 0x90 =
  0x10 (added to the screen) | 0x80 (ground layer 2, the `.Obl` underlay
  bit). Piece i starts at tick 7i with height 300 and colour 0, then each
  tick loses 50 of height (to 0) and gains 200 of colour (to 1000), so it
  drops in and lights up in 6 ticks. The tick counter runs once per
  drawn tick on whichever end is on screen. The field end draws only the
  started pieces, the town end all four (unstarted ones are unlit, so
  nothing shows). Another player's portal: palette 1 and a flare tinted
  (600, 1000, 600).
- Hover: with the pointer within 32 px of the end's foot, the owner's name
  over it: a box from (x − 3·len − 4, y − 34) to (x + 3·len + 1, y − 19)
  at opacity 800, the name at (x − 3·len, y − 32) in (0x90, 0x90, 0xFF)
  over a black copy at (+1, +1); len = bytes of the name, 6 px each.
- Entering (0x420970): the player's box against the end's -50..50 box.
  Field end → warp to the town, entry 100. Town end → warp back to the
  field spot (spawn -1, an exact position); the owner's return closes it.
  A flag per end keeps the arrival from bouncing until the player steps off.
- OpenSF: all of that, for its one player; the flare is an effect.
  Confirmed: `ShadowFlare0005` (`0x44b580`) does **not** serialize the Transport
  portal (`0x48d768`) in `.Ssv` saves, so `.Ssv` stays unchanged (`0` diffs).

### Cast and swing pace (confirmed)

- The player casts spell n in state 0x16 + n (n = the quick slot's spell
  index, 0 = Transport); the state plays chart 13 or 11 (by spell, see
  "Spells") and moves a frame counter each 30 Hz tick: frame = tick × pace,
  pace = T20[n][0] / 1000 × CAST[step], CAST = 0.6, 0.7, 0.8, 1.0, 1.15,
  1.3, 1.45, 1.6, 1.75, 1.9 (the doubles every cast state fills; not the
  swing's table), step = table 4 [cast speed / 32] + 1, clamped 0..9, and 0
  when overweight (0x450cd0, stat +0x2cc), or 9 in Increased-Power Mode
  (`+0x1554` is tested before the step is read). Table 20 holds 1000 for
  most spells, 600..900 for some and 1500 for Medusa.
- Once the frame passes the chart's end the state draws frame 0 of the
  next chart (14 or 12) and ends when frame ≥ length − 1 + hold, hold =
  int(10 / pace) (at least 1).
- A swing does the same without table 20: frame = tick × (0.6 + 0.1 ×
  step) with the attack speed step (0x450c60, stat +0x198); Increased-Power
  Mode forces step 9.
- OpenSF: all of that.

### Spells that stay on (confirmed unless noted)

Each one is switched on by a cast and off by casting it again. Moon, Berserker, the two shields and Counter Burst all drop when MP reaches 0. The help texts (tables 607–620) agree with what the code does:

| spell | effect |
|---|---|
| 7 Moon | The companion's values rise by table 200 rows 1–13 percent at the cast level. Row 0 (-30…) drains MP. |
| 8 Berserker | Table 201 on the player (rows 1–12: attack values up, defense down). Row 0 drains MP. |
| 9 Energy Shield | Every hit of a kind other than 3 (blows, arrows, trap jets; not spells) comes off MP instead of HP, whole, with the overflow lost. The player's defense against such a hit is multiplied by `T17[9]` % (33 % at level 1). |
| 18 Magic Shield | Damage of kind 3 (spells only; arrows and traps go through the Energy Shield) is cut by `T17[18]` % (25–36). Each one costs `T16[18]` MP. |
| 19 Counter Burst | A melee blow sends `T17[19]` % (50–270) of its damage back to the striker (half against rank-100 bosses). Each one costs `T16[19]` MP. |
| 20 Explosion | The companion jumps and blasts at the clicked point (see "The companion's Explosion"). `T17[20]` is 0. |

The drain is computed every third tick. Each step adds `max MP × row 0 / 100` to an accumulator, and every whole 100 in the accumulator is one MP point. The engine also adds the equipment's MP regeneration percentage to the same step.

**In OpenSF:**
- Counter Burst adds the equipment's reflect percentage to the spell's, as the engine does (`0x443cb0`, step 4: `0x44f7a0` plus `T17[0x13]`).
- Berserker's and Moon's drains run in `game_tick_begin`, once per logic tick every third tick, as the player's own upkeep (`0x44386x`).

## The storage window (confirmed unless noted)

`STORAGE 0` toggles the item window, `STORAGE n` (n ≠ 0) the storage window
(left half; it closes the other left-half windows). Its art is `Status.njp`
14 (top, with the grid's first rows) and 15 (drawn 200 lower). From the
engine's click handler: ten tabs 24 px wide from x 24, y 41–64; CLOSE at
272–295 × 40–55; the grid of 32 px cells from (16, 72), 9 × 10. A tab can be
picked only when its `EXSTRGn` is set; clicking outside the window closes it.
A left click lifts or puts down an item like the backpack's (gold piles merge
up to 10000; the handler is 0x447ca0). A **right click on a gold pile** with
the hand empty opens the amount box (below); on a consumable it uses it, as the
backpack's right click does (0x44a240; the item is spent when a gauge or the
alignment moved), and on anything else it does nothing (0x44a9f0, 0x44ab60). Gold is never a number here: the stored gold is the
piles in the list, shown as icons, with the pile's tooltip (`Amount of Gold`).
There is no deposit or withdraw button and no stored-gold counter; the
player's gold stays the backpack's piles alone.

### The gold amount box (confirmed unless noted)

One routine (0x441ab0) opens it for the three lists a pile can sit in: the
backpack (right click in the item window, 0x44a6f0), the warehouse (0x44a9f0)
and the open storage tab (0x44ab60). It only opens with the hand empty; it
remembers the pile and which list it came from.

- Box: the engine's text box (0x456550, drawn by 0x456bb0, keys 0x4581c0) at
  the cursor - 24 px both ways, 48 wide and font height + 8 = 20 high, font
  1 (6 x 12). Black fill at opacity 800 (no frame, no shadow); the text at
  box + 4 in (224, 224, 128); a 6 x 12 caret cell of (128, 128, 128) at
  opacity 500 at box + 4 + 6 x caret. It starts holding the pile's amount
  (`%d`), the caret after the last digit.
- Input: any character from 0x20 while the text is shorter than
  `(48 - 8) / 6 - 1 = 5` (so up to 99999; a full pile, "10000", has to lose a
  digit before it takes another), Backspace, Delete, Left, Right, Home, End.
  Enter with text answers; Esc closes it with no answer. While it is open the
  clicks of the game are skipped (0x4429b0 returns before any of them).
- Answer (0x4429b0): the text must be all digits (an empty text does not even
  answer) and its value above 0. A value **below the pile** makes a new gold
  item (category 4, id 0) with that amount, in the hand, and takes it off
  the pile; a value **equal** to the pile takes the whole pile out of its list
  into the hand; a value **above** it does nothing. Sound `0x55` plays when
  the hand took gold. The hand's gold is then placed like any held item
  (backpack, warehouse or storage cell; cells that hold gold merge). The
  box closes in every case.
- Caret (confirmed, 0x456bb0): the draw has no timer and nothing in 0x4581c0 or its
  owners toggles the box's caret flag, so the cell is drawn on every frame the box has
  one (the gold box and the character-select name box no longer blink).
- Confirmed: the `0x403` / `0x405` messages it posts on opening and closing (`0x405` then `0x403`)
  are the window procedure's IME switches (`0x402d..`: `0x402` / `0x403` re-attach / detach the
  input context with `ImmAssociateContext`, `0x404` / `0x405` open / close it with `ImmSetOpenStatus`); the same pair is posted at
  every scenario change; OpenSF's SDL text-input start and stop stand in for them. Enter acts on the pile
  pointer stored when the box opened (`0x443300..0x4433f0`) without checking it. The box's state is the player's word `+0x404` (set to 1 by the two openers `0x441970` and `0x441ab0`; cleared by
  the constructor, by the release `0x440d00` and by `0x4530c0`). Confirmed: it closes only on Enter / the answer, on a scenario
  reset or destroy, and when `0x4530c0` makes a balloon while the global text box is active; closing the window under it or
  changing the game state does not close it. OpenSF's extra checks (pile still there on Enter, Esc cancels) are its own.
- OpenSF: `src/platform/sdl3/play_ui.c` (`gold_prompt_*`), the loop in
  `sfplay.c` routes keys and text to it. Headless: `--crop-ops` takes
  `y<n>` (right click gold pile n), `z<amount>` (type it), `j0` / `j1` (Enter,
  Esc), e.g. `--crop-store --crop-ops "k16,y16,z300"` draws the box over the
  storage window.

**Storage window icons (confirmed): strip 0x49 is the window, 0x4a the locked tab, `0x55 + t` the selected tab t and `0x4b + t` every other tab; there is no CLOSE hover pattern.** (Confirmed 2026-12-10: 0x44a240 is the
consumable use, so the earlier guess that a right click moves a stored item to
the backpack was wrong and is gone.) Stored gold is kept in the
save and shown as piles with their tooltip. `CHECKITEM` and `DELETEITEM`
ignore stored items. Double-left-click on a held pile in the storage window
deposits it into the backpack gold (an OpenSF addition behind "Double Click
on Items", off by default; the engine has no such click).

## The companion (`Character/PARTNER`, tables 60 and 800+)

Code: `src/core/partner.c`, `src/core/partner_ai.c`, wired in `src/platform/sdl3/play_game.c`.

**Confirmed (engine and data):**
- `RKC_RPG_AICONTROL.dll` only evaluates `Control.aid` lists for enemies; companion AI is hardcoded directly in `ShadowFlare.exe` (`0x45f410..0x462980`).
- Table 60 has one row per companion. Column 0 is the name and column 1 the `Character/PARTNER` folder: 0 is the dog (Kerberos, Gravity, Dune and Fang), 1 Harley, 2 Hawk. Columns 2–4 are an RGB tint in permille, which tells the four dogs apart. Column 5 (`flags[0]`) is unused in AI; column 6 (`flags[1]`) enables voice/bark SFX (`1` for dogs and Harley, `0` for Hawk).
- **Companion gear (confirmed, `0x4138b0`, 2026-12-10):** before Moon, the nine worn items' *Companion* options (item option triples 30..38: HP, Attack, Hit Rate, Defense, Evasion Rate, Magical Attack, Magical Hit Rate, Magical Defense, Magical Evasion Rate) are added to the companion's HP max, attack, hit, defense, evasion, magic attack, magic hit, magic defense and magic evasion, and each of the nine is raised to at least 1. The player's own bonuses play no part (OpenSF added them until this fix: `sf_pstat_companion_gear`). A broken weapon or armour gives nothing; a shield is ignored under a two-hander.
- Table `800 + companion` holds its growth. Rows 0–12 are summed over columns 0 … level−1 (then scaled by Table 200 rows 1–13 when Moon is active; speeds clamped 0–255, combat stats ≥ 1), rows 13–17 are read at column level−1, and row 18 is the kill/EXP threshold per level:
  - Row 0: attack speed (96/128/160 → `attack_speed / 128.0` CAF frames/tick).
  - Row 1: walk speed (`walk_speed / 5` world units/tick).
  - Row 2: run speed (`run_speed / 5` world units/tick).
  - Row 3: HP max.
  - Row 5: Attack; Row 6: Hit; Row 7: Defense; Row 8: Evasion.
  - Row 9: Magic Attack; Row 10: Magic Defense; Row 11: Magic Hit; Row 12: Magic Evasion.
  - Row 13: Attack element (`0, 3, 4, 5, 2, 2` for companions 0..5).
  - Rows 14–16: Leap attack stagger chance, stagger time, and knockback.
  - Row 17: Leap AoE box width/height (`900/600/800/500`).
  - Row 18: Kills/EXP required per level (`100/150/400`).
- The engine adds to the 9 combat slots (HP max, Attack, Defense, Hit, Evasion, M.Attack, M.Defense, M.Hit, M.Evasion) the bonuses of every item the **player** wears, clamping each ≥ 1.
- The companion is character `16000000 + player number`, with body box `{-80, -80, 79, 79}`. All range checks use edge-to-edge axis-aligned box gap (`sf_ai_gap`).
- Animations (`Character/PARTNER/<folder>/Animation.Caf`):
  - `0` idle (dirs 0–7)
  - `1` walk (dirs 0–7)
  - `2` run (dirs 0–7)
  - `3` hurt/stagger (dirs 0–7)
  - `4` die (chart 8)
  - `5` attack (dirs 0–7; `0x400` cell triggers voice SFX `0x5f`, `0x40` triggers melee strike within gap `159` + SFX `0x2c` + sparks `21000..21003`)
  - `6` leap/explosion windup (chart 8, 15 frames)
  - `7` leap/explosion land & respawn (chart 8, 33/38 frames; `0x40` cell triggers SFX `0x2e` + Leap AoE within `±row17 / 2`)
  - `9` idle bark (dirs 0–7; triggered at `180` idle ticks with SFX `0x58` if `flags[1] != 0`, resets at `210`)
- Companion AI state machine (`1`–`10`):
  - Teleport leash: if gap to player ≥ `4000`, teleports beside the player (trying `±150` walkable spot).
  - Follow orbit (no active order): gap `< 160` is idle; leaving `< 160` waits `5` ticks before walking (`< 600`) or running (`≥ 600`) toward the player, stopping at gap `≤ 159`.
  - Auto-engage (`!passive`): if player-to-partner gap `< 1200` and nearest live enemy within gap `1200` exists, enters combat order (`2`), chases (`gap ≤ 150`), and attacks (`159` hit scan); breaks off if passive or player-to-partner gap ≥ `1500`.
  - **A game starts with the companion INACTIVE** (confirmed by running the original: the HUD shows INACTIVE after the load; the player object's constructor sets `+0x15a0 = 1` and no save field holds it); SPACE or the HUD click toggles it. OpenSF starts passive.
  - Passive mode (`SPACE` or HUD click): clears active order, disables auto-aggro, makes companion untargetable, and regenerates `hp_max / 1000` HP per 33 ms tick (with remainder).
  - **Damage & stun (confirmed formulas)**: enemy → companion and companion → enemy use `(rand() % 3 + 9) × attack × elem_mult / 100 − defense`, where `elem_mult` is `10–13` if opposing, `7–10` if equal, else `10`. Non-lethal blows stagger (`state 5`, anim `3`) with knockback; at `0` HP (`state 6`), `SF_PS_COMPANION_DOWN` counts down `900` ticks (or `600` with misc item `98000002`) before respawning at the player in `state 8` (anim `7` chart `8`) at full HP.
  - **What hits it (2026-12-10, from `0x45e1e0`, `0x45f9f0`, `0x412a40`, `0x413e00`; confirmed)**:
    - *Who can be hit.* Every option object (missile, spell effect, trap jet) carries target flags (creation struct `+0x10`): bit 1 players, bit 2 kind 5 = the companion, 4 enemies, `0x10` breakable objects. An enemy's blow, missile and spell (`0x45a2f0` for a blow and a missile, `0x45ac90` for a spell) and a script trap (`CREATEOPTIONANGLE`) all pass `0x13` (players, the companion, breakables), so the companion is a target of everything enemies throw, not only of what is aimed at it. A body counts when its HP (`+0xfc`) is above 0 and its owner's INACTIVE flag (`+0x15a0`) is 0; an INACTIVE companion is invisible to shots as well as to enemy AI. When a shot's box touches several bodies, a strike-all object (`+0x98 = 1`) hits each and the others hit only the **nearest** to the shot's own position (player or companion); a piercing one notes each body once.
    - *Hit roll.* `0x413e00(hit, evasion)`: `rand() % 100 < clamp(hit − evasion, 20, 98)`. Against the companion the evasion is `+0x10c` (table row 8) for blows of kind 0 (melee, enemy missiles, traps) and `+0x11c` (row 12, magic evasion) for kind 3 (spells). A trap's hit rate is 9999 (so 98 %); a spell's is table 18 + the slot's `m_hit`; a melee blow's or a missile's is the slot's `hit`.
    - *Damage* (`0x412a40`, attacker kind 2 on target kind 1): `(rand() % 3 + 9) × attack × mult / 100 − defense`, at least 1, where `mult` is rolled first: `10 + rand() % 4` if the attack's element is the opposite (`^ 1`) of the companion's (table `800+k` row 13), `7 + rand() % 4` if it is the same, else 10. The defense is row 7 (`+0x108`) for kind 0 and row 10 (`+0x118`, magic defense) for a spell. The attack's element (`+0x80`) is the enemy's own for a melee blow or missile, the spell's table-19 element for a spell, and −1 for a trap. An attack of 0 or less deals nothing. No shield, armour or reflect applies to the companion. A fixed-damage record (a script trap with word `0x25` = 1) is answered by `0x412a40` with its attack as it is: no formula and no rand draw (OpenSF: `--test-partner-hit trapfixed`).
    - *Ignored states.* In states 7 (leap), 8 (respawn) and 10 (explosion), or at 0 HP, `0x45f9f0` returns at once: a missile still ends on it (the touch is counted before) but nothing is dealt. During the dash (state 9) it does hurt it.
    - *Result.* The HP lowers (only on the machine that owns it); at 0 it becomes state 6 (knocked out, see above). Else the stagger (table 25 at `damage × 50 / hp_max`, row cap 49, or the attack's own chance/time words `+0xa4`/`+0xac`; `+0xa8`/`+0xb0` bonuses): `rand() % 100 < chance`, time at least 1, cut to 15 unless the attack holds (`+0xa0`). A spell reads chance, time and hold from its tables 70..78 **at the companion's element** (`+0x...` arrays indexed by it), where the player's slot depends on its affinity. When the attack's element is the opposite of the companion's, table 24 row 5 (a fixed level 6) adds to chance and time. The push starts after the attack's delay (word `0x4c`) and runs `(time − t) × 120 / time` a tick unless the attack holds. A pushing stagger (no hold) turns the companion to face the attacker (so it is pushed away backwards); a held one keeps its facing (OpenSF had it the other way round until 2026-12-10). It has no worn-item resistances (`0x450d90` does not apply). Ice spells (attack word 3 = 1) put the ice effects 21015..21018 on it and play sound `0x77`; Medusa's stone (word 3 = 2) freezes the stagger on frame 0 and blocks a second stagger.
    - *Effects and sounds.* After a landed hit the attack's body effects play on the companion: word `0x22` (a melee blow's sparks `21000 + rand() % 4`, rolled when the blow object is made; a missile's by its kind, `21007 + rand() % 3` for the arrow `OPTION 0`; a spell's hit effect) and word `0x4a`; with word `0x48` set, a 20 % extra spark. A miss spawns effect `0x4e2c` (20012) on it.
    - *Enemy blows on it (the melee state, 0x45a2f0).* The enemy picks player or companion as its target; a blow that reaches the companion rolls `0x413e00(hit[slot], +0x10c)` and then calls the same hit function, then plays sound 6 of its own bank.
  - **OpenSF** (`game_partner_struck`, `game_shot_on_partner`, `game_enemy_hits_partner`, core `sf_combat_stagger_partner`): all of the above except what is listed under "Remaining differences". `sfplay --test-partner-hit melee|bolt|spell:N|trap|trapfixed [TRIALS]` (with `--crop OUT`, offscreen) lets an enemy hit the companion TRIALS times and prints HP, stagger and knock-out; the last trial starts at 1 HP.
- Any kill while it is out counts toward its experience (`sf_pstat_companion_kill`). Its own kills give the player no experience and do not count toward class.

**Remaining differences in OpenSF:**
- `HEALLIFE` (healers, `0x430f80` op 7; confirmed) sets the player's HP to maximum and the companion's HP to maximum only while it is above 0: a knocked-out companion is not revived by it, only by the respawn countdown (`SF_PS_COMPANION_DOWN`, `0x45xxxx` AI); Moon also refills its HP.
- Destructible scenery (the "Enemy Hole", `+0xec`) and levers (`+0xe8`) are modelled; see "Destructible scenery and levers" below. (`+0xe8` is not a "breakable" flag: it marks levers.)
- **The companion's own blow (✔ 2026-12-10, `0x45fff0`, `0x453fa0`, `0x4541c0`):** at the strike cell (0x40) it takes the nearest enemy within gap 159 whose octant from it is **exactly its facing**, alive, whose SHOW (`100000000 + id`) and MEAN (`300000000 + id`) entries are not both 0 (a missing entry counts as non-zero), and targetable (bit 31 of `+8`: MEAN not 0 and its ELIV entry not 0). A cell with 0x400 plays clip 0x5f. A hit plays clip **0x2c** (nothing else: the 0x13/0x17 of the player's blow are not the companion's); a miss shows the miss effect 20012 (`OPTION 11000011`, the "MISS" text; ✔ 2026-12-10, see "The miss text" below) and plays nothing. The companion's auto-engage (`0x453e50`) uses the same SHOW/MEAN filter. `--crop X --test-sector` checks the sector.
- **Extra spark (✔ 2026-12-10, `0x459690`):** a hit on an enemy with a character, from an attack whose word `0x48` is set (the player's weapon blows, bolts, Hunter shot and unarmed blow, Earth Spears, Sonic Blade, an enemy's melee blow, the companion's blow; not the other spells, the leap, the explosion **or the dash**: its record sets word `0x48` to 0, read from the disassembly of `0x460a00` on 2026-12-10, the earlier note was wrong), adds 20 % of the time an effect `0x5213 + rand % 2` (21011 / 21012, `OPTION 11000024` / `11000025`) on the body. The five blood effects 20013 (`OPTION 11000012`, own handler in `0x429ec0`) and sound 0x3d need the attack's word `0x27`, which only the player's weapon blows set, from the option 24/25 "absorption" roll (`0x44f990`); ✔ 2026-12-10, see "The blood burst" at the end of this file.
- Not done for the companion: the 20 % extra spark of word `0x48`, the second body effect (word `0x4a`) of enemy missiles, the stone mark's frozen frame and grey draw (a Medusa hit staggers and pushes it like any other), a stagger that interrupts the dash (OpenSF ignores it in state 9; the engine lets it through), the push delay of word `0x4c` (always 0 in the data), and the engine's `+0x228` flag set after a hit (unknown use). The partner's 'hit' sound is OpenSF's usual `0x15` (melee), or the object's own (`+0x1dc`).
- Found while reading and fixed for the player too: enemy missiles use the physical evasion (not the magic one), and a trap's 9999 hit rate rolls (98 %) instead of never missing. Not touched: for a trap or any attack of element −1, the original's player formula (`0x412a40`, attacker 2 on target 0) indexes the elemental-resistance table with the player's magic defense (`param_2[element + 5]` with element −1); OpenSF keeps the plain defense: the core function is `sf_combat_trap_hits_player` (written 2026-12-11, takes the player's magic defense; with a magic defense above 10 the table lookup returns -1 and the damage goes UP by defense / 10), the call site is the trap branch of `game_shot_roll` and waits in `docs/re/guess-fixes-pending.md`.

**Audit 2026-12-11 (round 4; confirmed from the disassembly, now in OpenSF):**
- *Enemy hit shake (`+0x338`).* A 4-tick counter: set to 4 when 0 at the end of a landed hit (killing blows too), decremented every tick after the state's draw. The body is drawn at `(+10, -10)` while the value is odd and `(-10, +10)` when even or 0, in every state, so an enemy at rest is drawn at `(-10, +10)`. The player's `+0x1588` works the same way; the player's blows have no shake of their own.
- *Extra spark (`0x459690`).* Rolled before the death check, so a killing blow rolls it too: `rand % 100 < 20`, then the chart `rand % 8`, then the effect `21011 + rand % 2` (the chart is drawn before the id).
- *Reflect counter-hit (`0x443cb0`).* Existed already; it also rolls the word-`0x48` extra spark on the enemy.
- *Hunter volley (state 0x15, `0x438a90`; kind 9000 is this volley, not a Warrior meteor).* Its record's word `0x22` is the fixed 20006; no spark draw, only the absorption roll. The volley path returns before `0x437fe0` sets the hold-fire latch `+0x1620`, so a volley does not set it.
- *Companion status balloon (`0x4507a0`, via TAB + click type 5).* No sound; a new status balloon replaces an older one.
- *Walker probes (`0x454930`).* The probe tables branch on the sign of the tried step (clamped, truncated) against the body, not of the direction to the aim; a step truncating to 0 on an axis is level there.
- *Transport (`0x466460`).* Refused when Mct `tail[1]` is 0 (also when there is no Mct).
- Checked equal with no change: Increased-Power walk step 26 (run 53), T(33) columns 5/6 as the shop grid hint, one shared underlay pass with class precedence 0x20 -> 3, 0x80 -> 2, 0x100 -> 1, spawn key `+0x454` (single player: the player's own number). Unverified: with no matching spawn the original keeps the old position, OpenSF takes spawn 0; the volley's damage word is the raw `+0x1b4` (no minimum of 1) and its target gather order and overlap test differ slightly.

### Orders (TAB + click; confirmed unless noted)

Sources: `ShadowFlare.exe` `0x448aa0`, `0x448b50` (TAB + L), `0x4490b0` (TAB + R), `0x45f670..0x4627d0`, `0x4507a0`.

- TAB + L-click:
  - ENEMY (kind 2): order `3` (Leap Strike, `state 7`), plays windup anim `6` (chart 8, 15 frames), SFX `0x2d`, teleports to live enemy (if still alive), plays anim `7` (chart 8), and strikes all enemies within `±leap_aoe / 2` on the `0x40` cell (`45`-tick order cooldown).
  - Ground (no pick hit): order `3` (Leap) to the clicked walkable world coordinate.
  - ITEM on the ground (kind 3): order `1` (Fetch, `0x4624e0`), runs to the item (`run_speed / 5`) and picks it up within gap `150`, aborting if player gap ≥ `4000`.
  - COMPANION (kind 5): if player is within reach (`300`) and companion is in `state 2` (idle, no order, no target), opens its `TALKPARTNERSTATUS` sheet (`0x4507a0`).
  - PEOPLE (kind 1): nothing.
  - Scenery with `+0xec` is picked as the enemy behind it, so it is an ENEMY order (leap at the hole). Scenery with `+0xec = -1` and `+0xe8 = 1` (a lever): order `3` (Leap) to the object's position, and the landing operates it (`0x448b50`; "Destructible scenery and levers").
- TAB + R-click (`0x448aa0` walks the objects under the cursor and calls `0x4490b0` for each; confirmed 2026-12-10):
  - Only an **enemy** (kind 2) under the cursor gives an order; a click on the ground or on anything else does nothing (OpenSF used to dash at the ground point until 2026-12-10). The target is the enemy's position at the click.
  - Order `5` (Dash, `state 9`) toward the enemy if the box gap between the companion and the player (`0x453a40`, the same gap the follow logic uses) is `< 160` and the companion is not already in state 9 (`order_cd` is checked by the order handler `0x4627b0`, which then sets the 45-tick cooldown). The follow logic parks the companion at gap `<= 159` when it has caught up, so the dash works from rest and not while it trails (gap 160..599) or fights far away. Companion INACTIVE does not block it. Anim: the dash draws **anim 2**, the same sheet as the run (state 4), with a frame step of 1,2,3 then 5 per tick (the run: 1 per tick). The order runs once the state is not busy (an attack in progress finishes first); the dash lasts `29` ticks (`0..9` windup in place, `10..28` charge at `30 + 8*(t-10)` u/tick), checking hits every 4 ticks in `±152` with a `5`-tick hitstop (`45`-tick order cooldown).
- Orders `3`, `5`, and `6` cannot be issued while `order_cd > 0` (`45` ticks) or while already executing `state 7`, `9`, or `10`.

**Which sheet the companion draws when (corrected 2026-12-16 from `0x45ff50`, `0x460b4f` and captures of the original; confirmed).** State 3 (walk) draws anim 1; state 4 (run: the follow from gap 600, the return, the fetch and combat approach) and state 9 (dash) draw **anim 2**. Anim 2's white speed streak is a layer of its own (layer 2, added), and the companion's object has a table of layers shown (`+0x3c`). `0x45ff50`, run after the state function every tick, clears the entry of layer 2; only the dash sets it, on its ticks 18..28 and not during a hit's pause. So a companion that runs shows **no streak**, and a dash shows it only in its second half. The earlier note here ("the streak on a returning dog is what the original shows too") was wrong, and the switch Companion Streak Only on Dash, which drew the walk sheet instead, is gone (27th number of `opensf-video.cfg`'s second line: unused, written 0). The Hawk's anims 5, 6 and 7 have a layer 2 as well, hidden by the same rule. `sfplay --crop OUT --test-partner follow GAMEDIR 00000001` checks it.

## Destructible scenery and levers (`+0xec`, `+0xe8`) — confirmed unless noted

Sources: ShadowFlare.exe `0x40ee70` (name tag), `0x416bb0` (Check Targets),
`0x448b50` (TAB + L), `0x449240` / `0x449a40` (the click on an object, left and
right), `0x460420` and `0x460a00` (the companion's Leap landing), `0x461c40`
(its Explosion), `0x467780` /
`0x467790` (getters); `Scenario.Mct` and `Scenario.Scs` of the shipped game.

**What the two fields are.** Both belong to the scenery's `Scenario.Mct` entry
(the engine copies them verbatim at `+0xe8` and `+0xec` with the opacity and
blend words, in file order: `tail[1]`, `tail[2]`). Neither is "breakable" and
neither is a hit-point count: the entry has no hit points, and none of the code paths above reads any from scenery.

- `+0xec` (`linked_enemy`, `-1` = none): the scenery **stands in for an enemy**.
  Everywhere the engine looks an object up from a pick or a hit box, a kind-0
  (OBJ.) object with `+0xec != -1` is replaced by the object numbered
  `14000000 + value` (an enemy's number, as in scripts' `[ENEMYDEAD 14030000]`)
  before anything else is decided: the click (`0x449240`, `0x449a40`,
  `0x448b50`), the name tag with its HP fill (`0x40ee70`: the enemy's name and
  HP are shown), the companion's Leap landing (`0x460420`, `0x460a00`) and
  Explosion (`0x461c40`), and the pick box colour (`0x416bb0`: red). If that
  enemy is not found the scenery stays what it was.
- `+0xe8` (`partner_use`): 1 marks a **lever the companion may operate**. It
  only matters when `+0xec == -1`.

**The enemy behind it.** In every scenario that uses `+0xec` (00010003,
00010005, 01000002, 01020001, 01030000/1, 01050000/1: 24 holes in all; the
values 30000, 30100, ... are ids of the same file's enemies) the target is an
"Enemy Hole": an enemy entry with `char_id = -1` (no `Character/ENEMY` folder,
so nothing to draw), `show = 0`, `mean = 1`, a body box about
`(-225, -286)..(245, 354)` around its position, and a normal stat block: HP
600 (Dusty Ruins) up to 3000 (01050000/1), defense 50..120, element 0, rank 1,
experience 50, a drop table (20 in 00010003) and gold 100%. Its `Control.aid`
list (`敵の巣`) has one action: wait. So it never moves or attacks; it is hit
like any enemy: the player's blows, missiles and spells (kind-2 objects with
HP above 0 in the hit boxes, `0x45e1e0`) and the companion's blows.

**What happens when it breaks.** Nothing is special in the engine: it is an
enemy death. Experience, drops and gold come from its stat block as for any
enemy, and the script's `[ENEMYDEAD 14030000]` block does the rest: plays the
sound, `SETINACTIVE`s the pieces of scenery (the intact hole `30000..30004`,
`30006..30010`) and shows the rubble (`30011..30014`) through net flags. The
`[EXECFUNCTION]` block keeps a goblin spawner running while `ELIV30000 = 1`
(`CHECKENEMYDEAD`, `RESSURECT`) and stops when it dies. No collision change
is made by the engine; whatever `EXST` the scripts flip applies.

**The lever.** A TAB + L-click on a kind-0 object with `+0xec == -1` and
`+0xe8 == 1` sets the companion's order 3 (Leap) with the object's id and
position (`0x448b50`; not while it is in state 7, 9 or 10, and only if the
path test `0x4145b0` passes). On the Leap's landing (`0x460420`, `0x460a00`)
every such object inside the landing box is operated: the engine runs its
[CHECK] block (`0x4308c0`, the same call the player's click makes) as the
player who owns the companion. The operation needs the owner's flag
`+0x2d0` bit 0 (the local player; always true in one-player games). The
shipped levers (model 3, ids 40000, 40002, ...: the pairs that flip with
`[CHECKNET]`) all have `+0xe8 = 1` and `+0xec = -1`.

**OpenSF** (`src/core/mct.c`: `sf_mct_enemy_find`, `sf_mct_obj_enemy`;
`play_world.c`: `world_place_hole`; `play_ui.c`: `find_hover`):
- bodiless enemies (`char_id < 0`) are always placed (in the last slots of
  the 32), never drawn or ticked, take blows through their body box (the
  distance of a blow is the edge-to-edge gap between the player's box and the entry's box, `0x441580` ->
  `0x4143c0`, at most the reach `+0x3f4` = 159: confirmed, the engine's own rule for the player's melee)
  and never stagger (they have
  no chart);
- scenery with `+0xec` is picked as that enemy: click (player attack, walk up
  to it), name tag, right-click spells, TAB orders, red Check Targets box;
- the companion's Leap landing also operates levers in reach.

Not done:
- The player's blow reach is the engine's rule (confirmed: `0x4415b0` / `0x441720` pick a living, selectable enemy
  whose gap `0x441580` is within 159 and whose octant from the player is the facing or one off it; `game_blow_targets`
  implements it), so a hole is hit from the same place as in the game; the old note of "260 from the feet" is gone.
- Saving: the hole's death is not stored by OpenSF (nor, as far as the format
  shows, for any enemy): the net flags the script sets (the rubble and the
  hidden pieces) are saved with the other flags. What the original does on
  load for a hole whose flags say "destroyed" was not studied.
- `mean` / `show` of the Enemy Hole entry themselves are not modelled for
  enemies (the companion's auto-engage test in the engine looks for the
  screen-object `100000000 + id` (SHOW) or `300000000 + id` (MEAN) of the
  enemy, `0x4541c0`; a hole has MEAN, so it is a target).
- The sparks (`21000 + rand % 4`) the engine plays on the enemy hit by the
  companion's leap are played by OpenSF as well, on the hole's centre.

## Scenario effects and traps

Code: `game_effect` and `game_trap` in `sfplay`. Test: `--crop-trap N` runs the scripts and missiles for N ticks, with the player standing in the first jet.

**Confirmed (executor and data):**
- `CREATEEFFECT id x y h dir a b` and `CREATEEFFECTCHAR id c` play an effect.
- Effect ids map to `OPTION` folders through a switch in the engine:

  | id | folder | id | folder | id | folder |
  |---|---|---|---|---|---|
  | 20000 | 10000011 | 20001 | 10000001 | 20005 | 11000003 |
  | 20006 | 11000004 | 20007 | 11000005 | 20008 | 11000006 |
  | 20009 | 11000007 | 20010 | 11000008 | 20011 | 11000010 |
  | 20014 | 11000013 | 20015 | 11000014 | 20016 | 11000015 |
  | 20017 | 11000016 | 20018 | 10000020 | 21000 | 11000000 |

  20002–20004, 20012, 20013 and 10000+ have handlers of their own.
- `CREATEEFFECT effect x y height dir a b` (`0x430f80` op 36, operands read in full): the creation record
  gets effect = op 0, position (op 1, op 2), height = op 3 (record dword 9), facing = op 4 (below 0 → 8,
  the shared chart) and the rectangle `(0, 0, op 5, op 6)` (dwords `0x14..0x17`); no attack record. The
  consumers of the height and of the rectangle are confirmed: only effect 20009's handler uses them (height, and the rectangle as a point box), and
  the shipped scripts use only 20009 (they pass 150 and `(1, 1)` / `(-1, -1)` with facing 1/3/5/7).
- `CREATEOPTIONANGLE` (14 operands, op 30, every operand now mapped) queues an `OPTION` object through
  `0x42fdc0` with a 37-word attack record (docs/re/r2-structs.md) of attacker class 2, life field 9999:

  | operand | goes to |
  |---|---|
  | 0, 1 | x, y |
  | 2 | the OPTION object (shot kind); 0 also means the hit effect is `21007 + rand % 3`, else `21000 + rand % 4` (record word `0x22`) |
  | 3 | angle in degrees, times `0.01745328888888889` (not exactly pi/180) |
  | 4 | the shot's **speed** (record `+0x20`, creation word `+0x48`, the option object's step: `0x45e1e0` moves it to start + heading x `[0x46]` x n); 80 in the boss turrets, 0 for jets (confirmed, traps10) |
  | 6 | the shot's **draw height** (record `+0x24`, creation word `+0x54`), 350 for every shooter, as a bolt's (confirmed, traps10; OpenSF used it as the speed before) |

  | 4 | the shot's speed, units a tick (queue `+0x20` -> creation struct `+0x48` -> option `+0x118`; 100 in 00010003) |
  | 6 | the shot's height (queue `+0x24` -> creation `+0x54` -> option `+0x124`, the vertical offset; 350 for every shooter) |
  | 5 | attack power (word 4) |
  | 7 | distance of the start point from (x, y) along the angle, each component truncated, y up on screen |
  | 8 | facing (below 0 → 8) |
  | 9 | non-zero: word `0x25`, the power is the damage as it stands (no roll, no defense) |
  | 10, 11, 12 | stagger chance (word `0x29`), time (`0x2b`), hold (`0x28`); -1 = table 25 |
  | 13 | word `0x48` (20 % extra spark; not modelled) |

  **Script trap shots (field round 10, 2026-12-14; confirmed by running the original, `breakable` and `trap`).** The
  call `0x42fdc0` from the op (`0x433291..0x433316`) fills the queue record: op 2 `+0xc`, 0 `+0x10` (the position is
  the record's own point, `+0x48/+0x4c`, which `0x4140a0` made from (x, y), the angle and op 7), 0x13 `+0x18`, op 4
  `+0x20`, op 6 `+0x24`, the angle's double `+0x28/+0x2c`, the attack record `+0x64`. `0x42a300` copies them into the
  creation struct, which `0x45e1a0` copies whole to the option at `+0xd0`: op 4 lands on the speed `+0x118` and op 6 on
  the vertical offset `+0x124`. Kind 0 (`0x42a382`): box (-30, -30, 30, 30), life -1, clip 7, ends on walls and on a
  body; after creation `0x42a818` hides layers 2 and 3 of the OPTION `00000000` character (the flame and the ice), so
  the original draws a grey arrow, not the fire bolt (kind 7 the same; kind 4 shows layer 2, kind 5 layer 3). The
  shot, like every queued object, is built in the effects pass, so its first move is on the next tick; the same holds
  for the kind-2 jet, whose strike window (ages 5..30) starts a tick later than OpenSF had it (`trap`: the first
  jet hit in frame 117 in both now). Seen in `breakable` (00010003, turret 51004 at (83886, 2439), angle -111, speed
  100): the arrow flies about 100 units a tick and strikes the player at frame 43, OpenSF's fire bolt flew 350 a
  tick and struck at frame 36. OpenSF (`game_trap`): speed = op 4, height = op 6, layers 0 and 1 for kinds 0 and 7,
  `born_in_pass` for shots and jets.

  The record's hit rate (word `0x24`) is 9999 and the target flags are `0x13`.
- Kind 2, used by 363 of 372 commands, is a jet that stays on its spot:
  - Its box is a 120-wide, 360-long strip toward facing 1 (+x), 3 (−y), 5 (−x) or 7 (+y).
  - It lives for the frame count of its chart (`OPTION/00000002`, 40).
  - The engine sets 5 and 30 in two fields of its block.
- Kinds 0 and 3 (fire ball, bolt) are shooters: scripts fire them from a counter (every `T` ticks, `n` times, turning 45° a step).
- Op 5 resolves to 1–3 for jets (rising with dungeon depth) and to 10–40 for shooters.

**In OpenSF, and what the original does:**
- Op 5 is the attack power (confirmed: record word 4); the block's hit rate is 9999, which `0x413e00` turns into a 98 % chance (`clamp(hit - evasion, 20, 98)`; confirmed). With op 9 non-zero the damage is the power itself (confirmed: `0x412a40` returns word 4 when word `0x25` is 1), otherwise the enemy formula against the physical defense, except that the trap's element is -1, which makes the original index the elemental table with the player's magic defense (see "Remaining differences" in the companion section; `sf_combat_trap_hits_player` has the exact rule, OpenSF's trap call site still uses the plain one). The hit lands the stagger of ops 10..12 and the hit effect on the player's body.
- The record's target flags are 0x13 (confirmed): players, the companion and breakable scenery; OpenSF hurts the player and the companion.
- Jets (kind 2): `0x42a300` gives them a strike window of ticks 5 to 30 (the two fields set to 5 and 30). A jet strikes on every tick from 5 to 30 (confirmed: its "end on touch" and "note touched ids" words are 0, so it neither ends nor remembers who it hit) and is a strike-all object, hitting every body in its box on each of those ticks; OpenSF does the same.
- Effects play their chart once at x, y; the creation record's height and rectangle matter only for effect 20009 (the only id the shipped scripts use), where the handler sets the height and a point-sized box (confirmed).
- Kinds other than 2 are endless in the original (`0x42a300` sets life -1: they fly until a wall or a body, no 1800 limit; kind 2 lives for its chart's frames); OpenSF stops them at 1800: done (see `docs/re/guess-fixes-pending.md`). They hurt what the target flags 0x13 name.
- **First tick** (confirmed against the draw trace, traps10): op 30 only queues the record (`0x42fdc0`); the object is made by the effects pass (`0x42fd60`, after the object pass `0x429ce0`), so a kind-0 shot's first tick (its first strike, from its start point) is the tick after the command. OpenSF marks it `born_in_pass`. With the speed of op 6 (350) and no delay OpenSF's turret shots struck the player a tick early or where the original's never reached him (`boss_tower` frame 35 against 36, `boss_frost` 383 against 384, then 342 on a shot that flew 1840 units at 350 instead of 80). Trap jets (kind 2) were left as they are: `mage_cast1` and `female_mage`, whose `00000001` jets fire, agree on every draw.

## Rain and full-screen pictures (confirmed unless noted)

`SETTINGRAIN r g b n` (only for the local player) starts `n` streaks on the
next frame; scripts call it from an every-tick function (00000006 and
01000004 use 224,224,224 and 5). Each streak is screen-space:

| field | value |
|---|---|
| start | x = rand%1000 − 180, y = −30 |
| direction | 3π/2 − π/(10 + rand%10): down, leaning left |
| speed | 2000 + rand%1000; head = start + (ftol(cos a · d), −ftol(sin a · d)), d = speed·age/100 as an integer, a = 4.712388 − 3.141592 / (rand%10 + 10) |
| length | 5 + rand%10 px: a `DrawLine` (docs/re/dll-updib-dib.md) from the head to head + (ftol(cos a · len), −ftol(sin a · len)); five `rand()` draws per streak in the order x, speed, length, opacity, angle; the newest streak is drawn first |
| opacity | 300 + rand%701 per mille (0x2bd), colour r g b |
| end | dropped once the head reaches y ≥ 479 |

OpenSF widens the start range to the screen width plus 360 (a widescreen
adaptation; the same 1000 at 640) and has no cap on a batch either (confirmed, `0x41fe20`: it allocates one list node per streak up to `n`; `MAX_RAIN` is only OpenSF's storage).

`STARTVISUAL id` holds the world still and shows a picture full screen:
id 0 is `System/Common/Pattern/Waiting.njp` pattern 4 (the epilogue,
01000000 calls it); any other id is `VisualNN.njp`, one page per pattern.
Each page fades in from black over 120 ticks (colour strength tick·1000/120)
and ignores input until tick 300; after that a click or key turns the page,
and past the last one (or for id 0) closes it. A marker bobs at
(590 + 0/8/16, 440) while input is taken; the game draws it from a pattern
set not identified yet, OpenSF draws a plain arrow.

## The card game (`System/Game/Pattern/Card.Njp`; confirmed unless noted)

`STARTCARDGAME` opens a blackjack table against the house (a second call
while it is open only closes it), `GETCARDGAMERESULT v` stores the last
outcome (0 draw, 1 the player won, 2 the house won; it is not reset when a
new game starts) and `[ENDCARDGAME]` runs when the table closes. Chapter 1
never uses them; map 99000018 of the full game does (10000 gold a hand).
Checked against the original with difftest: the deal, HIT, a bust, the outcome.

- **Deck:** 52 cards, none dealt twice. A card is suit·65536 + rank (ace 1
  … king 13). A 53rd card (a joker that counts like an ace) exists in the
  code, but every call leaves it out.
- **Value:** faces count 10. Each ace counts 11 while the remaining aces still
  fit as 1s; over 21 is a bust.
- **Timing:** one step every 15 ticks. The deal goes house, player, house
  face down, player (ticks 15/30/45/60). HIT adds a card and a bust ends the
  game. STAND reveals the house, which draws until it reaches 17 or more.
  Clicks count only on the player's turn and between card flights.
- **Order:** the table is a window: it ticks when it is drawn, after the bar's
  sparks took their rand(). It lies under the bar. Table (65) and deck come
  first, then the frame (Status 119) over the deck's edge, the cards, the dealer
  (55, 56), the player (animation 9, facing 5, at 504, 320) and the companion
  (animation 0, facing 5, at 564, 340).
- **Outcome:** shown for 200 ticks; any left press shuts it. The higher total wins (a bust counts
  −1). On equal 21s, a two-card 21 beats a longer one.
- **Card.Njp patterns:** 0–51 faces (suit·13 + rank − 1), 53 back, 54 shadow,
  57 BLACKJACK, 58 BUST, 59/60 HIT/STAY, 61 WINNER, 62 LOSER, 66 the draw
  label, 64 label backing, 65 the table (576×336, at 32,40).
- **Layout (640×480):** house cards at (182 + 80i, 70), the player's at
  (158 + 80i, 210). From the fifth card on, the hand spreads over 240 px.
  The deck is 7 backs from x 562 to 502 at y 60. The buttons are at
  (230, 338) and (336, 338), 98×32.
- **OpenSF differences:** the world is held while the table is open. The original does **not** hold it (confirmed by absence: `0x48ce6c` is read only by the input gates of the player's step `0x443490`, the click handler and the view-mode word `0x416fb0`, never by the object managers' ticks), so enemies and people keep running under the table; left as OpenSF's choice because the table covers the whole view (`0x11`) and only the input paths, not the world, were audited.
  The deal, win and lose sounds (0x2C/0x40/0x41) are played since 2026-12-10 (clip `0x2c` on each of the four first deals and
  on the player's hit, `0x40` for a player's win, `0x41` for the house's; the house's own draws make no sound in the code read); the two characters the
  game animates beside the table are left out. `--crop-card TICKS HITS`
  plays a hand headless.

## Network play (`RKC_NETWORK.dll`; transport confirmed, messages not decoded)

**Transport.**
- Plain TCP (`socket(AF_INET, SOCK_STREAM)`), port 12648 (0x3168, fixed in the
  server's constructor).
- The host runs `RKC_NETWORK_SERVER::Initialize(3, 3, …)` and accepts up to
  three clients.
- A client gives up connecting after 120 s.

**Framing.** Both directions use the same frame, all little-endian:

```
u32 length                      bytes that follow
then records until the length is used up:
  u32 id                        the sender's running packet serial
  u32 size                      payload bytes
  u32 info                      message type (InfoID)
  u8  payload[size]
```

Each connection thread packs every queued packet into one frame, sends it,
then sleeps 1 ms. The receiver splits a frame back into packets in the same
order.

**Queueing.** `SetSendPacket(line, size, info, data, disc, replace, front)`:
- `line` picks the connection.
- `replace` = 1 first drops queued packets with the same `line` and `disc`, so
  only the newest state of a thing is sent.
- `front` = 1 puts the packet at the head of the queue.

**Message types.** The InfoIDs the game sends, with their payload sizes in bytes:

| info | size | info | size | info | size |
|---|---|---|---|---|---|
| 0 | 4 | 0x0c | 12 | 0x17 | 224·n |
| 2 | 2232·n | 0x0d | 1808 | 0x18 | 220·n |
| 4 | 2232 | 0x0e | 36 | 0x19 | 212·n |
| 5 | 4 | 0x0f | 4 | 0x1a | 16·n |
| 6 | 80 | 0x10 | 56 | 0x1b | 20·n |
| 7 | 32 | 0x11 | 2232 | 0x1c–0x1f | varies |
| 8 | 28 | 0x12 | 32 | 0x21 | 12 |
| 9 | varies | 0x13 | 48 | 0x22 | 16 |
| 10 | 32 | 0x14 | 2232·n | 0x23 | varies |
| | | 0x15, 0x16 | varies | 0x24 | 24 |

2232 bytes (0x8B8) is the size of a whole character record.

The receivers are `FUN_00418430` (types 4, 5, 11, 12),
`FUN_00418550`/`FUN_00419e70` (7, 8, 9, 13), `FUN_00419da0` (11, 12, 14, 18)
and the type 20 handler. The payloads are not decoded yet.

OpenSF has no network play: `sfplay` is single-player throughout, and
`GETPLAYMODE` answers 0.

## `SFlare.Cfg` (the original settings; confirmed unless noted)

64 bytes, 16 little-endian i32, read by `src/core/sfcfg.c` with the engine's
checks.

| # | field | values |
|---|---|---|
| 0 | windowed | non-zero = window |
| 1 | shadows drawn translucent | 0/1 |
| 2 | objects in front of the player fade to 50 % | 0/1 |
| 3 | Display Darkness (only the options window reads it: this build always draws the darkness) | 0/1 |
| 4 | read by the loader (`0x401eb0`) and written back (`0x401d10`) and by nothing else: the flag does nothing (confirmed: unread; an earlier reading as a "bottom-bar layout" flag was wrong). OpenSF keeps it (`sfcfg.c`) | 0/1 |
| 5 | click scheme (1: L-click attacks, SHIFT+L-click casts; 0: R-click casts) | read, then forced to 1 |
| 6 | Save Image at Game End (the load screen's picture) | 0/1 |
| 7 | Click Range: 0 MINI, 1 SMALL, 2 NORMAL, 3 LARGE, 4 MAX. | default 2 |
| 8 | the ON/OFF on the options window's "Click Range" row; nothing else reads it (OpenSF: shows the pick box) | 0/1 |
| 9–13 | Click Priority: a permutation of 0 ENEMY, 1 OBJ., 2 ITEM, 3 PEOPLE, 4 COMPANION | |
| 14, 15 | effect and music volume, DirectSound attenuation in 1/100 dB | −10000 … 0 |

**Validation.**
- A flag outside 0/1 reads as 1.
- A click range outside 0–4 reads as 2.
- The volumes are clamped.
- A priority that is not a permutation rejects the whole file.

### `SFlare.Cfg` is written on exit, and "Screen Mode at Start" (confirmed, 2026-12-10)

- **The original** (`0x401d10`, run by the `WM_USER+6` handler of `0x402b30` right before the shutdown, on "Save and Exit"
  and on every other exit that reaches state 4): a truncating create (`RKC_FILE::Create` mode 1) of `SFlare.Cfg`, the sixteen i32 in the
  reader's order from the live globals the ESC window edits: windowed (`0x48d8b8`), shadows (`0x48d530`), objects (`0x48d534`), darkness
  (`0x48d538`), the layout word (`0x48d528`), the click scheme (`0x48d540`, always 1), save image (`0x48d544`), click range
  (`0x48d734`), its ON/OFF (`0x48d738`), the five ranks (`0x48d73c`), the effect and music attenuation (`0x48d8e4`, `0x48d8e8`).
  The real file's date is the last exit of the original.
- **"Screen Mode at Start"** (`0x4103c0`) only commits `DAT_0048d8b8` when the window closes: the window itself is never switched; the
  value is what the next start reads (`/w` = 1, `/f` = 0 set it too). OpenSF used to switch the display at once.
- **OpenSF now:** the row sets `video_cfg.start_full`; nothing changes on screen. On start the mode comes from `SFlare.Cfg` field 0 (a full-screen
  file starts full screen) unless `opensf-video.cfg` exists, whose first number is now the start mode. OpenSF's own "Screen" and
  "Window Size" rows (OpenSF Options page) switch the display at once and set the start mode too. On exit (`sfcfg_save`) the file is written exactly as above, **only by an exit the player chose** ("Save and Exit", OpenSF's "Exit
  without Saving", Escape on the death screen, the Title Screen's Exit): the window's close button and signals (`SDL_EVENT_QUIT`, which the
  original ignores) and every test or crop run leave it alone (`g_exit_cfg`, `g_quit_event`); the rest of the file is as follows: the loaded file is kept for the words the window does not own (the layout word, 1 when
  the file was missing), the volumes are the loaded numbers while untouched and the slider's `p * 3000 / 200 - 3000` otherwise.
  **The first time, the old file is copied to `SFlare.Cfg.opensf-bak`** (never overwritten after that). Crops and `--test-*` runs that
  do not exit through the game's own path write nothing. `sf_sfcfg_serialize` (`sfcfg.c`) is the writer.
  `sfplay --test-sfcfg DIR "$SF" 00000001` does a no-op round trip into DIR (the file equals the loaded one), toggles the first row,
  sets other values and writes again; always point DIR at a scratch copy.
- Not done: a failed write is ignored (the original too); the window-close button still quits at once (see dll-small).

### The options window (ESC; confirmed unless noted)

**OpenSF's window is the original's (2026-12-10).** `menu_walk` draws what `0x4103c0` draws: Status.njp patterns `0x3b` (half see-through) and `0x3a`, the rows below at the engine's coordinates (centred sideways), the engine's 6 x 12 text with a +1 black shadow, the chosen cell white, the others grey, blue (`0x4040e0`) under the mouse. Rows: six toggles at y `0x56 + 16 i` (cells at x `0x178` and `0x1aa`), Click Range sizes (y `0xb6`, x `0x13d + 30 k`), Click Priority (y `0xc6`), the `EFF.VOLUME` (y `0xda`) and `BGM VOLUME` (y `0xee`) sliders (track Status pattern `0x78` at x 252, glow `0x44` at the value, alpha cycling 500..1000 with `tick % 100`), then Mission List, MAP, HELP, Save and Return to Title, Save and Exit (centred in 288 px from x 176, y `0xfe + 16 i`). **Sliders:** the mouse x minus 252 is the position `p` (0..200; the track does not move with a translation), the value `p * 3000 / 200 - 3000` hundredths of a dB (`p = 0` is silence), and OpenSF applies that curve to the gain (`esc_pos_gain`, `10^(h / 2000)`; it was a linear 0..100 % before). **The six toggles** are held in local copies and applied when the window closes (`esc_commit`); Screen Mode at Start is OpenSF's start mode (`video.full`). Clicks play clip `0x37` on the toggles / sizes / priority and `0x38` on the buttons. OpenSF's own rows (Screen Mode now, Aspect, Window Size, the switches, Key Bindings, Save, Exit without Saving) are on the **OpenSF page**, opened by one extra button on its own plate under the window ("OpenSF Options", y 342); with every switch off the window looks and works like the original's. `sfplay --crop-menu` renders the window (and prints the volume curve check), `--crop-osf` the OpenSF page.

Rows of the original, top to bottom, 16 px apart from y = 86, label at
x = 184, the two choices at x = 376 and x = 426:

| row | choices | settings field |
|---|---|---|
| Screen Mode at Start | WINDOW / FULL | 0 |
| Semi-transparent Objects | ON / OFF | 2 |
| Semi-transparent Shadow | ON / OFF | 1 |
| Display Darkness | ON / OFF | 3 |
| Save Image at Game End | ON / OFF | 6 |
| Click Range | ON / OFF | 8 |

Then Click Range (MINI, SMAL, NORM, LARG, MAX. = field 7 values 0–4),
Click Priority, EFF.VOLUME and BGM VOLUME sliders, Mission List, HELP,
"Save and Return to Title" and "Save and Exit".

- **Shadows** (confirmed, `RKC_RPGSCRN` `OBJECT::SetPacket` `0x10004e40` and `RKC_UPDIB` 4.4). A shadow is a
  1-bit pixel drawn as palette entry 1 (black) at **level 500 with the option on, 1000 with it off**; the
  object's or cell's own opacity and the sprite's tint are not passed on (the packet's tints are 1000). With a
  non-neutral tint the engine would colour the entry with a bug: `R = tintR >= 1000 ? (tintR - 1000) * 255 / 1000 : 0`,
  and G and B use the **R** tint's value too (when their own tint is >= 1000); no packet of the game does that.
  OpenSF: `put_px` in `blit.c` (the bug is reproduced for a caller that passes a tint on a shadow).
  The shadow packet asks for palette -1, the pattern's own. All 19 patterns of `Map/Pattern/Sstone.sdw` have -1 there
  too, so the stones of `stone.njp` have no shadow in the game although the file holds one (confirmed against the
  original, 2026-12-22; the only such file).
- **Objects.** With the option on, objects sorted in front of the player
  are faded.
- **Click range.** The pick collects the objects inside a box around the
  cursor whose half-size is 0, 12, 16, 24 or 48 px for MINI … MAX. In this
  build the game object keeps its own copy, fixed at NORMAL, and nothing
  copies the option into it: the row has no effect in the original. OpenSF
  applies it.
- **Click priority.** Fields 9–13 hold a rank per kind (ENEMY, OBJ., ITEM,
  PEOPLE, COMPANION), 4 = first; the default is 4, 2, 3, 1, 0, shown as
  ENEM ITEM OBJ. PEOP COMP. Clicking a label sends that kind to the back
  (rank 0) and moves up the ones that were behind it. Among the objects
  under the cursor's box the kind ranked first wins.
- OpenSF's menu has these rows after its own video rows (Save Image at Game
  End and the Click Range ON/OFF included; the size row is labelled "Click
  Range Size") and keeps them in the second line of `opensf-video.cfg`:
  objects, shadow, darkness, range, the five ranks, save image, range box,
  then OpenSF's own switches: per-sound volume, a retired number (written 0,
  ignored when read), steady attack, double click, end credits, highlight
  usable objects, belt blink (18th number; 16-number and 17-number files still load), a retired number
  (the 19th, once "Weapon Set Buttons"; written 0, ignored when read)

  ignored when read), a second retired number (the old "Steady Attack" slot, 14th: read and ignored, written 0), double click, end credits, highlight
  usable objects, belt blink (18th number; 16-number and 17-number files still load)
  (files with only the first nine still load; a missing switch keeps its
  default). `SFlare.Cfg` gives the starting values and is written back on exit (next section).
- OpenSF's own switches, which the original does not have, live on the ESC
  menu's "OpenSF Options" page (`osf_walk` in `play_ui.c`, `--crop-osf`):
  "Per-sound Volume" (off), "Double Click on Items" (off) and "Credits after the
  Last Epilogue" (off). The rule: with every OpenSF switch off the game plays
  as the original, only on the new engine (window, resolution, widescreen).
  The second line of `opensf-video.cfg` gains a 15th and 16th number for the
  last two.
- **Camera zoom** (OpenSF's own, 2026-12-14). The switch "Camera Zoom (Ctrl + Wheel)" (`zoom` in
  `opensf-extras.cfg`, OpenSF Options > Camera; off) lets `zoom_in` / `zoom_out` step the
  camera through 0.125x, 0.25x, 0.5x, 1x, 1.5x and 2x. The world (ground, objects, darkness, rain, the
  powerup animations) is drawn into a view of (W / z) x (480 / z) and scaled nearest-neighbour onto the
  screen; the HUD, the windows, the name tags, script labels, balloons and the network say lines stay 1:1 and
  are placed through the same map. The pivot is the player's screen point, so he stays where the camera put
  him (the half-screen view modes included). The steps below 1x (2026-12-16, asked by the user for testing) show
  2, 4 or 8 times the width and the height, each screen pixel the mean of its block (drawn in bands by several threads, `play_par.c`: the same pixels); the darkness sheet is laid as for the screen at 1:1 and keeps its
  edge value past its rim, so a zoomed-out dark map shows no more than at 1x. Everything that maps the
  cursor into the world goes through the same transform (`zoom_mouse`): the pixel pick and its Click Range
  box (whose square is the view's, drawn scaled), the ground click, SHIFT's facing, the bow's aim, the
  companion under the cursor, the scenery pointer. The save picture is taken from a 1:1 frame. Nothing
  of the game reads the camera (the enemies, the AI, the rain's random draws use world distances or the
  screen width, never the view), so the zoom is a view change only; with the switch off every path is the
  identity and the game is byte-identical (difftest walk, fight, area_01000004: same pictures, rand()
  stream, positions and saves). Ctrl is also "Run (hold)": a walk while zooming runs. The plain wheel's
  spell cycle does not fire on Ctrl + wheel because an input takes the bindings with its exact modifiers
  first; unbinding the zoom gives Ctrl + wheel back to the spell cycle. `sfplay --crop OUT --test-zoom N`
  (N = -3 .. 2; with `--width`, `--crop-at enemy`) checks that every screen point shows, and picks,
  what the 1:1 frame has at the world pixel it maps to (below 0, whose pixels are means, only the pick).
  At 0.25x and 0.125x the world is not drawn anew each frame (`sf_draw_zoomed`, blit.c): the reduced picture is kept in
  tiles of 128 x 128 world pixels, each with a hash of the actors that touch it as drawn (and of the player's place
  where he may fade scenery), and only tiles whose hash changed are painted again. The camera there moves in whole
  screen pixels; the picture is otherwise the one above, pixel for pixel, except on dark maps, where the darkness is
  applied to the reduced picture (channels differ by a few units) and the rain, drawn at the screen's size. On a
  1138 x 480 screen a frame at 0.125x went from 50..60 ms to 1..5.5 ms.
- **Chapter 1 around the map** (OpenSF's own, 2026-12-16; switch `zoom_region`, ON). The
  outdoor maps of chapter 1 (f00_01, f00_02, f00_04 to f00_07) are cut from one land of 300x300 chips and keep its
  coordinates. While zoomed out, `play_region.c` draws the other pieces' ground and objects where the current map has
  none, under the scene: a picture only, with no actors, items or collision. Cells of 128x96 px belong to the current
  map where it has objects; of a neighbour's objects there only the town's (f00_01) are added, when the current map
  lacks them, because f00_02 has the town's walls without its houses. At 1x and closer nothing changes.
- The quick spell bar slides beside an open window (344 / 124, hidden with
  both) only when that window would cover its resting place: on a 640 or 768
  wide screen as the original, while from 854 (16:9) up both windows leave
  it free and it stays put.
- A slot loaded or created on the Title Screen (`Save/000N.Ssv`) is written
  back to that slot, with its `.Bmp`, as the original does. A save given with
  `--save` is still never overwritten (F5 writes `opensf.Ssv` beside it).
- OpenSF applies Save Image at Game End to "Save and Exit": the save, then the
  picture beside it with the next frame, then the game closes.

## `opensf-extras.cfg` (OpenSF's quality-of-life switches; not in the original)

The OpenSF Options page has section tabs (General, Interface, Items, Companion,
Camera). The switches that were there before keep their place in
`opensf-video.cfg`'s second line. Every switch added since is declared by one
line of `OSF_EXTRAS` in `src/platform/sdl3/play.h` and kept in
`opensf-extras.cfg` in the working folder: text, one `key=value` a line
(`1` on, `0` off), `#` starts a comment, unknown keys are ignored and a key
the file does not name keeps its default. The whole table is written with
`opensf-video.cfg`; runs that never read it (the `--crop-*` tests) never
write it. A key marked "ON by default" below starts on, the rest off. What a
switch does in a network session follows from its class in `OSF_EXTRAS` (soft, hard,
solo: `docs/net-design.md` 9g), shown beside it on the page. `hard_net` (General,
off by default; "Hard Mods in Network Games") is no mod itself: 1 lets the hard ones
run in a session, which then admits only players with the same hard ones on.

The Interface section's switches (2026-12-14; they only draw: no engine state, rand() or tick order is touched):

| key | what it does |
|---|---|
| `hud_belt_count` | on the first belt pocket of each kind of item, in the item window's gold (224, 192, 128), how many the belt and the backpack hold in all (the pockets share the backpack's spares, so a number on each would count those again) |
| `hud_class_progress` | a tooltip over the STATUS sheet's class name: the kill shares since the last level-up that `0x4134a0` weighs (Wizard 20 %, Hunter 30 %, Warrior 50 %) and the class offered |
| `hud_enemy_info` | the element's name, in its colour, beside the enemy's name tag (the enemy records have no level to show) |
| `hud_quest` | the active mission's title and text in the top right corner (table 700 + n has no steps) |
| `hud_warnings` | lines over the bar: the companion's HP under 30 %, no healing item with HP under half, a pickup refused for want of room (90 ticks) |

The Items section's switches (2026-12-14):

| key | what it does |
|---|---|
| `alt_tags` | while the "Names of Every Drop" key is held (default Alt, rebindable), every ground item on screen gets a hover-style tag (rarity colour, gold as its amount), pushed up out of each other's way; a left click on a tag takes that drop as a click on the drop would |
| `compare_tip` | beside the tooltip of a weapon, armour or ring that is not worn: the item worn in its slot (the first ring box for rings) and every value that differs, the worn value and the hovered item's difference in green (more) or red (less) |
| `auto_gold` | a settled gold drop whose box touches the player's box is taken (`game_pickup`), not while the item window is open |
| `ctrl_move` | hand empty, storage or a shop open: Ctrl+click moves a backpack item to the storage tab or warehouse shown, a storage item to the backpack, sells a backpack item to the shop (as the double click) or buys a shelf item (as the right click); Ctrl+Shift+click does it for every item of the same kind there |
| `tint_unusable` | worn kinds of item in the backpack, storage and shop shelf get a red cell when their required level is above the player's, blue while unidentified (Item.Ibn's `common[3]` mask is a drop and stock filter, not a class rule, so classes are not checked) |
| `sort_btn` | a SORT plate under the backpack and over the storage tabs: the list by category, then the bigger first; nothing moves when the items would not all fit |
| `belt_tip` | the item tooltip over the bar's eight slots too: the original has none there (`0x409160` is asked by the item window, the special items, the shop and the storage lists only) |
| `stack_items` | (ON by default) tablets, capsules, food and the like (consumables without a cell of their own) of one kind share a cell, up to 20, with the number in the corner: picked up, bought, moved by Ctrl + click or dropped on each other; the sort button and loading a save join the backpack's loose ones. Shift + click takes one off. A sale sells the whole stack. In the `.Ssv` a stack is that many records on its cell (the original keeps them all: "Two records on one cell"), so turning the switch off or going back to the original loses nothing. No stacks are made in a network session. Code: `play_stack.c`; check: `--test-stack` |

The Companion section's switches (2026-12-16, asked for by the player, on by default):

| key | what it does |
|---|---|
| `pet_bag` | the companion carries a 9 x 4 bag (key C, or a right click on its HP gauge). "Sell in Town" takes everything saleable that is not marked as kept (right click on an item) at the shop's price; it is away 1800 ticks (a minute), comes back at full HP with the gold, which waits while the backpack has no room. Refused while knocked out or in a leap, dash or explosion. A trip under way ends even with the switch off |
| `pet_fetch` | what TAB + click has it fetch goes into that bag; gold, potions, mines and special items still go to the player |

Code: `play_pet.c`. The bag (list `PET_LIST`) and the trip are only in the sidecar: entries `PETI` (one an item, not tied to a
record: gx, gy its cell in the bag; i32 identified, i32 kept, then the `.Ssv` instance bytes) and `PETT` (i32 ticks left, i32
gold it brings). The original loads the save without them. Check: `--test-pet`.

Tests: `--test-extras`, and with a crop `--crop-x KEY` plus `--crop-alt`, `--crop-ctrl N`, `--crop-sort LIST`,
`--crop-autogold`, `--hud-extras` (the five Interface switches on) (see `sfplay.c`'s header).

## `opensf-keys.cfg` (OpenSF's key bindings; not in the original)

The original has no key configuration: its keys are fixed (see "Window flags
and keys", "Choosing a spell", "Belt keys", "Screen shots"). OpenSF makes
every hotkey an action with up to two inputs, edited on the ESC menu's
"Key Bindings" page and kept in `opensf-keys.cfg` in the working folder,
beside `opensf-video.cfg`. Code:
`src/platform/sdl3/play_keys.c`.

**Format.** Text, one binding per line, `<action> <input>`; `#` starts a
comment line. An action takes at most two lines (more are ignored);
`<action> none` leaves it unbound. An action the file does not name keeps
its default, so files from older builds still load; unknown actions and
inputs that do not parse are skipped. The game writes the whole table when
the page is left after a change (and on exit if it was left open).

Input: `[ctrl+][shift+][alt+]` followed by one of

| token | input |
|---|---|
| `key:<name>` | a key, by SDL's key name (`key:F1`, `key:Left Ctrl`, `key:PageDown`, `key:CapsLock`); `key:0x<hex>` for a keycode with no name |
| `wheel_up`, `wheel_down` | one notch of the wheel |
| `wheel_left`, `wheel_right` | one notch of the horizontal wheel (or tilt) |
| `mouse_middle`, `mouse_x1`, `mouse_x2` | mouse buttons 3, 4 and 5 |

Modifiers are Ctrl, Shift and Alt, either side. A lone modifier key is an
input of its own (`key:Left Ctrl`, no prefix). An input fires the actions
bound to it with exactly the modifiers held; if none is bound that way, the
ones bound without modifiers (so `1` drinks from the belt while Ctrl is held
to run, and Shift+wheel is the plain wheel unless something takes it).
Two actions may share an input: both fire, and the page shows the cells in
red with a "Used twice" line.

Actions and defaults (the original's keys, then OpenSF's):

| action | default | notes |
|---|---|---|
| `item`, `status`, `magic`, `special`, `map`, `missions`, `help` | I, S, M, X, N, Q, H | the windows |
| `map_center` | Return, Keypad Enter | with the map open |
| `volume` | V | OpenSF's volume window |
| `power`, `weapon_set`, `mine`, `partner` | P, CapsLock, B, Space | |
| `orders` | Tab | held: the companion's orders on click |
| `run_toggle`, `run_hold` | R; Left Ctrl, Right Ctrl | `run_hold` held |
| `attack_here` | Left Shift, Right Shift | held: left click attacks in place |
| `belt_1` … `belt_8` | 1 … 8 | |
| `spell_1` … `spell_8`, `attack_slot` | F1 … F8, F9 | |
| `spell_prev`, `spell_next` | wheel up, wheel down | OpenSF: the bar's slots in order, then the plain attack, skipping empty slots and wrapping |
| `zoom_in`, `zoom_out` | Ctrl+wheel up, Ctrl+wheel down | OpenSF: the camera zoom, only with the "Camera Zoom" switch on (see "Camera zoom"); off, the input does nothing |
| `move_up/down/left/right` | arrows | held: OpenSF's walking, the map's scrolling |
| `screenshot`, `save_picture`, `credits` | PrintScreen, Pause, ScrollLock | a key bound to `screenshot` acts on release, as the engine's |
| `quick_save`, `mute`, `bgm_down`, `bgm_up`, `bgm_next` | F12, F10, -, =, F11 | OpenSF extras |
| `scenario_next/prev`, `weapon_layer`, `walk_overlay`, `objects` | PageDown/PageUp, Home, J, O | debug |

Fixed, not in the table: left click (walk, take, talk, the bar), right click
(cast or attack), ESC, and the keys inside dialogues, the shop, the volume
window, the mission list and help (Up/Down, PageUp/PageDown, Tab, Enter).
With the shop open the wheel scrolls it (left half of the screen), and over
the item window it scrolls the backpack; elsewhere it goes to the bindings.

**The page.** 22 rows a page (three pages), one per action: its label, then
two cells. A click on a cell waits for the next key, wheel notch or button 3–5
(with the modifiers held then); a modifier pressed and let go alone binds
that key; ESC, left or right click cancel. A right click on a cell clears it.
Buttons: previous/next page (also the wheel), Restore Defaults, Back (also
ESC).

## `Save/M<id><nn>.msk` (explored-map masks; format confirmed)

A Windows BMP, 1 bit per pixel, at 1/10 of the map's pixel size (1920×1440
for a 19200×14400 area). There is one file per map id and layer `nn`.
- **Pixels:** palette index 1 is still hidden, 0 is explored.
- **Checksum:** the first byte of the pixel data is the sum of all the other
  pixel bytes, as a byte; a sum of 0 is stored as 1. A file whose size or
  checksum does not match is ignored, and the map starts fully hidden.

`<id>` is the scenario number and `nn` is always 00 (confirmed). The mask
covers the ground's full size (`.Gnd` width × chip width, height × chip
height). OpenSF's `src/core/msk.c` rewrites the game's four sample masks
byte for byte; their palette and colour count are stored as 0.

**Reveal.** Whenever the player's map-pixel position (x, y) changes, the
68×46 block at ((x − 340)/10, (y − 230)/10) is marked explored, i.e. one
screen around the player.

**The map window (N, "Navigation window/Map").**
- **Area:** the left half, clipped to (32,40)–(319,375).
- **Picture:** `Scenario/<id>/Scenario.njp` pattern 0, already placed in mask
  coordinates. It is drawn so that the player sits at (160,210) less the
  scroll, and the still-hidden pixels are black.
- **Markers:** `MapIcon.njp` 0 and 1 mark the player; in network play 2–5
  mark the others. They blink, shown 15 ticks of every 20.
- **Frame:** `Status.njp` 71, with 118 pulsing (strength 700…1000…700 over
  60 ticks) on top.
- **Keys:** arrows scroll 16/10 px a tick; Enter recentres.

**Files.** The engine reads `Save/M<id>00.msk` when a map loads (the loader just above `0x4181d0`: the file is used only if its
size matches the map's and its checksum is right, else the map starts fully hidden) and writes it with `0x4181d0`
(path format `Save\M%08d%02d.msk`) when the player confirms "Save and Return to Title" or "Save and Exit" in the
ESC menu and when it leaves the scenario. The file is per scenario, **not per slot**: every slot shares it
(confirmed: nothing in either function mentions the slot). OpenSF (`game_map_enter`, `game_map_leave`):
- a session on a game slot that is written back to (a slot loaded or created on the Title Screen, as the original
  does with `Save/000N.Ssv`; `game.write_vanilla_masks`) reads and writes the original's `Save/M<id>00.msk`, so
  the original sees what was explored;
- any other session (an `opensf*.Ssv`, or an original save passed with `--save`, which is never written back)
  writes `Save/opensfM<id>00.msk` and never touches the game's files; it reads its own file first and, when the
  session started from a game save, falls back to the game's mask.
Tested on a copy of the game folder: `sfplay --title --test-slot 0 --test-flow exit` rewrites `M0000000100.msk`
(byte-identical when nothing new was explored), `--save Save/0000.Ssv` only writes `opensfM0000000100.msk`.

## Still to map

The 17 words `.Ssv` `stats[21..37]` and `stats[77]` (above), the fourth byte of an `.Mct` name
colour, the `Scenario.Scs` commands without a ✔ (see `docs/re/data-unknowns.md` section 11 for the rest). The on-screen effect of the underlay
bits `0x20`/`0x100` is now implemented and was checked in headless renders only, not in a real window.

## The logic clock (confirmed from `0x41e4f0`, round 4; OpenSF's constants are noted)

The engine advances everything of the game (the players' states, the world: objects, effects and the
script, the portals, the windows, the map window) once per frame tick, **every 33 ms (30.3 a second)** on the
logic thread, in the order of `r4-effects-tick.md` section 3. There is no catch-up: a slow tick is not made up
for, the game slows down. The walk, the swing and the cast are steps of that tick (a swing's frame is
`tick x rate`, the stagger's push and the blow's lunge are per tick).

OpenSF (`sfplay.c` main loop): one accumulator of real time, one tick per frame at most when 33 ms
(`SF_TICK_MS`, `SF_TICK_S`, `core/aid.h`) have gathered, the rest dropped when a frame is slower than a tick.
That tick drives everything: `wtick` for the world (held by a menu, a full-screen picture or a card game), the
windows, the map window and the full-screen pictures on the tick itself. No other accumulator exists in the game
(the old `0.033f` ones, the `1/30 s` timers of the stagger, the swing and the fall, the enemy catch-up of up to
5 ticks and the script's own accumulator are gone). Rendering runs at the display's rate: the camera glides on
real time and the player is **drawn** between the last tick's start and end (nothing reads that position).

The title and the character select run the same way (2026-12-11, confirmed `RKC_DBFCONTROL` logic thread): one tick a frame at most, the surplus dropped, never caught up.

Command line (confirmed `0x4014a0`): `/w` or `/W` starts windowed, `/f` or `/F` full screen, the last one wins, over `SFlare.Cfg` and `opensf-video.cfg`.

Where it is not the original, and why:
* Walk and run pace (✔ 2026-12-10, `0x450080`, `0x450d40`, walk state `0x4351f0`, run state `0x435530`; confirmed
  by the disassembly, including the constants 20.0 at `0x475200` and 40.0 at `0x475208`): the player's walk step is
  `+0x300 = trunc(W[r] * 20)` world units a 33 ms tick and the run step `+0x304` is twice that, with
  `W = 2/3, 3/4, 4/5, 5/6, 6/7, 1, 7/6, 6/5, 5/4, 4/3` (doubles at `0x450080`'s frame) and `r` the walking-speed row,
  `(walking speed stat + 32) / 32` clamped to 0..9, **0 when the worn weight is over the strength** (`0x450d40`).
  So walking is 13, 15, 16, 16, 17, 20, 23, 24, 25, 26 units a tick for r = 0..9 and running 26, 30, 32, 32, 34, 40, 46,
  48, 50, 52 (394 to 788 units a second walking; the stat 160..191 of r = 5 is 20 a tick = 606 a second). The animation
  frame is `floor(ticks * W[r])` with `ticks` the counter of the state (0 on its first tick, reset when the state
  changes: idle, walk and run each restart it), so the walk plays faster than one frame a tick above r = 5. In
  **Increased-Power Mode** (`+0x1554`) both states use row 9 for the animation and the step is `trunc(W[9] * 20)` = 26
  walking and `trunc(W[9] * 40)` = **53** running (not 52). (The double 1.2 is a hair under 1.2, so `W[7] * 20` is 23.999999999999999 in x87 extended precision
  (a step of 23) and exactly 24.0 at the 53-bit precision the Windows runtime sets, which gives 24.
  Confirmed: the C runtime initialiser at `0x467f8f` (in the exe's init table) calls `_controlfp(_PC_53, _MCW_PC)`, `0x46a3da`, so the shipped game runs at 53-bit precision.) The footstep sound is every 12th tick of the walk and
  every 8th of the run (`0x4456d0`), not modelled here.
  **The companion and the enemies do not use this**: the companion walks `walk_speed / 5` and runs `run_speed / 5` units
  a tick from its own table (800 + k rows 1 and 2) and the enemies at the entry's speed times their `move_speed` (see
  their sections), their animations at their own rates; the row `r` belongs to the player's stat block.
  OpenSF: `sf_pstat_walk_units` / `sf_pstat_walk_frame` (`core/pstat.c`), used by `player_stride` and `player_walk_anim`
  (`sfplay.c`) by default. Its old pace, 420 and 720 units a second (13.86 and 23.76 a tick) with the animation at 22 and
  24 frames a second, measured on elapsed time and the same for every character (Increased-Power Mode a ratio on
  top), is kept behind **"Fixed Walk Speed"** on the OpenSF Options page (`g_opt.fixed_walk`, off by default; the 21st
  number of the second line of `opensf-video.cfg`; `--fixed-walk` forces it for a test run). `--crop X --test-walkstep` prints
  the table above and the first twelve frames of each row; `--test-clock 60` walks 5036 units in ten seconds by default
  and 3825 with `--fixed-walk` (walls included).
* A display slower than a tick (under 30.3 Hz) runs one tick a frame, so a 30 Hz display runs the game 1 %
  slow (30.0 ticks a second) and a 15 Hz one at half speed, as the original on a machine that slow.
* Fallback enemies without an AI brain, the NPC, object and drop animations and the title, select and ending
  screens count the same 33 ms.
Hook: `--test-clock FPS` runs ten virtual seconds at FPS frames a second and prints the ticks run and the way
walked (60, 144 and 75 Hz give 303 ticks and the same way; 30 Hz 300; 15 Hz 150).

## The darkness (System/Game/Pattern/Dark.njp)

An NJudgeUniPat file, version 3: 7 parts, 7 patterns (pattern n is just part n
at 0,0), 7 palettes that are all the same grey ramp (entry i = i,i,i). The
engine loads it as sheet 7 and reads the parts' raw 8-bit pixels directly; the
patterns and palettes are not used.

    part  size      peak   use
    0     640x420   251    the ambient sheet: a soft ellipse, brightest at
                           (320,210), falling about linearly to 0 some 300 px
                           left/right and 200 px up/down; 0 in all four corners
    1      90x60    245    light 0
    2     120x80    247    light 1 (torches and braziers, object models 5 and 6)
    3     160x110   249    light 2; also the light around every player
    4     200x130   250    light 3 (model 16, Tower of Ordeal)
    5     240x160   251    light 4 (model 8, the warp gate)
    6     280x200   252    light 5

Parts 1..6 are the same kind of ellipse, 0 at their rim. The shipped scenarios
use only light values 1, 3 and 4 (Scenario.Mct object field `light`).

### What the engine does each frame (confirmed from the code)

In the game's draw routine, after the world has been queued and unless the
view is wholly covered by windows (view mode 0x11):

1. An 8-bit DIB of 640x420 (two are kept and used in turn) is filled with a
   copy of part 0.
2. If the player is on a map: for each of the 4 player slots that is in use
   and on the local player's map, part 3 is added, centred on that player.
3. For each entity in the map's list whose SHOW flag is not 0 and whose `light`
   is not -1, part `light + 1` is added, centred on its position. Entities of
   kind 20000000 are skipped when their field +0xD4 is below 1, and of kind
   40000000 when +0xFC is not above 0 (confirmed, `0x41e4f0`; the object factory `0x429600` builds kind 20000000 with the enemy constructor `0x458de0`, whose +0xD4 is the HP, and kind 40000000 with the companion constructor `0x45f410`, whose +0xFC is the HP: a dead enemy and a knocked-out companion give no light).
   Scenario objects get their `light` from the data. The spell handlers set
   `+0xC0` on their own objects after creating them (confirmed, round 4,
   `0x42ae40` .. `0x42eeb0`, the dispatcher's Medusa and Mud Javelin): light 0
   (part 1, 90x60) on the Fire Ball, Ice Bolt, Medusa and Mud Javelin missile,
   on the third piece (10000032) of every Plasma and Lightning Storm bolt, on
   Flame Strike's balls, on Dread Deathscythe's blades, on Elemental Strike's
   orbs and on the Sonic Blade blade (and enemy shot kinds 3 and 6, 10015);
   light 1 (part 2, 120x80) on Elemental Strike's four blast objects (not on
   the two bolt graphics that stage 3 adds). Hell Fire, Ice Blast, Earth Spears
   the flashes set none. Everything else is created with -1, **except the
   companion**: `0x45f4f0` (its constructor and every reset) sets `+0xC0 = 1`, so a
   companion with HP above 0 carries part 2 (120x80) (OpenSF lights it since 2026-12-11).
   The player objects reset `+0xC0 = 0` (`0x440f70`) but the pass lights the four
   player slots separately with part 3 (whether the player objects are also in the
   map's list was not traced). The stamp is at the object's world spot (`+0x18`, `+0x1C`
   through `CalcRealPos`, no height; confirmed in `0x41e4f0`), as `draw_darkness` does.
4. Positions: the sheet's (320,240) is the local player's map pixel
   (`CalcRealPos` of his world position); another point lands at its map pixel
   less the player's, plus (320,240). A sprite's top-left is its centre less
   w/2, h/2.
5. "Added" is RKC_DIB::TransferToDIBEx 8-bit to 8-bit with mode 4, no colour
   key, level 1000: dst = min(255, dst + src), through the saturating-add
   table of RKC_DIBHISPEEDMODE (at +0xFA300; the multiply table a*b/255
   follows at +0x10A300).
6. The DIB's palette is set to greys from the level L at game+0xA9F8:
   entry i = i + (255 - i) * (L - 1000) / 1000 for L > 1000, else
   i + i * (L - 1000) / 1000 (truncating division). L is 1000 when the game
   object is built and nothing else writes it, so the palette is the identity.
   L = 2000 skips the whole pass.
7. The DIB is queued with RKC_UPDIB::SetPacket on virtual screen 0x12, flags
   0x1009, at x = 0 (or -160 / +160 when a half-screen window shifts the
   view), y = 0, clipped to the view (640x412). 0x1000 = "draw this DIB",
   1 = no colour key, 8 = TransferToDIBEx mode 0x10, which on a 24-bit
   target is a multiply: dst.c = dst.c * palette[src].c / 255 for each of
   the three channels.

So the picture of the world is multiplied by the sheet; where ambient plus
lights reach 255 the world shows unchanged, and outside every ellipse it is
black. This happens on every map, towns included (Remote Town itself has one
light-4 object, the warp gate): the game always shows a lit ellipse around the
player with black screen corners. No per-map field, script command or map flag
takes part.

Draw order: a block's virtual screens are rendered from the highest number
down, so the darkness (0x12) lies over the world and the rain streaks (0x13)
and under the name tags and message labels (0x11), the HUD and all windows.

The switch at game+0xA744 that guards the pass is set to 1 with the game
object and never written again. The options window's "Display Darkness" box
(DAT_0048d538) is read and written only by that window: in this build it
changes nothing.

### Guesses and open points

- Kinds 20000000 / 40000000 and their fields +0xD4 / +0xFC: settled, enemy HP and
  companion HP (see step 3 above).
- Whether anything outside ShadowFlare.exe (a network message) could set the
  level: no writer was found in the exe.
- The render order of virtual screens (high to low) is read from
  RKC_UPDIB_VSBLOCK::Render's default branch, not checked against a capture.

### sfplay

OpenSF's switch `dark_maps` (ON by default) takes the level from the map's own word, Scenario.Mct `tail[2]` (2000 =
no darkness, 1000 = the sheet as it is), which the exe loads and never reads; with it off every map is dark.

`draw_darkness` in sfplay.c composes the same sheet at the size of the view
and multiplies the frame by it right after the scene, before the markers,
tags, HUD and windows. `g_opt_darkness` (default 1) turns it off;
`g_dark_level` is the engine's level (1000).

Differences from the engine, all sfplay's own choices:

- The sheet is anchored on the player's position on screen, not on the screen
  centre, so it follows him when the smoothed camera ("Smooth Camera" ON) lags
  or stops at a map edge (the engine's scroll always keeps the player at
  320,240, which is the default).
- On a view wider than 640, part 0 is stretched sideways about the player's
  column to span the view (lights keep their size). At 640 this is the
  engine's sheet pixel for pixel.
- Past the sheet's edges (rows below 420, the part the engine hides under the
  bar) the edge value repeats; it is 0 or nearly so.
- Only the local player and scenario objects cast light (no other players).
- Rain is still drawn after the HUD in sfplay, hence over the darkness; in the
  engine it lies under it.

## The Mission List, Help and Producers (confirmed unless noted)

Read from the engine's routines at 0x40cea0 (mission list), 0x40e710 (help)
and 0x412380 (credits); the window flags and how they are toggled from the
options window (0x4103c0) and the key handlers. Coordinates are the engine's
640x480 screen. Every text is drawn twice: black at (+1,+1), then the colour.

### Window flags

The options window's rows are, in order, "Mission List" (y 0xfe), "MAP"
(y 0x10e), "HELP" (y 0x11e), "Save and Return to Title", "Save and Exit"; x
0xb0..0x1cf, 12 px high each, sound 0x38 on a click. Each toggles a flag:

    0x48ce54  Mission List   opening calls the close-every-window routine
                             (0x4170f0) and sets the selected mission to -1
    0x48ce64  MAP            (the automap; closes the left-half windows only)
    0x48ce58  HELP           opening calls 0x4170f0 and zeroes the help's
                             frame counter
    0x48ce5c, 0x48ce60, ...  other windows (not mapped here)

Mission List and Help put the view in mode 0x11 (the whole area above the
bar, y < 0x19c = 412, belongs to the window); MAP is a left-half window
(x < 0x140). A click above the bar with one open closes it (routines
0x44ad10 / 0x44ad80, reached from `0x445a40`, which the player's step runs on the
**right** button's press (the input entries are `.data 0x47fac0`: entry 0 = VK 1, entry 1 = VK 2,
read by `0x4562f0`; `+0x2c` is entry 1's press edge), so the right button, as sfplay does). None
of them is opened while flags 0x48ce44 (the TRADE window) or 0x48ce6c (the card table, script
command 0x49) are set (confirmed, `0x430f80` ops 5 and 0x49).

The bar also shows an icon (StatusIcon pattern 0 at x 0x280-0x30, y 0x168)
while any mission has state 1, which opens the list on a click, and for a
while the name of a mission just taken in Japanese quotes at the right end of
y 0x170 (counter at +0xa90c, row at +0xa908). Not implemented in sfplay.

### Mission List

- Names: `Table.Tbd` table 41 (0x29), one string per row; 48 rows, row n is
  the scripts' `QUESTn`. Text: table 700 + n, one string per line (a row
  holding only a full-width space is an empty line).
- State: an int per row (engine +0xa0c4, count +0xa0c0 = the table's rows):
  0 not listed, 1 taken, 2 done. sfplay uses its `QUESTn` values, which the
  save stores as its first variable array (48 entries). That the engine's
  array is exactly QUESTn is confirmed: the script operand type 0xc (`QUEST`,
  read by `0x4346b0` from `DAT_0048ceb8`, written by `SETQUESTFLAG`) is the array at
  game `+0xa0c4` (the game object sits at `0x482df4`, so `+0xa0c4` is `0x48ceb8`) that
  the mission list reads, sized by the rows of table 0x29.
- Background: Status.njp 10 at (0,0), 640x415.
- Page buttons: Status.njp 110/111 (I, II) and 112/113 (the same, lit), at
  their own rects (276,10) and (344,10), 20x23. Page 0 draws 112 + 111, page
  1 draws 110 + 113. Clicks: x 0x114..0x127 or 0x158..0x16b, y 10..0x20;
  sound 0x3a. Only two pages exist (24 rows each).
- Rows: 24 to a page, two columns of 12. For row n, k = n mod 24, column
  c = k / 12, line r = k mod 12: icon Status.njp 25 (state 1) or 26 (state 2)
  at (c*0x126 + 0x34, r*0x1b + 0x30) (the patterns carry their own (5,3)
  offset), name at (c*0x126 + 0x4f, r*0x1b + 0x36), grey 0xe0 for state 1 and
  0x80 for state 2. Rows of state 0 leave their place empty.
- A click inside (c*0x126 + 0x34 .. +0x15a, r*0x1b + 0x30 .. +0x4b) of a
  listed row selects it (+0xa97c). With one selected: Status.njp 59 tinted
  (800, 1000, 1200 per mille) and Status.njp 58 over it (the panel at
  (172,76), 296x260), the name as `[%s]` at (0xbe, 0x60) in (0xe0,0xc0,0),
  and the text lines at (0xbe, 0x78 + 16*i) in grey 0xe0. Any click above
  the bar puts the panel away.
- The text lines use font 0 of `SetStringsPacket`, everything else font 1
  (the two are `Font00.njp` and `Font01.njp`, the UPD ids 0 and 1 that the start-up
  loads; see "The engine's font").

### Help

One page, not two: the mouse actions over the keyboard table.

- Status.njp 10; title at (0x2a, 0x30) and the keyboard title at (0x2a,
  0xd3), both (0xe0,0xe0,0x40).
- Status.njp 66 (a 230x128 piece of ground) at (0x40, 0x46), then a packet of
  sheet 0 with mode 0x404, (0x3f,0x45)-(0x126,0xc6), strength 500, white
  (confirmed: mode bit 0x400 is `RenderBox`, an outline, in RKC_UPDIB's packet dispatch; sfplay draws that).
  On it the player's sprite at (0x98, 0x94), facing 7, animation 0 (0x18 for a weapon of
  subtype 1, 0x19 for subtype 3, else 0; confirmed in the help draw, `0x4663a0` of the weapon), and the companion's at
  (0xd4, 0x9e), animation 0; both advance one frame per engine frame.
- Mouse actions: two multi-line strings at (0x136, 0x44), line pitch 20
  (the packet's spacing argument 8 over the 12 px line), names in
  (0x8b,0xa9,0xc9) and gestures in grey 0xc0 from column 25 (x 0x1cc). Rows
  0..2 are picked at run time (attack by left click or N/A, SHIFT+left click
  or right click, right click or "magic not selected") from the attack mode
  setting (0x48d540) and whether a spell is selected (player +0x1288).
- Keyboard: two strings of 10 lines at (0x3a, 0xe8), line pitch 14 (spacing
  2): the key names in (0x8b,0xa9,0xc9) at columns 0 and 44, what they do in
  grey 0xc0 at columns 11 and 58 (6 px a column).
- **OpenSF draws exactly this (2026-12-11):** every string above verbatim (the pad spaces are the columns), the
  wave dash of `[F1]～[F9]` / `[1]～[8]` a 12 px Shift-JIS glyph (with Latin-1 Accents ON a `~` and a space), rows 0..2 of
  the gestures picked by the attack mode (always 1: `L-click on Enemy`, `SHIFT+L-click`) and `sel_spell` (`Magic Not
  Selected` for the plain attack, `R-click ` else). One page: a left click is claimed (0x448520 only redraws) and does nothing,
  a right click above y 412 closes it. The translations (`help.o_m<n>`, `help.o_g<n>`, `help.o_l<n>`, `help.o_r<n>` in the
  language file) follow the same lines. **OpenSF Options "Extra Help Page (OpenSF keys)"**, OFF by default (26th number of
  `opensf-video.cfg`'s second line, `g_opt.help_extra`): ON adds OpenSF's second page of its own keys and the hint line
  "Click or any key: other page - ESC: close", and a click or a key turns the page; OFF has neither.

### Producers (ScrollLock, VK 0x91)

- Starts a counter (+0xa96c) at 0 if it is -1; it runs to 0x578 (1400)
  frames and goes back to -1.
- Lines are drawn at x 0x1a4 from y = max(8, (0xf0 - t) * 2): they come up
  from the bottom at 2 px a frame and stop. A text line takes 13 px, an empty
  one 8. Full strength until t = 800, then (0x33e - t) * 1000 / 30 per mille
  (gone at 830); nothing is drawn after that but the counter keeps running.
- Drawn on layer 1 (under the bar and the windows).
- The lines are a pointer list built on the stack: up to 100, ending at a
  null; a pointer to an empty string is the 8 px gap. Each string starts with
  a style digit: '0' (0xc0,0xc0,0x40), '1' grey 0xc0, '2' (0xe0,0xe0,0x40),
  '3' grey 0xb0; the text follows it.
- The strings sit in the .exe's data at file offsets 0x7f3bc..0x7f6c4 (23 of
  them, 4-byte aligned, NUL padded). With the title line (the one holding
  "SHADOW FLARE STAFF", at 0x7f6a0) as 0, the n-th string before it as n and
  the one after it as 22, the list is: 0 1 2 - 3 22 - 4 5 - 6 7 - 8 22 - 9 10
  - 11 12 - 13 14 15 16 - 17 18 19 20 - 21 ('-' = gap). sfplay finds the
  title by its text, walks the neighbours and shows nothing unless all 23 are
  there and well formed (tested on the Steam install's patched .exe, which
  differs from the original but still yields all 23).
- sfplay's 33 ms tick stands in for the engine's frame (confirmed: one logic tick per 33 ms, `docs/re/dll-small.md` section 1).

# Notes for docs/formats.md: MAGIC window, SPECIAL ITEM window, Increased-Power Mode, belt keys, UnlockSW

Sources: ShadowFlare.exe (the UI object at 0x482df4, whose fields the code
reaches as globals: `ui + off` = `0x482df4 + off`), Item.Ibn, Table.Tbd,
Status.njp / Bar.njp / MagicIcon.njp / MagicBarIcon.njp. "Confirmed" = read
in the executable or checked against the game files; "guess" is marked.

## Window flags and keys (confirmed)

The key table holds one 0x1c-byte record per key; letters are `0x1d0 + 0x1c *
(letter - 'A')`, the digits 1..8 follow at `0x4c4 + 0x1c * n`.

| global | window | key | art (Status.njp) |
|---|---|---|---|
| 0x48ce38 | STATUS | S | pattern 5 |
| 0x48ce40 | MAGIC | M | pattern 6 |
| 0x48ce3c | item window | I | 2, 3 and 0/1 |
| 0x48ce68 | SPECIAL ITEM | X | 101; button 114/115 |
| 0x48ce64 | map | N | |
| 0x48ce54 | mission list | Q | |
| 0x48ce58 | help | H | |
| 0x48ce44 | trade (blocks all of the above) | | 7, 8, 9 |

S and M each close the other (they are two tabs of one window) and the
map, mission list and help. Clicking x 160..319, y 0..36 of STATUS opens
MAGIC; x 0..159, y 0..36 of MAGIC goes back (clip 0x3a).

## MAGIC window (confirmed unless noted)

- 22 spells, six a page, four pages (`ui+0xa93c`). Row `r` of a page is at
  `y = 59 + 48 r`: Status.njp pattern 32 (the 32 px frame) at (24, y - 3) and
  MagicIcon.njp pattern `spell + 2` at (27, y).
- Spell flag (save: first of the three per-spell arrays) 3 = usable: icon
  opaque. Flag 1: icon at 30 % and not draggable. Text is printed when bit 0
  is set.
- Text, 6 px fixed-width font, columns counted from x 60, black shadow at
  (+1, +1):
  - name at (58, y + 7), colour (224, 192, 128). The names are hard-coded in
    the executable (they equal the first line of table 600 + spell up to its
    " - element" tail; OpenSF prints that).
  - labels in (160, 160, 64): `Lv.` col 22, `Exp.` col 29, `MP.` col 22 of
    the second line, then at col 29 one of `Attack.` (spells 1-5, 10-14, 16,
    20, 21), `Heal. %` (6), `Def. %` (9), `Attack. %` (15), `Shield. %` (18),
    `RefPer. %` (19); nothing for 0, 7, 8, 17.
  - level: the cast level (own level, +2 in Increased-Power Mode, 1..20,
    plus the sheet's spell-level bonus, 1..30), `%3d` at col 24; gold when
    above the own level, red when below, white when equal.
  - experience `%3d/%3d` at cols 33 and 37: uses so far / table 27
    [spell][level - 1]; `Max` at col 34 at level 20.
  - MP: table 16 [spell][cast level - 1], `%3d` at col 25, passed through the
    gear's MP-cost modifier (shown red when that raised it, gold when it
    lowered it). OpenSF has no such modifier.
  - the value at col 36: table 17 [spell][cast level - 1] (`%4d`, or `%3d`
    before a `%`).
  - The line pitch is 13 (0x407a60 passes linespace 1) (the strings are two lines of the 12 px font with linespace 1: pitch 13; OpenSF: lines at y + 1 and y + 14).
- Cursor over x 60..227, y + 7..y + 18 of a usable spell: a white-framed box
  with all rows of table 600 + spell, centred under the cursor.
- Page arrows: Status.njp 69 (previous; shown when page > 0; click x 16..48,
  y 335..350) and 70 (next; page < 3; x 271..303).
- Quick slots (F1..F8; `ui+0xa714`, eight i32, -1 = empty; the save's quick
  array): icon at (32 + 32 q, 359), hit box x 29 + 32 q .. +32, y 356..387.
- Assigning: a left press on a usable spell's frame (x 24..55, y 56 + 48 r ..
  +32) or on a filled slot puts the spell on the cursor (`ui+0xa710`, clip
  0x39; drawn at cursor - 3). Releasing the button over a slot clears every
  slot holding that spell and stores it there (clip 0x3a). Releasing anywhere
  else changes nothing; a slot cannot be emptied by hand.

## Magic/Attack menu on the bar (confirmed)

Drawn at y 392 from x 224 (x 344 with a left window open, x 124 with a right
one, hidden with both or during a trade). For each quick slot, 4 px gap
before slots 0 and 4:

- empty or not usable: MagicBarIcon.njp pattern 3, 16 px wide;
- the selected spell (`player+0x127c`): MagicIcon.njp `spell + 2` at y 382,
  26 px wide;
- otherwise MagicBarIcon.njp `spell + 4`, 16 px wide; a click selects it
  (clip 0x3a).

After the eight, 4 px further: the attack icon, MagicIcon.njp pattern 0 at
y 382 when the plain attack is selected (`player+0x1288`), else
MagicBarIcon.njp pattern 2 at y 392. Clicking it toggles attack mode and
unselects the spell. A session starts with the plain attack selected (confirmed: `0x41d970` stores `player+0x1288 = 1` after the save record is read, on every start path), so a right click attacks until a spell slot is picked. F1..F8 select a slot, F9 the attack (`ui+0xa738`
carries the request to the player's tick).

## SPECIAL ITEM window (confirmed)

- In the item window's place (right half). Status.njp 101; the button at
  screen x 375..442, y 393..402 (pattern 114, 115 under the cursor) returns
  to the item window, whose own button there (116/117) opens this one.
- Four lists at `player+0x548`, `+0x54c`, `+0x550`, `+0x554` — the four
  lists after the ten storage tabs in a save (`extra[0..3]`). 32 px cells, 9
  wide, from window x 16:

| list | y | rows | holds |
|---|---|---|---|
| 0 | 72 | 2 | scenario items (misc 99000000..) |
| 1 | 168 | 1 | collector's items (misc 100000..100008) |
| 2 | 232 | 1 | extra items (misc 98000000..98000004, the four cards 99000015..18) |
| 3 | 296 | 2 | attribute medicines (consumables 30000000..30000008, 1 x 2 cells) |

- Item.Ibn common[22] is the list (-1 = an ordinary item), common[23] and
  [24] the item's fixed cell in it (checked on every such record; weapon
  80000098 carries 250 there, meaning unknown).
- `SETITEMDIRECT cat id` (opcode 75) creates the item and puts it in its list
  at its cell unless one is already there. `CHECKITEMEXIST` and `DELETEITEM`
  (`0x430f80` ops 58, 59, confirmed) look in the four special lists (in order), then the
  backpack, then the nine worn slots (weapon, body, shield, helmet, boots, accessories
  1..4), never the alternate weapon and shield, the belt, the warehouse or the storage
  tabs. `DELETEITEM` removes the first match in that order, a worn item included, and
  recomputes the stats.
- Only list 3 reacts to the use click (the manual: the right button): the
  consumable is used and removed if it changed something. The same handler
  closes the window when the click is outside the four grids.
- Consumable tail (10 i32): [2] HP, [3] MP, [4] HP %, [5] MP %, [6]
  companion HP, [7] companion HP %, [8] affinity pole (-1 none, -2 = centre),
  [9] distance. An attribute medicine moves the alignment point (stats 19,
  20) 4000 towards its pole, snapping onto it when nearer; the White
  Medicine puts it back to (0, 0). (OpenSF reads all of them since 2026-12-10.)
- **Using a consumable (`0x44a240`, confirmed 2026-12-10).** Only for category 3. With HP != max: `HP += [2] * (100 + m) / 100`,
  then `HP += ([4] * maxHP / 100) * (100 + m) / 100` (m = the worn "Effect of Stamina Medicine", option 22, summed over the
  nine worn slots; clamp at max). MP the same with [3], [5], the max MP and option 23 ("Effect of Mental Medicine"). If HP
  or MP changed the item is used up. Otherwise, with a living companion not at full HP: its HP `+= [6] + [7] * maxHP / 100`
  (no gear bonus), used up if it moved. Otherwise the alignment shift of [8] / [9]. An item that changes nothing is
  **not** consumed (an HP tablet at full HP stays). Every use plays sound 0x10 and nothing else (no effect object).
  The shipped rows: Tablet 200 / 350 / 500 / 1000 HP; Capsule 200 / 350 / 600 / 1200 MP; Meat 500 / 1000 / 2000 / 3000
  companion HP; Vitality Source 35 % HP, Mental Source 35 % MP; Apple 10 % HP, Green Apple 10 % MP, Walnut 15 % HP,
  Chinese Matrimony Vine 15 % MP, Chico Nut 20 % HP, Smart Orange 20 % MP, Mandragora 50 % MP, Akebi Fruit 30 % HP.
  The old OpenSF bug: only rows with kind [1] == 1 were read, as flat HP, defaulting to 25 when [2] was 0, so every
  Capsule and Meat healed 25 HP and never restored MP, and a tablet was spent even at full HP. The companion must
  be in the scene (`partner.active`): confirmed, `0x44a240` looks it up by id (player number + 16000000) in
  the map's object list and needs its HP above 0 and below its maximum.
  **The 2026-12-11 bug (MP and the companion's food still did nothing in a real session):** `inv_from_save` (the loaded save's
  inventory) cleared the whole inventory struct, including its `game` pointer, so `use_consumable` ran with no game and only
  moved HP (the `--crop-ops` and replay-free harnesses never load a save, so they passed). The pointer now survives the reset.
  `sfplay --test-drug --save Save/0000.Ssv GAMEDIR` loads a save, sets MP to 1 and uses an MP drug from the belt and from
  the pack (the right click's call): MP must reach min(max, 1 + amount), HP unchanged, the item spent; rc 0 = PASS.

## Increased-Power Mode (confirmed unless noted)

- `player+0x1550` counts the local player's kills (also spell kills); it is
  not saved. The mode is available at 50, or at 30 while list 2 holds misc
  item 98000001 ("Sprit Stone").
- When available Bar.njp pattern 12 (the button at 25..58 x 408..430) blinks:
  drawn at brightness 1000, 1000, 800, 800 per frame. P or a click on it:
  count = 0, `player+0x1554` = 900 ticks (30 s), pattern 13 for 5 frames,
  net message 0x30.
- While the timer runs:
  - the walk/run, attack and cast speed steps are forced to 9. Step
    factors: walk 2/3, 3/4, 4/5, 5/6, 6/7, 1, 7/6, 6/5, 5/4, 4/3 (step =
    (walk speed + 32) / 32); attack 0.6 .. 1.5 in tenths (step = table 4
    [attack speed / 32] + 1); cast as in "Cast and swing pace"; 0 when
    overweight;
  - spells are cast two levels higher (before the 1..20 clamp);
  - the defense used when a blow lands is x 12/10 (before Energy Shield's
    percentage);
  - a hunter (class 5) starting a bowgun shot (state 0x14) has a 33 %
    chance (`rand() % 100 < 33`, in 0x437fe0) of the special shot instead
    (state 0x15, 0x438a90): it gathers up to 100 live enemies (kind 2, hp
    above 0) whose judgement objects lie within ±2000 units of the player —
    with none it is the ordinary shot — plays chart 10 with the blows' shake,
    and at the blow frame looses missile 9000 at each of them (speed/args
    400, 350, 20, damage kind 20006), then wears the bowgun by 1; frame
    tick 6 plays sound 3;
  - Berserker cannot be cast (and Shift+right-click in 0x441c00 also refuses
    Moon and Energy Shield); activating the mode clears any active Berserker
    (`+0x15dc = 0`) while leaving Moon and Energy Shield on (confirmed). OpenSF
    refuses Berserker with the plain right click and Moon and Energy Shield only with SHIFT (✔ 2026-12-10,
    `game_can_cast_ex`) and clears `buff_berserk` on activation;
  - clip 0x4c every 15 ticks; the Powerup animation (anim table entry 500,
    sheet 503: one chart, 30 frames, opacity 1000 -> 250 -> 950) is drawn on
    the player, chart 8, one frame a tick. That the id held in the player
    object is 500 is inferred from the table and the counter, not traced.
- OpenSF: movement has one pace, so the mode multiplies it by factor[9] /
  factor[own step] (approximation). The hunter's special makes the engine's
  effect 9000 (`0x42b9e0`, confirmed 2026-12-11) for each enemy, in `game_volley_tick`: on its first tick `rand() % 15` is the wait;
  at the end of the wait the arrow (OPTION 3) is made 1000 units to the right and 1000 up of the target (speed 400 times 10 as the
  draw height 4000, a quarter of it as the distance), then for ten ticks it falls 400 in height and 100 in each
  axis onto the target's spot + (1, 1) (following the target; if it has gone, the arrow slides on by 100); the option strikes on
  its tick 10 (box -5..5, the nearest body it overlaps, the weapon's blow with the one attack record made for the
  volley: one absorption roll and one spark roll) and the effect removes it at tick 11. A target gone at the end of
  the wait ends the effect with no arrow. `--crop-ops V<n>` (with `--crop-bowgun`) prints the timing.

## Player auras and Moon (✔ 2026-12-10, `0x4448b0`, `0x444960`, `0x444a20`, `0x444b00`, `0x444be0`, `0x43d290`)

- The tick draws, for the local player only, at its spot (`+0x2e0`, `+0x2e4`), chart 0 facing 8 of the aura sheet (`+0x358`, the Powerup animation 500) with
  its own frame counter that steps once per tick while the aura is on and is never reset by a new cast: Increased Power (`+0x1554`, counter `+0x1558`,
  untinted), Berserker (`+0x15dc`, counter `+0x15f4`, tint 1000 / 200 / 200, a red glow) and, in `0x444be0`, the flag `+0x15ec` (Energy Shield,
  counter `+0x15f8`, tint 1000 / 1000 / 300, a yellow one). **Moon has no aura of its own.**
- Magic Shield (`+0x1628`, counter `+0x162c`) and Counter Burst (`+0x1630`, counter `+0x1634`) stay drawn while on: table-5 ids `0xa7d9b0` = option
  object 11000240 and `0xa7d9ba` = 11000250, chart 0 facing 8 at the player's spot (not a 10-tick flash; the hit flashes 21029 / 21030 are separate).
  OpenSF: `render_frame` (`play_ui.c`), counters in `game_power_tick`.
- **Moon's cast** (`0x43d290`) only flips `+0x15e4` and stores the level (`+0x15e8`, table 200 column `level - 1`), then recomputes the player (`0x450080`
  -> `0x4503d0`). That rebuilds the companion's record (`0x4138b0`: gear, Moon percentages, clamps) and keeps its current HP cut to the new maximum (and
  raised to the maximum only when it was below 1 while alive). It never heals; OpenSF used to fill the companion's HP on a Moon cast (wrong) and now
  clamps it (`partner_stats`).

## Belt keys (confirmed)

Keys 1..8 use belt cell (n % 4, n / 4). After a successful use the engine
removes an identical item (same category and id) from the backpack if there
is one, else the belt's own: the pocket stays filled while the backpack has
spares. A click on the belt does the same.

## UnlockSW.caf (anim 502, sheet 511) (confirmed)

`SETUNLOCKSW a` stores `a` in `player+0x159c`; the player's tick clears it,
so a script must repeat it every tick. While it is non-zero and the player
stands idle, animation 502 (one chart, 10 frames) is drawn on the player,
chart 8, at the idle animation's frame counter. The scenarios use it while
they count down a timed switch (e.g. 00010001: with MESSAGEBOXVALUE showing
the count and a tick sound every 30).

# HUD notes: the compass, the area name, and notices

Sources: ShadowFlare.exe (routine at 0x412220, script command 0x31 in the
interpreter's switch, bar routine at 0x404ee0 and its click routine, menu routine at
0x4103c0), RKC_RPGSCRN.dll (`CHARANIMBLOCK::SetPacket`, `OBJECT::SetPacket`),
`Player/Common/compasses.Caf` + `.Njp`, all 36 `Scenario.Scs`.

## The compass (animation 501) — confirmed

- It is **not** a permanent HUD element and has **no needle driven by the
  game**: the "needle" is part of the art. It is the backdrop of the
  area-name banner.
- `SETCOMPASSES msg` (script opcode 49), run only for the local player's
  script, copies the message text into the game object's area-name buffer
  (+0xa804, the same string the map window prints in its title box) and sets a
  clock (+0xa800) to 0. Every one of the 36 scenarios calls it, most of them
  from `[ENTRYSCENARIO]`, the rest (e.g. 00010000, one map with several
  floors) from the routines behind stairs.
- Each frame (33 ms tick), with n = the chart's max frame count (8):
  - clock == -1: nothing is drawn, unless the MENU (the options/system window,
    flag +0xa068) is open; then frame n-1 and the name at full strength.
  - otherwise frame = min(clock, n-1); opacity = 1000 while clock < n + 150,
    else (n + 180 - clock) * 1000 / 30; the clock then advances and returns to
    -1 at n + 180. So: 8 ticks unfolding, 150 held, 30 fading (about 6.3 s).
- Drawn as animation 501, anim 0, chart 8, on layer 16, at screen (0, 0) (the
  patterns carry their own offsets; the last frame's rect starts at (2, 1)),
  then the name at (108, 32) in (224, 224, 224) over a black copy at
  (+1, +1), both text packets with the same opacity.
- `compasses.Caf`: 1 animation, chart 8 only, 1 layer, 8 cells, all with
  status 16 (added to the screen) and `trans` 400, 500, 600, 700, 800, 900,
  1000, 1000 on patterns 0..7 (the art shrinks from 170x124 to 100x73).
- The packet's opacity multiplies the cell's: `cell.trans * opacity / 1000`
  (RKC_RPGSCRN_OBJECT::SetPacket), and status bit 16 selects the additive
  transfer. Colour arguments are all neutral.

Layers — confirmed: RKC_UPDIB keeps one virtual screen per layer and, as the
game calls it (`RKC_UPDIB_VSBLOCK::Render` with its third argument 0), composes
them from the highest index down to 0, so a lower layer is drawn on top. The
save image renders 20, 19, 18 in that order (the world). So the compass (16)
is over the world and the hover tags (17) but under the HUD bar (13), the
windows (14: STATUS, ITEM, MAGIC, …) and the menu (12); layers 0–2 (cursor
item, tooltips) are over everything.

The clock's initial value at game start is 0 (confirmed: `+0xa800` is `0x48d5f4`, past the exe's initialised data, i.e. zero-filled, and nothing but `SETCOMPASSES` and the tick `0x412345` writes it); OpenSF's `compass_show(NULL)` at each map load stands in for it.

The STATUS window's compass is part of `Status.njp` pattern 5 and unrelated;
the alignment point is still drawn on it.

## "Check Targets": the pick box around the cursor — confirmed

Sources: ShadowFlare.exe routines at 0x416bb0 (draw), 0x416fb0 (which halves
of the screen the windows cover), the pick at 0x4170f0's caller, 0x412950;
the help page's controls list.

- The help lists "Check Targets" against "L-click Near Object": it is the
  click with a reach, not a separate key. Its only picture is a square drawn
  every frame around the cursor.
- Half-size from the click range: 0, 12, 16, 24, 48 px (MINI … MAX.); none
  at MINI. Four line packets (0x204) on layer 1, over the windows and
  everything but the arrow, at opacity 300/1000 when the pick's list under the
  cursor is not empty, else 100/1000.
- Colour from the first object of that list the routine stops at (walking it
  from the end): ENEMY (object kind 2) or a scenario object whose field
  +0xec is not -1: red (255, 0, 0); ITEM on the ground (kind 3): yellow
  (224, 224, 0); PEOPLE (kind 1), other objects (kind 0): white. Kind 4 is
  skipped; COMPANION (kind 5) stops the walk only when a player flag
  (+0x158 of the player's record) is 1, otherwise it is skipped.
- Object kinds to the pick's priority slots: kind 0 OBJ., 1 PEOPLE, 2 ENEMY,
  3 ITEM, 4 none (never picked), 5 COMPANION.
- Not drawn while an item is held, during a dialogue or a modal state, over
  the half of the screen a window covers (left 0–319 or right 320–639, or
  both), or with the cursor at y >= 408 (the bar). The game's flag for it
  (+0xa944) is set to 1 at start and never changed, so the original always
  draws it; OpenSF shows it while SFlare.Cfg field 8 is ON.
- 0x412950 stores a marker (+0xa95c = 8 ticks, the target's world position,
  its id, or the player's position for -1) on every attack/use click; nothing
  in this build reads it back.

+0xec of a scenario object is the link to an enemy (see "Destructible scenery
and levers"): the box is red over such scenery whether or not its enemy still
lives (the test at 0x416bb0 only reads the field). OpenSF picks the scenery
as that enemy (hover kind 1, red) and, if the enemy is gone, as a red box with
nothing to act on (kind 5).

## The dye window (CHANGECOLOR) — confirmed

Source: ShadowFlare.exe 0x40f9e0 (draw with click = 0, click with 1),
0x410360 (Cancel), the script command 0x48, the close-all routine.

- Art: Status.njp patterns at (0, 0), their own offsets placing them: 102
  the window and 105 its labels; 106 lights OK and 104 Cancel under the
  cursor; the tab marker 108 (Weapon), 107 (Shield) or 103 (Armor); 109, a
  swatch, drawn 4x4 at (32 col, 24 row) tinted by the 16 dyes (row-major:
  dye = row * 4 + col; the same table as the equipment tints).
- Tabs and items: 0 the weapon (player +0x4f4, dye at item +0x348), 1 the
  shield (+0x4f8, dye at +0x320; offered only if it shows on the body, its
  layer >= 0), 2 the body armor (+0x4ec, +0x320). The save keeps the dye as
  the instance's tag (0..15; -1 = the item's own tint). An empty tab gives
  way to the next one, past the last to none.
- The chosen dye is framed by a 26x18 box (opacity 500, white) at
  (332 + 32 col, 187 + 24 row).
- Preview: the player's own animation, anim 0 (24 with a type 1 weapon, 25
  with type 3: the two-handed stands), facing +0xa9f0 (7 at start), frame
  from the game clock, at (269, 244), with the dyes applied.
- Clicks (open bounds): a swatch x 332..357 + 32 col, y 187..204 + 24 row;
  the tabs x 174..213 at y 199..214, 223..238, 247..262 (sound 0x3a); the
  cross x 216..314, y 180..273 in 33x31 cells, facings 5 4 3 / 6 - 2 / 7 0 1;
  Restore x 400..463, y 280..295 (dye -1); OK x 198..240, y 300..316 (keeps
  them, tells the network); Cancel x 335..451, same rows (puts the kept
  dyes back). Both close the window with sound 0x3a. Closing every window
  (ESC, another window) cancels.
- OpenSF: right click does nothing; ESC is Cancel.

## The bottom bar's animation — confirmed (`0x4039f0`, `0x403950`, 2026-12-10)

The engine keeps the widths on show between draws (constructor values: HP 206, MP 206, level counter -1) and moves them once per draw (30 a second):

- **HP bar** (Bar pattern 0, 206 px at x 81): target `w = hp * 206 / hpmax`, 1 if hp > 0 and it computes 0. The width on show `D` moves **2 px a tick** toward `w` without overshooting. Pattern 0 is drawn over `[0, w)`; while `D > w` the part `[w, D)` comes from pattern 2 (the dark trail of what was lost), while `D < w` the part `[D, w)` from pattern 1 (the bright part not yet reached).
- **MP bar** (pattern 3, 206 px at x 106): the same target, **4 px a tick**, drawn up to `D`, no trail. (OpenSF drew this bar at most 100 px long: it took the pattern's `rect` width as `right - left`; `rect` is `x, y, w, h`.)
- **Sparks**: `fps * 2` (60) slots per bar. A free slot starts a spark with probability 1 in 16 per tick (`(rand & 0x7f) / 0x78`; HP: any non-zero, MP: exactly 1) with `s = (rand & 7) + 5` and a row `0..7`. A live spark is at `x = n * n * s / 200` along the bar (HP: screen x 0x53 + x, y 0x1ab + `rand & 1` + row; MP: 0x6c + x, 0x1c6 + ...) and ends when `x >= w - 3`; it is Bar pattern 6 (a 1 x 1 dot), 1 px for even `s`, 2 px for odd. The packet is `SetPacket(block, 10, file 5, pattern 6, -1, flags 7, x, y, scale, scale, opacity)`: flags 7 = no key + additive + no clip, the scale is 1000 for even `s` and 2000 for odd, the **opacity is `(22 - 7 (s & 1)) * s`** (105..264 per mille, an additive level). OpenSF draws exactly that through `sf_draw_pattern_ex` (nearest-neighbour scale, `src = (dx - x) * sw / w`); the look is no longer a guess. OpenSF's spark randomness is its own (the game's random numbers are untouched).
- **Level**: Bar patterns `0x13 + d` (6 x 9) at y 0x1dd; x (+8, then minus `scale * 8 / 1000`) one digit 0x3c; two 0x38 and 0x41; three 0x33, 0x3c, 0x45; y also minus `scale * 12 / 1000`. A level counter takes the level; a different level starts a pop: counter 10000, then +1 a tick, and at 10008 it snaps to the level. Ones digit scale 1500 at 10000, `0x195ae2 - 166 c` at 10001..10003, else 1000; tens 1500 at 10004, `0x195cd4 - 166 c` at 10005..10007; hundreds 1500 at 10008. (OpenSF drew the level with its 7 px text font at x 50.)
- **EXP bar** (pattern 14): none at level 100; `w = exp * 109 / need` (109 when `exp >= need`), nothing at 0; tint 1500 on ticks 0 and 1 of every 4 when `w * 100 / 109 > 89`.

`sfplay --crop-bar T PCT POP` renders the bar T ticks after HP fell to PCT % (POP >= 0: the level digits at that tick of the pop).

## The STATUS window's tooltips — confirmed (ten of them, `0x405750`)

Source: ShadowFlare.exe 0x405750 (the STATUS window), 0x405590 (its numbers),
0x456550 (the text box), string at 0x47d5b8.

- **The window has ten tooltips** (the older text here said one; corrected 2026-12-10): the bowgun note below, one over each of the eight elemental-level rows and one for the experience box.
  - *Element rows*: cursor x 157..304 (`0x9d..0x130`), y `0x10a + 0x10 k .. 0x118 + 0x10 k` (k = 0..7, the row order of the art: Fire, Water, Earth, Thunder, Holy, Dark, Gel, Metal). The engine text box (below) shows `Effect of <Element>` and a second line `<stat> %+d%%` with the row's elemental level as the percent: Fire / Attack, Water / Defense, Earth / Hit Rate, Thunder / Evasion Rate, Holy / Magical Attack, Dark / Magical Defense, Gel / Magical Hit Rate, Metal / Magical Evasion Rate. When the level is 10 **and its pole's partner (`k ^ 1`) is 10 too** a third line follows: rows 0/1 `Maximum HP +10%`, 2/3 `Speed of Attack +10%`, 4/5 `Maximum MP +10%`, 6/7 `Speed of Chant +10%`. Text colour (bytes in the order the bowgun note uses, red = `0xE00000`): level > 0 `(0xE0, 0xC0, 0x80)`, = 0 `(0xE0, 0xE0, 0xE0)`, < 0 red. (Channel order confirmed: `SetStringsPacket`'s three bytes land in the palette entry as R, G, B, in RKC_UPDIB's text branch of the packet render.)
  - *Next Level*: cursor x 171..312 (`0xab..0x138`), y 59..84, level below 100: a strip of 24 characters x 13 px at (160, 81) with `Next Level` (a black shadow at +2, +1 and white text at (163, 81)) and `T13[level - 1]` ending at its right edge (the number is drawn by `0x405590` at x `0x9f + 6 * 24`). The fill and the frame of the strip are OpenSF's reading (black 600, white 500, as the other boxes); the call that draws them is not decoded.
  - With a bowgun (item type 5) in hand and a class
  other than Hunter, Attack is drawn at `pct` percent, `pct = skill * 50 / 30
  + 40` capped at 90 (skill = the engine's value 5 of the player), in the
  "lower" colour; when `pct` is not 100 and the cursor is inside x 102..201,
  y 110..129 (exclusive bounds 0x65 / 0xca, 0x6d / 0x82), the text
  `Revision of Attack (Not for Hunters):-%d%%` with `100 - pct`.
- Box: the engine's text box (0x456550) on layer 2, font 1, text colour
  0xE00000 (red, as the item tooltip's warnings), background at opacity
  600; placed at (mouse x − width / 2, mouse y + 8), kept inside 640x480, and
  framed by four white lines at opacity 500 one pixel outside it.
- No other part of the window reacts to the mouse (the class change button
  excepted, and the ten tooltips above).
- OpenSF draws all ten (`draw_sheet_tooltip`); `--crop-sheet OUT --crop-mx X --crop-my Y` hovers a spot, `--crop-bowgun` wields the bank's first bowgun for a test render. The text box's line height (12 px, 3 px of padding) is OpenSF's: only the single-line size (15 px) is confirmed.

### The number drawer `0x405590` — confirmed (2026-12-10, `draw_num8`)

Every number of the STATUS window and of the ITEM window (and so of the store, which is the same window with the
shop's list) goes through `0x405590(x, y, value, palette)`: the digits of `value` from the right, **one every 8 px**
(the font's cell is 6 px, so the digits have a 2 px gap), the last digit's cell at `x - 8`. Each digit is drawn twice, in
black at `(x - 8 - 8 i + 1, y + 3)` and in the colour at `(x - 8 - 8 i, y + 2)`. A digit is `'0' + value % 10` with C's
truncating `%`, so a negative value draws characters under `'0'` (`-3` gives `'-'`); `0` draws `0`. Palettes: 0 white
`(E0,E0,E0)`, 1 red `(E0,40,40)`, 2 gold `(E0,C0,80)` (read from the three byte tables on the stack; the byte order is the
same as the text boxes': R, G, B, confirmed from RKC_UPDIB's string-packet colour branch).

- STATUS (`x, y` as the engine passes them): level `(0x12f, 0x29)` (gold at level 100, then the word `Max` at `(0x11b, 0x43)`,
  gold, its black shadow on the same spot so it never shows, **instead of** the experience); experience `(0x12f, 0x41)` white,
  **the number alone** (the older OpenSF drew `exp / next`; the need is only in the Next Level tooltip, drawn at
  `(0x9f + 6 * 24, 0x4f)`); HP: the maximum `(0x7c, 0x59)`, a `/` (black `(0x54, 0x5c)`, white `(0x53, 0x5b)`) and the current
  value `(0x51, 0x59)`, both in the maximum's palette; Strength `(0x5f, 0x71)`, Attack `(0xc6, 0x71)`, Defense `(0x12f, 0x71)`,
  Hit `(0x96, 0x89)`, Evasion `(0x12f, 0x89)`, Walking Speed `(0x96, 0xa1)`, Attack Speed `(0x12f, 0xa1)`, MP like the HP
  at y `0xc0` (slash `y + 3` / `+ 2`), Magical Attack `(0x96, 0xd9)`, Defense `(0x12f, 0xd9)`, Hit `(0x96, 0xf1)`, Evasion
  `(0x12f, 0xf1)`.
- Palette of a stat: the effective value against the base one (`+0x38..+0x70` against the locals the gear block built):
  equal 0, above 2 (gold), below 1 (red). With a bowgun in the hand of a class other than Hunter the Attack is drawn at
  `pct` percent **in palette 2** (the code writes the constant 2; the earlier note called it the "lower" colour).
- ITEM window (`0x408a80`, window x = 320): gold `(471, 28)` white; mine power `(471, 80)` (palette from the option bonus sign:
  above 0 gold, below 0 red); stock `(446, 116)` / `/` black `(446, 118)`, white `(445, 117)` / maximum `(471, 116)` (current
  below the maximum 1, above 2); weight `(471, 224)` (red when above the effective Strength).
- OpenSF drew them at a 6 px advance, a few pixels left and up, in white. Now exact; the elemental level rows, `Max` aside,
  are not drawn by this function.

## The dropped item (ground-item object, tick `0x458930`) — confirmed from the disassembly (2026-12-10)

- **Which object:** node type 3 (id 30000000), made by `0x427970(map, item, mode, id)`; every caller passes mode 0
  (`+0xc8`), so every drop bounces. The tick takes the item's position (`item +0x48 / +0x4c`) as `+0x18 / +0x1c`, a
  judgement rectangle `(-20, -20, 19, 19)` (`+0x20`) and looks the ground model up in the character table by
  `(kind 4, item +0x34)`; **the character is the item's ground file and the animation is `item +0x38` = `ground_pat`**
  (OpenSF's choice was right).
- **Draw:** if the model has animations (`CHARANIM::GetCount() != 0`): `CHARANIMBLOCK::SetObject(model, anim = ground_pat,
  chart = 8, frame = 0, x, y, height, ...)` with the item's tint `(item +0x50, +0x54, +0x58)` as layer 0's strengths (layer 1
  stays 1000); frame **0 always** (the shipped ITEM files have one frame in chart 8 and none in chart 0, so the
  old looping frame changed nothing). A model without animations draws the object pattern `ground_pat`.
  313 of the 2860 items have a tint other than 1000: the ground look used to ignore it.
- **Bounce** (`+0xd0` phase, `+0xd4` speed = 1600, `+0xd8` gravity = 280, `+0xdc` height, set by the constructor `0x458890`): each
  tick the object is drawn at the current height and then `height += speed / 10`, `speed -= 280`; at height 0 or below it is
  set to 0 and lands: the **first landing** plays the sound and gives speed 700, the **second** settles it (`+0xc8 = 1`,
  phase 2, height 0 and speed 0 from then on). The peak is 540 and the first landing comes on tick 13.
  The sound is `0x466110(item, 2)`: `0x5d` for an accessory, `0x55` for gold (misc id 0), else `0x0f`, played in the world
  (silent beyond 3000 units of the player, `0x417260`).
- **Done 2026-12-22** (`drop_t.halo`): the **rarity 3 halo**: for rarity 3 the tick adds a second object, sheet 4 pattern `0x44` flag `0x10` at the
  drop's spot, with a strength pulsing 0, 100 .. 900, 1000, 900 .. 100 over 20 ticks (`+0xe0`), at the same height (the sheet
  is not identified: unknown which file the object table's character 4 is); the network `+0xc0` flag.
- OpenSF: `sf_drop_fall_*` (`loot.c`), the drop's actor in `play_ui.c`, the tick and the sound in `sfplay.c`;
  `sfplay --crop OUT --crop-drops T "$SF" 00000001` drops six items beside the player and shows them T ticks into the fall
  (logs the landings).

## Click reach for objects, ground items and the companion (0x449240, 0x448b50) - confirmed (2026-12-11)

The left click on a scenery object (type 0/1), a ground item (type 3) and the TAB + click on the companion (type 5) walk
to the target unless `0x441580` (the edge-to-edge gap between the player's box and the target's box) is at most
the reach `+0x3f4` = 159. OpenSF used a 300 centre distance (220 for items): now `click_in_reach` (`sf_ai_gap` against
`PLAYER_RECT`, item box -20..19, companion box = the player's). NPC talk reach: the same test with the NPC's own box (`0x449240` takes types 0 and 1 through one path, confirmed 2026-12-11; it used a 300 centre distance). OpenSF keeps its extra "blocked cell" fallback (a path that ended within 520 of an NPC behind a counter still talks): the engine's walker has no such need.

## The Identify spell's pick (player `+0x1624`) — confirmed from the disassembly (2026-12-10)

Spell 17 does not identify anything by itself: it opens the item window and waits for the player to pick an item.

- **Cast** (the blow frame, the cell with flag `0x40`, in the cast state `0x4465xx..`): `+0x1624 = 1`; if the item window flag
  `DAT_0048ce3c` is 0 it is set to 1 and the other window state words (`0x48ce30`, `0x48ce50`, `0x48ce54`, `0x48ce58`, `0x48ce64`,
  `0x48ce68`) are zeroed. MP is paid at the click like any spell.
- **Refusal** (`0x441c00`): a second Identify is refused while `+0x1624 == 1`. In practice the right click that would cast
  never gets there (below); the key cast does.
- **The pick** (`0x446320`, the item window's left click, the branch at `0x4471e8` taken when `+0x1624 != 0`): inside the window
  (x >= 320, y < 412) the click is eaten and does nothing else; on a **backpack cell** (region 9 of `0x447290`) with **nothing in the
  hand** (`DAT_0048ce34 == 0`) holding an item whose instance word `+0x1c` is 0 (not identified), it sets the word to 1
  (`0x4663c0`), counts the spell's use (`0x44f6f0(0x11, 0)`, the spell experience) and ends the mode (`+0x1624 = 0`). An already known item, an
  empty cell, a worn or stored item: nothing happens and the mode stays. There is no sound.
- **Everything else while it waits:** the left-click chain `0x4458c0` runs the HUD handlers first, then ends with `return +0x1624 == 1`, so
  walking, attacking and picking up with the left button are eaten; ground items cannot be picked up (`0x4526a0` is not called
  with `+0x1624 != 0`); the right-click chain `0x445a40` starts with "`+0x1624 == 1` -> `+0x1624 = 0`, click eaten"
  (a **right click cancels**); each tick (`0x41e4f0`) shuts the mode when the item window is shut; the cursor (`System.njp` through
  sheet 3, `0x4088b0`) is **pattern 1** instead of 0 while it waits.
- OpenSF: `game_identify_begin` / `game_identify_click` (`play_game.c`), the window's branch in `ui_mouse_click`, the eaten clicks, the
  right-click cancel, the per-frame shut test and the cursor pattern in `sfplay.c`. Replaces the instant "identify everything carried"
  of OpenSF (the IDENTIFY *script command* still does that, as the original). `sfplay --crop-identify OUT "$SF" 00000001` adds
  three items (two unknown), starts the pick, clicks a known item, an empty cell and an unknown item (logged) and shows the
  window as it waits. **Not done:** the zeroing of the other window state words (OpenSF's windows have their own flags).

## Close-all-windows (0x4170f0): its 21 call sites (read 2026-12-11)

0x4170f0 clears every window flag (0x48ce38..0x48ce6c), cancels the dye window (0x410360) and zeroes the player's trade
flags (+0x588, +0x58c). Called from: opening the Mission List (0x4050f0 twice: the bar icon and the quest banner; 0x4103c0 from the ESC
window's row), the Help (0x4103c0), a TALK box (0x430f80 twice, 0x426200 twice), TRADE (0x430f80), CHANGECOLOR (0x430f80), STARTCARDGAME
(0x430f80), WARPGATE (0x430f80), the ESC window / CLOSE tab (0x4088b0 state 3, never set; 0x445bd0 the ESC tab), the warp list's row
click (0x40c950), a modal text window each tick (0x41e4f0, `winlist_has_modal`: OpenSF only blocks the input) and the player's fall
(0x435b60). OpenSF: `win_close_others` (play_ui.c) is the routine; `ui_close_all` is called by TALK (both paths), TRADE,
STARTCARDGAME and the fall (`win_yield` with `dead`), `warp_open` by WARPGATE, `dye_open`, `missions_open`, `help_open` and the ESC
tab each call it. Not done: the quest banner click that opens the Mission List (0x4050f0), the per-tick close while a modal text
window exists, and the gating flags (a TRADE or the card game is dropped while the other is up).

## Right clicks that close windows (0x445a40 chain; confirmed 2026-12-11)

The right-click chain ends with one routine per window flag: a right click with the pointer above y 412 closes the
mission list (0x48ce54), the help (0x48ce58) and the ESC window (0x48ce5c); the dye window (0x48ce60) first puts the
three colours back (0x410360, the same as Cancel); the warp gate (0x48ce50) and the map (0x48ce64) need the click in
the left half (x < 320). OpenSF now closes the dye, ESC, map and warp gate windows on such a right click (the ESC window
applies its toggles as when it is closed by ESC); the right click no longer presses a row of the ESC window, and a right
click in the right half no longer closes the warp gate.
CHANGEPARTNER (0x450500) always brings the companion back at full HP, the same kind included.

## Screen shots: PrintScreen and Pause — confirmed

Sources: ShadowFlare.exe key handlers at 0x4026e0 (down) and 0x402840 (up),
the frame routine around its RKC_UPDIB::Render calls, 0x44e830, the save
menu's click routine; `Save/0000.Bmp`, the `ScreenShot` folder of the install.

- **PrintScreen** (VK 0x2C, on key *release*; ignored in one state, flag
  0x48d8cc): at the next frame the engine renders the whole picture queued so
  far into a 640x480 24-bit DIB and writes it to the first free
  `ScreenShot\%08d.Bmp` (relative to the game's folder; the folder ships with
  the game and is not created). The pick box (0x416bb0) and the routines after
  it in the frame are queued later, so they are not in the shot; neither is
  the mouse arrow.
- **Pause** (VK 0x13, key down) sets a flag; the frame then renders layers 20,
  19 and 18 (the world, the darkness multiply on 18) into a 516x279 24-bit
  sheet at the screen's corner (unless windows cover both halves of the
  screen), and the next pass writes its last 391x114 (screen x 125–515,
  y 165–278: the player at (195, 75)) beside the current save: its path with
  the extension swapped for `Bmp` (`Save/0000.Bmp`). That is the picture the
  load screen shows.
- The same capture runs at "Save and Return to Title" / "Save and Exit" when
  Save Image at Game End (SFlare.Cfg field 6) is ON; the save is written
  first, the picture with the next frame.
- Both files: BITMAPFILEHEADER + BITMAPINFOHEADER (40 bytes), 24 bits,
  bottom-up, no compression, rows padded to 4 bytes (`RKC_DIB::WriteFile`).
- Stride (deliberate): the engine's 24-bit stride is `((w + 1) * 3 + 3) / 4 * 4`, one pixel more than the standard
  BMP stride, which differs from `w * 3` only when `w` is a multiple of 4 (the 640-wide screenshot: 1924-byte rows;
  the 391-wide save picture is the same either way). OpenSF writes and reads the standard stride on purpose
  (`write_bmp24`, `load_bmp_rgba`), so a screenshot opens straight in ordinary viewers.
- Reading (`RKC_DIB::ReadFile(path, -1)`, confirmed; used for `Save/NNNN.Bmp` and the `.msk` files): the 54 header bytes
  are taken as they are (no `BM`, planes, compression or header-size test), the palette size comes from the bit
  count (1, 4, 8 -> 2, 16, 256 entries, right after the header), and `stride * height` bytes are read from
  `bfOffBits`; a bit count other than 1, 4, 8, 16, 24, a height that is not positive or a short file fails. OpenSF's
  `load_bmp_rgba` takes 1, 4, 8 and 24-bit files (32-bit is refused, and the old 1024-pixel size cap and the
  top-down form are gone; 16-bit loads in the engine but cannot be drawn, so it gives nothing); `sf_msk_parse`
  no longer insists on `BM` or a header size, and refuses a negative height.
- The save picture on the load screen is a DIB packet (flags 0x1005: no colour key, no clip, opacity = the screen's
  fade): drawn at its own size, and when the fade is below 1000 it is `RKC_DIB::TransferToDIBEx` at that level,
  `d * (1000 - L) / 1000 + s * L / 1000` over what is already in the view (OpenSF used to scale it towards black and
  cut it to 391 x 114; now `draw_thumb_alpha` blends over the view at the file's size).
- OpenSF: the screenshot has the size of its view (640 wide or wider); the
  Pause picture keeps the player's spot at (195, 75) in wider views and goes
  beside OpenSF's own save (`opensf.Bmp`), or with the next save when none
  is written yet. `--crop-shots DIR` writes both from a test render.

## Choosing a spell — confirmed

- F1..F9 (VK 0x70..0x78) store a slot number; the next input pass sets the
  player's selected spell to that quick slot's spell (F9 = slot 8 = the plain
  attack). No sound, no text.
- A click on a quick-slot icon of the bar selects it and plays clip 0x3a; a
  click on the attack icon the same.
- The only feedback is the bar itself: the selected slot is drawn with its
  26 px MagicIcon pattern (sheet 9, spell + 2) at y 382 instead of the 16 px
  MagicBarIcon one (sheet 10, spell + 4) at y 392; with nothing selected the
  attack icon is the big one. There is no text notice of any kind.
- "Magic Not Selected" / "R-click" / "SHIFT+L-click" belong to the HELP
  window only.

## Other messages — confirmed

- The exe has no pick-up, "inventory full", "saved" or death strings; no
  routine draws a full-width strip.
- Saving: only on the way out through the MENU (return to title / exit). For
  the frame in which it writes, the menu draws "Now saving the data" centred
  in the 288 px span from x 176, at y 170, in (128, 128, 224) over a black
  copy at (+1, +1).
- The yellow text right-aligned at the top (x = 635 - 6 * len, y 4,
  (224, 224, 0)) is the network notice ("HOST IP Address ...", 300 ticks, or
  while the MENU is open) and only exists in network play.

## Scenario script commands: confirmed semantics (executor & engine handlers)

Confirmed in `ShadowFlare.exe` (`0x004310xx` executor, `0x004136f0`, `0x00414080`, `0x00419050`, `0x0041bf00`, `0x00430b30`, `0x0045a140`, `0x0045d620`–`0x0045d850`) and validated against all 36 shipped `Scenario.Scs` files:

- `TALKPARTNERSTATUS kind dst` (`3`): opens window `1` at `y_offset = -65` showing companion `kind` (`Table.Tbd` 60 + `800 + kind` at `comp_level[kind]`), but prints the active companion's level, cap (`min(35, player_level / 3 + 2)`), and experience, and repeats defense (`raw[7]`) under `M Evasion Rate`. Stores `-1` into `dst` and fires `[TALKEND]` on dismiss.
- `HEALMENTAL` (`8`): sets current MP to maximum MP.
- `C_STOP c` (`18`), `C_MOVABLE c` (`19`), `C_ACTIONREQ c action repeat to_frame at_frame` (`20`): act on NPCs (`12xxxxxx`). `C_STOP` holds the NPC in talking pose (chart `2`, unless the last talk used window `1`); `C_MOVABLE` restores idle chart `0`. `C_ACTIONREQ` selects state `1` (stand) or `3` (talk pose), or for `action >= 4` plays chart `action - 1` once when `repeat == -1` (the only value the shipped scripts use) or, for any other repeat, loops from `at_frame` back to `to_frame` (fixed 2026-12-11; see "The people's state machine").
- `RESSURECT c x y dir` (`25`): respawns a dead enemy (`14xxxxxx`, HP `<= 0`) at `(x, y)` facing `dir` with full HP and sets `ELIV` back to `1`; no-op while alive.
- `ROUTINNET n` (`29`): when `PLAYMODE == 2` (network client), sends packet `0x22` (subcommand `6`) to the server; single-player (`0`) and host (`1`) do nothing (scripts call `ROUTIN` themselves when `PLAYMODE != 2`). Receiving a `0x22` packet with subcommand 6 runs `[ROUTIN n]` for the sending player (`0x41bf00` -> `0x4309f0` -> `0x430ab0`, confirmed); which side receives it (host only, or clients after a relay) is network code and stays open (net, phase 5).
- `GETNEARPLAYERPOS c min max dstPlayer dstX dstY` (`33`): scans player slots `0..3` in the current scenario with HP `> 0`; if `c` exists and the nearest qualifying player's box distance (✔ 2026-12-14, `0x430b30`: `0x4143c0`'s edge gap between the player's 160 x 160 box and the character's box, not the point-to-box distance of `CALCMYPLAYERDIST`) is within `[min, max]` (`-1` unbounded), writes player index, X, Y, else writes `-1` to `dstPlayer` (leaving `dstX`/`dstY` unchanged). Does nothing if `c` does not exist.
- `CALCANGLE dx dy dst` (`35`): stores `(int32_t)(atan2(-dy, dx) * 180 / pi)` (truncated toward zero; `0` east, `90` north).
- `DELETEWARPGATE n` (`38`): closes the warp gate menu if it was opened by `WARPGATE n` (matching `-1 - n`).
- `GETPLAYERLIFE cur max` (`42`), `GETPLAYERMENTAL cur max` (`43`): write current and maximum HP / MP.
- `GETCHARTRANS c dst` (`47`): if `c` is a scenario object (`10xxxxxx`), writes its translucency (`0..1000`); otherwise writes nothing.
- `DRAWQUESTNAME q` (`48`): sets the HUD quest banner timer to `600` ticks for row `q` of `Table.Tbd` `41`, drawn right-aligned in quotes at `y = 368` (`0xFFE0E0E0` over black `+1,+1` shadow).
- `SETCOMPASSES msg` (`49`): copies `Scenario.Scs` string `msg` into the compass area-name banner buffer and resets its clock to `0` (when the player is in that scenario).
- `MEMORIZEMAGIC spell` (`67`), `CHECKMEMORIZEDMAGIC spell dst` (`69`): set `spell_flags[spell] = 3` / test `spell_flags[spell] == 3` (`0` or `1`).
- `GETEXPERIENCE pct` (`68`): adds `Table.Tbd` `13[level - 1][0] * pct / 100` experience (`level < 100`), leveling up at most once, clearing `exp = 0`, recalculating stats, and refilling HP/MP.
- `ENABLECLASSCHANGE n` (`70`), `GETCLASS dst` (`71`): write/read the offered class (`stats[2]` / `SF_PS_CLASS_OFFER`): `1` Warrior (`6`), `2` Hunter (`5`), `3` Wizard (`9`), `0` Novice (`16`). For unlisted values `GETCLASS` leaves `dst` untouched.
- `CHANGECOLOR` (`72`): opens the dye window (game object +0xa06c = 1), keeping the weapon's, shield's and body armor's dyes for Cancel and starting on the weapon tab; see "The dye window".

## Character animation layers and per-layer tints (confirmed)

### Player animation layers (`Player/{Male,Female}/Animation00.Caf`)

`ShadowFlare.exe` (`RKC_RPGSCRN_CHARANIMBLOCK::SetObject`) renders each frame by
filtering layers through an `i32` visibility array (`1` = draw, anything else =
skip; affects both sprites and shadows) and per-layer RGB multipliers (`i16`
per mille, `1000` = unchanged, multiplied by the character's whole-actor RGB
tint `/ 1000`). Shadows (`SF_CELL_SHADOW`, bit 8) are never tinted.

For the player (`Male`: 24 layers, `Female`: 23 layers):

| Layer | Role | When enabled | Tint source |
|---|---|---|---|
| `0` | Base body | Always | `1000` |
| `1` | Shadow (`SF_CELL_SHADOW`) | Always | Untinted |
| `2` | Slash trail (additive, attack anims only) | Melee attack states | Weapon `trail_tint` (`1000` if unarmed) |
| `3`, `4` | Weapon elemental glow (additive: fire/ice on `3`, lightning on `4`) | Equipped weapon `equip_layer2 >= 0` | Weapon `equip_tint2` (`common[19..21]`) |
| `5`–`8` | Body armor | `SF_EQUIP_BODY` `equip_layer` | `equip_tint` (or 16-color dye table if `tag` in `0..15`) |
| `9`–`11` | Shield | `SF_EQUIP_SHIELD` `equip_layer`, skipped when weapon is two-handed (`subtype == 1`, `subtype == 3`, or tail `i32[26] != 0`) | `equip_tint` (or 16-color dye table if `tag` in `0..15`) |
| `12`–`21` | Weapons (swords, rods, bows, axes, greatswords) | `SF_EQUIP_WEAPON` `equip_layer` | `equip_tint` (or 16-color dye table if `tag` in `0..15`) |

- `equip_layer2` (`Item.Ibn` `common[18]`) and `equip_tint2` (`common[19..21]`) are
  read only for the equipped weapon (some non-weapon records store uninitialized
  `0xCDCDCDCD` there).
- Weapon tail `i32[14..16]` is `trail_tint[3]` (slash trail RGB per mille),
  `i32[17]` is `equip_layer`, `i32[18..20]` is `equip_tint[3]`, and `i32[26]` is
  the two-handed flag (`two_handed`). Armor tail `i32[13]` is `equip_layer` and
  `i32[14..16]` is `equip_tint[3]`.
- When a weapon or armor instance's `tag` (the 50th `i32` of a 200-byte save
  item record) is `0..15`, the engine overrides `equip_tint` with a fixed
  16-entry RGB dye table (`0x475BF0` in `ShadowFlare.exe`, identical across all
  36 player-equipment rows `-13..22`; index `3` is `{1000, 1000, 1000}`).

### Scenario character layers (`Scenario.Mct`)

Each NPC and enemy entry in `Scenario.Mct` ends its fixed header with `i32
has_layers`. When non-zero, it is followed by `i32 nl` (`256` in all 36 shipped
`.Mct` files) and four parallel arrays of length `nl`: `i32 shown[nl]`,
`i16 red[nl]`, `i16 green[nl]`, `i16 blue[nl]`. Layers are drawn iff
`shown[l] == 1` and tinted per mille by `(red[l], green[l], blue[l])` (all
shipped character `.Caf` files use at most 7 layers).

## Mouse Item Interaction, Warehouse & Tooltips (Confirmed vs. Inferred)

### Confirmed (from original executable)

- **Warehouse list (`lists[2]` in `.Ssv`):** The third item list in a save (`lists[2]`, 9x10 grid) is the character's single-page Warehouse (`WH_LIST`), opened by script opcode `STORAGE 0` (`0x29` with operand `0`), while `STORAGE <non-zero>` toggles the 10-tab Storage.
- **Inventory & equipment hitboxes (640x480 base, right panel `x >= 320`):**
  - Equipment slots: Weapon `(480..543, 16..143)`, Helmet `(560..623, 16..79)`, Body `(560..623, 88..183)`, Shield `(480..543, 160..255)`, Boots `(560..623, 192..255)`, Accessories `5..8` as 32x32 squares column-by-column at `(400, 143)`, `(400, 183)`, `(440, 143)`, `(440, 183)`.
  - Backpack: `9x4` grid of 32x32 cells at `(336, 264)`.
  - Transfer box: `(336..391, 140..211)` moves held items into Warehouse (or `SPEC_LIST0 + key_slot` for special items).
  - Landmine box: `(336..381, 88..133)` withdraws/deposits `SF_ITEM_MISC` id `1` (`mines`).
- **Grid placement & cursor holding:**
  - Held item icon is drawn centered at `(mx - w*16, my - h*16)`. Placement center-snaps `(mx - w*16 - grid_x0) / 32`, allowing placement on 0 overlaps or swap on 1 overlap (merging gold piles up to `10000`).
  - Equipping requires `identified != 0`, `req_level <= level`, matching slot type (and `inv_w == 1` for accessories). Unidentified items (`rarity` 1 or 2) draw `Status.njp` pattern `17`; durability `<= 9%` blinks (solid at `0`) `Status.njp` pattern `16`; a shield equipped alongside a two-handed weapon renders at 30% alpha.
  - Dropping a held item outside UI windows/HUD spawns a ground drop `200` world units from the player in 8-way direction toward cursor.
  - Item SFX IDs (`Voice00.Voc`): `0x55` gold, `0x5d` accessory, `0x30`/`0x2f` bag lift/place (`weight < 60` vs `>= 60`), `0x31` equip, `0x0f` drop to ground.
- **Hover Tooltip (the original's, read from 0x409160 / 0x409a60 / 0x40aed0 in the exe's disassembly; OpenSF 2026-12-11):**
  - Appears after the cursor rests over an item (`tip_rest > 2` ticks, `> 1` in a store; the third argument of 0x409160 is 0 in the store, 1 for what the player carries).
  - It is the engine's **text box** (0x456550, flags `0x21`: filled at opacity 600, **no shadow**, font 1, 6 x 12 cells), one **fixed-pitch text** in **one colour, the item's rarity** (1 `0x8080C0`, 2 `0xE0C080`, 3 `0xE0805C`, else `0xE0E0E0`; the whole text, not only the name), and a **second text box of the same size and place** (flags `0x20`: text only, `0xE00000`) holding the same lines with only the red values. Box: `6 * longest line + 8` by `12 * lines + 8`, top left at (mouse x - width / 2, mouse y + 8) in the 640 x 480 frame, x and y at least 1, `x + w >= 640` -> `640 - w`, `y + h >= 480` -> `480 - h`; four white lines at opacity 500 one pixel outside; text at (x + 4, y + 4 + 12 i).
  - Text: `[name]` (an unidentified item by its base name), then (unless it is an accessory wider than one cell, which shows the name only) the **base lines** (0x409a60), a **blank line**, the identified item's **option lines** (0x40aed0), a **blank line**, the **two element rows**; a blank line that nothing follows is dropped. Base lines have the label padded to column 26, a colon, `%9d`: weapon and armour: the non-zero `Attack, Hit Rate, Defense, Evasion Rate, Magical Attack, Magical Hit Rate, Magical Defense, Magical Evasion Rate, Speed of Attack, Walking Speed`, then `Durability` (always, the current one; red when it is at most a tenth of the maximum, truncating), a weapon's `Orbit Efficiency` (`%9s`: the pattern's name, then `Pierce` **joined with no space**; the even patterns' names end in the two Shift-JIS characters for "homing", which OpenSF shows when Latin-1 Accents is OFF, else "Homing"); weapon, armour and accessory: `Weight`, `Required Level` (red above the player's level); every kind: the price, **never red**: gold is `Price` (0x4661c0 with k = 0), everything else `Sale Price`, in the store the price to pay (k = 0) and in the pack what it fetches (k = 1, from 1 up, even for what no store buys), and in the pack **no line** for a special item (`key_slot != -1`). A negative base stat is red. Option lines: label padded to column 30, colon, `%+9d` (`%+8d%%` for Probability of Stiffness, Stamina / Mental Medicine and Amount of Gold, **`%8d%%` unsigned for Generation of Reflection, Reflection Rate, Incidents of Absorption and Absorption Rate**), in the order `Attack, Defense, Hit Rate, Evasion Rate, Magical Attack, Magical Defense, Magical Hit Rate, Magical Evasion Rate, Speed of Attack, Walking Speed, Maximum HP, Maximum MP, Strength, Magic Level, Probability of Stiffness, Duration of Stiffness (only when the probability is non-zero), Life Recovery, Mental Recovery / Consumption, Mental Consumption (printed negated), Generation of Reflection, Reflection Rate, Effect of Stamina Medicine, Effect of Mental Medicine, Incidents of Absorption, Absorption Rate, Amount of Gold, Effect of Mine, Number of Mines, Speed of Chant, Companion HP, ...Companion Magical Evasion Rate`, then `High damage attack` / `Avoidance of counter attacks`; red when the stored value is negative; Stiffness is shown as stored on a weapon and negated on armour and accessories; Life Recovery and Mental Recovery are `%4d.%1d%%/s` of the tenths (`-%3d.%1d%%/s` and, for Mental, the label `Mental Consumption` when negative). Element rows: `Fire   :%3d Water  :%3d Earth  :%3d Thunder:%3d` and `Holy   :%3d Dark   :%3d Gel    :%3d Metal  :%3d`, a negative value red. Translated labels are cut or padded to the same columns.
  - OpenSF's earlier tooltip (two aligned columns, only the name in the rarity colour, a shadow, red `Price` above the player's gold, `Sale Price` only in the pack, a space before `Pierce`, no blank lines, the elements in one box width of their own) is gone.

- **Gold in the warehouse:** gold is only ever piles (`SF_ITEM_MISC` id 0,
  up to 10000 each). The player's gold is the sum of the piles in the
  backpack list alone (0x466d70 over +0x514; spending takes from those
  piles, 0x466da0); piles left in the warehouse are kept but not counted.
  There is no separate gold counter; the only dialog is the amount box that
  splits a pile into the hand (see "The gold amount box").

- **Picking up a ground drop (`0x449ef0`, confirmed; `game_pickup`):** the drop is handled by kind, in this order.
  1. A special item (`common[22] >= 0`): refused when its list already holds one of that category and id (the drop stays); else it goes to its fixed cell (`common[23..24]`), even with the item window open. Clip: the item's own (below).
  2. Item window open (`0x48ce3c == 1`): the item goes to the hand, gold included, with no merging; refused when the hand is full. Clip: the item's own.
  3. Gold: the fullest backpack pile below 10000 is topped up (`pile + amount - 10000` is carried on to the next fullest pile); what is left goes in a new pile at the first free backpack spot (clip `0x30`); if nothing fits the drop stays with the reduced amount. Topped up completely: no clip.
  4. Landmine (4/1): consumed and the carried mines (`+0x328`) go up by one while below the maximum (`+0x2c0`, option 28); at the maximum the drop stays. No clip, and a mine never enters the backpack.
  5. Consumable whose tail `[0]` is non-zero (every potion and food; the data's value is a level): the first free spot of the belt, row by row. Clip `0x30`.
  6. Everything else (and a consumable that did not fit the belt): the first free backpack spot, column by column. Clip `0x30`. No room: the drop stays.
  The item's own clip (`0x466110` with `k = 0`): `0x5d` for an accessory, `0x55` for gold, else `0x30` below weight 60 and `0x2f` from 60 on. OpenSF's earlier fixed `0x37` was wrong.

### OpenSF Additions / Inferred Choices

- **Double-left-click equip/unequip/use/transfer:** Original ShadowFlare uses right-click on grid items for consumable use / gold-splitting / quick-buy; OpenSF additionally supports, with "Double Click on Items" on the OpenSF Options page (off by default), double-left-click (`<= 350 ms`, `<= 6 px`) across equipment, backpack, belt, storage/warehouse, and shop slots to unequip, equip, use, transfer, or buy.
- **Weapon `Orbit Efficiency` line:** shown like the original's (see the weapon tail table in the `Item.Ibn` section), with a space between the pattern and "Pierce" and English/Portuguese names for the homing patterns.

## Inventory text layout & world hover tags (confirmed)

### Inventory window texts and Landmine icon (`ShadowFlare.exe` `FUN_00408a80`)

All positions are in 640×480 screen coordinates (with the right-half inventory
panel starting at `x = 320`):

- `"Total Gold"` label at `(342, 30)` in `(224, 192, 128)`, gold total
  right-aligned at `x = 471, y = 30` in `(224, 224, 224)`.
- Landmine icon: `Status.njp` pattern `67` (`0x43`) drawn at `(320, 0)` (its
  part sits at `(336, 84)`, `48x48`) whenever `mines > 0`.
- `POWER`: right-aligned at `(471, 82)` (`Table.Tbd` 23 + `SF_OPT_MINE_POWER`;
  gold if buffed, red if debuffed, white otherwise).
- `STOCK`: `mines` right-aligned at `(446, 118)`, `"/"` at `(445, 117)`,
  `mine_max` right-aligned at `(471, 118)` (red if below max, gold if above).
- `WEIGHT`: total weight of equipped items right-aligned at `(471, 226)` (red
  when above effective Strength).

### World hover tags (`ShadowFlare.exe` `FUN_0040ee70`)

Hovering over an enemy, NPC, named scenario object, or ground drop draws a
single-line translucent box (`alpha = 500`) with a 1 px outer black frame
(`alpha = 800`) and shadowed text (`(+1, +1)` black):

- **NPCs, scenario objects, ground drops**: box fill RGB `(0, 0, 96)`. Ground
  drops show only `"%d Gold"` (white) or the item name in rarity colour
  (rarity `1`: `(128, 128, 192)`, `2`: `(224, 192, 128)`, `3`: `(224, 128, 92)`,
  `0`: `(224, 224, 224)`).
- **Enemies**: the box fill itself acts as the HP gauge — left `hp / max_hp`
  portion in `(128, 32, 32)` and remainder in `(0, 0, 0)` (both `alpha = 500`),
  with the enemy name in `(224, 224, 224)`.

**Chests and other usable objects (2026-12-10, `0x40ee70` and `0x416bb0`; confirmed).** The original gives
them no tag and no outline. The tag's text is the scenery's own name (`+0x30`, the `Scenario.Mct` name), and
the shipped chests, troughs, levers and doors have an empty one (only the Warehouses are named), so nothing is
drawn for them; the signs are the Check Targets square around the cursor, which turns from opacity 100 to
300 (white for a kind-0 object) while something is under it, and the brightening below. OpenSF shows those, and adds, on the
"OpenSF Options" page, **Highlight Usable Objects** (on by default, 17th number of the second line of
`opensf-video.cfg`): an unnamed usable object under the cursor gets the blue tag "Use" (`ui.usable`). Off, it is
the original. (It used to draw the object 18 % brighter as well; the original's own +300 below replaced that.)

**The hovered object is drawn lighter (2026-12-14, field round 10; confirmed by running the original).** The tail
of `0x40ee70` (`0x40f836..0x40f8eb`): when the walk down the pick list settled on an object (its number, kept in
a local, is not -1), every display cell of the screen whose number is that object's gets its R, G and B strength
raised by 300 (`GetR/G/B + 0x12c`, then the three setters). It applies to whatever the tag routine stopped at:
an enemy, a person, scenery (a chest, a lever, the stand-in of an Enemy Hole: the scenery's own number, not the
enemy's), a ground item; not the local player, who is skipped. At full strength a pixel becomes
`c + (255 - c) * 300 / 1000` (measured on the opened chest of 00000001: `0.70 c + 76` on all three channels). The
routine returns before it while the gold amount box is open. OpenSF: `render_frame` (`play_ui.c`) adds 300 to the
hovered actor's tint, layer by layer (`hl`, `hl_tint`, `hl_layers`); shortcut: kind 5 (a stand-in whose enemy
is gone) is not brightened.

**The tag's plate (2026-12-14; confirmed, `0x40f012`, `0x40f15d`, `0x40f3e2`, `0x40f6f5`).** With `half =
6 * strlen / 2` (for an enemy the name has the full-width space in front, two more bytes): the plate is filled
from `(x - half - 4, top - 2)` to `(x + half + 1, top + 13)`, both corners drawn (`2 half + 6` by 16 pixels), the
outline one pixel further out on each side (opacity 800), the text at `(x - half, top)` with its shadow at
`+1, +1`. A ground item's tag uses `x + 2` and `top = y - 24` (`0x40f241..0x40f26f`). OpenSF drew the plate 2
pixels wider and 1 shorter, and an item's 2 pixels to the left (`chest`: the "Meat" tag).

**The Check Targets square's "something is in it" (2026-12-14).** The objects of the pick list count; a piece of
scenery whose MEAN flag is 0 is not in it (seen in `trap`: the jet nozzle 58000 of 00010002 under the cursor leaves
the square at opacity 100; OpenSF counted every drawn actor, `sf_actor.nopick`). Neither is an option object, a missile or an
effect (numbers from 50000000, kind 4: its place in `0x4165d0`'s order of kinds is -1; an arrow through the square leaves it at 100). `sfplay --crop OUT --crop-obj ID` (with `--crop-orig`
for the original's look) stands by scenery object ID with the cursor on it.

**Belt press (OpenSF extra, 2026-12-10).** The original shows nothing when a belt item is used (the item just
leaves the pocket, or the next of its kind refills it). The OpenSF option **Belt Press Effect** (on by default,
18th number of `opensf-video.cfg`'s second line; it replaced the first "Blink the Belt Item when Used", two white
flashes with a yellow frame, same slot) draws the pocket's icon like a pressed button after a key 1..8 or a click
on the bar uses it: 1 px down and right and 35 % darker (tint 650) for 5 ticks (33 ms each, about 150 ms), then it
returns. No flash, no brightening, no frame. When the last item left the pocket, the item that was used is still drawn
pressed for those ticks over the empty pocket. Off, nothing is drawn. `sfplay --crop OUT --crop-ops t0` uses pocket 0
and renders the first pressed frame; `a<n>` in `--crop-ops` lets n ticks pass first (`t0,a2`, `t0,a5`).

## Parity pass: combat, companion and HUD (confirmed)

### Combat, Bowgun, Regen & Death Rules

- **Bowgun non-Hunter attack scaling** (`FUN_00405750`, bowgun attack): When `class != 5` (`Hunter`) and a bowgun (`subtype == 5`) is equipped, bowgun attack (and Status sheet display) is scaled by `min(90, 40 + hunter_levels * 50 / 30)%` (minimum 1 damage), where `hunter_levels` (`FUN_00450f80(this, 5)`) counts entries equal to `5` in `class_history[0..level-1]`.
- **Bowgun spread patterns** (weapon `Item.Ibn` tail `i32[22]`, exe offset `0x100`):
  - `0`, `2`: 1 bolt (`0°`)
  - `1`: 2 parallel bolts spawned at radius `200` along `aim ± 8°`, travelling along `aim`
  - `3`, `4`: 3 bolts (`0°, ±15°`)
  - `5`, `6`: 5 bolts (`0°, ±10°, ±20°`)
  - `7`, `8`: 7 bolts (`0°, ±8°, ±16°, ±24°`)
  - even patterns above 0 home in on the target; tail[25] makes every bolt pierce
- **Spell MP cost reduction (`SF_OPT_MP_COST`, opt 19, `FUN_0044f610`)**: Summed across worn slots `0..8` (skipping shield when weapon is two-handed) and subtracted from spell cast cost as well as Magic Shield and Counter Burst per-hit MP drain, clamped to a minimum of `1`.
- **Melee reflection (`SF_OPT_REFLECT_CHANCE` = opt 20, `SF_OPT_REFLECT_VALUE` = opt 21, `FUN_0044f7a0`)**: Across worn slots `0..8` (skipping shield if two-handed), items with `opt[20] != 0` sum `opt[20]` (chance %) and `opt[21]` (reflected damage %). On melee hits while alive, if `rand() % 100 < chance`, `opt[21]` adds to Counter Burst's `T17[19]` percentage (bosses with `rank == 100` take half; minimum 1).
- **Shield Spell Exp (`FUN_00443cb0`)**: Magic Shield (spell `18`) grants 1 Spell Exp (`FUN_0044f6f0`) when reduced incoming damage is `> 19`; Counter Burst (spell `19`) likewise grants 1 Spell Exp on melee hits with `damage > 19`.
- **HP/MP % regen & special items (`FUN_0044f2f0`, `FUN_00443cb0`)**:
  - Every 3rd tick, sums worn `opt[17]` (HP regen) and `opt[18]` (MP regen), adds `+5` to HP regen if extra special item `4/98000003` is carried, adds `+5` to MP regen if `4/98000004` is carried, and adds Moon/Berserker MP drain (`T200[0]` / `T201[0]`). Each updates via `step = max * pct / 100` with a signed hundredths accumulator (`-99..99`), adding `step / 100` (HP clamped to `[1, max]`, MP to `[0, max]`).
  - Extra special item `4/98000000`: when HP drops `< 1`, consumes the item, restores HP and MP to maximum, plays SFX `0x11`, and cancels death.
- **Regeneration, whole (confirmed, 2026-12-10).** The player's HP and MP regenerate only through `0x44f2f0`, called once per
  tick for the local player (flag `+0x2d0 & 1`), and it acts only on every third tick (`DAT_0048ce98 % 3 == 0`). There is
  **no base rate**: nothing depends on class, level, time out of combat, standing still or a spell. A bare character
  with no regeneration gear never gains a point. The other writers of HP / MP found in the decomp are the drugs (`0x44a240`), the Heal
  spell, the level-up and the revival item (full refill) and the scripts' heal commands (searched by the stores to
  `+0x1a4` / `+0x1ac`, not by every indirect path). The percentages added
  into the one per-3-ticks step are the worn gear's `opt[17]` (HP) / `opt[18]` (MP) over slots 0..8 (shield skipped
  with a two-handed weapon), +5 each for the carried extra items 98000003 / 98000004, and for MP also the Moon and Berserker
  drains (the player's `+0x15e4`, `+0x15dc`). Each step is `max * pct / 100`, its remainder kept in a hundredths
  accumulator (`+0x1638` HP, `+0x163c` MP; reset to 0 when the percentage is 0); HP is clamped to `[1, max]`, MP to
  `[0, max]`. The step is in hundredths of a point, so a percentage `p` gives `max * p / 10000` points per 3 ticks (99 ms),
  about `p / 10` percent of the maximum per second: the +5 charm at 150 max HP is 0.75 point a second, a +1 item
  0.15. OpenSF used to add 1 HP and 1 MP every 1.5 s on top, 0.67 a second for everyone, stronger than a +4
  item and absent from the original
  (an invented rule, removed). `sfplay --test-regen` starts at half HP/MP and logs both once a second of play.
- **Player death (`FUN_00435b60`)**: first (`0x451d60`, local player only) one of the nine worn items (helmet, body, boots, weapon, shield, four accessories; the spare weapon set is not worn) is picked by `rand() % count` over the occupied slots, thrown to (x + 200, y) and left there as a drop with its state, the stats rebuilt; then the sound, then half the gold goes, then `rand() & 7` is the facing of effect 21010 at the body (✔ read 2026-12-10, implemented: `game_death_drop`, `game_fx_dir`). Halves carried gold (`gold -= gold / 2`), clears any cursor-held item, and plays the sex-specific death voice (`0xe - sex`: `0xd` male, `0xe` female).

### Companion State, KO Countdown & HUD Gauge (`Bar.njp` 29..32)

- **Save stat 77 (`SF_PS_COMPANION_DOWN`, player offset `0x15c`)**: respawn countdown in 33 ms ticks rather than a boolean flag. On companion KO (`hp <= 0`), the engine sets it to `900` ticks (30 s), or `600` ticks (20 s) if the player owns special item `SF_ITEM_MISC` id `98000002` (`0x5d75c82`). Each tick decrements the counter; when it reaches `0`, the companion auto-revives at the player's coordinates with full HP.
- **INACTIVE mode (`player + 0x15a0 == 1`)**: enemies ignore the companion during target acquisition (`FUN_00453e50` / `FUN_00453fa0`), and while alive in INACTIVE mode the companion regenerates `hp_max / 1000` HP per 33 ms tick using an integer remainder accumulator (`rem += hp_max % 1000`, carrying `+1` HP at `>= 1000`).
- **`TAB` modifier orders (`FUN_00441c00`)**: holding `TAB` redirects world clicks to the companion — Left-Click on enemy (attack), on ground drop (fetch/pickup within 4000 units of player), or on ground (move/jump); Right-Click dashes toward the cursor/enemy.
- **Companion HUD gauge (`System/Game/Pattern/Bar.njp`)**: drawn in 640×480 HUD coordinates when a companion is owned:
  - Pattern `30` (`0x1e`): gauge frame.
  - Pattern `29` (`0x1d`): HP fill, right-anchored width `w = hp * 109 / hp_max` (`0x6d`), clipped to `[110 - w, 396, 110, 406)` (`[0x6e - w, 0x18c, 0x6e, 0x196)`), blinking at tint `1500` on `(tick & 3) < 2` when below 30%.
  - Patterns `31` (`0x1f`) / `32` (`0x20`): Active / Inactive badge.
  - Click hitbox for Active/Inactive toggle: `x in [0, 112)`, `y in [393, 409)` (`-1 < x < 0x70`, `0x188 < y < 0x199`).

### HUD Status Icons (`System/Game/Pattern/StatusIcon.njp`)
- 11 patterns (8-bit indexed):
  - `0` (`13×18`): Active mission indicator, drawn at `(screen_w - 24, screen_h - 120)` (or `screen_w - 48` when pattern `2` is also visible) whenever any `QUESTn == 1`. Clicking `(x, screen_h - 112, 24, 16)` toggles the Mission List.
  - `2` (`14×15`, offset `3,3`): Low/broken equipment durability warning (`durability <= max * 10 / 100` on Head, Body, Feet, Weapon, or non-2H Shield). Blinks (`tick % 20 < 10`) when low, stays solid at `0` durability; drawn at `(screen_w - 24, screen_h - 120)`. Clicking toggles the ITEM window.
  - `3..10` (`12×11`): the element of an enemy, `3 + element` (Fire, Water,
    Earth, Thunder, Holy, Dark, Gel, Metal), drawn in its hover tag
    (0x40ee70, layer 17): the name follows a full-width space (SJIS 0x8140,
    12 px) and the icon sits at (text left − 2, text top + 1) in the 16 px
    bar. The element is the enemy record's +0xd8 (its opposite is
    `element ^ 1` there too) = `Scenario.Mct` w7. Confirmed. Not a status
    (poison, paralysis…) icon: the engine draws none over heads.
  - `JobIcon.njp` is loaded as sheet 6 but no packet uses that sheet: the
    class icons are unused in this build.
- Hidden whenever a right-side window (`ITEM`, `SPECIAL ITEM`, `TRADE`) is open.

### `Status.njp` Interactive Buttons
- **Change Career (`STATUS` window)**: patterns `60` (male Wizard), `61` (Hunter), `62` (female Witch), `64` (Warrior), all with baked-in `rect=(16, 64, 104, 16)`. Shown when `SF_PS_CLASS_OFFER != SF_PS_CLASS`; click hitbox `(17..112, 64..79)` accepts the offered class and plays SFX `0x40`.
- **Weapon / Shield Set `I` / `II` (`ITEM` window)**: patterns `95..100` (`0x5f..0x64`, `21×7`) at `(WIN_X + 170, 145)`, `(WIN_X + 193, 145)` (weapon) and `(WIN_X + 170, 257)`, `(WIN_X + 193, 257)` (shield). Left-clicking (as the original, `0x406aa0`; also the CapsLock key) swaps `SF_EQUIP_WEAPON`/`SF_EQUIP_SHIELD` with `SF_EQUIP_ALT_WEAPON`/`SF_EQUIP_ALT_SHIELD` (slots `9`/`10`) and plays SFX `0x3a`; right-clicking an active button toggles shared-slot lock.

### `Bar.njp` Mine Button
- Pattern `9` (`rect=(496, 424, 16, 16)`) lights up the bar's `MINE` button when carried mines > 0; clicking `(496..511, 424..439)` relative to the 640×480 bar origin lays a mine and plays SFX `0x3a`.


## The engine's font: Font01.njp — confirmed (layout), inferred (generation)

- `System/Common/Pattern/Font00.njp` and `Font01.njp` are the engine's two
  fonts. Almost every string (`SetStringsPacket` font 1, the text box, tags,
  windows) uses Font01; Font00 draws small capitals in place of lowercase.
- Pattern 0 is one 8bpp part, 96×192, rows stored bottom-up: a 16×16 grid of
  6×12 cells indexed by the byte code (cell at `(c%16)*6, (c/16)*12`). Any
  non-zero pixel is ink; the colour comes from the packet.
- Inside a cell: capitals on rows 2..9, small letters 4..9, descenders to
  row 11; the digits are bold. The advance is a fixed 6 px.
- Patterns 1..64 are the Shift-JIS full-width pages, 192x192 (a 16x16 grid of 12x12 cells, trail byte `t` at column
  `t & 15`, row `t >> 4`; pattern `lead - 0x7f` for lead 0x80..0x9f, `lead - 0xbf` for lead >= 0xe0). **Confirmed
  (2026-12-11, `RKC_UPDIB::SetStringsPacket` 0x10001c00, `RK_CheckSJIS` 0x10004ce0):** the engine reads a string as raw
  Shift-JIS bytes: a lead byte (0x80..0x9f or >= 0xe0, the engine's own looser test) plus the next byte is one 12-px glyph
  from the page, every other byte (0xa0..0xdf are the half-width katakana) a 6-px cell of pattern 0. OpenSF does this
  when the OpenSF Options switch **Latin-1 Accents** is OFF (`g_opt.latin1_accents`, 25th number of `opensf-video.cfg`'s
  second line, ON by default since the user plays in Portuguese): `draw_text` and `text_px_width` walk the string's bytes
  as they are (12 px a pair, 6 a single byte, a missing page draws nothing), and `draw_glyph` of a byte >= 0x80 draws
  that byte's cell of pattern 0. ON keeps OpenSF's Latin-1 reading (UTF-8 decoded to Latin-1, base letter plus its own
  marks). Not done with the switch OFF: text that OpenSF first converts to Latin-1 buffers (`tr_text_to_latin1`, the
  dialogue boxes) still reaches the font as Latin-1 bytes; the UTF-8 bytes of translated strings are not Shift-JIS.
- Inferred: the files are written at first run by `RKC_FONTMAKER.dll` (6×12)
  when missing, so their look can follow the system font of that machine.
  Generation (MS Mincho / MS Gothic through GDI, `SaveNJPFile`) is not ported: *replaced, shipped font files required*
  (without the files OpenSF draws its own 5x7 face).
- OpenSF (2026-12-10, confirmed against `RKC_UPDIB` 5 and `RKC_DIB` 7.1): `draw_text(x, y)` puts the **cell's top
  left** at `(x, y)`, as the engine's text packet does (the capitals' top is `y + 2`); `win_text` no longer adds 2.
  The advance is **6 px a letter and `text_px_width` is `6 n`** (it was `6 n - 1`), which is what the engine's centring
  and right alignment use. A cell that starts left of the surface (or above it) **smears like the original**: the
  transfer moves the source start but keeps the width, so the next cell's first columns (rows) show on the glyph's far
  side. **Font00.njp** (MS Mincho, `g_font0`, `text_face(0)`) is loaded and drawn where the exe uses it: the character
  name box (`0x423ca0`, (194, 411)), the save cards (`0x421e10`), the delete-save lines (`0x4228b0`, centred with `0x140 - n * 7 / 2`:
  the engine counts 7 px a letter there) and the mission text (`0x40cea0`). Not ported: the top-of-screen line of `0x41e4f0`
  (Font00, y 4 / 5, shown only in the multiplayer states). Latin-1 letters (pt_BR) are the font's base letter plus
  OpenSF's own two-row marks (over capitals: the two rows above the cell's row 2 and 1; over small letters rows 2 and 3;
  cedilla rows 10 and 11). Without the file the old 5×7 font is used.
- **Box outlines** (`RKC_DIB::DrawBox`, four `DrawLine` calls over the full sides): the four corner pixels are blended
  **twice**, visible on a translucent frame (the tooltip and text-box frames, the target box, the help's picture frame, the
  dye cell). OpenSF: `blend_frame`.

## Talk balloons: Hukidasi.njp — confirmed unless noted

Source: ShadowFlare.exe 0x456550 (text box setup), 0x456bb0 (its drawing),
0x4530c0 (the TALK box), the TALK handler at 0x431400, table at 0x480540.

- `System/Game/Pattern/Hukidasi.njp` is sheet 8 (table at 0x47f6e8). Patterns
  0..3 are 9x9 corners (top left, bottom left, top right, bottom right), 4
  is the speech tail (14x14), 5 the thought tail (three bubbles, 15x16 at
  offset 1,1). Palette: 1 white, 2 black, 3 grey 0xE0, 4 grey 0xA0.
  `Hukidasi.Sdw` is not named in the executable.
- TALK fills one of two templates: window 0 → flags 0x121 (balloon 0x101,
  speech tail), window 1 → 0x221 (balloon 0x201, thought tail).
  TALKPARTNERSTATUS uses window 1 with y −65; the partner sheet's box has
  0x261.
- Point: the speaker's screen position (world → screen at its feet) plus the
  TALK y operand, or, when it is −1 (every shipped TALK), plus the
  character's +0xe8. For a scenario NPC +0xe8 is the last word `t11` of its `Scenario.Mct` tail, -65 in all 25 (confirmed, the same value
  TALKPARTNERSTATUS passes): the balloon points 65 up from the feet; `label_y` is not the balloon's offset. **Confirmed (`0x430f80` op 2, 2026-12-11):** the speaker id is looked up in the map's object list (`0x4299e0`) and the original adds, unchanged, the word `+0xe8` of that object's body (also stored at the TALK block's `+0x28`). For an enemy that word is its defense stat (`docs/re/r2-structs.md`), for the player the experience accumulator (`0x434347`); OpenSF's minus `label_y` for an enemy and 80 for the player and objects are stand-ins for those two cases. A scan of the 36 shipped scripts finds every TALK with speaker -1 and y -1 (9 bound to NPC statuses, 202 inside routines whose speaker is the id the routine runs with) and all 211 resolve to NPCs, so the enemy and player cases never occur in the shipped data.
- Lines (0x456550, confirmed 2026-12-11): the text splits at every CR, LF or CRLF and each break makes a line, an
  empty one included, menus too (OpenSF used to squeeze the blank lines out of a menu balloon); a trailing break
  does not add a line, two do; no word wrap. The '~' pairs are removed from the width and kept as the choices.
- Choice hit test (0x457bb0, confirmed): a choice owns the cells from its first to its last character,
  `x in [col0 * 6 + 4, (col1 + 1) * 6 + 3]`, `y in [row * 12 + 4, (row + 1) * 12 + 3]` from the box's corner.
- The companion's status balloon (0x4507a0 creates it, 0x4506b0 ticks it; confirmed 2026-12-11): the sheet box
  (flags 0x261) is made at the companion's screen foot + (20, -80); every tick while the companion is in state 2 the
  tick moves it through 0x4575f0 to `(x + 20 - w / 2 - 12, y - 80 - h + 16)` (x, y the companion's current foot),
  i.e. 4 px left of the speaker-balloon rule and 64 px over the foot; with the companion not in state 2 (or gone) the
  tick deletes it. OpenSF re-anchors on the same terms (`sf_dlg.status`).
- Size (flag 0x20): `w = 6 * widest + 8`, `h = 12 * lines + 8`; box at
  `(px + 12 − w / 2, py − 16 − h)`. Text cells at `(x + 4, y + 4 + 12 * line)`,
  font 1, black.
- Drawing, all on the box's layer: white fills `(x, y−8)..(x+w−1, y+h+7)`,
  `(x−8, y)..(x, y+h−1)` and `(x+w−1, y)..(x+w+7, y+h−1)`; a rim of four lines
  on each side from 9 px out going in, colours black, black, 0xA0, 0xE0;
  corners 0 at `(x−9, y−9)`, 2 at `(x+w, y−9)`, 1 at `(x−9, y+h)`, 3 at
  `(x+w, y+h)`; tail 4 at `(x + w/2 − 5, y + h + 5)` or 5 at `(x + w/2 − 5,
  y + h + 10)`.
- Menu choices in a balloon: grey 0x606060, the selected one red.
- OpenSF: the balloon follows its speaker as the camera moves and is kept on
  screen with its rim; the engine fixes it where it opened.

## The 36 scenarios of the shipped game — confirmed

Every `Scenario/<id>` folder holds `Scenario.Mct`, `.Scs`, `.Njp`/`.Caf` and
its map. Ids are 8 hex digits; the first four read as chapter + place
(`0000` first chapter fields, `0001` Dusty Ruins, `0100` second chapter
fields, `0102..0105` its four dungeons, `9900` the Tower of Ordeal). Area and
map names from `Scenario.Mct`; counts are its objects, NPCs and enemies.
Every one loads and draws in OpenSF (`--crop`, ASan clean, 2026-12-10).

| id | area | map | objects | NPCs | enemies |
|---|---|---|---|---|---|
| `00000000` | Remote Town | f00_01 | 7 | 7 | 0 |
| `00000001` | Near the Remote Town | f00_02 | 48 | 0 | 127 |
| `00000003` | Wasteland of Hesitation | f00_04 | 63 | 0 | 125 |
| `00000004` | Iron Borderline | f00_05 | 20 | 0 | 51 |
| `00000005` | Frozen Forest | f00_06 | 34 | 0 | 98 |
| `00000006` | Wasteland of Pillars | f00_07 | 35 | 2 | 66 |
| `00010000` | Dusty Ruins | d01_01 | 63 | 0 | 87 |
| `00010001` | Dusty Ruins | d01_02 | 51 | 0 | 66 |
| `00010002` | Dusty Ruins | d01_03 | 24 | 0 | 24 |
| `00010003` | Dusty Ruins | d01_04 | 169 | 0 | 79 |
| `00010004` | Dusty Ruins | d01_05 | 27 | 0 | 8 |
| `00010005` | Dusty Ruins | d01_06 | 100 | 0 | 41 |
| `01000000` | Cold Svalt Town | f01_00 | 8 | 12 | 0 |
| `01000001` | Cold Svalt Town | f01_01 | 52 | 0 | 108 |
| `01000002` | Vaporous Forest | f01_02 | 107 | 0 | 48 |
| `01000003` | Hanged Men's Forest | f01_03 | 32 | 0 | 84 |
| `01000004` | Sea of Trees | f01_04 | 48 | 0 | 95 |
| `01020000` | Cold Ruins | d02_00 | 95 | 0 | 50 |
| `01020001` | Cold Ruins | d02_01 | 87 | 0 | 46 |
| `01020002` | Cold Ruins | d02_02 | 30 | 0 | 7 |
| `01030000` | Purgatory of Judgments | d03_00 | 124 | 0 | 48 |
| `01030001` | Purgatory of Judgments | d03_01 | 124 | 0 | 52 |
| `01030002` | Purgatory of Judgments | d03_02 | 30 | 0 | 7 |
| `01040000` | Remains of Reincarnation | d04_00 | 82 | 0 | 50 |
| `01040001` | Remains of Reincarnation | d04_01 | 52 | 0 | 64 |
| `01040002` | Remains of Reincarnation | d04_02 | 43 | 0 | 7 |
| `01050000` | Immortal Remains | d05_00 | 183 | 0 | 49 |
| `01050001` | Immortal Remains | d05_01 | 163 | 0 | 57 |
| `01050002` | Immortal Remains | d05_02 | 32 | 0 | 7 |
| `99000000` | Road to a Tower | y00_00 | 5 | 1 | 0 |
| `99000001` | Tower of Ordeal | y00_01 | 5 | 2 | 0 |
| `99000002` | Tower of Ordeal | y00_02 | 14 | 0 | 32 |
| `99000003` | Tower of Ordeal | y00_03 | 14 | 0 | 46 |
| `99000004` | Tower of Ordeal | y00_04 | 24 | 0 | 38 |
| `99000005` | Tower of Ordeal | y00_05 | 12 | 0 | 46 |
| `99000006` | Tower of Ordeal | y00_06 | 33 | 1 | 81 |

- The area names `SETCOMPASSES` shows end in a line break and can be more
  precise than the `.Mct` one (`Dusty Ruins, B3F`).
- OpenSF: PageUp / PageDown step through the folders found at start-up.

### The warp graph (every `CHANGESCENARIO` of the shipped scripts)

Every spawn id `CHANGESCENARIO` (and a save, and a warp gate) names is an
*entry*: the loader (0x426200) takes the point whose id is `entry * 4 +
player`, so each entry has four points, one per player — every map's count
is a multiple of four, and towns add 400..403 for Transport's portal
(entry 100). OpenSF is player 0 and used the raw id until 2026-12-10.

`CHANGESCENARIO scenario spawn` takes the scenario as a decimal number (the
folder is `%08d`) and a spawn id of the target's `Scenario.Mct`. Of the 112
distinct warps in the 36 scripts, 108 land on an existing folder and spawn;
every scenario can be reached from `00000000`. The other four point at
scenarios the game does not ship: `00000001` → `00000002` (spawns 0..2, from
zones 1..3) and `99000006` → `99000007` (spawn 0), cut content. OpenSF
ignores a warp to a missing scenario and leaves the player where it was.

| from | to (spawns) |
|---|---|
| `00000000` | `00000001` (0) |
| `00000001` | `00000000` (0), `00000002` (0,1,2) **missing**, `00000003` (1,2) |
| `00000003` | `00000001` (5,6), `00000004` (0,1), `00000005` (0) |
| `00000004` | `00000003` (3,4) |
| `00000005` | `00000003` (0), `00000006` (0,1) |
| `00000006` | `00000005` (1,2), `00010000` (0), `01000001` (0) |
| `00010000` | `00000006` (2), `00010000` (1,2), `00010001` (0) |
| `00010001` | `00010000` (3), `00010002` (0), `00010005` (0) |
| `00010002` | `00010001` (1), `00010003` (0) |
| `00010003` | `00010002` (1), `00010004` (0) |
| `00010004` | `00010003` (1) |
| `00010005` | `00010001` (2,3) |
| `01000000` | `01000001` (2,5) |
| `01000001` | `00000006` (3), `01000000` (0,1), `01000002` (1), `01020000` (0), `99000000` (0) |
| `01000002` | `01000001` (1), `01000003` (0), `01030000` (0) |
| `01000003` | `01000002` (0), `01040000` (0) |
| `01000004` | `01040002` (5), `01050000` (0) |
| `01020000` | `01000001` (3), `01020001` (0) |
| `01020001` | `01020000` (1), `01020001` (2,3,4,5), `01020002` (0) |
| `01020002` | `01020001` (1) |
| `01030000` | `01000002` (2), `01030001` (0,1), `01030002` (0) |
| `01030001` | `01030000` (2), `01030001` (1) |
| `01030002` | `01030000` (1), `01030002` (1,2) |
| `01040000` | `01000003` (1), `01040001` (0) |
| `01040001` | `01040000` (1), `01040001` (2,3,4,5,6,7,8,9,10), `01040002` (0) |
| `01040002` | `01000004` (1), `01040001` (1), `01040002` (1,2,3,4) |
| `01050000` | `01000004` (0), `01050001` (0) |
| `01050001` | `01030001` (1), `01050000` (1), `01050002` (0) |
| `01050002` | `01000000` (2), `01050001` (1), `01050002` (1,2,3,4) |
| `99000000` | `01000001` (4), `99000001` (0) |
| `99000001` | `99000000` (1), `99000002` (0) |
| `99000002` | `99000001` (1), `99000003` (0) |
| `99000003` | `99000002` (1), `99000004` (0) |
| `99000004` | `99000003` (1), `99000005` (0) |
| `99000005` | `99000004` (1), `99000006` (0) |
| `99000006` | `99000005` (1), `99000007` (0) **missing** |

## The player's blows by weapon, and the Warrior's three — confirmed unless noted

Source: ShadowFlare.exe 0x450630 (attack by weapon), 0x442400.. (the click
that starts it), the state switch at 0x443a80, 0x435e60 (one blow),
0x4364e0 / 0x436c20 / 0x4372b0 (the Warrior's three), 0x437910.

- Player state (`+0x314`) by weapon subtype: 0 → 8, 3 → 9, 1 → 10, 4 → 0x13,
  5 (bowgun) → 0x14, no weapon → 7. States 8/9/10 swing chart 5, 15 or 19
  and strike one target.
- Class 6 (Warrior; `+0x2c` is the class, `+0x28` the sex) turns 8/9/10 into
  0xb/0xc/0xd. 0xb/0xc are the first of three blows: 0xb → 0xe → 0x11 with
  charts 5, 7, 8 (subtype 0), 0xc → 0xf → 0x12 with charts 15, 17, 18
  (subtype 3); each starts when the last one's chart ends, the third back to
  idle. 0xd (subtype 1) is one blow of its own, chart 21 (22 and 23 are
  read too).
- Each of the three: until its chart's blow frame (cell status 0x40), the
  player steps along its facing by 0, 10, 20 .. 60 units on successive
  ticks (walls stop it); the blow strikes every enemy in reach
  (0x4417f0, not just the chosen one) with the grunt 0x60 (male) / 99
  (female); frame tick 6 plays the weapon's sound 4; the body is drawn 10
  units off to either side on alternate ticks (a shake). The third blow
  faces where the first one did.
- **Who a blow reaches (✔ 2026-12-10, `0x4415b0`, `0x441720`, `0x4417f0`, `0x441550/80`):** the reach is the player's `+0x3f4` = 159 as the *edge to edge gap*
  (`0x4143c0`, `sf_ai_gap`) between the player's 160 x 160 box and the target's box, never a distance between feet.
  States 8/9/10 and 7 strike **one** target: the clicked one (`+0x1264`) when it is living, in reach and its octant from the player is the facing or one off
  it (`0x441720`), else the nearest living enemy that passes the SELECT bit (`0x80000000` of its `+8`: MEAN not 0 and ELIV not 0) in reach with the same
  one-octant slack (`0x4415b0`; a strictly nearer one replaces, so the first of equals wins). The Warrior's first blow first asks for that one target and then
  strikes **everyone** in reach whose octant is the facing, one off or two off (`0x4417f0`, five octants, living only); the second and third blows ask for
  the list directly. State 0xd's loop passes `param_5 = 1`, which accepts every direction. OpenSF: `game_blow_targets` (`play_game.c`) with `mode` 0, 1, 2.
  Before 2026-12-10 OpenSF struck every enemy whose feet were within 260 units, whatever the facing.
- **Not done (state 0xd, `0x437910`):** a Warrior with a subtype-1 weapon spins: chart 0x15, then chart 0x16 three times over, then 0x17, a step of 30 units
  a tick along the aim angle through the swept mover, sound 4 every 8th tick, and every 6th tick everyone around is struck (all directions). OpenSF swings
  one chart-21 blow with the single-target rule.
- OpenSF: the weapon's chart for every class (it used chart 5 for all), and
  the Warrior's chain and steps. The blows have **no** shake (confirmed 2026-12-11: the only shake is the 4-tick hit counter `+0x1588`); the
  "Steady Attack" switch was removed from the OpenSF Options page and its `opensf-video.cfg` slot is read and ignored (written 0).
  The unarmed state 7 (`0x439140`) is now modelled (see the blow audit below); the bow (subtype 4, state 0x13) is still not and keeps the swing.

## The player's stagger (0x443cb0, state 4 = 0x435870) — confirmed unless noted

- A hit that takes HP rolls a stagger like an enemy's: row
  `min(damage * 50 / max HP, 49)` of Table.Tbd table 25, column 0 the
  chance (`rand() % 100 < chance`), column 1 the time in ticks. The attack
  may give its own chance/time and bonuses (spells read tables `70 + slot`
  via 0x4174b0, where `hold` holds only when both table 19 element and
  column 2 are non-zero), table 26 adds `(chance, time)` when the player's
  elemental level in the attack's element is `-10..-1`, and the player's
  worn gear resists (`0x450d90` mode 0: sum of `opt[14]`/`opt[15]`, and any
  `opt[16] != 0` prevents pushing) take away.
- While casting (states 0x16..0x24) the chance is 9999: a hit always
  interrupts. During the Warrior's chain states 0xb..0xe it is 0 unless the
  attack is a spell.
- Time is at least 1; non-holding staggers are capped to 15 ticks, plus
  any `push_delay` (attack word `0x4c`).
- State 4 plays chart 3 stretched over the time, shakes the body 10 units
  either way by tick parity, turns toward the attacker when pushed, and
  each tick pushes it `(time - t) * 120 / time` units away from the
  attacker (walls stop it), unless the player resists pushing (`+0x1578`)
  or `push_delay` (`+0x161c`) is still counting down. At tick `time - 1`
  it returns to idle. Petrified (`+0x15f0 == 2`) holds frame 0 instead and
  does not push.
- **Every hit cuts a running stagger short (✔ confirmed 2026-12-14, `0x443cb0`, the store of 0 to `+0x324` after the HP
  is taken and before the stagger roll; the same in the companion's `0x45f9f0` (`+0x16c`) and the enemies' `0x459690`
  at `0x459766` (`+0x27c`)).** Each call of the hurt routine zeroes the stagger time unless a petrifying stagger is
  running (state 4 with `+0x15f0 == 2`; companion state 5 with `+0x230 == 2`; enemy state 10 with `+0x344 == 2`).
  The state function (`0x435870`, `0x4616d0`, `0x45bb20`) turns a time of 0 into counter 0 of time 1: one full push
  of 120 units and the stagger ends. A hit whose own roll staggers sets a new time, angle and counter after the
  zeroing, so only a later hit that does **not** stagger has the effect. The angle (`+0x1580`) is the one the
  staggering blow set (its point), never a later hit's. Seen in the original: two goblins hit the player in one tick,
  the first staggered (time 10), the second did not; the player was pushed 120 units once on the first one's angle
  and was idle the tick after (OpenSF pushed ten ticks on the second goblin's angle).
- **The push is stopped by bodies** (`0x414990` with `only_walls 0`, kind mask `0xff`, in `0x435870`, `0x4616d0` and
  `0x45bb20`; ✔ confirmed: the original's player stopped 6 units into a 48-unit push step with his box one unit above
  a goblin's). OpenSF passes `game_bodies(..., 0xff)` to the swept mover of all three pushes.
- **The companion's push** (`0x4616d0`, ✔ confirmed 2026-12-14) is the player's: `r = (time - t) * 120 / time`
  in integers, the point `0x4140a0` on the angle `+0x220` (`0x414080` of the companion minus the blow's point, set
  by `0x45f9f0`), the swept mover with its box and mask `0xff`; no push while `+0x218` (hold) is set or the push
  delay `+0x250` (the attack's word `0x4c`) counts. OpenSF pushed 12 units at most (a thousandths vector).
- **The hurt routine's tail (`0x443cb0`, confirmed; implemented 2026-12-10).** Every attack that passed its hit
  roll in its caller (`0x413e00`; a miss never calls the routine) reaches the end of the routine whatever
  happened to it (a shield took it all, 0 damage, the player died): it creates the attack's word `0x22` effect
  on the player's body (chart = word `0x23`, -1 = the shared one), then the word `0x4a` effect, then, when word
  `0x48` is non-zero, with `rand() % 100 < 20` a third effect `21011 + rand % 2` on chart `rand % 8`. The
  attacks the enemies make set `0x22` and `0x48 = 1`: a blow `21000 + rand % 4` (rolled as the blow object is
  made, before the hit roll); a missile per kind (see "An enemy's missile"); a spell's own hit effect (word
  `0x48` 0); a trap's from its script (operand 13 sets `0x48`). OpenSF: `game_player_sparks` (play_game.c),
  called from `game_enemy_hits` and `game_shot_roll` after the roll passes; a spell's spark used to be made
  before its roll (it showed on misses) and a trap's only when it dealt damage. Not done: the companion's
  own tail (`0x45f9f0`) has no extra spark. `--crop X --test-foes` counts the effects over 400 blows.
- **A hit on a staggering player cuts the stagger short (`0x443cb0`, `0x435870`; confirmed 2026-12-14, `en_caster`).**
  After the wear rolls and before the HP test, the hurt routine zeroes the stagger time `+0x324` on every call (a hit
  that passed its roll: 0 damage, a shield or a lethal blow alike), except in a petrified stagger (state 4 with
  `+0x15f0 == 2`). A stagger roll that passes sets a new time and restarts the state; one that fails (or is not
  rolled) leaves the time at 0, and the state function, seeing time 0, sets counter 0 and time 1: on its next tick the
  player is pushed the full 120 units (`(1 - 0) * 120 / 1`) and the state ends (counter = time - 1). The push delay
  `+0x161c` and the push angle are kept. OpenSF: `game.hurt_cut`, set in `game_player_struck` after the wear rolls
  and cleared by a stagger that starts; the player step turns a running stagger into `t 0, time 1`.
- **A cast staggers always only in states 0x16..0x24 (`0x443cb0`, confirmed).** The hurt routine forces the stagger when
  `0x15 < state < 0x25`: the cast states of spells 0..14. Sonic Blade and the spells from Mud Javelin up (states
  `0x25..0x2b`, spells 15..21) roll the ordinary chance like any other state. OpenSF (`game.hurt_mode`, sfplay.c)
  forced the stagger for every cast before (a goblin's hit on a Counter Burst cast pushed the player 330 units; the
  original leaves him in place).
- Enemy staggers (`0x459690`, state 10 = `0x45bb20`) work the same way:
  table 24 adds by the attacker's level (`1..10`) in `enemy.element ^ 1`,
  Warrior chain steps 0 and 1 (`0x4364e0`, `0x436c20`) set `hold = 1`,
  step 2 (`0x4372b0`) uses strong 100–120 % damage, and Warrior subtype 1
  (`0x437910`, chart 21) adds `+100` chance and `opt[15] + 10` time
  without holding. In `ST_HIT` each tick pushes `(hit_time - hit_t) * 120
  / hit_time` units (integer division) when `hit_push` is set and `hit_t >= hit_delay`,
  along the angle taken when the stagger began (`+0x330`, `0x414080` of body - attacker) through `0x4140a0`
  (cos and sin cut toward zero), clamped at walls (the knockback form is from the decomp; not yet checked by a
  scenario).
- OpenSF: all of the above (resistances, element curves 24/26, spell
  tables 70–78, Warrior blow flags, per-tick knockback for both player
  and enemies, freeze/petrify non-push); a missile's push comes from a
  point behind it along its flight.
- The fall (state 5, 0x435b60): on its first tick the voice 0xe - sex,
  half the gold, effect 21010 (OPTION 11000023) on the body; then anim 4
  on the ninth chart (every facing shares it), a frame a tick, holding the
  last one. From then a counter runs; past 119 ticks (4 s) a held left
  button (+0x2d0 bit 0) asks to come back: a warp to the map's town
  (`Scenario.Mct` parent_id) at its revive entry (the next header int). The special item's revive
  plays effect 21020 (OPTION 11000060) and sound 0x11.
- OpenSF: the fall, the 120-tick wait, both effects and the warp to the
  town; Enter/Space work as the click. The hint to click shows once the
  wait is over.
- The attack's word 3 picks a mark for the stagger: 1 = sound 0x77 and
  one of effects 21015..21018 on the body for the stagger's time
  (+0x15f0 = 1), 2 = petrified (+0x15f0 = 2). An enemy's melee blow builds
  its attack with word 3 = 0 (0x45a9xx). See "Spell marks" below.

### Spell objects and their hits (confirmed unless noted)

**The spell object.** A cast creates object `10000 + spell` through
0x42fdc0, whose arguments land in these ints of the object (int index):
3 kind, 4 owner kind (0 a spot, 1 player, 4 enemy), 5 owner id, 6 target
flags, 7 target id, 8 speed (table 35 at the cast level), 9 a drawing
height (players 200; enemies 0 or 250 by spell), 10–11 the aim (double,
radians, direction (cos, −sin)), 0x11 its wait in ticks, 0x19.. the attack
(0x4d ints), 0xe7 the start distance (200), 0xe8 the cast level, 0xe9 the
pierce switch (table 21 at the cast level). Int 0x18 counts its ticks.
0x417410(spell, level, k) reads tables 17, 18, 16, 35, 21 for k = 0..4.

- Players create it on the first tick of the cast state with the wait =
  int(the index of the cast chart's first blow frame (cell status 0x40) /
  pace), i.e. the ticks until the blow (every cast state, e.g. 0x43c490,
  0x43f2e0). Fire Ball, Ice Bolt, Medusa, Mud Javelin, Flame Strike and
  Dread Deathscythe are created with target flags 0x14 and the height 200;
  Plasma, Earth Spears, Lightning Storm and Elemental Strike with target
  flags 4, height 0 and their own spot (ints 0x12/0x13) = the player's;
  Hell Fire and Ice Blast with target flags 4, aim 0 and the player's box
  (ints 0x14..0x17).
- A stagger does not touch it: the player's hit handler (0x443cb0) only
  changes the player's state, so a spell begun goes off at its wait even
  if the cast is cut short (from where the caster then stands).
- Sonic Blade is a weapon swing instead (0x43e5e0, charts 5/6, 15/16 or
  19/20 by weapon): it creates effect 21025 on the player at the start and
  the spell object at the swing's blow frame, with sound 0x9a.
- Enemies (0x45ac90) create it at their cast chart's blow frame, with
  target flags 0x13 and target id −1, except Dread Deathscythe (target the
  player or the companion); the wait is 10 for Hell Fire, Ice Blast and
  Dread Deathscythe, 0 for the others; their own spot is set for Plasma,
  Earth Spears and Lightning Storm; the height 250 for the missiles, 0 for
  the rest.
- Count tables (row 0, column level − 1): 204 is read by Flame Strike
  (0x42d6e0), Dread Deathscythe (0x42db10) and Lightning Storm (0x42e240);
  205 by Plasma (0x42b540); 206 by Earth Spears (0x42e7e0); 207 (1/3/5) by
  Elemental Strike (0x42eeb0). Table 21 is 1 for Sonic Blade from level 15
  (and Fire Ball from 15), 0 for Dread Deathscythe and Elemental Strike at
  every level. Table 35: Dread Deathscythe 91..113, Sonic Blade 70..128 (2
  a level), Elemental Strike 30..59.
- The 200/250 that the casters pass is int 9, the height; every missile
  takes its speed from int 8 (table 35: 91..113 for Fire Ball, Ice Bolt,
  Flame Strike, Medusa, Mud Javelin and Dread Deathscythe).

**Option objects** (class 50000000, 0x45e120, vtable 0x476e10: init
0x45e1a0, tick 0x45e1e0). The init copies the creation struct (0x7e ints,
filled from 0x417180's defaults) to object + 0xd0. Struct fields:

| off | meaning | default |
|---|---|---|
| +0x00/+0x04 | owner kind / id | 0 |
| +0x08 | 1 = homing (see below) | 0 |
| +0x0c | homing turn, degrees a tick (× 0.0174532889) | 0 |
| +0x10 | target flags: 1 players, 2 kind 5, 4 enemies (kind 2), 8 kind 1, 0x10 kind 0 | 0 |
| +0x14/+0x18 | target id / 1 = only that one | 0 |
| +0x1c | life in ticks (−1 = for ever) | −1 |
| +0x20..+0x2c | box | 0 |
| +0x30 | 1 = facing follows the heading each tick | 0 |
| +0x34 | chart (8 = from the angle, in the handlers) | 8 |
| +0x38 | heading (double) | 0 |
| +0x40 | 1 = walls stop it | 1 |
| +0x44 | 1 = it ends on a wall (and plays +0x1e0) | 0 |
| +0x48 | speed, units a tick | 0 |
| +0x4c/+0x50 | start | — |
| +0x54 | drawing height | 0 |
| +0x58 | animation | 0 |
| +0x70 | frames a tick × 1000 (the chart holds its last frame unless it loops) | 1000 |
| +0x8c/+0x90 | it strikes on ticks +0x8c..+0x90 (−1 = no end); +0x8c −1 = never | −1, −1 |
| +0x94 | drawn | 1 |
| +0x98 | 1 = strike every body the box overlaps; 0 = only the nearest | 0 |
| +0x9c | 1 = rides its owner | 0 |
| +0xa0 | 1 = deal damage | 1 |
| +0xa4 | the attack (0x4d ints) | — |
| +0x1d8/+0x1dc | sound (bank, id) when a blow lands | −1 |
| +0x1e0/+0x1e4 | sound on a wall or kind-0 object | −1 |
| +0x1e8 | 1 = it ends on the tick it touches a body | 0 |
| +0x1f0 | 1 = pierce: a list of the bodies struck (up to 500), each struck once, and it does not end on a touch | 0 |

The tick 0x45e1e0: (1) moves it — homing (+0x08 = 1) steps `speed` from
where it is along the heading, after turning it toward the target (by up to
+0x0c a tick; it snaps when within that) while the target is not yet behind
it on both axes as seen from the start, after which it never turns again;
otherwise its spot is start + heading × speed × n (n = 0 on its first
tick), or its owner's spot (+0x9c). (2) Within the strike window it lists
the bodies in its box (`SetJudgementObject`) and, for each one the target
flags allow (alive, not on the pierce list), marks a touch (+0x1e8 and not
+0x1f0 → it ends this tick) and, with +0x98 = 1, deals the blow at once
(hit roll 0x413e00 on magic or physical evasion by attack word 1; a landed
blow plays +0x1d8 once per tick); with +0x98 = 0 only the nearest touched
body gets it. (3) Walls (+0x40/+0x44). (4) Life.

**Dread Deathscythe** (0x42db10). N = table 204 [0][level − 1] (2..8), fan
S = N × 2.5132736 / T204[0][29] (8); blade i's angle = aim − S/2 +
(1 − N%2)·S/(2N) + i·S/(N − 1) (one blade: the aim; checked in the
disassembly: an even N leans by half a share toward +angle). On its first
tick: flash 11000027 on the caster's spot (shared chart, its length) and N
scythes 10000080 150 ahead of the caster along each angle, on the facing
chart, standing (no strike window) for the wait. When the wait is over:
N blades 10000081 from 180 ahead of the caster's spot then, facing chart,
speed int 8, life 90, box −50..50, strike window 0..∞, nearest body only,
ends on a touch unless it pierces (never: table 21 is 0), ends on walls,
hit effect 21021 (OPTION 11000080) and second effect 21022 (OPTION
11000081), both on the blade's facing chart, hit sound 20; the cast's mark
(ice) stays. Then the sound 0x5e.

**Sonic Blade** (0x42a300 for kind 10015, OPTION 10000090). One blade 200
ahead of the caster, facing chart, speed int 8 (table 35, 70..128), life
7, box −80..79, strike window 0..∞, every body in the box, ends on the
tick it touches unless it pierces (table 21: from level 15), ends on
walls, hit sound 155; word 0x23 = its facing, so the players' hit effect
21024 (OPTION 11000200, which has only facing charts) plays on it.
Effect 21025 is OPTION 11000100 (the swing's flash on the player).

**Elemental Strike** (0x42eeb0). N = table 207 [0][level − 1] (1, 3, 5).
On its first tick, flash 11000210 on the caster's spot. When the wait is
over: N orbs 10000100, orb i at angle aim − i·6.283184/N, 180 ahead of
the caster, homing on the target id at 20° a tick (players: the enemy
clicked; enemies give −1, so theirs fly straight), speed int 8, life =
its chart's length (25), box −80..79, nearest body only, ends on a touch
(pierce never: table 21 is 0) and on walls, animation 1000 × speed / 30
per mille, hit sound 20; sound 0x13. The handler keeps each orb's last
spot; once it is gone, there, every 4 ticks: 12000000 (fire), 11000033
(ice), 10000030 with 10000031 and 10000032 (lightning), 10000060 (earth,
with the screen shake 0x412690 and sound 0x16); sound 0x13 with each; box
−240..239, every body, shared chart and its length. Only the even ones,
ice (hit effect 21013) and earth (21000), have a strike window (tick 0
only; checked in the disassembly at 0x42f5d9); fire (20000) and lightning
(20005) never strike. Their attack's word 0x20 is the stage − 1
(element?). The object ends when every orb's four are out.

**The missiles: Fire Ball, Ice Bolt, Medusa, Mud Javelin** (0x42ae40,
0x42b1c0, the inline cases 10014 and 10016 of 0x429ec0). On the first tick
Fire Ball plays its flash 10000012 and Ice Bolt 11000027 on the caster's
spot (shared chart, its length; no strike). When the wait is over: one
missile 180 ahead of the caster along the aim, on its facing chart, speed
int 8, life −1 (it flies until something stops it: there is no range),
box −50..50 (Mud Javelin −80..79), strike window 0..∞, the nearest body
only, ends on a touch (pierce from table 21: Fire Ball from level 15, Ice
Bolt from level 11) and on walls, hit sound 20, nothing played on a wall
(+0x1e0 −1); then sound 0x13 (Ice Bolt 0x5e, Medusa 0x16). Mud Javelin's
object keeps the javelin's last spot; once it is gone, there: 10000111,
box −240..239, every body, striking on its tick 5 only, hit sound 20,
sound 0x16 and the screen shake (0x412690, when the player is within
3000).

**Flame Strike** (0x42d6e0). Flash 10000012 on the first tick. When the
wait is over: N = table 204 fire balls 10000010, ball i at aim − i·6.283184/N,
180 ahead of the caster, homing on the target id at 20° a tick (enemies
give −1: theirs fly straight), facing follows the heading, speed int 8,
life 90, box −80..79, nearest body, ends on a touch and on walls, hit sound
20; sound 0x13.

**Plasma** (0x42b540) and **Earth Spears** (0x42e7e0). From the wait, every
4 ticks (Earth Spears 8), strike k = 0..N−1 (N = table 205 / 206) on the
spot (object's own spot) + aim × (200k + 250) (Earth Spears 300k + 250).
If that spot's box (−100..100; −150..150) meets a wall (0x4145b0), that
strike and every later one are dropped. The test is the free-area
test (0x4145b0, only_walls 0, kind mask 2, mode 0; Lightning Storm's lanes
the same): wall objects by their exact rectangles and the judge cells, not a
wall rasterised onto cells (confirmed: OpenSF's cell grid stopped the
shaman's second bolt in `en_caster`, frame 228, that the original strikes). Plasma: 10000030 on animation
rand % 4, box −100..100, striking on its first tick only, every body, no
hit sound, with 10000031 and 10000032 that do not strike; sound 0x15.
Earth Spears: 10000060, box −150..150, the same window; sound 0x16 and the
screen shake. The object ends at wait + 4N (8N).

**Lightning Storm** (0x42e240). From the wait, every 4 ticks, four rings
(k = 0..3): N = table 204 bolts, bolt j at angle aim + j·6.283184/N,
200k + 350 from the object's own spot, each as Plasma's (10000030 on a
random animation with 10000031, 10000032); a lane whose spot meets a wall
stops for the rest of the rings. Sound 0x15 per ring. Ends at wait + 16.

The wall test of all three (✔ confirmed 2026-12-14, the three handlers call
`0x4145b0(map, -1, spot, box, only_walls 0, kind mask 2, mode 0)`) is the
engine's exact free-area test: the wall objects as rectangles, the scenery
objects (class 0, mask 2) and the judge cells with bit 0. OpenSF tested the
box against the 160-unit grid with the walls rasterised to whole cells, so a
lane near a wall was dropped that the original kept (`mage_cast2`: one lane
of Lightning Storm on two rings, one `rand() & 3` each); now
`sf_nav_area_free(.., walls_only 0, no characters, mode 0)` as the companion's
Explosion order.

**Hell Fire** (0x42a860). On tick 3 the flash 10000002 on the caster. When
the wait is over: 10000000 twice on the caster (animations 1 and 0, both
at height 200 for animation 1's length), the screen shake, sounds
0x1d and 0x17, and an unseen object (kind −1, not drawn, life 1) on the
caster with the caster's box grown by 150 a side (the player's
−230..229), striking on tick 0 every body, hit sound 20.

**Ice Blast** (0x42cd70) does not read its wait. On tick 3 it notes the
caster's spot and plays 10000051 there; L = that chart's length. Tick L:
10000050; tick L + 4: the unseen blow as Hell Fire's (box ±150 around the
caster's box, every body, hit sound 20) and the screen shake; tick L + 15:
10000052; sound 0x16 on ticks L + 6, L + 9, … L + 21; ends at L + 22.

**In OpenSF** (`game_cast_own`, `run_step`, `game_opt_shot_hits`, `game_shake` in
`play_game.c`, `sf_nav_proj_box_walkable` in `nav.c`, `blit.c`): all of the
above for both casters, including:
- Camera screen shake (`0x412690`/`0x412720`: axis 0, dur 8, amp 6 within 3000
  world units) on Mud Javelin impact, Earth Spears strikes, Hell Fire burst,
  Ice Blast tick `L + 4`, Elemental Strike stage 4, and effect `21031`. Every one of these asks for
  the shake only when the spot is within 3000 of the local player (`< 0xbb9` before `0x412690`, which
  itself allows 4000): `game_spell_shake` (✔ 2026-12-11, was 4000 at five of the six sites).
- Per-object frame cadence (`+0x70`, including Elemental Strike orb
  `(speed * 1000) / 30`) and non-looping `.Caf` animation clamping when
  `!(anim.status & 1)`.
- Draw heights (`int 9` / `+0x54`): `350` for player bolts, `400` for Hunter
  volley, `200` for player spell missiles, Hell Fire flames, Ice Blast
  `10000050`/`10000052`, and Heal `21020`, `250` for enemy spell missiles
  (`1, 2, 11, 14, 16, 21`), `0` for ground strikes/flashes (shadows stay on the
  ground).
- Full-box wall tests: `sf_nav_proj_box_walkable` over `(-half..half)` for
  flying projectiles (skipping `judge & 2` and `SF_OBJ_PASSABLE`), and
  `sf_nav_box_walkable` over `-100..100` (Plasma / Lightning Storm) and
  `-150..150` (Earth Spears).
Not done: the elements of Elemental Strike's blasts, and the kind-0/1/5
sub-targets; the old default of sound 0x13 on landing is removed: a spell plays only the sound of its own option record (confirmed). The players' homing balls and orbs seek the enemy nearest the
click (within 200).

### Spell marks (confirmed)

- The cast fills the spell object's attack (players: the state functions
  0x439730..0x43f2e0, struct at their `local_13c`; enemies: 0x45ac90,
  `local_134`), which the object's handler copies whole (`+0x19`, 0x4d
  ints) into every hit. Word 3 is the same for both casters: **1** for Ice
  Bolt (2), Ice Blast (5) and Dread Deathscythe (12), **2** for Medusa (14),
  0 for every other spell. Word 0x22 is the hit effect played on the body
  (Fire Ball and Flame Strike 20000, Hell Fire 20001, Plasma and Lightning
  Storm 20005, the ice spells 21013, Medusa 21019, Sonic Blade 21024 (the
  players' cast only), Earth Spears 21000 + rand % 4; Mud Javelin and
  Elemental Strike 21000 + rand % 4 for players, 20000 and 21000 for
  enemies; rolled once per cast). Word 0x23 is its chart (8 by default,
  0x417e70). The hit handlers (0x443cb0, 0x459690) create it on the body
  after the damage and stagger without checking whether the hit did any
  damage. Its OPTION folders: 21001 → 11000001, 21002 → 11000002, 21003 →
  11000009, 21013 → 11000026, 21019 → 11000050, 21024 → 11000200 (switch at
  0x42a000; 21015..21018 are the ice, below).
- A mark only takes when the hit starts a stagger (player 0x443cb0: state
  4 begun; enemy 0x459690: +0x254 = 1, time +0x27c ≠ 0). Mark 1 creates
  effect 21015 + rand % 4 with the stagger's time and plays sound 0x77;
  mark 2 sets +0x15f0 (player) or +0x344 (enemy) to 2.
- Effects 21015..21018 (0x42d380, an object riding the body): OPTION
  11000028 once, 11000029 + k for the given time, then 11000033.
- Petrified (mark 2): the stagger holds frame 0 and the body is drawn
  with status 0x4000, which `RKC_RPGSCRN_OBJECT::SetPacket` turns into the
  packet's 0x2000: each colour of the palette becomes its brightest
  channel (grey; 0x10 inverts it instead). The push and shake go on. While
  in a petrified stagger a new hit still takes HP but does not restart
  the stagger (both 0x443cb0 and 0x459690 skip it when state 4/10 and
  mark 2).
- OpenSF: all of that, the enemies' push aside (still one 45-unit shove
  at the hit). A shot whose landing art is its hit effect's (Fire Ball's
  10000011 = 20000) plays it once on a body.

## Title Screen and Save Slot List — confirmed

Sources: `ShadowFlare.exe` 0x420b50–0x420df0 (title assets/init/free), 0x420e60 (title loop), 0x421920–0x421bf0 (select init/dispatch/free), 0x421e10 (save slot card), 0x4228b0 (delete confirmation), 0x422e30 (load-data loop), 0x4239b0 (save scan), 0x423b60 (save delete); `System/Title/Pattern/Title.njp`, `Smoke00..09.{Caf,Njp,Sdw}`, `System/Title/Music/BGM00.Voc`, `System/Select/Pattern/Select.njp`.

### Title Screen (`0x420c40`, `0x420e60`)

- **Assets**: `System/Title/Pattern/Title.njp` (6 patterns, 4 palettes) and `Smoke00..09.{Njp,Caf}` (each `.Caf` has anim 0, chart 8 with 46 additive frames `SF_CELL_ADD`, `trans = 1000`; `Smoke00..09.Sdw` are empty). Music: `System/Title/Music/BGM00.Voc` (distinct from `System/Game/Music/BGM00.Voc`).
- **Fade & audio timing (30 ticks/s)**:
  - Fade-in over 20 ticks (`bright = (20 - c) * 50`, 0..1000).
  - Once faded in: plays `Voice00.Voc` clip `0x3e` immediately, then starts `BGM00.Voc` looping 60 ticks later (`+0x44 == 0x3c`).
  - Transition fade-out: 20 ticks (`1000..1020` → Select New Game, `2000..2020` → Select Load Game, `3000..3020` → Exit); UI alpha fades linearly over 20 ticks, background brightness fades from tick 5 to 20.
- **Layers (640×480)**:
  - Layer 3: `Title.njp` pattern 0 (640×480 logo/pipes background) and pattern 4 (copyright at `(142, 436)`, `376×24`).
  - Layer 2: 10 smoke emitters (`Smoke00..09`) drawn at `(x, y)` with chart 8 frame `tick - start[i]`:
    `(222, 282)`, `(535, 208)`, `(122, 472)`, `(562, 60)`, `(62, 54)`, `(547, 350)`, `(53, 377)`, `(566, 294)`, `(113, 473)`, `(420, 463)`.
    Each starts at `rand() % 90` and after finishing frame 45 reschedules to `tick + 46 + 30 + (rand() % 100)`.
  - The title object is `0x482770 + 0x5bc` (`0x482d2c`, built by `0x420c40` from the state switcher `0x4023d0`): `+0x0` the fade-in count (20..0), `+0x10` the tick (0 when built, drawn then counted at the end of `0x420e60`'s step, `0x4218ee`), `+0x14..` the 10 smoke starts. It stops while Character Creation runs. The difftest harness publishes `+0x10` (`TICKRUN_ADDR=0x482d3c`) to anchor `# start: title` scripts (confirmed).
  - Layer 1:
    - **NEW GAME**: `Title.njp` pattern 1 (`214, 365`, `205×23`), hitbox `215..418 × 366..387`; hidden/skipped when all 6 slots `Save/0000.Ssv`..`0005.Ssv` exist.
    - **LOAD GAME**: `Title.njp` pattern 2 (`215, 390`, `204×22`), hitbox `216..418 × 391..411`; hidden/skipped when no `Save/*.Ssv` exists.
    - **EXIT**: `Title.njp` pattern 3 (`274, 415`, `92×22`), hitbox `271..369 × 412..440`.
    - Active/hovered button is drawn at brightness 1000, inactive at 500.
    - `Font01.njp` text at `y = 460` in grey `(128, 128, 128)`: `"User:"` at `x = 8`, username at `x = 40`, `"Version %d.%03d.%03d"` (`2.001.000`) at `x = 530`.
  - Hover/selection sound: `0x3a`; confirm sound: `0x38`.

### Save Slot List (`0x421e10`, `0x4228b0`, `0x422e30`, `0x4239b0`, `0x423b60`)

- **Scanning (`0x4239b0`)**: scans `Save/0000.Ssv`..`0005.Ssv` in order, reading the `0x160`-byte header (`name[24]` + `stats[82]`) and optional matching `Save/0000.Bmp`..`0005.Bmp` (391×114 24-bit DIB). Existing saves are packed into list indices `0..count-1`; remaining slots up to 5 show `"No Data"`.
- **Layout (`Select.njp`)**:
  - Background: pattern 41 (`640×480`). Banner: pattern 37 (`"LOAD DATA"`, `(48, 16)`).
  - Preview thumbnail: drawn at `(224, 60)` (`0xe0, 0x3c`) behind frame pattern 39 (`(208, 52)`, `415×130`).
  - 6 slot cards in a 2×3 grid (`col = i & 1`, `row = i / 2`): origin `x = col * 304 + 32`, `y = row * 88 + 188`, card pattern 40 (`287×76`), hover hitbox `(x + 1 .. x + 286, y + 1 .. y + 75)`.
  - Slot number badge at `(x, y + 28)`: `Select.njp` pattern `42 + i * 4 + state` (`state = 0` selected, `3` unselected/empty, or `{3,2,1,0,0,1,2,3}[(t >> 2) & 7]` on hover).
  - Card brightness: 1000 when selected, 500 when unselected/empty. Text uses `Font00.njp` with `+1,+1` black shadow, labels `(224, 192, 128)` and values `(224, 224, 224)` scaled by brightness:
    - Line 1 (`y + 12`): `Level.` at `x + 39` (`stats[3]` at `+81`), `Job.` at `x + 104` (from `stats[1]`: 5 Hunter, 6 Warrior, 9 Wizard/Witch by `stats[0]`, 16 Mercenary, at `+134`), `Sex.` at `x + 200` (`Male`/`Female` at `+230`).
    - Line 2 (`y + 32`): `Name.` at `x + 39` (`name` at `+75`).
    - Line 3 (`y + 52`): `HP.` at `x + 39` (`stats[6]` at `+63`), `MP.` at `x + 100` (`stats[8]` at `+124`), `EXP.` at `x + 160` (`stats[48]` at `+190`).
  - Navigation buttons (`normal` / `hover` pattern, hitbox):
    - **BACK**: pat 2 / 3 (`393..465 × 451..462`, or `ESC`) → return to Title, 23 ticks after the press (the counter `+0xc` starts at 1000 and the page leaves when the next tick finds 1022).
    - **EXIT**: pat 0 / 1 (`576..632 × 8..19`) → quit at 2022.
    - **OK**: pat 4 / 5 (`567..603 × 451..462`, or `Enter` / double-click slot) → opens the mode dialog (below).
    - **DELETE**: pat 6 / 13 (`62..168 × 451..462`, or `Delete`) → open confirmation dialog.
    - All four fade by brightness (alpha stays 1000); the page fades by 10 ticks (`1000 - (c % 1000) * 100`), its background from the 6th tick over 15.
    - Keys are the key table's only (`0x47fca4`..): arrows, Enter, ESC, Delete (no WASD, no Space). UP / DOWN move the choice by 2, LEFT / RIGHT by 1, each clamped to the list (UP from slot 1 goes to 0); a change plays `0x37`. A double click is two presses within 10 ticks on the same pixel (a tick counter, not a time). Cards appear one by one (card `i` once the counter `+0x14` reaches `2i`, 125 alpha a tick for 8 ticks), none during the fade-in; once 28 is reached the counter idles at 0x40 and a hovered card's badge pulses by it.
    - A dialog dims the page behind it: `this[1]` falls by 80 a tick to 440 while input is off and climbs back by 80.
- **Delete confirmation (`0x4228b0`, `0x423b60`)**:
  - Box: `Select.njp` pattern 38 (`(176, 154)`, `288×171`).
  - Centered white text at `x = 320`: `"No.%d, %s"` (`y = 190`), `"Are you sure you want to delete"` (`y = 210`), `"this saved data?"` (`y = 230`).
  - **YES**: pat 14 / 15 (`248..296 × 276..287`); **NO**: pat 16 / 17 (`349..386 × 276..287`, default selection). Confirming deletes both the slot's `.Ssv` and `.Bmp` (`.msk` files are untouched). UP / LEFT pick YES, DOWN / RIGHT pick NO (`0x3a` when it changes); Enter on YES deletes, on NO closes; ESC closes; the mouse picks only after it has moved. Closing or deleting plays `0x37`.
- **Mode dialog (`0x424d80`, in OpenSF `play_mode.c`)**: OK opens it over the page: pattern 38 box, `ONLINE MODE` (pat 22 / 23, `220..420 × 208..219`), `SINGLE MODE` (24 / 25, `222..417 × 242..253`), `BACK` (20 / 21, `284..356 × 279..290`, or ESC). UP / DOWN move the choice (`0x3a`), Enter or a click picks. SINGLE (`0x38`) starts the game after the page fades: the counter is set to 0x1392 one tick later and the game starts when it reaches 0x13a0, 15 ticks after the choice. BACK (`0x38`) returns to the page. ONLINE leads to the network pages (`0x4253c0`, `0x425830`; net, phase 5): OpenSF shows the button and does nothing when it is chosen.
- A slot whose class is none of 5, 6, 9, 16 shows an empty Job. (the name table holds the empty string elsewhere).
- **OpenSF (`play_title.{c,h}`, `play_mode.{c,h}`, `sfplay.c`)**: `--title` starts on the Title Screen and transitions into gameplay on save load; `--crop-title OUT.png` and `--crop-saves OUT.png` render settled frames headlessly (`--crop-saves-del N` tests save deletion); `--test-title` runs the Save List's and the Character Creation page's ticks (dialogs, timers, keys) without a window. The page is a tick state machine over the original's fields; the mouse and keys are collected as edges and read by the next tick (✔ 2026-12-11).

### Character Creation (`0x4021b0`, `0x423ca0`, `0x424d80`, `0x440f70`)

- **Slot selection (`0x4021b0`)**: New Game automatically claims the lowest unused slot `Save/0000.Ssv`..`0005.Ssv` (no manual slot picker; `NEW GAME` is hidden when all 6 slots are occupied) and deletes any leftover `Save/NNNN.Bmp` in that slot. No `.Bmp` thumbnail is written until the player saves in-game.
- **No hair/skin/color picker**: `Select.njp` (66 patterns total) and `0x423ca0` offer only **Sex** (Male / Female) and **Character Name**.
- **Layout (`Select.njp`, 640×480)**:
  - Background: pattern 41 (`640×480`); banner: pattern 36 (`"CREATE NEW CHARACTER"`, `(48, 16)`, `272×40`).
  - **Male portrait** (left, `sex = 1`): pat 7 (dimmed, pal 4) / pat 8 (bright, pal 5) at `(164, 75)`, `128×316`, plus half-alpha glow pat 11 (`(185, 74)`); hitbox `168..302 × 107..378`.
  - **Female portrait** (right, `sex = 0`): pat 9 (dimmed, pal 6) / pat 10 (bright, pal 7) at `(373, 80)`, `160×310`, plus half-alpha glow pat 12 (`(385, 79)`); hitbox `390..489 × 107..374`.
  - **Name label**: pat 34 (dimmed, `(96, 410)`, `83×14`) during sex selection; pat 35 (bright) during name input.
  - **Navigation buttons**: **BACK** pat 2 / 3 (`393..465 × 451..462`), **EXIT** pat 0 / 1 (`576..632 × 8..19`), **OK** pat 4 / 5 (`567..603 × 451..462`, shown during name input when `strlen(name) >= 1`).
  - **Mode dialog (`0x424d80`..`0x425830`)**: in the original engine, confirming a name opens pat 38 (`"ONLINE MODE"` pat 22/23, `"SINGLE MODE"` pat 24/25, `"BACK"` pat 20/21; and `"CREATE GAME"` pat 26/27 / `"JOIN GAME"` pat 28/29 / IP box). Selecting Single Mode fades out over 14 ticks (`0x1392..0x13a0`, 15 ticks after the choice) and enters `00000000`; BACK in the dialog returns to the name box with the name kept. OK commits the name (and deletes the slot's old `.Bmp`); the character file is made only when SINGLE MODE is chosen.
- **Sex -> Name transition (`0x423ca0`)**:
  - Choosing Male (`sex = 1`) fades out the Female portrait over 20 ticks while sliding the Male portrait `+97` px (`0x61`) right; choosing Female (`sex = 0`) fades out the Male portrait while sliding the Female portrait `-97` px left.
  - **Name box (`0x456550`, `0x456bb0`, `0x4581c0`)**: `SetRect(190, 407, 130, 20)` (`0xbe, 0x197, 0x82, font_h + 8`), 50% black fill (`alpha = 500`), `Font00.njp` (`6×12`) text at `(194, 411)` (`0xc2, 0x19b`) in white with `+1,+1` black shadow, grey `(128,128,128)` cursor cell; max length `(130 - 8) / 6 - 1 = 19` ASCII characters (`>= 0x20`). Pressing `ESC` cancels name input and slides back to sex selection.
- **New character `.Ssv` initialization (`0x440f70`, `0x44b580`)**:
  - `stats[0] = sex` (`1` male, `0` female), `stats[1] = stats[2] = 16` (`Novice`), `stats[3] = 1` (level 1), `stats[4..18]` from `Table.Tbd` table `900` (male) or `901` (female) column `0` (`stats[7] = stats[6]` HP, `stats[9] = stats[8]` MP), `stats[19..48] = 0`, `stats[49..73]` (`class_history[0..99]`) filled with `0x10`, `stats[74] = 0`, `stats[75] = 1`, `stats[76..77] = 0`, `stats[78] = 10` (`mine_max`), `stats[79..80] = 0`, `stats[81] = 80` (`cast_speed`).
  - Spells: `nspells = 22`, `spells[0][i] = 0`, `spells[1][i] = 1`, `spells[2][i] = 0`, `quick[0..7] = -1`.
  - Companions: `nprofs = 6`, `prof_level[0..5] = 1`, `prof_exp[0..5] = 0`.
  - Equipment & inventory: `equip[2]` (`SF_EQUIP_BODY`) = `Leather Cloth` (`cat = 1, id = 0, identified = 1, dur = 100, tag = -1`, 200 bytes); `lists[0]` (backpack) and `lists[1]` (belt) each hold 4× HP Potion (`cat = 3, id = 0`) and 4× MP Potion (`cat = 3, id = 10000000`).
  - Globals & world: `vars[1][0] = 1` (`WARP0`), `store_vals[0] = 1`, `store_vals[1] = 1` (`EXSTRG0`, `EXSTRG1`), `mines = 5`, `run = 0`, `scenario_id = 0`, `spawn_id = 0`, `weapon_set = 0`, `set_lock[0..3] = 0`.
- **OpenSF (`newchar.{c,h}`, `play_select.{c,h}`, `sfplay.c`)**: `NEW GAME` on the Title Screen transitions to `play_select_run` (OK opens the mode dialog of `play_mode.c`; SINGLE MODE creates the `.Ssv` and enters scenario `00000000` after the fade; the name box is there from the click on, typing during the slide; the mouse's choice of a portrait makes no sound, only UP / LEFT / DOWN / RIGHT do (`0x3a`); no WASD or Space; BACK / EXIT leave 23 ticks after the press); `--crop-select OUT.png` renders the Character Creation screen headlessly.

## Exit Confirmations, Save & Return to Title, and Epilogue — confirmed

Sources: `ShadowFlare.exe` `0x4103c0` (ESC menu & confirmation state machine), `0x41e4f0` (game frame tick), `0x4023d0` (state switcher: 0 title / 1 select / 2 game), `0x402b30` (WndProc `0x406` & `WM_CLOSE`), `0x402240` (shutdown thread), `0x417bd0` (full-screen visual / epilogue loop), `0x412380` (credits), `0x44e830` (391×114 `.Bmp` thumbnail writer), `0x4181d0` (`.msk` writer), `Scenario/01000000/Scenario.Scs`, `System/Common/Pattern/Waiting.njp`, `System/Common/Pattern/Visual01..06.njp`.

### ESC Menu Exit & Return-to-Title Confirmations (`0x4103c0`, `0x41e4f0`)

- **Rows**: below `"HELP"`, the original ESC menu draws `"Save and Return to Title"` (`y = 0x12e..0x139` = `302..313`, `x = 0xb0..0x1cf` = `176..463`) and `"Save and Exit"` (`y = 0x13e..0x149` = `318..329`, same `x`).
- **Confirmation state (`ui + 0xa754`, `0x48d548`)**: reset to `0` whenever the ESC menu opens. Both confirmation prompts reuse the ESC menu frame (`Status.njp` pattern `58` at `(172, 76)`, `296×260`) over pattern `59` (`(176, 80)`, `288×252`, alpha `500` per mille):
  - `state == 2` (`Save and Return to Title`): `"Return to the Title Screen?"` centered in `288` px from `x = 176` at `y = 170` (`0xaa`) in `(224, 224, 224)` with `(+1, +1)` black shadow.
  - `state == 3` (`Save and Exit`): `"Is it O.K. to exit the game?"` at the same position and colour.
  - **Buttons**: `"YES"` at `(336, 202)` (`0x150, 0xca`, hitbox `336..359 × 202..213`), `"NO"` at `(384, 202)` (`0x180, 0xca`, hitbox `384..419 × 202..213`); normal `(224, 224, 224)`, hovered `(64, 64, 224)`.
  - **NO**: resets `state = 0` and plays `Voice00.Voc` clip `0x37` (returns to the ESC menu).
  - **YES**: plays clip `0x38`, writes `.Ssv` (`0x44b580`) and `.msk` (`0x4181d0`), transitions `state` to `1` (return to title) or `4` (exit), and if `Save Image at Game End` (`0x48d544 == 1`) sets `0x48d70c = 1`.
  - `state == 1` / `4`: while `0x48d70c == 1`, draws `"Now saving the data"` centered at `y = 170` in `(128, 128, 224)`. On the frame after `0x48d70c` advances to `2` (layers 20, 19, 18 rendered to the `516×279` capture buffer), `0x44e830` crops the `391×114` thumbnail (`x = 125..515, y = 165..278`, player at `(195, 75)`) to `Save/%04d.Bmp`. Then:
    - `state == 1` sets `0x48ce90 = 1`, which in `0x41e4f0` calls `0x4023d0(0, 0)` to return cleanly to the Title Screen loop.
    - `state == 4` posts `WM_USER+6` (`0x406`), saving `SFlare.Cfg` (`0x401d10`), releasing game/select/title assets (`0x401b90`), and calling `PostQuitMessage(0)`.
- **Window close (`WM_CLOSE` = `0x10`)**: in `ShadowFlare.exe` WndProc (`0x402b30`), `WM_CLOSE` jumps to `0x402f9b` (returns `0`, ignoring the OS close button). OpenSF allows `SDL_EVENT_QUIT` to exit cleanly.

### Campaign Finale, Epilogue & Credits (`0x417bd0`, `0x412380`, `Scenario/01000000`)

- **End-of-game photo / visual assets**: there is no separate `System/End/` directory or end-of-game photo file; `"Save Image at Game End"` refers to the `391×114` `.Bmp` save thumbnail (`0x44e830`). Epilogue screens live in `System/Common/Pattern/`:
  - `Waiting.njp` pattern `4` (`640×480` 8bpp): **Episode 1 Epilogue**.
  - `Visual01..06.njp`: Episode 2 intro (`01`), Episode 2 epilogue (`02`, 2 pages), Episode 3 intro (`03`), Episode 3 epilogue (`04`), Episode 4 intro (`05`), Episode 4 epilogue (`06`).
- **Campaign-end trigger**: in `Scenario/01050002/Scenario.Scs`, defeating the Gargoyles sets `QUEST10 = 2`. Returning to `Scenario/01000000/Scenario.Scs` and speaking to Captain (`12000000`) sets `SAVE11 = 2`, delivers `MSG1000030`–`MSG1000031`, and `[TALKEND 12000000]` executes `STARTVISUAL 0` (the only `STARTVISUAL` call across all 36 shipped `Scenario.Scs` files).
- **Epilogue playback (`0x417bd0`)**: fades in from black over 120 ticks, locks input until tick `300`, then bobs `WaitIcon.njp` pattern `0` at `(590 + 0/8/16, 440)` and advances on click / Enter / Escape.
- **The Captain's finale, compared by execution (✔ 2026-12-14, `tools/difftest/scenarios/epilogue.in`):** the Captain is Alex (`12000000`). His `[CHECK]` (sentence 2 of `01000000`) with `SAVE11 = 1` and `QUEST10 = 2` says MSG1000030, sets `SAVE11 = 2`, `TEMP1000002 = 80` and drops a gold pile at his feet (`CREATEITEM 4 0` with the amount in `TEMP1000033`); dismissing it runs `[TALKEND]` (sentence 24): 80 says MSG1000031 and sets 81; dismissing that runs sentence 26, `C_MOVABLE 12000000` and `STARTVISUAL 0`. After that the `[CHECK]` takes the `SAVE11 = 2` branch (MSG1000032). The picture is `Waiting.njp` pattern 4 and the game goes on under it (NPCs wander, the HUD sparks draw); a click after tick 300 ends it and the town is back; nothing else happens (no credits, no photo, no save of its own). `0x417bd0` is called from the world draw `0x4030f0` and returns 1 while the picture is up (the world draw is skipped); its first call loads the file, zeroes the page counter `+0xa990`, draws with the fade counter `+0xa98c` and then adds one to it. A save made afterwards (Save and Exit) is field for field the same as OpenSF's and the `.Bmp` thumbnail agrees to the pixel. Reached in the harness with `mksave 6 30 scenario=1000000:0 save=11:1 quest=10:2`.
- **The loading screen and the new-game wait (✔ 2026-12-11, `0x402920`, `0x41d3f0`, `0x426200`, `0x41e4f0` step 11, `0x402840`, `0x4028a0`; `loading_present`, `--crop` none):** the redraw state `0x48d8d4` is 0 when a game starts (`0x41d3f0`) and when a map change begins (`0x426200` sets it from -1 to 0 and invalidates the window), 1 once the map is loaded (`0x426200`; not on a client). While it is 0..3 the draw thread paints nothing and the window's repaint (`0x402920`) shows: black, the crossed swords (`Waiting.njp` pattern 1, 240x240 at 200,120) and the **LOADING** plate (pattern 3, 64x32 at 572,443). Its first tick (`0x41e4f0` step 11) moves 1 to 2; with `0x48d8d8` = 0 it goes straight on to -1 (the game runs, no pause), so a map change or a loaded save shows the plate only for as long as the load takes. `0x48d8d8` is set at game start to `(0x482dd0 != 1)`: `0x482dd0` is the character-select page (0 = the new-character page, 1 = the save list), so a **new game** has it 1: the state stays 2, the logic tick returns before doing anything (the game is frozen), and every repaint draws the arrow (pattern 2, 22x22) at (592 + n, 450) in place of the plate. The counter `0x48d8e0` runs 0..15 a tick and the picture is repainted when it is a multiple of 4, so the arrow steps 4 px every 4 ticks. **Enter** (released, `0x402840`) or a click in x 592..627, y 450..471 (`0x4028a0`) makes it 3 and the next tick -1: the game starts. OpenSF presents the plate once before a map load (the first one of a title session and every warp; not in crops or with a scenario on the command line) and, after a new character, holds the arrow screen on the same keys. The earlier note here that the original shows no picture on map loads was wrong: the four bitmaps `0x4016b0` paints from `Waiting.njp` (patterns 0..3) are kept for this repaint (pattern 0, the full-screen picture, is used only when `0x48d720` is 1, which nothing sets). `Waiting.njp` pattern 4 is still the epilogue picture of `0x417bd0` (above).
- **Draw details, as the original (fixed 2026-12-10):** the picture's packet has flags 5, **no colour key** (palette index 0 is painted: `sf_draw_pattern_nokey`); the icon is flag 4 (keyed). The fade uses the counter *before* the frame's increment (0 on the first frame: black), the icon uses the counter after it.
- **Credits (`0x412380`)**: triggered in the original by `ScrollLock` (`VK_SCROLL` = `0x91`, `0x48d760 = 0`). The window thread's key handler (`0x4026e0`) sets the clock (`0x48d760`, the game object's `+0xa96c`) to 0 when it is -1; the logic thread's draw (`0x412380`, called from the frame after the bar's drawing) draws the list at `t` and only then counts `t`, so the first frame after the key shows `t = 0`, and the lines run over the HUD bar, not under it (confirmed by credits.in: c01..c08 0.0% world). With "Credits after the Last Epilogue" on (OpenSF Options, off by default) OpenSF (`play_endgame.{c,h}`) follows the triggered epilogue with a black screen holding the `391×114` final world photo (captured, and saved beside the `.Ssv`, as the finale starts) and the `SHADOW FLARE STAFF` roll, then returns to the Title Screen. The original does not roll the credits at the end of the campaign: that is an OpenSF addition. `--crop-epilogue` / `--crop-endgame` render both screens headlessly; `--test-flow endgame` triggers the finale one second into a live session.



## Fight sounds, enemy damage and the landmine (ShadowFlare.exe; confirmed unless noted)

**The player's blow (0x435e60 and its three siblings 0x4364e0, 0x436c20, 0x4372b0).** On the blow frame (layer-0 cell 0x40) the player's grunt plays: man `0x60`, `0x61`, `0x62` for the first, second and third blow of the Warrior's chain (`0x60` for a single blow), woman `99`, `100`, `101` (0x63..0x65). A blow that lands on a body plays **clip 6** (`FUN_004456d0(this, 0, 6)`), once per blow, never on a miss (a miss plays effect `0x4e2c`). Tick 6 of the blow (the object's +0x30c) plays the weapon's own clip, `FUN_00466110(weapon, 4)` = 2 when the weapon weighs 60 or more, else 1; a bowgun or subtype-4 weapon (states 0x13, 0x14) plays 3; with no weapon 1. The earlier OpenSF clips (0x16 on the click, 0x13/0x17 on the hit) were guesses and are gone. No other hit sound for a melee blow exists in the executable (the blow object carries none). **Confirmed** (0x42a300, 0x45e1a0; once a tick per effect, round 12): a bolt plays clip 7 (option words 0x76/0x77); a spell plays only the sound its own option record carries (none when it has none). The old 0x13 default and 0x17 on death are gone.

**An enemy's blow (0x45a2f0).** The melee state plays **clip 6** when the blow lands on the player or the companion (`FUN_00453c60(this, 0, 6)`), not 0x15. The enemy's own animation asks for sounds through its layer-0 cell flags **0x400, 0x800 and 0x1000** (`FUN_0045a2a0`): the clip is `table[char][bit][anim]` at `.data 0x480a20` (3 x 10 ints per character 0..24), falling back to the shared table at `0x4809a8`, which only has clip 86 for animation 3. `sf_sfx_enemy_cell` holds every entry that is not -1; Goblins (char 2) have none, chars 3, 4 and 24 have many. The death cry (`0x4815d8[char]`, at the dying animation's start) is `sf_sfx_enemy_death` (goblin 104). The dying animation's own cell sounds are ticked (confirmed, `0x45c0a7..0x45c142`: layer-0 cell at the counter, `0x45a2a0` with animation 3, so the shared table's clip 86; OpenSF since 2026-12-11 in `game_corpse_tick`). **Confirmed** (done 2026-12-11): enemy shots play the option's own clip (7 for kinds 0, 1, 3; the jet strips are silent), no 0x15 default.

**Damage (0x412a40 and its callers 0x443cb0, 0x459690): rechecked, no difference found.** Hit roll `rand % 100 < clamp(hit - evasion, 20, 98)` (0x413e00); enemy to player `(rand % 3 + 9) * attack / 10 - defense * T11[resist + 10] / 10` (defense +0x1b8, x1.2 in Increased-Power Mode, magic defense +0x1c8 for spells), minimum 1; player to enemy `attack * (rand % 3 + 9, or + 10 for attack kind 1 = the Warrior's third blow) * T7[opposing level + 10] / 100 - defense`. No critical hits exist in 0x412a40. Not modelled: an attack whose word 0x25 is 1 deals its attack value as fixed damage. A well-armoured character takes very little: `sfplay --crop-fight N` prints `table ...` lines with each enemy's damage range for the loaded character (a level-5 Warrior with defense 40 takes 1..4 from a Goblin of attack 40). The original needs the target in the enemy's facing sector (its direction +-1) at the blow (confirmed, `0x453d50`; OpenSF's `sf_enemy_blow_target` does this).

**The landmine (0x42bd40; confirmed from the disassembly unless marked guess).** The mine is a pair of objects. The mine itself (kind 1000, class 20000000, tick 0x42bd40) only keeps a counter `s` (its int 0x18); on `s = 0` it makes a **child**, an option object with id 1000, and keeps its handle. The child (class 50000000, tick 0x45e1e0) is what is on the ground:

- *Look.* `OPTION/00001000` has no `.Caf`: the child's animation field (+0x58) is -1, so the option tick draws a **static pattern** of `Pattern.Njp` through `RKC_RPGSCRN_OBJECT::SetParam(pattern = +0x74, palette -1, trans 1000, status 0x100, height 0, box -150..150, colours 1000)`. Status 0x100 is the floor layer (no 0x08, so **no shadow**; no 0x10, so opaque, not added to the screen). Pattern 0 is the mine standing; the mine sets +0x74 to 1 when `s == 40` and nothing else ever touches it. Pattern 1 differs from pattern 0 in 68 pixels: three legs folded out under the body (a spike under each side and one in front). **There is no frame animation**: the only visible change is that one step at tick 40 (and the beeps).
- *Beep.* From `s > 39`, every `s % 20 == 0` (40, 60, 80...) clip **0x36** at the mine's place (range 3000). No sound at all when it is laid by the key; the bar's MINE button plays `0x3a` (the click).
- *Trigger.* The child has box -150..150, target flags 0x14 (enemies and breakable scenery; the player and companion cannot set it off), strike window `+0x8c..+0x90 = 45..-1` (its own tick counter from 45 on, for ever), `+0x98 = 0` (the nearest body only), `+0xa0 = 0` (deals no damage), `+0x1e8 = 1` (it **ends on the tick it touches a body**) and life 300. A body counts when its HP is above 0 (kind 2 also needs +0x34c = 0). So the mine **cannot go off before tick 45** even though it looks armed from 40; and a mine not owned by this player has no window at all (+0x8c = -1).
- *Blast.* The mine notices the child is gone on its next tick (so one tick after the touch, or at `s = 300` when the life runs out) and then makes the blast object `0x3e9` (OPTION 1001) at the mine's place: box -600..600, owner kind 1, target flags 0x14, strike window 0..0 (one tick), strike every body in the box (+0x98 = 1), hit 9999 (never misses), attack `T23[level - 1]` + the player's +0x2c4 (mine power), minimum 1, spark word 0x22 = `21000 + rand % 4`, life = its chart's length (21). It plays clip **0x1d** (not 0x17) at the mine. In multiplayer it also sends message 0x2d (not decoded).
- *Debris tail.* After the blast the mine object lives on to `s = 80` (it ends on that tick). `s` is 1 right after the blast. On `s = 12, 14 ... 40` it throws effects `0x3ea` and `0x3eb` (OPTION 1002 and 1003, shared chart 8, life = the chart's length 16) each at a random angle (`rand % 360`), a distance `dist` from the mine that starts at 0 and gains 50 before each throw (50, 100 ... 750). On `s = 12` it also throws four chunks: effect `0x3ed + i` (OPTION 1005..1008) each with a companion `0x3ec` (OPTION 1004), at a random angle, starting 50 out, flying at **20 units a tick** along that angle (start + heading x speed x n, n = 0 on the first tick), life 60, height 0. The charts of 1004..1007 loop (status 1). From `s = 13` the mine steers their heights with one shared velocity `v` (1500 on `s = 12`): for each chunk the companion's height becomes the chunk's, the chunk's gains `v / 10`, and if the chunk is now below 0 a flag is set; after the four, `v = 400` if the flag was set (it keeps hopping), else `v -= 100`. So a chunk rises 150 units the first tick, peaks at 1200 around ticks 14-15 after the throw, comes back to 0 at tick 30, then dips under 0 and hops on. Heights are drawn upward (screen y minus height x scale / 100).
- *Planting.* The mine key (the input state +0x1ec, polled every tick, not an edge) and the bar's MINE button (496..511 x 424..439, 640x480 bar space) both need carried mines (+0x328) > 0 and the global pause counter (0x48d5d8) at 0, then spend one, set that counter to 10, and make the mine at the player's feet with owner kind 1, target flags 0x14 and the player's level in int 0xe8 (the row of `T23`). Holding the key therefore lays one every 10 ticks while the stock lasts. There is no cap on mines lying at once other than the stock and `mine_max` (the status window's STOCK). The bar's MINE button (Bar.njp pattern 9) is drawn whenever mines > 0 (a countdown that could hide it, +0xa7e4, is never set). The status window's STOCK colour rule is as documented in "Inventory window texts".
- *First tick (confirmed 2026-12-11).* The mine is an effect-request record ticked in the effect pass, after the object pass; its child first ticks in the next frame's object pass, so the child's age is the mine's `s - 1`. The mine sees the child gone in the effect pass of the same frame, so the blast is on the touch frame (`s = 46` after a strike at child age 45; `s = 300` on expiry). OpenSF matches. A debris chunk that meets a wall stops before it and tries again from there each tick (the swept mover `0x414990`, see "The free-area test and the swept move"; ✔ 2026-12-10). A scenery piece that can be broken should also set the mine off (flag 0x10) and take the blast; OpenSF has neither. An enemy counts as touching when its body box meets the trigger box (the engine lists display rects).
- *Tests.* `sfplay --crop OUT.png --crop-mine-show N [--mine-boom T] "$SF" 00000001` lays one mine, runs N ticks (a body touches it at tick T) and draws it; `--crop-mine` blasts one under the first enemy.

## r3b parity fixes (2026-12-10, from `docs/re/r3b-divergences.md`)

### The miss text (effect 20012, `0x429ec0` case `0x4e2c`; ✔ confirmed, implemented)

- **Created** by `0x417a60(player, object)` at every failed hit roll, for the player (source type 1, spot `+0x2e8`) and/or an object (type 6: an enemy or the companion), height 400, life word 200. Twelve call sites: the player's blows (`0x435e60`, `0x4364e0`, `0x436c20`, `0x4372b0`, `0x437910`, `0x439140`), an enemy's blow on the player or the companion (`0x45a2f0`), the option object's hits (`0x45e1e0`: four sites, shown only while the record's flag at option `+0x170` is 1, always so in single player), the companion's blow (`0x45fff0`). OpenSF: `game_miss_fx` is called at the nine roll sites of `play_game.c` (player's blow, enemy's blow on the player, a player's spell on an enemy, an enemy's missile / spell / trap on the player, the companion's blow, an enemy's blow on the companion, an enemy's missile / spell / trap on the companion).
- **Tick 0** of the effect builds an option object (`OPTION 11000011`, which holds only `Pattern.Njp`, no `Animation.Caf`): at the target's spot (read once), animation -1 (a pattern, number 0), draw height `rec +0x54` = 400, life `rec +0x1c` = 35 ticks, opacity (`+0x14c`) 1000. The option object init (`0x45e1a0`) copies the 0x1f8-byte record to option `+0xd0`, so record `+k` is option `+0xd0 + k`.
- **Every later tick** (`+0x298` speed starts at 500, `+0x29c` = -100, phase `+0x2a0` = 0, alpha `+0x2a4` = 1000): `height += speed / 10` (C division, toward zero); when `height < 400` (the original compares against the limit it started from, strictly less) it is set to 400, phase 0 gives speed 300, phase 1 speed 200, and phase advances up to 3; then `speed -= 100`. At phase 3 the option's opacity is set to the alpha (floored at 0), the alpha loses 100 and the option is killed when it reaches 0. Run by hand: three bounces, dead at tick 31 (inside the option's own 35), opacity 1000, 900 ... 100 over the last ten ticks. The text rises to 550, falls, bounces twice and fades.
- **OpenSF:** `missile_t.miss` (a pseudo-effect on the missile list), `game_miss_tick`, drawn by `play_ui.c` as an `sf_actor` pattern with `height` and `alpha` (`blit.c` now honours `alpha` for patterns too). `Pattern.Njp` of `OPTION/11000011` is loaded with the item bank (`sf_item_bank.miss_pat`). `sfplay --crop OUT --crop-miss N "$SF" 00000001` puts one over the player and two enemies, N ticks old, and logs the height and opacity.
- Guess: the effect's first tick and the option's first draw are one tick apart in the engine (the effect list runs after the objects); OpenSF draws the text at height 400 on the creation tick, which can differ by one frame.

### Energy Shield, Magic Shield and Counter Burst in the hurt routine (`0x443cb0`; ✔ confirmed, implemented)

Order, as read: `D` from the record; the Energy Shield's defense percentage and the x 1.2 power timer on the defense (any kind but 3); then
1. **Magic Shield** (state `+0x1628`, kind 3 only): `D = (100 - T17[0x12]) * D / 100`, 1 when that is 0, spell exp (`0x44f6f0(0x12, 0)`, which is the use counter, **not a cancel**: the r3b note's "spell cancelled if D > 19" was wrong) when `D > 19`; flash effect 21029 (`OPTION 11000241`) and clip `0x3c` at the player; MP -= cost; at MP < 1 only this shield goes off.
2. **Energy Shield** (`+0x15ec`): with the kind not 3 and MP != 0 the whole `D` comes off MP (floor 0), none off HP; else HP -= D.
3. Death save (item 98000000), then the four wear rolls (20, 30, 30, 20 %). **The absorbed hit goes on through these and the stagger roll**; the stagger uses `D` as it was before the Energy Shield.
4. Only if HP is still above 0, with the record's word `0x26` = 1 (set only by an enemy's melee blow) and the equipment proc (`0x44f7a0`) non-zero or Counter Burst on: the percentage is the proc plus `T17[0x13]`; an enemy attacker with HP takes `D * R / 100` (halved at rank 100, minimum 1) with hit effect `0x4e2f + rand % 3` (20015..20017); clip `0x3c` plays for any enemy attacker; the equipment reflect (no Counter Burst) queues effect 20014 (`OPTION 11000013`) at the player toward the attacker's octant; Counter Burst gives spell exp when `D > 19`, queues 21030 (`OPTION 11000251`), pays its MP, and goes off at MP < 1.
5. The **player's own tick** (not the hurt routine) switches off Berserker (`+0x15dc`), Moon (`+0x15e4`) and the Energy Shield when MP == 0, and (`0x44386x`, with the other flags) the Magic Shield and Counter Burst when MP < 1. So all five go off at MP 0, one tick later; the hurt routine only ever switches off the shield it was paying.

OpenSF: `game_player_struck` in that order (damage kind = `g->hit_magic`, which the callers set; arrows and traps now use the Energy Shield and its defense percentage), `game_shield_cost`, `game_buffs_dry` (the tick; `game_buff_mp` that cleared all five from the hurt routine is gone), effects 21029, 21030, 20014 and 20015..20017 in `effect_folder`, clip `0x3c` through `game_player_sfx`. "HP above 0" is read after this and the earlier hits: `0x443cb0` takes `+0x1a4 -= D` per call and tests `HP < 1` afterwards (confirmed); OpenSF keeps `hp_unapplied` for the hits not subtracted yet. `sfplay --crop OUT --test-shield "$SF" 00000001` prints ten cases.

### The blood burst (effect 20013, clip 0x3d, attack word `0x27`; ✔ confirmed, implemented)

- **Who sets word `0x27`:** only `0x44f990`, called when the player's weapon blow record is built: eight sites (`0x435e60`, `0x4364e0`, `0x436c20`, `0x4372b0`, `0x437910` the blows, `0x437fe0` the bowgun's bolt, `0x438a90` the Hunter shot, `0x439140` the bare hand). Nothing else (an enemy, the companion, a mine, a spell) sets it; the record init (`0x417e70`) zeroes it. `0x44f990` sums the worn items' option 24 (chance) over slots 0..8 (the shield is skipped under a two-handed weapon, like option 20) and, from the items that carry a chance, option 25 (value); `rand() % 100` is **always** drawn, and the value is returned when it is below the chance, else 0. The value itself is never read: only "non-zero" matters. (The name "absorption" is the game's own: the item tooltip `0x40aed0` prints option 24 as "Incidents of Absorption" and the rate as "Absorption Rate"; the only reader of the roll is the blood.)
- **The reader** is the enemy's hurt routine `0x459690` (called only on a hit; the damage is already taken, so it bleeds on the killing blow too): it needs word `0x27 != 0` **and the attacker of type 0, the player** (the player object is looked up only then). Angle `a = atan2(player - enemy) + pi + (rand % 3000 - 1500) * 0.001`, the math angle with y up, so away from the attacker. Five effects 20013 are queued, then clip `0x3d` at the enemy.
- **Each effect 20013** (`0x429ec0` case `0x4e2d`, one tick, returns 0) makes one option object `OPTION 11000012` (`Animation.Caf`, chart 8, the shared one): life 60 ticks, box -30..30, drawn at height 250, **starts 250 units from the enemy along the angle** (`pos + 250 * (cos a, -sin a)`) and flies **100 units a tick** along it (`start + dir * speed * n`, `n` from 0), with the collision flag off so no wall stops it.
- **OpenSF:** `sf_pstat_absorb`, `game_blow_absorb` (rolled in `game_strike` and in `spawn_player_bolt`, kept in `missile_t.blood` for bolts), `game_enemy_blood` (five `MS_FX` with `fx_speed` 100 and `fx_free`), clip 0x3d at the enemy. `sfplay --crop OUT --crop-blood N "$SF" 00000001` bleeds the first enemy, N ticks old, and prints the roll's rate for a 30 % item.
- Droplets' frame rate: confirmed one frame a tick (template default word 0x1c = 1000, `0x417180`; the case never sets it).

### The companion's Explosion (state 10, `0x461c40`; the cast frame `0x4400xx`; ✔ confirmed, implemented 2026-12-10)

- **The order** is given at the cast chart's `0x40` cell of the player's cast (chart 11, the spell is not a missile; OpenSF's `game_player_cast_blow` at the blow frame): the companion is looked up by id (`+ 16000000`); it is skipped when its HP is below 0, its order cooldown `+0x210` is not 0, or its state is 7, 9 or 10; and when `0x4145b0` (the free-area test, the companion's own box on the click's ground point, mask 2) says the spot is free it gets order 6, target id -1 (none) and the click's ground point `(+0x1274, +0x1278)` (**not** the nearest enemy: a right click on an enemy aims at the ground point under it only for the ten spells listed under "Right click", Explosion is not one). The player's cast plays and its MP is spent either way. Not "teleported next to an enemy": the companion jumps to wherever you clicked.
- **The state** (counter `+0x158`, `N6` = 15 frames of chart 8 of anim 6, `N7` = 33 / 38 of anim 7): anim 6 for the first `N6` ticks (windup); at counter `N6` clip `0x2d` and the companion is put on the order's point (the target object if there is one and `0x4145b0` finds a path, else the stored point); from there the box `+0x20..+0x2c` is -320, -320, 320, 320 and anim 7 plays; the state ends at counter `N6 + N7 - 1` (48 or 53 ticks in all). The cell with status `0x40` of anim 7 (index 17 for the Hawk-line companion 0, 16 for 1 and 2: one cell each) is the blast.
- **The blast:** clip `0x2e`; the effect 21031 (`0x5227`: `OPTION 10000000` twice, animations 1 and 0 at height 200, the screen shake, clips `0x1d` and `0x17`, the same as Hell Fire's burst) on the companion; then the attack record is built from the **player's**: attacker class 0, kind 3 (magical), attacker id = the companion's, **word 4 (power) the literal 1**, the player's eight element levels, level `+0x34`, element = table 19 row 20 (6), hit word `0x24` = table 18 row 20 at the level + the player's magic hit (this word is not read by the enemy's hurt routine), the stagger arrays of `0x4174b0(20, level)`, word `0x49` = 20 (the spell exp counter, see below), hit effect (`0x22`) `21000 + rand % 4`. Every object in the 640 x 640 box that is an enemy with HP > 0 and passes `0x413e00(companion hit, enemy evasion)` is hurt (vtable `+0x14`, attacker point = the companion), so the damage is `max(1, (rand % 3 + 9) * 1 * m / 100 - magic defense)` = **1** (`m` as for any spell on an enemy); the stagger is the spell's (tables 70.. of the enemy's element, column `3 * level - 3`).
- **The level is the Elemental Strike's.** `0x451e60(owner, 0x15)` (slot 0x15 = Elemental Strike, +0x1498 array) feeds the table row 0x14 (Explosion): the player's own cast uses slot 0x14, so this is an original quirk, confirmed in the disassembly (`push 0x15` before `0x451e60`); OpenSF keeps it (`g->ps.spell_level[SF_SPELL_ELEMENTAL_STRIKE]`).
- **Found:** `0x417410(spell, level, column)` selects the table by the column: 0 -> table 17, 1 -> 18, 2 -> 16, 3 -> 35, 4 -> 21, and **every column from 5 up (5, 0x1c, 0x1d, 0x1e) returns table 19 row `spell`, column 0** (the element). So in the Explosion's record the "hold", "stagger chance" and "stagger time" words (`0x28`, `0x29`, `0x2b`) are all 6 (the element); for a spell record the hurt routine reads the per-element arrays instead, so only `hold != 0` matters.
- **Spell exp:** done, see "Spell experience" (the Explosion earns one use per enemy the blast hits). **Not done / differences:** (clip `0x2d` twice on the landing tick: done, see "The windup and the landing"); (the draw offset of the dash and explosion: done, see "The companion's draw offset"); the free-area test is `sf_nav_box_walkable`, not `0x4145b0` (its characters mask is not modelled, see the swept-move entry).
- **OpenSF:** `sf_partner_ai_order_explosion` and `exec_leap` (`src/core/partner_ai.c`; `sf_pt_tick_out.explosion`), `game_explosion` (the order), `game_explosion_blast`, `game_blast_fx` (`play_game.c`). `sfplay --crop OUT --test-partner explosion "$SF" 00000001` casts it at a point 700 east of the player with three enemies (inside the box, at its edge, outside) and prints the states, the landing and each enemy's HP; `PTTICKS=N` stops after N ticks for a picture.

### The companion's dash (state 9, `0x460a00`; ✔ confirmed, implemented 2026-12-10)

- **The hit box** is not a fixed 152: it is the companion's own box `+0x138..+0x144` times 19 / 10 (C division) added to its position, so `(-80, -80, 79, 79)` gives **(-152, -152, +150, +150)** (every companion has that box: the stat block `0x4503d0` builds it as -80, -80, 79, 79; `0x45f670` copies it to `+0x20` every tick). Tested on counter >= 10 and `counter % 4 == 0`, not during a hit-stop.
- **The object box after a leap or an explosion (confirmed by the original's box log, `partner_fight`).** The landing sets `+0x20..+0x2c` to the blow's box (`+-(+0x154 / 2)` for the Leap, +-250 in that run; -320..320 for the Explosion) and it stays so for the rest of the state and **one tick more**: the state ends, and only the next tick's copy (`0x45f670`) puts the stat block's -80..79 back. During that tick the companion is targetable again, so an enemy's distance conditions and target search (`0x4143c0` on the object box) see the big box: in `partner_fight` a goblin approaching the companion switched to its blow 4 steps early. OpenSF: `sf_partner_ai.obj_half`, `partner_rect` (play_game.c) in the enemy's gaps to the companion.
- **What the box meets** (`SetJudgementObject` on the main object block; the object must not be the companion and must pass the selection mask `0x417070(id, 0x80000000)`): a scenery object (type 0) with no link (`+0xec == -1`) and `+0xe8 == 1` runs its **`[CHECK]` block** (`0x4308c0(runner, owner % 10, id)`) when the owner is the local player, on **every** hit-test tick it stays in the box (no once-only guard); a scenery object with a link stands in for its enemy (`14000000 + link`, as for a click), and the enemy is struck as below; an enemy with HP > 0 is struck when `0x413e00(companion hit, enemy evasion)` passes (no miss text: the dash never calls `0x417a60`).
- **The record** of a strike: class 1, kind 0, power `+0x100` (`pt->st.attack`), the companion's element and level, hit effect `21000 + rand % 4`, melee flag (word `0x26`) 1, **stagger chance 100, time 10, push delay 3**, word `0x48` 0 (**no extra spark**). The attacker point is **100 units behind the enemy along the dash** (`enemy - 100 * direction`), so the push runs the way the companion does. A strike that landed sets the hit-stop `+0x250` to 5 ticks (the counter and the frame stand still), `+0x238 = 1`, and after the loop plays clip **6** once at the companion.
- **The selection mask** (✔ 2026-12-10): every object the box finds must pass `0x417070(id, 0x80000000)`, the object's status `+8` bit 31. For a scenery object that bit is its MEAN flag (confirmed: the scenery's slot `0x45e080`, like the people's `0x45d420` and the enemies' `0x459f60`, sets `+8` bit 31 from its MEAN entry, `0x4541c0` index 1, or from `+0x104` when `+0xfc` is set), so a scenery object whose MEAN flag is off is neither operated nor redirected to its enemy. OpenSF tests `sobj_t.mean` (the net flag already folded in, `forced` flags included) before both branches. `PTMASK=1 PTCHECK=1 sfplay --crop OUT --test-partner dash "$SF" 00010001` clears it on the object the companion stands at: no `[CHECK]` runs. **Enemies (✔ 2026-12-10, confirmed from `0x459f60`):** an enemy's bit 31 is set when its MEAN entry (`300000000 + id`, `0x4541c0` index 1) is not 0 (no entry reads -1, so it passes) **and** its scenario record is registered live (the `+4` of its `14000000 + id` entry, set to 1 when it spawns and to 0 when its corpse is gone); the box strikes an enemy it finds itself only when that bit is set, in the dash and in the leap. An enemy a linked scenery object stands in for is struck through that object's own bit, not the enemy's. OpenSF: `enemy_flag(g, e, 1) != 0` (enemies with no scenario entry pass); `PTEMASK=1 sfplay --crop OUT --test-partner dash|leap "$SF" 00000001` clears the MEAN entry of the three test enemies: no strike lands (without it the dash and the leap hit them). **Not done otherwise:** (the dash now heads along the exact angle and moves by the swept mover `0x414990`, see its entry); (the draw offset: done, see "The companion's draw offset").
- **OpenSF:** `sf_pt_tick_out.dash_box` / `dash_dx` / `dash_dy` (`partner_ai.c`), and in `partner_tick` (`play_game.c`) the scenery loop and `partner_dash_strike`. `sfplay --crop OUT --test-partner dash "$SF" 00000001` runs a dash through three enemies and prints each hit; with `PTCHECK=1` and scenario `00010001` it starts at a scenery object the companion can operate and prints each `[CHECK]` run.

### The walker (`0x454930`; goal controller `0x454310`, setup `0x454210`; ✔ confirmed from the disassembly, implemented 2026-12-10)

`sf_walk_move` (`src/core/walk.c`) is `0x454930` after the goal step (`0x454310`, in OpenSF `sf_walker_goal` for modes 4 and 5, the caller's point for the others) said "go on". State: the slide direction `+0x48` and the side of the wall `+0x4c` (both 0 on a start, `0x454210`) and the start point `+8/+0xc`.

- **Arrived:** the body is at the goal `+0x10/+0x14` (not the jittered `+0x18/+0x1c`): nothing moves, it returns 0.
- **Straight step** (slide 0): `d = (int) hypot(dx, dy)` toward the aim `+0x18/+0x1c` (the integer truncation of the distance is the engine's: the step is a little over the speed when `d` is cut); the new point is `cur + (int)(dx / d * speed), (int)(dy / d * speed)` (the x87 truncates toward zero), each coordinate clamped at the aim; `d = 0` moves nothing. The swept move `0x414990` takes the box from `cur` to it with the caller's `only_walls`, kind mask and mode, slide 0.
- **Blocked** (the move was cut short): by the heading `(sx, sy)` toward the aim and what the sweep left: if the body did not move at all (or, for a straight heading, did not move along it), the first **free neighbour** of the body (the free-area test, the same flags) in this order sets `(slide, back)`: heading right-down `(+1,0) -> (4,2)`, `(0,+1) -> (2,4)`, `(-1,0) -> (3,2)`, `(0,-1) -> (1,4)`; right-up `(+1,0) -> (4,1)`, `(0,-1) -> (1,4)`, `(-1,0) -> (3,1)`, `(0,+1) -> (2,4)`; left-down `(-1,0) -> (3,2)`, `(0,+1) -> (2,3)`, `(+1,0) -> (4,2)`, `(0,-1) -> (1,3)`; left-up `(-1,0) -> (3,1)`, `(0,-1) -> (1,3)`, `(+1,0) -> (4,1)`, `(0,+1) -> (2,3)`; heading right or left (x blocked) `(0,+1) -> (2, 4 or 3)`, `(0,-1) -> (1, 4 or 3)`; heading down or up (y blocked) `(+1,0) -> (4, 2 or 1)`, `(-1,0) -> (3, 2 or 1)`; none free: walled in, it returns 0 and keeps the cut-short position. A diagonal move that went part of the way along one axis only sets the slide at once: x unmoved, `(2,4)` right-down, `(1,4)` right-up, `(2,3)` left-down, `(1,3)` left-up; y unmoved, `(4,2)`, `(4,1)`, `(3,2)`, `(3,1)`. The body then takes the cut-short position and goes on into the wall-follow in the same call.
- **Wall-follow** (slide 1..4): first the ways out. With the aim below (`dy > 0`): `dx > 0` and `(slide, back)` = `(1,3)` or `(3,1)`; `dx < 0` and `(1,4)` or `(4,1)`; `dx = 0` and slide 1. Aim above: `dx > 0`, `(2,3)` or `(3,2)`; `dx < 0`, `(2,4)` or `(4,2)`; `dx = 0`, slide 2. Aim level: `dx = 0`, or `dx < 0` and slide 4, or `dx > 0` and slide 3. Then the slide is cleared and **the call returns 0 without moving** (one idle tick, as the engine does). Otherwise it moves `speed` (truncated) one way along the slide (1 up, 2 down, 3 left, 4 right) with the swept move **with the slide hint = `back`**, `only_walls` 0, kind mask `0xff` (every body blocks, whatever the caller's mask) and mode 0. If it did not move, the slide turns about (`slide = opposite of back`, `back = the old slide`). If the hint's nudge moved the body sideways (a corner turned), it looks at the aim again from there: aim below-right: `back` 3 -> `(3,2)`, `back` 1 -> `(1,4)`; below-left: 4 -> `(4,2)`, 2 -> `(2,3)`; above-right: 3 -> `(3,1)`, 1 -> `(1,4)`; above-left: 4 -> `(4,1)`, 2 -> `(2,3)`; anything else (aim level, or other `back`) clears the slide.
- **After:** the position is `out`; when the walker's flag `+0x6c` is 0 and the body has passed the aim on both axes seen from its start (`(start.x - aim.x) * (cur.x - aim.x) < 0` and the same for y) it returns 0, else 1.
- **Facing** (the callers, `0x45b7c0`, the player, the companion): slide 1 -> 3, 2 -> 7, 3 -> 5, 4 -> 1, else the octant toward the aim.
- **The callers' arguments:** the player (`0x435xxx`, mode 0 toward the click point; mask `0xffffffff`, `only_walls` 0, flag `+0x6c` 0); the enemies (mask 0xff, `only_walls` 0; the flag is 1 for a wander and 0 for the others as far as read, **confirmed 2026-12-11** (the argument words read from the disassembly): flag 1 for wander, approach (`0x45c892`) and retreat (`0x45c715`), 0 for walk home (`0x45c998`); the pass test (`0x455579`) runs only when the flag is 0. Formerly an open guess for approach, retreat and walk home: the 15 argument words of the walker setup `0x454210` at `0x45c4fd`, `0x45c715`, `0x45c892` and `0x45c998` are interleaved with RKC_RPGSCRN getter calls whose argument pops are not in the decompile, so the flag's push cannot be told apart statically); the companion (follow and fetch: `0x45f670`.. mode 1 / 4, **mask 2: only scenery blocks the straight try and the probes**, flag 1; while it follows a wall the bodies of mask `0xff` block it).
- **Bodies as blockers** (`0x4145b0`, see above): the other player, the enemies with HP above 0, the people, the companion (kind bits 1, 8, 4, 0x40; the scenery objects are the nav's solid rectangles). The per-object test reads only the screen object's status bit and judgement box and the object's class (`0x4145b0`, `SetJudgementObject` at RKC_RPGSCRN `0x10005cb0`); no enemy code clears the box, so a corpse still lying (death animation and fade) **blocks** until the scenario is told it is gone (confirmed; OpenSF since 2026-12-11), and a bodiless "Enemy Hole" (EXST 0, status 0) does not. A person's box is the rect the loader hands to `0x453aa0` and the slot `0x45d420` sets as the judgement (confirmed); that OpenSF's Mct rect is that same field was not re-derived.
- **OpenSF:** `sf_walk_move` / `sf_walk_start` (`src/core/walk.c`), `game_bodies`, `enemy_step`, `player_walk_step`, `player_step_free` (the keyboard walk, an OpenSF extra: the swept move toward the point, sliding along an axis when cut short) in `play_game.c`; `sf_partner_ai`'s follow (`exec_move`) with `sf_pt_host.get_bodies`. `sfplay --crop X.png --test-chase "$SF" 00000001` lets the five enemies nearest the spawn walk at the standing player through the real walls and prints the gap every 50 ticks (one reaches melee range in 200 ticks, others detour round walls, with the wall-follow active); `sfplay --test-nav` checks the slide hints and the walker on a made-up grid (a 160-wide box walking east at a long wall stops at 720, follows it down with `(slide, back) = (2, 4)`, turns its end and reaches the goal; a body stops a straight try 11 units short; mask 2 lets the body through).
- **The player's step carries its remainder** (OpenSF's own, `sf_walk.smooth`): the engine's step is truncated every 33 ms tick (`ftol`), which is right for a whole-unit speed a tick; OpenSF steps the player with the frame (speed x dt), where the same truncation would make him slower the higher the frame rate (a 2.5-unit step loses a fifth). With `smooth` set the part of a step the truncation drops is carried to the next call (and forgotten when a step is cut short or clamped). The enemies and the companion step with whole numbers a tick and keep the engine's truncation. `--test-nav` checks 40 steps of 2.5 units: 80 without the carry (the engine's), 100 with it.
- **The path (OpenSF's own, kept):** the original has no path search: the player's walker heads for the click and follows walls. OpenSF still plans with A* over the judge grid (`sf_nav_find_path_box`), because a wall-follower alone gets stuck where the engine's maps rely on the player's patience; the waypoints are dropped only where the box can still go straight over the exact walls (the swept move, not the cell line of sight), and the walker goes waypoint to waypoint. If the walker cannot move for 20 frames, the path is planned again from where the body is, once; then the click is dropped. This is an OpenSF addition (it only decides *where* the walker heads, never how it moves). `sfplay --crop OUT --test-reach "$SF" SCENARIO` walks the spawn to every trigger zone, person, usable object and item of the map the old way (a point, `step_toward`) and with the walker and lists any place the old way reached and the new one did not (none in 00000000: 9 of 9, 00000001: 8 reached both ways, 00010001: 4 both). All 36 scenarios finish in about 12 s: 978 places, 265 reached either way, none lost or gained. The walls are looked up in a grid of 320-unit buckets (`sf_nav_index_build`; `sfplay --test-nav-diff` checks it against the plain scan), and the swept move skips the steps the box cannot touch a blocker on (speed only, same answers).

### Spell experience (`0x44f6f0`, record word `0x49`; ✔ confirmed, implemented 2026-12-10)

- **`0x44f6f0(player, spell, kind)`** (`sf_pstat_spell_use_kind`): needs the player flag `+0x2d0 & 1` and the spell level (`+0x1498 + 4 s`) below 20; **kind 1** counts only spells 7..9 (Moon, Berserker, Energy Shield), **kind 0** everything but those; the counter `+0x14f0 + 4 s` goes up by one and when it reaches table 27 `[spell][level - 1]` it is reduced by it and the level rises (`0x452a90` rebuilds the stats).
- **Who calls it, with what:**
  - the enemy's hurt routine `0x459690` (every blow that landed: a miss never gets there) when the record's kind (word 0) is 0 or 1 (the player or the companion), word `0x49 != -1` and the attacker is the local player: `0x44f6f0(player, word 0x49, 0)`. Every attack spell's record sets word `0x49` to its own spell id (read from the thirteen cast builders: 1, 2, 3, 4, 5, 0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x15), the companion's Explosion record sets 20, the weapon blows leave `-1` (`0x417e70`'s default). So **a spell earns one use per enemy it hits** (a Dread Deathscythe or a Lightning Storm through five enemies: five), not one per click, and none when it misses;
  - the enemy's hurt routine `0x459690` when the blow kills (and its network twins `0x419bb0` and `0x41bfa0`, which have the same three calls): for each of Moon (`+0x15e4`), Berserker (`+0x15dc`) and Energy Shield (`+0x15ec`) that is on, `0x44f6f0(spell, 1)` on a kill made by the local player (so the three buffs earn per kill while they last, never at the cast);
  - the self spells at their own moment: Transport (0) when the portal is made (`0x43a260`), Heal (6) when it heals and HP was short (`0x43ca60`), Identify (0x11) when the item is picked (`0x446320`; OpenSF identifies everything at the cast and counts it there), Magic Shield (0x12) and Counter Burst (0x13) when a blow over 19 goes through them (`0x443cb0`, already so).
- **OpenSF** (before: `game_cast_spend_mp` counted one use of the spell at the click, for every spell, the buffs at every cast): `game_spell_on_enemy` (a landed hit of a player's spell object), `game_explosion_blast` (each enemy the blast hits), `game_enemy_killed` (the buffs, kind 1), `game_player_cast_blow` (Heal, Transport, Identify). `sfplay --crop OUT --crop-cast N "$SF" 00000001` prints the spell's exp before and after (one per landed hit, none for the click).
- Not modelled: the identify window (OpenSF has none), a miss on an enemy without stats.

### A spell object is not ticked by the cast (`0x45e1a0`, `0x45e1e0`; ✔ confirmed, implemented 2026-12-10)

- `game_cast_own` made the run of a spell and stepped it once at once (`run_step`). The engine makes the object only (the creation struct of `0x45e1a0`, filled from `0x417180`'s defaults, the effect inserted at the head of the list by `0x42fbb0`); its first tick, at age 0, is the world's own (`0x429ec0` / `0x45e1e0`, in the effect phase of the frame, see "The tick's order"), so a cast takes effect in the tick that follows its own, not twice.
- **OpenSF:** the first step of a run is now the `game_missiles_tick` that follows; `sfplay --crop OUT --crop-cast N "$SF" 00000001` prints the run's age the moment it is made (0, it was 1). The Sonic Blade's blade (a missile, made at the swing's blow) was never stepped there and is as before.

### The companion's draw offset (`+0x228`; ✔ confirmed from the disassembly, implemented 2026-12-10)

- **Every companion state** (`0x45fff0` attack, `0x461230` idle, `0x461390` walk, `0x461510` run, `0x4616d0` hurt, `0x461990` knocked out, `0x460420` leap, `0x4610b0` respawn, `0x460a00` dash, `0x461c40` explosion: twelve `SetObject` calls) draws the body at the position `+0x18/+0x1c` plus `(iVar * 10, iVar * -10)` with `iVar = ((+0x228 & 1) ? 1 : -1)`. So the companion is **always drawn 10 units left and 10 down of its spot** (`(-10, +10)`; the earlier note that only the dash, leap and explosion do it was wrong: all ten states do); sorting, culling and the see-through test use that drawn place too (2026-12-22: the screen object holds one position), every game rule the spot itself.
- **The counter `+0x228`** is 0 at the reset (`0x45f4f0`), set to **4** by the last line of the hurt routine `0x45f9f0` when it is 0 (reached by every blow that lands while the companion is not in state 7, 8 or 10 and has HP above 0, a lethal one included) and counts down by one at the end of the tick (`0x45f670`). The state function draws first, so for four ticks the offset reads 4, 3, 2, 1: `(-10, +10)`, `(+10, -10)`, `(-10, +10)`, `(+10, -10)`, then `(-10, +10)` again: a flinch shake of 20 units on the diagonal, alternating each tick.
- **OpenSF:** `sf_partner_ai.shake`, `draw_dx`, `draw_dy` (set before the state runs, the counter runs down after), `sf_partner_ai_flinch` (called from `game_partner_struck`), `sf_actor.dx/dy` (drawn there, sorted at `x, y`), `partner_t.draw_dx/dy`. `sfplay --crop OUT --test-partner leap "$SF" 00000001` prints the offset at ticks 0 and 20; with `PTFLINCH=5` the offset over the ticks around a blow.

### The companion's leap (state 7, `0x460420`; ✔ confirmed from the disassembly, implemented 2026-12-10)

- **The windup and the landing:** anim 6 (chart 8) for `N6` ticks; at the counter `N6` clip `0x2d` is played **twice** on that tick (confirmed in `0x460420`: `0x453c60(this, 0, 0x2d, 0)` first thing inside the `==` test, at the spot the companion is leaving, and again after the strike block, at the spot it has landed on; the strike's `0x2e` falls between them; OpenSF `sfx_pre_id` / `sfx_id` / `sfx_post_id` in `sf_pt_tick_out`, `--test-partner leap` prints the clips with their ticks and spots; the Explosion's state does not do it) and the companion lands at the target enemy if it still exists and `0x4145b0` (mask 2, mode 0) lets its box stand there, else at the order's ground point. Then anim 7; on its cell with status `0x40` clip `0x2e`, and the strike box is `+-(+0x154 / 2)` on both axes (table `800 + k` row 17: 900 / 600 / 800 / 500, so +-450 .. +-250; C division).
- **What the box meets** is the dash's resolver: every object the box finds (`SetJudgementObject` mode 0) other than the companion that passes the selection mask: a scenery object with `+0xec == -1` and `+0xe8 == 1` runs its `[CHECK]` when the owner is the local player; one with a link stands in for its enemy `14000000 + link`; an enemy with HP above 0 and a passing `0x413e00(+0x104, enemy +0xec)` (the companion's hit against the enemy's evasion) takes the strike. **No miss text** (`0x417a60` is not called).
- **The leap's own record** (read from the stores in the disassembly): kind (word 0) 1, word 1 = 0 (physical), the companion's id, **power (word 4) = 0**, so the blow does **no damage and rolls none** (`0x459690` calls the damage routine `0x412a40` only for a power above 0; the original's trace of a leap has no damage draws, 2026-12-22; until then OpenSF took 1 HP); word `0x1f` = the owner's `+0x154` and word `0x20` = the companion's element `+0xe0` (both as in the normal blow's record); hit effect (`0x22`) `21000 + rand % 4` (rolled when the record is made, before the hurt routine); melee flag (`0x26`) 1; blood word (`0x27`) 0; **extra spark word (`0x48`) 1** (the 20 % spark `0x5213 + rand % 2` of `0x459690`); spell exp word (`0x49`) -1; the stagger words: `0x29` (chance) = `+0x148` = table row 14, `0x2b` (time) = `+0x14c` = row 15, `0x28` (hold) = `+0x150` = row 16 (non-zero: the enemy is not pushed); the bonuses (`0x2a`, `0x2c`) and the push delay (`0x4c`) 0. The attacker point is the companion's spot (`+0x18`, so the push runs away from it). The flag `+0x238` is set; **no hit-stop, no clip 6 or `0x2c`** (the dash's and the normal blow's): the only sound is the `0x2e` of the cell.
- The normal blow (`0x45fff0`) differs: power `+0x100`, stagger words `-1` (table 25 by the damage), word `0x48` 1, a miss shows the text, clip `0x2c`; the dash (`0x460a00`): power `+0x100`, stagger 100 / 10 / push delay 3, word `0x48` 0, no miss text, clip 6 once.
- **Before:** OpenSF struck with the normal blow's numbers (full attack, table 25 stagger, a miss text, no extra spark) and had no link branch or selection mask in the leap's scenery loop.
- **OpenSF:** `partner_leap_strike` and the leap branch of `partner_tick` (`play_game.c`); the box is `sf_pt_tick_out.leap_half` = `leap_aoe / 2`. `sfplay --crop OUT --test-partner leap "$SF" 00000001` leaps to the first enemy and prints each hit (no HP, the enemies inside the box only).

### The level-up message (`0x450fb0`, shown by `0x451a40`, closed by `0x451cb0`; ✔ confirmed, implemented 2026-12-10)

- **Who makes it:** only the level-up routine `0x412fb0` calls `0x450fb0` (after it has reset the kill counters), with the base block (`+0x10`, 0x58 words) as it was before and as it is after, and the spell flags (`+0x1440`, 22 words) the same. **An equipment change makes no message** (the earlier note said so: wrong). The level-up clip `0x3f` follows (OpenSF already played it).
- **The text** (all the engine's English literals; a changed line only; `\n` ends each; a `\n` is also added after the level line, after the stat lines, after the spell lines when there are any, and after the occupation line):
  `Level %d` (new level, when it changed); then `  HP                    +%4d    ` (new - old, the `+` is **literal**, not a sign flag, so a loss prints `+  -5`), and the same shape for `MP`, `Attack Speed`, `Walking Speed`, `Strength`, `Attack`, `Defense`, `Hit Rate`, `Evasion Rate`, `Magical Attack`, `Magical Defense`, `Magical Hit Rate`, `Magical Evasion Rate` (record words `+0x30, +0x38, +0x28, +0x2c, +0x40, +0x44, +0x48, +0x4c, +0x50, +0x54, +0x58, +0x5c, +0x60` = base-block entries 6, 8, 4, 5, 10, 11, 12, 13, 14, 15, 16, 17, 18; the labels are padded to 22 columns, so every row is 32 characters wide); then `Acquired [%s]` for each spell whose flag word was 0 and is not now (names: Transport, Fire Ball, Ice Bolt, Plasma, Hell Fire, Ice Blast, Heal, Moon, Berserker, Energy Shield, **Earth Spear**, Flame Strike, Dread Deathscythe, Lightning Storm, Medusa, Sonic Blade, Mud Javelin, Identify, **`Magic Shield `** with a trailing space, Counter Burst, Explosion, Elemental Strike: the exe's own, not table 600); then, when the player's level is 5, `Changed your occupation to [%s]`, else when the class (`+0x1c`) differs from the offered class (`+0x20`) `It is possible to change your occupation to [%s]` (name of the offered class: Hunter 5, Warrior 6, Witch / Wizard 9 by sex, Mercenary 16, empty for any other).
- **The window:** a text window created by `0x456550` with flags `0xa1` (bit `0x80` centred in 640 x **416**, bit `0x20` sized to its text: width = 6 x the longest line + 8, height = 12 x the number of lines (blank ones count) + 8, bit `0x01` a filled box), font 1, box colour **black** at alpha **250** (25 %), text colour (0xe0, 0xe0, 0xe0), no text shadow, text cells starting 4 px in. Each tick `0x451a40` also draws four white lines at 50 % around it: the rectangle from (x - 1, y - 1) to (x - 1 + w, y - 1 + h).
- **The counter** `+0x1560` starts at **900** and the window is drawn once at once (so 899). While it is under 840 the window slides: with `k = 840 - counter`, `x = (640 - x0 - w) * k / 10 + x0` (at most `640 - w`), `y = y0 - y0 * k / 10` (at least 1): it stands for 60 ticks, then reaches the top right corner in 10 and stays there until 0, when the window is deleted. A new message deletes the old one first.
- **Closing by click** (`0x451cb0`, first in both click chains `0x4458c0` and `0x445a40`, so before the bar and every window): when the counter is under 870 (the first 30 ticks are safe) and the mouse is inside the window's current rect (`x <= mx < x + w`, `y <= my < y + h`), the window is deleted, the counter is zeroed and the click is spent.
- **OpenSF:** `game_levelup_msg` (called with a copy of `g->ps` taken before the level-up, at the kill path and at `GETEXPERIENCE`), `game_lvmsg_tick` (once per 33 ms tick in the main loop), `game_lvmsg_click` (first in the mouse-down handling for the left and right buttons), `draw_levelup_msg` (before the dialogue). On a wider screen than 640 the window keeps its place in the centred 640 columns. Texts are not translated (the engine's literals). Not done: the original's mouse position for the click is the engine's own cursor, OpenSF's is the window's. `sfplay --crop OUT --crop-levelup T[:L] "$SF" 00000001` gains L levels (default 1), shows the message T ticks on, prints it, and tests the click (closes it after 30 ticks).

### The tick's order (`0x4274f0`; ✔ confirmed, implemented 2026-12-10)

- **Single player ticks one map** (the local player's, `0x4452a0`): `0x429ce0` the **objects**, `0x42fd60` the **effects**, `0x4305d0` the **script**, once per 33 ms.
- **Objects** (`0x429ce0`): the list is sorted by object number, and every object's vtable `+8` runs in that order: the players (0..3), the stateful scenery (10000000+), the NPCs (12000000+), the **enemies** (14000000+), the **companions** (16000000+), the ground items, then the **option objects** (missiles, spell flames, debris, 40000000+, in the order made). OpenSF walked its missile slots, which are reused, so two objects of one tick could run in the wrong order: in `en_ranged` (frame 452) two goblins' arrows reach the player in one tick, the original rolls the older arrow (a goblin with hit 200, 98 %) first and both hit; OpenSF rolled the other one (hit 170, 90 %) first on the same `rand()` value 93 and missed. Since 2026-12-15 (query10) `game_tick_objects` takes them by their serial (the order made; one made during the pass comes last and runs in it): en_ranged 571/571. An object made during the pass goes into the list by its number, behind the one that made it, so **it is ticked in that same pass**. This does **not** hold for the option objects built through the `0x42fdc0`

- **Objects** (`0x429ce0`): the list is sorted by object number, and every object's vtable `+8` runs in that order: the players (0..3), the Scenario.Mct scenery objects (class 0, `10000000 + id`), the NPCs (`12000000 + id`), the **enemies** (`14000000 + id`), the **companions** (`16000000 +` player), the Mct's placed ground items (`18000000 + id`, none in the shipped maps), then the **option objects** and the dropped ground items (`40000000 +` one counter, map slot `+0x14`, in the order made; corrected 2026-12-14, order10: the numbers are the loader's `0x427b50` calls of the insert `0x4298c0`, which puts a node before the first with a larger number, so equal numbers keep their order of creation; the option maker `0x429dd0` and the item dropper `0x427970` take the next value of the counter, which starts at 40000000). An object made during the pass goes into the list by its number, behind the one that made it, so **it is ticked in that same pass**. This does **not** hold for the option objects built through the `0x42fdc0`
queue (an enemy's arrow): they are made in the effects pass, after this one, and first fly on the next tick
(corrected 2026-12-11, en_ranged and en_arrow0..3 agree). The enemies run in their numbers' order: 14000000 + the
Scenario.Mct record's **id**, which is not always the file order (corrected 2026-12-14, walker10: 01000002 lists its two
nests' groups, ids 30000.. and 30100.., before ids 0..35, and the original ticks 0..35 first); the bodiless **holes** are ordinary enemy objects (vtable `0x476d98`) among them, and their AI picks
(`0x45cc2b`) once every tick like the others (one draw a tick; en_hole agrees to the end).
- **Effects** (`0x42fd60`): the list is walked from the head, and `0x42fbb0(0, 0)` puts every new record at the **head**, so the effects run **newest first**; the next pointer is read before the record runs, so an effect made during the pass waits for the next tick, while one an object made earlier in the same tick is already in the list and runs in this pass. The spell objects (10001..10021), the blasted mine (1000), the miss text (20012) and every other effect kind are in this one list.
- **OpenSF before:** the effects (spell objects, the mines' tails) ran **before** the missiles in a tick, the enemies and the companion **after** them (an enemy's missile first moved one tick late), the script ran at the start of the frame, and the effects ran oldest first.
- **OpenSF now:** `game_tick_begin` (the player's own upkeep), the enemies (`enemy_tick`, and the corpses), the companion (`partner_tick`), `game_tick_objects` (options and missiles), `game_tick_effects` (the spell objects, the mines' tails and the miss texts merged by `eff_serial`, largest first; the pass reads its list first, so what it makes waits), then at the end of the frame's ticks `game_update_scripts` (what a script sets is taken up at the start of the next frame). `game_missiles_tick` is the three parts at once for the test hooks. `sfplay --crop OUT --test-order "$SF" 00000001` makes effects of three kinds, checks the pass visits them newest first, and checks that debris a mine tail makes is not ticked by the objects pass of the same tick.
- **Not done:** the effects that OpenSF makes as option objects (`MS_FX`) are in the objects pass, as the objects they are in the original; the player's own tick (blows, casts, steps) runs at the start of the frame from the input, not inside the tick; `game_cast_own` still takes the first step of a spell object when it is made (the original's first tick comes in the same tick's effects pass, which it is made before); the scripts keep their own 33 ms clock.

### The free-area test, the swept move and the walker (`0x4145b0`, `0x414990`, `0x454930`; ✔ confirmed, implemented 2026-12-10)

- **`0x4145b0(map, ignore, pos, box, only_walls, kind_mask, mode)`** (read from the decomp, `rect = pos + box`, all edges inclusive): blocked by any **wall object** (the judgement list of the wall block, with `mode`: in mode 1 the objects with the conditional flag `0x2` are skipped) whose rectangle meets `rect`, **exactly**, not by cell; if `only_walls == 0`, by every other object in the character block with status bit 0 whose class is in `kind_mask` (player 0..3: bit 0; class 0: bit 1, and in mode 1 only when its `+0xf8 != 1`; class 1: bit 2; 2: bit 3; 4: bit 4; 3: bit 5; 5: bit 6); and by every judge cell (cell `(cx, cy)` covers `cx * mag .. cx * mag + mag - 1`, mag 160) whose attribute word has bit 0 set and, **in mode 1, bit 1 clear**, that `rect` touches. 1 = free.
- **`0x414990(map, ignore, from, box, to, out, slide, only_walls, kind_mask, mode)`**: `out = to` at first; the candidate blockers are the same three kinds, taken from the swept rectangle (the box at `from` joined with the box at `to`). The axis with the larger |delta| is stepped one unit at a time (**ties go to y**), the other interpolated with truncating integer division `from + (a - from_a) * (to_b - from_b) / (to_a - from_a)` and clamped between its two ends. **A blocker the box already overlaps at `from` is ignored for the whole move** (so a body inside a wall can walk out). For each other blocker the last position before the box first meets it is a candidate; the candidate nearer to `from` (on either axis) is kept. Returns 1 when `out != to`.
- **Slide hints** (`slide` 1 up, 2 down, 3 left, 4 right; ✔ confirmed, implemented as `sf_nav_move_slide`): only for a move along one axis (a hint on the axis the move runs along, or a move that is not axial, drops it). The swept rectangle grows one unit toward the hint side, so a blocker just beside the box is looked at too. For every step the box takes clear of a blocker, the box shifted one unit toward the hint side is tested against that blocker: touching it marks the step 2, clear of it marks the step 1 when nothing marked it yet (so 0 = no blocker was near at all, 1 = only blockers it does not touch, 2 = it touches one). After the sweep (cut short or not): when every mark is 0, `out` moves one unit toward the hint side (a wall that ended: hug where it was); else the first step marked 1 (nearest `from`) is looked for, and when `out` lies at or beyond it along the move, `out` is pulled back to that step and moved one unit toward the hint side (the corner is turned); a step marked 2 is skipped; none marked 1: `out` is left. Those marks are how the walker follows a wall round its end.
- **Who calls them, with which flags** (from the callers' arguments): the player's stagger push `0x435870`, the player's blow lunge `0x4364e0` and its sibling lunges, the enemies' stagger push `0x45bb20`: box = the body's, `only_walls 0`, **mask `0xff` (every other body blocks)**, mode 0, slide 0. The companion's dash `0x460a00`: the same but mask 2 (scenery only), and the Explosion's order `0x4145b0(..., 0, 2, 0)`. The walkers `0x454930`: slide = their own, mask `0xff` or the caller's. An option object's flight `0x45e1e0`: box = its own, **`only_walls 1`, mask `0xff`, mode 1**; first `0x4145b0(..., 1, 0xffffffff, 1)` at its own spot (blocked and its touch flag `+0x114 == 1`: it finishes), then the swept move to the point its line has reached; cut short with the touch flag: it finishes; otherwise its position is `out` (so a mine's debris chunk, whose touch flag is 0, **stops before the wall and tries again from there each tick**).
- **OpenSF** (`src/core/nav.c`): `sf_nav_area_free`, `sf_nav_move_swept`, over the judge attribute bits (`nav->attr`), the wall objects as exact rectangles (`nav->walls`, `.passable` = the conditional flag) and the solid scenery rectangles (`nav->dyn`); the characters a caller wants as blockers are passed in. The solid scenery is the engine's **class 0** (kind bit 2): the Mct scenery objects (`0x45dca0`), whose display object takes `SetStatus(EXST != 0)` and `SetJudgement(+0x20)`, the Mct rect (`0x45e080`); `SetJudgementObject` (RKC_RPGSCRN `0x10005cb0`) lists those with status bit 0 whose rect meets the box, edges inclusive. OpenSF tests `nav->dyn` in every call, `walls_only` or not. The disassembly says `0x414990` reads the character block only when only_walls is 0 (the option flight `0x45f0d8` passes slide 0, only_walls 1, mask 0xff, mode 1), but the original's bolts end on a bench as if the scenery cut their walls-only flight (hunter_scenery h04, h05, 2026-12-14, order10: a walls-only flight plus the touch list of the box at the old spot is a tick late). Why is **open** (the scenery may also sit in the wall block `+0x40`). Every only_walls 0 caller of the engine has kind bit 2 (the walkers 0xff, the pushes 0xff, the dash, the Explosion order, the portal probe `0x43a260`, Plasma / Earth Spears / Lightning Storm, the cast and click checks `0x43fcc0`, `0x441c00`, `0x448b50`, the portal site `0x420020`: `(0, 2, 0)`), and none uses mode 1, so the class-0 `+0xf8` rule of mode 1 never applies. Used by: the companion's dash (`partner_ai.c exec_dash`, with the exact heading `atan2(-dy, dx)` and `pos + (int)(step * cos a), pos - (int)(step * sin a)`, no longer a thousandths vector), the Explosion's order, a flying option object (mine debris), the player's and the enemies' stagger push, and (below) the walker. `sfplay --test-nav GAMEDIR` checks the rules on a made-up grid (a 160-wide box stops at `x = 720` before a wall starting at 800, the interpolation, the already-inside rule, cells, modes 0 and 1, a character, the grid's edge).
- **The walkers** (✔ 2026-12-10): the player's click-to-move, the enemies' approach, retreat, wander and walk home, and the companion's follow and fetch now move **the body's box** over the exact wall rectangles and the other bodies with the engine's walker (next section). Before, they moved a point over the 160-unit grid in which wall objects were rasterised to whole cells (the centre stopped 80 units nearer a wall, walls narrower than a cell blocked a whole cell, bodies never blocked each other). `sfplay --test-reach` (below) shows no place the old way reached that the walker does not.
- The debris chunk that **slides along walls**, as the entry asked: it does not creep along (its line's target runs on, but the first step along the longer axis meets the wall again), it stops before the wall and keeps trying; what makes a body turn a wall corner is the slide hints above.

### The occluder fade (`0x4032c0`; ✔ confirmed, implemented 2026-12-10 for the scenario objects too)

- Only with the option **Semi-transparent Objects** on (`DAT_0048d534`, `SFlare.Cfg`). The local player's display object gives its screen position `(x, y)`; the box is `(x - 25, y - 60) .. (x + 25, y)`, its right and bottom edges **left out** (a sprite whose left edge is at `x + 25` or whose top is at `y` does not fade; seen on stairs and doors, 2026-12-22). Every display object that **comes after the player in the draw order**, whose displayed rectangle meets the box, and whose status bit `0x2000` is clear, has its **display cell's opacity** set to **500** (`OBJECTDISPCELL::SetTrans`; the object itself keeps its own; `OBJECT::SetPacket` draws `trunc(trans * 500 / 1000)`) when: it has no character number (a map object), or its number is 10000000 or more and the object is not found, or **is of class 0 and its `+0xe0` is not 1**, or its class is outside 1..5. Enemies, people, the companion, ground items and option objects (classes 1..5) and the players (numbers 0..3) never fade.
- **A missile or an effect in its last tick fades too** (confirmed 2026-12-22: `0x4299e0` finds no record for its number, and `0x4032c0` treats that like an object without a number; the record is deleted in the tick that draws the last frame). Seen on the last frame of 11000002 and 11000026 on the player (`c03000406` w1, `c03120000` w3, `k0010_2` s1). OpenSF: `fadeable` of a missile that is drawn but no longer live.
- **What `+0xe0` is** (read from the class-0 object's draw tick `0x45ddd0`, which turns `+0xe0 == 1` into status `0x80`, the underlay layer): the scenario object's **floor-layer flag** (Mct `raw[10]`, OpenSF `sobj_t.floor`), so the decals and plates drawn under everything are the ones that never fade (they come before the player anyway). The status word is the Mct object's `blend` (tail[3], `+0xf0`) with `|8`, so a `blend` with bit `0x2000` stops its fade (OpenSF `sobj_t.blend`).
- **The player's cell is the last one** (✔ 2026-12-14): the walk keeps the **last** cell in the whole list whose number is the local player's, of any class. While the player lies fallen, the last frame of the fall is all underlay (class 3, sorted first), so every standing object after it that meets the box fades (`area_01000004` `s13000`: the building over the fallen player). OpenSF: `player_pos` is the last of the player's entries, and an actor with no standing cell queues no class-0 entry.
- **OpenSF** (`src/core/blit.c`): map objects as before; actors flagged `fadeable` (the scenario objects that are not floor-layer and have no `0x2000`) fade the same way when they are drawn after the player and the rectangle of their current frame (the pattern's, or the union of its animation cells' patterns) meets the box; the cell opacity is 500, so a layer is drawn at `trunc(own opacity * 500 / 1000)` (2026-12-11; it used to replace the own opacity by 500, the same for the shipped maps, whose objects are all at 1000). `sfplay --crop OUT --crop-occlude ID[:DY]` stands the player DY (100) behind scenery object ID (`-1` lists the candidates), `--crop-fade 0|1` forces the option; compare the two renders.

### Right click: spell refusals and aim (`0x441c00`, `0x449a40`; ✔ confirmed, implemented)

- Refused by the click: Berserker (8) in Power mode (Moon 7 and Energy Shield 9 too, only with SHIFT + right click); Sonic Blade (15) without a weapon of subtype 0, 1 or 3 (`game_can_cast_ex`, plain `game_can_cast` is the unshifted click); Heal (6) at full HP; Transport (0) when Mct `tail[1] == 0` (`0x466460`, confirmed; matched). Identify (17) while `+0x1624 == 1`: that field is set on the Identify cast's blow frame when its item window opens and cleared when the window closes; **OpenSF's Identify has no window (it identifies everything at once), so the test has no counterpart** (a separate divergence).
- Aim: a right click on an enemy casts at the enemy only spells 1, 2, 3, 0xb..0x10 and 0x15 (`game_spell_aims_at_enemy`); any other spell is cast at the ground point of the click. `sfplay --crop OUT --test-click "$SF" 00000001` prints the rules.


## The camera (scroll)

Confirmed (exe, the tail of `0x41e4f0`, `0x416fb0`; `docs/re/r4-effects-tick.md` 17): the scroll origin is
`CalcRealPos(player x, y)` (`((x - y) * 15 / 100, (x + y) * 10 / 100)`, truncating) minus (320, 240); with a window
in one half the view is that half and the origin is minus (160, 240) (mode 0x10 also offsets the picture by 320);
both halves or a full-width window leave it alone. No clamp to the map, no easing.
OpenSF (`src/core/cam.c`, `sf_cam_orig_aim`, default): exactly that; a negative scroll shows the cleared background.
OpenSF's own extensions: on a wide view the player stands at `view_w / 2` (and the centre of the free half with a
window); the "Smooth Camera" switch (OpenSF Options, OFF) restores the earlier eased, map-clamped camera.
The shake offset is added after the half-window shift (confirmed, tail of `0x41e4f0`: `0x4032a0(shake + (origin - picture offset))`).
The `warrior_road` `w01`/`w02` offset (2026-12-14) was not the camera: the player stood elsewhere after a map change (see round 11).


## The mouse pick: sprite pixels inside the Click Range box

Confirmed (exe `0x4165d0`, called every tick by `0x40ede0` with the cursor's map pixel = cursor - the view
offset + the scroll; DLL `RKC_RPGSCRN` `SetDisplayObject` pick form `0x10006350`, `CheckDisplayObject` `0x100050f0`):

- The box is the cursor +- h on both axes, **edges included** (so `2h + 1` pixels square), h = 0, 12, 16, 24, 48
  for the Click Range option (the table at `0x4165d0`; range 0 is a one-pixel box, not "no pick").
- The first pass queues every object whose pattern has a **non-transparent bitmap pixel** inside the box: for each
  part of its pattern, the part's rect is `(part x + px, part y - lift + py)` of the part bitmap's size
  (`lift = height * 10 / 100`, `px, py` = `CalcRealPos` of the object), and a pixel counts when its bit (1 bpp),
  nibble (4 bpp) or byte (8 bpp) is non-zero: the raw bitmap index, no palette, no opacity, no scale. A pattern
  whose build rect has zero width or height is skipped. Shadows are not tested. One entry per object id
  (the id is the character number; a character's layers share it).
- Then the exe keeps, per kind, the objects the kind's priority slot selects (round `r = 0..4`, the objects whose
  slot value is `r` in turn), only entities with status bit 31 and a record in the entity list (map decor is
  not picked), and the players (ids 0..3) last. In each round the list is ordered by the distance between the
  object's world position and `CalcWorldPos` of the cursor, **farthest first, nearest last**; the consumers
  (`0x40ee70`, the click handlers) walk the list from its end, so the last entry is the pick.
- **What lies under the cursor's own point wins** (confirmed 2026-12-22, `0x4165d0`): in each round the objects with a
  pixel exactly under the cursor come last in the list, in the draw order (the frontmost at the end); before them the ones only
  the box touches, by distance. Equal distances keep the block's order (a strict `<` in the bubble sort).
- **When** (`0x41e4f0`): `0x40ede0` makes the list at the start of the tick, before the player, the enemies and the
  scroll, so over the objects of the picture on show; `0x40ee70` names and lights its end after the objects have run. It is stopped
  only by the ESC window, the dye window and the gold amount box (`0x4663a0(0x48ce10) == 1`, and the ticks right after it): the tag and
  the light also show with the arrow over the bar or a window, which are drawn over the tag (seen: a door lit with the arrow on the
  HP bar, `w01050001_0`). A tag may stand partly off the screen.
- **What** : only objects with MEAN on (`0x417070` with bit 31). An enemy whose script turned MEAN off is not picked; scenery with
  MEAN on is, even with neither name nor script (it only lights up).
- **CCHECK** (`0x4346b0` case 9) reads this very list and the tick's left button, whatever window lies under the arrow.
- **A talk hides the tag, the light and the target box** (confirmed 2026-12-22): `0x443a58` sets `0x48d7e8` = 2 in every tick the
  player has a talk up (`+0x410`, set by TALK at `0x453201`), the frame's end counts it down (`0x41f42f`), and both routines ask for 0:
  they come back on the second tick after the talk. (Missed before: the box is thin, 0.1 % of the picture.)
- The target box (`0x416bb0`) also shows with an item in hand; its colour comes from the list even under the ESC window.
- OpenSF: `find_hover_list`, `hover_tick`, `hover_tick_top` (`play_ui.c`), `sf_actor_pick`, `sf_actor_order` (`blit.c`), over the
  very sprites it draws. Test: `sfplay --crop OUT --test-pick "$SF" 00000001`, `--crop-at enemy`, `--crop-range N`.

**Frame counters and choice lists (confirmed, 2026-12-10).** The idle (`0x45b600`) and walk (`0x45b7c0`) states of an enemy count `+0x1e8` up by one a tick; sounds come from the cell `counter % frames`, the drawn frame is the counter (idle) or `ftol(counter * speed)` (walk; the walk speed table is 0.2, 0.4, 0.6, 0.8, 1, 1.5, 2, 2.5, 3, 4, the attack table starts at 0.3). A scenery object (`0x45d620`) counts its frame by one a tick from 0 and every object starts in phase. Choice lists (`0x458080`, `0x457fa0`): up/left and down/right stop at the ends, confirm plays clip 0x39, cancel (ESC, right click) only stores the cancel item when the script gave one. The companion carries OPTION 11000040 (chart 8) while Moon is on (`0x45f550`). The follow order at a gap of 4000 or more puts it at the player spot + (200, 200) with no wall check (`0x4622b0`). Gold is spent from the emptiest pile first (`0x466da0`).

**Audit of `0x457d10..0x4659c0` (2026-12-11, all confirmed from the disassembly).**
- *Enemy constructor `0x458de0`:* each enemy object draws `rand() % 120` (+0x298) from the C runtime stream as it is built. In single player nothing reads the value and the draw only keeps the stream in step; a network host uses it to spread the enemies' places over 120 ticks (`0x45cd80`). OpenSF draws one number per `Scenario.Mct` enemy, in file order, when the map loads (`game_script_rand`, the loot generator), keeps it as `enemy_t.phase`, and a re-placed enemy (RESSURECT, a far one coming in) keeps the number it drew (the object is never rebuilt). Confirmed: the map loader (`0x428bed`, inside `0x426200`) reads each enemy record and builds its object at once with kind 20000000 and id 14000000 + n, in file order, with no test in between, bodiless and far ones included.
- *Enemy flags `0x459f60`:* the body's judgement object (status bit 1, the one other bodies and the player's walk stop at) is on while the enemy's EXST entry (`200000000 + id`) is not 0, its ELIV entry is not 0 and it is not dead (+0x258); a missing entry counts as not 0. OpenSF's `game_bodies` now reads EXST (`enemy_flag(.., 2)`) instead of "not bodiless"; the shipped bodiless enemies have EXST 0 so nothing changes there, but `SETINACTIVE` on an enemy now frees its spot.
- *Ground item `0x458da0` (the vtable's flags method of the ground-item class):* the SELECT bit (the mouse can pick it) is set only when `+0xc8 = 1`, that is after the second landing. OpenSF let a bouncing drop be picked; now only a settled one (`fall.phase == 2`).
- *Drop table `0x45a000` -> `0x417550`:* it returns only for a table below 0. Table 0 is a real row of Table.Tbd 0x1E (one roll, 15 %), and the Goblins of `00000001` carry table 0; OpenSF used `> 0` and gave them nothing (fixed).
- *Scenery draw `0x45ddd0`:* the object's facing (+0x10) is 8 and its animation lives on chart 8 (chart 0 of an object `Animation.Caf` is empty); a chart whose animation status bit 0 is clear holds its last frame; the frame counter (+0xc4) advances only on a tick the object is shown (SHOW set). OpenSF drew animations from chart 0, so animated scenery (the blue ring of Remote Town, object 203 of `00000000`, the lamps) was not drawn at all (fixed: `pick_actor_sobj`, `sfplay.c`).
- *Option object `0x45e1e0`, order (confirmed):* the point the line reaches (start + heading x speed x n, n counted from 0) is computed first; the strike is tested with the box at the object's **old** spot; then the object moves (swept from the old spot, walls only, when it collides); then a following object takes its target's spot; then age + 1 and the life test. OpenSF's flying effects (`MS_FX`) now run in that order (they moved, then struck, one step ahead of the engine). **Done 2026-12-11 for `MS_SHOT`** (player bolts, trap shots, enemy missiles, spell shots): the engine's mover (`shot_fly`: tick n stands at start + (int)(cos x speed x n), the heading a double, a homing shot steps from where it stands), the strike tested from the object's **old** spot, then the swept move (`sf_nav_area_free` at the old spot, `sf_nav_move_swept`, mode 1, walls only, box = its own; either one blocked ends a shot that ends on walls, and it moves all the same), then the age and the life test (`age + 1 >= life` ends it after its move). A shot therefore stands on its start for two ticks (tick 0 and 1 both strike from it) and a body is struck one tick later than before. The attacker position handed to the hurt routine is the old spot itself (it was the stepped point less ten steps). A player's bolt strikes the **nearest** body its box overlaps (kinds 0..7 build the option with "strike every body" off; `0x42a300`), first in the list on a tie, not the first of the array. The stop bit 8 (type 1 objects) is set by no creator in the exe (the target flags are 0x14 for the player's shots, 0x13 for an enemy's, 4 for some spells), so there is nothing to model; the bit 0x10 (type 0 objects) is covered by the wall test, which includes the solid scenery (`nav->dyn`); such an object, when touched, also competes in the "nearest" choice (**done 2026-12-11**: `scenery_nearest` over the active solid scenery objects whose rect the shot's box overlaps, by `0x414310` to the object's spot; strict `<`, so a body wins a tie; when the scenery is nearer the body is not struck). No creator in the exe sets the solid clip pair (`+0x2b0/+0x2b4`, default -1), so no solid-scenery clip is ever played and there is nothing to model. The touch list is the screen engine's `SetJudgementObject` over the map's dynamic object block with `Insert(list, 0)` (the head), walked from the head: the block holds the newest object first (each constructor inserts at 0), so the list runs from the oldest to the newest, which for the enemies is the order of `Scenario.Mct`; the player comes before the companion. That is **not** OpenSF's array order when the map has bodiless enemies (holes sit in the last slots): since 2026-12-15 (query10) every caller of the query walks `world_enemy_order` (file order, then the enemies from no file by slot): the option tick's hits (`game_opt_shot_hits`, the player's bolts, `game_fx_strike` and its volley arrow), the companion's leap (`0x460420`), dash (`0x460a00`) and Explosion (`0x461c40`). In `0x45e1e0` the nearest body is kept with a strict `<` (`0x45ecf4`): the first in that order wins a tie. `query_hole.in` shows it: the Explosion (`0x461c40`) strikes a hole (file entry 0) and a goblin (entry 1) in one tick; the original rolls the hole first (hit `0x413e26`, damage `0x412b2a`, no stagger) and then the goblin (its stagger `0x4598cb` last); OpenSF's slot walk had the goblin's stagger draw in the middle. The draw indices agree either way, so `sites.py --score` cannot see it: read the callers.
- *Replaced by design:* the window list and its mutex (`0x457d10..0x457f60`, `0x4587d0`, the three field setters), the item lists (`0x462c30`, `0x462d30`, `0x465900`: OpenSF keeps templates in `sf_ibn` and per-instance values in `sf_econ_state`), `0x465c30` (base + instance elemental values: `pstat_item`, accessories take no base) and `0x465e60` (kind/subtype/id filter with -1 = any: compared inline).


## Engine geometry constants and the bar's CLOSE tab — confirmed (audit of 0x401000..0x421a00)

Sources: ShadowFlare.exe 0x413e40, 0x413ec0, 0x413fd0, 0x4140a0..0x414310 (disassembled, with the data at
0x475160..0x4751c8), 0x417550, 0x412690, 0x4088b0 with its caller 0x404760.

- The angle helpers use decimal literals cut short, not the exact values: "2 pi" = 6.283184 (wrap of
  0x413e40), degrees to radians 0.01745328888888889 (0x413fd0), radians to degrees 57.29579143313326 times 10
  (tenths of a degree, 0x413ec0 / 0x4140f0), and the item ring's "2 pi" = 6.29184 (0x417550). The facing angles are
  `deg * 0.0174532888...` for 315, 0, 45, 90 ... 270, so `sin(90 deg)` is a hair under 1 and `200 * sin` truncates
  to 199: a shot or a drop at facing 3 goes 199 units, at facing 1 exactly 200. Every conversion to an integer
  cuts toward zero (x87 `__ftol`). OpenSF: `src/core/geom.c`, checked by `--crop ... --test-sector`.
- 0x4141f0 is `p2 + (p1 - p2) * dist / hypot` (an integer distance, ratio 1 when the points are equal);
  0x414290 is `p1 + (cos, sin)(atan2(dy, dx) + extra) * |p2 - p1|`, both parts truncated.
- The item ring of a drop table (0x417550): item k of `rolls` lies at angle `k * 6.29184 / rolls`, radius 200,
  `k` counting only the items made. The camera shake starts only within 4000 of the player (0x412690, the
  truncated hypot of 0x414310); sounds within 3000 (0x417260).
- The bar's CLOSE tab (0x4088b0): Status.njp patterns 27..31 (39 x 16) at x 301 on layer 12 (over the bar).
  When any window is open the tab slides up from y 413 to 394 in 20 ticks, holds at y 393 and blinks
  27, 28, 29, 30, 30, 29, 28, 27 (4 ticks each); when every window is closed it slides back down in 20 ticks.
  Its "pressed" state 3 is never set anywhere in the exe: the tab is not clickable. OpenSF: `bar_tab_tick`,
  `draw_bar_tab` (play_ui.c), `--crop-sheet OUT --crop-tab T`.

### Audit 0x407a60..0x41fff0 (confirmed)
* Talk balloon (0x417300): placed at the speaker feet plus the tail t11 offset, no screen clamp. The OpenSF option "Keep Balloons On Screen" (off) restores the clamp.
* MAGIC window (0x407a60): numbers end at column 28; the MP shown is the table cost less the worn items MP reduction (0x44f610); the description is the engine text box (0x456550).
* Item window (0x407170, confirmed): the carry gauge is drawn: worn weight (shield skipped under a two-handed weapon) * 100 / effective strength (100 when the strength is below 1), times 33 / 100, at most 33 cells of 4 px from x 0x152 (right half), y 0xef; Status.njp 0x12 left of x 0x1b6, 0x13 up to 0x1c9, 0x14 beyond. The shown count (`+0xa030`, -1 at a session start = the target at once) moves one cell a tick while the window is open; the cells between shown and target fade by 1000 / distance each; a settled gauge (`+0xa034`) whose target then changed draws pattern 0x15 for a full-strength cell. The drop-zone glow is Status.njp 4 at `100 * +0xa03c` (0..10, up one a tick while a carried item is over x 336..391, y 140..211, else down). OpenSF: `item_gauge_draw`, `inv_window_tick`.
* Item window texts (0x408a80, confirmed): the mine count and the mine maximum both take the palette of the effective mine maximum against the base stat 78 (red below, green above), not of the count against the maximum.
* MAGIC window (0x407a60, confirmed): the name is at (58, y + 7) over its shadow (59, y + 8); the second line of each row is 13 below the first (linespace 1 over the 12 px line).
* Map window (0x40d4d0, confirmed): the title box (area-name buffer, `0x44, 0x2e` to `6 n + 0x46, 0x42`, black at 500, the text over its shadow at (0x48, 0x32)) is drawn after the frame; the frame's pulse counter (`+0xa994`) counts only the ticks the window is drawn.
* Map window scroll (`+0xa998` / `+0xa99c`): zeroed only by the session reset (0x41d3f0) and the recentre key, so it survives a map change.
* Transport's portal flare (0x4201b0, confirmed): each end keeps a timer and a frame; at timer 0 it plays frame 0 (sound 0x33), one frame a tick, and **on the last frame** draws `rand() % 60 + 30` as the next timer (the draw used to be taken at the first frame).
* Help window (0x40e710): the player stands in the two-handed pose (anims 0x18 / 0x19) for weapon types 1 / 3, as in the dye window.
* Session start (0x41d970, confirmed): the plain attack is selected (`player+0x1288 = 1`).

## Player cast pace and the Warrior spin (confirmed, 0x439730.. and 0x437910)

- Cast frame = trunc(ticks x T20[spell] x step[0.6..1.9] x 0.001), in doubles; the first tick enters at frame 0. The hold after the chart is trunc(C / pace), C = 10.0 (Hell Fire, Ice Blast, Lightning Storm, Flame Strike, Dread Deathscythe), 7.0 (Fire Ball, Ice Bolt, Medusa, Mud Javelin), 6.0 for the rest.
- Warrior with a subtype-1 weapon: chart 21, then chart 22 (facing 8) three turns, then chart 23; frame = trunc(ticks x swing pace); during the turns 30 units a tick and, every 6th tick, a strike on everyone around.

Gold piles (confirmed 2026-12-11, `0x466e10`): a new pile goes in the first free backpack cell scanning row by row (y outer, x inner), unlike items, which fill the backpack column by column.

Pattern draw validity (confirmed, `RKC_UPDIB_VSPACKET::Render`): a palette number outside the file's palettes, or a build rect with width or height 0, draws nothing; an entry whose part index is out of range ends the pattern (earlier entries stay drawn).

## Mouse buttons outside the screen (0x4562f0) — confirmed

The per-tick input poll reads the cursor in client coordinates and forces the left and right mouse
buttons (virtual keys 1 and 2) to "up" when the cursor is outside 0..0x27f x 0..0x1df. OpenSF does
the same with the screen size: a left or right press, and a held left button, are ignored while the
cursor is outside the screen (sfplay.c).

**Player states audit (2026-12-11, 0x434ef0 .. 0x43f2e0).** Confirmed from the decomp and now in OpenSF: (1) the player is drawn at `(x + 10 i, y - 10 i)` in every state with `i = +1` on an odd hit counter `+0x1588`, else `-1`; the counter is set to 4 by the tail of the hurt routine (when 0) and counts down a tick; nothing else writes it, so the Warrior blows do **not** shake on alternate ticks (the earlier note was wrong; "Steady Attack" has nothing left to switch) and the stagger shakes only for its first 4 ticks. At rest the body stands 10 units left and 10 down of its spot. (2) Idle's frame is the state counter, one frame a tick (not 20 a second); idle uses chart 24 (weapon subtype 1) or 25 (subtype 3), walk chart 26 for both, run 27 / 28. (3) Footstep: clip 0 on the walk's every 12th tick and the run's every 8th, counter 0 first. (4) The spell cast states draw `rand()` only in Earth Spears, Mud Javelin and Elemental Strike (the hit effect 21000 + rand % 4); OpenSF drew one for every player cast before. The record's attack is at least 1. Not done: non-Warrior blows (states 7..10) play chart 5 then chart 6 (15 + 16, 19 + 20) and the frame of tick n is `ftol(n * rate)` with frame 0 on the first tick; OpenSF plays chart 5 alone; attack record word 5 (`+0x1b8` for Plasma, Lightning Storm, Earth Spears, Elemental Strike, else `+0x1c8`) is not modelled.

## Bar buttons, left windows and their right clicks (0x445bd0, 0x4474b0, 0x447790, 0x44a6f0..0x44ab60) - confirmed (2026-12-11)

Coordinates are the 640 x 480 frame (a wider screen centres it; `ui_bar_click`, `ui_esc_tab_click`, play_ui.c).

- **ESC tab** (x 589..639, y 402..413, `0x445bd0`): with the trade window, the card game and the ESC window all shut it shuts
  every other window (`0x4170f0`), opens the ESC window and plays clip `0x3a`; it is the bar's click either way. With the ESC
  window open the same spot closes it first of all (`0x4458c0`), clip `0x39`. A right click there is swallowed (`0x44a9b0`).
  The cursor over it, over the bar (y > 411), the mission list, the help or the card game is "over the UI" (`0x445750`: no
  hover, no walking by holding the button).
- **Bar buttons** (y > 411 swallows every left click): STATUS x 537..577, y 420..437; ITEM x 583..636, y 429..448; MINE
  x 496..511, y 424..439; run x 360..390, y 448..457; walk x 368..398, y 464..473. OpenSF's boxes were 530..585 x 414..431,
  590..635 x 428..449, 496..511 x 424..439, 360..391 x 448..463 and 368..399 x 464..479. STATUS and ITEM do nothing under
  the ESC window, the trade window or the card game; they open with clip `0x3a` and close with `0x39` (OpenSF played
  neither). Opening STATUS shuts the MAGIC tab, the stores, the map and the mission list; opening ITEM the map, the mission
  list and the SPECIAL ITEM window (not STATUS). MINE lays a mine with clip `0x3a`, silent with none carried or in the
  10-tick pause. The run and walk buttons play `0x3a`. The companion toggle (x 0..111, y 393..408) is silent (OpenSF played `0x3a`).
- **MAGIC window** (`0x447790`): the STATUS tab (x 0..159, y 0..36) and the six spell rows (x 24..55, y 56 + 48 r) react only
  with an empty hand; the page arrows and the quick-slot cells do not care. The window swallows every left click in x < 320,
  y < 412 (OpenSF's swallow ended at y 416).
- **Right click in the left half** (`0x44a8c0`, `0x44a8f0`): with STATUS open it closes it, silently; with MAGIC open a
  quick-slot cell is emptied (clip `0x39` when it held a spell) and the window stays, anywhere else it closes. Both swallow.
- **Right click in the item window** (`0x44a6f0`): a worn item (boxes 0..8) and the transfer box do nothing (OpenSF took the
  item off); a backpack cell uses the item or opens the amount box; anywhere else, the mines box included, it closes the
  window outside a trade, the hand full or not (OpenSF needed an empty hand). **Warehouse and storage** (`0x44a9f0`,
  `0x44ab60`): a right click off the cells (x < 16, x > 303, y < 72, y > 391) closes the window, the hand full or not.
- The gold amount box (`0x441ab0`) ends with clip `0x3a`.
- Player layers (`0x444ca0`): weapon, its second layer, the trail's tint on layer 2, the body armor, the shield (not with a
  two-handed weapon) in that order, a later item winning a layer it shares; layer 2 shows during the blow states.
- Done since (2026-12-11, see "The mouse as the tick reads it" below): the bow's hold-fire (`0x4488c0`), the Warrior's
  left-held + right-pressed blow (`0x448740`), the attack icon's toggle (`0x447570`), the warp gate list, the card table
  and the ESC window letting the bar through below y 412 (`0x448490`, `0x4484f0`, `0x448550`).

### The mouse as the tick reads it (`0x4562f0`, `0x441c00`; confirmed 2026-12-11)

- **Input state** (`play_input.c`): the SDL events only set the buttons' raw state and the cursor; once per 33 ms tick
  `in_poll` makes, for the left and right button, the engine's words: down, down a tick ago, changed, pressed, released and the
  ticks held (1 on the press tick). A button reads as up with the cursor outside the screen. A click let go between two
  polls is kept for one (the engine would miss it; a 1 ms click is nobody's). Nothing acts on an event: the click routine in
  `sfplay.c` runs once a tick (`ticked`) after the events, with the windows' and bar's chain first (`0x4458c0` left, `0x445a40`
  right: dialogs, shop, bar buttons, strip, windows, ... in the engine's order, the first to take the click ends it) and the
  world's part (`0x441c00`) after.
- **The hover list** (`0x4165d0`, `find_hover_list`): everything the pick box touches, ordered by the kinds' rank, then
  nearer last; `find_hover` is its last entry. A click walks it from the top down (`0x448690` left, `0x448aa0` TAB +
  click) and the first object whose handler takes it acts: left takes an enemy, an NPC, usable scenery and a ground
  item (the companion and scenery without a `[CHECK]` pass the click on to the next object, then the ground); right (`0x449a40`) only an
  enemy, and only with the plain attack or an enemy-aimed spell chosen; TAB + left an enemy, a ground item or a lever the companion
  may use, TAB + right an enemy (with none, the dash goes to the click's spot).
- **Hold-fire** (`0x4488c0`, flag `+0x1620`): entering a bow or bowgun blow state (`0x439120` / `0x439130`) sets the flag;
  at the head of every tick it is cleared unless the left button is held past its first tick (the right one too in plain-attack
  mode, `+0x1288`) and TAB is up. While it is set and the weapon's state is a bow's (`0x450630` = 0x13 / 0x14), a held
  button requests another blow every tick, toward the first enemy of the list (`+0x1264`) else the cursor; the request is taken the tick the
  state is free (so a bowgun held on an enemy looses a bolt per blow, as often as its blow lasts). A ground pick-up is
  not done while the flag is set (`0x449240`). Not with a sword or no weapon.
- **The Warrior's two buttons** (`0x448740`): left held (down, the press tick counts) + right pressed, class 6, a weapon of
  state 8, 9 or 10 (subtype 0, 3, 1): the chain blow 0xb / 0xc / 0xd toward the cursor, aimed at the lowest object of the list,
  whatever the mode or spell and without walking the list. The plain right click in attack mode maps 8, 9, 10 the same way
  for a Warrior. A Warrior's plain **left** click (an enemy in reach, SHIFT + left, the hold) is the plain states 8 / 9 / 10
  (`0x435e60`: the swing charts 5 + 6, 15 + 16, 19 + 20), not the chain; OpenSF sets the chain only from those two sites
  (`chain_next` before `PL_ATK_BEGIN`; confirmed 2026-12-11, was open).
- **Walk** (`0x441c00`, walker `+0x378`): a left press that nothing takes walks to the cursor (mode 0, `+0x370 = 0`); while
  the button stays down and the player walks to a point the target is the cursor again every tick (a walk to an object, modes
  1..4, is not re-aimed); held past 10 ticks (`+0x18 > 9`) sets `+0x370`, and letting go while it is set stops the walk (state 1), whatever its mode: a
  walk to an enemy, a person or an item too (confirmed, c03000407 and c04000004, 2026-12-22). Every walk's start clears it.
  A tap keeps walking to the click. A walk that has ended is not restarted by the held button. SHIFT held with no press: the player stands.
  SHIFT + left: the list's walk first, else a blow in place; SHIFT + right in plain-attack mode does nothing.
  (The A* path to each target is OpenSF's own: the engine's walker slides along the walls.)
- **Attack icon** (`0x447570`): with the plain attack chosen the big icon is drawn and only its 16 x 16 corner at y 392 answers: a click
  drops to magic mode with no spell (`+0x1288 = 0`, `+0x127c = -1`: the small icon, the right click does nothing); with a spell
  or none chosen a 26 x 26 box at y 382 answers and chooses the attack; an empty quick slot sets magic mode; clip `0x3a`.
- **ESC window, card table, warp gate** (`0x448550`, `0x4484f0`, `0x448490`): the ESC window takes the clicks above y 412 (and
  its tab); the card table the clicks above y 412 (HIT, STAND); the warp gate window (`g_win.warp`, `warp_click`) the clicks with x < 320 above y 412; the bar
  (belts, mine, run) and, for the gate, the item window stay usable.
- **Hotkeys** (`0x4429b0`): opening ITEM shuts SPECIAL, the map, the mission list and the help; STATUS / MAGIC (one the other's
  tab) the stores, the map and the lists; SPECIAL the item window, the map and the lists; the map the left half's windows and the
  mission list only; none of them in a trade. ESC with any window up runs the close-every-window routine (`0x4170f0`:
  trade, stores, item, status, magic, special, map, lists, dye); the ESC window opens only when none was up.
- **Idle with a message box up** (`0x434ef0`): the player shows chart 9, frame 0 and holds its counter (one mechanism, `pidle_msg` in `sfplay.c`).
- Hooks: `--test-input` (no game folder: timed input into the poll, the hold-fire flag's life, the Warrior's two buttons and the list's walk),
  `--test-input-live GAMEDIR 00000001` (SDL events in the running game: a tap walks on, a held button stops on release, a bowgun
  held on an enemy looses a blow each time its state is free, none with no weapon).
- **The world under the ESC window (confirmed, 2026-12-11):** the original does not stop it. The object tick `0x4274f0` only branches on the network mode and the frame `0x41e4f0` has no gate on the ESC window's flag (`0x48ce5c`), which is read only to gate input and the hover tag; the window is a window like the status window. OpenSF now keeps ticking the world under it and holds it only under its own Options and Key Bindings pages. Left as OpenSF's: the quick-spell strip does not answer under it.


## Bar, banner and title details, as the original (✔ 2026-12-11)

Sources: `0x404ee0`, `0x4050f0`, `0x404760`, `0x403560`, `0x403860`, `0x402520`, `0x4026e0`/`0x402840`.

- **View mode 0x11 (a full-width window: Mission List, Help, the card table, or trade) hides the quick spell bar and
  the bar's alert icons** (durability, mission, the mission name), and **the mission name's 600-tick count does not run
  down while it lasts** or while the item window is open (mode 1): `0x4050f0` returns before drawing and counting. The
  icons are not clickable then either.
- **The mission name** (`DRAWQUESTNAME`): the engine prints the name inside double-byte corner brackets (12 px cells), ending 4 px left of
  the icons (icon x - 4), colour at y 0x170 (368) with the black copy at +1, +1. OpenSF draws the brackets as quotes in the
  half of their cell the glyphs fill, so the name sits where the engine puts it. A click on the line (the name and both
  brackets, y 368..379) opens or closes the Mission List like the mission icon (`0x4050f0`).
- **The SPECIAL ITEM button** (Status pattern 0x74) stays drawn, unlit, while trading (`Pl+0x588`); it is only hidden from the click.
- **The card table**: `0x403560` leaves the next-card flag (`0x48d888`) at 1, so before the first deal (ticks 1..14) the card
  flies towards the house's row (OpenSF showed it going to the player's).
- **The window title** is one string for every state, `ShadowFlare for Window98/Me/2000` (`0x402520`); OpenSF's per-state titles and
  the FPS line are gone (`SFPLAY_DEBUG_TITLE=1` brings the old line back).

**Player states audit (2026-12-11, 0x434ef0 .. 0x43f2e0).** Confirmed from the decomp and now in OpenSF: (1) the player is drawn at `(x + 10 i, y - 10 i)` in every state with `i = +1` on an odd hit counter `+0x1588`, else `-1`; the counter is set to 4 by the tail of the hurt routine (when 0) and counts down a tick; nothing else writes it, so the Warrior blows do **not** shake on alternate ticks (the earlier note was wrong; "Steady Attack" has nothing left to switch) and the stagger shakes only for its first 4 ticks. At rest the body stands 10 units left and 10 down of its spot. (2) Idle's frame is the state counter, one frame a tick (not 20 a second); idle uses chart 24 (weapon subtype 1) or 25 (subtype 3), walk chart 26 for both, run 27 / 28. (3) Footstep: clip 0 on the walk's every 12th tick and the run's every 8th, counter 0 first. (4) The spell cast states draw `rand()` only in Earth Spears, Mud Javelin and Elemental Strike (the hit effect 21000 + rand % 4); OpenSF drew one for every player cast before. The record's attack is at least 1. Done 2026-12-11 (blow audit, below). Attack record word 5 (`+0x1b8` for blows and bolts, `+0x1c8` for the spells) has **no reader**: not `0x412a40`, not the player's hurt routine `0x443cb0`, not the enemy's `0x459690` (the only two callers of the damage function); it is copied and never read, so nothing is modelled (the companion's `0x45f9f0` was not traced to the end).


## Blow audit (2026-12-11; 0x435e60, 0x4364e0, 0x436c20, 0x4372b0, 0x437fe0, 0x438a90, 0x439120..0x439140) — confirmed from the decomp and the disassembly

- **Charts.** Non-Warrior melee (states 8, 9, 10; subtypes 0, 3, 1) plays chart 5 then chart 6 (15 + 16, 19 + 20): frame `f` of the state is in the first chart while `f < length`, else `f - length` in the second, held on its last frame; the state ends on the tick that draws the second chart's last frame, and the idle state starts the tick after. State 7 (no weapon, or a subtype the table 0x450630 does not list) plays 5 then 6 too. The Warrior's blows (0xb, 0xc, 0xe, 0xf, 0x11, 0x12) and the bolt (chart 10) are one chart; each ends on the tick that draws its last frame (frame clamped to length - 1), the next blow of the chain starting on the next tick at its frame 0.
- **Frame of tick n.** `ftol(n * rate)`, rate = 0.6 + 0.1 * step (the doubles of the table at 0x4752xx; step 9 under Increased-Power). Three counter disciplines: `0x435e60` and the Warrior's first blow count first (tick k multiplies `k - 1`, frame 0 on the first tick); `0x436c20`, `0x4372b0` multiply the old counter (tick k multiplies `k - 1` as well, first tick included); `0x437fe0`, `0x438a90`, `0x439140` enter at frame 0 without multiplying, then multiply the old counter (tick 2 is frame 0 again, tick k is `ftol((k - 2) * rate)`). The weapon's own sound plays when the counter after the update is 6 (5 in `0x439140`): tick 7 for `0x435e60`, `0x4364e0`, `0x437fe0`, `0x438a90`; tick 6 for `0x436c20`, `0x4372b0`, `0x439140`. Bolt and special play clip 3.
- **Blow flag.** Only the first chart's layer-0 cells are read, frames `(last, f]`, and only when `f < length` and `f != last`; no fallback frame if the chart has no flag cell (the old OpenSF used frame 5). The Warrior's lunge flag is set on the flag tick, before that tick's step, so the blow tick no longer lunges.
- **Sounds.** The grunt (0x60/99 and the next two for the chain) plays on the flag frame of states 8, 9, 10 and the Warrior's blows only; the bare hand's state 7, the bolt and the special have none. A blow that lands plays clip 6 once per body hit (the Warrior's chain once per target; OpenSF played it once per blow).
- **RNG order of a blow that lands (`0x435e60`).** hit roll; effect `21000 + rand % 4`; the absorption roll `0x44f990` (`rand % 100`, always drawn; OpenSF drew it before the hit roll, and on misses); damage roll; weapon wear `rand % 100 < 30`. State 7 with a staff or rod (weapon kind 8 or 9) draws one more, `0x520c + rand % 3` (21004..21006), after the absorption roll, and uses it instead of the first. A shot (`0x437fe0`) builds its record once: the absorption roll, then the effect by bolt kind (0: `21000 + rand % 4`, 1..3: `21007 + rand % 3`, others none and no draw), shared by every bolt of the pattern (OpenSF drew both per bolt). A bowgun with no durability still plays its state (chart 10, clip 3) and looses nothing; the Hunter's roll (`rand % 100 < 33`, class 5 under Increased-Power) is drawn whenever those two hold, and the special gathers its targets (up to 100 within the 4000 x 4000 box) on the state's first tick, spends one point of durability when it fires, and with no target is the ordinary shot.
- **Idle with a message box up.** While the script message box is up (`+0x410` set by `0x4530c0` when a script shows a message, cleared when the box has been answered) the idle state draws chart 9 frame 0 and holds its counter at 0; OpenSF does that while a dialogue is open. (The earlier note "bow idle 9" was this.)
- **The fall (`0x435b60`).** No text of any kind (the old "YOU HAVE FALLEN" overlay was OpenSF's): the state draws chart 4 frame by frame (the counter moves after the draw), and once it has drawn the last frame a counter counts ticks; when it has passed 119 on the last frame and the player is the local one, the town change is requested by itself. No click or key revives (the old click / Enter wait is gone). The first tick also closes the open windows.
- **Script tables.** `0x430770`, `0x4307d0`, `0x430830` are bisections (hi = n - 1, lo = 0, mid = (hi + lo) / 2): `find_flag` in `scr.c` is now the same (the shipped tables are all ascending and unique, so nothing changes there). `0x4304b0` / `0x430540` run every status block of type 7 / 8 and ignore each sentence's result; `0x434920` writes ELIV, TEMP, NET (broadcast in network mode 1), WARP, SAVE and EXSTRG (the player's `+0x55c` array) and does nothing for other kinds. No shipped script stores into an ELIV operand (`--` scan of the 36 scenarios), so OpenSF's missing ELIV store is unreachable.

## The random stream (`rand()`, confirmed 2026-12-11)

* **One stream.** Every roll of the game is the MSVC C runtime `rand()` at `0x467c6e`
  (`holdrand = holdrand * 214013 + 2531011; return (holdrand >> 16) & 0x7fff`, `holdrand` per thread in
  the runtime's thread data). 129 call sites in `ShadowFlare.exe` (combat, loot and shop stock, item
  instances, GETRANDAM, CREATEITEM gold, map-load enemy phases, title smoke, the bottom bar's sparks,
  effects, card deals, rain, the save key, ...), none in any of the 14 DLLs (no DLL contains the LCG
  constants or imports `rand`). **Two streams in one run, measured 2026-12-11:** the title's constructor
  (`0x420c40`) runs on another thread and draws its 10 smoke start phases (`rand() % 90`) from that thread's own
  runtime block (seed 1); everything else, the title loop (`0x420df0`), the load and the game, shares the
  logic thread's stream. OpenSF's title keeps those 10 on a private stream (`play_title.c`). Only the FIRST title is
  built on that other thread: a title built again (BACK from Character Creation) is built by the logic thread, its 10
  draws at `0x420d98` following the 10 smoke restarts (`0x4218c2`) of the first title in the same thread's stream (draw
  trace, title_new.in, confirmed: n_title_again's smoke matches at the same title tick).
* **Seed.** There is no `srand` call in the exe: the thread data is initialised by `0x469110`
  (`holdrand = 1`), so the original starts every run at **seed 1** and a run is a pure function of its
  inputs (no time seed; nothing to set under Wine). `0x467c56` is an exception-unwind helper, not
  `srand`.
* **OpenSF.** `src/core/crt_rand.{h,c}`: `sf_crt` (an `sf_rng`, initially 1), `sf_rng_next(&sf_crt)`,
  `sf_crt_rand()`, `sf_crt_srand(n)`. `sf_loot_rng` is the same type; combat, loot, the script VM
  (`host.rand`), item rolls, new-character items, the SSV key, title smoke, the HUD sparks and the
  OpenSF-only fallbacks (random bats, wandering of Mct-less enemies, unscripted drops) all draw from it.
  `sfplay --seed N` (decimal or `0x`) starts the stream at N; the default 1 is the original's, so a
  differential run needs no option unless the original is patched to call `srand(N)`.
* **Order.** The draw order of each site follows its function in the exe (earlier audits). The sparks
  of the bottom bar (`0x4039f0`) draw once per painted frame (2 x fps slots per bar); OpenSF runs them per
  30 Hz tick, 60 slots, so the stream stays in step with the original only while the frame rate matches.


### The rand() stream at the start of a session (differential run, 2026-12-11)

The first report said the original made about 3730 `rand()` calls during load that OpenSF did not. That was a
measurement artefact (the probe only finds the thread's counter at tick ~28, and the sparks of the bottom bar
draw from tick 1); the numbers, read by patching the sandbox copy's `rand` to log its caller and the frame counter:

| draws | where | OpenSF |
|---|---|---|
| 10 | title constructor `0x420c40`, **other thread's stream** | private stream, not `sf_crt` |
| 11 | title loop `0x420df0` (a plume ended: new start phase `rand() % 100`), logic thread | real title: its own draws; `--skip-draws 11` for a run that starts in the world |
| 127 | `0x458de0`, one `rand() % 120` per enemy object of the map (all 127 of Scenario 00000001) | already there |
| 238 | **the save loader `0x44cac0` builds every item of the save as a new item** (`0x462d30` with no data: weapon `0x467310`, armor `0x466570`, accessory `0x465730` roll all 47 attribute slots, `rand() % 100` against the chance and, if it passes, a second `rand()` for the value; a weapon skips the second when min = max), then lays the saved record over it (`0x465f80`). The values are thrown away, the draws stay. Order: the worn slots, the three lists, the ten storage tabs, the four special-item lists. The test save (2 weapons, 3 armors) = 238 draws | `burn_load_rolls` in `inv_from_save` (`play_game.c`) |
| 0 | the rain objects (`0x41fe20`) draw only while it rains | |

With these the stream position at the first tick is the original's (logic thread: 376 = 11 + 127 + 238; OpenSF with
`--skip-draws 11`: 376). **There is no "tick 27 spark gate"**: the bar sparks draw from the first tick in the original (144, 132, 126,
130, 134, ... per tick) and OpenSF's per-tick counts are identical for the first 27 ticks (checked frame by frame
with a per-frame counter in the patched copy); the first tick also holds 27 draws of the nine awake enemies (AI pick,
then the wander rectangle's x and y) and 12 of the entry script (`CREATEOPTIONANGLE` kind 0).

Also found: the enemy's "somebody is near" test (`0x458f70` asking `0x459500`) is the **rectangle gap**
(`0x4143c0`, edge to edge, minus 1) to the nearest living player being at most 5000, not the centre distance. An
enemy 5137 away by centres and 4932 by gap thinks (and draws). OpenSF used the centre distance and skipped it, so
one enemy of Scenario 00000001 started a tick late; fixed (`enemy_tick`).

Still apart (fight/walk scenarios): about 120 ticks in, the streams are 5..12 draws apart (an enemy decides one to three
ticks earlier or later than in the original: the first at OpenSF tick 29, an enemy whose gap is 4995 while the original's
has not yet crossed 5000, so the player's walk differs by a few units), and by the first goblin sighting about 100..160.



**Companion start spot and first frame (differential run, 2026-12-11).** Read from the original's memory (companion object `16000000 + player`, position at +0x18/+0x1c, facing at +0x10, state at +0x164): after the first load and after a warp alike the companion stands exactly on the player's spawn spot with the player's facing, state 2, INACTIVE; it walks to the player only later. OpenSF does the same (`partner_place_on_player`), and the companion sprite is pixel-identical in the fight and warp scenarios. The first rendered frame has already run one tick (the entry script has hidden its objects); drawing before the first tick shows them raw. A shop-buy scenario was not added: no shop is reachable by clicks within the scripted warp scenario.

## Effect records 0x429ec0 .. 0x42d380, read in full (audit 2026-12-11)

- **The dispatcher `0x429ec0`** (all 801 lines read): kinds 0..7 (0x42a300), 1000 (mine), 9000, 10001..10021, 20000, 20001, 20005..20011, 20012, 20013, 20014..20018, 21000..21025, 21028..21030, 21031, 22000 are the ones listed in `r3b-world-effects.md`; **any other kind returns 1 and stays in the list for good, doing nothing** (20002..20004, 21026, 21027 are never raised by the exe, so nothing is lost). The option ids behind the kinds match OpenSF's `effect_folder` table exactly (every immediate checked: 21004..21006 = 11000017..19, 21014 = 11000027, 21028 = 11000230).
- **Who raises the five ids** (confirmed): **21004..21006** (`0x520c + rand % 3`) are the hit effect of the staff and rod's blow (weapon subtype 8 or 9, the bare-handed state `0x439140`): the record is first made with `21000 + rand % 4`, then, for those two subtypes, the hit effect is **drawn again** (a second `rand`); OpenSF's `game_melee_spark` does both draws. **21028** is raised on the first tick of the Identify cast (`0x43f8d0`, state 0x27), on the caster, option 11000230, chart 8, height 0 (`sfplay.c`, the cast state's entry). **21014** is raised by no code in the exe: it can only come from data (the weapon's hit effect in `Item.Ibn`, a script's CREATEEFFECT); OpenSF reaches it through `effect_folder` the same way.
- **Heights (`0x42b860`, record `+0x24` = the 7th argument of `0x42fdc0`)**: every effect made for a body or a spot passes **0**: the sparks of a hurt enemy/player/companion, the extra spark, the death-save flash, the Magic Shield and Counter Burst flashes, Identify's flash, the **Heal flash 21020 (`0x43ca60`, which OpenSF drew at 200: fixed to 0)**, the fall 21010, the chill. Exceptions: the miss text 400, the blood 250, the enemy missile's own height (+0x190), the spell objects 200 (250 for an enemy caster, 0 for kinds 0x2713, 0x2714, 0x2715, 0x271a, 0x271d, 0x2725). A script's CREATEEFFECT (`0x430f80` op 0x24) passes its **operand 3** as the height (OpenSF ignored it: `game_effect_h`), operands 5 and 6 as the box corner.
- **Effect sort point (confirmed, done 2026-12-11)**: the option rect of `0x42b860` is (`right + 1`, `bottom + 1`) of the box the creator `0x42fdc0` was given, all four corners, so an effect is sorted by that one point. OpenSF stores it relative to the effect's own spot (`sort_x/sort_y`), from the body it follows (player `PLAYER_RECT`, companion, enemy k) or, for the script CREATEEFFECT, from operands 5 and 6; effects without a source keep the +-30 box.

## Cast audit (2026-12-11; 0x43a260, 0x43d670, 0x43e5e0, 0x43f8d0, 0x43fcc0, 0x440180, 0x440530, 0x437fe0, 0x439130) - confirmed from the decomp

- **Shields**: Energy Shield switches on only when MP is not 0 (off always works). Casting Magic Shield resets the Counter Burst flag counter and the flash timers `+0x162c` / `+0x1630`; casting Counter Burst resets the Magic Shield one; the timers reset on every cast, on or off.
- **Transport**: the portal opens on the cast state's first tick (not at the blow). It probes four strips from the player, walls only, `0x4145b0` mode 0: up {-80,-580,79,79}, down {-80,-80,79,579}, left {-580,-80,79,79}, right {-80,-80,579,79}; the preferred direction first, then 0..3. The first free strip takes the portal; a failed cast leaves the MP spent. **MP site located 2026-12-11:** the click routine `0x441c00` checks `MP >= cost` (`0x44f610` applied to table 16, refused when short, exactly the cost passes) and, a few instructions later in the same step that picks the cast state (spell + 0x16) and stores the aim, subtracts the cost (`0x4428cb`); the right click `0x449a40` does the same at `0x449c92`. Nothing in the Transport state `0x43a260` touches MP, so there is no refund when the portal fails. OpenSF spends at the click (`game_cast_spend_mp`): matches.
- **Sonic Blade**: a weapon swing (charts 15/16 for subtype 3, 19/20 for 1, 5/6 otherwise), effect 21025 on the first tick, the blade object and clip `0x9a` at the blow, no grunt and no body strike. Its power is spell power x physical attack (`+0x1b4`) / 100, at least 1. **Table settled 2026-12-11** (`0x43e5e0`): the power is `0x417410(15, level, 0) * +0x1b4 / 100`; the first argument is the spell number 15 (Sonic Blade) and column 0 selects **table 17**, so `sf_spell_params_get` (table 17, row 15, cast level) is right; an earlier note suggested table 15, which was the spell number.
- **Identify / Explosion**: matched (item window pick state; companion order 6 after the `0x4145b0` probe). The edge is closed 2026-12-11 (`0x43ff48`): the original refuses the companion only when its HP is below 0 (or the object is missing or its flag `+0x210` is set) and then by its state 7, 9, 10; OpenSF now refuses HP < 0 (`game_explosion`), no longer HP 0, and has no DIE refusal.
- **Bolt `0x437fe0`**: the angle is the engine angle (cos, -sin); offsets are added in the original order (patterns 3/4: 0, -15, +15; 5/6: 0, +-10, +-20; 7/8: 0, +-8, +-16, +-24 degrees; pattern 1: two bolts at +-8 starting 200 off the offset angle, flying the base angle); start points truncate toward zero (`0x4140a0`); the chart direction is the octant of the base angle for odd patterns, of the bolt's own otherwise. `bolt_aim_*` is the click angle (`+0x1268`): wired 2026-12-11. Every click that begins an attack, a cast or a hold-fire shot stores the angle toward the cursor (`0x441c00` at `0x442450`, `0x448740`, `0x4488c0`, `0x449a40`); OpenSF keeps the cursor's world point of that tick (`in_aim`, `sf_in_state.aim_*`, `PL_ATK_BEGIN` in `sfplay.c`) and `game_fire_bolt` flies toward it when no enemy is aimed at; without a click it still falls back to the facing.
- **Bow (subtype 4, state 0x13)**: chart 10, nothing flies (the record kind is the weapon pointer); only the absorb roll and the Hunter roll are drawn. No shipped weapon has subtype 4.
- **Explored-map overlay** (`0x40d4d0` with `RKC_DIB` `0x1000b150`): the picture is opaque (flags 0x25), then the key-0 mask packet (flags 0x1024) blackens only the hidden pixels inside the mask's extent; outside the extent nothing is drawn.

- **Chill `0x42d380`** (settled from the disassembly): tick 0 makes OPTION 11000028 (life = its chart 8 length) and 11000029 + n (n = the effect's kind - 21015; life = the wait `+0x44`); then `end = wait - 1` (the tick counter itself when that is negative); on the tick whose counter equals `end` it makes 11000033 at the source's spot **of that moment** and returns 0, otherwise it counts. So the end piece appears on effect tick `wait - 1` (tick 0 when the wait is 0 or 1), one tick **before** the ice piece's life runs out, not when it dies. OpenSF: `game_chill` makes a record (`missile_t.chill`) ticked in the effect phase with the other records (`game_tick_effects`, newest first) and `game_chill_tick` makes the end piece.


## Differential-test findings (2026-12-11, `tools/difftest`, the original under Wine against OpenSF)

Fixed after the first harness run (each confirmed by running the original):

- **The player stands on the spawn point itself.** `0x426200` copies the spawn record's x, y into the player
  (`+0x2e0`, `+0x2e4`) and its direction into `+0x31c`; there is no snapping to a walkable cell. OpenSF snapped to the nearest
  nav cell centre (up to 80 units), which shifted the whole scene by (-1, 14) px at the start of Scenario 00000001.
- **Nothing lies on the ground at a map's start.** An early OpenSF demo dropped a Bastard Sword and a potion near the
  spawn; the original has none (removed).
- **Ground chips are drawn without colour key.** `GROUNDBLOCK::SetPacket` (`0x100035c0`) passes packet flags 1 (no key),
  so palette index 0 is a colour, not a hole. OpenSF skipped index 0 and left black dithered dots on grass.
- **The save's scenario is the parent id** (see "Saved games"), and the companion starts INACTIVE (see the companion notes).
- **Display Darkness.** The code always draws the darkness pass (`0x41e4f0`: `+0xa744 = 1` since the object was built, level
  `+0xa9f8 = 1000`, width `iVar5 != 0` outside view mode 0x11; `DAT_0048d538` is read only by the options window), so on Windows
  the original draws it whatever the option says. The original under Wine draws none (screenshots at the game start show bright
  corners); why was not found (Wine's DIB / hispeed path is the suspect, unverified). OpenSF is unchanged.

## Window audit corrections (confirmed 2026-12-11)

- Flags 0x48ce48 / 0x48ce4c (GameObj +0xa054 / +0xa058) are the warehouse and the tabbed storage windows, not magic or class-tab windows. The storage window draws patterns 14 and 15, then (tabbed only) pattern 73 (the 320x72 strip with the close X; no separate CLOSE sprite) and ten key-less 20x23 icons at x = 24 + 24 i, y = 41: pattern 74 when the tab is unavailable, 85 + i on the current tab, 75 + i otherwise. A tab is available when its EXSTRGn variable is exactly 1.
- 0x4170f0 also closes the trade window (dropping the held shop state) and the card game. The per-tick check closes everything while a modal text window (the TALK box) exists, except while the gold amount box is active (text box mode DAT_0048d708 == 1). Quest-banner and dur-icon clicks play no sound; the banner opens the mission list without resetting the selection, the icon opens the item window. STARTCARDGAME does nothing while the trade window is up.
- Special item window right click (0x44ae20): outside the window (x >= 320, y < 412 is inside) it closes and the click continues; inside, medicine in list 3 is used, the four cell areas keep it open, anything else closes it; left clicks inside are swallowed and never use drugs.
- Quick buy (0x44b020): a mine at its maximum buys nothing; a consumable with a drug attribute goes to the belt first (row by row) then the pack; the sound is the item's own clip.
- 0x44b400: right clicks on the bottom-left spell strip (x 0..15 plus eight slots from x = 16, 16 px each, 26 for the selected one, y 392..407) are swallowed unless the magic window is open.
- Companions (0x4501c0 / 0x450500) appear at the owner's exact position. TALK start (0x4530c0) closes the gold amount box first and is dropped while another talk balloon is up. The answer report (0x453220) stores and runs only when the speaker has a TALKEND block.
- Text boxes (RK_CheckStringSJIS 0x10004e80): lead bytes are 0x80..0x9f and 0xe0..0xff; backspace, delete and the cursor keys move over a whole pair.
- **Left-click chain (`0x4458c0`, compared 2026-12-11):** the order is the level-up message (`0x451cb0`), the close tab area (never armed), the special item window (unused), the spell strip, the bar, the status, magic, item, special-open, warehouse and storage windows, the warp list, the help, the shop, the bar icons, the ESC window, the dye window, the card table, the map, then `return +0x1624 == 1` (the Identify pick swallows the click). The only handlers whose areas overlap are the level-up message and the windows; OpenSF now asks the message first, as the chain does.
- **Companion facing (`0x4501c0`, confirmed 2026-12-11):** the creation also copies the owner's facing (`+0x31c`) into the object's facing (`+0x10`), so a new companion (scenario entry, `CHANGEPARTNER`) stands facing the way the player does, not facing 0. OpenSF: `sf_partner_ai_place(..., facing)` and `partner_place_facing`, with `sf_game.pdir` kept by the tick.
- **Text box and name tags (`0x4530c0`, `0x40ee70`, confirmed 2026-12-11):** starting a talk balloon closes the gold amount box (the global text box in mode 1) first; the hover name tag routine returns at once while that box is open, so no tag is drawn. OpenSF: `game_talk` and the hover tag in `play_ui.c`.
- **Correction 2026-12-11:** `0x45d620` / `0x45d710` / `0x45d850` are the NPC's states, not a scenery's; see "The people's state machine" below (implemented).

## The people's state machine (confirmed 2026-12-11; `0x45d150` tick, `0x45d3d0` selector, `0x45d480` commands)

Fields: state `+0xf0` (1 idle, 2 walk, 3 talk pose, 4..19 action), request `+0xf4` (0 = none), busy `+0xf8`, frame counter `+0xec`, movable `+0x100` (starts 1), loop flag `+0x180`, back-to frame `+0x184`, at frame `+0x188`.
- **Commands** (`0x45d480`): `C_STOP` (0x12): movable = 0, busy = 0. `C_MOVABLE` (0x13): movable = 1, state = 1 at once (the frame counter is not reset, the idle timer `+0xfc` is), busy = 0. `C_ACTIONREQ` (0x14): busy = 0, request = action, loop = (repeat != -1), back-to = a3, at = a4, idle timer `+0xfc` = 0. So repeat `0` **loops** (the old note said once); only `-1` plays once. `C_SETANGLETO` (0x15) turns the NPC toward the target.
- **Tick** (`0x45d150`, wander branch aside): when not busy, a free NPC asks for state 1 unless it is in it; a stopped NPC that is not in state 3 and has no request >= 4 asks for state 3, or state 1 while the last talk was in the partner's window (`0x4308b0` non-zero). Then, busy: run the current state; otherwise run the request (and clear it) or the current state.
- **State functions:** entering a state sets the counter to 0 (state 1 / 3: `+0xec = +0xfc = 0`; actions also busy = 1), staying adds 1 to the counter. State 1 draws chart 0 at the counter (the draw loops it). State 3 (`0x45d710`) draws chart 2 and, when the chart does not loop (status bit 0) and the counter reached the facing's frame count, holds the counter at count - 1. State n + 4 (`0x45d850`) draws chart n + 3: without the loop flag it ends on the tick whose counter is count - 1 (busy = 0, request = 1); with it, on the tick whose counter equals at (-1 = count - 1) the counter is set to back-to - 1 (back-to -1 = -1, so the next tick draws frame 0). The frame drawn is the one before that reset. All NPCs start at frame 0 and count one a tick (OpenSF drew idle NPCs at 16 frames a second with a per-NPC offset until 2026-12-11).
- **The wander (confirmed 2026-12-11 from the disassembly and by reading the original's NPC objects out of its memory over 1453 ticks in Cold Svalt Town (scenario 01000000), all seven wanderers of the map (Ostare of 00000000 was not run in the original); `0x45d150` and `0x45d9f0` are not in the decompiler output).** The loader `0x427b50` hands the object ten words (`0x45d120` copies them to `+0xc4`): t1 `+0xc4` = the walking pace (units a tick, a double for the walker), t2 `+0xc8` = the tick limit of a walk, t3 `+0xcc` = the idle ticks between walks, `1 - t10` `+0xd0` (the NPC wanders when it is 1, i.e. t10 = 0), t9 `+0xd4` (only read by the C_SETANGLETO command), the walk area `+0xd8..+0xe4` = x1, y1, x2, y2 (the tail's box t5..t8, added to the NPC's own place unless t4 says it is absolute: **world coordinates, fixed**, not following the NPC; every position the original showed stayed inside it), t11 `+0xe8`. Eight shipped NPCs have t10 = 0: Ostare (scenario 00000000: pace 10, 30 ticks, idle 30) and seven in 01000000 (Alex 9/30/240, Salam 9/30/90, Ajis 9/20/120, Carls 12/20/20, Rosanna 8/30/30, Jill 4/60/160, Wizard Izaram 8/30/110).
  * **Tick** (`0x45d150`), for a movable NPC with `+0xd0 == 1` (single player; `DAT_00482db0 == 2`, a network client, takes another branch that follows the server's `+0x84 / +0x90 / +0x94 / +0x70..+0x78`, not modelled): the free / stopped asking of the generic tick is skipped; when not busy, the idle timer `+0xfc` equals t3 and the area is not a point (`x1 != x2` or `y1 != y2`) it sets the walker up (`0x454210` with the map, the object id, the position, the NPC's own judgement rectangle, the pace t1 as a double, **mode 3**, no target, the area, the tick limit t2, the flag `+0x6c = 1`, jitter chance and interval 0), asks for the state 2 and sets the timer to -1. Stopped (C_STOP), busy and not-wandering NPCs run the generic tick above. The state function then runs: a request is consumed first.
  * **Timer `+0xfc`**: every state function that restarts (state 1, state 3, the actions 4..19) sets it to 0 on entering and adds 1 when it stays (state 1 and 3 and the actions); state 2 sets it to -1 on entering and leaves it alone; `C_MOVABLE` and `C_ACTIONREQ` set it to 0. The tick compares it **before** the state runs: an NPC that entered state 1 on tick E starts walking on tick E + t3 + 1 (read from the original: Carls, t3 = 20, 1 -> 2 after 21 ticks, in all five cycles seen, every other NPC likewise; from the load, t3 + 1 ticks).
  * **State 2** (`0x45d9f0`): entering sets the counter to 0 (the draw is chart **1**, frame = counter, one a tick), staying adds 1. It calls the walker `0x454930(walker, &out, 0, 0xff, 0)` (the same mask as an enemy: every other body blocks, the NPC itself not). While it returns 1 the facing is the wall-follow's direction (slide 1 -> 3, 2 -> 7, 3 -> 5, 4 -> 1) or else the octant from where the NPC stood (before this tick's step) to the goal (`0x413ec0`, the same function as the enemies'; 92 of 101 walks in the log had exactly one facing equal to the octant start -> end, the other nine had a wall-follow); when it returns 0 the request is set to 1 and the state to 0 (the idle pose from the next tick, timer 0). The place is then set to what the walker wrote and the chart is drawn.
  * **Walker mode 3** (`0x454310`): first `counter == t2` returns 0 (so the NPC takes exactly t2 steps and the t2 + 1st call ends the walk), at counter 0 the goal is drawn: **`x = rand() % (x2 - x1 + 1) + x1`, then `y = rand() % (y2 - y1 + 1) + y1`: two `rand()` calls from the shared stream on the walk's first tick, none after**; then the aim is the goal, the counter runs on and it returns 1. The step is the walker's (`0x454930`: a straight step of `ftol(d / |d| * pace)` per axis, the wall-follow round obstacles); a walk ends early when the goal is reached or the NPC cannot go on (read from the original: Rosanna 21 steps, Alex 10, Izaram 13 ...). An NPC is not saved: the Ssv holds no NPC position, so every load starts the NPCs on their place with the timer at 0 (the original's NPC objects are created at the load; their timer equals the tick count from then on).
  * **Scripts, talk, collision:** `C_STOP` (talk, the shipped scripts' first command) clears movable and busy; a wanderer then leaves the walk branch (state 3 from the next tick; the place stays where it was) and `C_MOVABLE` restarts the idle timer at 0, so it waits t3 + 1 ticks. An action (busy) blocks the walk. The NPC's judgement box moves with it (every mover's bodies list reads the live position), scripts that read an NPC's place (talk balloon, labels, the pick) read the walked place. A wandering NPC blocks the player, the companion and the enemies as a standing one does.
  * **OpenSF:** `npc_t` carries `timer`, the tail words and the embedded `sf_walk`; `npc_run_state` state 2 and `npc_walk_step` (`play_game.c`), `game_bodies(self_kind 3)` leaves the NPC itself out, the loader (`play_world.c`) fills the area; `game_char_pos` returns the live place. Per tick `rand()` draws: 2 at the start of a walk, 0 otherwise (the harness's draw counter).
- Verified by `sfplay --crop OUT --test-npc GAMEDIR 00000000` (idle counter, C_STOP / C_MOVABLE, an action once, a looped window, a loop back to frame 0, C_STOP interrupting an action; the wander: the timer reaches t3, two `rand()` calls and the goal as the formula, no draws while idling or walking, the walk's chart and frame counter, no step longer than the pace, the end in state 0 with request 1, C_STOP on the way, a busy NPC does not walk, a point area stays put). The same run on `01000000` lists the seven real wanderers and checks the same cycle on a standing NPC given made-up numbers. The original was read with a scratch copy of `tools/difftest/tickrun.py` that scans the process for the vtable `0x476dc0` and logs `+0x18 +0x1c +0x10 +0xf0 +0xf4 +0xf8 +0xfc +0xec +0x100` of each NPC per tick; OpenSF's per-tick state sequence (state 2 on ticks 241, 513, ...; end on 271, 543; idle again the tick after) agrees with it for the same NPC. The goals themselves differ in a harness run because the two `rand()` streams are not in step (the difftest drift), so the pictures of a wanderer cannot match yet.


- Scenery ACTIONREQ states (0x45d710 / 0x45d850) are decoded (opcodes 0x12..0x15, states 1 idle, 3 once on chart 2, n >= 4 chart n - 1 with an optional loop window) but not implemented; no shipped script uses them.

## Differential run, round 3 (2026-12-11): exact draw trace, walk and wander (confirmed against the original's memory)

Method (tools/difftest): `patch_trace.py` puts a cave on the exe's `rand()` (sandbox copy only) that logs {caller, frame counter, thread} of every draw to a ring; `tickrun.py` copies it out, plus the player's and every enemy's position and AI fields (`+0x1fc/+0x200/+0x204/+0x208/+0x278`); `sites.py` compares the non-spark draws index by index (`--seq`, `--score`). The original is **not deterministic by one frame**: an input fired at counter k is taken in frame k or k+1, run to run (not fixable with a faster injector or a delay), so `compare.sh` runs OpenSF with event lag 0 and 1 (`OPENSF_REPLAY_LAG`) and keeps the better. With the right lag OpenSF's tick k is the original's frame k (same draws, same states).

Found and fixed:
- **The original has no path search.** A click walk heads straight for the click and slides along walls; OpenSF's A* made the player walk another way from the first step. The A* is now the off-by-default option "Path Finding on Clicks" (`g_opt.path_assist`, 27th number of opensf-video.cfg); off, the one waypoint is the click.
- **The bar sparks step on every logic tick from the first** (frame 1 draws 144); OpenSF skipped the first tick, which shifted every later spark count by one step.
- **Wander (0x45c3c0, counter `+0x278`)**: the first tick sets the counter to WALK + PAUSE (which starts a walk at once); while not walking a counter below WALK is raised to WALK; a counter equal to WALK + PAUSE picks the goal (x, then y) and zeroes it; it goes up by one at the end of each tick. So a walk lasts until the goal is reached and the pause that follows is PAUSE ticks, not a fixed WALK + PAUSE period (OpenSF used the fixed period).
- Enemy rects match the original's for all 127 enemies.

Result (walk scenario, best lag): the non-spark draws agree index for index through 66 draws (frame 43). Still apart: an approaching enemy that slides along a wall steps (-10,-11) in the original and (-9/-10,-11) in OpenSF from frame 42 (wall-follow rounding in `sf_walk_move`, 0x454930 not compared yet), after which its jitter draws start at a different tick.

**Walker compared instruction by instruction (2026-12-11, `0x454930`, `0x454310`, `0x414290`; confirmed by the draw trace and the enemy positions).** The straight step, the clamp, the truncation (`ftol` of `dx / d * speed`, `d` the truncated hypotenuse), the probe table, the wall-follow and the pass test of `sf_walk_move` are as the disassembly. The wall-follow was never the cause: the frame-42 step was a straight one. Five causes, all fixed:
- **The jitter turn `0x414290`** is `atan2(dy, dx) + th` with `dy, dx` the integer way to the goal, the length `d` **truncated to an integer** (`0x414310`: `ftol(hypot)`), each coordinate `(int)(d * cos|sin(angle))` and `th = (rand % 2001 - 1000) * 0.0010471973333` (the exe's constant, pi / 3000; OpenSF had `0.0010472` and the untruncated length). The aim was 1..2 units off, which flipped a truncated step by one unit some ticks later (-9.9958 instead of -10).
- **The companion's follow draws `rand()` every tick.** Its walker is set up by `0x454210` with mode 4 (follow; mode 1 for a fight or a fetch), jitter chance 0 and interval 0: `0x454310` runs `rand() % 100 < 0` every tick the gap is above the range (one draw, never a jitter; caller `0x4546e8`, `0x454412` in mode 1). OpenSF drew nothing (`exec_move` now draws one). This shifted every later draw.
- **The player's click walk stepped with a carried remainder** (`sf_walk.smooth`, on for the player): the engine truncates the step every tick. `smooth` is now set only with "Fixed Walk Speed" (`g_opt.fixed_walk`, the old non-integer stride).
- **The player's walk ends on any answer but 1** (`0x435371`: `cmp eax, 1`, else `+0x318 = 1`, `+0x314 = 0`; the position is copied only on 1). A pass of the goal (flag 0) therefore stops him where he stood, without the step that crossed it. OpenSF kept sliding along the wall; with Path Finding on Clicks off it now drops the walk and keeps the position (`sf_walk.ended`). An enemy's caller (`0x45b887`) stores `out` whatever the answer, as OpenSF does.
- **The click's world point read a lagging camera**: the engine's input uses the scroll the last paint left (the player's pixel at the end of the last tick); OpenSF's camera follows the interpolated draw position between ticks, so a held mouse's goal differed by up to half a step (some units in y, 5 per screen pixel). With the engine's scroll (Smooth Camera off) the input now reads the camera aimed at the tick-start position.

Result (walk scenario, best lag): the non-spark draws agree index for index through **152** draws (frame 87, was 66), the player's positions through frame 79 and every enemy's position through frame 110. Still apart: the player's click walk ends one step early (the walker's pass test fires on the call that crosses the goal at frame 80, the original's player is at the crossing point and stops on the next call; the goal and `start` it holds there are not known, so the disassembled rule (`0x435371` takes the position only on 1) is kept and this one step is open), and at frame 87 the player is struck and OpenSF draws the stagger roll (`sf_combat_stagger_player`) at that tick where the original does not until later (fight scenario, not the walker), and an enemy's wander goal from frame 111 follows the shifted stream.

## Differential run, round 4 (2026-12-11): cast, inventory, warp, fight, pickup (confirmed against the original's draw trace and memory)

`tickrun.py` can now log the player's derived stat block and the durability of the worn items per frame (`TICKRUN_PSTAT`, `pstat.log`).

Found and fixed (each moved the first mismatching draw):
- **Transport's portal flare waits for the fourth ring** (`0x4201b0`): the four rings start at 300 and drop 50 a tick from age 0, 7, 14, 21, so the ring at 21 is 0 at age 27; the flare (sound 0x33, frame advance, the `rand() % 60 + 30` draw at its last frame) and the wait countdown run only from then (`+0x30 == 0`). OpenSF started them at age 0, 27 ticks early.
- **The hurt routine's tail comes last** (`0x443cb0`): the draws of a hit on the player are, in order, the damage (`0x412c85`, before the routine), the wear rolls of body (30), shield (30, skipped under a two-handed weapon) and feet (20), the proc roll (`0x44f7a0`), the stagger chance (`0x4444b6`), and only then the attack's sparks with the word-0x48 extra spark (`rand() % 100 < 20`, then `% 8`, then `% 2`). OpenSF drew the sparks first, so the wear rolls got the wrong values (a body piece of durability 1 broke 41 ticks early, the player's evasion fell from 80 to 60 and a later hit that missed in the original landed).
- **A single-player enemy with nobody near is idle, not walking home** (`0x458f70`): with no living player within 5000 (rectangle gap, `0x459500` with range 0..5000; the companion counts only when no player is found) or with SHOW and MEAN both 0, the enemy takes the idle default: mode 7, current action 0, event 0, nothing chosen, the timer `+0x208` and the wander counter `+0x278` still go up. The walk-home branch (`0x4590e3..0x45918c`, 300 / 1800 distances) is gated by `DAT_00482db0 == 2`, a network client, and was never taken in single player; OpenSF walked and teleported such enemies home (and picked a new action a few ticks early).
- **A melee swing at nobody still draws the blow object's spark** (`0x45a9a1`, `rand() & 3`): `0x45ac90` rolls it before it looks for a target, so an enemy that strikes with nobody in reach draws once; the companion branch draws it before its own checks.
- **The Warrior's lunge aims at the click's target and moves in whole units** (`0x4364e0`): the step is `0x4140a0` with the aim angle `+0x1268` (the angle to the enemy under the click, else to the click point; not the facing octant): both offsets cut toward zero, 0, 10, .. 60 units, then the swept mover `0x414990` with mask 0xff (an enemy body in reach stops it). OpenSF used the octant vector and a walkable test of the end point only. The spin (`0x4140a0`, r = 30) likewise.

Results (draws that agree index for index, best event lag): cast 61 -> all 319 (to the end); inventory 123 -> all 220; warp 65 -> 479 (through the map change; the last difference is the Save and Exit click arriving one tick apart); pickup (first completed run) 178 -> 309; fight 123 -> 221.

Still apart:
- **fight**: the Warrior's first swing. The original stops lunging one tick before the blow tick, and its second swing starts one tick earlier than OpenSF's, so the blow of the second swing is one tick earlier (original frame 202, OpenSF 203). Not explained by the frame's x87 truncation (tested with long double: no change). Enemy 82's wall slide at frame 86 (y 4719 -> 4704 in OpenSF) is the walker (`sf_walk_move`, 0x454930), not touched here.
- **pickup**: enemy 99 slides along a wall at frame 266 (the original keeps going -x by 45 a tick, OpenSF steps in y): the walker again.

## Differential run, round 5b (2026-12-11): the world (areas, mines, death, rain) (confirmed against the original's draw trace and memory)

Method: every scenario of the first half of the story (`00000000`..`00000006`, `00010000`..`00010005`, `01000001`..`01000004`, `01020000`, `01020001`) as `tools/difftest/scenarios/area_<id>.in`: the seed save moved to that scenario's spawn 0 (`# seed SCENARIO SPAWN [MINES]` in the script; `compare.sh` builds it with `build/sfsetscen` into `$DIFFTEST_WORK/seeds/`, `SEED_DIR` is honoured by `run_original.sh` / `run_osf.sh`), the player stands still for 24 s while enemies, script traps, rain and scenery act. Two more scenarios: `mine.in` (five mines laid in 00000001, the goblins set them off) and `death.in` (stand in 00000005 until the player is killed, the fall, the respawn in town, Save and Exit; the saves are field for field identical). `titledraws.py` reads how many `rand()` calls the original's title loop made in this run (10 or 11, run to run) and `compare.sh` passes it as `--skip-draws`.

Found and fixed (each moved the first mismatching draw):
- **The wander's walk ends after WALK steps** (`0x45c4fd`: the walker is set up in mode 3 with the entry's WALK as the tick limit; `0x454310` returns 0 when its counter equals the limit, before any step). OpenSF walked until the goal was reached. Read from the original: four enemies stopped on the 121st tick after 120 steps (`wsteps`).
- **A blow that takes the last HP skips the reflect, the Counter Burst and the stagger roll** (`0x4440a5`: `cmp [HP], 0; jle 0x44469f`); the extra-spark roll of the tail is still drawn. OpenSF rolled the stagger.
- **The fall (`0x435b60`) runs in the player's tick after the killing blow**, not in the blow's: the death drop pick (`0x451de4`, `rand() % worn`) and the effect's facing come one frame later, and **the thrown item is not rolled again** (the drop keeps its state; OpenSF's `world_spawn_drop` ran the 47-slot roll, 47 draws that the original does not make; `world_spawn_drop_st` with the kept state). The gold, the held item and the voice are the fall's too (`game_player_fell`).
- **A player with no HP left is nobody's target within the same tick** (`0x459500` looks for a living one; the hurt routine subtracts per hit): the second enemy of the tick does not swing at all (no draw, not even the blow object's spark). `player_targetable` counts `hp_unapplied`.
- **Kills by an option object, an effect or the companion are settled by the enemy's own tick, the next one** (the objects pass ticks the enemies before the options and the effects, `0x4274f0`): the hit's draws (roll, damage, stagger, extra spark) are in frame f, the drop table, gold and corpse draws in f + 1 (`kill_pending`, `defer_kills`). The player's own blows come before the enemy pass and settle at once.
- **Landmine blast** (`0x42bd40`): each body takes, in this order, the hit roll (the record's rate 9999 against its evasion, `0x413e26`), the damage, the stagger and the extra-spark roll; the debris tail ticks from the frame after the blast (it is the mine's own record, made by the touch frame's effect pass), first debris draws 12 frames after the blast, not 11.
- **A ranged enemy's shot draws the body spark twice** (`0x45a78a` rolls `21000 + rand % 4` before the kind's switch; the switch draws again: kinds 0, 4, 5, 7 `21007 + rand % 3`, the others `21000 + rand % 4` at `0x45a831..0x45a8cc`). The trap's missile (`0x4331dc`) draws once.
- **The rain objects tick after the HUD bars**: SETTINGRAIN's streaks of the first EXECFUNCTION come in frame 1, after the bars' sparks (script, then the bar tick of `0x4039f0`, then the rain), not before (`game_rain_after`, `hud_bar_advance`).

Results (non-spark draws that agree index for index, best lag, OpenSF's whole run): 00000000 26/30, 00000001 788/898, 00000005 210/210 (death included), 00010000 478/541, 00010001 912/916, 00010003 419/472, 00010005 1366/1368, 01000001 495/561, 01000004 first 3224 draws (rain through frame 114), `mine` 752/825 (every blast and debris draw), `death` 675/675 with identical saves and the town after the respawn within 0.2 % of the original's pixels. The scripted traps of 00000003, 00010002 and 00010005 (`CREATEOPTIONANGLE`, 3 draws) agree index for index where they fire.

Still apart (not mine, noted):
- **Enemy AI choice** (`0x45cc2b`): 00000004 frame 111 (OpenSF picks an approach where the original's roll keeps the previous action), 00010002 frame 129, 00010004 frame 739, 01000003 frame 244/250 (a wander pick six ticks early), 01000004 frame 115, 00000003 frame 59/60 (the choice and the wander pick one tick apart). The `Enemy Hole` (char -1, 01000002, a trigger box of 441 x 588) is awake in the original and draws a choose in frame 1 (8 awake enemies, OpenSF 7), the 01000002 mismatch.
- **Walker** (`0x454930`): enemy 91 of 00000003 slides along a wall at frame 22 (the original steps +1 in x, OpenSF 22 in y); 00000004 enemy 39 does not leave an enemy standing close.
- **Labels**: the Goblin name label under the cursor can sit on another goblin of a crowd than in the original (picture only, 00000001).
- 00000006 (a town with a shop) draws shop-stock rolls (`0x465816`, 234 + 48 + 6 + 312 ... draws) at the entry that the towns' agent owns; the stream is two draws apart before the first tick.
- Not exercised: chests and breakables (the first chest of 00000001 is 7000 units from every spawn), the automap, darkness maps, a trap walked into.

### Round 5b re-measured (2026-12-14): the area scenarios agree over the original's whole run

- **The "+-1 spark glitch" was the trace copier, not the game** (confirmed). Each of the three areas that went one draw
  apart (01000004 frame 148, 00010003 frame 387, 00010001 frame 488) has one all-zero record in `draws.bin` at that
  point: the patched `rand()` claims a record slot before it writes it, and `tickrun.py` had copied a claimed but
  unwritten slot. Rebuilding the HP bar's spark slots from the original's own trace (draw values from the LCG index, the
  four sites of each bar) fits every frame from 1 to 425 only with one more draw where the zero record is, so the
  original drew it and OpenSF's count was right. `tickrun.py` now copies only written records; `trace.load` keeps a zero
  record of older runs as its neighbour's draw.
- **The bar's sparks (`0x4039f0`), confirmed against the trace:** 2 x `GetFramePerSecond()` slots a bar (60 with the
  sandbox's fixed 30), every slot every tick; a free slot draws the start roll (`(r & 0x7f) / 120`, so 1 in 16) and, on 1,
  the speed (`r & 7` + 5) and the offset (`r & 7`); a live slot with `n * n * speed / 200` below the bar's width minus 3
  draws its y roll (`r & 1`) and moves on, else it ends without a draw. The HP width is the target, current HP
  (`+0x1a4`) x 206 / max HP (`+0x1a0`) with 1 for a living player whose share rounds to 0, not the eased width on show:
  after the hit of 01000004 (310 -> 110 HP in frame 125) sparks end at x 70 at once.
- **The original keeps running about 3 s after `end`** (`run_original.sh` waits for a Save and Exit), 90..120 frames
  that OpenSF never ran, so every area's total counted draws OpenSF could not have. `OSF_END_EXTRA=4500` lets OpenSF run
  as long.
- Result, same original runs, every non-spark draw of the original's run at the same index: 00000006 18179/18179 (the
  shop's INITTRADE rolls of merge-world2), 01000004 12163/12163, 00010003 472/472, 00010001 916/916, 00000001 898/898,
  00010000 550/550, 01000001 561/561, 01020000 2055/2055, 00010002 1585/1585, 00010004 234/234, 00000000 30/30; and the
  rest of the round: 00000003 1468/1468, 00000004 1444/1444, 00000005 650/650, 00010005 1368/1368, 01000003 718/718,
  01020001 908/908 (the enemy-AI and walker partings listed above no longer show in these runs).
- 01000002 still parts at frame 6 (118/1480): enemy 47 of the Enemy Hole's room wanders +14 x a tick in the original and
  -14 in OpenSF from frame 1, after the same walker goal draws (`0x4545d5` / `0x4545eb`); its approach then starts a
  choose early. Walker goal code (`0x454930` family), not changed here.

## Differential run, round 5 (2026-12-11): classes and spells (confirmed against the original's draw trace)

`tools/difftest/mksave.c` writes a start save from the seed (class, level, sex, weapon id, spells, quick slots; `# mksave:` line in a scenario, built by `compare.sh`, `DIFFTEST_SEED` selects the seed dir). Saves are never committed.

- **A kill's spoils fall one tick after the killing hit** (`0x45bec0`, the death state's first tick): the hit (`0x459690`) gives the experience (`0x4134a0`), the death tick draws the drop table (`0x45a000` -> `0x417550`), then the gold (`0x45a030`), then the death spark (`rand() % 8`, effect 0x5212). OpenSF rolled the table and the gold inside the hit (`game_enemy_spoils` now runs on the corpse's first tick).
- **The ice effect draw happens on a killing blow too** (`0x459690`, attack word 3 = 1): a chilling spell that kills a staggerable enemy still draws `rand() & 3` for the ice piece.
- Result: `mage_cast1` (Magician level 20, spells 1..8 at the goblins): 168 -> all 445 non-spark draws agree. The Magician's other spells belong to another agent; Warrior, Hunter, class change, level-up and the female character are not yet compared.

## Differential run, round 5 (towns, shops, items; confirmed against the original's draw trace and memory)

Scenarios: `shop_buy.in` (walk to Malse, talk, Trade, quick-buy, hand-buy, drop a gold pile on the shop, CLOSE tab, Save and Exit; all 87 non-spark draws agree at event lag 1) and `shop_services.in` (adds Identify and Repair; 130 draws agree, then an NPC wander step differs by one tick at frame 544, not yet traced). Both need the seed save in the Remote Town: `build/sfsetscen IN.Ssv OUT.Ssv 0 0` and copy it to `$DIFFTEST_WORK/seed/0000.Ssv`. Shop stock generation (INITTRADE rows 0, 8, 22) matches draw for draw.

- Chasing an NPC, object or drop (walker mode 1, `0x454310`): every tick the box gap to the target is read. A gap of 150 or less ends the walk and only then the talk/use/pickup check runs (reach 159). Otherwise exactly one `rand()%100` is drawn (chance 0, `0x454412`) before the step. The first tick of a click chase walks even with RUN on; from the second tick the held-button rule gives run speed. Without `path_assist` OpenSF follows this.
- **A left click on an enemy out of reach is the same chase (`0x449240` kind 2, confirmed 2026-12-14, `war_axe`).** With a
  weapon that is not a bow (state not 0x13/0x14) and the box gap above the reach 159 (`+0x3f4`), the click sets up walker
  mode 1 toward the enemy object with range 150 (`+0x3f0`), jitter chance and interval 0: every tick the goal is the
  enemy's spot of that tick (the walker is not restarted), one `rand() % 100` (`0x454412`) is drawn while the gap is above
  150, and at 150 or less (or any other end of the walk) the arrival check `0x449240(target, 1)` starts the weapon's blow
  at the enemy (`0x4497f3`: next state = the weapon state, `+0x1264` = the enemy, `+0x1268` = its angle) whether it is in
  reach or not. OpenSF walked a fixed path to the enemy's spot at the click, drew nothing and swung only when the held
  button found the enemy in reach (9 ticks later in `war_axe`). OpenSF: `chase_enemy` in `sfplay.c`.
- Item icons: the anchor is the slot origin plus half the difference of the cell counts (cells of 32 px), plus the pattern's own offsets; it is not centred on the image size.
- Tooltips: the rest counter counts ticks the cursor did not move and is reset when the previous tick had no hovered item. A held item still gets a tooltip in the item window and shop (shop needs 2 ticks, others 3), none in storage lists. A blank row follows the title.
- The CLOSE tab above the bar is clickable (x 301..339, y 399..408, or the knob x 314..326, y 393..398): state 3, then it closes every window, except while an unpaid shop item is in the hand; then it falls (state 5).
- The trade window's Total Gold excludes a gold pile held in the hand; the purchase check still counts it.
- Harness: `TICKRUN_PDUMP` and `TICKRUN_NPC` (tickrun.py) dump player dwords and NPC fields per frame; `OPENSF_NPC_LOG` is the OpenSF side.
- Still differs or untested: Malse's talk-pose direction (original 1, OpenSF 0 at frame 136); the belt icon and held-icon anchors; right-click quick-buy of a helmet; the NPC wander step in `shop_services`; storage, selling, drugs, dye, drops, Syria. The card game is unreachable (no shipped script calls STARTCARDGAME).

## Network play behaviours (milestone 2, confirmed from the binary; wire layouts in re/exe-netmsg.md)

- Message log: line life 400 ticks; say log 4 lines fade 50, top-left log 29 lines fade 100; newest line first;
  `Log\YYYYMMDD.log` appended (`name:text` for chat, text alone for system lines).
- IP banner `HOST IP Address : %03d.%03d.%03d.%03d` (or `CLIENT`), 300 ticks, x = 635 - 6 len, y 4.
- Error pages (title tick): 1 connection error, 2 communication error, 3 network errors; 150 ticks.
- ESC window rows `%s[%-*s Lv.%3d] %s` at (0xac, 0x156 + 13 i).
- The 0x12 damage-array index is `[1] & 3`; script `ROUTINNET` in mode 2 only sends request kind 6.

## Differential run, round 5 (2026-12-11): walker hint cells, Warrior swing table, kill order, partner and run state (confirmed against the original's draw trace and memory)

Found and fixed (each moved the first mismatching draw):
- **The swept mover reads one cell more on every side** (`0x414990`, ground cells by `GetGroundRect`, plain C division): with a slide hint the cell range is widened by one cell each way and every blocking cell in it runs the whole step walk, so it sets the hint marks; a wall one cell off the box turns a clear corner into the pull back to the first step. Only the ground cells are widened; wall objects use their exact rectangle. (`nav.c`, `move_slide_impl`.)
- **The Warrior's chain blows use their own swing-rate table, 0.8 to 1.7** (states `0x4364e0` 0xb/0xc, `0x436c20` 0xe/0xf, `0x4372b0` 0x10/0x11; the generic swing states use 0.6 to 1.5): the first blow lands at frame 191 and the second at 202 as in the original (counter `+0x30c`, frame `+0x308 = ftol(counter * rate)`, blow flag `+0x1610`, lunge `+0x1614` all agree with `TICKRUN_PANIM`). `sf_pstat_step_permille` mode 3.
- **Draw order of a kill**: hit roll, weapon spark, absorb, damage; the hurt routine (stagger roll, extra spark); then the weapon wear roll (30%, `0x4370dc` / `0x436a42`, after the hurt returns); then, in the enemy's own first dying tick (`0x45bec0`), the drop table (`0x417550`), the gold (`0x45a030`) and the corpse effect (`& 8`, `0x45bfba`). OpenSF rolled wear before the hurt and the loot at the blow.
- **A dying enemy has no body**: the player's lunge passes through a fresh corpse. (Corrected 2026-12-15, drops10: the body goes at the end of the enemy's own first dying tick, not at the blow; see "drops round 10".)
- **Enemies are not blocked by the companion** (their body mask drops `0x40`): enemy 99 of the pickup scenario walked straight through where the companion stood.
- **The run state copies the position whatever the walker answers** (`0x435530`, the store at `0x435759` is reached from both branches; the walk state `0x4351f0` takes the step only on 1): the step that crosses the goal stands and the walk ends in the same tick.
- `tickrun.py`: `TICKRUN_PANIM` (the player's swing state per frame) and `TICKRUN_PARTBOX` (`partbox.log`: position and box of each companion object).

Results (draws that agree index for index, best event lag): fight 221 -> all 494; pickup 309 -> all 363; walk 152 -> 200; cast all 319 and inventory all 220 unchanged; warp 479 unchanged (the Save and Exit one-tick timing).

Still apart: the walk scenario at frame 152, where wander enemy 76 follows a wall down and the original ends its walk (state `+0x1f4` 8 to 7, no draw) at (95120, 6411) while OpenSF steps on.

## Differential run, round 5 (2026-12-11): the picture (draw order, HUD, windows, icons)

Method: tools/difftest compares each shot of the original (Wine, private Xvfb) with OpenSF's frame at the matching tick, now taking the closest of the frame, the one before and the one after (the original's capture lands on the event tick or a neighbour). Replay (`--replay`) draws at the end of the tick (no sub-tick interpolation). Scenarios: walk, fight, warp, cast, inventory, pickup, idle, windows, talk. Options all off, 640x480, click range 3 as in the seed SFlare.Cfg.

Draw order (larger layer is drawn later, over): windows are layer 4, the HUD bar is layer 5, so the bar draws over every window, and the CLOSE tab (layer 4) slides out from under the bar. The ESC window counts as an open window for the tab. Map, help and mission full-screen windows are drawn before the bar; the spell strip slides to x=344 while the automap is open.

Elements fixed:
- Item icons (inventory, equipment, belt): origin is the item's cell box (w*32, h*32, centred inside an equipment slot) plus the pattern's own trim offset rect[0], rect[1]; the belt box is at y-1.
- HP/MP bars: flags 0x25 (no colour key plus clip), rows start at rect[1] (426 and 453), clip bottom inclusive (oy+25, oy+52). EXP bar stays keyed (0x24). Partner gauge bottom row inclusive.
- Pick box: alpha 300 when the pick list is non-empty (any non-floor actor, including the player and companion), else 100. Shown in the free half of the view (view mode 1: x<320, 0x10: x>=320, 0x11: none), y<408; the ESC window and the map do not hide it.
- Status window: class and hero names with shadow colour 0xFFE0E0E0; the eight element rows are patterns 0x24+clamp(level+10,0,20) with no numbers; the alignment dot is pattern 0x39, alpha pulse of period 50 ticks.
- Item tooltip: a blank row under the title (the engine appends a newline to both columns).
- ESC menu: toggle cells are the engine's strings centred in six characters ("  ON  ", " OFF  ", " FULL ", "WINDOW"); the volume knob (pattern 0x44) is drawn additively.

Results (world / HUD difference, before -> after): inventory 2.8/12 -> 0.1/0.0; HUD bars 7.4 -> 0.2; idle 0.0 world on every shot, HUD 0-0.6 (sparks equal when frames align); walk w01-w07 8-10 -> 0.0-0.1; cast 0.0; warp 0.0-0.1; pickup HUD 4.5 -> 0.1; windows: none 0.2, status 0.3, item 1.6 -> 0.3, magic 0.0, special 0.1, map 1.5 -> 0.1, help 1.0 -> 0.3, ESC 0.5 (the rest is OpenSF's own "OpenSF Options" button, an addition).

Still differing, not picture: the second click-walk (original ends at a different spot, walker speed), fight f04+ and the talk scenario after the NPC walk (player/NPC positions diverge, so every pixel shifts; balloon position and text match). Title, load/save, shop, storage and level-up were not captured (the replay starts in the world).

## Differential run, round 5 (2026-12-11): enemy AI per kind (confirmed against the original's draw trace, positions and AI fields)

Enemy kinds by AI list (Control.aid name, 1794 enemies over 36 scenarios): goblin normal attack (1034, melee, char 1), bat HIT and AWAY (197, char 0), goblin ranged (168, archer, char 2, missile kind 1), golem (100, char 4), goblin HIT and AWAY (92), goblin shaman (75, char 5, spells 3/4/5), bat ranged magic (59), gargoyle normal (29, char 3), enemy hole (24, bodiless, char -1), gargoyle MAGIC (10), goblin GUARD (6).

Method: `tools/difftest/enemy.sh SCENARIO.in` builds a sandbox `Scenario.Mct` for scenario 1 with chosen enemy records transplanted from any scenario (`mkfix.py`, spec `AINAME:char:index:dx:dy[:capatk]`, attack power capped so the level 5 player survives), runs both sides and `enc.py RES` prints the first frame where each enemy's position or AI fields (`+0x1fc` current action, `+0x204` event, `+0x208` timer) differ. Scenarios `en_melee`, `en_bat`, `en_ranged`, `en_caster`, `en_heavy`, `en_hole`: the player stands still and shoots at fixed times.

Found and fixed:
- **Idle gate** (`0x458f70`): the AI thinks only while a living player is within 5000 and the enemy is shown; otherwise the enemy takes the idle default (mode 7, current action 0, event 0, busy cleared) and the state functions (`0x459290`) do NOT run, so a blow or flinch in progress is dropped. OpenSF now tests the gate before the hurt and attack states.
- **Missile blow** (`0x45a2f0`): two draws per throw (`0x45a78a` `&3`, then the per-kind case: kinds 0, 4, 5, 7 `%3` + 21007, others `&3` + 21000), and the code jumps past event 17, so a throw never sets the AI event.
- **Event 17 on melee** is set only when the hit roll passed (`0x45ab10`); a miss leaves the event at -1. Same for the companion path.
- **Player stagger push** (`0x435870`): `r = (time - t) * 120 / time` in integers, the point from `0x4140a0(pos, angle, r)` (truncated cos/sin), the angle fixed at the start of the stagger as the angle from the attacker's point to the player (`+0x1580`), then the swept mover.
- Move speed of an enemy = `param[speed] * move_speed / 1000` (integer, `0x45c859`): already right.

Results (draws that agree index for index; positions and AI fields of every enemy): melee + HIT and AWAY + GUARD all 1129 draws, four enemies identical for 589 frames; bats all 2334 draws, four enemies identical; archers 55 draws; casters 238 draws; golems/gargoyles 301 draws.

Still apart:
- **archers**: tick 34, an arrow that hits the player in OpenSF is stopped in the original (three draws at `0x4331dc`, `0x431c70`): missile versus wall/body, `0x45e1e0` not read yet.
- **casters**: enemies walking near the companion deviate (companion position, companion area).
- **golems/gargoyles**: from frame 61 the approach steps differ by 1 to 2 units (orig (90210,5458), OpenSF (90211,5460)) with the AI states identical: walker step rounding at move speeds of 2300 to 2500 permille (speed 11), walker area.
- **holes**: not measured; the probe found no enemy objects with the hole's vtable (`ai.log` missing).
- Reported by the classes agent, not reproduced here: two walker wander-goal draws (`0x4545d5`) at frame 141 in the original against tick 150 in OpenSF with a mksave Hunter/Warrior L15; the draws agree to frame 137.
- Enemy hurt/death/drops from the player's blows are not covered: the Warrior's first swing is off by one tick (round 4).

## Differential run, round 5 (2026-12-11): bosses, the fall and the companion (confirmed against the original's draw trace and memory)

Method (tools/difftest, scratch tools outside the repo): start saves are made by loading the harness seed with `sf_ssv_load`, setting `scenario_id`, `spawn_id` and `stats[74..77]` (companion kind, level, exp, respawn countdown) and writing it with `sf_ssv_save`; the harness runs on a seed swapped into `$DIFFTEST_WORK/seed/0000.Ssv`. A boss map cannot be reached from the town in a few seconds, so the sandbox copy's `Scenario.Mct` (never the real folder) was patched: the spawn moved next to the bosses (the 8-byte `x, y` pair of the spawn entry), and for the fight scenario the bosses' melee power and HP words in their 320-byte tails (found by the `-800 -800 799 799` roam words). The scenarios say so in their header. New harness logs: `partner.log` (`tick x,y,state,hp,speed,frame,counter,hit,attack` of the companion object, vtable `0x476e38`; OpenSF writes `x,y,state,hp,attack,hit`), `ehp.log` (+ `ehp.log.def`: every enemy's HP `+0xd4`, defense `+0xe8`, magic defense `+0xf0`, element `+0xd8`), and `compare.sh` now runs OpenSF with both 10 and 11 title-loop draws: **the original's title loop draws 10 or 11 times, run to run** (its first tick starts at 256 or 257 draws), so the shifted run scored 0 draws until the right one was tried.

Found and fixed:
- **The fall runs on the tick after the blow** (`0x435b60` at counter 0, the player's state 5). The hurt routine (`0x443cb0`) only sets state 5 and `+0x308 = 0`; the next tick's player step (before the enemies) throws one worn item (`0x451d60`: one draw among the worn items, no state roll: the thrown item keeps its instance, OpenSF rolled four state draws for it), plays clip 0xe/0xd, halves the gold, puts the held item away, and draws the facing of the 21010 effect (`rand() & 7`, 0x5212 is 21010). OpenSF did all this in the tick of the blow, and the effect draw after the enemies (`game_death_begin`, `game.death_begun`). The fall's frame counter and the 120-tick wait start from that tick too; the warp that revives him now fires one tick earlier (`DEATH_WAIT - 2`), which is where the original's save key draw lands (first draw of the tick, before the enemies and the bar sparks).
- **A lethal blow draws no stagger roll**: `0x443cb0` jumps from `HP < 1` straight to its tail (the attack's effects and the word-0x48 extra spark), over the proc roll and the stagger roll. OpenSF rolled the stagger too, so the extra spark's roll took the next value.
- **Enemies wake on the companion**: `0x458f70` calls `0x459500` with the range `0..5000` and the living flag; a living player inside the range wins, else the nearest companion that is out, alive and not INACTIVE inside it. OpenSF took the nearest player at any distance and measured the 5000 on it, so an enemy 5300 from the player but 4900 from the active companion stayed asleep until the player came near (the original woke it, 25 ticks earlier in `partner_fight`).
- **The companion's attack frame** (`0x45fff0`): the first tick of state 1 sets frame 0 and counter 0; every later tick the frame is `ftol(counter * table[speed / 32])`, with the counter before this tick's increment (the second tick still draws frame 0), `speed` the companion's attack speed (`+0xe4`, table row 0; 128 for the dogs) divided by 32 cut toward zero, and the table of doubles 0.2, 0.3 .. 1.1 (ten entries). OpenSF added `speed / 128` a tick (0.78, a blow 5 ticks early). Read from the original: frames 0 0 0 1 1 2 3 3 4 4 5 6 6 7 7 8 9 for 128.
- **The companion's hurt routine rolls the word-0x48 extra spark** (`0x45f9f0` tail, `0x45fe8d / 0x45feb2 / 0x45fedf`): after the stagger roll and before the knock-out state, `rand() % 100 < 20`, then the chart `% 8`, then the id `21011 + % 2`, for an enemy's melee blow and for a missile whose record has word 0x48 (the docs listed it as not done).
- **The companion's blow rolls its spark before the damage**: hit roll (`0x413e26`), the blow's spark `rand() & 3` (`0x4602a0`), then the damage (`0x412a40`: the element multiplier, then `rand() % 3 + 9`), then the enemy's stagger. OpenSF had the spark last, so the damage rolls took the wrong values.
- **A load revives the companion**: the save's `stats[77]` (respawn countdown) is ignored at load (the player's reset `0x440c20` writes 0 to it); a game saved with a knocked-out companion starts with it alive (original: HP 580 at tick 15 with `stats[77] = 200`).

Results (draws that agree index for index): `boss_dusty_death` (eight Garam Goblins kill the level-20 player, the fall, the revive in town, the map-change save) 62 -> **all 448**; `boss_dusty` (patched weak bosses, the player's swings) 567 (first mismatch is the Warrior's first blow, three ticks late: the swing agent's area); `partner_fight` (SPACE, auto-engage, TAB + right click dash, TAB + left click leap and leap strike) 96 -> 366, the companion's positions equal for all 512 ticks (shifted one tick, the harness lag), HP equal; `partner_orders` (companion kind 0 at level 3, stat 77 = 200) 142.

Still apart:
- **The companion's damage in `partner_orders`**: at frame 129 the original's first blow takes an enemy from 40 to 4 (36), OpenSF to 8 (32), with the same draws at the same indices (hit, spark, then the multiplier and roll): attack 60, defense 10, element 0 on both sides. 36 needs a roll of 11 with multiplier 7 (the rolls at the next two indices), so the original's damage draws may sit two behind; not explained (the `0x412a40` case for attacker kind 2 on target kind 1 was read: multiplier first, then the roll, `defense = [target + 0xc]`). The same strike matched in `partner_fight`'s two blows after the spark fix.
- **The leap is drawn on the ground in OpenSF**: in the original's state 7 (leap) the dog is drawn lifted and translucent (`partner_fight` shot p06); OpenSF draws it standing at the landing spot. The shots p07/p08 of `partner_fight` also differ by a whole screen scroll (the player's and companion's positions agree), cause not found.
- A corpse in OpenSF stays on the ground where the original has already faded it (`partner_fight` p06).
- The Warrior's swing timing and the walker's wall slide (other agents' areas) end `boss_dusty` and `partner_orders` early; the HUD's partner bar text differs from the original in 7 % of the HUD pixels in every scenario (not looked at).
- Not run: the other bosses (Frost, Purgatory, Earth, the Gargoyles, the Tower), the epilogue and the ending, food, companion creation and the status sheet pictures; the seven other boss maps need the same patched-spawn method.

## Differential run, round 9 (2026-12-14): the bosses (confirmed against the original's draw trace and memory)

Method: `tools/difftest/mctpatch.py` (driven by a scenario's `# spawnat: SCENARIO X Y` and `# bosspatch: ATK HP` lines, see
the harness README) moves spawn 0 of the sandbox copy's `Scenario.Mct` next to the rank-100 enemies and, for a fight, sets
their melee and spell powers and HP; the pristine file is kept as `.orig` and put back before any other scenario. The
boss maps (the rank-100 enemies, word 8 = 100): Dusty Ruins `00010004` (eight Garam Goblins), Cold Ruins `01020002`
(two Golems, five Goblins), Purgatory of Judgments `01030002` (three Goblin Shamans, four Bats), Remains of
Reincarnation `01040002` (two Golems, two Goblins, three Shamans), Immortal Remains `01050002` (four Gargoyles, three
Gargoyle mages), Tower of Ordeal `99000006` (one Gargoyle mage, HP 6000, among 80 rank-1 enemies). Scenarios
`boss_frost`, `boss_purgatory`, `boss_earth`, `boss_gargoyles`, `boss_tower`: a mksave Warrior 25 waits six seconds
(the bosses come, strike and cast), then cuts them down (powers 3, HP 40: deaths, drops, gold) and saves.

Found and fixed:
- **The player's stagger push stops at bodies** (`0x435870` calls the swept mover at `0x435994` with "walls only" 0 and
  kind mask -1): an enemy standing behind the player stops the push. OpenSF moved through bodies (walls only): in
  `boss_dusty_death` the player slid 520 units through a Garam Goblin where the original stops after 146.
- **A drop table makes each item before its next roll** (`0x417550`): the picked item is created, and its attribute,
  element and value rolls drawn (`0x467310` / `0x466570` / `0x465730`), right after the roll that picked it; OpenSF
  rolled the whole table first and made the items afterwards, so a table that drops two items drew the second pick
  before the first item's attributes (`boss_frost`, frame 230). OpenSF: the loot context's hook spawns the drop.
- **GETNEARPLAYERPOS measures box to box** (`0x430b30` -> `0x4143c0`, the player's box at `+0x2e0`/`+0x2e8` against the
  character's position and box): OpenSF took the point-to-box distance of `CALCMYPLAYERDIST`, so the trap turrets
  (`[EXECFUNCTION]` blocks with `GETNEARPLAYERPOS 1005100n 0 2000`) fired three ticks late (`boss_frost`, frame 305).

Results (non-spark draws that agree index for index, OpenSF before -> after on the same original run): `boss_dusty_death`
64 -> **all 470**; `boss_dusty` 183 -> 183 (the counts per frame agree to frame 228; the index drifts by one HUD spark,
then the Warrior's blow lands a tick early at 229: the swing's area); `boss_frost` 99 -> 950 (to frame 342);
`boss_gargoyles` 315 -> 721 (to frame 227: the Warrior's blow a tick early); `boss_earth` 1090 -> 1090 (to frame 224);
`boss_purgatory` 255 -> 255 (index drift of one spark at frame 100; the counts per frame agree to frame 229);
`boss_tower` 192 -> 192 (frame 34). Boss AI choices, walker goals, the Shamans' and Gargoyle mages' spells (Plasma
`0x42b540`, missiles), the kills, the drop tables and gold agree as far as each run goes.

Still apart:
- ~~A script trap shot hurts the player in OpenSF where the original's does not~~: **fixed in traps10**. The original's shots do hit; OpenSF flew them at op 6 (the draw height, 350) instead of op 4 (the speed, 80) and ticked them in the command's own tick. `boss_frost` now agrees on all 1970 draws; `boss_tower` goes to frame 43 (an enemy's walker-goal pair a tick early: the walker's area).

- **A script trap shot hurts the player in OpenSF where the original's does not** (`boss_tower` frame 34: turret
  `10051002`, 262 units away, its kind-0 shot at speed 350 overlaps the player's box on its first step; `boss_frost`
  frame 342: turret `10051001`, 1840 units away). Settled in field round 10 (see "Script trap shots" above): the speed is
  operand 4 (a script variable: 100 for turret 51004 of 00010003), not 6, so the original's arrow is 3.5 times slower and lands later.
- Small enemy position drifts (1..8 units, a Golem's y in `boss_earth` from tick 223, a Shaman and a Bat in
  `boss_purgatory` from tick 225) and the AI's next choice a tick early after them: the enemy walker's area.
- The Warrior's first blow a tick early (`boss_dusty`, `boss_gargoyles`): the swing timing (combat).
- In `boss_purgatory` the companion's follow roll differs at tick 240 (one extra walker-goal draw).

## Differential run, round 6 (2026-12-11): Warrior, Hunter, level-up (confirmed against the original's draw trace)

Scenarios (`tools/difftest/scenarios`): `fight_w5` (a mksave male Warrior 5 reproduces `fight.in`: the save pipeline is sound), `hunter_fire1`, `hunter_hold`, `hunter_fan1` (bowgun 11000400, pattern 1), `hunter_fan3` (11000500, pattern 3) all agree on every non-spark draw; `hunter_road` / `hunter_levelup` (the road `00000001`, `mksave ... scenario=1:0`, `exp=near`) agree through the first kill and its spoils. `stats_*` (Warrior 30/50, female Hunter 25, female Magician 20, class changes Warrior->Hunter, Hunter->Warrior (f), Magician->Warrior) compare the derived stat block at load: `tools/difftest/pstatcmp.py` (original `+0x170` block against `OPENSF_PSTAT_LOG`): 0 of 82 differ in all of them. `hunter_levelup` (level 14, one exp point short, a bolt kills): the original's saved character equals OpenSF's field by field (level 15, HP 540, MP 420, every stat).

- **The earlier "enemy-walker draws at frame 141 vs tick 150"** with mksave saves did not reproduce: with the report's frame/tick alignment (original frame N = OpenSF tick N + 1) the draws of `fight_w5` agree to frame 218 and the first mismatch is the walker wall-slide of the round-5 notes. (The original itself starts differently run to run in about one run in five: a mismatch at frame 2 is the load, not OpenSF.)
- **Hold-fire (`0x4488c0`) is evaluated only while the state is free** (`0x441c00` returns at `+0x2dc != 0`): a request kept from an earlier tick must not outlive the held button. OpenSF kept `hold_req` and looses a second bolt 15 ticks after a plain click.
- **The bowgun state (`0x437fe0`, states 0x13/0x14) and the Hunter's volley (`0x438a90`) have their own pace tables**, not the swing table: bolt `0.3 0.4 0.5 0.6 0.8 1.0 1.2 1.4 1.7 2.0`, volley `0.6 0.9 1.2 1.3 1.5 1.7 1.9 2.2 2.7 3.0` (index = attack-speed step, 9 under Increased-Power). A held bowgun at step 8 looses a bolt every 12 ticks. `sf_pstat_step_permille` modes 5 (bolt) and 4 (volley); mode 3 is the Warrior chain table.
- **A state's last frame frees the click chain in that tick** (`+0x2dc = 0` is written by the state function itself), so a click or the held button starts the next state on the following tick without an idle tick between. OpenSF idled one tick (`patk_done` only cleared after the chain ran): `PL_BUSY()`.
- **A bolt made by the player's state is first ticked on the next tick** (it is appended during the object pass); OpenSF struck with it in the tick it was made (`born_in_pass`). A close target is therefore hit, and the kill's spoils fall, one tick later.
- **A shot spends one durability point at the shot (`0x437fe0`, after its bolts; no roll), and a bolt that lands rolls no weapon wear** (`0x459690` never touches the weapon). OpenSF rolled `rand() % 100 < 30` per hit (an extra draw before the stagger roll) and never took the shot's point.
- Not resolved: Warrior melee against walking goblins (blocked by the enemy walker/AI rows: from tick 236 of the road scenarios an enemy's event-15 timer expires at 130 in the original, at 150 in OpenSF; `warrior_road.in` shows the divergences from the walker, not the Warrior). Female sprites/sounds, skill levels and MP costs of Warrior/Hunter not covered. A Novice level 4 -> 5 kill did not level up in either (the test save's exp threshold).

## Magician spells 9..15 and 16..21, differential run (2026-12-11; confirmed against the original's draw trace and memory)

- **The player's stagger push** (`0x435870`): the distance is the integer `((time - t) * 120) / time`; the offset comes from `0x4140a0` with the angle `atan2(player - attacker)` taken on the integer positions (both offsets cut toward zero), and the move goes through the swept mover `0x414990`. Positions after a hit now equal the original's to the unit.
- **An INACTIVE companion is no body** for enemy walkers (nor for the player): `game_bodies` skips the wolf while it is passive. An enemy that walked through the wolf's place in the original used to turn back in OpenSF.
- **Flame Strike / Elemental Strike balls are homing-mode option objects** (creation flag +0x08 = 1) even with no target: they step incrementally from their own position from age 0, so the first strike lands one tick earlier than a straight flight.
- **The extra spark (20 %: `rand() % 100 < 20`, `% 8`, `% 2`) of the hurt routine `0x459690`** is gated by the attack's word 0x48, which only Earth Spears (`0x43e000`) and Sonic Blade (`0x43e5e0`) set among the spells; it is rolled before the death check, so a killing blow rolls too.
- **Cursor world point**: the scroll words at `0x48cdf4 - 0x48cdfc` and `0x48cdf8 - 0x48ce00` equal `sf_cam_orig_aim`'s scroll exactly. `TICKRUN_PTGT=FILE` (`PTGT=1` for `run_original.sh`) logs the player's target, state, angle, scroll words, facing and counter per tick (it slows the probe and loses draws, so it is opt-in).
- **Harness limits found**: the Title's smoke draws (`0x4218c2`) vary 10..11 between runs of the original, so the OpenSF side needs `OSF_TITLE_DRAWS` to match the run (the first orig draw index shows it); the HUD spark count per frame jitters by a few draws between runs, which shifts later draw indices (compare per frame with `sites.py A B` when the index drifts).
- Results (non-spark draws that agree from the first): `mage_cast2` (Fire Ball, Energy Shield, Earth Spears, Flame Strike, Dread Deathscythe, Lightning Storm, Medusa, Sonic Blade at spell level 5) 23 -> 440 of ~450; the rest is a 2-tick offset of an enemy walker goal at frame 471 (cause not found). `mage_cast3` (Mud Javelin, Identify, Magic Shield, Counter Burst, Explosion, Elemental Strike, Transport) 292 draws up to frame 296: there an enemy that slides along a wall (goal behind the wall, `sf_walk_move`'s wall-follow) stops at the original's x = 87529, y = 4474 while OpenSF's keeps sliding east; this is the walker's wall-follow (enemy AI), not a spell.

- Round 6 (items 2): the people (NPC objects) tick before the companion's walker in the original, so their wander-goal draws (x then y) come before the companion's follow draw; OpenSF runs `game_npcs_early` ahead of `partner_tick`. With this `shop_services` agrees on all 214 non-spark draws (Identify and Repair draws included) and `shop_buy` on 86/86.
- The player's RUN state (0x435530) copies the walker's out position even when the walker returns 0, so the crossing step is kept; only the WALK state reverts it.
- The talk box click handler runs after the world tick (end of the frame tick), so Malse's talk-end timing lands one tick later than a click handled at event time.
- C_SETANGLETO acts only when the NPC's t9 word is 1 (Malse has it, hence direction 1 in the original).
- STORAGE with operand 0 opens only the warehouse window; the item window is the player's to open with I. Dropping a held item on the ground keeps the instance as is and rolls nothing (no rand draws).
- Belt icons: the top row's icons sit 1 px above the click box (hit-tests unchanged). WITHDRAWN (round 7, 2026-12-14): rerun of `equip`, `sell`, `dye`, `shop_full`: every shot has OpenSF's top row 1 px above the original's with it; both rows use the same box offset (0x407400: y 413 and 445).
- Scenarios added: `equip.in` (weapon slot swap, saves same), `warehouse.in` (put, take, transfer box; saves same; world picture differs after the walker's wall-corner step near (91760,879), where the original continues straight and OpenSF follows the wall).
- Still differs or untested: the companion's following-start tick (warehouse: original later), the tooltip box bottom border (1 px), cursor shape, bar sparks; right-click quick-buy of a helmet with a full pack, selling, drugs (HP/MP are not saved), dye window, tabbed storage, kill drops (rarity/attribute/gold), wear, Syria. The card game is unreachable (no shipped script calls STARTCARDGAME).
- Round 7 (items 3, 2026-12-14; confirmed against the original's pictures, draw trace and saves):
  - Quick-buy (right click on a shelf item) with a full pack buys nothing and draws nothing, in both; after a sale frees cells the helmet still does not fit and nothing happens (`shop_full.in`, built with mksave `gold=10000 fillbag=10000000`). Selling a worn weapon, the shield and boots off the body, a pill, and a right click on a bag potion during the trade agree (`sell.in`); both saves are byte-identical.
  - The item tooltip (`0x409160`) has ONE blank row under the title: `"[name]\n"`, then the `"\n"` that `0x409160` appends to both texts before the base lines (`0x409a60`). OpenSF had added a second one (round 5).
  - The text box frame (four 500 white line packets from `(x - 1, y - 1)` to `(x + w - 1, y + h - 1)`, the callers of `0x456550` in `0x409160` and the STATUS sheet) lies UNDER the 600 black shade: the right and bottom lines are on the box's last column and row and show at 40 %; the left and top ones outside it at full 500.
  - The item and STATUS tooltips are drawn over the game's arrow (the shade covers its tip). The talk balloon is not (the arrow shows over it).
  - Talk menus: the script's `0x8140` (fullwidth space) and `0x8145` (bullet) are double-byte characters of two 6 px cells; the original draws the font's 12 x 12 glyphs (a 2 x 2 dot 4 px into the second cell). OpenSF kept one cell and a '-' (fixed with the engine's font; "Latin-1 Accents" keeps the ASCII stand-in, now two cells wide).
  - The dye window (`dye.in`: Cold Svalt Town, SAVE102 = 1, Coloch; weapon dye 5, shield 10, body armor 15, preview turned, OK) agrees: draws, pictures, the save's tag words (byte-identical save). With it open the pick box is drawn over it (OpenSF hid it), and the CLOSE tab (`0x4088b0`) covers the quick-spell strip (`0x404ee0`, at x 224 with this window): OpenSF drew the strip over the tab.
  - Belt icons: both rows on the 0x407400 boxes (the round-6 top-row lift withdrawn, see above).
  - Kill drops (`kill_drop.in`, enemy fixtures with drop tables 21 and 4 via `mkfix.py`'s new 7th field): one blow kills three Goblins (frame 51): 388 draws of the drop tables (`0x417550`), the rarity and attribute rolls (`0x465816`, `0x46667c`, ...) and gold (`0x45a030`) agree index for index, and the fourth kill's 12 draws (frame 62). The ground pictures do not compare: the player's approach on the right click goes (90, -40) in the original against (42, -86) in OpenSF from tick 47, and an enemy walker draw differs at frame 56 (not items).
  - Tabbed storage (STORAGE n != 0, flag 0x48ce4c) is unreachable: every shipped script calls `STORAGE 0`. Not tested.

## Differential run, round 7 (2026-12-14): the "walker" divergences were staggers

The walker (`0x454930`) and its goal step (`0x454310`) were re-read against OpenSF's `sf_walk_move` / `sf_walker_goal`
(straight step, clamp, probe tables, entry rules, wall-follow way-out table, turn-about, corner table, pass test; the
jitter roll's condition and `0x414290`): no difference found. The divergences that looked like the walker were its
inputs:
- `en_heavy`'s "-10 against -7" approach step against the wall at y 4588 is an approach toward the player, whose
  position already differed: the player had been pushed on another angle by a double hit (above, "Every hit cuts a
  running stagger short"). With the fixture the stagger fix moves the first difference of `fight`/`mage_cast3` from
  frame 72 to 189/275.
- `partner_orders`' late walker draws: the companion was pushed 12 units a tick instead of the original's 120, 112, ...
  (the companion's push above), so the enemies' approach target differed.
- `warehouse`'s wall corner at (91760,879) and `en_heavy` agree in full on master already (142/142, 2095/2095).

Scores (non-spark draws that agree from the first, OpenSF before (master 24fb361) and after against the same original
run, best of lags 0/1). The road scenarios ran with `en_heavy`'s fixture (golems and gargoyles) left in the sandbox's
Mct by `enemy.sh` (both sides read it, so the comparison holds; `enemy.sh` does not restore the pristine Mct): `fight`
301 -> 750, `mage_cast3` 301 -> 1863, `partner_orders` 186 -> 1037, `warrior_road` 1130 -> 1130, `en_heavy` 2095 -> 2095
(all). With the shipped enemies: `fight` 499 (all) and `pickup` 365 (all), `warehouse` 142 (all), `mage_cast3` 370,
`partner_orders` 245, `warrior_road` 663, the same before and after (their first differences are a cast's timing, the
companion's tick and the Warrior's swing, not staggers).

Still apart (not the walker; fixture runs): `fight` frame 189 (the player's click acts one tick earlier than in the original, event
lag), `mage_cast3` frame 570, `partner_orders` frame 302 (the companion's attack against enemies: event 17 and two
draws), `warrior_road` frame 216 (the Warrior's next swing starts 8 ticks earlier in OpenSF).

## Differential run, walker round 10 (2026-12-14): the "wall slide" divergences were not the walker

The four scenarios left on the walker (`0x454930`, `0x454310`) were traced step by step against the original's positions
and draw values. The walker itself did not differ in any of them; it was not changed.

- **area_01000002: the enemies' tick order** (`0x429ce0`, the objects pass). The original ticks the enemies by object
  number, 14000000 + the Scenario.Mct record's **id**. OpenSF used the file order. Map 01000002 lists its two nests'
  groups first (ids 30000..30005, 30100..30105), then ids 0..35. So the original ticks ids 0..35 first.
  - Seen in frame 1: eight enemies think. Seven wander and each draws its goal x and y (`0x4545d5`, `0x4545eb`); the
    nest only picks (`0x45cc2b`). The callers agree draw for draw, but the values go to different enemies.
  - The original's enemy 47 (id 32, at 86719,24163) walks straight to (86848,24131). That is roam rect -800 + 929 and
    -800 + 768, the second pair of the frame (rand 31329, 2368). OpenSF gave it the last pair (25996, 16687) because
    it ticked it last.
  - The step itself is the walker's: speed 15, `ftol` of `dx / ftol(hypot) * 15`, clamped to the goal on the last step.
    It matches every logged position.
  - Fix: sfplay.c sorts the enemy pass by record id. Bats with no record keep their slot order behind the others.
    01000002 goes from 118 to 1480/1480.
- **pickup, boss_earth, boss_purgatory: event timing, not the walker.**
  - pickup: the enemy at y 5309 is no wall slide. Its approach aims at the player (`dy` truncates to 0), and the
    player starts walking to the item 1..2 ticks later in the original. baseline-1214's run has no `orig/input.log`,
    so OpenSF fired the click at its `tick+N`.
  - Fresh original runs of the three in this round's sandbox (with `input.log`): pickup 361/361, boss_earth
    3171/3171, boss_purgatory 1426/1426. Master e501d0f scores the same on them, so the new run alone closes them.
- **Not looked at further, since nothing called for it:**
  - the class-0 bodies of mask 2 in `0x4145b0`;
  - whether the NPCs (12000000+) also tick by id rather than file order (OpenSF ticks them by slot).

## Differential run, order round 10 (2026-12-14): the objects pass beyond the enemies, and the class-0 bodies

- **The list** (`0x429ce0`). It walks the map's object list (head at `+8`; a node is `[0]` class, `[2]` object,
  `[3]` next). `0x4298c0(type, number)` inserts a node before the first with a larger number, so equal numbers keep
  their creation order, then rebuilds the index array that `0x4299e0` binary-searches. `0x429600` maps the type to
  class and constructor:
  - 0 → class 0, the Mct scenery `0x45dca0` (vtable `0x476de8`; its tick `0x45ddd0` only draws, no `rand()`);
  - 10000000 → class 1, the NPCs `0x45d020`;
  - 20000000 → class 2, the enemies `0x458de0`;
  - 30000000 → class 3, the ground items `0x458890` (tick `0x458930`, no `rand()`);
  - 40000000 → class 5, the companion `0x45f410`;
  - 50000000 → class 4, the options `0x45e120`.
- **The numbers** come from the Mct loader `0x427b50` (calls at `0x428209`, `0x42869f`, `0x428bed`, `0x4292e7`):
  scenery 10000000 + id, NPCs 12000000 + id, enemies 14000000 + id, Mct items 18000000 + id (skipped when `0x482db0`
  is 2; the shipped maps place none). The companion is 16000000 + player (`0x450211`). The options (`0x429dd0`) and the
  dropped items (`0x427970` with -1) share one counter at map `+0x14`, which map init sets to 40000000.
- **NPCs before enemies.** sfplay.c now runs `game_npcs_early` before the enemy pass, not after it. NPC ids are in file
  order in every shipped map (`tools/difftest/mctorder.py GAMEDIR` lists, per class, the maps where they are not), so
  slot order is id order and no sort is needed. No map has both wandering NPCs (00000000, 01000000) and enemies, so no
  scenario shows the change: every score is the same.
- **Options by creation order.** `game_tick_objects` now visits the option objects and missiles by creation serial
  instead of slot. A reused slot no longer moves a new object ahead of an older one. A debug sweep saw slot order ≠
  serial order hundreds of times (hunter volleys, enemy arrows, bosses, mines, spells), yet no score moved.
- **Unsorted ids in the shipped data.** Scenery ids are unsorted in nearly every map, which is harmless because the
  scenery draws no `rand()`. Enemy ids are unsorted in 00000001, 00010003, 00010005, 01000002, 01020001, 01030000/1,
  01050000/1 and 99000006 (handled by walker10).
- **Class 0 in `0x4145b0` is the solid Mct scenery.** These are the scenery objects whose display object has
  `SetStatus(EXST != 0)` and `SetJudgement(+0x20)`, the Mct rect (`0x45e080`). They live in the character block (map
  `+0x48`, `0x429a40`), and `SetJudgementObject` (RKC_RPGSCRN `0x10005cb0`) overlaps them edges inclusive. OpenSF
  already had them as `nav->dyn` (`sf_nav_block_rect`); the old note "class 0 not modelled" was wrong.
  - Every only_walls 0 caller passes kind bit 2: Plasma, Earth Spears and Lightning Storm (`0x42b604`, `0x42e34b`,
    `0x42e8a6`), `0x4200f0`, the portal probe (`0x43a57d`, `0x43a5b4`), `0x43ffa7`, `0x44203f`, `0x448c4b` and
    `0x448dc5` as `(0, 2, 0)`, plus the walkers and pushes with 0xff. No caller uses mode 1, so the class-0 `+0xf8`
    rule of mode 1 never applies.
  - OpenSF: the portal probe and the companion's dash now pass walls_only 0, as the engine does. Neither passes
    characters, so nothing changes in practice.
  - mage_scenery (new; Plasma, Earth Spears and Lightning Storm cast at bench 20008 of 00000003): the Plasma lane spot
    at k = 3 overlaps the bench, and OpenSF stops the lane there just as the original does. 727, no non-spark
    difference.
- **Open: a bolt and the scenery.** The disassembly says the option flight (`0x45f086` area test `(1, -1, 1)`, sweep
  `0x45f0d8` with only_walls 1) does not read the character block. But in hunter_scenery (new; Wood Bowgun bolts at
  the same bench) the original's bolt is gone on the tick OpenSF's `dyn` cuts the walls-only sweep. A walls-only
  flight plus the touch of the box at the old spot (0x45e1e0 with the target bit 0x10) ends it one tick late (h04,
  h05). OpenSF keeps `dyn` in the walls-only tests. The nearest .Obl object (77, flags 0x28) is not a judge wall.
  Maybe the solid scenery also sits in the wall block `+0x40`; that is not checked.
- **Open:** 00010003 id 55002 has rect 0,0,0,0. OpenSF gives it a fallback -40..39 box, while the engine would test
  it as a 1x1 point. Also open: shots whose target flags are 4 (they would not stop on scenery), and the original's
  hover highlight on scenery, which OpenSF does not draw.

## Differential run, round 8 (2026-12-14): Magician and Hunter scenarios close (class9)

- **Plasma, Earth Spears and Lightning Storm test each lane's spot with `0x4145b0` (mask 2, exact rectangles)**, see
  the Lightning Storm entry above (confirmed: `mage_cast2` 422 -> 600 of 600 draws on the same original run).
- **The HUD bar sparks are game state, not noise** (`0x4039f0`, confirmed from the disassembly): a live spark
  continues only while `n*n*s/200 < width - 3`, width the bar's TARGET width (`cur * 206 / max`, the HP or MP of the
  player struct `+0x1a4/+0x1a0`, `+0x1ac/+0x1a8`), not the sliding one. So a spark count that differs from a frame on
  says HP or MP (or the frame the cast spent it) differ, or the rand() stream is already apart. In these runs all such
  differences were the harness (below).
- **What was left was the harness, not OpenSF**: the remaining "cast timing" first differences (`mage_cast3` 403,
  `hunter_fire1` 304/306) are presses the original took 2..3 frames after they were fired (its input block, player
  `+0x3f8` words `+0x24`/`+0x2c` for the right button, read per frame: the press shows in frame 404 for a firing at
  tick 400 + t0 3 in a run where it was on time, and three frames late in the first batch); the "spark drift" of
  `mage_cast3`'s second run was one trace record copied before the game had written it. `difftest/README.md`
  ("Events at the original's ticks", "Lost trace records") has the fixes. With them every Magician and Hunter
  scenario here agrees on every non-spark draw of a fresh original run.

## Differential run, warrior round 10 (2026-12-14): the Warrior's "early blow" was the harness and a warp

- **boss_dusty, boss_gargoyles, war_heal: the harness.** On fresh original runs (with `orig/input.log`, `OSF_EVENTS`)
  boss_dusty agrees on all 3080 non-spark draws and war_heal on all 384 with master's code; boss_gargoyles passes its
  old frame 227 and stops at 1149 (frame 239, below). The "blow a tick early" of those three was the original taking
  the presses late.
- **warrior_road: the chain ran into a warp.** At frame 249 the Warrior's lunge (chain step 2, state 0x11, `0x4372b0`)
  carries him into a gate of 00000001; the original's warp (`0x426200`) resets the player whatever he was doing: busy
  `+0x2dc = 0`, state `+0x314 = 1` (stand, `0x434ef0`), pending `+0x318 = 0`, counter `+0x308 = 0` (both branches: the
  same-map one, and the map change at `0x42739d`). OpenSF kept playing the chain after the load and lunged
  another 40 units. Fixed in `sfplay.c`'s warp block (stand, blow flags cleared, the queued blow dropped).
- **The original's warp load takes a tick of its own.** The request comes in a world tick (frame 249: normal draws);
  the next engine tick (frame 250) is the load alone: its item builds (`0x46667c`, `0x46741a`, ...), no HUD sparks, no
  world. OpenSF loaded at the end of the requesting tick and ran the world in the next one, so every later
  input-timed event (`OSF_EVENTS` fires at the original's frame) met a world one tick further on (warrior_road:
  the companion's first follow roll at frame 290, 119 draws apart). Now the tick after a gate's load is a rest tick
  (`wtick = 0`: no world, no player state, no sparks). A respawn still loads one frame ahead (`DEATH_WAIT - 1`,
  female9), which keeps the draw stream but not this tick count; not changed (no stored run to check it).
- **The right press while busy is queued, not dropped** (`0x449a40`): it writes the target `+0x1264`, the angle
  `+0x1268` and the pending state `+0x318` (`0xb` for a Warrior's 8) whatever `+0x2dc` says; the dispatcher
  (`0x443a80` caller) runs `+0x314` while busy, else takes `+0x318`. The chain overwrites it: step 0 (`0x4364e0`) sets
  `+0x318 = 0xe` on entry, steps 0 and 1 hand over through `+0x314` with `+0x318 = 0`, and the last step (`0x4372b0`)
  and the swings (`0x435e60`) end with `+0x318 = 1` (stand). So a press during a chain is lost at its end, as OpenSF
  drops it. Not changed; recorded because it is the rule the next-blow timing rests on.
- Open: boss_gargoyles frame 239: at the kill the original rolls one gold draw (`0x45a08c`, `0x45a0de`) where OpenSF
  rolls two (`sf_combat_gold_drop`) before the death effect (`0x45bfba`). (Not so: see "drops round 10", the two
  addresses are the chance and the amount, and the divergence starts at frame 228.)

## Differential run, round 6 (2026-12-11): held click walk, companion and the player's walker (confirmed against the original's draw trace and positions)

Found and fixed:
- **A held left button re-aims the walk without restarting the walker** (`0x442523`, state walk/run, walker mode 0): the walker keeps its wall-follow (`+0x3c0`, `+0x3c4`); only when the new goal lies across the old one (old goal minus old start, times new goal minus position, negative on either axis) are they zeroed; then goal := cursor, start := the body's position, every tick. OpenSF planned a fresh path every tick, so the straight try ran again each tick (a first step of 43 instead of the original's 40, 40, 39).
- **The companion does not block the player's walker**: the wall-follow of the player passes through the box where the companion stands (the swept move for the player uses mask 0xff without 0x40, like the enemies').

Results (non-spark draws that agree index for index, best lag/title draws): walk 200 -> all 415 (positions agree to the end); bolt_wear (Hunter 15, Wood Bowgun) 166 -> 194.

Not explained / still apart:
- `bolt_wear`: the second shot. OpenSF fires it 15 ticks after the first (a repeat while the first press is held), the original 21 (press, then the blow frame five ticks later). Belongs to the Hunter's attack state.
- warp: the "Save and Exit one tick" is harness timing: the original took the YES press (fired at tick+494) in its own frame, while the other events needed lag 1; with the click one tick earlier in the script (15967 instead of 16000) OpenSF agrees on all 469 draws. Not an order difference in the save path.
- `en_heavy` (golem/gargoyle approach): from frame 62 an approach step ends 3 units further west in the original (x of the cut point after a south-west step against a wall: -10/-11 against OpenSF's -7 over 20 rows). Enemy speeds there are param * move_speed / 1000 = 24 and 36 (move_speed 1200), so rounding of the speed is not it; the step direction toward the player gives -7 and the original's is steeper, as if the aim were another point (the companion?). The AI states and draws agree, the step cannot be told apart in the original's log (frames 60-62 are missing there). Open.

## Differential run, combat round 8 (2026-12-14; confirmed against the original's draw trace and memory)

- **An enemy's stagger keeps its AI action (`0x459690`, `0x45bb20`, `0x458f70`).** The hurt routine sets the state 10 and the
  busy word `+0x254 = 1` but leaves the event `+0x204` and the action `+0x1fc` alone; while `+0x254` is 1 the enemy tick skips the
  choice (`0x45c9f0`) and the action (`0x459340`), but the action timer `+0x208` still goes up every tick (`0x459254`). The
  stagger's last tick sets state 7, `+0x254 = 0`, and the event 16 **only when the event is -1** (an attack was cut). So a
  staggered approach resumes on the next tick: no longer walking (state 7, not 8), it raises its own end event 10 (`0x45c8d4`)
  and the choice comes one tick later than OpenSF had it (OpenSF cleared the event at the hit, froze the timer, and raised 16
  with the action dropped at the end). OpenSF: `sf_ai_stagger_begin` does nothing, `sf_ai_stagger_end` raises 16 only on -1 and
  keeps the action, the stagger branch counts `ai.ticks` and ends a walk (`moving`, `has_goal` 0).
- **The Hunter's volley (`0x438a90`)** agrees draw for draw (`hunter_volley`: three goblins, one volley kills them; `hunter_volley2`:
  two golems). A volley does not set the hold-fire latch, and the held button keeps shooting after it (bolt or another volley
  roll) in both. The test needs Increased-Power Mode, whose kill count `+0x1550` is not saved: a scenario's `# kills: N` line
  makes `tickrun.py` write N there in the original's first ticks (process memory only) and OpenSF set `power_charge`
  (`OPENSF_KILLS`). **The gather's order** (settled 2026-12-15): `0x427ad0` only returns the map's main judgement block
  (`+0x48`); the query is `RKC_RPGSCRN_OBJECTBLOCK::SetJudgementObject` (RKC_RPGSCRN `0x10005cb0`) with the 4000 x 4000 box and
  all flags 0. It walks the block's object list from its head (next link `+0x3c`) and, with no sort asked (`param_4 != 1`), puts
  every object whose box (position `+4`/`+8` plus rectangle `+0x28..+0x34`) meets the query box at the head of the answer
  (`RKC_RPGSCRN_OBJECTDISP::Insert(0)`, `0x10006890`): the answer is the block list reversed. The block list only changes in
  `RKC_RPGSCRN_OBJECTBLOCK::Insert(0)` (`0x10005820`, at the head) and `Delete`: a character's object is put at the head when
  it is built (`0x453aa0`) or when a map is entered (`0x429a40`, walking the character list, which is kept sorted by character
  number, `0x4299e0`), the player's by `0x434bb0`, and it is removed when the character is freed (`0x4297e0`) or the map left
  (`0x429ab0`, `0x434c10`). The map loader builds every Scenario.Mct enemy in file order (14000000 + n) and an enemy object is
  never rebuilt (RESSURECT reuses it), so the volley takes its targets **in file order**, oldest object first. OpenSF's slot
  order is the same for the maps without bodiless enemies; those sit in the last slots in reverse, so OpenSF now sorts the
  gather by `mct_idx` and tests the body box against the query box (it tested the centre). A new run of `hunter_volley2` agrees
  in all five volleys up to the Save and Exit (629 draws); the reversed fourth volley of the combat8 run was not seen again.
  The same query on the same block is made by the free-area test `0x4145b0` and the swept move `0x414990` (bodies, any hit
  blocks: order does not matter), the option objects' tick `0x45e1e0` (missile hits), the companion's leap, dash and Explosion
  (`0x460420`, `0x460a00`, `0x461c40`), and the debug overlay `0x41f4d0` (second pass); OpenSF still walks slots in those.
- **Sonic Blade's blade is first ticked on the tick after the swing's blow** (`0x43e5e0` makes object 10015 inside the
  player's tick, during the object pass, like a bolt of `0x437fe0`). OpenSF struck with it in the tick it was made, one tick
  early (`war_sonic`: Warrior 50, two casts at a goblin; 109 -> all 286 draws).
- **The player's stagger push stops at enemy bodies** (`0x435870` -> `0x414990` with mask `0xff` and walls and bodies, like the
  lunge). OpenSF moved it against the walls only, so a Warrior pushed into a goblin went through it 70 units further
  (`war_heal`: a goblin's hit staggers the Heal cast; the push is 120 then 32 units, the body stops it).
- **A melee weapon worn to 0 (`war_dur`: Warrior 15, Short Sword with 2 points, mksave `dur=2`)**: nothing special happens at
  the break in either game: no message, the chain goes on, each landed blow still draws its 30 % wear roll, and the
  weapon's base block (here hit rate -20 and attack -100 in the derived block) drops out of the stats on the tick it reaches
  0 (`pstat.log`). The golem's HP after every blow, the draws (309 of 309) and the saves agree. The low-durability icon shows
  in both.
- **Warrior skills (level 50, spell level 5, Short Sword, two goblins)**: Berserker then the chain (`war_berserk`, 298/298),
  Ice Blast (`war_iceblast`, 245/245), Counter Burst while the goblins strike (`war_counter`, 365/365), Hell Fire, Medusa,
  Explosion (`war_hellfire` 298, `war_medusa` 277, `war_explosion` 294: every draw up to the Save and Exit, which the
  original takes one or two ticks later: harness timing, see `warp`). The Polearm spin (state 0xd) was compared before (`war_axe`).

## Differential run, round 5 (2026-12-11): the world, second half of the episodes (01020001 .. 99000006)

Method: one short tour scenario per area (`tools/difftest/scenarios/w<scenario>_0.in`: idle at spawn 0 for 5 s, then four click walks toward the farthest spawn point, a shot every 5-6 s) plus `wdeath_99000003.in` (stand still and die). The save is the harness's seed with the scenario and spawn edited (scratch tool outside the repo: load, set `scenario_id` / `spawn_id`, write; the scenario id is the decimal number of the folder name, 1020001 for `Scenario/01020001`). 18 areas: Cold Ruins 2/3 (01020001, 01020002), Purgatory of Judgments (01030000..2), Remains of Reincarnation (01040000..2), Immortal Remains (01050000..2), Tower of Ordeal (99000000..6). Note for the harness: the original's title loop draws `rand()` 10 or 11 times run to run (load timing), which shifts the first draw index by one; `run_osf.sh` takes `OSF_TITLE_DRAWS` (default 11) for that.

Found and fixed (each moved the first mismatching draw):
- **The Enemy Hole is an enemy object that thinks every tick** (`0x458f70`, confirmed in 01050000: from the first tick of a session with a player within 5000 the original draws one `rand()` a tick from the hole's chooser `0x45cc2b`). Its Control.aid list (`敵の巣`) has one entry, wait, with TICKS -1 and weight 100, so every tick the event is "wait finished" and the list is asked again. OpenSF never ticked a hole (now: `enemy_tick` with the hole's Control.aid brain and no body; enemy AI round 2 reached the same result). The objects tick in the order of their numbers, so the holes now tick in Mct order among the other enemies (`sfplay.c`). 01050000 went from 47 to 746 draws in step.
- **An enemy's missile throw draws twice** (`0x45a71b..0x45a8d1`): `0x45a78a` rolls `rand() & 3` for the blow object's default spark before the switch on the missile kind, which then overwrites it with its own roll (`% 3` for kinds 0, 4, 5, 7, `& 3` for 1, 2, 3, 6 and above 7). OpenSF drew only the second.
- **A lethal hit on the player draws nothing after the wear rolls** (`0x443cb0` tests `HP < 1` once the damage is off and jumps over Counter Burst, the equipment reflect and the stagger roll): the draws of the killing hit are the damage, the hit roll and the three wear rolls. OpenSF drew the stagger roll too.
- **The fall's first tick throws the worn item** (`0x435b60`, one tick after the hit, the player's own tick): `0x451d60` picks one of the nine worn items with `rand() % worn` and then the effect `0x5212` takes its facing from `rand() & 7` (this order). OpenSF threw the item in the tick of the hit. The thrown item (and a held item put down) keeps its state: OpenSF created a new instance (`world_spawn_drop` rolled 48 values) and overwrote it, 48 extra draws that the original does not make (`world_spawn_drop_st` with the kept state).
- **INITTRADE instantiates every picked item before it looks for room** (the Tower of Ordeal town, `INITTRADE 0 5`): an item that does not fit in the 9 x 10 grid has still used its state draws, and each item's rolls come right after its pick, before the next pick. OpenSF rolled the states of the placed items after all picks. The draw count of the town's first load now equals the original's (826 against 826 at tick 1; it was 788).

Results: see docs/handoff/world-second-half.md; the death scenario agreed with the original's draws through the fall (positions and pictures to 0.1 %).

Still apart:
- **Walls.** The player's and the enemies' click walk and wall slide differ in places where the original goes straight on: 01020002 (the run west along y 2160 stops at x 84422 in OpenSF, the original goes on to the goal at 84007) and 01030002 (stops at 88389, the original goes on to 88189), the Goblin Shamans of 01050000 (the first slide after a wander start steps (+12, -8) in OpenSF and (+7, +12) in the original). No object lies there, so it is the judge-grid walk of `walk.c` (not touched here).
- **Shop stock draws after a town change** (respawn into the Tower town): the load now makes the original's draws at the first load, INITTRADE now rolls every picked item's state before placement (the shop hook), which made the first town load match (826 draws to tick 1, 956 at tick 2); the respawn load was only partially re-measured afterwards (the original made about 492 item rolls there, OpenSF 292 before the hook fix).
- Enemy wander / approach timing and the Warrior's blows after the first hit are the enemy-AI and class areas.

## Differential run (2026-12-14): the female character and the finale (confirmed against the original's draw trace, memory and pictures)

Scenarios (`tools/difftest/scenarios`): `female_walk` (Witch 20 on the road: walk, the RUN button, the status and item windows), `female_war` (`war_melee1` with a woman: the chain of blows, the two-button blow), `female_death` (`death.in` with a woman: the fall and the respawn), `female_mage` (`mage_cast1`), `female_hunter` (`hunter_fire1`), `title_female` (`title_new` choosing the woman), `epilogue` (above). mksave: `sex=0` (existing) and `quest=N:V` (QUESTn, new).

- **Her body, her equipment and her moves agree.** Every picture of the woman walking, running, striking (Warrior chain), loosing bolts, casting, staggering and lying fallen matches the original within the usual noise (0.0..0.4 % of the world, the remaining pixels are the companion's frame, the compass's start and the blow effects, the same as with the man). `Player/Female` has 23 layers to the man's 24; the equipment layers (body 5..8, shield 9..11, weapons 12..21) are the same numbers and draw the same. The derived stats agree (`stats_*`, earlier). Draws: `female_war` 415/415, `female_walk` all, `female_death` 666/666 (the fall, the drop, the respawn); `female_hunter` 292 and `female_mage` 371 agree up to divergences that are not hers (the hunter's sixth shot: the harness delivered the press a tick late in the original, `events.log` tick+301 for a planned 300; the mage's: a script trap of `00000001` that the male `mage_cast1` misses at the same place, 368).
- **Her voice:** the fall plays clip 0xe (OpenSF, `OPENSF_SFX_LOG=1`; the man 0xd); her blows 0x63..0x65 (code, not measured: the harness has no sound).
- **The status window's first row (`0x405750`, ✔):** the class name is not centred: it is the engine's own string, padded with spaces (`" Hunter "`, `" Warrior"`, `" Witch "`, `" Wizard "`, `"Mercenary"`; the table is indexed by sex x 17 + class), drawn from (22, 42) over a black copy at (23, 43); the hero's name at (92, 42) over (93, 43). OpenSF centred the class on x 48 and put the name at 94 (the woman's "Witch" was 5 px off, "Warrior" 1 px, the name 2 px).
- **Character creation, ESC on the name (`0x423ca0`, ✔):** sets the highlighted portrait (`+0x48`) to 0, the man, whoever was chosen; the slide back is the chosen one's. OpenSF kept the woman lit (15.8 % of the picture).
- **The talk box's Enter / Space (`0x458080`, ✔):** it is called from the player's input step `0x443494` right beside the mouse's `0x457fa0`, so a key is taken when a click is: after the world tick. OpenSF advanced the box at once on the key, so the `[TALKEND]` script (here `C_MOVABLE` and `STARTVISUAL`) ran a tick early: the Captain's wander roll came one frame early and the epilogue faded one tick ahead.
- **The fall's first tick also draws frame 0 and moves the counter** (`0x435b60`: the frame counter `+0x308` is 1 at the end of the tick that throws the item; the man's `death.in` too). OpenSF held frame 0 for one more tick; the wait before the respawn is shortened by one so that the town's load still comes a frame ahead of the original's (OpenSF's warps all load one frame before the original's sparkless load frame, which keeps the draws in order). **The load frame counts on the frame counter** (query10, 2026-12-15): the original's load (save key `0x44c9b2`, the item rolls) has a frame of its own with no world tick and no sparks, and the frame counter (`+0xa0a4`) moves for it (`warp`: frame 48 the trigger, frame 49 the load only, frame 50 the next sparks); OpenSF loads at the end of the trigger's tick, so its tick count ran one behind the original's frame number after every load. OpenSF runs that frame as a tick of its own with no world in it (`load_tick`: the gate's, warrior10, and the respawn's, drops10), which the difftest replay clock counts like any tick; counting it a second time at the load put every later event a frame early (fixed 2026-12-15, fix-b3).
- **The pick box is drawn while the player lies fallen** (original pictures `d02`, `d03` of `female_death`); OpenSF hid it.
- Harness: `play_replay.c` pushed the typed character of a `key` event (what the name box reads) only from a text event, which no script makes (a merge had moved it): no name was ever typed in a `# start: title` script.

Not explained / still apart: the slide of the chosen portrait in the middle (`n_slide_mid` 5.4 %, the man's 7.5 % too: the title screens are not tick-synchronised); behind the gate of 00000005 the original hides a goblin and the companion that OpenSF draws faded (the occluder fade); the man's `death.in` has one extra draw in OpenSF at tick 495 (an enemy, before the fall: 229 index-for-index), not looked into.


## Differential run, field objects round 10 (2026-12-14; confirmed against the original's draw trace, saves and pictures)

Four new scenarios walk to a field object and use it (`tools/difftest/scenarios`):

| scenario | what | non-spark draws agreeing | saves | pictures (world %) |
|---|---|---|---|---|
| `chest` | 00000001 spawned beside the three chests of the road (`# spawnat: 00000001 81121 1510`): opens the west one, the gold one and the south one (`[CHECKNET]` swaps, `CREATEITEMTABLE` / `CREATEITEM 4`), Save and Exit | 718 / 718 (whole run) | identical | 0.0 .. 1.6 |
| `trap` | Dusty Ruins 00010002 (a lit dungeon): walks into the strip of the fire jet 58001 and stands there through three jets | 998 / 998 (whole run) | identical | 0.7 .. 1.7 |
| `automap` | 00000001: `n` opens the automap window, the arrows scroll it, Return, a click on it, `n` closes it | 287 / 287 | identical, the explored mask `M0000000100.msk` byte for byte | 0.0 .. 1.2 |
| `breakable` | 00010003 (mksave Warrior 30): breaks the Enemy Hole 30100 through its scenery 30104; `# park: 7000` moves the 29 enemies of the area away first | 218 (to frame 97) | identical | 0.0 .. 0.5 to the break |

New in the harness: `# park: R` (`mctpatch.py --park R`) moves every enemy with a body within R of spawn 0 onto the spot of
the farthest one, so a scenario can reach a field object without fights (the enemy walker is another round's work).

Fixed (each confirmed by running the original):
- The hovered object is drawn lighter (`0x40ee70` tail), the tag's plate geometry, the Check Targets square ignoring
  MEAN-0 scenery: see "Chests and other usable objects" and the paragraphs after it.
- **A wall-follow walk that ends keeps the player's facing** (`0x435371`: when the walker answers anything but 1 the player
  is left as he was, position and facing). OpenSF restored the position but kept the facing of the last step (`trap`,
  frame 40: facing 5 in the original).
- Script trap shots: speed operand 4, height operand 6, the arrow layers, first move a tick after the op; the jet's
  window a tick later (see "Script trap shots" under `CREATEOPTIONANGLE`).

Still apart:
- **The Enemy Hole's drop** (loot round 10, 2026-12-14; fixed, confirmed by running the original): the original was
  right and the earlier reading wrong. Its frame 98 draws are the hit roll, the spark `& 3` (`0x4361cd`), the absorption
  (`0x44fa77`), the damage (`0x412cf3`), then the **weapon's wear roll** (`0x4362d5`, after the target's hurt method
  returned) and only then the drop table and the gold. A bodiless enemy (the hole, `+0x14` 0) rolls its loot in its
  dying state on its own tick, like any enemy (`0x45bec0`: `0x45a000`, `0x45a030`), but plays no fall effect 21010
  (`0x45bf9b` skips it without a character) and tells the scenario on that same tick (`0x45c297`: `+0x14` 0 ends the
  state at once). OpenSF rolled the hole's loot inside the blow, before the wear roll, so its drop table ran one draw
  early: slot 2 (pool 103, an item) instead of the original's slot 6 (pool 0: category 4, fixed id 1, no draws). OpenSF
  (`game_enemy_dies`, `game_corpse_tick`, sfplay's enemy pass): a hole now waits for its dying tick. `breakable` 218 ->
  310 non-spark draws in order; the next difference (frame 178) is the companion's walker, not loot.
- **The item template lists** (`[0x48ce14] + cat * 4`, linked by `+0x8c`, built once by `0x462f80` in file order,
  freed by `0x462a60`): dumped from the original's memory in `breakable` (tickrun.py `TICKRUN_ITEMS`,
  `TICKRUN_ITEMS_AT`): 1264 weapons, 1281 armour, 239 accessories, 31 consumables, 45 misc; pool 103 finds weapons 302000
  and accessories 222000 there, as OpenSF does. Nothing filters them per map, level or class. `0x465500` reads the
  level at `+0xc0` for weapons and armour and at `+0x90` for accessories and consumables (jump table `0x46562c`), the
  rarity at `+0x18`, the weight at `+0x78` (`0x4663d0`), the mask at `+0x88` (`0x4664a0`).
- **The jet's puff (effect 20009)** (fixed): `OPTION 11000007` is the bluish streak that fades (11 cells, opacity
  1000..50) and ends in the puff on the floor; OpenSF drew all of it but sorted it behind the jet machine (the nozzle
  scenery 58000/58001, whose sprite is the machine), so only the part off the machine showed. The script's box
  `(0, 0, op 5, op 6)` is relative to the effect's spot, like a body's `+0x20` box (OpenSF read it as absolute, which
  put the sort point at the map's corner), and a scenery object with an empty Mct box sorts as its point (OpenSF's
  +-40 stand-in box, kept for walking and picking, made the machine cover the puff). `trapfx` (a shot a tick while two
  nozzles puff): world 0.5 % -> 0.3 %. Confirmed from the original's memory (`trap`, `trapfx`): the puff option's box
  is `(2, 2, 2, 2)` for operands (1, 1) and `(0, 0, 0, 0)` for (-1, -1), relative; the four nozzle sceneries (vtable
  `0x476de8`, built at `0x45dca8`) have the box `(0, 0, 0, 0)`; a kind-2 jet's option box is its strike strip
  (`(-60, 0, 60, 360)` toward facing 7, `(-60, -360, 60, 0)` toward 3), which OpenSF now sorts by too.
  Still apart in `area_00010002` (pictures only, +0.1 % on four shots): with these boxes a jet is drawn under a corpse
  and under a piece of the machine where the original draws it over them; the other boxes in those sorts were not
  dumped.
- `chest` c02: the original's tag stays on the chest where OpenSF's goes to a Goblin passing in front (1.4 %).
- Darkness is not compared: Wine draws no darkness overlay and the harness runs OpenSF without it; the lit dungeon of
  `trap` is the only dark-area coverage (draws and saves).

## Differential run, pictures round 10 (2026-12-14; confirmed against the original's memory and pictures)

- **The portrait slide draws its counter, then counts it (`0x423ca0`, the creation page `0x482d90`: `+0xc` = `0x482d9c`, the slide counter `+0x10` = `0x482da0`; ✔ from the harness's `page.log`).** The click on a portrait (`0x42426e`..`0x4242cf`) sets the counter to 1000 after that tick's draw, so the choosing tick draws no slide. Each later tick draws the counter first (`0x424731`, dx `(c - 1000) * 0x61 / 20`) and then adds 1 (`0x424883`); at 1020 (`0x3fc`) it draws the full `0x61` px and clears the counter to 0. 1000 is held one tick in `page.log`, so the slide ends 21 ticks after the choice. The slide back is the other way round: ESC or BACK sets 2000 (`0x42402e`) *before* the draw at `0x4241b3`, so 2000 is drawn in the same tick; `0x424608` counts while below `0x7e4`, and 2020 draws dx 0 and clears. OpenSF counted before drawing and slid from the choosing tick, 2 ticks (10 px) ahead: `n_slide_mid` 7.5 % (the man) and 6.8 % (the woman), now 0.0 for both.
- **The companion's Leap is drawn on the ground in both (`0x460420`, state 7).** The leap sets no height: the draw is SetObject (`0x4733bc`) at GetHeight (`0x47331c`) of `[esi+0x58]`, like any step. In a tick-synced run (`partner_fight` shots `l1`..`l6`, state 7 ticks 290..341) the windup and the landing agree within 0.0..0.3 % of the world. The earlier "lifted and see-through" note came from shots that were not tick-synced.
- **`war_dur` `d01`: the golem is the same.** A fresh run gives 0.2 % of the world (`d00` 0.9); the remaining pixels are blood particles.
- **While the player lies fallen, the original leaves nearby enemies and the companion out of the picture (✔).** Seen in `death` `d01`..`d03`, `area_00000005` `s19000`/`s22000` (the goblin "behind the gate"), `area_00000003` `s16000`, `area_00010001` `s13000` and `area_01000004` `s13000`. They are also out of the cursor pick: the original names the dropped item where OpenSF named the Goblin. Neither the occluder fade nor the view map is involved: `[0x48ce04]+0xc` (getter `0x456210`) keeps 00000005's runner until the respawn (tick 734). The reason is that their state functions, which make the SetObject call, do not run:
  - **Enemies** (`0x458f70`): with no live target within 5000 (`0x459500`; a passive or INACTIVE companion does not count) the tick takes the idle default at `0x45921d` and jumps past the state dispatch `0x459290` to `0x459246`. Only the vtable `+0xc`/`+0x18` calls and the counters run. In `ai.log` every enemy goes to state 7 with cur 0 on tick 569, and its timer still counts. OpenSF already modelled the AI side and now also leaves such a living enemy out of the draw and the pick (`enemy_t.asleep`).
  - **The companion** (`0x45f670`): with its owner's HP (`[+0x214]+0x1a4`) at 0 or below it jumps from `0x45f6cc` to `0x45f8d0`, past the state call `0x45f960`. The bar `0x45f550` still runs. Its frame counter `+0x158` stops at 568 in `partner.log`. OpenSF already skipped its AI; now `partner_t.asleep` also keeps it out of the draw and the pick.
  World % after the fix: `death` `d01`/`d02`/`d03` 0.8 -> 0.4/0.3/0.3, `area_00000005` `s19000`/`s22000` 0.8/0.9 -> 0.4/0.5, `area_00000003` `s16000` 7.2 -> 5.7 (the rest is a gameplay divergence: the player dies in the original), `area_00010001` `s13000`/`s16000` 2.1/1.7 -> 1.2/0.8, `area_01000004` `s10000`/`s13000` 2.1/11.3 -> 0.3/9.9 (the rest is the building over the fallen player: the original fades it, as in `area_00000004` below). Draws are unchanged (`death` 675).
- **Explained in round 11 (below): `area_00000004` `s4000`/`s7000` (6.5 %).** The original draws the arch over the player and fades it (map objects 1268, 1316, 1308, 1284 and 1307, slot 14). OpenSF sorts those objects before the player: their world rects are at y 4100..4400, the player's at 5208..5367. Either the original's rects differ or its per-layer display cells sort differently (OpenSF sorts one entry per actor, `sort_obj_list`).
- Harness: `TICKRUN_WATCH=ADDR,[PTR]+OFF,..` logs those dwords when they change (`epoch_ms v..`) to `watch.log`. Title scripts log the creation page's `0x482d9c`/`0x482da0` to `page.log`.

## Differential run, drops round 10 (2026-12-15): a fresh corpse still blocks, and the respawn's load tick

- **boss_gargoyles was not the gold.** At a kill the original makes two gold draws, as OpenSF does (`0x45a030`): the
  chance (`0x45a08c`, `rand() % 100 < +0x198`), the coin item (`0x462d30(4, 0, 0)`, no draw) put at
  `x + box right (+0x28), y + box bottom (+0x2c) + 100` (`0x4663e0`), then the amount (`0x45a0de`,
  `(rand() % (+0x1a0 - +0x19c + 1) + +0x19c) * (100 + bonus) / 100`, at least 1; the bonus is `0x44f8b0` of the killer
  player `+0x2a4 % 10` when its `+0x2d8` is 1; a client, `0x482db0 == 2`, makes none). OpenSF's `sf_combat_gold_drop`
  and `game_enemy_spoils` match that (the only caller; `game_enemy_killed` is used by test hooks only). The
  frame-239 draw was the end of a divergence that starts at frame 228.
- **A killed enemy blocks until its own first dying tick.** The enemy's tick (`0x4591xx`) runs the state
  (`0x459290`), then the slot update through the vtable (`+0xc`, `0x45924a` -> `0x459f60`), which sets the judgement
  status to 0 once `+0x258` is set; `0x45bec0` sets `+0x258 = 1` on the first dying tick (`0x45bf9e`). So a corpse is a
  body for everything that moves before its own tick in the tick of the blow. boss_gargoyles frame 228: the blow kills
  gargoyle 5; gargoyle 3, ticking before it, has its x step stopped by 5's box (0, -30), then takes the 1-unit rest of
  it at 229 and its full step at 230. OpenSF dropped the body at the blow, so 3 was a tick ahead and chose its next
  action at 238 instead of 239. `game_bodies` now skips a dead enemy only once its corpse tick ran (`death_t != 0`).
  boss_gargoyles 1149 -> 2056/2056.
- **The respawn takes the gate's load tick.** The fall (`0x435b60`) counts `+0x320` on its last frame; at
  `+0x320 >= 0x78` (and `+0x2d0 & 1`) it sets `+0x1598 = 1`, the map (`0x466430`) and entry (`0x427ab0`) into
  `+0x440/+0x444`, and `+0x43c = 1`, the same request a gate makes. `0x41e4f0` starts with the player's `+0x43c`: when 1
  it calls `0x41c9a0` and returns (`0x41e825`): that tick is the load alone (no world, no HUD sparks). death frame 733
  asks, 734 is the sparkless load, 735 the town. OpenSF's respawn now ends in the same rest tick as a gate
  (`warp_rest`); its wait (`pdie_wait >= DEATH_WAIT`) was already the original's count. And when a warp asked for in
  one frame is still waiting at the next ticked frame (no frame without a tick in between, as on a loaded machine),
  that tick is the load tick itself (`load_tick` in `sfplay.c`): before, the order of load, world and rest depended
  on the frame pacing.
- New scenario `death_act.in`: death.in with three click walks and the status window after the respawn. With the
  usual event lag 1 the walk after the respawn starts at the original's frame (posdiff: no position differs but the
  load frame) and every draw agrees (705/705); master walked a tick early and stopped at the first town NPC roll
  (654). `compare.sh` breaks a tie between lag 0 and lag 1 towards 0, which can keep the wrong run here.
- death_w5 (`# mksave: 6 5 scen=1:0 hp=1`) never falls in the original's runs (no `0x435c5f` draw in two runs): it
  does not test the respawn.



## Differential run, pictures round 11 (2026-12-14; confirmed against the original's code, memory and pictures)

- **Scenery over the player: the sort rect is the object's own box (✔, `0x4733bc` 9th argument; `0x45abcc`, `0x45d6b8`, `0x4603a5`, `0x45e02b`, `0x4354cd`).** See "Draw order and tinting". OpenSF's `sort_obj_list` already matched `InsertSort` (`0x10006a40`) and `SortDisplayObject` (`0x10006d00`) literally; the rects fed to it were wrong. Enemies, people and the companion now sort by their box (`play_ui.c`), the miss text by `(r + 1, b + 1)` of its target's box (`game_miss_fx`, `0x42c80a`, queued by `0x417a60` with the player's `+0x2e8` or the object's `+0x20`). `area_00000004` `s4000`/`s7000` 6.3/6.5 -> 0.3/0.2 % of the world.
- **The fade starts at the player's last cell (✔, `0x4032c0`).** See "The occluder fade". `area_01000004` `s13000` 9.9 -> 0.2.
- **The Mct name colour is B, G, R (✔):** the loaders copy the 4 bytes as one dword to object `+0xbc` (`0x428296`, `0x42870d`, `0x428c7d`) and the tag (`0x40f652`, `0x40f7ef`) pushes `+0xbe`, `+0xbd`, `+0xbc` as R, G, B. Shipped `80c0e0` (the Warehouse) is (224, 192, 128). OpenSF `mct_rgb` swapped.
- **RETURN opens the chat box in single player too (✔, `0x443418` -> `0x441970`):** no network test on the way. The box is the engine text box `0x456550` (flags `0x80000041`, at most `0x320` bytes) at (120, 372), 400 x 20: a black fill at opacity 800, no frame, text (0xe0, 0xe0, 0xe0), a 6 x 12 caret cell (0x80, 0x80, 0x80) at opacity 500 that does not blink (the SHIFT channel: box (0x60, 0x20, 0x20), caret (0x40, 0x40, 0x90)). Its flag is the player's `+0x404`; the original's memory keeps it 1 through later empty RETURNs, because the text box does not answer an empty Enter. `talk` `t04`..`t07` 3.1/3.1/2.9/2.9 -> 0.2/0.2/0.0/0.0. OpenSF (`play_net.c`) drops a line typed without a session.
- **A map change leaves the player idle (✔, `pos.log` / `ai.log`):** after the warp at tick ~249 of `warrior_road` the original's player is in state 1 for 21 ticks; OpenSF kept the Warrior blow's lunge for 4 more ticks and the chase, so it stood elsewhere and the camera (right as it was) showed a shifted view. `sfplay.c` now stops the chase and the blow at the warp; every later position matches (only tick 249 differs: OpenSF warps one tick earlier).
- **The compass's first-shot 1 % was the harness:** `compare.sh`'s `OSF_LAG=1` delayed every event, the shot too, so OpenSF's first picture was one tick late. (The rest was real, fixed 2026-12-22: the compass draws its clock, then counts.) `osf_events.py` keeps a shot's tick (0 px at shift 0).

Not explained / still apart: `warehouse` `w00`/`w01` (4.6/7.7 %): the original draws the hovered Warehouse building strongly whitened; `0x45ddd0` pushes constant `0x3e8` tints, `0x40ee70` makes no tint call, no script colour command was found. `area_00000004` `s10000`/`s13000` (0.7/0.8). `pickup` `p05` (16.3 %, scroll (-6, 4)) is not the camera: the player starts the walk to the dropped item two ticks earlier in OpenSF (`pos.log`, aligned original tick t against OpenSF t + 1: OpenSF moves at 161, the original at 163), with the same steps of 39 in y, and stops at (90448, 6421) against the original's (90451, 6378): the walk's goal or the drop spot differs, not traced.

## Player feedback, 2026-12-16

- **The blow's blood stays where it fell** (effects 21010..21012, `0x42cba0`; read from the disassembly): its option record has
  word `+0x9c` ("rides its owner", option `+0x16c`, read at the end of `0x45e1e0`) at 0, where `0x42b860`, the maker of every other
  body effect, sets 1. The body's spot is read once, at creation. OpenSF made 21011 / 21012 follow the body for their 120 ticks.
- **A crowd drawn over a wall's end is the engine's own fault** (`SortDisplayObject` `0x10006d00`): two bodies whose boxes overlap
  corner to corner block each other, the step moves nothing, and a wall that must wait for them keeps its early place in the
  pre-order. One body never shows it (0 of 48300 walkable spots of f00_02); five bodies within 200 units do in 44 of 17808
  scenes there and 17 of 19031 in d01_02. OpenSF's switch `fix_crowd` (ON by default, `sort_free_actor` in blit.c) lets a stuck step
  take the first actor blocked only by overlapping actors: 2 and 0 scenes are left.
- **A gate's winch** (2026-12-16). The town gate's pictures (00f_city02) hold the winch too, but their sort box covers only the
  tower; the winch's own box is a placed object with no picture (slot -1). An item on the ground behind the winch is
  therefore drawn over it. OpenSF's switch `fix_props` (ON by default, `sort_ground_items` in blit.c) puts an item that
  lies behind such a box before the picture painted on it. Items only: a body is tall enough to reach the tower.
- **The laid mine has no animation in the original** (confirmed again: OPTION 1009..1011 are three more debris chunks the exe never
  makes). Pattern.Njp is two still pictures, shown before and from tick 40.
  OpenSF's switch `mine_anim` (a bounce and a glow) was tried and removed on 2026-12-16.
- **Wide screens:** the item window (right edge) and the bar (centre) overlap where they do not at 640. The windows are drawn over the
  bar's raised ends, except the MENU / CLOSE plate; SPECIAL ITEM and SORT move right when that plate would cover them.
- OpenSF's own pages (OpenSF Options, Key Bindings) use Status.njp 10, the Mission List's window, and the ESC window's colours.
- **STATUS, ITEM and MENU have a pressed look the original never shows:** Bar.njp 18, 16 and 17 are white masks of the three stone
  plates; `0x4039f0` draws each at opacity 300 for one draw when `+0xa080`, `+0xa084`, `+0xa07c` is set, but the only writes in the
  exe are zeros (`0x41d3f0` and the draw itself). OpenSF's switch `bar_flash` (ON by default) lights a plate for 8 ticks on a click.

## Differential run, round 12 (2026-12-22): every scene again, against fresh recordings (confirmed against the original's draws, memory, pictures and sounds)

All 146 scenes were recorded again and compared in four ways: the `rand()` draws with the site that asks for each, the pictures (the
best of +-5 frames), every sound effect with its tick, the player's HP and MP. The older rounds compared the draws' indices with the last
baseline only, which hid real differences. Fresh recordings also had a fault of ours: after a stall the recorder fired the late events
all at once, so a click could be lost. It now keeps the script's gaps, and `keys.log` holds the frame each key was taken in.

**Maps and the tick**
- Every map loaded stays in memory until the game is quit (`0x425e00`, `0x426200`): enemies dead or hurt, items on the ground, scenery,
  NET flags. Leaving a map takes only effects, missiles, the companion and script waits.
- A map can hold more scenery models than 12: 00010003 and 01030000 use 13 (OpenSF's limit is 64 now), and more than 32 ground items (512).
- The Transport portals tick after the script (`0x4201b0`); the items' bounce steps between the companion and the objects.
- While a blow, a spell or a stagger runs (`+0x2dc`) the world's clicks, TAB's orders and the held item's drop do nothing (`0x441c00`).

**Walking**
- A walk whose step lands on the goal exactly ends on the next tick, when the walker finds nothing left to go: one more tick of the
  walk's pose, with its footstep when it falls on the count. The end of a walk or a run changes only the state, not the facing.
- A following companion that turns from walk to run only gets the new speed (`0x4622b0`): its walker keeps the wall it follows.
- The companion never blocks a push nor a walk (answers walker7.md's open question); players block each other and the enemies.

**Enemies**
- The enemy's own tick is `0x458f70`. Its frame counter goes on across states: the end of a blow, a stagger or a walk changes
  the state, that tick still draws its own animation, and the idle one counts on. An enemy with no target near sleeps: not
  drawn, silent, its counter frozen. Cell 0 of an animation sounds once. The death cry plays on the dying state's second tick.
- A blow, spell or bolt that misses returns before the hurt routine (`0x459690`): no stagger roll. A petrified body still rolls it.

**Effects (the option object, `0x45e1a0`, `0x45e1e0`)**
- An effect is drawn by its own tick, from the one after it was asked for; it is sorted by its record's box (words 8..0xb), in underlay
  class 2 when the record's status is `0x80`. Blood on the ground has opacity 500 and fades by it (`0x42cba0`).
- The strike pass plays the record's hit sound (word `0x77`) **once a tick**, at the effect, however many bodies it struck; a miss is silent.
- The auras and shields are the player's own objects (`0x4448b0`..`0x444be0`): sorted with the scene, under the darkness, in the pick box.
- `CREATEOPTIONANGLE`'s operand 6 is the drawn height of a jet (kind 2) as it is of a shot.
- A mine: the blast strikes on the tick after it is made, with clip 6 on a hit (`0x42bd40`); a debris chunk takes its new height one picture later.
- Magic Shield and Counter Burst cost what the *chosen* spell costs at the shield's level (`0x443cb0`); the companion's Leap only staggers
  (`0x460420`); a held bowgun keeps the target it began the shot with (`0x4488c0`); Ice Blast's hit rate is Hell Fire's row (`0x43b3f0`).

**Sounds**
- The spin (`0x437910`) plays the weapon's swing every 8 ticks; its blows fall every 6. An enemy's shot that hits the player plays the shot's clip (7).
- Dropping the held item is silent, the sound is the landing's (no caller asks `0x466110` for kind 2). The companion's Explosion
  plays clip `0x2d` twice, as the Leap. The chat box opens with clip `0x3a`.

**Texts**
- The exit question, the title question and "Now saving the data " are centred with their trailing blanks (36, 36 and 20 characters).

- An area's name keeps its line breaks: `SETCOMPASSES` copies the message whole, and the text goes down 13 px a line (12 of the cell + 1),
  each of the two copies faded by itself ("Remains of Reincarnation," / "Big Hall Entrance"). OpenSF cut it at the first break. The map
  window's title box counts the breaks in its width. A label's box includes both its corners, its text stands at `(0, 0)` and `(1, 1)`.

**What a frame draws where**
- **Every screen object has one position, the drawn one.** A body drawn `(-10, +10)` off its spot is sorted, culled and tested for the
  see-through box from there (OpenSF: `scene_item_geom`, `a->x + a->dx`). The companion's note above ("sorting ... use the spot") is wrong for the drawing.
- The world texts `0x417b10` places (labels, name tags, balloons, a portal owner's name) are measured from the player's spot, not from the
  camera: an earthquake shakes the scene and not them.
- The compass, the area's name and a falling item are drawn first and stepped after, so the first picture shows step 0 (`0x4121e0`, `0x458930`).
- A dropped item of rarity 3 has a halo (`0x458ba2`): Status pattern `0x44`, added, 0..1000..100 per mille over 20 ticks, sorted at a point 20
  units past the item.
- The HP bar follows a negative HP down (a blow that kills leaves the bar's end where the number says). The tag of the Enemy Hole stands at its scenery.
- The other players' name tag stands at their feet on black, with no frame, and is the last choice of the pointer.
- The steam of a trap's jet (`0x42a300` kind 2) hurts without a burst: the record's effect word is -1; the roll for it is still made.

**Found by comparing the player's pose tick by tick** (`look/pose.py`, and shots searched over 120 frames)
- A stagger (`0x435870`) draws `t * length / time` and then counts, and its last tick draws the chart's last frame. OpenSF counted first, so
  the whole pose ran one tick ahead and the last frame never showed. The companion's was right.
- The use of a scenery object (`0x44943f`) writes the idle state as the last state, so a walk that ends in it does not restart the counter: the
  idle pose goes on from the walk's count (`0x434ef0`). Talks, pick-ups and plain walks restart it.
- The mouse pick keeps **one screen object an actor**, the first of the block with a pixel in the box (`SetDisplayObject` `0x10006350`). The layers
  of a character stand there hindmost first, so it is the hindmost layer that touches the box, and "under the cursor's own point"
  (`CheckDisplayObject` `0x100050f0`) is asked of that layer alone. OpenSF asked all of them, and of two bodies the other one could light up.

**What is left, all of it explained**: the last draw of a run that ends in the middle of a tick (the recorder stops); the full-screen
picture scene (`visual`) and three shots taken late (`idle_fast` q01, `osx_consdata` c00, `w01040000_0` a02, equal to OpenSF's pictures 10, 12 and 15 ticks on); the "OpenSF Options" button on the ESC window, which is OpenSF's.
