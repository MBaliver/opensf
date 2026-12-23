# Data formats: the fields `docs/formats.md` still lists as unknown

Round of 2026-12-10. For every field that `docs/formats.md` calls unknown, guess or "not studied", this file
gives the reader (function in `ShadowFlare.exe` or a DLL, with the catalog name where there is one), what the
field controls, the values found in the shipped game folder, and a verdict. Where OpenSF treats a field
differently, see `data-unknowns-divergences.md`. Nothing in `src/` or `docs/formats.md` was changed.

Legend: **confirmed** = read in the code that uses the field (and the data agrees); **confirmed: unread** = the
loader stores the field and nothing in `ShadowFlare.exe` or the DLLs ever reads it back, so the original ignores
it; **guess** = consistent with the code and the data but the consumer was not followed to the end;
**stale** = `formats.md` still says unknown, but a later note (in `formats.md` or in `docs/re/`) or the OpenSF
source already settles it (cited).

Data scans: the shipped folder was parsed with scripts kept outside the repo (all 353 `.Njp`, 131 `.Sdw`,
170 `.Caf`, 165 `.Map/.Gnd/.Obl`, 36 `Scenario.Mct`, `Item.Ibn`, `Table.Tbd`, `Save/0000.Ssv`). Disassembly was
done with `objdump` on `ShadowFlare.exe.orig.bak` (same code as the patched exe) where the decompiler gave up.

## 1. Pattern files (`.Njp`, `.Sdw`)

Shipped: 342 `NJudgeUniPat` v3, 11 v2, 124 `ShadowLowPat` v3, 7 v2. **No `UnitePatData` file ships.**
Reader: `RKC_UPDIB_UPD::Read` (`RKC_UPDIB.dll` `0x10002250`, catalog `upd_read`); drawing: `RKC_UPDIB_VSPACKET::Render`
(`0x10003550`, `vspacket_render`).

| Field | Where | Meaning | Reader | Shipped values | Verdict |
|---|---|---|---|---|---|
| `UnitePatData` block, 0xA8 bytes | per pattern, after `rect[4]` | **Read only when the signature is `UnitePatData`** (the map editor's own file kind, flag `local_5c = 1` at `0x10002250`); stored in the pattern's `+8` and never used by the engine. `NJudgeUniPat` and `ShadowLowPat` files do not carry it. | `upd_read` | no shipped file has the signature | confirmed: unread |
| entry `a` | `+0` of the 0x1c entry | **entry flags**: bit 30 (`0x40000000`) mirror the entry in x, bit 31 (`0x80000000`) mirror in y; XORed with the packet's own flags | `vspacket_render` | 0 in 339,189 entries | confirmed |
| entry `b` | `+0xc` | **palette offset** added to the packet's `+8` and handed to the transfer as the palette offset (colour-index shift) | `vspacket_render` | 0 in all | confirmed |
| entry `c`, `d` | `+0x10`, `+0x14` | **x and y scale, per mille** of the part's size (`part.w * c / 1000`), applied before the packet's own scale | `vspacket_render` | 1000 in all | confirmed (was "guess") |
| pattern `+0x1c` | `[v>0] i32 default palette` | palette used when a packet says -1 | `pattern_get_default_palette_no` | n/a | confirmed (already in `formats.md`) |

Entry `a`, `b`, `c`, `d`: 4 settled; the 0xA8 block: 1 settled (as dead data). `docs/re/dll-updib-dib.md` section 2 and 4.3
already carry the same facts; `formats.md` lines 58-64 are the stale ones.

## 2. Animation tables (`.Caf`)

All 170 files are version 2 (`CHRAnimation002`). Reader: `RKC_RPGSCRN_CHARANIM::ReadCafFile` (`RKC_RPGSCRN.dll`
`0x10001790`, `anim_read_caf`); users: `CHARANIMBLOCK::SetObject` (`0x10001e50`) and `SetPacket` (`0x10002260`).

| Field | Meaning | Reader | Shipped values | Verdict |
|---|---|---|---|---|
| animation `status` (i16) | **bit 0 = loop**: with the bit set and the facing's frame count `m != 0`, the frame drawn is `frame % m`; otherwise the frame is used as is (a frame past a layer's cell count just skips that layer). The other 15 bits are not read | `anim_table_set_object`, `anim_table_set_packet` | 0: 491, 1: 182, `-32768` (bit 15): 1 (`Character/OPTION/11000014`, anim 0, bit not read) | confirmed |
| cell `priority` | **bucket**: a cell goes into bucket `priority` of an `L`-entry table; buckets are drawn from `L-1` down to 0, so **a higher number is drawn first (behind)** and 0 is on top. Two cells with the same priority overwrite each other (later layer wins); a priority `>= L` is never drawn | same | in every frame of every file the priorities are unique and lie in `0..L-1` (0 duplicates, 0 out of range) | confirmed |
| trailer `extra[0]` (`+4` of CHARANIM) | `SetObject` only: when non-zero, the palette of each object is `extra[1] * animation + bucket` instead of -1 | `anim_table_set_object` | 0 in 162 files, 1 in 8 | confirmed (2026-12-11: the palette number is the index of a palette in the part's `.Upd` file; `-1` means the pattern's default palette (`RKC_UPDIB` draw at `0x10002d80` callers, DLL packet fields `+0x1c` / `+0x2c`), and a missing palette makes the piece draw nothing. So in those 8 files each layer (priority bucket) of an animation is drawn with its own palette of the sheet, i.e. recoloured parts) |
| trailer `extra[1]` (`+0xc`) | stride of that palette formula | same | 1 (86 files), 2 (45+7), 3 (8), 4 (2), 5, 6, 7 (17), 23, 24 | confirmed |
| cell status `0x20` | not read by the exe's tick code; goes into the screen object's status, where `0x20` is the **underlay layer 3** bit (drawn in the underlay pass, below standing characters). Present on layer cells of the player's `Player/Male` anim 4 (the fall), enemy 00000000 anim 3, companion 00000001 anim 7, options 11000023/11000024 anim 0 | `anim_table_set_object` (status = cell status OR caller bits); draw passes `objectdisp` | 146 cells (+33 with bit 8) | confirmed (2026-12-11: `OBJECTDISP::SetPacket` `0x10006b30` draws an object whose status has `0x20`, `0x80` or `0x100` only in the passes with mask `0xe`, which the exe runs first (`0x4030f0`: shadow list and object list with mask `0xe`, then both with mask 1), and skips it in the two normal passes (mask 1 needs `status & 0x1a0 == 0`). The three bits are not drawn as separate sub-passes: all three share the one underlay pass, in the sorted order of the list. The look in a real window was not captured) |
| cell status `0x100` | the same, **underlay layer 1** (`flags & 0x01A0` pass). On layer 0 and other layers of **anim 3 of every enemy** (the death animation; formats.md:957 "anim 3, chart 8") | same | 347 cells (+44, +4 with other bits), 25 files | confirmed, same as `0x20` (one shared underlay pass below every standing object) |
| cell status `0x400`, `0x800`, `0x1000` | sound slot 0, 1, 2 of the cell crossed this tick (`0x45a2a0` for enemies; the companion's attack uses `0x400` for clip 0x5f) | `0x45a2a0` | cells `0x408`: 97, `0x808`: 66, `0x400`: 1; no `0x1000` in the shipped data | stale: `dll-ai-script.md`, `r2-enemies-objects.md:174` settle it |
| cell status `0x40` | the blow (layer 0) | player blows, `0x45a2f0` | 169+170 | already confirmed in `formats.md` |
| cell status `0x10`, `0x08` | additive blend / shadow | `OBJECT::SetPacket`, `SetPacket` | | already confirmed |
| cell `trans` | opacity per mille, multiplied into the object's opacity (`obj.trans * cell.opacity / 1000`). Not restricted to bit 16: cells without bit 16 carry 800 (509) and 700 (101) too and the engine multiplies them all the same | `obj_set_packet` | 1000 mostly | confirmed (formats.md says "when bit 16 is set": narrower than the code) |

Settled in this section: `status`, `priority`, `extra[0]`, `extra[1]`, bits `0x20`, `0x100`, `0x400/0x800/0x1000`, `trans`: 8.
Frame timing and the facing order are outside this round.

## 3. `.Map`, `.Lst`, `.Gnd`

| Field | Where | Meaning | Reader | Shipped values | Verdict |
|---|---|---|---|---|---|
| `.Map` trailing `i32` | after `has[4]`, offset 32 | **never read**: `RKC_RPGSCRN::ReadMapFile` (`0x10002790`, `screen_read_map_file`) reads the 16-byte signature and the four `has` ints and stops. The value looks like an editor `COLORREF` (0x00BBGGRR): 0x3F3F3F, 0xFFFFFF, 0x4080, 0x2B55, 0x808080, 0x80C0 | `screen_read_map_file` | 6 distinct values over 165 maps | confirmed: unread |
| `.Gnd` plane 0 | first `u16` of each 6-byte chip | **never read in play**: `GROUNDBLOCK::SetPacket` (`0x100035c0`, draw) tests only the slot word (`>= 0`) and the pattern word; `ShadowFlare.exe` never calls `GROUNDBLOCK::Get`/`GetArea` for chips (its `GetArea*` calls are the judge grid and `GetAreaSize`). The shipped values are 0 (5,362,125 cells) and `0x8000` (167,857 cells; whole 200x200 maps such as `3rd_4-3`, `3rd_4-5`) | `ground_set_packet`, exe grep | 0, 32768 | confirmed: unread (editor flag) |
| `.Gnd` judge bit 0 (`& 1`) | judge grid `u16` | **blocks walking and ground-level missiles** | `0x4145b0` (area free), `0x414990` (swept move): `attr & 1` | 0 (29.0 M), 1 (15.5 M), 3 (0.92 M), 32768/32769/32771 | confirmed |
| judge bit 1 (`& 2`) | | **conditional**: in `mode == 1` calls a cell with bit 1 does not block (a cell is skipped when `mode == 1 && (attr & 2)`); projectiles pass it too. So **3 = lake: blocks walkers, not missiles/mode-1 tests**; 1 = solid for all; **2 alone** (1,589 cells) blocks nothing | same | | confirmed (was "guess: water") |
| judge bit 15 (`0x8000`) | | **never tested**: both consumers read `& 1` and `& 2` only. Appears with 0/1/3 on 1,493 + 90,959 + 609 cells; an editor mark | `0x4145b0`, `0x414990` | | confirmed: unread |
| `.Gnd` chip size `72x48` | header | the 42 maps with 72-pixel chips are drawn with that width (`chip_w` from the file) | `ground_read_file` | 123 maps 64x48, 42 maps 72x48 | confirmed |

Settled: 5 (`.Map` int, plane 0, judge bit 0, 1, 15). `.Lst`: nothing unknown.

## 4. `.Obl`

Nothing is left unknown in the record (`slot`, `pattern`, `palette`, `trans`, `flags`, `height`, `tint`, `rect` are all
confirmed in `formats.md`). The two names the task listed, `partner_use` and `status_bits`, are **`Scenario.Mct`** fields, see section 5.
Note the status bits `0x04` (multiply), `0x10` (additive), `0x200` (no clip), `0x4000` (grey) are mapped by
`OBJECT::SetPacket` and appear in no shipped `.Obl` (`dll-rpgscrn-function.md` section 7).

## 5. `Scenario.Mct`

Loader: `ShadowFlare.exe` `0x427b50` (`map_load_mct`, read with `objdump`; the decompiler fails on its 0xc5e4-byte frame).
Values are from all 36 shipped files (2,040 scenery objects, 25 NPCs, 1,794 enemies, 36 files).

| Field | Meaning | Reader | Shipped values | Verdict |
|---|---|---|---|---|
| header `revive_entry` | stored at map slot `+0x64`; no other use found | `0x427b50`, `map_get_64` (`0x427ab0`) | 0 in all | confirmed. Consumers (2026-12-11): the player's fall state `0x435b60`, after tick `0x78` with the local player, warps the player to the map's parent scenario (`+0x60`, `0x466430`) at this entry (player `+0x444`); the save writer `0x44b580` stores the parent id and this entry in the player's `+0x15a4` / `+0x15a8`, and the loader `0x41d970` places the player at that scenario and entry. The accessor `0x427ab0` has only these callers |
| scenery `dir` | stored at object `+0x34` (facing), 8 = none | `0x427b50` | 8 in all 2,040 | confirmed |
| scenery `nflags` + `SHOW, MEAN, EXST` | the three initial net flags `SHOW(c+1e8)`, `MEAN(c+3e8)`, `EXST(c+2e8)` (see the scripts section) | `0x427b50`, script flag table | 3 in all; SHOW 1/0 = 1,121/919, MEAN 1/0 = 547/1,493, EXST 1/0 = 684/1,356 | confirmed |
| scenery `has_layers` | when 1, per-layer mask and tint lists follow (as for characters) | `0x427b50` | 0 in all 2,040 | confirmed (never taken in the shipped data) |
| scenery `light` | object `+0xc0`, the `Dark.njp` part `light + 1` punched into the darkness | `0x41e4f0` darkness pass | -1 (1,913), 1 (113), 4 (12), 3 (2) | confirmed |
| scenery `floor` | object `+0xe0 == 1`: drawn in the underlay layer 2 (`0x80`), never faded | `0x45ddd0`, `0x4032c0` | 0/1: 1,822/218 | confirmed |
| scenery `height` | elevation of the sprite | draw tick | 0 (1,974), 720 (54), 1200 (12) | confirmed |
| scenery `partner_use` (`+0xe8`) | 1 = the companion may operate it | `0x4308c0` path, companion orders | 0/1: 1,954/86 | confirmed (formats.md) |
| scenery `linked_enemy` (`+0xec`) | enemy `14000000 + n` that a click or blow means; -1 none | | -1 (1,992), 30000, 30100 .. 30500 | confirmed (formats.md) |
| scenery **`status_bits`** (`+0xf0`) | **screen-object status word**, `OR 8` at draw (`0x45ddd0`), mapped by `OBJECT::SetPacket`: `0x10` = additive blend, `0x04` = multiply, `0x200` = no clip, `0x4000` = grey, `0x2000` = no occluder fade, `0x20/0x80/0x100` = underlay layers. "16 = another blend mode (guess)" is **additive** | `obj_set_packet` (`0x10004e40`) | 0 (2,028), 16 (12) | confirmed |
| scenery `opacity` | initial `SETCHARTRANS` value, 0..1000; multiplies into the draw | | 1000 (2,022), 0 (18) | confirmed |
| scenery `unused` | not stored | `0x427b50` | 0 in all | confirmed: unread |
| scenery `strength[3]` | R, G, B per mille tint of the sprite | draw tick | 1000 x 3 in all | confirmed |
| name `rgba[4]` (when `name_len > 0`) | **the colour of the name text**: stored at object `+0xbc..+0xbe` (R, G, B) and passed as the text colour of the name in the hover tag (`0x40ee70`, the second `SetStringsPacket`; the first draw, black, is the shadow). The 4th byte (`00`, `cc`, `72`, `77`) is stored at `+0xbf` and no reader was found | `0x427b50`, `0x40ee70` | scenery `80c0e0` only; NPC `e0e0e0` (cc/00), `80c0e0`; enemy `e0e0e0` 1,171+, `80e080` (116), `e08080` (24), `80c0e0` (37) and 9 more | confirmed (colour); alpha byte: unknown |
| `label_y` (after the name) | stored at object `+0x34` (read before the x, y), with the name pointer at `+0x30`; NPC 32..90, enemy 60..120. **Name tag height**: the hover label routine `0x40ee70` draws the name at the object's screen y minus `+0x34`. It is **not** the talk balloon offset: `TALK` (`0x430f80` op 2) takes the balloon's default y offset from `+0xe8` of the speaker, which the NPC class's init (`0x45d120`, vtable `0x476dc0` slot 1) fills from the NPC tail's `t11` (the 10th dword of the block copied to `+0xc4`) | `0x427b50`, `0x40ee70`, `0x430f80`, `0x45d120` | NPC 32..90, enemy 60/70/80/120, scenery 0 | confirmed (2026-12-11) |
| character header `unk[4]` | **`nflags` (3) then `SHOW, MEAN, EXST`** (the same three flags as for scenery). mct.c already reads them that way | `0x427b50` | `3` in all 1,819; enemy SHOW 0 in 24 and EXST 0 in 24 (the model-less trigger enemies), MEAN 1 in all | confirmed (stale in formats.md char_header) |
| NPC tail (48 bytes, 12 `i32`) | `t0` = 1 (class, read first); then the 44-byte block handed to the object's init: `t1` (8..12, mostly 10) , `t2` (20..60, mostly 30), `t3` (0, 20..240, mostly 30), **`t4` = 0 : when 0 the box `t5..t8` is relative to (x, y), else absolute**, `t5..t8` the box (e.g. -124, -156, 125, 154), which the object keeps at `+0xd8..+0xe4` and hands to the walker as the **wander area** (the walker picks random targets inside it, `0x4545cd`); it is not the click-pick box (that comes from the header rect), `t9` / `t10` two 0/1 flags (the object receives `1 - t10` and `t9`), **`t11` = -65 in all 25 NPCs** (the talk balloon's y offset, passed last to the init) | `0x427b50` (disassembly `0x428670..0x428835`) | see left | confirmed (2026-12-11, NPC class tick `0x45d150`, idle `0x45d620`, init `0x45d120`, walker `0x454210` / `0x454310`): the init block lands at object `+0xc4`: `t1` (`+0xc4`) = walk speed, passed as the walker's speed argument; `t2` (`+0xc8`) = number of ticks a wander walk lasts (the walker stops when its step counter `+0x44` equals it); `t3` (`+0xcc`) = idle ticks before a wander walk starts: the NPC starts one when its idle counter (`+0xfc`, counted in the idle state) equals `t3` and it has a non-empty box (`t5..t8`, the wander area); `+0xd0` = `1 - t10`: the wandering branch runs only while it is 1, so `t10 = 1` keeps the NPC standing; `+0xd4` = `t9`: when 1, the NPC turns to face the character that talks to it (handler at `0x45d521`); `t11` = balloon y offset |
| enemy tail (320 bytes, 80 `i32`) | the enemy stat block; named in `formats.md` "Enemy records" (indices 0..79 as in `sf_enemy_decode`). Shipped constants: `t1 = 0`, `t2..t3 = -800`, `t4..t5 = 799`, `t6 = 0`, `t21..t23` (part of the name field, see formats.md) , `t26 = 0`, `t29 = 159`, `t32 = 0`, `t49 = 0`, `t55, t58 = -1`, `t59..t61 = 0`, `t63 = 0`, `t65 = 0`, `t66 = 1`, `t67 = 2`, `t70 = 0`, `t73 = 4`, `t79 = 0`; words 16..23 are the 32-byte AI list name (`formats.md`), so they are not numbers. **Word 0** (group/flag: -1 in 1,589, 1 in 111, 3 in 69, 4 in 21, 0 in 4) and words 46..48 (missile parameters) stay unknown | `0x427b50`, enemy init | | already documented; the constants listed are the unused ones |
| `nitems` | placed items (class 30000000): count, then item records (char header + unused, category, number, min and max gold) | `0x4292d0..0x4293da`, `0x462d30` | 0 in chapter 1's 36; 84 in 12 maps of chapters 2 to 4 | confirmed (2026-12-22) |
| spawn `id, x, y, dir` | stored as `{id, dir (+4), x (+8), y (+0xc)}` in a 16-byte table; `id = entry * 4 + player`; found by `map_find_entry` (`0x427930`) | `0x427b50` | dir 7 (347), 1 (69), 5 (48), 3 (36) | confirmed |
| **tail `i32[0]`** | stored at map slot `+0x2c`, copied to the global `0x48ce7c` at scenario entry (`0x426442`, `0x427482`); **no reader of that global anywhere** | `0x426200` | 0 for the 17 outdoor maps and towns, 1 for the 19 dungeons / towers | confirmed: unread (looks like "indoor / dark map") |
| **tail `i32[1]`** | stored at map slot `+0x70`; no reader found | `0x427b50` | 0 for the two towns and `99000000` (road to the Tower), 1 elsewhere | confirmed: unread (no accessor exists for `+0x70` among the slot accessors `0x427aa0..0x427b30`, and no other code reads it; the editor's name for it cannot be recovered from the exe) |
| **tail `i32[2]`** | stored at map slot `+0x68`, copied to global `0x48d7ec` (`0x426450`, `0x42748a`); **no reader**. The darkness level at game `+0xa9f8` is *not* fed from it | same | 2000 for the 17 outdoor maps and towns, 1000 for the 19 dungeons | confirmed: unread (the global `0x48d7ec` is written at `0x426450` and `0x42748a` and nothing in the exe reads it; its meaning stays unknown) |

Settled in this section: `revive_entry`, `dir`, `nflags/flags`, `has_layers`, `status_bits`, `unused`, `strength`, name `rgba` (3 bytes),
char header `unk[4]`, NPC tail structure, tail[0..2], `n_extra`, spawn: 17 (4 more than before: the unread ones).

## 6. `Item.Ibn`

Loader `0x462f80` (`item_db_load`) fills a 0x34c-byte item object. `common[25]` lands at object dwords:
`c[0]` `+0x10` subtype, `c[1]` `+0x14` id, `c[2]` `+0x18` rarity, `c[3]` `+0x88`, `c[4]` `+0x78`, `c[5]` `+0x40`, `c[6]` `+0x44`,
`c[7..8]` `+0x20/+0x24`, `c[9]` `+0x28`, `c[10..11]` `+0x2c/+0x30`, `c[12..13]` `+0x34/+0x38`, `c[14]` `+0x3c`, `c[15..17]` `+0x50..+0x58`,
`c[18..21]` `+0x68..+0x74`, `c[22]` `+0x7c`, `c[23..24]` `+0x80/+0x84`.

| `common[]` | Meaning | Reader | Shipped values | Verdict |
|---|---|---|---|---|
| 3 | class mask tested by the shop and drop pickers (bit-and with the request mask) | table 0x1E..0x21 pickers, `get_field_88` (`0x4664a0`) | 1 (almost all), 2 (3 armour, 2 accessories, 1 weapon); weapon 80000098 and the consumables hold `0xCDCDCDCD` in 18..21 (uninitialised heap fill in the file) | confirmed |
| 6 | "fixed price" flag: rolled attributes add nothing to the value | `0x4661c0` | 0/1 (weapon 80000098: 35000) | confirmed |
| **14** | **palette used when the inventory icon is drawn** (`item_icon_draw` `0x465cb0` passes `+0x3c` as the packet's palette; `-1` = the pattern's own) | `0x465cb0` | -1 in 4,399 records; **93 only for weapon 80000098** | confirmed (was unmapped) |
| 15..17 | tint of the ground and icon sprites (per mille) | `0x465cb0` | 1000 mostly | confirmed |
| 18..21 | `c[18]` = second equipment layer (-1 none, 3, 4, 950 in the data), `c[19..21]` its tint; weapons only. `0xCDCDCDCD` in consumables and misc | `0x444d2f` equipment layers | weapon: -1 in 1,241, 3 (20), 4 (2), 950 (1) | confirmed (code uses them; formats.md calls them unmapped) |
| 22..24 | list (-1 ordinary, 0..3 special-item lists) and the fixed cell | `0x449ef0` | | confirmed (formats.md:2231) |

Tail words:

| Category | Word(s) | Meaning | Verdict |
|---|---|---|---|
| armour (664 bytes) | 0 durability; **1..10 base block** in the weapon's order (attack, hit, defense, evasion, the magical four, attack speed, walk speed): weapons and armour go through the same accessor in `0x44ea60`, which adds block words 0..7 to the eight combat stats and words 8, 9 to the two speeds; 11 level, 12 required level, 13 equipment layer, 14..16 tint, **17..24 the eight fixed elemental values** (values -3..5 in shipped data), 25.. the 39 attribute triples then the 8 elemental triples (25 + 117 + 24 = 166 words) | confirmed |
| accessory (572 bytes) | 0 level, 1 required level, 2..118 the 39 attribute triples, 119..142 the 8 elemental triples (no fixed elementals, no durability) | confirmed |
| weapon | 704 bytes: complete in `formats.md` (0..26 named, 27..34 fixed elementals, 35.. triples) | confirmed |
| consumable (40 bytes) | `[0]` level, `[1]` kind, `[2]` HP, `[3]` MP, `[4]` HP %, `[5]` MP %, `[6]` companion HP, `[7]` companion HP %, `[8]` pole, `[9]` step (`ibn.h`) | confirmed (sf_item) |

The 39 attributes (values rolled per instance, `Item.Ibn` triple `k` = save option `k`) are named by the tooltip routine `0x40aed0` and by `SF_OPT_*`:
0 attack, 1 defense, 2 hit, 3 evasion, 4 magical attack, 5 magical defense, 6 magical hit, 7 magical evasion, 8 attack speed, 9 walk speed,
10 max HP, 11 max MP, 12 strength, 13 spell level, 14 stiffness chance, 15 stiffness time, 16 weapon: "High damage attack" when 0 / armour and accessory: "Avoidance of counter attacks" when non-zero, 17 HP recovery (tenths of a percent),
18 MP recovery, 19 spell cost (taken off), 20 reflection chance, 21 reflection rate, 22 HP-medicine effect %, 23 MP-medicine effect %, 24 absorption chance, 25 absorption rate, 26 gold amount %,
27 mine power, 28 mine count, 29 cast speed, 30 companion HP, 31..38 companion attack, hit, defense, evasion, magical attack, magical hit, magical defense, magical evasion.
The 8 elements, in the order of the status screen's rows and of `ui.tt_elem_*`: Fire, Water, Earth, Thunder, Holy, Dark, Gel, Metal (table 0x22 rows 0..7 are their price weights).
(**stale** in `formats.md:904`: "not known: what each of the 39 attributes and 8 elements is, the tag word".)

**The instance tag** (save word 49 of a weapon/armour record, object `+0x348` for a weapon and `+0x320` for armour and shields): the **dye index 0..15** chosen in the CHANGECOLOR window; -1 = the item's own tint. `0x444d2f` reads it (`get_field_348` `0x467800`) and, when it is `>= 0`, takes the tint from the dye table at `0x475bf0` (3 values per row, row `(layer - 18 * sex) * 16 + tag`; the exe's table repeats the same 16 rows for layers 0..22, so only `tag` matters: the 16 dyes of `play_game.c:364`). Saves older than version 3 get -1 (`0x465f80`: `param_2 < 3`). In the one shipped save every tag is -1. (**stale**: `formats.md:851` "unmapped".)

Settled: `c[14]`, `c[3]`, `c[6]`, `c[18..21]`, armour 1..24, accessory layout, 39 attributes + 8 elements named, tag: 11 items.

## 7. `Table.Tbd`

138 tables. Almost all are named in `formats.md` or the `r*` notes. The ones that were not:

| Table | Shape | Meaning | Reader | Verdict |
|---|---|---|---|---|
| 50, 51, 52, 53 | 13 x 100, all zeros | **unused**: no `GetFromTableNo` call can reach them (no constant 0x32..0x35 in the exe; the dynamic indices are 600+, 800+, 0x385-class, 0x46+) | exe grep | confirmed: unused |
| 100 | 4 x 1 `[1,0,0,0]`; 101..103 4 x 1 `[0,10,2,4]`, `[0,2,10,4]`, `[0,5,2,10]` | the spell-point weights per class: points for spell list `n` = sum over classes of `T(100+n)[slot] * levels in class` | `0x412fb0` (the level-up: tables 100..107 are fetched at its start) | confirmed (formats.md:1172) |
| 104..107 | 22 x 1 | spell unlock thresholds per list (99999 = never): learned when the points reach them | `0x412fb0` | confirmed |
| 0x385..0x38b (901..907) | 13 x 5 / 100 / 150 | growth tables per class and sex (`0x44cac0`, `0x412fb0`) | | confirmed (formats.md:1112) |
| 4, 7, 11, 13, 14, 23..27 | | numbered in `formats.md` | | confirmed |

Settled: 2 (the unused 50-53, the spell-point group 100-107, already in formats but not under a "Table.Tbd" heading).

## 8. `Save/NNNN.Ssv`

Header 0x160 bytes; reader `0x44cac0`, writer `0x44b580`; the stats live in the player object at `+0x10 + 4 * (6 + k)` (`r1-structs.md`).
Only `Save/0000.Ssv` exists.

| `stats[]` | Meaning | Reader | In the shipped save | Verdict |
|---|---|---|---|---|
| 1 | class (16 novice, 6 warrior, 9 wizard, 5 hunter) | `0x448740` | 6 | confirmed (stale in the Ssv table) |
| 2 | class offered in the status window | `0x430f80`, `0x4474b0` | 6 | confirmed |
| 38 | kills since the last level-up | `0x4134a0` | 59 | confirmed (formats.md:1136) |
| 39..46 | kills by weapon subtype 0..7 (39..46 = 8 counters) | `0x4134a0` | 50, 0 ... | confirmed |
| 47 | kills by spell or staff | `0x4134a0` | 9 | confirmed |
| 48 | experience inside the current level | level-up | 145 | confirmed |
| 49..73 | 100 bytes, one per level: the class held at each level (0x10 = novice); the file shows `0x10101010` words for levels 1..100 not yet reached | `0x44cac0` (growth rebuild) | `0x10` x 100 | confirmed |
| 19, 20 | **alignment point (x, y) on the affinity compass** | `0x44a240`, `0x44fba0`, `0x44fd10` (`r1-structs.md:46`) | 0, 0 | confirmed (was "name: guess") |
| 21..37 | 17 words; **copied verbatim into every melee attack record** (the blow routines copy the 17 dwords at player `+0x1dc..+0x21c`, i.e. effective block `e = 27..43`, into the record; `0x44ea60` does not touch them) | `0x435e60`, siblings `0x4364e0` etc. | 0 | confirmed (flow); meaning of the 17 words: **guess** (per-element / per-stat overrides of the attack record) |
| 74, 75, 76 | companion row, level, experience | | 0, 3, 0 | confirmed |
| 77 | companion respawn countdown in ticks (0 = standing; 900 or 600 after its death) | `0x461990` sets, `0x45f670` counts down, `0x4501c0` reads, `0x440c20` writes 0 | 0 | confirmed (2026-12-11) |
| 78, 79 | mines that can be carried, bonus to mine power | `0x446320`, `0x449ef0` | 10, 0 | confirmed |
| 80, 81 | spell level bonus, cast speed | | 0, 80 | confirmed |
| 7, 9 | stale HP/MP at creation (never read) | `0x44cac0` | 150, 150 | confirmed: unread |
| body `spells[3][22]` | **array 0: flag (3 = learned / usable), array 1: spell level (1..20), array 2: spell experience (use counter)** | `formats.md:2162`, `3283`, `0x44f6f0` | `[3,0,0,3,0,...]`, all 1, `[5,0,0,22,...]` | confirmed (stale at formats.md:719) |
| item `data[49]` | the dye tag (section 6) | `0x444d2f` | -1 | confirmed |
| item `data[0..46]` | the rolled attribute and elemental values | `0x467310` (copy + clamp to `[min, max]`) | | confirmed (formats.md:850) |

Settled: 1, 2, 19, 20, 38..48, 49..73, 78..81 (stale rows), spell arrays, item tag: 17 stats + 3 body fields. Not settled: 21..37 (meaning of the words), 77.

## 9. `.Voc`

| Field | Meaning | Reader | Values | Verdict |
|---|---|---|---|---|
| `extra` | copies: every clip gets `extra + 1` DirectSound buffers, so at most `extra + 1` instances of one clip sound at once; a `V001` bank has none (1 copy) | `RKC_DSOUND.dll` bank loader (`dll-table-dsound.md`) | 0 in the BGM files, 4 in `Voice00.Voc` | confirmed (formats.md already says so; the "extra" the task listed is settled) |
| clip `flags` bit 0 | alias: only the name follows; the clip shares the sound of the clip with that name | same | 0 in all | confirmed |

## 10. `SFlare.Cfg`, `Control.aid`, `.msk`, `Scenario.Scs`

| Item | Finding | Verdict |
|---|---|---|
| `SFlare.Cfg` word 4 ("bottom-bar layout, shifts its hot spots by 20 px") | the only code that touches game `+0xadb8` is the loader (`0x401eb0`) and the writer (`0x401d10`); **nothing reads it in play**. The description in `formats.md:1731` is a guess that is wrong: the flag does nothing | confirmed: unread |
| `SFlare.Cfg` word 8 | options window only (already in formats.md) | confirmed |
| `SFlare.Cfg` shipped file | the 16 words are `0 1 1 1 1 1 1 2 1 4 2 3 1 0 0 0`: fullscreen, shadows and fade on, darkness on, bar flag 1, scheme 1, save image on, click range 2, range box on, click priority (words 9..13) `4 2 3 1 0`, both volumes 0 (loudest) | |
| `Control.aid` | the action 8, the three trailing params, and the cell bits are settled in `dll-ai-script.md` ("Settled open points"): action 8 freezes the enemy's AI until a stagger and no data uses it; params 6, 7, 8 = run flag, approach/retreat jitter interval, jitter chance | stale in formats.md:1064 |
| `.msk` | no unknown field: BMP header palette/colour count are 0, checksum is the first pixel byte | confirmed |
| `Scenario.Scs` operand type 9 `CCHECKc` | settled in `dll-ai-script.md` section 3.4 | stale in formats.md:529 |

## 11. What is left unknown

* `Scenario.Mct`: the 4th byte of the name `rgba`; the NPC tail words are settled (see the NPC tail row); map slot `+0x70` (tail `i32[1]`) and `+0x68` (tail `i32[2]`) are never read, so their original meaning is unrecoverable.
* `.Ssv`: what the 17 words `stats[21..37]` hold (all zero in the only save; the only code that reads them copies them into attack records). `stats[77]` is settled (companion respawn countdown).
* `.Caf`: the underlay bits `0x20`/`0x80`/`0x100` are settled from the draw code (one shared underlay pass); only a screenshot of the original is missing.
* `Item.Ibn`: nothing structural; the base-block order of armour (`t[1..10]`) is inferred from the shared loader branch and the effective-block adder `0x44ea60`.
* Not reached this round: `.Scs` commands without a check mark (they are not data fields), `RKC_NETWORK` payloads.
