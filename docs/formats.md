# ShadowFlare data formats

Notes from reading the original engine (`RK_FUNCTION.dll`, `RKC_UPDIB.dll`)
and checking against the shipped files. All integers are little-endian.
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
    [UnitePatData] 0xA8 bytes, unknown
    [v>0] i32 default palette
    entry[nentries]:
        i32 a          unknown, 0 in every file seen
        i32 part       index, or out of range for "nothing"
        i32 x, y       offset of the part's top-left from the anchor
        i32 b, c, d    unknown; c = d = 1000 everywhere seen (guess: scale per mille)
i32 npalettes
palette[npalettes]: 256 × {u8 r, g, b, unused}
[v>1] name[npatterns]: i32 len, char[len]   (optional trailer)
```

* Pixel rows are stored **bottom-up** (Windows DIB order).
* 4 bpp: high nibble is the left pixel; the value indexes the first 16 palette entries.
* 1 bpp (shadows): MSB is the left pixel; 1 = shadow.
* Palette index 0 is transparent.
* The anchor is the character's feet for sprites, the top-left for map tiles.
* Character `.Njp` files start with empty slots, one per shadow pattern (see `.Caf` below).

## Animation tables, `.Caf` (confirmed)

Signature `CHRAnimation` + three-digit version + NUL (16 bytes). All 170
shipped files are version 2 and parse to the last byte.

```
i32 nanims
anim[nanims]:
    i16 status            guess: 1 = loops (idle/walk), 0 = plays once
    chart[9]:             one per facing; the 9th is empty in every file seen
        i32 nlayers
        i16 frames        frame count of the chart
        layer[nlayers]:
            i32 ncells
            cell[ncells]: one per frame
                i16 status    bit flags, see below
                i16 trans     opacity per mille when bit 16 is set
                [v<2] i16 / [v>=2] i32 object   pattern index
                i16 priority  layer order (guess: ascending = drawn later)
[v>0] i32 extra[2]        unknown (enemy 0: 0, 2)
```

Cell status bits:

| Bit | Meaning |
|---|---|
| 8 | shadow: `object` indexes the `.Sdw` file, not the `.Njp` |
| 16 | translucent effect layer (slash trails), opacity = `trans` |
| 64 | marks one frame in attacks (guess: hit or sound cue) |

* Sprite patterns in a `.Njp` are numbered after the shadow patterns: the
  first N entries of the `.Njp` are empty placeholders, N = shadow count.
* Frame timing is not in the file; the engine's tick rate is still to find.
* Facing order of the 8 charts is still to pin down against the original.

## Maps (confirmed for `.Map`, `.Lst`, `.Gnd`)

A map is named by its base name (`3rd_1-1`). All 165 shipped maps load.

### `Map/<name>.Map`

```
char[16] "MAPED_FILE v000\x1a"
i32 has[4]    Pattern, Object, Animation, Ground: 1 if that layer exists
i32           unknown (0x4080 in 3rd_1-1)
```

Each layer lives in `Map/<Layer>/<name>.<ext>`:
`Pattern/.Lst`, `Object/.Obl`, `Animation/.Anm`, `Ground/.Gnd`.
File names inside the data do not match the files' case; look them up
case-insensitively.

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
                      plane 0: unknown (mostly 0)
                      plane 1: .Lst slot (0xFFFF = none)
                      plane 2: pattern index in that file
block judge         judge_w*judge_h u16, walkability
```

A *block* is one flag byte, then the raw bytes (flag 0) or an RCLIB-L
block decoding to them (flag 1).

Chips form a plain rectangular grid: chip (x, y) is drawn with its pattern's
top-left at (x*chip_w, y*chip_h). Only walkability is isometric.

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

Judge values seen in 3rd_1-1: 0 on paths (walkable), 1 on grass borders and
islands (guess: blocked), 3 on lakes (guess: water), and one cell with
0x8000 (a flag bit).

Known data quirk: 15 chips of `4th_d03` point at slot 1023, which does not
exist; they are left undrawn.

## Still to map

`Map/Object/*.Obl`, `Map/Animation/*.Anm`, `*.Mct`, `*.Scs`, scenario scripts,
`.Ssv` saves.
