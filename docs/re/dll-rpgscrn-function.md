# RE round 5: `RKC_RPGSCRN.dll` (the world screen) and `RK_FUNCTION.dll` (utilities)

Source: Ghidra decomp `decomp/RKC_RPGSCRN.dll.c` and `RK_FUNCTION.dll.c`, with `objdump -d` of the shipped DLLs
for the call that builds the actor position in `CHARANIMBLOCK::SetPacket` (0x10002440..0x1000255f). Read
2026-12-10. `confirmed` = read in the function; `guess` = inferred; `not traced` = named from its shape only.
The shipped data was scanned where a claim depends on it (229,900 `.Obl` objects, all 170 `.Caf` files).
Where OpenSF differs: `dll-rpgscrn-function-divergences.md` (same folder). The exe side of the draw (the
frame function at `0x403..`, the camera, the darkness) is in `r3b-world-effects.md` and `r4-effects-tick.md`.

Addresses are the DLL's image addresses (`0x1000xxxx`). Class names are the decompiler's.

Contents: 1 structs, 2 coordinates, 3 map load, 4 ground layer, 5 object lists, 6 draw lists and the sort,
7 drawing one object, 8 the .Caf animation table, 9 `RK_FUNCTION`, 10 the C runtime rows.

---

## 1. Structs (all confirmed from the constructors and the field uses)

**`RKC_RPGSCRN`** (0x2c bytes, the "screen"; the exe keeps one in `DAT_00482d14`)

| off | field |
|---|---|
| +0x00 | the pattern store (`RKC_UPDIB`) every block draws through |
| +0x04 | head of the list of object blocks (`OBJECTBLOCK`, linked through +0x08/+0x0c) |
| +0x08 | head of the list of ground blocks (`GROUNDBLOCK`, linked through +0x34/+0x38) |
| +0x0c | the charanim table (`CHARANIMBLOCK`, 0xc bytes: host +0, count +4, array of `CHARANIM*` +8) |
| +0x18, +0x1c, +0x20 | base x, y, z = **15, 10, 10** (constructor; nothing in the exe calls `SetBaseParam`) |
| +0x28 | shadow translucency flag, 1 (the exe sets it from an option; see 7) |

**`OBJECT`** (0x40 bytes, one drawable thing: a map object, a character layer, a spell piece)

| off | type | field (constructor value) |
|---|---|---|
| +0x00 | ptr | host screen |
| +0x04, +0x08 | i32 | world x, y |
| +0x0c | i32 | "character no": an id used only to de-duplicate picks (-1) |
| +0x10 | i16 | pattern store slot (0; a negative slot draws nothing) |
| +0x14 | i32 | pattern index (0) |
| +0x18 | i16 | palette (-1 = the pattern's own) |
| +0x1a | i16 | opacity per mille (1000) |
| +0x1c | u16 | status bits (0) |
| +0x1e | i16 | height (0) |
| +0x20, +0x22, +0x24 | i16 | red, green, blue strength per mille (1000) |
| +0x28..+0x34 | i32 x4 | rect left, top, right, bottom in world units (0): the sort and judgement box |
| +0x38, +0x3c | ptr | previous, next in its block |

**`OBJECTBLOCK`** (0x10 bytes): host +0, head +4, links +8/+0xc. **`OBJECTDISP`** (draw list): host +0, head +4;
its cell (`OBJECTDISPCELL`, 0x14 bytes) is: +0 u16 copy of the layer bits, +4 own opacity (1000), +8 `OBJECT*`,
+0x10 next.

**`GROUNDBLOCK`** (0x3c bytes)

| off | field (constructor) |
|---|---|
| +0x00 | host screen |
| +0x04, +0x08 | grid width, height in chips (0) |
| +0x0c, +0x10 | chip width, height in px (0x40, 0x40) |
| +0x14 | row pointer table of the chip grid; a chip is **6 bytes: u16 plane0 (+0), u16 slot (+2), u16 pattern (+4)** |
| +0x18, +0x1c | map magnification x, y in percent (0x10, 0x10; the files say 160) |
| +0x20, +0x24 | judge grid width, height |
| +0x28, +0x2c | judge grid origin x0, y0 (the judge offset) |
| +0x30 | row pointer table of the judge grid (u16) |
| +0x34, +0x38 | links |

**`CHARANIM`** (0x18, one `.Caf` loaded): +4 trailer int 1, +8 the pattern store slot given at load, +0xc trailer
int 2, +0x10 animation count, +0x14 array of `CHARANIMCHART*`. **`CHARANIMCHART`** (0x60, one animation): +0
i16 status, +4 + 4f layer count of facing f (f = 0..8), +0x28 + 4f layer array of facing f (8-byte
`CELLBLOCK`: count +0, cell array +4), +0x4c + 2f the frame count of facing f (i16). **`CHARANIMCELL`** (0xc): +0
i16 status, +2 i16 priority, +4 i16 opacity, +8 i32 pattern.

---

## 2. Coordinates (confirmed)

All integer, C division (truncation toward zero), `base` = the screen's +0x18/+0x1c/+0x20.

* `CalcRealPos` (`0x10001600`): `px = ((x - y) * base_x) / 100`, `py = ((x + y) * base_y) / 100`.
  The sprite lift is `trunc(height * base_z / 100)` and is **subtracted** from `py` (the code multiplies by the
  magic constant for division by -100, so the result is the truncated quotient with the sign flipped).
* `CalcWorldPos` (`0x10001510`): `x = ((base_y*py + base_x*px) * 100) / (2*base_x*base_y)` and
  `y = ((base_y*py - base_x*px) * 100) / (2*base_x*base_y)`, then **`x -= 1` when `base_y*py + base_x*px < 0` and
  `y -= 1` when `base_y*py - base_x*px < 0`**. That is truncation plus one, not a floor: an exactly divisible
  negative numerator ends one cell low. The exe uses this for the mouse (`0x4165d0`, the click pick, calls `CalcWorldPos` right after its pick).
* Judge grid (`GROUNDBLOCK::CalcGroundPos`, `0x10003500`): `a = base_x * mag_x / 100`, `b = base_y * mag_y / 100`
  (integer division first; 15 * 160 / 100 = 24, 10 * 160 / 100 = 16), `jx = (a*py + b*px) / (2ab)`,
  `jy = (a*py - b*px) / (2ab)`. A negative numerator `n` is replaced by `n + 1` before the truncating division and
  the result is then decremented, which is an exact floor (checked: the floor reproduces the judge block size of
  all 165 shipped `.Gnd` files; the `CalcWorldPos` rule above does not). So "(15, 10) is not stored
  in the data" (`formats.md`) is explained: they are the screen's constructor defaults times the map's mag.
  `CalcRealPos` of a judge cell (`0x10003580`) is `((jx - jy) * a, (jx + jy) * b)` (no division by 100).
* The judge grid's size: `CalcAreaJudgeFromMap` (`0x10004b00`) maps the four map corners
  (0,0), (W,0), (0,H), (W,H) with W = chip_w * grid_w, H = chip_h * grid_h; origin x0 = jx(0,0) - 1,
  y0 = jy(W,0) - 1; width = jx(W,H) - jx(0,0) + 2, height = jy(0,H) - jy(W,0) + 2. This is what `formats.md`
  already says; the code confirms it.
* **Scroll.** The screen has no camera. Every draw call receives the scroll (the map pixel at the view's
  top-left) from the exe and subtracts it. The exe computes the scroll as the player's pixel minus (320, 240)
  (minus (160, 240) with a half-screen window open) with no clamp to the map (`r4-effects-tick.md` 17).

---

## 3. Loading a map (confirmed)

**`ReadMapFile(path, ground_no, object_no, slot_base, flag_copy, flags)`** (`0x10002790`). The exe calls it with
`ground_no` / `object_no` = the indexes of the map's own ground and object blocks, `slot_base = 7000` and
`flags = 0xb` (ground 1, object 2, patterns 8).

1. Opens `path`, reads 16 bytes; the first 15 bytes must equal `MAPED_FILE v000` (a NUL-terminated compare), then
   reads **four i32** (`has[0..3]`); any later bytes of the file (the "0x4080" word) are never read.
2. Splits `path` into directory and base name with `RK_CutFilenameFromFullPath` / `RK_AnalyzeFilename`
   (backslash paths) and for layer i = 0..3 builds `dir\<Pattern|Object|Animation|Ground>\<base>.<Lst|Obl|Anm|Gnd>`.
3. A layer is read only when `has[i] != 0` **and** its flag is set: layer 0 needs `flags & 8` (`ReadUpdList`),
   1 needs `flags & 2` (`OBJECTBLOCK::ReadFile` into object list `object_no`, appending = replace mode),
   3 needs `flags & 1` (`GROUNDBLOCK::ReadFile` into ground block `ground_no`). Layer 2 (Animation) is never read.
4. The first layer that fails makes the whole call return 0. There is no recovery: a missing `.Obl` or `.Gnd`
   that the `.Map` announces aborts the map.

**`ReadUpdList(listpath, dir, slot_base, flag)`** (`0x10002c90`), the `.Lst` reader:

* Reads the whole file; walks it byte by byte with `RK_CheckSJIS` (a lead byte skips its trail byte), counts every
  `0x0a`, and turns **every byte below 0x20 into NUL** (so `\r`, `\n` and tabs all end a token).
* The loop runs `count` = number of LF bytes times. Each turn skips NULs, takes the next token, and unless the
  token equals the `?` constant loads `dir\Pattern\<token>` as pattern store slot **`token_index + slot_base`**
  (`RKC_UPDIB::ReadUpd`). Because empty lines vanish in the skip, the slot number is the index of the token, not
  the line number (shipped `.Lst` files have no blank lines, so the two agree). A last line without a final LF is
  never counted and so never loaded.
* A `ReadUpd` failure shows a message box (title constant, text = the path) and fails the whole map load.
* With the flag set (the exe passes 0 for the map) `CreateTemporaryDIB` is called at the end.

**Slot bases.** Ground `ReadFile` and object `ReadFile` add the base to the **i16 slot field of every record**,
including the "none" value: a ground chip with slot 0xFFFF and an `.Obl` record with slot -1 become 6999 with the
exe's base of 7000 (pattern store 6999 is never loaded, so they draw nothing; the 15 chips of `4th_d03` that point
at slot 1023 become 8023, also not loaded). The pattern field of an `.Obl` record is read as **16 bits into a
32-bit field that was zeroed**, so it is unsigned (no shipped object has pattern -1).

---

## 4. The ground layer (confirmed)

* **`.Gnd` read** (`0x10004270`): 16-byte signature `RPGSCRN_GNDv000` (15 chars compared), then six i32 in this
  order: width, height, chip width, chip height, mag x, mag y; each must be >= 0 (zero is accepted). Then `Release`,
  the three values stored, `SetAreaSize(w, h)` (which sizes the judge grid from the corners), then **block A**
  (flag byte 0 = raw, 1 = RCLIB-L as `0x10` header + payload) holding `w*h*6` bytes = three planes of `w*h` u16
  in this order: plane 0 (stored at chip +0), plane 1 (slot, chip +2, base added), plane 2 (pattern, chip +4).
  Then **block B**, `judge_w * judge_h * 2` bytes, row by row into the judge grid. The decoder's output size is
  not compared with the expected size.
* `.Gnd` write (`0x10003b50`) is the mirror (tries RCLIB-L, keeps it only if it shrinks).
* **`SetPacket`** (`0x100035c0`, draws the ground): given the visible map rect `R` (left, top, right, bottom in map
  pixels) it takes chip columns `max(R.left,0)/chip_w .. R.right/chip_w` and rows likewise (a negative bound counts
  as 0; the upper bounds are clamped to `grid - 1`; an empty range returns 0). For every chip whose slot is >= 0 it
  queues pattern `(slot, pattern)` at screen `(col*chip_w - scroll_x, row*chip_h - scroll_y)`, palette -1, opacity
  1000, no tint. When a screen clip rect is passed it first gets the pattern's build rect and skips the chip if the
  rect (moved to its screen spot) lies wholly outside the clip. Rows are drawn top to bottom, columns left to right;
  there is no overlap between chips, so the order is not visible.
* `GetGroundRect` (`0x100038d0`): the bounding box, in judge cells, of a pixel rect (corners through
  `CalcGroundPos`), grown by one cell on every side, optionally clamped to `[origin, origin + size - 1]`.
* `GetJudge` (`0x100034b0`) tests its x against the **chip grid's** width and y against the chip grid's height
  (`+4`, `+8`), not the judge grid's (`+0x20`, `+0x24`); the exe never calls it (checked 2026-12-11: no `GetJudge` call in the exe decompile; it keeps its own judge reads, see `r3b`).

---

## 5. Object lists (confirmed)

* `.Obl` read (`0x100060d0`): signature `RPGSCRN_OBJv` (12 chars) + three digits = version (parsed by the CRT
  `atol`, so any digits are accepted; `> 0` means "has tint"). `count` i32 (negative fails). Per object, appended
  in file order: x, y (8 bytes), slot (i16, `+ slot_base`), pattern (i16 into the zeroed i32), palette, opacity,
  status, height (i16 each), then **only when version > 0** red, green, blue (i16 each), then the rect (16 bytes).
  When the caller also passes a draw list it is released and filled with one cell per object (file order).
  `flag = 1` appends to the block, otherwise the block is emptied first.
* `Insert(n)` links a new object at index n, `Delete(n)` frees it; the lists are singly walked (O(n) `Get`), so
  nothing here sorts or hashes. `GetFromCharacterNo` is a linear search for the first matching id.
* **`SetDisplayObject(list, rect, sort)`** (`0x10005a00`): for every object with slot >= 0 whose pattern exists and
  whose build rect is non-empty, queues it when
  `build.left + px < rect.right` and `rect.left <= build.left + build.w - 1 + px` and
  `build.top - lift + py < rect.bottom` and `rect.top <= build.top + build.h - 1 - lift + py`
  (`px, py` from `CalcRealPos`, `lift` = `height * base_z / 100`). `sort = 1` uses `InsertSort`, else the cell is
  pushed at the head.
* `SetShadowObject` (`0x10005b60`): the same test for objects with status bit 8, using pattern store slot + 1
  (it must be of type 4, the shadow type), the shadow pattern's build rect, **no lift**.
* `SetJudgementObject` (`0x10005cb0`): queues by the object's world rect instead of its sprite; flags: only
  objects with status bit 1 (when asked), and skip objects with status bits 1 and 2 together when asked.
* **`SetDisplayObject` pick form** (`0x10006350`, 9 arguments, called by the exe's click handler `0x4165d0` for mouse picking, with the cursor box as the rect):
  for a screen rect it queues every object that has a **non-transparent pixel** inside the rect: each pattern part
  (1, 4 or 8 bits per pixel; rows are DIB rows, bottom-up, padded to 4 bytes) is read at the part's position. With
  the de-duplicate flag off it skips an object whose id (+0xc) is already in the list. `CheckDisplayObject`
  (`0x100050f0`) is the single-point version (bounding box when its third argument is not 1).
* `CheckClip(rect, with_shadow)` (`0x100055e0`) is the overlap test used when a character is queued.

---

## 6. Draw lists and the sort (confirmed)

**Layer class** of an object, from its status: 3 if bit 0x20, else 2 if bit 0x80, else 1 if bit 0x100, else 0.

**`InsertSort(pos, rect, status, height)`** (`0x10006a40`): key = `((x + rect.left) + (y + rect.top)) * base_y / 100`
(truncated; this is `CalcRealPos`'s y of the top-left corner of the rect). It walks the list from the head and
stops at the first cell whose class is **higher** than the new class, or whose class is equal and whose own key is
**strictly greater** than the new key; the new cell goes before it. So the pre-order is class ascending, key
ascending, ties in insertion order (new after old). The `height` argument is not used.

**`SortDisplayObject`** (`0x10006d00`), the second pass, run by the exe on both the shadow list and the object
list right after filling them:

```
for i = 0 .. n-1:
    for j = i .. n-1:                     # candidate c = list[j]
        blocked = false
        for every cell d in list[i..n-1], d != c:
            if class(d) == class(c):
                if d.x+d.l < c.x+c.r and d.y+d.t < c.y+c.b and (d.x+d.r < c.x+c.r or d.y+d.b < c.y+c.b): blocked
            else if class(c) < class(d): blocked          # a higher class always goes first
        if not blocked: move c to position i; break
    # when every candidate is blocked (a cycle) nothing moves and i advances
```

(`l, t, r, b` = the object's rect +0x28..+0x34.) Consequences: the **final order is class 3, 2, 1, 0**
(0x20 objects first, then 0x80, 0x100, then everything else), and inside a class the first unblocked candidate in
the pre-order wins, so the key order is only the tie-break. The rule is O(n^3) and has no tolerance.
A cycle leaves the list as the previous steps made it.

**`SetPacket(vsblock, vscreen, scroll_x, scroll_y, shadow, mask)`** (`0x10006b30`) walks the list in order and draws
a cell when `(status & 0x1a0) == 0 and mask & 1`, or `status & 0x20 and mask & 2`, or `status & 0x80 and mask & 4`,
or `status & 0x100 and mask & 8`. Each draw is `OBJECT::SetPacket` with the cell's own opacity as the multiplier.
The exe's frame draw (`0x4030f0`, confirmed by its calls) is: ground; shadows of both object lists (map objects
and the per-frame dynamic list) into one list; sort; the display objects of both lists into another; sort; then
`SetPacket(shadows, mask 0xe)`, `SetPacket(objects, 0xe)`, `SetPacket(shadows, 1)`, `SetPacket(objects, 1)`: the
four passes of `formats.md`. The dynamic list is double-buffered: the draw reads the frame object's current dynamic list (`param_1[3].right`, filled by
this frame's world tick) and, after drawing, swaps it with the spare (`param_1[3].bottom`) and empties the new
current one. The list just drawn therefore stays available until the next swap. The click pick `0x4165d0` does **not** read it (confirmed 2026-12-11): it builds its own list at click time with `OBJECTBLOCK::SetDisplayObject` from the object block, sorts it and tests the cursor with `CheckDisplayObject`, then keeps the result in the exe's own `OBJECTDISP` at `+0xa758` of the game object.

`InsertSortObjectNo` (`0x10006c90`) orders cells by the object's index in its block instead (and refuses
duplicates); `CheckExistStatus` asks whether any listed object has one of the given status bits.

---

## 7. Drawing one object (confirmed)

**`OBJECT::SetPacket(vsblock, vscreen, scroll_x, scroll_y, shadow, cell_opacity, pos*)`** (`0x10004e40`):

* A negative slot returns success without drawing. Without `pos`: `(sx, sy) = CalcRealPos(x, y)`; for a sprite
  `sy -= lift` (trunc(height * base_z / 100)); for a shadow no lift. With `pos` (the charanim path) `(sx, sy)` is
  `pos` as given: no lift, no world conversion.
* Packet position = `(sx - scroll_x, sy - scroll_y)`.
* **Sprite** (shadow = 0): pattern store slot = object slot, pattern = object pattern, palette = object palette;
  opacity = `trunc(obj.trans * cell_opacity / 1000)`; tint = the object's R, G, B. Packet flags from the status:
  `0x200` -> 4, `0x10` -> 2 (the additive blend), `0x04` -> 8, `0x4000` -> 0x2000.
* **Shadow** (shadow = 1): slot **+ 1**, palette -1, opacity **500 when the screen's shadow flag (+0x28) is 1,
  otherwise 1000**, tint 1000/1000/1000, flags only `0x200` -> 4.
* The shadow flag comes from the exe: `0x41d3f0` (game setup) sets it from the game object's `+0xa73c`, `0x4103c0`
  re-sets it from `DAT_0048d530` (the option), and the title setup `0x420c40` sets it to 1.
* The additive/other packet flags matter only for characters and effects: none of the 229,900 shipped `.Obl`
  objects has status 0x10, 0x04, 0x200 or 0x4000, a palette, a height or an opacity other than 1000.
  What they do use: 0x08 (224,614), 0x2000 (23,888), 0x20 (7,564), 0x01 (4,107), 0x02 (1,157); 381 have slot -1.

---

## 8. `.Caf` animations: `CHARANIM` and `CHARANIMBLOCK`

**`ReadCafFile(path, slot)`** (`0x10001790`, confirmed): signature `CHRAnimation` (12 chars) + 3 digits (version `v`),
then i32 animation count `n`, then per animation: i16 status; for facing f = 0..8: i32 layer count, i16 frame count (always read), then per layer i32 cell count and per
cell i16 status, i16 opacity, pattern (`v < 2`: i16 sign-extended, else i32), i16 priority. If `v != 0` two trailing
i32 (trailer 1 at +4, 2 at +0xc); else +4 is 0. `slot` is remembered at +8 (the pattern store slot of the `.Njp`).
This is the layout `formats.md` gives; the scan of all 170 shipped files found 3149 non-empty facings, and in every
one the frame count equals the longest layer.

**The table** (`CHARANIMBLOCK`): `CreateIndex(n, screen)` makes `n` empty `CHARANIM` slots (the exe asks for 5000
in the game, 10 on the title/select screens). `GetMaxPartsCount*` is the largest layer count (a size hint).

**Choosing the cells of a frame** (`SetObject` `0x10001e50`, `SetPacket` `0x10002260`, same logic):

1. Animation `a` = table slot -> `CHARANIM` -> chart `a`; layer count `L` = chart's layer count of facing `f`.
2. **If the animation's status bit 0 is set and the facing's frame count `m != 0`, the frame is `frame % m`.**
   Otherwise the frame is used as is (a frame past a layer's cell count simply skips that layer: no clamp).
3. For each layer index `i` in `0..L-1` (in order): take cell `frame` of the layer; skip it if the optional
   visibility array is given and `vis[i] != 1`. **Put it into bucket `cell.priority`** of a table of `L` entries
   that was zeroed beforehand and remember `i`. Two layers with the same priority in a frame: the later layer
   index overwrites the earlier one; a priority `>= L` lands in an entry that is never visited. (In every shipped
   `.Caf`, in every frame, the priorities are unique and lie in `0..L-1`, so neither case occurs.)
4. **Buckets are drawn from `L-1` down to 0**: a higher priority number is drawn first (behind), 0 is on top.
   `SetPacket` runs two loops over the buckets. Loop 1 draws, as a shadow (pattern store slot + 1), every cell whose
   status (cell status | the caller's extra bits) has bit 8. Loop 2 draws every cell as a sprite and **does not test
   bit 8**: the shadow layer's cell is drawn again from the main store, where its pattern number lands on one of the
   empty placeholder patterns that `formats.md` describes (the first N patterns of a character `.Njp` are empty,
   N = the shadow count), so nothing shows. The shadow loop comes first, so shadows are always under every sprite of
   the same actor.
5. The object built for a cell: pattern = cell pattern, slot = `CHARANIM.+8` (shadow: +1 via the shadow flag),
   palette -1 (`SetPacket`; **`SetObject` instead uses `trailer2 * animation + bucket` when trailer 1 is non-zero,
   else -1**), opacity `trunc(cell.opacity * trans / 1000)`, status = cell status | caller bits, height = the
   caller's height (`SetObject` only; `SetPacket` draws at a screen position with height 0).
6. Tint (`SetObject`): `layer_tint[i] * actor_tint / 1000` per channel (short truncation), arrays optional (then
   1000); `SetPacket` copies `layer_tint[i]` unscaled.
7. `SetObject` also: with a clip rect, a layer is skipped unless `CheckClip` passes; each created object gets the
   caller's id (+0xc) and, when given, the caller's rect, else a zero rect; it is **inserted at the head** of the
   object list, so the list ends up in reverse order of the loop. Returns the last object created.

---

## 9. `RK_FUNCTION.dll`

The exported helpers are tagged `library` by the catalog's name rule (`RK_` prefix); those that matter to the game
are documented here. The DLL's C runtime half (stdio, heap, locale, float formatting, startup) is the same MSVC 6
library as in the other DLLs.

* **`RK_CheckSJIS(b)`** (`0x10004ce0`): returns 1 for `0x80..0x9f` and `0xe0..0xff`, 0 for `0x00..0x7f` and
  `0xa0..0xdf`. So 0x80, 0xa0 is a single byte, 0x80 and 0xfd..0xff count as lead bytes. Every path function below
  walks strings with it (a lead byte skips the next byte).
* **`RK_LzDecodeMemoryToMemory(in, inlen, &out, &hdr)`** (`0x10004960`): returns -1 when `inlen < 0x11`, 0 when the
  first seven characters are not `RCLIB-L`; copies the 16-byte header (size at +8, packed size at +12), allocates
  `GlobalAlloc(0, size)` (not zeroed), zeroes a 4 KiB ring, write position **0xFEE**, and decodes until the input
  is exhausted (it does not use the packed-size field and does not stop at `size`). Tokens: a flag byte read MSB
  first; bit 0 = literal; bit 1 = two bytes `b0, b1`: source = `b0 | (b1 & 0xf0) << 4` (ring index), length
  `(b1 & 0x0f) + 3`; every output byte is also written to the ring at the write position. Returns 1.
  A group cut short by the end of input stops cleanly.
* **`RK_LzEncodeMemoryToMemory`** (`0x10003d80`) with `FUN_10003310` / `FUN_10003430` (insert/delete in the
  binary-tree match finder, nil = 0x1000, longest match 18, window 4096): the matching encoder. The map writers keep
  the encoded block only when it is smaller than the input (flag byte 1 + `0x10` header + payload, else flag 0 +
  raw bytes).
* **Huffman** (`RK_Huffman*`, `FUN_10001660..10001b50`, `RK_WriteBitFile`): a byte-wise static Huffman coder
  (256 nodes of 16 bytes, counts, bubble-sorted descending, merge the two smallest, left 0 / right 1) with a
  `.Huf`-style header. No shipped file uses it and the game never calls it (confirmed 2026-12-11: no exe or sibling DLL reference to any `RK_Huffman*` / `RK_WriteBitFile`).
* **Strings**: `RK_StringsCompare(a, b, _, nocase)` (`0x10004d00`) compares byte by byte, a Shift-JIS pair as a
  unit (the compare is signed `char`), optional ASCII case folding (`A..Z` only), returns -1/0/1, and 1 as soon as
  `b` ends first. `RK_CheckStringSJIS(s, n)`, `RK_StringCopyNumber(src, dst, n)` (never splits a pair, pads with
  spaces when `src` is short), `RK_DeleteTabSpaceString(s, mode)` (0 front, 1 back, 2 both; space and tab),
  `RK_MesDefineCheck/Cut/Set` (surrounding double quotes), `RK_StringsCopyAuto` (free, alloc, copy).
* **Paths** (backslash only, Shift-JIS aware): `RK_AnalyzeFilename(path, base, ext)` splits at the **last** dot
  (`.`/`..` are all base); `RK_SetLastRoot` adds a trailing `\` when missing (an empty path becomes a constant),
  `RK_CutLastRoot` removes it, `RK_CheckLastRoot` tests it; `RK_CutFilenameFromFullPath` truncates at the last `\`
  (leaving the directory), `RK_CutDirectoryFromFullPath` keeps what follows it. `RK_SetAbsoluteDirNameLayer` and
  `RK_FilenameCompareWildCard` (a `?` / `*` pattern match on base and extension separately, names must both have or both lack a dot) are never called by the game (confirmed 2026-12-11).
* **Files**: `RK_CheckFileExist(path, finddata*)` cuts a trailing `\` then `FindFirstFileA`;
  `RK_CheckDriveEffective(c)` tests the `GetLogicalDrives` bit; `RK_GetFileLastWrite` / `RK_SetFileLastWrite`
  convert between the file time and local `SYSTEMTIME`; `RK_SystemTimeCompare` compares year, month, day, hour,
  minute, second, millisecond (skipping day-of-week) and returns -1/0/1. `RK_SelectFilename/Directory` are the
  Win32 open/folder dialogs; the game never calls them (confirmed 2026-12-11). The only `RK_` functions the exe and its sibling DLLs call are `RK_CheckSJIS`, `RK_CheckStringSJIS`, `RK_Lz{En,De}codeMemoryToMemory`, `RK_SetLastRoot`, `RK_CheckFileExist`, `RK_CheckFilesExist` / `RK_ReleaseFilesExist`, `RK_DeleteTabSpaceString`, `RK_CutFilenameFromFullPath`, `RK_CutDirectoryFromFullPath` and `RK_AnalyzeFilename`.
* No random, angle or distance helper lives in this DLL: the exe has its own (`0x413ec0` facing, the 3600-circle
  tables in `r4-effects-tick.md` 1.2).

---

## 10. The C runtime rows

Every `FUN_` row of `RKC_RPGSCRN.dll` from `0x10006f1a` on (95 rows) and of `RK_FUNCTION.dll` from `0x100058cc`
(about 110 rows) is MSVC 6 runtime: SEH/C++ exception dispatch, the vector constructor iterators, `atol`
(`FUN_10007389/10007414` is what parses the three version digits of `.Obl` and `.Caf`), the stack probe, heap
(`free`, small-block heap, `VirtualAlloc` regions), per-thread data, stdio, locale and float formatting. They are
tagged `library` in the catalog with a one-line category; none of them holds a game rule.
