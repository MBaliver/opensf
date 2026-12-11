# RE round 3a: struct fields (0x401000..0x418000)

Offsets are byte offsets from the object pointer (`this`). "R" = read by, "W" = written by (function
addresses, all in `ShadowFlare.exe`). Sizes are 4 bytes unless noted. `guess` marks inferred meanings.
Behaviour is in `r3a-core-ui-combat.md`. The player object (`Pl`) fields that rounds 1 and 2 already map are
in `r1-structs.md` / `r2-structs.md`; only new ones are here.

## The UI object (the big game object; `this` of 0x4039f0, 0x404760, 0x4103c0, ...)

Reached as `DAT_0048ce0c`'s owner; the same object holds the three states.

| off | name | meaning | R / W |
|---|---|---|---|
| +0x008 | hwnd | the window handle (RKC_WINDOW base `+8`) | 0x4016b0, 0x401b90 |
| +0x56c, +0x578, +0x584, +0x590 | DIBs | 640x480 title picture, 640x480 black, 24x24, 64x32 cursor images | 0x4016b0 W, 0x4013a0 |
| +0x59c | state | 0 title, 1 character select, 2 game | 0x4023d0 |
| +0x5a0 | UPDIB | picture packet object (= `DAT_00482d10`) | 0x4016b0, 0x401b90 |
| +0x5a4 | RPGSCRN | the screen object | 0x401b90 |
| +0x5a8 | DBFCONTROL | the drawing thread | 0x4016b0, 0x401b90 |
| +0x5ac | | a helper freed with 0x403040 | 0x401b90 |
| +0x5b4 | RKC_NETWORK | network object | 0x401b90 |
| +0x5b8 | DSOUND | sound object | 0x4016b0 |
| +0x5bc | title state | embedded title object | 0x4023d0 |
| +0x620 | select state | embedded character-select object | 0x4023d0 |
| +0x684 | game state | embedded game object | 0x4023d0 |
| +0xa010 | map manager | pointer to the map set (0x1a8 bytes, ctor `0x425e00`; confirmed 2026-12-11): +0 count, +4 array of map objects, +8 current map id, +0xc current map object (its object table is at +0x30, read by `0x427aa0`); `0x426200` switches map and stores +8 / +0xc; `0x417070` looks an object id >= 10000000 up in the current map's table | 0x417070, 0x426200 |
| +0xa018 | players | the player list (`0x434cb0(+0xa018)` = the local player) | everywhere |
| +0xa01c | held item | the item under the mouse for the dialog | 0x417300 |
| +0xa024 | AIControl | RKC_RPG_AICONTROL object | 0x4127d0 |
| +0xa02c | MP shown | displayed MP bar width (eases 4 px / tick) | 0x4039f0 |
| +0xa030 | weight cells | displayed durability / weight gauge cells | 0x407170 |
| +0xa034 | weight settled | 1 when `+0xa030` reached its target | 0x407170 |
| +0xa038 | level pop | displayed-level counter (-1 start; 10000..10008 pop) | 0x4039f0 |
| +0xa03c | item-area glow | 0..10 | 0x407170 |
| +0xa040 | dragged item | the item held by the mouse (0 none) | 0x4087b0, 0x407170, 0x409000 |
| +0xa044 | flag | ITEM window (draws Status.njp 5/6 and calls 0x405750) | 0x404760 |
| +0xa048 | flag | MAGIC/ITEM equipment window group (patterns 2, 3, 0/1) | 0x404760 |
| +0xa04c | flag | second STATUS-like window (pattern 6 branch) | 0x404760 |
| +0xa050 | flag | trade window `0x48ce44` (patterns 7, 8, 9; corrected 2026-12-11, was called the warehouse) | 0x404760 |
| +0xa054 | flag | warehouse window `0x48ce48` (patterns 0xe, 0xf; corrected 2026-12-11, was called the left spell window) | 0x404760 |
| +0xa058 | flag | tabbed storage window `0x48ce4c` (patterns 0xe, 0xf, 0x49 and ten tab icons; corrected 2026-12-11) | 0x404760 |

| +0xa044 | flag | STATUS window, first page (draws Status.njp pattern 5 and calls 0x405750; read 2026-12-11) | 0x404760 |
| +0xa048 | flag | ITEM window: equipment and bag (patterns 2, 3, 0/1, 0x406aa0, 0x408a80; the toggle `0x4050f0` sets it, address 0x48ce3c) | 0x404760 |
| +0xa04c | flag | STATUS window, second page (pattern 6, same `0x405750`) | 0x404760 |
| +0xa050 | flag | warehouse window (patterns 7, 8, 9) | 0x404760 |
| +0xa054 | flag | left spell/skill window (patterns 0xe, 0xf) | 0x404760 |
| +0xa058 | flag | tab window (pattern 0x49 and ten tab icons) | 0x404760 |
| +0xa05c | flag | warp (Transport) list window | 0x404760 |
| +0xa060 | flag | mission list window | 0x404760 |
| +0xa064 | flag | HELP window | 0x404760 |
| +0xa068 | flag | OPTIONS (ESC) window | 0x404760 |
| +0xa06c | flag | DYE window | 0x404760 |
| +0xa070 | flag | MAP window | 0x404760 |
| +0xa074 | flag | trade window (pattern 0x65 / 0x72) | 0x404760 |
| +0xa078 | flag | blackjack table | 0x404760 |
| +0xa07c, +0xa080, +0xa084 | pressed flashes | patterns 0x11, 0x12, 0x10 at tint 300 for one draw | 0x4039f0 |
| +0xa08c | run flag | 1 = running (pattern 10 else 11) | 0x4039f0 |
| +0xa0a4 | tick | frame counter used for blinking | 0x4039f0, 0x4050f0, 0x40d4d0 |
| +0xa0a8, +0xa0ac | bar slide | state 0..5 and its counter | 0x4088b0, 0x404760 |
| +0xa0bc | warp flags | array of ints, one per row of T40 (`WARPi`) | 0x40c950 |
| +0xa0c0, +0xa0c4 | missions | count and the quest state array (0 none, 1 taken, 2 done) | 0x4050f0 |
| +0xa6d4 | tooltip lock | non-zero suppresses the tooltip | 0x408db0, 0x409000 |
| +0xa6f0 | RPG_TABLE | the table set used by the warp list | 0x40c950 |
| +0xa710 | pressed spell | spell being dragged to a quick slot, -1 none | 0x404760, 0x404e40 |
| +0xa714 | quick spells | eight ints: spell index or -1 | 0x404e40, 0x404ee0, 0x412fb0 |
| +0xa734 | | 1 hides the spell bar in view mode 0x11 | 0x404ee0 |
| +0xa754 | options stage | 0 menu, 1 saving then title, 2 and 3 confirms, 4 saving then exit | 0x4103c0 |
| +0xa758 | pick list | OBJECTDISP list of what is under the mouse | 0x4165d0, 0x40ede0, 0x416bb0 |
| +0xa7e4 | mine hide | countdown hiding the MINE button | 0x4039f0 |
| +0xa7ec | power counter | frame counter for the power button blink; 0 on a kill | 0x4039f0, 0x4134a0 |
| +0xa800, +0xa804 | mission banner | counter (-1 idle), text | 0x412220 |
| +0xa908, +0xa90c | mission name | row and frames left of the name text | 0x4050f0 |
| +0xa930 | power pressed | frames left of pattern 0xd | 0x4039f0 |
| +0xa934 | warp page | current page of the warp list | 0x40c950 |
| +0xa940 | click size | 0..4 (MINI..MAX; index into the half-size table `{0,0xc,0x10,0x18,0x30}`) | 0x416bb0 |
| +0xa944 | range box | 1 = draw the pick box ("Click Range" ON) | 0x416bb0 |
| +0xa948 | click ranks | five ints, rank of each target kind (0 enemy, 1 object, 2 item, 3 people, 4 companion in the options order; 4 = first) | 0x4103c0, 0x4165d0 |
| +0xa95c..+0xa968 | click marker | counter 8, x, y, object number | 0x412950, 0x416bb0 |
| +0xa96c | credits counter | -1 idle, runs to 0x578 | 0x412380 |
| +0xa978, +0xa980 | tooltip state | delay counter and "shown" flag | 0x408db0.. |
| +0xa984, +0xa988, +0xa98c, +0xa990 | visual screen | length, "chain" flag, counter, picture index | 0x417bd0 |
| +0xa994 | map caption pulse | 0..59 | 0x40d4d0 |
| +0xa998, +0xa99c | map scroll | x, y offset (steps 16 / 10) | 0x40d4d0 |
| +0xa9c8 | weapon set | 0 = set I active, 1 = II | 0x406aa0 |
| +0xa9cc, +0xa9d0, +0xa9d4, +0xa9d8 | set locks | weapon I/II and shield I/II "stored" flags | 0x406aa0 |
| +0xa9e4, +0xa9e8, +0xa9ec | dye backups | saved colour words of weapon, shield, body | 0x410360 |
| +0xa010 | map manager | `0x417070` reads its +0xc (`0x456210`) = the current map object; confirmed 2026-12-11 | 0x417070 |
| +0xadb8 | cfg hud flag | SFlare.Cfg word 4 | 0x401eb0, 0x401d10 |
| +0xadc0, +0xadc4, +0xadc8 | cfg | semi-transparent shadow, semi-transparent objects, display darkness | 0x401eb0 |
| +0xadd0 | cfg | forced to 1 on load (click scheme) | 0x401eb0 |
| +0xadd4 | cfg | save image | 0x401eb0 |
| +0xafc4 | cfg | click range 0..4 (default 2) | 0x401eb0 |
| +0xafc8 | cfg | click range ON (0 / 1) | 0x401eb0 |
| +0xafcc | cfg | five ints, the click priority (a permutation of 0..4) | 0x401eb0 |
| +0xb144 | text object | the in-game text input object | 0x4016b0 |
| +0xb148 | cfg | window mode flag | 0x401eb0 |
| +0xb150 | mutex | game mutex handle | 0x401460, 0x401480 |
| +0xb154 | IME | the (detached) IME context | 0x4016b0 |
| +0xb174, +0xb178 | cfg | sfx and bgm volume, hundredths of dB, -10000..0 | 0x401eb0 |
| +41000 (0xa028) | HP shown | displayed HP bar width (eases 2 px / tick) | 0x4039f0 |
| +0xa254.. / +0xa3d4.. | sparks | 128-int arrays (state, speed, y wobble) for the HP and MP bar sparks | 0x4039f0 |

## Globals of the UI (data segment; cleared or read here)

| addr | meaning |
|---|---|
| 0x48ce38 | window flag (game object `+0xa044`, address = 0x482df4 + offset): STATUS window, first page (Status.njp pattern 5, `0x405750`), right half |
| 0x48ce3c | window flag `+0xa048`: ITEM window (equipment and bag: patterns 2, 3, 0/1, `0x406aa0`, `0x408a80`), left half |
| 0x48ce40 | window flag `+0xa04c`: STATUS window, second page (pattern 6) |
| 0x48ce48, 0x48ce4c, 0x48ce50 | window flags `+0xa054` (spell window, patterns 0xe/0xf), `+0xa058` (tab window, pattern 0x49 and ten icons), `+0xa05c` (warp list `0x40c950`); right half |
| 0x48ce44 | window flag: trade or script dialog table (full width; blocks most windows) |
| 0x48ce54 | Mission List (full width) |
| 0x48ce58 | HELP (full width) |
| 0x48ce5c | window flag `+0xa068`: OPTIONS (ESC) window (`0x4103c0`); the world click is ignored while it is set (confirmed 2026-12-11) |
| 0x48ce60 | DYE (calls 0x410360 when closed while on) |
| 0x48ce64 | MAP (right half 0x10) |
| 0x48ce68 | left-half flag (view mode bit 0) |
| 0x48ce6c | blackjack (full width) |
| 0x48ce90 | set to 1: the frame tick returns to the title (0x4023d0(0,0)) |
| 0x48ce98 | frame counter (also used for the volume bar tint) |
| 0x48d52c | last F-key (0..8) |
| 0x48d530 | Semi-transparent Shadow option (0x4103c0 toggle) |
| 0x48d534 | Semi-transparent Objects option |
| 0x48d538 | Display Darkness option |
| 0x48d544 | Save Image at Game End option |
| 0x48d70c | save image phase (1 saving, 2 write the thumbnail); also the Pause key flag |
| 0x48d734 | Click Range size (0..4, default 2) |
| 0x48d738 | Click Range ON/OFF |
| 0x48d760 | credits trigger (-1 idle, 0 start) |
| 0x48d7f0 | blackjack table object (see below) |
| 0x48d878..0x48d894 | blackjack state: counter, dealt, result timer 200, stand flags |
| 0x48d8b8 | window mode (1 window, 0 full screen) |
| 0x48d8d4, 0x48d8d8 | title state (2 waiting, 3 go), enter allowed |
| 0x48d8e4, 0x48d8e8 | sfx, bgm volume (hundredths of dB, -10000..0; options slider writes -3000..0 or -10000) |

## The mouse object (`Pl+0x3f8`) and pointer (`Pl+0x3fc`)

`*(*(Pl+0x3fc))` = mouse x, `[1]` = mouse y (640x480 UI space). The mouse state object: `+0x8` button held,
`+0x10` left pressed this tick, `+0x2c` another button pressed, `+0xb0 / +0xcc / +0xe8 / +0x104` arrow keys (up / down / left / right held; confirmed 2026-12-11: they scroll the map window by 10 / 16 units, `0x40d4d0`). The object is the key-slot array of the input object polled by `0x4562f0`: slot `n` is 0x1c bytes at `n * 0x1c` (+0 virtual-key code, +4 previous, +8 held, +0xc changed, +0x10 pressed this tick, +0x14 released this tick, +0x18 ticks held), so `+0x8` / `+0x10` are the left button held / pressed and `+0x24` / `+0x2c` the right button. The codes come from the table at `0x47fac0`: slots 0 left button, 1 right button, 2 Shift, 3 Ctrl, 4 Alt, 5 `0x2a`, 6 Up, 7 Down, 8 Left, 9 Right, 10 numpad +, 11 numpad -, 12 Tab, 13 Esc, 14 Enter, 15 Space, 16..41 A..Z, 42..51 0..9, 52..61 numpad 0..9 (the table has 62 codes but the set-up loop copies 74 words, so slots 62..73 take the first bytes of the string "System\Game\Parameter" as codes; they never read as pressed). Hence `+0x158` = Tab held (with a left click it orders the companion to walk to the point, `0x441c00`, and it blocks the attack click `0x4488c0`), `+0x17c` = Esc pressed, `+0x190` = Enter held (recentres the map window), `+0x198` = Enter pressed (advances a message `0x417bd0`; with no window open it starts the text input, `0x4429b0` -> `0x441970`).

## Player object additions (`Pl`)

| off | name | meaning | R / W |
|---|---|---|---|
| +0x28 | sex | base stat 0 (1 male, 0 female); base stat `n` is at `+0x28 + 4 n` | 0x412fb0 |
| +0x2c | class | base stat 1 (5 hunter, 6 warrior, 9 wizard, 16 novice) | 0x412fb0 |
| +0x30 | class offer | base stat 2 | 0x412fb0 W |
| +0x34 | level | base stat 3 (1..100) | 0x412fb0, 0x4134a0 |
| +0x38, +0x3c | attack speed, walk speed | stats 4, 5 | 0x412fb0 |
| +0x40 | HP max (base) | stat 6 | 0x412fb0 |
| +0x44 | HP (base copy) | stat 7 | |
| +0x48 | MP max (base) | stat 8 | |
| +0x50..+0x58 | strength, attack, defense | stats 10, 11, 12 | 0x412fb0 |
| +0x5c, +0x60 | hit, evasion | stats 13, 14 | 0x412fb0 |
| +0x64, +0x68, +0x6c, +0x70 | magic attack, magic defense, magic hit, magic evasion | stats 15..18 | 0x412fb0 |
| +0xc0 | kills | stat 38: kills since the last level-up | 0x4134a0 |
| +0xc4..+0xe4 | kills by weapon subtype | stats 39..47, nine counters (index 8/9 = staff, rod count as magic at +0xe4) | 0x4134a0, 0x412fb0 |
| +0xe8 | exp | stat 48 | 0x4134a0 |
| +0xec | class history | one byte per level (100 bytes) | 0x412fb0 |
| +0x150, +0x154, +0x158 | companion kind, level, exp | | 0x412e20, 0x4134a0 |
| +0x188 + 4 n | effective stat n | the rebuilt block (+0x160 from the base block) | 0x4134a0, 0x4039f0 |
| +0x194 | effective level | (stat 3) | 0x4039f0 |
| +0x1a0, +0x1a4 | HP max, HP | stats 6, 7 effective | 0x4039f0 |
| +0x1a8, +0x1ac | MP max, MP | stats 8, 9 effective | 0x4039f0 |
| +0x1b0 | carry limit | stat 10 effective | 0x407170 |
| +0x1c4, +0x1c8, +0x1cc | spell power bonus, ..., magic hit bonus | read by the spell casters (word 4, 5, 0x24 of the attack) | 0x439730 |
| +0x1440 | spell flags | 22 ints (bit 0 known, bit 1 usable; 3 = learned) | 0x412fb0, 0x404ee0 |
| +0x1498 | spell levels | 22 ints | 0x412fb0 |
| +0x127c, +0x1288 | chosen spell, attack/magic mode | | 0x404ee0 |
| +0x1550 | total kills | | 0x4134a0 |
| +0x15e4, +0x15e8 | Moon active, Moon level | Moon: table 200 column `level - 1` | 0x4138b0 |
| +0x3f8 | mouse state | object, see above | |
| +0x3fc | mouse pointer | pointer to x, y | |
| +0x440, +0x444, +0x43c, +0x454, +0x2dc | warp request | destination, spawn, request flag, -1, 0 | 0x40c950 |
| +0x458 | map | the map object the player is in | |
| +0x4e8, +0x4ec, +0x4f0, +0x4f4, +0x4f8 | worn | head, body, feet, weapon, shield | |
| +0x4fc, +0x500, +0x504, +0x508 | worn | the four accessory / belt-like slots (nine worn slots in total with the first five) | |
| +0x50c, +0x510 | set II | stored weapon, shield | |
| +0x514, +0x518, +0x51c, +0x520 + 4 t, +0x548.. | lists | backpack, belt, warehouse, storage tabs, item window tab lists | 0x407170 |
| +0x588, +0x58c | trade state | cleared by "close all windows" | 0x4170f0 |
| +0x4f4 / index 0x13d, 0x4f8 / 0x13e, 0x50c / 0x143, 0x510 / 0x144 | weapon sets | `piVar3[0x13d]` etc. | 0x406aa0 |

## Companion object additions (`C`, at `+0xc4` the stat record)

| off | name | meaning |
|---|---|---|
| +0xc4 + 0x20 | attack speed | row 0 of T(800 + kind) |
| +0xc4 + 0x24, +0x28 | walk speed, run speed | rows 1, 2 |
| +0xc4 + 0x1c | element | row 13 |
| +0xc4 + 0x2c | row 4 | unnamed (clamped >= 1 after Moon) |
| +0xc4 + 0x34 | HP max | row 3 + gear |
| +0xc4 + 0x3c..+0x4c | attack, hit, defense, evasion, magic attack | rows 5..9 + gear |
| +0xc4 + 0x50 | magic hit | row 11 |
| +0xc4 + 0x54 | magic defense | row 10 |
| +0xc4 + 0x58 | magic evasion | row 12 |
| +0xc4 + 0x68, +0x6c, +0x70 | look values | T60 columns 2, 3, 4 |
| +0xc4 + 0x84..+0x90 | leap values | rows 14..17 |
| +0xf8, +0xfc | HP max, HP (object copy) | |
| +0x214 | owner | pointer to the player object |
| +0xc4..: field offsets used by the damage function: `+0xc4 + 0x44` = word 3 defense (+0x108), `+0xc4 + 0x54` = word 4 magic defense (+0x118) | |

## The target block that `0x412a40` reads (`param_2`)

| word | off | meaning |
|---|---|---|
| 0 | +0x00 | class: 0 player, 1 companion, 2 enemy |
| 3 | +0x0c | defense |
| 4 | +0x10 | magic defense |
| 5.. | +0x14 + 4 e | the player's resist level for element e (-10..10) |
| 0xd | +0x34 | the target's own element |

## Attack record additions (see `r2-structs.md` for the rest)

| word | meaning |
|---|---|
| 0 | attacker class: 0 player, 1 companion, 2 enemy |
| 1 | blow kind: 3 = spell (magic formula), 1 = the Warrior's third blow (damage roll `+10` instead of `+9`), 0 plain |
| 6..13 | the player's eight elemental levels (filled by `0x44fca0`); only word `6 + (target element ^ 1)` is read by the physical player-hits-enemy formula |
| 0x1f | the caster's level (player spells) or the enemy's rank (`+0xdc`) |
| 0x20 | the attack's element: the spell's T19 value for spells, the enemy's own element (`+0xd8`, plain, **no +1**) for its blows, -1 for traps |
| 0x24 | hit rate (spell: T18 + `Pl+0x1cc`) |
| 0x25 | 1 = fixed damage (`word 4`) |

## Item option block (the triples read by `0x40aed0` and `0x4138b0`)

39 triples of three ints (value, plus two more): the block pointer `0x467740(item,0)` (weapons), `0x466900` (armour), `0x4659a0` (accessories). Triple `k` starts at int `3 k`:

0 attack, 1 defense, 2 hit, 3 evasion, 4 magic attack, 5 magic defense, 6 magic hit, 7 magic evasion, 8 attack speed, 9 walking speed, 10 max HP, 11 max MP, 12 strength, 13 magic level, 14 stiffness probability, 15 stiffness duration, 16 the "high damage / avoid counter" flag, 17 life recovery, 18 mental recovery, 19 mental consumption, 20 reflection generation, 21 reflection rate, 22 stamina medicine effect, 23 mental medicine effect, 24 absorption incidents, 25 absorption rate, 26 amount of gold, 27 mine effect, 28 number of mines, 29 speed of chant, **30 companion HP, 31 companion attack, 32 companion hit, 33 companion defense, 34 companion evasion, 35 companion magic attack, 36 companion magic hit, 37 companion magic defense, 38 companion magic evasion**.

`0x4138b0` reads the item records' bytes at `+0x168, +0x174, +0x180, +0x18c, +0x198, +0x1a4, +0x1b0, +0x1bc, +0x1c8` = triples 30..38 of the item (word = value).

## Blackjack table object (at 0x48d7f0)

| off | meaning |
|---|---|
| +0x00 | cards in hand A |
| +0x04..+0x40 | hand A cards (suit << 16 | rank, bit 31 face down, suit 4 = joker, rank 0) |
| +0x44 | cards in hand B |
| +0x48..+0x84 | hand B cards |
| +0x98 | set to 1 by the reset |

## SFlare.Cfg (16 ints = 64 bytes)

`0x401d10` writes, in this order: `+0xb148` window flag, `+0xadc0` shadow, `+0xadc4` objects, `+0xadc8` darkness, `+0xadb8` hud flag, `+0xadd0` (forced 1), `+0xadd4`
save image, `+0xafc4` click range, `+0xafc8` click range ON, five priorities from `+0xafcc`, `+0xb174` sfx volume, `+0xb178` bgm volume (4 x 7 + 4 x 2 + 20 + 8 = 64 bytes).
