# RE round 3b: 0x418000..0x467830 (Game object, title, maps, object and effect lists, effect kinds, network, thin round-1 rows)

Source: `ShadowFlare.exe` (Ghidra decomp, `.orig.bak` disassembly where noted), read
2026-12-10. `confirmed` = read in the function, `guess` = inferred. Struct offsets
are in `r3b-structs.md`; where OpenSF differs: `r3b-divergences.md`. Network
branches (`DAT_00482db0`: 0 single player, 1 host, 2 client) are described only
as far as they change single-player play; the network handlers (0x418600..0x41cbe0)
are listed in one table.

Layout of the range:

| range | what |
|---|---|
| 0x4181d0..0x418400 | DIB holder helpers |
| 0x418430..0x41cbe0 | network: client and host packet handlers, world snapshot, pump |
| 0x41ce90..0x41e4f0 | the **Game** object: constructor, reset, session start; 0x41e4f0 is the frame tick (read in round 1) |
| 0x41f4d0 | debug overlay (collision rectangles) |
| 0x41fe20..0x425e00 | title, character list, scenario selection screens |
| 0x425e00..0x427b50 | scenario list and the **map** slot (0x74 bytes) |
| 0x4295d0..0x429eb0 | object list of a map (nodes by class), option-object spawn |
| 0x429ec0..0x42fdb0 | effect kinds (scripted effects) and their list; 0x42bd40 landmine (read in round 1) |
| 0x430000..0x434a60 | script runner (round 1) |
| 0x434a60..0x4457xx | player manager and player object (round 1) |
| 0x450fb0 | level-up/equipment change message |
| 0x4562f0, 0x4578c0, 0x458080 | input poll, text list join, choice list input |
| 0x465c30, 0x465f80 | item per-kind helpers |

---

## 1. The Game object (0x41ce90 .. 0x41d970)

The Game object is the `this` of the frame tick `0x41e4f0` (about 0xab00 bytes). Members
(offsets confirmed from the constructor `0x41ce90`):

* `+0xa010` scenario list (0x1a8 bytes, `0x425e00`), `+0xa014` list of text
  objects (`0x4576d0`, a 4-byte holder), `+0xa018` **player manager**
  (`0x434a60`, 12 bytes), `+0xa01c` text-box manager (`0x457c70`, 0x28 bytes),
  `+0xa020` **item factory** (`0x462a30`, 0x14 bytes), `+0xa024` AI control
  (`RKC_RPG_AICONTROL`), `+0xa6f0` table set (`RKC_RPG_TABLE`), `+0xa974` array of
  four 0x6c-byte **player sync slots** (count 4 in the block header).
* DIBs: `+0xa91c` 0x204 x 0x117 x 24 bpp (the 516 x 279 minimap/world strip),
  `+0xaaa8` and `+0xaab4` 640 x 420 x 8 bpp with a grey palette (entry i = i,i,i)
  (the two screen work buffers).
* Initial flag values from the constructor: `+0xa73c`, `+0xa740`, `+0xa744`,
  `+0xa734`, `+0xa070`, `+0xa748`, `+0xa74c`, `+0xa750` = 1; `+0xa0cc` = 1000 and
  `+0xa0d0` = a zeroed 4000-byte block (1000 dwords: the global variable table
  the script `GLOBAL` flags use); `+0xa940..0xa958` = 2,1,4,?,3,2,1,0 (spacing of
  the title/UI layout, guess).

### Reset `0x41d3f0` (called when a game starts)

* `+0xa094..+0xa09c` = 0; `+0xa028` and `+0xa02c` = `0xce` (206; no reader of `+0xa028` was found in the decompile, so it is initial data only); `+0xa030` = -1; `+0xa034` = 1; `+0xa038` = -1; the
  fields `+0xa03c..+0xa078` = 0; `+0xa9f8` = 1000; `+0xa710` = -1 and eight
  dwords from `+0xa714` = -1 (the remembered slot ids).
* Clip rectangle (0,0)..(0x27f, 0x1df) = 640 x 480. `+0xa92c` = 1 when
  `DAT_00482dd0 == 0` (windowed?), else 0; `DAT_0048d8d8` = (`DAT_00482dd0 != 1`).
* **Key table**: `0x4562a0(keys, 0x4a)` allocates 74 input entries and copies the
  virtual-key codes from `0x47fac0` (confirmed list below). Only the first 60 are
  real keys; the remaining 14 entries are filled from the neighbouring string
  data (`System\Game\Parameter...`) and never read. Indices:
  0 LBUTTON, 1 RBUTTON, 2 SHIFT, 3 CTRL, 4 ALT, 5 0x2a (PRINT), 6 UP, 7 DOWN,
  8 LEFT, 9 RIGHT, 10 NUMPAD+, 11 NUMPAD-, 12 TAB, 13 ESC, 14 RETURN, 15 SPACE,
  16..41 `A`..`Z`, 42..51 `0`..`9`, 52..61 NUMPAD 0..9 (so 62 entries are legal; the
  count 0x4a is a few too many).
* Loads `System\Game\Parameter\Table.Tbd` (`RKC_RPG_TABLE::ReadBinaryFile`),
  allocates a `GlobalAlloc` array of `rowcount(table 0x28)` dwords at `+0xa0bc`
  (count `+0xa0b8`) and two arrays of `rowcount(table 0x29)` dwords at `+0xa0c4`
  and `+0xa0c8` (count `+0xa0c0`) (per-row state of tables 40 and 41).
* Re-creates the char anim block index (5000 entries), sets the DBF clip rect and
  `ScreenClear`, the screen host, shadow-transparency flag `+0xa73c`, inserts
  the two base object blocks (0, 1), calls `0x4127d0`, `0x434d20` (allocate four
  player slots), `0x4555e0`, `0x425e30` (scan scenarios).
* Zeroes the working fields (`+0xa090`, `+0xa0a0`, `+0xa0a4`, `+0xa6d4..0xa6e0`,
  `+0xa0d4`, `+0xa0d8`, `+0xa1d4`, `+0xa1d8`, `+0xa088`, `+0xa0a8`, `+0xa0ac`),
  `+0xa738` = -1, `+0xa96c` = -1, clears the four sync slots, `+0xa978` = 0,
  `+0xa97c` = -1, `+0xa984` = `+0xa988` = -1, `+0xa9a0` = `+0xa9a4` = `0xffffd8f0`
  (-10000), `+0xa9f0` = 7, and creates the two 640 x 420 8-bit buffers.

### Session start `0x41d970` (single player branch, confirmed)

`player_select_local(0)`; copies the character record chosen at the title
(`DAT_00482dcc` = a 0x8b8-byte save record; its name string at +0 up to NUL is
kept in a local) into player 0 with `player_new_character` (`0x440f70`),
`+0` (mode) = 0, `+0x1288` = 1, `DAT_0048d53c` = 1. If `DAT_00482dd0 == 1`
(loading a saved game) it calls `0x44cac0` (restore from the record). Then:
`+0x154 = table[+0x1590][ +0x150 ]` and `+0x158 = table[+0x1594][ +0x150 ]` (the
class tables of the player's class `+0x150`), `0x440c20` (stat rebuild), and
`0x426200(scenarioList, player 0, map x = +0x15a4, y = +0x15a8, 0, 0, -1)` (put
the player on its saved map and spot). Sets the player's key set pointer
(`+0x3f8` = key entry 0, `+0x3fc` = mouse pos, `+0x400` = `DAT_0048d8b4` + 0x10
view). Marks `+0xa090 = 1` (game running) and `+0xa0a0 = 0`.

Host (mode 1) does the same with mode 1 and then starts the network server
(`Initialize(3, 3, ..., 0xf, 0, 0xf)`, `Start`), shows `HOST IP Address ...`
for 300 ticks (`+0xa760 = 300`, text at `+0xa764`). Client (mode 2) is a
5-step handshake over `+0xa0a0` (connect with a 120 s timeout, receive the
player index, send the 0x8b8 record, receive the player list, receive the
world snapshot via `0x4190b0` until the part mask `+0xa0b4` is `0x1fff`).

### Debug overlay `0x41f4d0` (confirmed; only when `DAT_0048d8bc != 0`)

Draws, with `RKC_UPDIB::SetPacket`, the judgement quads of all objects (green
= has status bit 1 (blocks), blue = bit 2, red otherwise; two passes: layer 0 =
objects of the scenery block, layer 1 = objects of the character block) and
then the ground-cell flag rectangles: a cell is drawn when bit 0 of its area
judge is set (blue if bit 1 also set). A debug aid, never reachable in
normal play (confirmed: `DAT_0048d8bc` has a single reference in the whole exe, this read at `0x41f4eb`, and lies in the zero-filled part of `.data` past the file image, so it is always 0).

---

## 2. Network handlers (0x418430..0x41cbe0)

All run only in network mode; single player never executes them. Each packet
has a "line" (0 world/game, 1 per-player stream, 2 object messages) and an
"info id". Handlers are listed with what they change; they matter for OpenSF only
if multiplayer is ever added. Confirmed by reading.

| addr | name | what |
|---|---|---|
| 0x418600 | net_client_recv_line2 | info 10 -> 0x418940 (object method +0x1c), info 0xf -> 0x418ea0 |
| 0x418640 | net_client_on_new_player | copy 0x22e dwords (0x8b8 bytes) of player record, `0x440f70`, mode = 1 + (slot != 0), `0x445180` (apply record), `0x426200` (place), prints `Player %s login to this world.` in colour (0xe0,0xe0,0x40) |
| 0x418750 | net_client_on_player_leave | `Player %s logout from this world.`; frees the leaver's map objects (`0x4505d0`, `0x42fef0` removes its mines), clears slot, `0x440d00` |
| 0x418830 | net_client_recv_player_input | `0x451f00`; flag byte +0x16 == 1 -> stat rebuild and counter +0x15d8++ |
| 0x418880 / 0x418940 | recv enemy / object message | find map object by id; type 2 -> enemy handler `0x45cfe0`; others vtable +0x1c |
| 0x4189b0 | net_client_recv_chat | size check `size == len + 0x18`; channel 0 = the sender's text box (`+0x4e0`), else the local `+0x4e4`; colour bytes at +0x11/+0x12, flag +0x10 |
| 0x418a80 | recv item drop | `0x462d30(kind, number, record)` item, position, owner; `0x427970` puts it on the map |
| 0x418b00 | recv pickup | verifies the pickup request +0x41c; moves the world item (`0x427a00/0x427a40`) into the carried slot (`0x449ef0`, `0x452420`) |
| 0x418d40, 0x418d80 | recv stats / record | `0x445430` / replaces +0x10..+0x16f block, keeps +0x150..+0x15c |
| 0x418e20, 0x41c9a0, 0x41ad70 | map change | `0x426200` place; sync slot cleared when old map = -1 and flag = 1 |
| 0x418ea0 | recv sync ready | info 0xf bit n; with mask 7 and 0x1fff and +0x43c == 2: clears +0x43c, runs `[ENTRYSCENARIO]` blocks (`0x4304b0`) |
| 0x418f70 / 0x41cbe0 | action record | codes < 0x2c copy the 14-dword input to +0x4a8; 0x2c place a landmine child (kind 1000, 200 HP...) `0x42fdc0(1000, 1, player, 0x14, -1, ...)`; 0x2d remove a mine (`0x429eb0` flag); 0x2e companion order (+0x164 = 2, order dwords +0x184, +0x188, +0x18c, +0x190, +0x194); 0x30 gives +0x1550 = 0, +0x1554 = 900 |
| 0x418fb0 | recv net flag | negative id = reply to a flag-slot request (`DAT_0048ceb8[i]` 1 -> 2, `0x417260(0, 0x42)`), else `0x430a40` stores it |
| 0x4190b0 | recv world snapshot | 13 parts: 0x14 players (0x8b8 each), 0x15 type 0 objects (id, x, y), 0x16 type 1, 0x17 items kind 0 (0xe0 each), 0x18 kind 1 (0xdc), 0x19 kind 2 (0xd4), 0x1a kind 3 (0x10), 0x1b kind 4 (0x14), 0x1c enemies (id, state +0x1e4, x, y, HP +0xd4), 0x1d companions (id, x, y), 0x1e mines, 0x1f ELIV table, 0x23 TEMP table; every part sets bit n of `+0xa0b4`; when `0x1fff` and +0xa6ec == 0, `script_runner_init` (`0x4300e0`) runs |
| 0x419ad0, 0x419bb0, 0x419d60, 0x41bfa0, 0x41c300 | enemy hurt, death | client subtracts the received damage from the enemy (HP floor 1), host credits per-attacker-slot damage (`+0x288 + slot*4`), kills at HP <= 0 (stores x,y, +0x29c = killer kind, +0x2a0 = 0, +0x2a4 = attacker % 10, `0x4134a0`) and clears Berserker/Moon/Energy-Shield (`0x44f6f0(7..9, 1)`) of the local player when it was the killer |
| 0x419f60 | server accept | up to 4 slots; compares the join record's build id `DAT_0048e2c0/2bc/2b8`, answers with the existing players (0x8b8 each, info 2), the slot table (0x50 bytes, info 6), announces the login (info 4) |
| 0x41a450 | server drop lost | frees a vanished player's map when it was the last (`0x430890 == 1`: releases blocks, `0x429d30(list, 4)` removes option objects, `0x42fb00` frees effects) |
| 0x41afc0 | server snapshot | the 13 parts above, built from the player's map |
| 0x41c7b0 | net_pump | `DAT_00482d74` = 3/2 (server/client lost) with `+0xa..` timer 0x96 and a switch to the title (`0x4023d0(.., 0, 0)`) |

Mode 1 relays: each server receiver re-sends the record to every other active
connection with its own info id (`7` input, `8` player msg, `9` chat, `0xc` pickup,
`0xd` stats, `0xe` map change, `0x10` action, `0x11` record, `0x12` enemy hurt,
`0x13` death).

---

## 3. Title, character list and scenario selection

The title object (`this` of `0x421a00/0x421c50`, a member of the Game object):

| off | meaning |
|---|---|
| +0x00 | fade level: `(0x15 - n) * 0x32` while `+8 > 0` (counts down 20..1 = fade-in from 1000 to 50 step 50; 0 when finished) |
| +0x04 | fade/scroll position 0..1000 (title picture scroll); with `+0x18 == 0` it counts up by 0x50 to 0x1f5? (see below) |
| +0x08 | fade-in counter, starts at 0x14 (20) |
| +0x0c | state/page request (0 none) |
| +0x14, +0x1c | cleared when the character list opens |
| +0x18 | 1 on open |
| +0x20 | chosen mode: 1 = single player (0x4253c0 button 1), 2 = network (button 2) |
| +0x24 | page: 0 = title menu, 1 = character list |
| +0x28 | sub page / pending action: 0x14 enter game, 0xc network page, 0xa exit page, 10 `0x424d80`, 0xb `0x4253c0` (mode buttons), 0xc `0x425830` |
| +0x30 | rect handle of the small text at the bottom |
| +0x34 | text object (`0x457db0`) created by `0x425d40` |
| +0x38, +0x3c | lists (`0x4576d0`, save list head) |
| +0x48 | selected menu button 0..2 |
| +0x4c | 1 = the mouse is hovering and may not retrigger |
| +0x50, +0x54 | last mouse position |
| +0x60 | busy lock (blocks input for the tick after a click) |

### `0x421a00(open_list)` title / character list entry

Clears the screen (colour 0), `0x421920`, clip rect 640 x 480, `SetScreenClear`.
Key table: allocates **58** entries and fills them from `0x48000c`: 0 LBUTTON,
1 RBUTTON, 2 SHIFT, 3 CTRL, 4 UP, 5 DOWN, 6 LEFT, 7 RIGHT, 8 TAB, 9 ESC, 10 RETURN,
11 DELETE (0x2e), then `A`..`Z`, `0`..`9`, NUMPAD 0..9. If the save list exists it
is freed (`+0x24 == 0`). Arg 0: title page (+0x24 = 0, +0x28 = 0, a new save list
`0x423890` built with the scan result `0x4021b0` and the folder `DAT_0048d9f0`),
arg 1: character list (+0x24 = 1, `+0x38` list `0x4239b0` rebuilt, +0x14 = +0x1c = 0).
Common: `+0x08 = 0x14`, `+0x0c = 0`, `+0x18 = 1`, `+0x20 = -1`, `DAT_0048d8d4 = -1`; **music**: if clip 500 is not playing
(`GetPlayStatus(500)`) it plays clip 500 looping (`Play(500, 0, 1, 0, volume DAT_0048d8e8)`); `+0x60 = 1`.

### `0x421c50` title tick

If `DAT_0048d8cc != 0` (a scene change pending): 1 -> 2 and return 0. Polls input
(`0x4562f0`) when `DAT_00482774 != 0` (window focused). Draws the background
as one UPDIB packet (screen pos from the mouse object, tint = `*(+0)` all three
channels). Fade: `+8` counts down: tint `(0x15 - +8) * 0x32`. Brightness `+4`: with `+0x18 == 0` it falls by 0x50 per tick while above 0x1f5 (500);
with `+0x18 != 0` it rises by 0x50 per tick up to 1000 once the fade-in `+8` is 0 (it is the tint of every packet of the page, as `SetPacket`'s three tint arguments at `0x423ca0`). Page 0 -> `0x423ca0` (menu) with flag +0x40 = 0;
page 1 -> `0x422e30` (list) with +0x40 = 1. Dispatch on `+0x28`:
`10` -> `0x424d80`; `0xb` -> `0x4253c0` then (if it changed to 0xc) `0x425d40`;
`0xc` -> `0x425830`; `0x14` -> (`+0xc == 0` -> `+0xc = 0x1392` (5010)); when
`+0xc == 0x13a0` (5024) the title leaves: `0x4023d0(state switcher, 2, 0)` = **start
the game**. `+0x60` cleared (a click lock) at the end (when it was 1).

### `0x4253c0` menu buttons (confirmed hit boxes in 640 x 480 pixel coordinates)

* UP (slot 4) with `+0x60 == 0` and `+0x48 != 0`: `+0x48 -= 1`, sound 0x3a.
  DOWN (slot 5) and `+0x48 != 2`: `+0x48 += 1`, sound 0x3a.
* Button 0 (single player): x 242..398, y 209..219. Hover sets `+0x48 = 0`; a left
  click (slot 0 down) sets `+0x20 = 1`, `+0x28 = 0x14`, sound **0x38**.
* Button 1 (network): x 240..400, y 243..253. `+0x48 = 1`; click: `+0x20 = 2`,
  `+0x28 = 0xc`, sound **0x37**.
* Button 2 (exit): x 285..355, y 280..290 (or ESC, slot 9, anywhere): `+0x28 = 10`,
  `+0x48 = 0`, `+0x4c = 1`, sound 0x38.
* RETURN (slot 10, `+0x60 == 0`) activates the selected button the same way.
* Drawing: packet group 2 chart 0x26 at (0,0) (the logo); then each of the three
  buttons with chart `0x1b / 0x1d / 0x14` (+1 when not selected: `0x1b - (sel != 0)`,
  `0x1d - (sel != 1)`, `0x14 + (sel == 2)`).

### Scenario list (`this` = `+0xa010`, `0x425e00 .. 0x426200`)

Fields: `+0` count, `+4` array of map slot pointers, `+8` = -1, `+0xc` = 0, `+0x10`
= BGM number currently loaded (-1), `+0x14` = BGM tick counter.
`0x425e30` scans `Scenario\*`: every directory except `.` and `..` becomes a map slot;
the slot's number is the folder name parsed as a decimal integer
(`FUN_004685f5`, `atoi`); `0x426050(n)` allocates `n` slots with a ground block and
three object blocks each (`InsertGroundBlock(i)`, `InsertObjectBlock(3i + 2, 3i + 3, 3i + 4)`).
`0x426160(number)` finds the slot by scenario number. `0x426000(n)` loads
`Scenario\%08d` of a not yet loaded slot. Constants: folder pattern
`Scenario\*.*`, folder format `Scenario\%s`.

---

## 4. The map slot (0x427690, 0x74 bytes)

| off | meaning |
|---|---|
| +0x00 | loaded flag |
| +0x04 | scenario number (-1 when empty) |
| +0x08, +0x0c, +0x10 | counts/arrays: +0xc is the id and +0x10 the class of each of the `+8` entries (`0x427a80(i)` / `0x427a90(i)`); on a map change the scene switch compares both with the old map's and, for entries absent there whose class is not 3, 4 or 5, asks `0x455ee0(class, id)` for the definition and loads it (confirmed, ShadowFlare.exe.c near 28030) |
| +0x14 | **next object id**, initially 40000000; every spawned option object takes `id` and `id += 1` |
| +0x18 | number of players on this map (set with `0x427ac0`; 0 = the map is idle in host mode) |
| +0x20..+0x2c | scenario header numbers (BGM number returned by `0x427b40`) |
| +0x30 | object list (`0x4298a0`, 12 bytes) |
| +0x34, +0x38 | count and array of 16-byte entries `{id, ...}` searched by `0x427930` |
| +0x3c | ground block |
| +0x40, +0x44, +0x48 | three object blocks (the main one, drawn per cell, is +0x48 `0x427ad0`) |
| +0x4c | text list holder (`0x4576d0`) |
| +0x54 | `RKC_RPG_SCRIPT` (0x1c bytes) |
| +0x58 | script runner (0xd8 bytes, `0x42ffd0`) |
| +0x5c | effect list (`0x42fae0`, 12 bytes: `+0` map, `+4` head, `+8` counter) |
| +0x64, +0x6c | misc numbers returned by `0x427ab0`, `0x427b30` |

### World tick `0x4274f0`

Single player: one map (the local player's, `0x4452a0`): `objlist_tick` (`0x429ce0`),
then `effectlist_tick` (`0x42fd60`), then `script_tick` (`0x4305d0`). Host: the same
for every map whose player count `+0x18 != 0`, then for the local map. Client: only the local map.
**Order inside a tick: objects, then effects, then script.**

### BGM

`0x4275e0(scenario number)`: BGM file `System\Game\Music\BGM00.Voc` ..
`BGM10.Voc` (11 files) chosen by the map's music number (`0x427b40`); read into
clip **500**; only when the number differs from the one loaded (`+0x10`); resets
the counter `+0x14`. `0x4275a0` plays clip 500 (looping) when the counter is 0
and a track is set, then counts.

---

## 5. Object list of a map (0x4295d0 .. 0x429eb0)

`objlist` (`this` = map `+0x30`): `+0` count, `+4` index array (sorted by object
number), `+8` head of the singly linked node list (node: `+0` type 0..5, `+4`
class base, `+8` object pointer, `+0xc` next).

* `0x4298c0(base, id)` inserts a node of class `base` **sorted by id** (before the
  first node whose object number is larger), builds the object with
  `0x429600`, stores `id` into the object (`+4`) and rebuilds the index array.
* `0x429600(base)` allocates: `0` -> 0x120 bytes (`0x45dca0`, screen effect /
  scenery) type 0; `10000000` -> 400 bytes (`0x45d020`) type 1; `20000000` -> 0x350
  (`0x458de0`, the **enemy**) type 2; `30000000` -> 0xe4 (`0x458890`, the
  **ground item** with the item pointer at `+0xcc`) type 3; `40000000` -> 0x260
  (`0x45f410`, the **companion**) type **5**; `50000000` -> 0xaa0 (`0x45e120`, the
  **option object**) type **4**. (The numeric types returned by `0x427b20` are
  0 = scenery/effect object, 1 = stateful scenery, 2 = enemy, 3 = ground item,
  4 = option object, 5 = companion; confirmed from the network snapshot code.)
* `0x4299e0(id)`: binary search over the index array. `0x429b20(id)`: removes the
  node with that id; `0x429be0(node)`; `0x429c90`: removes all. All free through
  `0x4297e0`: the object's screen object (`+0x58`) is deleted from the block
  `+0x5c`'s main block first, then the destructor is called (vtable slot 0).
* `0x429a40(block)` / `0x429ab0(block)`: for every node whose type is not 3
  (ground item) insert/remove the screen object (`SetCharacterNo(+4)`), calling the
  object's vtable `+0xc`.
* `0x429ce0` per tick: every object's vtable `+8`; then, for type 4 nodes whose
  `+0xc4 == 1`, removes the node (the option object marks itself dead with `+0xc4 = 1`).
* `0x429d30(type)`: removes all nodes of one type (used when a map empties: type 4).

### `0x429dd0(map, option_id, effect_record)` creates an option object

Takes `id = map+0x14` and increments it (a collision is skipped: it only creates when
`0x4299e0(id) == 0`; otherwise returns 0). Inserts node class `50000000`. Calls
the object init `0x453aa0(obj, map, id, 50000000, pos = record +0x48/+0x4c copy
(`&local_18`), box = record +0x50..+0x5c (left, top, right, bottom), 0, table row
from record +0x68?(`+0x34` of the argument), option_id)`; then the option object's
virtual `+4(record)` init (copy of the 0x134-byte attack record and fields) and
sets the object position from record `+0x4c / +0x50` (ints `[0x13]`, `[0x14]` of the record's local
copy). Returns the object's id (`obj +4`).

---

## 6. Effect list and effect kinds (0x429ec0 .. 0x42fdc0)

An **effect record** is a 0x3b0-byte node of the singly linked list at map `+0x5c`
(next pointer `+0x3a8`). `0x42fdc0(list, kind, srcType, srcId, a, b, c, d, angle_lo,
angle_hi, pos*, box*, count, attack*, chart, ...)` fills one (`0x42fbb0(0, 0)` inserts at the head
with the running index in `+4`): fields in `r3b-structs.md`. The list is ticked by
`0x42fd60`: for each record `0x429ec0(record)`; **a return value of 0 deletes it**.
`+0x60` (dword index 0x18) is the **tick counter** of the record, zeroed on creation.

### Dispatch `0x429ec0` on `+0xc` (kind)

| kind | handler | notes |
|---|---|---|
| 0, 4, 5, 7 | `0x42a300(rec, 0)` | enemy/trap kinds 0..7 (read round 1) |
| 1, 2, 3 | `0x42a300(rec, 1/2/3)` | |
| 6 | `0x42a300(rec, 4)` | |
| 1000 | `0x42bd40` | the landmine |
| 9000 | `0x42b9e0` | see below |
| 10001..10021 | `0x42ae40` (10001 Fire Ball), `0x42b1c0` (10002), `0x42b540` (10003), `0x42a860` (10004), `0x42cd70` (10005), `0x42d6e0` (10011), `0x42db10` (10012), `0x42e240` (10013), `0x42e7e0` (10010), `0x42eeb0` (10021) | spell effects; 10014..10016 Medusa/Sonic Blade/Mud Javelin = `0x271e..0x2720`: inline code in the dispatcher (below) |
| 20000 (0x4e20) | `0x42b860(0x98968b)` | option 10000011 |
| 20001 (0x4e21) | `0x42b860(0x989681)` | option 10000001 |
| 20005..20011 | `0x42b860` with options 11000003..11000010 | effects 0x4e25..0x4e2b |
| **20012 (0x4e2c)** | inline | **miss text**, see below |
| **20013 (0x4e2d)** | inline | **blood**, see below |
| 20014..20017 (0x4e2e..0x4e31) | `0x42b860` options 11000013..11000016 | 0x4e2e is the equipment reflect spray (0x443cb0); 0x4e2f + rand % 3 is the hit effect of a reflected blow |
| 20018 (0x4e32) | `0x42b860(0x989694)` | option 10000020 |
| 21000 | `0x42b860(11000000)` | |
| 21001, 21002 (0x5209, 0x520a) | `0x42b860` options 11000001, 11000002 | |
| 21003..21009 (0x520b..0x5211) | `0x42b860` options 11000009, 11000017..11000022 | |
| 21010..21012 (0x5212..0x5214) | `0x42cba0` options 11000023..11000025 | fade-and-hold effects (21010 is the player's fall and an enemy's corpse; 21011, 21012 the extra blow spark) |
| 21013, 21014 (0x5215, 0x5216) | `0x42b860` options 11000026, 11000027 | `0x5213 + rand % 2` is the random blood spatter of 0x443cb0 |
| 21015..21018 (0x5217..0x521a) | `0x42d380(rec, 0..3)` | the **ice (chill) effect** on a body, created when the hit's mark `[3] == 1` (`0x5217 + rand % 4` in 0x443cb0 and 0x459690) |
| 21019..21022 (0x521b..0x521e) | `0x42b860` options 11000050, 11000060, 11000080, 11000081 | 0x521c is the death-save flash (0x443cb0) |
| 21023..21025 (0x521f..0x5221) | `0x42b860` options 11000090, 11000200, 11000100 | |
| 21028..21030 (0x5224..0x5226) | `0x42b860` options 11000230, 11000241, 11000251 | 0x5225 Magic Shield flash, 0x5226 Counter Burst flash |
| 21031 (0x5227) | inline | two option-10000000 objects (chart 1, then the same with box 1..2), `0x417260` events 0x1d and 0x17; the shake `0x412690` when the player is within 2999 |
| 22000 | `0x42b860(12000000)` | |

(Table 5 ids are written as the hex immediates in the code: `0xa7d8c0 = 11000000`.)

### Kind 20012: the miss text (`0x4e2c`, option `0xa7d8cb` = 11000011), confirmed

Tick 0 (`+0x60 == 0`): builds an option record: source type `+0x10`, source id
`+0x14` copied; position = the source's position (`+0x48/+0x4c` when type 0, the
player's `+0x2e0/+0x2e4` when type 1, else the object's `+0x18/+0x1c`); `+0x24`
(from the creator) is the "layer/height" passed; box = `(+0x58 + 1, +0x5c + 1)` both
corners `(w, h)`; chart frame count 0x23 (35); `anim -1` ; scale fields 1000
(`0x3e8`) x4. It stores the handle of the spawned option in `+0x198`, and sets
four working fields: `+0x298 = 500` (rise speed), `+0x29c = -100` (deceleration per
tick), `+0x2a0 = 0` (phase), `+0x2a4 = 1000` (alpha).
Every later tick: looks the option up (`+0x198`; lost -> keeps counting); its
vertical offset field (`option +0x124`) gets `+= +0x298 / 10`; when that offset
reaches `rec +0x24` (the height limit) it is clamped and the phase advances:
phase 0 -> speed 300, phase 1 -> speed 200, phase != 3 -> `+0x2a0++`
(a three-step bounce: the text rises, flicks to 300 and 200); then speed
`+= -100` every tick. At phase 3 the alpha `option +0x14c = +0x2a4`
(clamped >= 0) and `+0x2a4 -= 100` per tick; at `+0x2a4 == 0` the option is
marked dead (`option +0xc4 = 1`) and the effect ends (returns 0). The fade is exactly 10 ticks (alpha 1000 down by 100 a tick, the effect ends on the tick it reaches 0; confirmed in the 20012 case of the effect dispatcher). The lead-in is not a constant: each of the three bounce stages lasts until the offset has risen and fallen back under the height limit `rec +0x24` again, so the total life depends on the limit and the option's start offset (a run-time value).
The effect keeps running (returns 1) while the tick counter increments.

### Kind 20013: the blood spray (`0x4e2d`, option `0xa7d8cc` = 11000012), confirmed

One tick, returns 0. Builds one option record: source type/id as the creator
gave (`+0x10/+0x14`); the creator's `+0x18` (= 1) is the option's shape, `+0x1c`
the owner id; angle (double in `+0x28/+0x2c`) is copied; the option is a missile of
chart 8 (frames 0x3c = 60 ticks): `box = (-30, -30, 30, 30)` (0xffffffe2 = -30,
0x1e = 30), life +0x18 = 0x3c (60), speed `+0x20` (the creator passes 100) and
`+0x24` (the creator passes 250 = 0xfa; here it is used as distance:
`FUN_004140a0(pos, angle, 250)` places the start 250 units along the angle
from the source position (when the source type is not 0)); count `+0x44` ... The
creator of the five sprays is the enemy hurt routine (below).

### Enemy hurt `0x459690`: 5x blood effect 20013 and sound 0x3d (confirmed)

When the attack record has `[0x27] != 0` (the blood flag) and the attacker object
exists: angle `a = atan2(attacker - enemy)` (`0x414080(dx, dy)` with
dx = attacker.x - enemy.x). Five effects `0x42fdc0(kind 0x4e2d, srcType 4, srcId = enemy id, 1, attacker, 100, 250,
angle = (rand % 3000 - 1500) * 0.001 + a + pi, ... , -1, ..., 200)` are queued, then the clip **0x3d** is played at the enemy
(`0x453c60(this, 0, 0x3d, 0)`). So the blood sprays away from the attacker with a +-1.5 rad
jitter (constants: `0.001` = `0x475218`, `pi` = `0x4751d8`, `3pi/2` = `0x4751d0`).
The same routine, when the record's mark `[3] == 1` (chill) and the enemy's state
`+0x254 == 1` with a hit-stun `+0x27c != 0`: sets `+0x344 = 1`, queues effect
`0x5217 + rand % 4` (ice 21015..21018) with the stun length and plays clip
**0x77**; with `[3] == 2` (freeze) it only sets `+0x344 = 2`. Then the record's extra
effects `[0x22]` (+ `[0x23]` as the chart) and `[0x4a]` (+ `[0x4b]`).

### Kind 9000 (`0x42b9e0`)

**Origin (confirmed 2026-12-11):** record kind 9000 is created only by `0x438a90`, called from the player's blow tick (the caller at ShadowFlare.exe.c line 40852) when the blow state is not 0x15, the Berserker / Power flag `+0x1554` is non-zero, the class `+0x2c == 5`, the blow's frame argument is 0x14 and `rand() % 100 < 33` (a 33 % extra strike). For every id on the blow's target list (`+0x4ac`, count `+0x4aa`) it queues one such record through `0x42fdc0` at the target's id (the same call the spells use), and then `0x452910` / `0x450080` run when the list's check `0x467550(…, 1)` is 0.

On the first tick `+0x298 = 1` and `+0x29c = rand % 15`; `+0x2a0 = 1` once the
counter reaches that value (the counter then restarts at 0). Then: tick 0 spawns
option 9000 above the target (`+0x20` times 10 as height; offset
(`h/4 + 1`, `-(h/4) + 1`)); ticks 1..10 move the option (`+0x124` lowers by `+0x20` per tick:
a falling object) and slide it toward the target; at tick 11 the option is
dead (`+0xc4 = 1`) and the effect ends. The random delay `rand % 15` staggers the extra strikes of the several targets (the 15 slots are a spread of 0..14 ticks, not a spell).

### Kinds 0x271e..0x2720 (10014..10016) (read in the dispatcher)

`10014` (Medusa, 0x271e): waits `+0x44` ticks, then creates option 10000070 (`0x9896c6`) from the
caster toward the stored angle `+0x28/+0x2c`, 180 units away
(`FUN_004140a0(.., 0xb4)`), box -50..+50, `+0x44` = the count/damage, then
`0x417260(0, 0x16, pos, map, 0)` (a sound/net event 0x16). Returns 0.
`10015` (`0x271f`) = `0x42a300(rec, 0x9896da)`. `10016` (`0x2720`): at tick `+0x44` creates
option `0x9896ee` (10000110) and remembers its position in `+0x298..+0x2a0`; afterwards, once
`+0x18 > +0x44` and the option is gone, spawns the finishing option `0x9896ef` (10000111)
at the remembered point (chart 8, scale 5, box +-240) and plays event 0x16;
if the player is within 2999 units (`0xbb9`) the screen shake `0x412690(.., 0, 8, 6, pos)` is started.

---

## 7. Player hurt `0x443cb0` (the player is `this`, attack record = arg 1, attacker position = arg 2)

Confirmed by reading; offsets of the player in `r3b-structs.md`.

Inputs: record `[1]` = damage kind (3 = magical), `[0]` attacker type (2 = enemy), `[2]`
attacker id, `[3]` hit kind (1 = blow -> blood, 2 = ...), `[4]` damage dice, `[0x20]` element
index, `[0x22]/[0x23]`, `[0x4a]/[0x4b]` extra effect ids and charts, `[0x26]` melee
flag (Counter), `[0x27]`, `[0x28]` knock-back flag, `[0x29]`, `[0x2a]` hit base and
add, `[0x2b]`, `[0x2c]` stagger base and add, `[0x2e..]`, `[0x36..0x47]` per-element
override arrays for magic, `[0x48]` blood flag, `[0x4c]` extra stagger.

1. Damage `D`: `0x412a40(record)` when `[4] > 0`, else 0 (the damage routine
   is in the other half of the exe).
2. **Only the local player is hurt here** (`player index == local`; remote players are
   hurt on their own client).
3. **Magic Shield** (spell state `+0x1628`, magic hit kind 3 only): `D = (100 - T17[0x12](level)) * D / 100`
   (`T17(0x12, level, 0)` = `0x417410(0x12, level)`); if `D == 0` then 1; **if `D > 19` the
   spell is cancelled** (`0x44f6f0(0x12, 0)`). Flash effect option `0x5225` (21029) on the player
   (`0x42fdc0(0x5225, srcType 1, player, ...)`), clip 0x3c, then the shield's MP cost
   `0x44f610(T17(+0x127c, level, 2))` is subtracted from **MP** `+0x1ac`; at MP <= 0 the shield is
   switched off (`+0x1628 = 0`, MP = 0).
4. **Energy Shield absorption** (spell state `+0x15ec`, non-magic hits only, MP `+0x1ac != 0`): the
   whole `D` is taken from MP instead of HP: `MP -= D`, floor 0 (overflow is lost; HP untouched).
   Otherwise `HP (+0x1a4) -= D`.
5. **Death save**: when HP < 1 and the belt/bag item kind 4 number **98000000** exists (`0x4671c0(+0x550, 4, 98000000)`):
   HP = maxHP (`+0x1a0`), MP = maxMP (`+0x1a8`), the item is consumed (`0x466c40`), clip
   0x11 is played (`0x4456d0(0, 0x11, 1)`) and effect option `0x521c` (21020) is created.
   If HP is still < 1: state `+0x314 = 5` (fall) (not when already staggering with `+0x15f0 == 2`:
   `+0x15f0 = 0` otherwise), frame `+0x308 = 0`, `+0x2dc = 1` (state changed).
6. **Durability**: four slots roll `rand() % 100 < p` and lose 1 durability with `0x467550(item, 1)`; a result of 0 (broken)
   triggers a stat rebuild `0x452910` + `0x450080`: `+0x4e8` (p = 20), `+0x4ec` (p = 30), `+0x4f8` (p = 30;
   skipped when `+0x4f4` exists and `0x4672f0(+0x4f4)` is true), `+0x4f0` (p = 20).
7. If still alive and the record's `[0x26] == 1` (melee) and the **Counter Burst / reflect** is on
   (`0x44f7a0(this)` percent plus, when spell state `+0x1630` is on, `T17[0x13](level)`): when the attacker
   is an enemy (`record[0] == 2`) with HP (`+0xd4`... `[0x35]`) > 0, the attacker takes `D * R / 100`
   (halved when its `[0x37] == 100`, at least 1) through its hurt method (vtable +0x14) with a record
   whose hit effect is `0x4e2f + rand % 3` (kind 1, owner = the player); clip 0x3c; with the equipment reflect
   (`+0x1630 == 0`) effect `0x4e2e` (facing toward the attacker) is queued; with the spell,
   if `D > 19` the spell is cancelled and the flash `0x5226` (21030) is queued and the MP cost deducted
   like in 3 (spell off at MP 0).
8. **Stagger roll** (the HP is already lost): table 0x19 (hit rows: 50 rows of
   {chance, stagger}) row `r = min(49, D * 50 / maxHP)`; table 0x1a (element rows, row = resist level + 10 where the
   resist level is `0x44fca0` array entry of `[0x20]`; 0 when below -10): `chance = T19[r][0] (or record[0x29]
   when != -1; for magical kinds the per-element override array `[0x36 + ...]`)` `+ record[0x2a] + T1a[res+10][0] - evasion(0x450d90(this,0,0))`,
   clamped >= 0. If the player is casting (state 0x16..0x24) chance = 9999 (always staggers);
   for non-magic hits during the chain blow states 0xb..0xe chance = 0. `rand() % 100 < chance` -> stagger; else nothing more
   happens (the HP loss stays).
9. Stagger length `L = T19[r][1] (or record[0x2b] / per-element override) + record[0x2c] + T1a[res+10][1] - 0x450d90(this,0,1)`, min 1.
   Knock-back flag `k = record[0x28] != 0` (per-element override for magic; forced 1 when
   `0x450d90(this,0,2) == 1`); if `!k` then `L` is capped at 15. If not already (state 4 with `+0x15f0 == 2`):
   state `+0x314 = 4`, `+0x15f0 = 0`, `+0x308 = 0`, `+0x2dc = 1`, `+0x324 = max(L, 1) + record[0x4c]`,
   `+0x161c = record[0x4c]`, `+0x1578 = k`, `+0x1580 = atan2(player - attacker)` (a double) and when `!k` the facing
   `+0x31c = octant(angle - pi)` (turns toward the attacker).
10. Effects after the roll: record mark `[3] == 1` (chill) with a stagger: `+0x15f0 = 1`, ice effect `0x5217 + rand % 4` (length `+0x324`),
    clip **0x77**; mark 2 (freeze): `+0x15f0 = 2`. Record effects `[0x22]` (+`[0x23]`) and `[0x4a]` (+`[0x4b]`) are queued
    on the player. If `[0x48] != 0` and `rand % 100 < 20`: effect `0x5213 + rand % 2` with chart `rand % 8`.
11. `+0x1588 = 4` if it was 0 (the **hit-shake** timer, confirmed: the player tick counts it down by 1 a tick, and while it is non-zero the body is drawn offset by (+10, -10) pixels on odd values and (-10, +10) on even ones, `0x43637b` area).

Absent: **there is no 5x blood effect 20013 and no sound 0x3d in the player's hurt routine**; both belong to the enemy hurt
routine `0x459690` (section 6). The player gets the chill ice (`0x5217..0x521a`) and clip 0x77 only for the chill mark.

---

## 8. Other functions

* `0x450fb0` **level-up / equipment-change message** (confirmed): builds a multi-line
  text comparing the old record (`+0x1208`) and the new record (`+0x120c`) of
  the stat sheet: `Level %d` (when `+0x24` differs), `HP %+4d`, `MP %+4d` (offset +0x30, +0x38), `Attack Speed %+4d` (+0x28),
  `Walking Speed` (+0x2c), `Strength` (+0x40), `Attack` (+0x44), `Defense` (+0x48), `Hit Rate` (+0x4c),
  `Evasion Rate` (+0x50), `Magical Attack` (+0x54), `Magical Defense` (+0x58), `Magical Hit Rate` (+0x5c),
  `Magical Evasion Rate` (+0x60); then one `Acquired %s` per spell flag that turned on (22 names:
  Transport, Fire Ball, Ice Bolt, Plasma, Hell Fire, Ice Blast, 2 unused, Berserker, Energy Shield,
  Earth Spear, Flame Strike, Dread Deathscythe, Lightning Storm, Medusa, Sonic Blade, Mud Javelin,
  Identify, Magic Shield, Counter Burst, Explosion, Elemental Strike); then, when the class stage
  `(+0x34 == 5)`, `Changed your occupation to %s`, else when the class number differs
  `It is possible to change your occupation to %s` (Hunter, Warrior, Witch, Wizard,
  Mercenary names). The old text balloon (`+0x155c`) is closed and a new one shown for **900 ticks**
  (`+0x1560 = 900`) in colour (0xe0, 0xe0, 0xe0), at screen position `(+0x1564, +0x1568)`.
* `0x4562f0` **input poll** (confirmed): `GetCursorPos` + `ScreenToClient`; for each key entry (0x1c
  bytes `{vk, prev, cur, changed, down edge, up edge, held ticks}`): `cur = (GetAsyncKeyState(vk) & 0x8000) != 0`;
  the mouse buttons 1 and 2 read as 0 when the cursor is outside 0..0x27f x 0..0x1df; `changed = cur != prev`;
  `down edge = changed && cur`, `up edge = changed && !cur`; `held = cur ? held + 1 : 0`.
* `0x4578c0` joins the lines of a text list into one `\n`-separated block (last line ends with NUL).
* `0x458080(up, down, up2, down2, confirm, cancel)` choice list: confirm plays clip **0x39** and stores the highlighted
  index; cancel with an `invalid` item stores -1; up/down move the highlight within 0..count-1 (`+0x1c`'s `+4`).
* `0x465c30` fills 8 ints with `slotvalue(i) + bonus(i)` (kind 0), `slotvalue(i) + other(i)` (kind 1) or `slot(i)` (kind 2);
  `0x465f80(dest, mode)` writes the item record into a 200-byte block (kinds 0 and 1) / 192-byte (kind 2) / 4-byte (kind 4, coin stack) block; kind 3 (potions) writes nothing (confirmed from the switch on the item kind `+0xc` at `0x465f80`).

---

## 9. The per-tick hotkey handler `0x4429b0` (confirmed; the catalog name "answer box" was too narrow)

`this` = the local player. It runs every tick, takes the key entries of the
Game's key table (entry `k` at `+0x1c * k`, pressed edge at `+0x10`) and the text
box state. In order:

1. If a **choice list** is active (`0x4663a0(DAT_0048ce10) == 1`): the list gets
   `0x458080(UP edge, DOWN edge, LEFT edge, RIGHT edge, RETURN edge, ESC edge)` (keys 6, 7, 8, 9, 14, 13)
   and nothing else runs. If a text box answer is pending, nothing else runs either.
2. If no text entry is open (`+0x404 == 0`):
   * **R** (key 33) toggles `DAT_0048ce80` (run/walk toggle, saved in the save file).
   * A pending **stat rebuild** (`DAT_0048d7d0 == 1`, not busy, no state change pending) runs
     `0x451930`, `0x452910`, `0x450080` and clears the flag.
   * The spell/attack slot request `DAT_0048d52c` (set by the strip UI): 8 = plain attack
     (`+0x127c = -1`, `+0x1288 = 1`), else `+0x127c = DAT_0048d508[slot]`, `+0x1288 = 0`.
   * **ESC** (key 13): with no window open (`DAT_0048ce44 == DAT_0048ce6c == 0`) opens the game menu
     (`DAT_0048ce5c = 1`, sound `0x4170f0`). The window hotkeys: S (key 34, `DAT_0048ce38`), M (28, `DAT_0048ce40`),
     I (24, `DAT_0048ce3c`), X (39, `DAT_0048ce68`), H (23, `DAT_0048ce58`), Q (32, `DAT_0048ce54`), N (29, `DAT_0048ce64`)
     toggle their window and clear the flags of windows that share its screen half (S and M exclude each other; I and X exclude each other;
     the exact exclusion matrix is in the code at 0x442b85..0x442ebf: not tabulated).
   * **1..8** (keys 43..50): use the belt slot `(k % 4, k / 4)`: `0x44a240(item)`; if used, and the backpack
     (`+0x514`) holds another item of the same kind and number (`0x4671c0`), **that backpack item is removed
     instead of the belt item**, else the belt item (`0x466c40`) (the refill-from-pack reading is the only consistent one, but the code carries no comment: behaviour is confirmed, intent is not a fact).
   * **SPACE** (key 15): toggles the companion's INACTIVE flag `+0x15a0`; becoming inactive sets its order `+0x184 = 0`
     (and `+0x188 = 2` if its `+0x168 == 0`); sends action 0x2e.
   * **B** (key 17): lays a mine when `+0x328 > 0` and the cooldown `DAT_0048d5d8 == 0`: cooldown = **10**, `+0x328 -= 1`,
     effect 1000 (the landmine, source type 1, count 0x14 = 20) at the player's position, action 0x2c with the mine
     serial `+0x154c`, which is then incremented.
   * **P** (key 31): Increased-Power mode when `0x451a00(player) == 1`: `+0x15dc = 0` (Berserker off), `+0x1550 = 0`,
     `+0x1554 = 900`, `DAT_0048d724 = 5`, action 0x30.
   * **RETURN** (key 14): `0x441970(player, shift held)` and posts window messages 0x402, 0x404 (open the text entry).
3. A finished text entry (`+0x404 == 1`): mode `DAT_0048d708 == 0` (chat): a non-empty line is logged (`+0x4e0`, colour 0xe0 x3, or
   `name: text` in grey 0xc0 when `+0x438 != 0`), broadcast (`0x4522b0`) and the edit box is closed (messages 0x405, 0x403).
   Mode 1 (**amount box**): the text must be digits only, value `n > 0`; the held stack is `+0x1570`
   (its count `0x4661c0`): `n < count`: a new coin-stack item (kind 4, number 0, count `n`) becomes the carried item `DAT_0048ce34`
   and the stack loses `n`; `n == count`: the whole stack is removed from its list (`+0x1574`: 0 backpack `+0x514`, 1 `+0x51c`,
   else the slot list `+0x520 + idx*4`) and carried; `n > count`: nothing. The carried item plays clip **0x55** (looped flag 1).

## 10. The click chain `0x441c00` (`player_click_world`, confirmed)

Called each tick after the object-click tests. `+0x3f8` = key entries of the player, `+0x3fc` = mouse.
* `+0x588 = 0` (a hold flag) unless LMB is held and nothing else.
* A choice list on screen: the click goes to it (`0x457fa0`) and the function returns. `+0x43c != 0` (sync wait): return.
* `0x445750(mouse)` must say the cursor is in the world area (not over a window); `0x4458c0/0x445a40` tell whether a
  window consumed the click. The mouse is turned into world coordinates with the camera (`DAT_0048cdf4/f8/fc/ce00`).
* **Carried item** (`DAT_0048ce34`): a left click drops it at 200 units in the click's octant
  `{0:(+,+), 1:(+,0), 2:(+,-), 3:(0,-), 4:(-,-), 5:(-,0), 6:(-,+), 7:(0,+)}` from the player (`0x452420`).
* `0x4488c0` (click on a map object) and `0x448740` (companion order click) run first; if either handles the click, stop.
* **TAB held** (companion orders, key 12): LMB edge: order 3 (go to the click) when the companion state `+0x164 not in {7, 9, 10}`
  and the path test `0x4145b0` succeeds; RMB edge: order 5 (dash at the click) only when the companion is within 160 (0xa0) of the player and not already dashing.
  Both send action 0x2e with the order code, the target id (-1) and the click position.
* Else (no TAB), with **SHIFT not held**:
  * LMB edge: `0x448690` (a nonzero return ends the click handling before the walk starts; it scans the hover list `DAT_0048d54c` from the last entry and offers it to `0x449240` (arg 0: a player object with index 0..3 other than the local one) or `0x449a40` (arg 1), each gated by one of two setting words; confirmed) then **walk to the click** (walker mode 0, speed `+0x300` walk or `+0x304` run when CTRL is held
    or `DAT_0048ce80` is on; state request `+0x318` = 2 or 3); LMB held 10 ticks sets `+0x370 = 1` (follow-the-mouse).
  * LMB released and the player was walking by mouse: back to idle.
  * RMB edge: with `+0x1288 != 0` (plain attack selected): facing = octant to the click, state request = `0x450630` (the weapon blow state: 8/9/10,
    0x13/0x14 for bows; for the Warrior class `+0x2c == 6` 8->0xb, 9->0xc, 10->0xd). With `+0x1288 == 0` (a spell is selected, slot `+0x127c`):
    allowed only when the spell state `+0x1440[slot] == 3`, and not for: Identify (17) while `+0x1624 == 1`, Heal (6) at full HP, Berserker (8)
    while `+0x1554 != 0` (Power mode), Sonic Blade (15) without a weapon of subtype 0, 1 or 3, Transport (0) when `0x466460(map) == 0`;
    cost = `0x44f610(T17[slot][level][2])` must be <= MP `+0x1ac`; then state `+0x318 = slot + 0x16`, `+0x1264 = -1`, angle and target `+0x1268..`,
    facing, and **MP is reduced by the cost right here**.
* With **SHIFT held** (stand and attack): LMB edge: blow in place if `DAT_0048d540 == 1` (the attack-mode setting); RMB edge: if `DAT_0048d540 != 1` a blow,
  else the same spell test as above with the extra refusals of Moon (7) and Energy Shield (9) while `+0x1554 != 0`.

## 11. Object clicks `0x449240` (left), `0x449a40` (right), companion orders `0x448b50`, `0x4490b0` (confirmed)

All look the object up by id in the map's object list and first require it in the hover list `DAT_00482df4` with the flag `0x80000000` (`0x417070`).
`0x441580(player, object)` is the gap to the object; the player's reach is `+0x3f4` = **159** (`+0x3f0` = 150 is the walker stop distance).

* `0x449240(id, hold)`:
  * id 0..3: another active player (not the local one): out of reach and not `hold`: walk to them (mode 4).
  * type 0/1 object (stateful scenery) with a linked enemy `+0xec != -1`: the click is redirected to enemy `+0xec + 14000000`. Without a link: out of reach: walk
    to it (mode 1); in reach: face it and, when `+0x410 == 0`, run its `[CHECK]` block (`0x4308c0(runner, player % 10, id)`), state idle.
  * type 2 enemy: ranged weapons (blow states 0x13, 0x14) never walk; melee out of reach walks (mode 1) unless `hold`; in reach and `DAT_0048d540 == 1`:
    face, state request = `0x450630`, `+0x1264 = id`, `+0x1268 = angle`.
  * type 3 ground item: in reach: pick up through `0x4526a0` when `+0x1624 == 0`; else walk.
  * type 5 companion: nothing (returns 0).
* `0x449a40(id, mode)`: type 1: nothing. type 2 enemy: in plain-attack mode (`+0x1288 != 0`) or with the spell conditions
  (`+0x1288 == 0` and, for mode 1, `DAT_0048d540 == 1`) it either casts or blows: **the selected spell is cast at the enemy only for spells
  1, 2, 3, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x15** (Fire Ball, Ice Bolt, Plasma, Flame Strike, Dread Deathscythe, Lightning Storm, Medusa, Sonic Blade, Mud Javelin, Elemental Strike) with the same
  MP check and `MP -= cost`; other spells (Hell Fire, Ice Blast, Earth Spear, buffs ...) fall through to the ground click. Sonic Blade needs a weapon of subtype 0, 1 or 3.
  Without a spell: the weapon blow (Warrior states mapped as above). Types 3 and 5: nothing.
* `0x448b50(id)` (TAB + left click): needs the object in the hover list; type 0 with `+0xe8 == 1` and no link: order 3 to the object's position (target id = object id);
  a linked object redirects; type 2 enemy: order 3 with the enemy's id and position (path test `0x4145b0`, companion state not 7, 9, 10); type 5 (the companion itself or a remote one): when the player
  is farther than the reach it walks (mode 1), when the companion belongs to the local player (`id % 10 == local`) and its state `+0x164 == 2` (idle) `0x4507a0` runs (confirmed: it is not an action but the companion **information text**: it frees the previous text window kept in `+0x1280`, builds a new one from the companion's name (table 0x3c string), its `Level %5d` and the element names, and places it 20 pixels right of and 80 above the companion's screen spot);
  type 3 ground item: order **1** (fetch) with the item id and position. All send action 0x2e and clear the hover entry (`0x412950`).
* `0x4490b0(id)` (TAB + right click): only an enemy: order **5** when the companion is within 160 of the player and not dashing, target id and position copied, action 0x2e.

## 12. Companion dash `0x460a00` (state 9, confirmed unless marked)

Entry (`+0x164 != 9`): state 9, counter `+0x158 = 0`, `+0x168 = 1` (busy), step `+0x248 = 30`, angle `+0x240 = atan2(order target - position)`
(order target `+0x190/+0x194`), facing `+0x10` = octant of that angle, hit-stop `+0x250 = 0`, anim frame `+0x24c = 0`.
Per tick (when `+0x250 == 0`): counter < 10: the frame advances `counter / 3 + 1` (windup, no movement). Counter >= 10: the position moves toward
`pos + step * (cos, sin)` through the wall-sliding mover `0x414990` (box `+0x20`), `step += 8` (so 30, 38, 46, ... = `30 + 8 * (counter - 10)`),
the frame advances 5; from counter 18 (`> 0x11`) the visibility entry `+8` (layer 2) of the object's `+0x3c` array is set to 1 (confirmed at `0x460a00`; `0x45ff50` clears it again; r4-effects-tick.md section on the spell creation).
The clip `0x5f` is played at counter 0 when column 6 of table `0x3c` for the owner's class (`+0x214 -> +0x150`) is non-zero.
**Hit test** at counter >= 10 and `counter % 4 == 0`: the box is the companion's own attack box (`+0x138, +0x13c, +0x140, +0x144`, each x 19 / 10 then added to the position),
objects found by `SetJudgementObject` in the main object block; skipping itself and anything not in the hover list. Type 0 object with no link and `+0xe8 == 1`, when the owner is the local player
(`+0x2d0 & 1`): **runs its `[CHECK]`** (`0x4308c0(runner, owner % 10, id)`); with a link the target becomes the linked enemy. Type 2 enemy with HP > 0 and a pass of `0x413e00(+0x104, enemy +0xec)` (the
companion's attack-vs-defence hit roll, confirmed: `0x413e00(att, def)` is true when `rand() % 100 < clamp(att - def, 20, 98)`, one draw): an attack record (owner kind 1, companion id, damage `+0x100`, hit from the owner `+0x154`, `+0xe0`) with hit effect `21000 + rand % 4`
and the enemy's hurt method (vtable +0x14) with a point 100 units behind it along the dash angle; then the hit-stop `+0x250 = 5` (the counter and frame do not advance for 5 ticks), `+0x238 = 1`, and clip **6** at the companion after the loop.
The counter increases only when `+0x250 == 0`; at counter > 27 (0x1b) the state returns to idle (`+0x164 = 2`, busy 0): **29 body ticks (0..28)** plus hit-stops. The object is drawn
on anim 2 with an x/y jitter of +-10 alternating on `+0x228 & 1`.

## 13. Companion explosion `0x461c40` (state 10, confirmed)

Entry: counter `+0x158 = 0`, state 10, busy. `N6` = max frame count of the character's anim 6 (chart 8), `N7` of anim 7.
Counter `< N6`: anim 6 frames (windup). At counter `== N6` (first tick of the blast): clip **0x2d**; the companion is placed at the order target: the
target object (`+0x18c`, an object id; -1 = none) if it exists and `0x4145b0` finds a path to it, else the stored point (`+0x190, +0x194`).
From counter `>= N6`: box `+0x20..+0x2c` = (-320, -320, 320, 320). If the anim 7 cell at `counter - N6` has the status bit **0x40**: clip **0x2e**, the effect `0x5227` (21031: the visual, shake and events 0x1d, 0x17) at the
companion, then an attack record is built from the **owner player's** record (`owner + 0x1dc`, 0x11 dwords; `+0x1b8`; `+0x34`), kind 3 (magical), owner id, with
`T17[0x14][5]` (hit), `T17[0x14][1] + owner +0x1cc` (power), `T17[0x14][0x1e]`, `[0x1c]`, `[0x1d]` (stagger / flags) and effect `21000 + rand % 4`; the level used is `0x451e60(owner, 0x15)` (read as written: slot 0x15, the Elemental
Strike's level, while the table row is 0x14: possibly an original quirk, flagged for a check). Every object in the 640 x 640 box (hover-listed, not itself) that is an enemy with HP > 0 and passes `0x413e00` is hurt through its vtable +0x14
with the blast centre as the attacker point (`+0x238 = 1`). At counter `== N6 + N7 - 1` the state returns to idle. Total `N6 + N7` ticks.

## 14. New character `0x440f70` (initial values, confirmed)

Per-class tables: `+0x158c` = row count of table 0x3c, `+0x1590`/`+0x1594` arrays (first filled with 1). Equipment: the body slot `+0x4ec` gets item kind 1 number 0 (the Leather Cloth);
others empty. A new game (`DAT_00482dd0 == 0`) adds, to **both** the backpack list (`+0x514`) and the belt list (`+0x518`), 4 items of kind 3 number 0 (HP Potion) and 4 of kind 3 number 10000000 (MP Potion), placed at (0, i) and (1, i) (backpack) or (i, 0) and (i, 1) (belt) for i = 0..3.
`+0x3f0 = 150`, `+0x3f4 = 159`; the 0x160-byte record is copied to `+0x10`; spell arrays `+0x1440` (22) = 0, `+0x1498` (22) = 1, `+0x14f0` (22) = 0; `+0xec` 100 bytes = 0x10; base stats from table `0x385 - sex` (`+0x28`)
rows 0..12 column 0 into `+0x38, +0x3c, +0x40, +0x48, +0x50, +0x54, +0x58, +0x64, +0x68, +0x5c, +0x60, +0x6c, +0x70` (`+0x44 = +0x40`, `+0x4c = +0x48`); `+0x160 = 10`; **mines `+0x328 = 5`**; companion INACTIVE `+0x15a0 = 1` (inactive until SPACE);
box `+0x2e8..+0x2f4` = (-80, -80, 79, 79); `+0x2d8 = 1`; `+0x127c = -1`; `+0x1280 = -1`; `+0x155c = -1`; effect-anim ids `+0x354/+0x358 = 500`, `+0x35c..+0x368 = 503, 504, 501, 502`; the body sheet `+0x33c/+0x340` = 600 (sex 1; extra ids 603, 604, 601, 602)
or 700 (703, 704, 701, 702); one tint cell array per part of that sheet (int 1 and three shorts 1000).

## 15. Save writer `0x44b580` (confirmed; OpenSF `sf_ssv_serialize` matches the encoding)

File = 16-byte tag `ShadowFlare0005` + the 0x160-byte record (`+0x10`) + int body length + one random byte (`rand() & 0xff`) + int checksum + body. The body: the 11 equipment slots in the order
`+0x4f4, +0x4e8, +0x4ec, +0x4f8, +0x4f0, +0x4fc, +0x500, +0x504, +0x508, +0x50c, +0x510` (flag 0/1, then kind, number, flag `0x427b40`, 8 bytes, record length `0x465ea0`, record `0x465f20`);
backpack (+0x514), belt (+0x518), `+0x51c` lists (count then items as above); global arrays `DAT_0048ceb4/b8` (NET flags), `DAT_0048ceac/b0`, `DAT_0048cec0/c4`; 22 + 22 + 22 spell dwords (`+0x1440`, `+0x1498`, `+0x14f0`);
the 8 quick slots `DAT_0048d508`; the per-class tables (`+0x158c` count, `+0x1590`, `+0x1594` after storing the current class values); `+0x328` mines; `DAT_0048ce80` run toggle; map number and `+0x64` of the current map
(`+0x15a4`, `+0x15a8` set from the map just before); 10 dwords at `+0x55c`; the 10 slot lists from `+0x520`; the four lists from `+0x548`; `DAT_0048d7bc` and the 4 x 2 dwords at `DAT_0048d7c0`.
Encoding: checksum = 32-bit sum of the **signed** plain bytes; each byte is XORed with the random byte; each result is replaced by its **index in the 256-byte table** (stored byte = position of the byte in the table).
The path is `0x427b20(DAT_00482dcc)`. Returns 1 on success, 0 when a file write fails.
