# RE round 3a: 0x401000..0x418000 (boot, window, UI, combat formulas, visuals)

Source: `ShadowFlare.exe` (Ghidra decomp, with objdump of `ShadowFlare.exe.orig.bak`
where the decomp was garbled: the player level-up 0x412fb0 and the blackjack hand
value 0x4036d0), read 2026-12-10. `confirmed` = read in the function; `guess` =
inferred. Offsets are in `r3a-structs.md`; differences with OpenSF are in
`r3a-divergences.md`. Network branches are only mentioned where they change
single-player play. Hex numbers are code addresses unless they are written
`+0x..` (a field offset) or `T<n>` (a `Table.Tbd` table number).

| range | what |
|---|---|
| 0x4013a0..0x402b00 | the game object (mutex, window, config file, key and click hooks, state switcher) |
| 0x403020..0x403950 | screen helpers, the occluder fade, the blackjack table logic |
| 0x4039f0..0x404ee0 | the bottom bar and the UI dispatcher |
| 0x404ee0..0x410360 | windows: spell bar, status, item, magic, tooltips, map, missions, help, dye |
| 0x4103c0 | the ESC options window |
| 0x412220..0x412950 | banners, credits, camera shake, asset loading, click marker |
| 0x412a40..0x413fd0 | combat core: damage, hit roll, level-ups, companion stats |
| 0x414080..0x414990 | geometry: angles, octants, box gap, free-area test, swept move |
| 0x4165d0..0x417f30 | pick list and pick box, window mode, spell tables, loot roll, epilogue, masks |

The functions that were already described in `docs/formats.md` are re-read here only
where noted ("not re-read in r3a" = the catalog name and summary come from
formats.md and were not re-checked against the code this round).

---

## 1. Boot, window and the main object (0x4013a0..0x402b00)

The game is one big object (the "UI" object, passed as `this` to nearly every
function in this file; its fields are in `r3a-structs.md`, section "UI object").
Global words used below: `DAT_00482770` hInstance, `DAT_00482778` HWND, `DAT_00482d10`
the UPDIB (picture packets), `DAT_00482d14` RPGSCRN, `DAT_00482d18` DBFCONTROL
(the drawing thread / double buffer), `DAT_00482d20` the CHARANIM block, `DAT_00482d28`
DSOUND, `DAT_0048d4e4` the RPG_TABLE (`Table.Tbd`), `DAT_00482db0` the network mode
(0 single, 1 server, 2 client), `DAT_0048d8b8` window mode (1 window, 0 full screen).

* `0x4022e0` (WinMain core). `FUN_00401550("SHADOW FLARE for WIN Denyusha ...")`
  makes a named mutex; if it already existed the program returns 0 (**only one copy
  runs**). Then `0x401eb0` reads `SFlare.Cfg` into the object; the command line goes
  through `0x4014a0` (`/w` or `/W` sets window mode 1, `/f` or `/F` sets 0; every
  other character ignored, SJIS double bytes skipped); `0x402520` makes the window;
  ShowWindow, UpdateWindow, SetFocus; `0x4016b0` loads the resources; then a loop that
  `WaitMessage()`s whenever the queue is empty (the game logic does not run on the
  message loop: it runs in the DBFCONTROL thread's frame callback, `0x41e4f0`).
* `0x402520`. Window class name "SHADOW_FLARE" (string `0x47d520`, underscore; read from the exe 2026-12-11), style 8 (CS_DBLCLKS), WndProc `0x402b30`,
  icon resource 0x65, arrow cursor. Caption "ShadowFlare for Window98/Me/2000" (string at `0x47d4fc`, read from the exe 2026-12-11; there is no "/XP"). The window is 640x480 created with the
  style and ex-style that DBFCONTROL gives for the mode in `DAT_0048d8b8`, at the
  position DBFCONTROL gives; then `0x401580` resizes so that the **client** area is 640x480.
* `0x4016b0` (resources, confirmed). Creates `System/Common/Pattern/Font00.njp` and
  `Font01.njp` with FONTMAKER (6x12 cells, font name string `0x47d104`/`0x47d0d0`) if
  they are missing; creates an IME context and **detaches IME from the window**
  (`ImmAssociateContext(hwnd, 0)`), sets the composition font; sets up a text-input
  object (`0x4562d0`, size 100), DSOUND (`Initialize(hwnd, 1000)`: 1000 sound slots of 0x114 bytes, read in `RKC_DSOUND`), UPDIB (`Initialize(2, 0x20, 9000, 1)`: 2 video-surface blocks of 0x20 (32) surfaces each, 9000 Upd slots, and the last `1` creates the high-speed-mode object; read in `RKC_UPDIB`), reads the permanent Upd list at `0x47d158`
  (pairs id / file until id -1), reads `Waiting.njp` into slot 2, draws three full-window
  bitmaps (640x480 24-bit title picture, 640x480 black, 64x32 and 24x24 cursor
  pictures), starts DBFCONTROL with a 640x480 surface and a paint callback, plays
  `Voice00.Voc` loading (`System/Game/Voice/Voice00.Voc`) and enters the title state
  by `0x4023d0(0, 0)`.
* `0x4023d0(state, arg)`: waits (Sleep(1) loops) until DBFCONTROL finished drawing; tears
  down the current state (`+0x59c`: 0 title `0x420df0`, 1 select `0x421bf0(this+0x620)`,
  2 game `0x41d880(this+0x684)`), then sets up the new one: 0 `0x420c40(this+0x5bc)`,
  1 `0x421a00(this+0x620, arg)`, 2 `0x41d3f0(this+0x684)`. Stores the new state.
* `0x401b90` (release): StopAll on DBFCONTROL, wait for drawing, leave all three states, release sound,
  IME, the network, the three tables, the screen objects and the text object. Called when
  WM_USER+6 (0x406) comes (the options window posts it, and the shutdown thread `0x402240`).
* `0x4013a0` destructor: CloseHandle(mutex +0xb150) and destroys four DIBs and the window object.
  `0x401460` / `0x401480` lock and unlock that mutex (WaitForSingleObject INFINITE / ReleaseMutex).
* `0x402920` (present): builds a 640x480 24-bit DIB from the back buffer (`DAT_0048d720 == 1` picks
  `DAT_00482cdc`, else `DAT_00482ce8`), then draws the **cursor/overlay picture** on it: with
  `DAT_0048d8d4 == 2` (title waiting for input) at `(DAT_0048d8e0 + 0x250, 0x1c2)`
  from `DAT_00482cf4`, else at `(0x23c, 0x1bb)` from `DAT_00482d00`. Full screen: both DDraw
  surfaces get the DIB; window: it goes to the DC.
* `0x402840` (key up), `0x4026e0` (key down), `0x4028a0` (click): `GetAsyncKeyState(VK_SHIFT/VK_CONTROL)`
  results are thrown away. Key down: `0x13` Pause sets `DAT_0048d70c = 1`;
  `0x70..0x78` (F1..F9) set `DAT_0048d52c = key - 0x70`; `0x91` ScrollLock sets `DAT_0048d760 = 0` only if it was -1
  (**credits trigger**, see 0x412380); `0xF0` (CapsLock on this layout) sets `DAT_0048d7d0 = 1`. Key up:
  `0xd` Enter: if the title state `DAT_0048d8d4 == 2` and `DAT_0048d8d8 == 1` then state 3; `0x2c`
  PrintScreen sets `DAT_0048d71c = 1` unless `DAT_0048d8cc` (it is not allowed in a menu). Click
  `0x4028a0`: title state 2, click inside x 0x250..0x273, y 0x1c2..0x1d7 gives state 3.
  OpenSF's key binding file replaces these hooks (not an original behaviour).
* `0x401eb0` / `0x401d10` (`SFlare.Cfg`, 16 ints = 64 bytes, confirmed, `sf_sfcfg` implements the reader):
  order `+0xb148` (window flag; any non-zero is stored as 1), `+0xadc0` (semi-transparent shadow),
  `+0xadc4` (semi-transparent objects), `+0xadc8` (display darkness), `+0xadb8` (hud layout flag),
  `+0xadd0` (read and then **forced to 1**), `+0xadd4` (save image), `+0xafc4` (click range, out of 0..4 -> 2),
  `+0xafc8` (click range ON; non 0/1 -> 1), 5 ints at `+0xafcc` (click priority; must be a permutation of
  0..4, otherwise the whole file is refused and the object keeps its constructor values),
  `+0xb174` and `+0xb178` (sfx and bgm volume, clamped to -10000..0). Each read
  failure aborts the load. The writer writes the same 16 ints, **only when the game exits through
  "Save and Exit"** (WM_USER+6 path). The Esc window edits other globals (`0x48d8b8`, `0x48d534`, ...); the
  object fields above are what the file keeps. Mapping (confirmed 2026-12-11): there is no copy. The object is the static application object at `0x482770` (`0x402260..` pass `ecx = 0x482770`; `+0x8` is the window handle `0x482778`; the game object sits inside it at `+0x684 = 0x482df4`), so its fields ARE the globals: `+0xb148 = 0x48d8b8` (windowed), `+0xadc0 = 0x48d530`, `+0xadc4 = 0x48d534`, `+0xadc8 = 0x48d538`, `+0xadb8 = 0x48d528`, `+0xadd0 = 0x48d540`, `+0xadd4 = 0x48d544`, `+0xafc4 = 0x48d734`, `+0xafc8 = 0x48d738`, `+0xafcc = 0x48d73c`, `+0xb174 = 0x48d8e4`, `+0xb178 = 0x48d8e8`.
* `0x4021b0`: finds the first of `Save/0000.Ssv` .. `Save/0005.Ssv` that cannot be opened and returns its name
  (6 slots; returns 0 when all exist, the title then hides NEW GAME).
* `0x401600`: copies CF_TEXT from the clipboard into a buffer (used by the text-input box for paste).
  Returns 1 ok, 0 if the buffer is too small (its size is written back), -1 / -2 / -4 on failures.
* `0x401520(n)`: `n` decimal digits, each `rand() % 10` (first digit most significant). `0x417550` calls it with 9
  to pick an index into a weighted list of candidates: it consumes 9 `rand()` calls (OpenSF `sf_loot_rand9`).
* `0x4024e0`, `0x402510`, `0x4026c0`, `0x4026d0`, `0x403020`, `0x403040`, `0x403050`, `0x4030b0`, `0x4030d0`,
  `0x4032a0`, `0x403520/30/40/50`, `0x417ea0`, `0x417ec0`: trivial constructors, accessors and copiers (see the
  catalog). `0x403540(map_object)` returns the map object's ground block (+0x3c); `0x403520` +0x34,
  `0x403530` +0x38 are the two object blocks the world drawer swaps.

## 2. World drawing helpers

* `0x4030f0` (the world draw). Gets the visible-area packet number of the current DBF, then if the screen is
  not fully covered by a window (`0x417bd0 == 0`, i.e. not in the epilogue): sets the host screen of two
  OBJECTDISP lists; fills the **ground block** packet (position, area `+0x8..`, size from `+0x40/+0x44`); builds the
  shadow object list from the two object blocks (`+0x34`/`+0x38` here are `param_1[3].top/right`) into list 14,
  sorts it; builds the display object list (same two blocks) into list 0, sorts it; if
  `DAT_0048d534 == 1` (Semi-transparent Objects) calls `0x4032c0` on it; then queues the shadow list (priority 1)
  and the display list (priority 0) at layers `0xe` and `1`. Finally swaps `param_1[3].right`/`.bottom` (double
  buffering of the object block) and releases the one just used.
* `0x4032c0` (occluder fade). Only when the option is on. Finds the local player's display cell (character number
  equal to `0x434cd0(DAT_0048ce0c)`), converts its position with CalcRealPos, makes a box 50 wide x 60 high
  standing on the feet (`x +- 25`, `y - 60 .. y`), collects the display objects of both blocks intersecting it, and for
  each object **drawn after the player** (index >= the player's) that is in that box and whose status has bit `0x2000`
  clear sets its translucency to **500** (permille) when: it has no character (scenery, number -1), or its character
  number is >= 10000000 and the object is gone / is class 0 with `+0xe0 != 1` / has a class outside 1..5.
  Objects of class 1..5 (the enemy / companion / people classes) and the four players are not faded. Class 0 with
  `+0xe0 == 1` is not faded either (resolved 2026-12-10: `+0xe0` is the scenario object's floor-layer flag, Mct raw[10]; see formats.md "The occluder fade").
* `0x4165d0(list, x, y)` builds the **pick list** for the mouse. It reads the click priority (`+0xa940` = the selected
  "click range" index 0..4 maps through `{1, 3, 0, 2, -1, 4}` to a size 0, 0xc, 0x10, 0x18, 0x30 px box around the
  cursor, here `local_40[6..10] = 0, 0xc, 0x10, 0x18, 0x30`), takes all display objects in the box, keeps those that are not
  players (`< 0` or `> 3`), whose status bit `0x80000000` passes `0x417070`, whose class has a non -1 priority
  rank (`local_40 = {1, 3, 0, 2, -1, 4}` indexed by class 0..5: class 4 has no rank, so it can never be picked) and whose
  rank equals the pass number (0..4); the passes run in order, each pass sorted by distance from the click point
  (`0x414310`, nearest first), objects that pass `CheckDisplayObject` (hit test on the picture) before the rest.
  At the end the players are appended and sorted by distance from the click. The list is stored in `+0xa758`
  (`0x40ede0` rebuilds it every tick at the mouse world position).
* `0x417070(this, charno, mask)`: status word AND mask: for a player (0..3) from `+0x2d0` of the player object; for
  an object (>= 10000000) the object's `+8`; any other number returns -1 (all bits set).
* `0x416fb0` / `0x417b10`: the **view mode**. `0x416fb0` reads the window flags into one word: bit 0 (value 1) =
  a left-half window: `0x48ce3c` (the ITEM window, `+0xa048` of the game object at `0x482df4`; confirmed 2026-12-11), `0x48ce68` (`+0xa074`); bit 4 (0x10) = right-half windows `0x48ce38`, `0x48ce40`, `0x48ce48`,
  `0x48ce4c`, `0x48ce50`, `0x48ce64`; `0x11` = full-width windows: `0x48ce44` (trade / game table), `0x48ce54` (mission list),
  `0x48ce6c` (blackjack), `0x48ce58` (help). It also outputs the world shift: mode 0x10 -> x 0x140, mode 0/1 -> 0.
  `0x417b10(world_x, world_y)` turns a world point into a screen offset relative to the player
  (`CalcRealPos`) and re-centres it on `(0x140, 0xf0)` shifted by `+-0xa0` for left/right-half windows (the
  camera moves half a window so the player stays in the free half).
* `0x417300`: puts the dialog balloon of the NPC or enemy being talked to (`+0xa01c` item 1 kind) next to its head
  using the same projection. Read 2026-12-11: when the item at `+0xa01c` is of class 1 (`0x4663a0`), it takes that item's balloon window (`0x457f10`), finds the speaker on the current map (the object id the map keeps, `0x4308a0`), projects the speaker with `0x417b10`, and places the balloon (rectangle x, y, w, h from `0x457690`) centred on the speaker's screen x plus 12, with its bottom edge 16 px above the speaker's screen y plus the map's y offset (`+0x28`); `0x4576b0` stores the rectangle. Called once a tick from `0x41e4f0`.

## 3. The blackjack table (0x403560, 0x4035a0, 0x4036d0, 0x4037c0, 0x403820, 0x403860, 0x40da90)

A small card game opened by a script (the table window flag is `0x48ce6c`; `FUN_00430540` tells the script when it
ends). State block at `0x48d7f0` (the `this` of the helpers; the UI draw uses `DAT_0048d87c..0x48d894`).

* Layout of the table object: `+0x00` count of hand A, `+0x04..` hand A cards, `+0x44` count of hand B,
  `+0x48..` hand B cards, `+0x98` a flag set to 1 by the reset.
* A **card** is a word: bits 16..18 = suit (0..3 four suits; 4 = the joker), bits 0..15 = rank 1..13 (0 for the
  joker), bit 31 = face down. `0x4035a0(which, hit_two, hidden)`: `which == 1` deals to hand A else to hand B;
  `hit_two == 1` means the joker is in the deck (53 cards instead of 52). It draws `rand() % 52 (or 53)`, suit
  = n / 13, rank = n % 13 + 1 (n = 52 gives suit 4, rank 0) and **repeats until the card is not already in either hand**.
  Note the rule to the call: in the 0x40da90 calls the second argument is always 0, so the joker never appears in
  this build.
* `0x4036d0(which)`: hand value. Ranks 1..9 count 1..9 (rank 1 = ace is *flexible*), ranks 10..13 count 10, the joker
  is flexible too. Flexible cards are counted after the others: with `f` flexible cards and the rest summing to `s`,
  remaining room `r = 21 - s`, `t = f + 10`: for each flexible card, if `r >= t` it counts 11 (`s += 11, r -= 11`) else 1
  (`s += 1, r -= 1`), then `t -= 1`. A total above 21 returns **-1** (bust).
* `0x4037c0`: result: `v0 = value(hand B = house)`, `v1 = value(hand A = player)`; `v0 < v1` -> 1 (player wins); `v1 < v0` -> 2 (house wins); equal:
  if the value is 21 a two-card hand beats a longer one (house with 2 cards beats a longer player 21: 2; player with 2 beats a longer house 21: 1); everything else 0 (tie, including both bust).
* `0x40da90(this, tick, 0)`: runs only when `param_2 == 0` and draws the table (sheet 0xe set 0xf, table picture pattern 0x41 at 0x20,0x28, clip 0x20,0x28..0x25f,0x177).
  **Hand A (count `+0`, cards `+4`) is the player, hand B (count `+0x44`, cards `+0x48`) is the house** (the HIT click deals to A, the house draws to B until it
  holds more than 16, i.e. 17 or more). Timeline from the start of the window (counter `DAT_0048d878`): deal at 15 (house, visible), 30 (player), 45 (house, **face down**),
  60 (player), each with clip **0x2c**; then the player's buttons, only on counters that are a multiple of 15: HIT x 0xe6..0x147, y 0x152..0x171; STAND x 0x150..0x1b1 same y.
  HIT: clip 0x2c and a card for A; a bust (-1) ends the hand with `DAT_0048d880 = 200`. STAND reveals B and lets the house draw one card per 15 ticks. When the result
  timer `DAT_0048d880` is armed (200 ticks) the result `0x4037c0` is computed once: 1 (player) plays clip **0x40**, 2 (house) clip **0x41**; at 0 the window flag `0x48ce6c` clears
  and `0x430540` tells the script. OpenSF `src/core/card.c` matches this (value, result, deal order); the deal / result sounds are played since 2026-12-10 (`card_clip`, formats.md).

## 4. The bottom bar (0x4039f0, 0x403950, 0x4088b0, 0x404ee0, 0x4050f0, 0x405590)

Bar art is UPDIB sheet 0xb, set 5 (`Bar.njp`) and 0xe/4 (`Status.njp`): `0x4039f0` draws on sheet 0xb. All coordinates are
the engine's 640x480.

* Companion gauge (`0x4039f0` first block, confirmed): packet pattern 0x1e (frame); when the companion exists
  (`Pl+0x458` class 5 object `iVar7`): hp = `+0xfc`, max = `+0xf8`; width `w = hp * 0x6d / max` (0x6d = 109), forced 0x6d at full
  HP, nothing when it computes 0; blinking tint **1500** on `(counter+0xa0a4) & 3 < 2` when `w * 100 / 109 < 30`; clip rect
  `(0x6e - w, 0x18c, 0x6d, 0x196)`; then pattern 0x20 when the owner's INACTIVE flag `+0x15a0 == 1` else 0x1f.
* Fixed layers: pattern 7, pattern 8 (layer 5); pressed-button flashes: pattern `0x11`, `0x12`, `0x10` with tint 300
  when `+0xa07c`, `+0xa080`, `+0xa084` are set (they are cleared after one draw); pattern `0xb - (+0xa08c != 0)`
  (so **10 when running, 11 when walking**).
* Level number (confirmed): counter `+0xa038` (starts at -1, then takes the displayed level `Pl+0x194`). While it differs from the level: below
  10000 it jumps to 10000, from 10000 to 10007 it counts up one per tick, at 10008 or more it snaps to the real level (so a level-up plays a pop of 8 ticks).
  The digits are Bar patterns `0x13 + digit` drawn by `0x403950` at y `0x1dd`, x = `{one digit: 0x3c; two: 0x38 (tens), 0x41 (ones); three: 0x33, 0x3c, 0x45} + 8`.
  Scale in permille: ones digit 1500 at counter 10000, then `0x195ae2 - 166 * counter` (1500, 1334, 1168 at 10001..10003... the code reads 10001..10003), else 1000; the tens digit
  1500 at 10004 then `0x195cd4 - 166 * counter` for 10005..10007; the hundreds digit 1500 at 10008 then `0x195f6c - 166 * counter` (10009..10011, never reached). The digit is drawn
  shifted by `(scale * 8 / 1000, scale * 12 / 1000)` so it grows from its centre.
* HP bar (`+0x1a4` / `+0x1a0`, pattern 0 / 2 / 1, clip rows y 0x1a9..0x1b4, x from 0x51): target width
  `w = hp * 0xce / hpmax` (206 max), at least 1 if hp > 0. `+0xa028`... the displayed width `D` (stored at `+41000`)
  moves **2 px per tick** toward `w`; when HP falls the old part `[w+0x51 .. D+0x50]` is drawn from pattern 2 (the
  "lost" trail) and the new part from pattern 0; when it rises the new part comes from pattern 0 and the rest
  from pattern 1. Each tick `fps * 2` spark slots (`+0xa254..` arrays of 128 ints) roll `(rand & 0x7f) / 0x78`
  (about 1 in 16) to start a spark at a random place under the bar (**pattern 6 of sheet 10, layer 7**), travelling
  with a quadratic path `x = n * n * s / 200` and a 2-5 px y wobble; MP bar the same with `+0xa3d4` arrays and a spark
  chance of exactly "equals 1" (about 1 in 16).
* MP bar (`+0x1ac` / `+0x1a8`, pattern 3): width `mp * 0xce / mpmax`, easing **4 px per tick**, clip rect
  `(0x6a, 0x1c4, +0x69.. , 0x1cf)`.
* Mine button: pattern 9 when the carried mines (`Pl+0x328`) are > 0; a countdown `+0xa7e4` hides it while it is
  non-zero (nothing in this range sets it).
* Power button: if `0x451a00(player) == 1` ("increased power ready"): pattern 0xc, tint `800` when `(+0xa7ec & 3) > 1` else `1000`
  (the counter `+0xa7ec` counts frames, reset on kills in `0x4134a0`); else if `+0xa930 > 0`: pattern 0xd (pressed) and
  decrement. Pattern 0xf is always drawn.
* EXP bar (confirmed): shown unless level == 100 (`Pl+0x34`): `w = exp * 0x6d / T13[level - 1]` (64-bit multiply and
  divide), `w = 0x6d` if exp >= need, `0` -> skipped; **tint 1500 on `(tick & 3) < 2` when `w * 100 / 109 > 89`**; clip rect
  `(0x212, 0x18b, +0x211+w, 0x194)`; pattern 0xe.
* `0x404760` (the dispatcher, `this`, tick, the mouse and 50 draw parameters passed through): `Pl = 0x434cb0(+0xa018)`;
  if the STATUS window flags `+0xa044` (page 1, global `0x48ce38`) or `+0xa04c` (page 2 = the MAGIC window, `0x48ce40`) are set (confirmed 2026-12-11 from the dispatcher's flag tests: these are the two pages of one STATUS / MAGIC window, the ITEM window is `+0xa048`): draw Status.njp pattern 5 (page 1) or 6, then `0x405750` and
  `0x407a60`; `+0xa054` (the warehouse, `0x48ce48`) or `+0xa058` (the tabbed storage, `0x48ce4c`): Status 14, 15, and for the tabbed one pattern 0x49 and ten tab icons (`0x4b + i`, lit `0x55 + i`, `0x4a` when the tab is unavailable; the tab list is `Pl+0x55c`, current `Pl+0x558`), `0x409000`, `0x4090b0` (they were once taken for the magic and class-tab windows);
  `+0xa050` (`0x48ce44`, the trade window, full width): patterns 7, 8, 9 and `0x408f50`;
  `+0xa074` (`0x48ce68`, the SPECIAL ITEM window of key X, left half; reconciled 2026-12-11 with formats.md "Window flags and keys": the test at `0x404a75` runs `0x40f900`, which draws the button pattern 0x65 and 0x72 / 0x73, then `0x408db0`; it is set with the ITEM flag by the click at x 0x177..0x1ba, y 0x189..0x192, `0x4463ae`, not a trade window); `+0xa048`: patterns 2, 3, 0/1, 0x74/0x75, `0x406aa0`, `0x408a80`; always `0x407170`; `+0xa05c`
  warp list `0x40c950`; `+0xa060` mission `0x40cea0`; `+0xa070` map `0x40d4d0`; `+0xa078` blackjack; `+0xa064` help `0x40e710`;
  `+0xa068` options `0x4103c0`; `+0xa06c` dye `0x40f9e0`. The slide state `+0xa0a8` is advanced:
  any window open -> 1 (when 0), none open -> 4 (when 2). `0x4088b0` runs the slide (see below), and the held-item cursor
  `0x4087b0`; `DAT_0048ce40 == 0` clears the pressed spell `+0xa710`; when no mouse button is held
  (`Pl+0x3f8 +8 == 0`) the spell slot assignment `0x404e40` runs and `+0xa710 = -1`; finally the bar icons `0x404ee0`,
  `0x4050f0`.
* `0x4088b0` (bar slide, `+0xa0a8` / `+0xa0ac`): Status.njp pattern `0x1b..0x1f` at x 0x12d: state 1 slides the button
  from y `0x19d - t` for 20 ticks; state 2 cycles patterns `0x1b, 0x1c, 0x1d, 0x1e, 0x1e, 0x1d, 0x1c, 0x1b` (4 ticks each);
  state 3 closes all windows (`0x4170f0`) unless the trade / table window is open and the player is not trading
  (`Pl+0x588`), shows 0x1f, goes to 5; state 5 / 4 slides down from y `0x189 + t` for 20 ticks then to 0. (Confirmed motion. Read 2026-12-11: it is a decorative marker above the middle of the bar, not a button: it slides up while any window is open and down when all are closed. State 3, the one that closes all windows, is never entered (the only writers of `+0xa0a8` store 0, 1, 2, 4 and 5) and no click test exists for the marker.)
* `0x404ee0` (spell bar): eight slots from `+0xa714` (spell index or -1): start x `0xe0`, `0x158` with a right half window,
  `0x7c` with the left half; each slot is `0x10` px wide (`0x1a` for the selected one `Pl+0x127c`), `+4` px before slot 0 and
  every four slots; known spells (`Pl+0x1440 + 4 * i == 3`): pattern `4 + i` of sheet 0xa, the chosen one pattern `2 + i` of
  sheet 9 at y 0x17e; empty or unknown: pattern 3 at y 0x188. The Attack/Magic switch at the end: pattern 0 (sheet 9)
  when `Pl+0x1288 == 1` else pattern 2 (sheet 0xa).
* `0x404e40(mx, my)` (spell slot click): the slots are at `x = 0x1d + 0x20 * k` (width 0x20), y 0x164..0x183: dropping the
  pressed spell (`+0xa710`) removes it from any slot that held it, stores it in slot `k` and plays **clip 0x3a**.
* `0x4050f0(tick, click)`: not in a "view mode 1" (left window open). Draws or hit-tests the ITEM-low-durability icon (via
  `0x44faa0`; blinks when `+0xa0a4 % 20 < 10`, solid when `0x44faa0(.., 0) == 1`) at `(0x268, 0x168)` pattern 2 of sheet 0xb;
  click x 0x268..0x27f, y 0x170..0x17f toggles the ITEM window flag `0x48ce3c` (after clearing 0x48ce30/50/54/64/58), refused
  while a window flag `0x48ce44` / `0x48ce6c` (trade, table) is set. The mission icon (pattern 0, shown when any `QUESTn` of the table at `+0xa0c4`
  is 1) sits at `0x280 - 0x18` (or `0x280 - 0x30` when the ITEM icon is also shown) and toggles the Mission List
  `0x48ce54` (calls `0x4170f0` first). The name of a mission just taken (`+0xa90c` frames, row `+0xa908`, table 41 string
  inside Japanese quotes, `0x47d530`) is drawn centred right of the icons at y 0x170 and is clickable the same way.
* `0x405590(tick, layer, value, x, y, colour)`: integer printer; value 0 prints "0"; digits are drawn right to left, 8 px
  apart, black at `(+1, +1)` first, then the colour (colour index 0, 1 or 2 from a small table, read 2026-12-11: 0 = (0xe0, 0xe0, 0xe0) white, 1 = (0xe0, 0x40, 0x40) red, 2 = (0xe0, 0xc0, 0x80) tan; the black shadow is drawn at (+1, +1); the value 0 prints a single "0").
  Used by the STATUS window's numbers.
* `0x403950(tick, x, y, digit, scale)`: digit 0..9 -> Bar pattern `0x13 + digit` of sheet 0xb with tint 1000, scaled by `scale / 1000`
  around `(x - scale * 8 / 1000, y - scale * 12 / 1000)`.

## 5. Windows

All windows are drawn every tick by `0x404760` and take clicks through the same function with a different
parameter. The mouse is `*(*(Pl+0x3fc))` (x) and `[1]` (y); `Pl+0x3f8` is the mouse state object (`+0x8` held, `+0x10` pressed
this tick, `+0x2c` right pressed (confirmed: the input entries are `.data 0x47fac0`, entry 0 = VK_LBUTTON, entry 1 = VK_RBUTTON, 0x1c bytes each, `0x4562f0` fills held `+8`, press `+0x10`), `+0x158`, `+0x17c`, `+0x198` more buttons).

* **Item window** (`0x407170`, `0x406aa0`, `0x408db0`, `0x408f50`, `0x409000`, `0x4090b0`). `0x407170` draws the nine worn
  items (`Pl+0x4e8..0x508`) at the fixed cells of a table (x 0x230, 0x58 ... y 0x10, 0x1e0 ...; **the shield is drawn at 30 %
  opacity (300) when the weapon is two-handed** `0x4672f0`), the backpack list (`Pl+0x514`) at `(x * 0x20 + 0x150, y * 0x20 + 0x108)`
  (a 32 px grid), the four tab lists (`Pl+0x548..0x554`) at `0x150` + `{0x48, 0xa8, 0xe8, 0x128}`, the warehouse (`Pl+0x51c`)
  at `(0x10, 0x48)`, the storage tab (`Pl+0x520 + tab * 4`), the belt (`Pl+0x518`) at `(x * 0x20 + 0x165 or 0x195, 0x19d or 0x1bd)`, and
  the dragged item (`+0xa040`) last. The **durability gauge** of the carried weight (`Pl+0x1b0` = limit): fill percent
  `0x445630(Pl) * 100 / limit` (`0x445630` = current weight, confirmed 2026-12-11: the sum of the weight field `+0x28` of the worn head, body, feet, weapon, the shield (not counted when the weapon is a two-hander, `0x4672f0`) and the four belt slots; the bag is not counted), 33 cells (0x21) of 4 px from x 0x152, y 0xef; cell
  patterns 0x12 (left of 0x1b6), 0x13 (up to 0x1c9) and 0x14 beyond; tint 1000 less `1000/n` per cell when it animates
  (`+0xa030` moves 1 cell a tick toward the target); pattern 0x15 when settled and `+0xa034`. The mouse highlight
  `+0xa03c` (0..10) fades the pattern 4 overlay (tint `+0xa03c * 100`) while a dragged item is over the item area
  (x 0x150..0x187, y 0x8c..0xd3 of the worn-items part).
* **Weapon set buttons** (`0x406aa0(tick, mode)`): set flag `+0xa9c8` (0 = set I active, 1 = II), per-slot pending flags
  `+0xa9cc/+0xa9d0` (weapon) and `+0xa9d4/+0xa9d8` (shield). Four 22 x 8 hot spots at (0x1ea..0x1fe, 0x91..0x97),
  (0x201..0x215, 0x91..0x97), (0x1ea.., 0x101..0x107), (0x201.., 0x101..0x107): patterns 0x5f/0x61 (set I weapon / shield
  open and closed), 0x60/0x62.. etc; a click on the other set's button swaps the active and stored items (`Pl+0x13d` <-> `0x143`
  for the weapon, `0x13e` <-> `0x144` for the shield), and sets `+0xa9c8`; a click on the **active** set's button
  "locks" or "unlocks" its slot (`+0xa9cc/d4 = 1` moves a stored item back, `= 0` stores the equipped one), plays **clip 0x3a**
  and rebuilds stats (`0x452910`, `0x450080`). OpenSF has the buttons always on (formats.md, "Weapon sets"; the former option is gone).
* **Spell window "MAGIC"** (`0x407a60`): rows `Lv. %3d Exp. %3d/%3d MP. ...` per spell kind: label formats
  `"Lv.%3d  Exp.%3d/%3d  MP.%3d"`, with extra parts per spell: `Attack`, `Def`, `Heal`, `Shield`, `RefPer` (reflect
  percent for Counter Burst) taken from tables 17, 18, 16, 35, 21 through `0x417410(spell, level, k)` for k 0..4. The row
  names are the 22 spell names (`Transport, Fire Ball, Ice Bolt, Plasma, Hell Fire, Ice Blast, ..., Elemental Strike`).
  Details are in formats.md "MAGIC window". Not re-read in full this round.
* **Item tooltip** (`0x409160` builder, `0x409a60` base stats, `0x40aed0` option lines, `0x408a80` item window texts).
  `0x409160` builds 2 text buffers: the name (`" %s"`; confirmed 2026-12-11: never blank - the identified flag `+0x1c` (`0x427b40`) only chooses the source: identified takes the item's `+4` word, unidentified its `+8` word, both through the same format; a class-2 item (`0x465e60(item, 2, -1, -1)`) whose `+0x20` is not 1 draws nothing at all), then two
  element rows `"Fire %3d Water %3d Earth %3d Thunder %3d"` and `"Holy %3d Dark %3d Gel %3d Metal %3d"`
  (strings `0x47dda4` / `0x47dd70`), draws a panel of size by text, then calls `0x409a60` and `0x40aed0`. The
  **option lines** (`0x40aed0`, confirmed list; `piVar4` = the item's option block, triple `k` = word `3 k`, nonzero only):

  | idx | words | line (format) | | idx | words | line (format) |
  |---|---|---|---|---|---|---|
  | 0 | 0 | `Attack: %+d` | | 20 | 0x3c | `Generation of Reflection: %+d%%` |
  | 1 | 3 | `Defense` | | 21 | 0x3f | `Reflection Rate` (only if idx 20 != 0) |
  | 2 | 6 | `Hit Rate` | | 22 | 0x42 | `Effect of Stamina Medicine` (%) |
  | 3 | 9 | `Evasion Rate` | | 23 | 0x45 | `Effect of Mental Medicine` (%) |
  | 4 | 0xc | `Magical Attack` | | 24 | 0x48 | `Incidents of Absorption` (%) |
  | 5 | 0xf | `Magical Defense` | | 25 | 0x4b | `Absorption Rate` (only if idx 24 != 0) |
  | 6 | 0x12 | `Magical Hit Rate` | | 26 | 0x4e | `Amount of Gold` (%) |
  | 7 | 0x15 | `Magical Evasion Rate` | | 27 | 0x51 | `Effect of Mine` |
  | 8 | 0x18 | `Speed of Attack` | | 28 | 0x54 | `Number of Mines` |
  | 9 | 0x1b | `Walking Speed` | | 29 | 0x57 | `Speed of Chant` |
  | 10 | 0x1e | `Maximum HP` | | 30 | 0x5a | `Companion HP` |
  | 11 | 0x21 | `Maximum MP` | | 31 | 0x5d | `Companion Attack` |
  | 12 | 0x24 | `Strength` | | 32 | 0x60 | `Companion Hit Rate` |
  | 13 | 0x27 | `Magic Level` | | 33 | 0x63 | `Companion Defense` |
  | 14 | 0x2a | `Probability of Stiffness: %d%%` (negative: the sentence for a loss) | | 34 | 0x66 | `Companion Evasion Rate` |
  | 15 | 0x2d | `Duration of Stiffness` | | 35 | 0x69 | `Companion Magical Attack` |
  | 17 | 0x33 | `Life Recovery: %3d.%1d%%` | | 36 | 0x6c | `Companion Magical Hit Rate` |
  | 18 | 0x36 | `Mental Recovery / Mental Consumption` (sign) | | 37 | 0x6f | `Companion Magical Defense` |
  | 19 | 0x39 | `Mental Consumption: %+d` (stored positive = reduction, printed negated) | | 38 | 0x72 | `Companion Magical Evasion Rate` |

  Values: a positive number prints `+n` in the normal colour, a negative one in red. After idx 38, **idx 16** (word `0x30`,
  the weapon's/armour's "fixed" slot): for a weapon (item kind 0) the line **`High damage attack`** is added when the word is
  **0**; for armour and accessories (kinds 1 and 2) the line **`Avoidance of counter attacks`** is added when it is **non-zero**.
  (Confirmed from the code: this reads inverted for weapons; `SF_OPT_FIXED = 16` in OpenSF: the "word 0x30" is the
  hold flag for weapons, see below.) Note the **companion options 30..38 are what `0x4138b0` adds to the companion's stats**.
* **Warp list** (`0x40c950`, window `+0xa05c`, table 40 = 51 rows, row shown when its `WARPi` flag word in the array `+0xa0bc`
  is non-zero): ten rows a page at y `0x3b + 0x1e * (n % 10)`, pattern 0x16 (frame; 0x17 when hovered, 0x18 hovered with the mouse not
  held), name at `(0x50 + hover shift, 0x42 + ...)` (grey 0x80, hovered 0xe0). The row is hovered when mouse x 0x20..0x120 and y between
  `0x3f + 0x1e k` and `0x55 + 0x1e k`. **Clicking** (`mouse +0x10 == 1`) plays **clip 0x3a**, sets `Pl+0x2dc = 0`,
  `Pl+0x440 = table col 1` (destination scenario / map), `Pl+0x444 = col 2` (spawn), `Pl+0x43c = 1` (the warp request), `Pl+0x454 = -1`,
  and closes all windows. Page arrows (patterns 0xb, 0xc) at x 0x1c..0x5c / 0xdf..0x120, y 0x170..0x182; the page text
  `"Page %d"`-like (`0x47e7ac`) centred in 0x99 px at y 0x172.
* **Map window** (`0x40d4d0`, flag `+0xa070`): clip rect `(0x20,0x28,0x13f,0x177)`. Arrow keys (flags `Pl+0x3f8 +0xe8/+0xb0/+0x104/+0xcc`)
  scroll `+0xa998` (x, -16 / +16) and `+0xa99c` (y, -10 / +10) per tick; `+0x190` (a key) recentres (0, 0). It only
  draws when the area's `0x427b30` class is 1 (an outdoor/mappable map): the mask picture (`0x4182c0(0x48d7b0, 0)`,
  the Save/M_*.msk bitmaps) at the player's position / 10 minus `(0xa0, 0xd2)` plus the scroll; the party markers every tick of
  `+0xa0a4 % 20 < 15` (**15 of 20 ticks visible**): other players on the same map get pattern `0xd` (0, 1) and pattern `k + 2` (k = slot) on sheet
  0xd; the local player pattern 0xd 0 / 1; the map frame pattern `0x47` (sheet 4), a caption pattern `0x76` whose tint pulses
  (counter `+0xa994` 0..59: `(counter * 5 + 0x15e) * 2` rising for 30 ticks then `(0x82 - counter) * 10`); and the area name
  `+0xa804` in a dark box at (0x44, 0x2e).
* **STATUS window tooltips** (`0x405750`, partly re-read in r3a; the rest of the function is in formats.md). Besides the bowgun note (formats.md) the window has **nine more
  hover tooltips**, all drawn in the engine text box (black 600 permille, red / white / green text by sign):
  1. **Element rows**: eight rows (x 0x9d..0x130, row `k` at y `0x10a + 0x10 k .. 0x119 + 0x10 k`) show the player's level in element `k` (Fire, Water, Earth, Thunder, Holy, Dark,
     Gel, Metal) as `"Effect of Fire\n    Attack               %+d%%\n"`, `Water / Defense`, `Earth / Hit Rate`, `Thunder / Evasion Rate`, `Holy / Magical Attack`, `Dark /
     Magical Defense`, `Gel / Magical Hit Rate`, `Metal / Magical Evasion Rate` (strings `0x47d758 .. 0x47d5ec`; the value is the row's level, so the percent equals the level). Colour (three bytes, channel order not known): `(0x80, 0xc0, 0xe0)` for a positive level, `(0xe0, 0xe0, 0xe0)` for 0, `(0, 0, 0xe0)` for a negative one (red in OpenSF's reading of the bar). **When the level is exactly 10** a second
     line is appended and the pair rule applies: rows 0/1 (Fire, Water) `"Maximum HP      +10%"`, rows 2/3 `"Speed of Attack +10%"`, rows 4/5 `"Maximum MP      +10%"`, rows 6/7
     `"Speed of Chant  +10%"` (only if the partner pole's level is 10 as well for the checks the code makes: row 0 needs `param_13 == 10`, row 1 `param_12`, ... i.e. **both poles of
     the pair at 10**; confirmed 2026-12-11: the same rule is applied by the stat recompute `0x44ea60`, which adds 10 % of base to max HP (`+0x1a0`) for Fire and Water both at 10, to the attack-speed stat (`+0x198`) for Earth and Thunder, to max MP (`+0x1a8`) for Holy and Dark, and to the spell-speed stat (`+0x2cc`) for Gel and Metal; OpenSF has it in `pstat.c`).
  2. **Next Level**: mouse in x 0xab..0x138, y 0x3b..0x55 and level != 100: the box `"Next Level"` followed by the number `T13[level - 1]` (exp needed for the next level) in the same text
     style, drawn with `0x405590` at x `0x9f + 6 * len`, y 0x4f.
  3. The status pattern 0x39 (the alignment marker on the compass) at `(0x50 + align_x * 0x30 / 20000, 0x14a - align_y * 0x30 / 20000)` with a pulsing tint `(+0xa0a4 % 0x32) * 1000 / 0x19`
     rising then falling; the class change button patterns 0x3c / 0x3d / 0x3e / 0x40 (by class offered: 9 -> 0x3c + (sex != 1 ? 2 : 0), 5 -> 0x3d, 6 -> 0x40) drawn when the offered class differs from the current
     one or the "class changed" fade `+0xa7e8` is running (it counts down once per draw).
* **Mission list** (`0x40cea0`) and **Help** (`0x40e710`), **name tag** (`0x40ee70`), **dye window** (`0x40f9e0`, `0x40f900`,
  `0x410360`), **STATUS** (`0x405750`), **item texts** (`0x408a80`), item stats tooltip (`0x409a60`): described in
  formats.md; not re-read in r3a. `0x410360` (dye cancel, confirmed): puts the saved colour words back into the worn weapon
  (`Pl+0x4f4`, `+0xa9e4`), the shield (`+0x4f8`, `+0xa9e8`) and the body armour (`+0x4ec`, `+0xa9ec`). `0x40f900` draws the
  button pattern 0x65 and 0x72/0x73 (0x73 while the mouse is on x 0x177..0x1ba, y 0x189..0x192).
* **Pick box** (`0x416bb0`, confirmed): the square around the cursor. Not drawn while `DAT_0048d778 != -1` (cut-scene), while the cursor
  item is a type-1 item (`0x4663a0(DAT_0048ce10) == 1`) or `DAT_0048d7e8` is set. Needs `+0xa944 == 1` (the "Click Range" ON row) and a half-size
  `{0, 0xc, 0x10, 0x18, 0x30}[+0xa940] > 0` (MINI..MAX), the cursor above the bar (y < 0x198) and outside a window half (x 0x140 test by the view mode,
  otherwise it clears `+0xa95c`). The colour comes from the topmost pick-list object that passes the 0x80000000 status test: **red (255, 0, 0)** for
  an enemy (class 2) or a class 0 object whose `+0xec != -1` (breakable), **yellow (224, 224, 0)** for class 3 (item), white (255, 255, 255)
  otherwise and when the list is empty; a class 5 hit with the mouse flag `+0x158 == 1` and class 3 end the search. Four 1-px lines (packet flags 0x204) at
  alpha **100 when the list is empty, 300 when there is a target** (`(-(count != 0) & 200) + 100`). The line rectangle is `(mx - h, my - h) .. (mx + h, my + h)`.
* **Click marker** (`0x412950(obj)`): stores the clicked object number `+0xa968`, its world position `+0xa960/+0xa964` and **8 ticks** in
  `+0xa95c` when the mouse object has the pressed bit at `+0x10` or `+0x2c`; for a ground click (`-1`) the position comes from
  `CalcWorldPos` of the mouse. The pick box (`0x416bb0`) is hidden when `+0xa95c` is set to 0 by its own early-out.

### Options window `0x4103c0(tick, mx, my, mode)` (`mode` 0 draw, 1 click)

Window `+0xa068`; background Status.njp pattern `0x3b` (tint 500, pattern `0x3a` full) is drawn when `mode == 0`. The state
`+0xa754` (0 menu, 1 saving then title, 2 "Return to the Title Screen?", 3 "Is it O.K. to exit the game?", 4 saving then exit):

* state 1/4 (only when `mode == 0`): while `DAT_0048d70c == 1` draws `"Now saving the data"` centred (width 0x120 / 6
  px per char) at y 0xaa (black at +1, `(0x80, 0x80, 0xe0)`); otherwise: if `DAT_0048d544 == 1` (Save Image) and `DAT_0048d70c == 2`
  it writes the thumbnail (`0x44e830`) and resets the flag; then state 1 sets `DAT_0048ce90 = 1` (the frame tick switches to the
  title), state 4 posts `WM_USER+6` (`0x406`). (The dialogs' geometry, clips 0x37 / 0x38 and the save are in formats.md.)
* state 0 rows (y `0x56 + 0x10 * i`, 12 px high, i = 0..5), toggles drawn at x 0x178 (first value: ON / WINDOW, hot x 0x178..0x1a9)
  and 0x1aa (OFF / FULL, hot 0x1aa..0x1cf), labels at x 0xb8: 0 **Screen Mode at Start** (`DAT_0048d8b8`: WINDOW / FULL), 1 Semi-transparent Objects
  (`0x48d534`), 2 Semi-transparent Shadow (`0x48d530`), 3 Display Darkness (`0x48d538`), 4 Save Image at Game End
  (`0x48d544`), 5 Click Range (`0x48d738` ON/OFF). Clicking a value plays **clip 0x37**; the changes are held in local
  copies and **committed when the window closes** (`mode == 1` tail: `DAT_0048d8b8 = (local != 0)` ... and
  `RKC_RPGSCRN::SetShadowTransFlag(DAT_0048d530)`).
* Click Range size row (y 0xb6..0xc1, five labels from `0x13d` step 0x1e: `MINI SMALL ...` strings `0x47f2a4..0x47f2ec`): the selected
  index `DAT_0048d734` (default 2); click plays **0x37**. Click Priority row (y 0xc6..0xd1, labels from x `0xb9 + 0x84`...):
  the five target kinds in the order of the ranks `+0xa948 + 4 * kind`; clicking the label at position `p` makes that kind rank 0 (first) and
  shifts every kind that was ahead of it by one (`*piVar4 < old` -> `+1`), clip 0x37.
* Volume sliders (confirmed): `EFF VOLUME` at y 0xda..0xea, `BGM VOLUME` at y 0xee..0xfe, x 0xb0..0x1cf, bar pattern 0x78 (sheet 0xe) then pattern 0x44
  scaled. Position `p = mouse_x + (-0x20 - len(label)) * 6` clamped to 0..200, value `p * 3000 / 200 - 3000` (hundredths of dB,
  -3000..0) with `p <= 0` meaning -10000 (silence); SFX writes `DAT_0048d8e4`, BGM `DAT_0048d8e8` plus `RKC_DSOUND::SetVolume(500, 0, v)`.
  The fill is `((v * 5 + 15000) * 0x28) / 3000` px (0 when -10000), its tint cycles with `DAT_0048ce98 % 100` (0..1000 triangle).
* Rows at y 0xfe (**Mission List**), 0x10e (**MAP**), 0x11e (**HELP**), 0x12e (Save and Return to Title), 0x13e (Save and Exit); x 0xb0..0x1cf;
  clip **0x38**. Mission List and Help call `0x4170f0` first and need `DAT_0048ce44 == 0 && DAT_0048ce6c == 0` (no trade / table window);
  MAP clears `0x48ce4c, 48, 40, 38, 50, 54` then sets `0x48ce64`; each toggles. The save rows set the stage 2 / 3.
* Multiplayer (`DAT_00482db0 != 0`): the names of the connected slots in a list at (0xac, 0x156 + 13 k), grey 0xc0:
  `"%-*s Lv.%3d  %s"` with `HOST ` / `CLIENT 1..3` and "PLAYER" for the local one. Not in single-player.

## 6. Credits, epilogue and banners (0x412380, 0x417bd0, 0x412220)

* `0x412380` (credits, counter `+0xa96c`, started by ScrollLock -> `DAT_0048d760 = 0`; confirmed 2026-12-11: `0x48d760` is `+0xa96c` of the game object at `0x482df4`, so ScrollLock writes the counter directly, no copy): a table of ~25 lines, each a flag char then text (`0` = job title in `(0xc0, 0xc0, 0x40)`, `1` = a name in grey
  `(0xc0, 0xc0, 0xc0)`, `2` = the title line in `(0xe0, 0xe0, 0x40)`, `3` = grey 0xb0; empty text advances 8 px; other lines 13 px). The text
  block's top is `(0xf0 - t) * 2` (never below 8) so it **scrolls up 2 px a tick** from the bottom; tint 1000 until `t = 800`,
  then fades `(0x33e - t) * 1000 / 30` down to nothing at `t = 830`; each line drawn twice (black shadow +1/+1 then colour) with
  font 1, at x `0x1a4` (shadow `0x1a5`). Ends at `t == 0x578` (1400). The producers named are the original credits (Masayuki Hino, Shogo
  Hayashi, Daisuke Kura, Masahiko Mimata, Akihiro Yamasaki, Koji Arata, Tama (Muse), Masato Arikawa, Woozy Dizzy Factory, Takahito Kita,
  Masafumi Terai, Masashi Suga, Yumiko Sakane, Sawako Tsuji, copyright 2001-2002 Denyusha Co., Ltd.).
* `0x417bd0` (the epilogue / visual screen, counter `+0xa98c`, length `+0xa984`, picture index `+0xa990`, flag `+0xa988`): returns 0 when
  `+0xa984 == -1`. On counter 0 loads `Visual%02d.njp` (or `Waiting.njp` when `DAT_0048d77c == 0`) into Upd 2 and clears the screen. Draws
  the picture fading in: tint `counter * 1000 / 120` below 120 ticks, 1000 after. After `+0xa984` ticks the screen ends only when
  a player click / Enter / ESC (mouse `+0x10`, `+0x198`, `+0x17c`) arrives: then the picture index advances; if `+0xa988` is set and another pattern exists the next
  one starts (counter 1, length **300**), else the counter becomes -1 and the next call deletes Upd 2. The waiting icon (`WaitIcon.njp` pattern 0
  sheet 0xe/4 at x `0x24e + {0, 8, 16}`, y 0x1b8): `c = counter % 15`: x offset 0 for `c < 5`, `0x10 - 8` ... i.e. `0` (c 0..4), 8 (c 5..9),
  16 (c 10..14), the same tint as the picture.
* `0x412220` (new mission banner, `+0xa800` counter -1 idle, text `+0xa804`): plays chart 8 of CHARANIM 0x1f5 frame `min(counter, last)` at
  the top with the fade `1000` until `counter < last + 150`, else `(last + 180 - counter) * 1000 / 30`; text is drawn twice at (0x6d, 0x21) /
  (0x6c, 0x20) font 1 black then `(0xe0 0xe0 0xe0)`. The counter runs to `last + 180` and returns to -1.

## 7. Camera shake, assets, masks

* `0x412690(map_no, axis, duration, amp, pos)`: a shake is accepted only when `map_no` equals the local player's map
  (`0x456230(Pl+0x458)`) and, if a position is given, it is within **4000** of the player (`0x414310`); then `s = {axis, duration, amp, counter 0, map}` is set.
  `0x412720(out)` per tick: no shake for another map or counter -1; on **even** counters returns `(0, 0)`; on odd counters `(amp, 0)` when axis 0 else `(0, amp)`;
  the counter increments and the shake ends (counter -1) when it equals the duration. `0x412710` ends it; `0x412670` resets (`counter = -1`, map -1).
  Known uses: spell blast 8 ticks / 6 px etc. (formats.md).
* `0x4127d0` (game assets): reads the permanent Upd table `0x47f6e8` (pairs, until `0x47f740`), the CAF animation table at `0x47f764`.. (triples:
  sheet number, file, count; ends at `0x47f7a0`; contains `Player/Common/Powerup.caf`), then the party sheets from `0x47f740`: all four players' entries in
  network mode, else **two**: the two entries starting at 0, or at 2 when `0x456450(DAT_00482dcc)+0x18 == 0` (the sex of the character). Then `0x462f80()` (item
  data) and `Control.ai` through RPG_AICONTROL (`System/Game/Parameter/Control.ai`). Any failure returns 0 (the state set-up shows an error).
  `0x412900` releases every Upd slot of 0..8999 that is not in the permanent list at `0x47d158`.
* `0x417f30(map_no, count)` (automap masks): for `count` levels creates an 8-bit DIB `(area_w * chip_w / 10) x (area_h * chip_h / 10)`
  filled with 1, palette entries 0 and 2 mapped to 0xff / 0 black..., reads `Save/M_%08d_%02d.msk` and, if the stored picture has the
  same size and its **byte sum** (sum over `pitch * height - 1` bytes after the first one, mod 256, 1 when the sum is 0) equals its **first byte**, then
  the first byte is set to 0xff and the picture converts into the level's mask. `0x417ed0` frees them.

## 8. Combat core

### 8.1 The attack record and `0x412a40(attack, target)`

Attack record (37+ words, `r2-structs.md` has the word map; **new in r3a**: words 6..13 are the attacker's eight
elemental levels, filled by `0x44fca0`; word `0x1f` the caster's level or the enemy's rank; word `0x20` the attack's element,
see below). `0x417e70(record)` is the common init: `+0x8c = 8`, `+0x12c = 8`, `+0x130 = 0`, `+0x124 = -1` (hold times /
-1 stagger = "use the table").

Target block (`param_2`): word 0 class (0 player, 1 companion, 2 enemy), word 3 defense (`+0xc`), word 4 magic defense (`+0x10`), words 5..
`resist[elem]` (`+0x14 + 4 * elem`, the player's resist level per element), word `0xd` (`+0x34`) the target's own element.

```
damage(A, T):                                      (A = attack, T = target)
  if A.word[0x25] == 1: return A.word[4]           (fixed damage: no roll at all)
  if A.word[1] == 3 (spell):
      switch T.class:
        0 (player):  d = (rand()%3 + 9) * A.word[4] / 10  -  T.word[4] * T11[ T.resist[A.word[0x20]] + 10 ] / 10
        1, 2 (companion, enemy):
            e  = T.word[0xd]                 # the target's element
            opp = e ^ 1                      # opposite pole (0<->1, 2<->3, ...)
            if A.word[0x20] == opp:   m = 10 + (rand() & 3)         # opposing: 10..13
            elif A.word[0x20] == e:   m =  7 + (rand() & 3)         # same: 7..10
            else:                     m = 10
            d = ((rand()%3 + 9) * A.word[4] * m) / 100  -  T.word[4]    # magic defense
        else: return 1
  else (physical):
      key = (T.class << 16) | A.class
      0x00002 (enemy hits player):    d = (rand()%3 + 9) * A.word[4] / 10  -  (T.word[3] * T11[ T.resist[A.word[0x20]] + 10 ]) / 10
      0x20000 (player hits enemy):    r = rand()%3 + (A.word[1] == 1 ? 10 : 9)      # blow kind 1 = the third Warrior blow
                                      lv = A.word[6 + (T.word[0xd] ^ 1)]            # attacker's level in the opposing element
                                      d = A.word[4] * r * T7[lv + 10] / 100 - T.word[3]
      0x20001 (companion hits enemy), 0x10002 (enemy hits companion):
                                      m = as for the spell case (opposing 10..13, same 7..10, else 10);
                                      d = ((rand()%3 + 9) * A.word[4] * m) / 100 - T.word[3]
      anything else: return 1
  return max(d, 1)
```

* The rand order matters for replays: the multiplier's `rand() & 3` is drawn **before** the damage roll `rand() % 3` (in
  the `0x20001` / `0x10002` / spell-on-1-2 cases), and in `0x20000` the roll is the only rand.
* For the enemy-hits-player case the code uses `T.word[3]` (defense) in the physical branch and the resist table `T11`
  indexed by `resist[A.word[0x20] + 10]`; for a **trap** (`word 0x20 = -1`) the index `T.resist[-1]` is `T.word[4]` (the player's
  magic defense, see formats.md). The attack's word `0x20` for enemies is the enemy's own plain element (the blow creator stores
  `+0xd8` there, **not** `+1`; the `r2` note that the tag is "element + 1" is wrong for the enemy blow: `0x45a2f0` writes `this+0xd8`).
* Spell case on the **player**: confirmed `T.word[4] * T11[..] / 10` is the player's magic defense x resist; OpenSF matches.
* Division is C integer division truncating toward zero (all operands non-negative apart from the final subtraction).
* The player's spells (`0x439730` etc.) build records with `word 1 = 3`, `word 0 = 0`, `word 4 = T17[col 0] + Pl+0x1c4` (min 1),
  `word 5 = Pl+0x1c8`, words 6..13 from `0x44fca0`, `word 0x1f = Pl+0x34 (level)`, `word 0x20 = T19[spell]` (the spell element), `word 0x24 = T18[...] + Pl+0x1cc` (magic hit);
  so **player spells on enemies use the spell element against the enemy element, not the table T7 affinity**.

### 8.2 `0x413e00(hit, evasion)`

`chance = hit - evasion`, clamped to `[0x14, 0x62]` = **[20, 98]**; true when `rand() % 100 < chance`. One `rand()`.
(OpenSF `sf_combat_roll_hit`; same.)

### 8.3 Experience and kills: `0x4134a0(enemy, kill_kind, killer_id)` (called when an enemy dies; `this` = UI)

Let `P` = the local player object (`0x434c90(DAT_0048ce0c, 0x434cd0)`), `i` its index, `C` its companion object
(`id + 16000000`).

1. if `P.level_eff (+0x194) < 100` and the enemy's per-player damage `enemy[0x288 / 4 + i]` is non-zero:
   `tenths = clamp(dealt * 10 / enemy.hp_max (+0xe4), 0, 10)`, `P.exp (+0xe8) += T14[tenths] * enemy.exp (+0x17c) / 100`.
2. only if `killer_id % 10 == i` (the killer is this player or this player's companion):
   * if `killer_id == i` (the player himself): `P.kills (+0xc0) += 1`, `P.total_kills (+0x1550) += 1`; if the power mode is ready
     (`0x451a00 == 1`) the bar counter `+0xa7ec = 0`. If `kill_kind == 0` (weapon): when a weapon is equipped (`P+0x4f4`) and its
     item kind `0x4663a0` is 8 or 9 (staff / rod) the **magic kills** `P+0xe4 += 1`, else `P.kills_by_subtype[kind] (+0xc4 + 4k) += 1`
     (no weapon: nothing). If `kill_kind != 0` (spell): magic kills `+= 1`.
   * companion exp: `cap = min(35, P.level / 3 + 2)`; if `C` exists and `C.hp (+0xfc) > 0`: if `P.comp_level (+0x154) < cap` then
     `P.comp_exp (+0x158) += 1` else `= 0`. (Companion exp is **1 per kill**, not scaled.)
3. if `P.level (+0x34) < 100` and `P.exp >= T13[level - 1]` (**unsigned** compare): `0x412fb0(P)` (level-up), `exp = 0`, rebuild
   stats `0x450080`, `HP = HPmax` (`P+0x1a4 = +0x1a0`), `MP = MPmax`, `0x452a90`. At most one level per kill.
4. `0x412e20(C)`: companion level check (below).

### 8.4 Player level-up `0x412fb0(P)` (re-read from the disassembly)

1. Snapshot of the stats `[+0x10, 0x58 words]` and the spell flags `[+0x1440, 0x16 words]` for the level-up report.
2. `history[+0xec + level] = class (+0x2c)`; `level += 1`. Count the history entries `0..level-1` per class id (this includes the entry just
   written). Slot map by class id: **16 -> 0 (Novice), 6 (Warrior) -> 1, 9 (Wizard) -> 2, 5 (Hunter) -> 3, 2 -> 4, 8 -> 5, 10 -> 6**; others -1.
3. `col = count[class] - 1`; growth table number `901 + 2 * slot - sex` (sex 1 male: 900, 902, 904, 906; female: 901, 903, 905, 907; the engine reads
   `+0x28` = sex). Add rows 0..12 of column `col` to the base stats: row 0 -> `+0x38` (attack speed), 1 `+0x3c` (walk speed), 2 `+0x40` (HP max), 3 `+0x48`
   (MP max), 4 `+0x50` (strength), 5 `+0x54` (attack), 6 `+0x58` (defense), 7 `+0x64` (magic attack), 8 `+0x68` (magic defense), 9 `+0x5c` (hit), 10 `+0x60` (evasion),
   11 `+0x6c` (magic hit), 12 `+0x70` (**magic evasion**).
4. **Spell points**: for each of the 17 class ids with a slot: `pts[0..3] += T[100 + k][slot] * count[class]` (tables 0x64..0x67 col 0: row = slot). A spell `i`
   whose flag bit 0 is clear is learned when the list for the **current class** passes: novice (16): `T0x68[i] <= pts[0]`, warrior (6): `T0x69[i] <= pts[1]`, wizard (9):
   `T0x6a[i] <= pts[2]`, hunter (5): `T0x6b[i] <= pts[3]`. The first such spell in index order sets flag `|= 3`, spell level (`+0x1498 + 4 i`) = 1 and goes
   into the first free slot of the quick spell bar (`+0xa714..`, -1 free). **At most one spell per level-up.**
5. If level >= 5: `pct[k] = kills_by_subtype[k] * 100 / total_kills` for k 0..8 (0 when no kills; integer division); **offered class** `+0x30`:
   wizard (9) when the class is not 9 and `pct[8] >= 20`; else hunter (5) when not 5 and `pct[5] >= 30`; else warrior (6) when not 6 and
   `pct[0] + pct[1] + pct[3] >= 50`; else the current class. **At level 5** the offered **and the current** class are set to 6 (warrior) and
   sound **0x40** plays through `0x4456d0(P, 0, 0x40, 0)`.
6. `+0xc0 = 0` and the nine subtype counters `+0xc4..` = 0 (always, at every level-up). `0x450fb0(...)` writes the report; `0x4456d0(P, 0, 0x3f, 0)`
   plays **clip 0x3f** (the level-up fanfare).

### 8.5 Companion level (0x412e20, 0x4136f0, 0x413830, 0x4138b0)

* `0x412e20(C)`: table `T(800 + kind)` (kind = `P+0x150`), `cap = min(0x23, P.level / 3 + 2)`. Loop: while `exp (+0x158) >= T[row 0x12][level - 1]`: if `level >= cap`
  then `exp = 0` and stop (stats are rebuilt only if a level was gained), else `exp -= need`, `level += 1` (+0x154). If any level was gained: `0x413830(kind, C+0xc4)`,
  `0x4136f0(kind, level, C+0xc4)`, `0x4138b0(P, C+0xc4)` and the companion's HP = HP max (`+0xfc = +0xf8`). At the end if `level == cap` the exp is zeroed.
* `0x413830(kind, rec)`: name = `T60[kind]` string 0, `rec+0x68/+0x6c/+0x70` = T60 columns 2, 3, 4 (the tint triple in `sf_partner_look_get`).
* `0x4136f0(kind, level, rec)`: zeroes `+0x20..+0x58`, then for column `c` in `0..level-1`, for rows 0..0x11: rows 0..12 are **summed**, rows 13..17 take the
  value of the last column. Row -> field: 0 `+0x20` (attack speed), 1 `+0x24` (walk), 2 `+0x28` (run), 3 `+0x34` (HP max), 4 `+0x2c`, 5 `+0x3c` (attack), 6 `+0x40` (hit), 7 `+0x44`
  (defense), 8 `+0x48` (evasion), 9 `+0x4c` (magic attack), 10 `+0x54` (**magic defense**), 11 `+0x50` (**magic hit**), 12 `+0x58` (magic evasion), 13 `+0x1c` (element), 14
  `+0x84`, 15 `+0x88`, 16 `+0x8c`, 17 `+0x90` (the leap stagger / knockback / area).
* `0x4138b0(P, rec)`: gear and Moon. For each of the nine worn slots of the **player** `P` (`+0x4e8..+0x508`; the shield counts only when `P+0x4f8`'s own
  rule `0x4672f0(+0x4f4)` is not a two-hander): item option block fields at `+0x168, +0x174, +0x180, +0x18c, +0x198, +0x1a4, +0x1b0, +0x1bc, +0x1c8`
  (option triples 30..38, "Companion HP / Attack / Hit / Defense / Evasion / Magical Attack / Magical Hit / Magical Defense / Magical Evasion") are added
  to `rec+0x34, +0x3c, +0x40, +0x44, +0x48, +0x4c, +0x50, +0x54, +0x58`; each of those nine is then raised to at least 1. If **Moon** is active (`P+0x15e4 != 0`,
  level `P+0x15e8`): for `T200` rows 1..13, column `level - 1`: field `= v * pct / 100 + v` over `+0x20, +0x24, +0x28, +0x34, +0x2c, +0x3c, +0x40, +0x44, +0x48, +0x4c, +0x54, +0x50, +0x58`
  (rows 1..13 in that order; **row 11 hits `+0x54` and row 12 hits `+0x50`**); then `+0x20/+0x24/+0x28` (speeds) are clamped to 0..255 and the other ten fields to at least 1.
  **The bonus comes from the companion options of the worn items, not from the player's own stat bonuses.**

### 8.6 Spell and drop helpers

* `0x417410(spell, level, k)`: `k < 5`: table `{0x11, 0x12, 0x10, 0x23, 0x15}[k]` row `spell` column `level - 1`; `k >= 5`: table `0x13` (19) row `spell` column 0; missing table -> -1.
  So `k = 0` power (T17), 1 hit (T18), 2 (T16), 3 (T35), 4 (T21: the pierce switch of the spell object, confirmed 2026-12-11: its result is the last argument of the effect creator `0x42fdc0`, stored at `+0x3a4`), `k >= 5` the element (T19).
* `0x4174b0(spell, level, hold_out, chance_out, time_out)`: for tables `0x46..0x4e` (70..78) i = 0..8 reads columns `level * 3 - 3` (chance), `- 2` (time),
  `- 1` (hold) into three arrays (`chance[i]`, `time[i]`, `hold[i]`): the nine **slots** (the target element 0..5, then three player-slots).
* `0x417260(clip, bank, pos, owner, ...)`: plays a clip (`RKC_DSOUND::Play`) only when the source belongs to this machine's local map and, if a
  position is given (flag 0 and non-null), it lies within **3000** of the player's `+0x2e0/+0x2e4`.
* `0x417a60(player, enemy)`: spawns effect id **0x4e2c (20012)** via `0x42fdc0` on a player (class 1, at `+0x2e8` pos, owner `+4`) and on an enemy (class 6, pos `+0x20`),
  life 8, `rank = 200`.
* `0x417180(rec)`: defaults of the **option creation record** (0x7d words): zeroes most, `[0xd] = 8`, `[0x18..0x22] = 1000` (tints), `[0x16], [0x1d], [0x23], [0x24], [7] = -1`, `[0x25] = 1`
  (the creation's "life" semantics, not the attack's word 0x25), `[0x28] = 1`, `[0x10] = 1`, `[0x76..0x79], [0x7b] = -1`.
* `0x417550(this, owner_map, row, x, y, counter)` (drop roll, `param_5 == 0` spawn, `1` count only): `table(0x1e)` row `row`, col 0 = number of rolls `n`; when it is 0, `n` = the
  number of players with slot in use (`+0x2d8 == 1`, 0..4). For each roll: `rand() % 100 <= col 1` (**inclusive**: chance + 1 percent) then pick the entry `rand() % 10`
  (10 entries of two columns `2 + 2 j` item row and `3 + 2 j` flags): the item row indexes table `0x1f` (cols 0..2 type fields, 3 = fixed item number or -1, 4 =
  extra). Flags decimal digits of col `3 + 2j`: units digit non-zero -> the item is forced "identified-type 1" (local_48 = 1); tens digit non-zero -> flag B; hundreds digit -> flag C. If the fixed
  number is -1 the item is chosen at random from the bank by weights: first the three category counts `FUN_00465500(bank, cat 0..2, ...)`, a 9-digit random `0x401520(9)` modulo the total, then the pick
  `FUN_004653a0(bank, cat, ..., target, ...)`; with a fixed category (`local_40 != -1`) a single count and pick. `param_5 == 0`: the item object is created
  (`0x462d30`) and placed at the drop position on a ring when there are several rolls: position `0x4140a0((x, y), 2 pi * k / n, r = 200)`, then `0x452420(player, item, map, other_map)`;
  `param_5 == 1`: only counts (`param_6[0]++`, per class `param_6[1..4]`, per category and item `param_6[5 + ...]`) for the shop previews. Always returns 1.
  The roll count ordering is exactly: chance `rand`, entry `rand`, pick digits (`9 x rand`), attribute rolls inside the creator.

## 9. Geometry (0x413e40 .. 0x414990)

* `0x413e40(a)`: wraps radians into [0, 2 pi) (constant `0x475160` = 2 pi). `0x413fd0(facing)`: radians of the facing: **0 -> 315 deg, 1 -> 0, 2 -> 45, 3 -> 90, 4 -> 135, 5 -> 180, 6 -> 225, 7 -> 270**
  (times `pi / 180` = `0x4751b0`); this is the angle of the world vector of that facing (y up).
* `0x414080(dx, dy)`: `atan2(-dy, dx)` (radians, y up) - the same as the scenario ANGLE query.
* **`0x413ec0(dx, dy)` / `0x4140f0(angle)`: the octant**: angle `a = atan2(-dy, dx)` wrapped to `[0, 2 pi)`, `t = int(a * 1800 / pi)` (tenths of a degree, 0..3599); result by `t`:
  `< 226` -> 1, `< 676` -> 2, `< 1126` -> 3, `< 1576` -> 4, `< 2026` -> 5, `< 2476` -> 6, `< 2926` -> 7, `< 3376` -> 0, else 1. **The classification is on the raw WORLD delta**
  (45-degree sectors in world space).
* `0x4140a0(p, angle, dist_in_stack, out)`: `out = (p.x + int(r * cos a), p.y - int(r * sin a))`; the radius is the FPU argument (200 for the item ring).
* `0x4141f0(p1, p2, r, out)` (`r` is an integer argument; confirmed 2026-12-11, the walker's keep-away mode passes range + 1): `out = p2 + int(unit(p1 - p2) * r)` (normalised by `0x468007`, hypot): the point at distance `r` from `p2` toward `p1`.
  `0x414290(p1, p2, a, out)`: `d = |p2 - p1|`; `out = p1 + (d cos(atan2(dy, dx) + a), d sin(...))` (rotated by `a`; note this one uses y **down**).
  `0x414310(x1, y1, x2, y2)`: `int(hypot(x1 - x2, y1 - y2))` (truncation).
* `0x414350(posA, boxA, posB, boxB)`: edges-inclusive overlap of `pos + box` rectangles (box = l, t, r, b).
* **`0x4143c0(posA, boxA, posB, boxB)`: the gap** (confirmed): with `A = pos + box` rectangles: if they are separated horizontally (`B.right < A.left` or `A.right < B.left`, strict): if they overlap
  vertically (inclusive) the gap is `min(|A.left - B.left|, |A.right - B.left|, |A.left - B.right|, |A.right - B.right|) - 1`; otherwise it is the corner distance
  `int(hypot(dx, dy)) - 1` with `dx` from the facing edges and `dy` likewise, **clamped to >= 0**. If not separated horizontally but separated vertically: the same min over the four
  vertical edge distances `- 1`. Overlap: 0. (OpenSF `sf_ai_gap` equals this.)
* `0x4145b0(map, ignore_charno, pos, box, only_walls, kind_mask, mode)` ("is the area free"): `rect = pos + box`; any wall object (`0x427af0` block) intersecting it (judgement list
  with `mode`) -> blocked; if `only_walls == 0`: the character block (`0x427ad0`): every object whose character number is not `ignore_charno` blocks when: a player (0..3) and `kind_mask & 1`; or an
  object class 0 and `kind_mask & 2` (and, in `mode 1`, only if its `+0xf8 != 1`), class 1 & 4, class 2 & 8, class 4 & 0x10, class 3 & 0x20, class 5 & 0x40. Then every ground cell (cell rect
  from `GetGroundRect`) whose attribute word bit 0 is set (**and, in `mode 1`, bit 1 clear**) and whose cell box intersects the rect blocks. Returns 1 free / 0 blocked.
* `0x414990(map, ignore, p_from, box, p_to, out, slide, skip_characters, kind_mask, mode)` (the eighth argument, confirmed 2026-12-11: when it is 0 a second pass also tests the characters and other objects against the move; non-zero skips that pass, `0x454930` passes its own argument) ("move swept"): `out = p_to` initially; the swept rect = the union of both positions plus the box (extended by 1 px on the
  `slide` side for slide 1 up / 2 down / 3 left / 4 right); `local_64 = |dy| < |dx|` picks the dominant axis; for each wall object in the swept rect and then characters (as above) and ground
  cells it steps one pixel at a time along the dominant axis, **linearly interpolating the other axis with integer division** (clamped between start and end), and records the **last position
  before the first overlap** in `out` (the candidate nearest to the start wins: smaller |out - from| on either axis replaces the stored one). The `slide` mode (1..4: only when the move is purely vertical or
  purely horizontal) fills a contact array (0 free, 1 touching-next-to, 2 inside) so the walker can slide along a wall (`+1`/`-1` nudge on the other axis). Returns **1 when `out != p_to`** (cut short),
  0 when the whole move is free. Heavy function (1332 lines); the per-pixel stepping and the walls-then-characters-then-ground order are read, the slide bookkeeping is described at
  structure level only.

## 10. Odds and ends

* `0x412950(obj)`: see the click marker above.
* `0x417b10`, `0x416fb0`: see section 2.
* `0x417e70`, `0x417180`: attack/creation defaults (section 8).
* `0x4165d0`, `0x40ede0`, `0x417070`: pick list (section 2).
* `0x4170f0` **close all windows**: clears `0x48ce3c, 38, 40, 44, 48, 4c, 50, 54, 5c`, `0x48ce60` (calling the dye cancel `0x410360` first when it was 1), `0x48ce58, 64, 68, 6c`, and the player's
  `+0x588` and `+0x58c` (trade state). It does not clear `0x48ce30`.
