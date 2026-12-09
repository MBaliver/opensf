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
* Character files reserve the first half of their patterns as empty slots (guess: a second direction set or palette variant).

## Still to map

`.Caf` (`CHRAnimation`, read by `RKC_RPGSCRN.dll`), `.Map`, `Map/Ground/*.Gnd`,
`Map/Object/*.Obl`, `*.Lst`, `*.Mct`, `*.Scs`, scenario scripts, `.Ssv` saves.
