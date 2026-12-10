# RE round 1: structures (ShadowFlare.exe 0x430000..0x44ffff)

Offsets are hex byte offsets. "R" = functions that read it, "W" = that write it
(addresses in this range only). Sizes are 4 bytes unless stated. Guesses are
marked (guess).

## Player manager (`DAT_0048ce0c`)

| Off | Field | R / W |
|---|---|---|
| 0 | slot count (4) | 0x434b00 W; 0x434c60, 0x434c90 R |
| 4 | pointer to array of player pointers | 0x434b00 W |
| 8 | index of the local player, -1 none (the same function 0x434cd0 returns it) | 0x434ce0 W; 0x434cb0 R |

## Player object (0x1648 bytes, constructor 0x4408e0)

Header and identity

| Off | Field | R / W |
|---|---|---|
| 0 | network role of the player: 0 single, 1 host, 2 client | 0x4526a0 R |
| 4 | player number (index) | 0x434b00 W |
| 8 | -1 at construction (guess: connection id; used as the network connection key by 0x449ef0's caller) | 0x4408e0 W |
| 0xc | player number again (character number of the screen object) | 0x434b00 W; 0x434bb0 R |
| 0x10..0x16f | saved stat block, 0x58 dwords (the header of the save record: 6 dwords then 82 stats) | 0x445180 W; 0x445210 R; 0x44ea60 R |
| 0x28 | stat 0: sex (1 male) | 0x44cac0, 0x44ca.. R |
| 0x2c | stat 1: class | 0x448740 R |
| 0x30 | stat 2: class offered (0x10 novice, 6, 5, 9) | 0x430f80 R/W (ENABLECLASSCHANGE, GETCLASS); 0x4474b0 R |
| 0x34 | stat 3: level (1..100) | 0x430f80 R; 0x4300e0.. |
| 0x38 / 0x3c | stat 4, 5: attack speed, walking speed (base) | 0x44cac0 W |
| 0x40 / 0x44 / 0x48 / 0x4c | stat 6 HP max, 7 stale, 8 MP max, 9 stale | 0x44cac0 W |
| 0x50 | stat 10: strength (weight the character can wear) | 0x44cac0 W |
| 0x54, 0x58, 0x5c, 0x60 | stats 11..14: attack, defense, hit, evasion | 0x44cac0 W |
| 0x64, 0x68, 0x6c, 0x70 | stats 15..18: magic attack, magic defense, magic hit, magic evasion | 0x44cac0 W |
| 0x74 / 0x78 | stats 19, 20: the alignment point (x, y) on the affinity compass | 0x44a240 R/W; 0x44fba0, 0x44fd10 R/W |
| 0xed | start of the 100-byte class history (one byte per level, stats 49..73) | 0x44cac0 R |
| 0x150 / 0x154 / 0x158 | stats 74..76: companion row, level, experience | 0x430f80 R (op 44, TALKPARTNERSTATUS) |
| 0x15c | stat 77: companion knocked out (guess) | 0x440c20 W (0) |
| 0x170 + 4e | the effective block, `e = stat + 6` (written by 0x4507xx, not saved) | 0x44ea60 W (into the caller's copy) |
| 0x198 | effective attack speed (e = 10) | 0x44ea60 |
| 0x19c | effective walking speed (e = 11) | |
| 0x1a0 / 0x1a4 | HP max / current HP (e = 12, 13) | 0x430f80 R/W; 0x443490 R; 0x44f2f0 R/W; 0x44a240 R/W; 0x440c20 W |
| 0x1a8 / 0x1ac | MP max / current MP (e = 14, 15) | same |
| 0x1b0 | effective strength (e = 16) | overload test 0x450cd0 R |
| 0x1b4 / 0x1b8 | effective attack / defense, the numbers copied into an attack record by the blows (guess e = 17, 18) | 0x435e60 R |
| 0x2c0 | effective mine max (e = 84) | 0x446320 R; 0x449ef0 R; 0x44b020 R |
| 0x2cc | effective cast speed (e = 87) | 0x450cd0 R |

State machine and drawing

| Off | Field | R / W |
|---|---|---|
| 0x2d0 | flags: bit 0 = local player and left button held (also "this player is the local one"), bit 31 = needs a screen-object refresh | 0x434ce0 W; 0x440ca0 W (clears bit 31); 0x443490 R |
| 0x2d4 | zero at construction (guess) | 0x4408e0 |
| 0x2d8 | 1 = the slot is in use | 0x434b00 R; 0x440d00 W (0); 0x434c60 R |
| 0x2dc | busy flag: 1 while a state is running (blocks the click chain) | 0x435870, 0x435b60, 0x435e60 W |
| 0x2e0 / 0x2e4 | position x, y | everywhere |
| 0x2e8..0x2f7 | judgement box: left, top, right, bottom | 0x441550 R; 0x444ca0 |
| 0x300 / 0x304 | walk and run step (units per tick, int; the tick converts to a double at 0x3b0) | 0x4351f0, 0x435530 R |
| 0x308 | frame of the current chart | all states |
| 0x30c | tick counter of the state | all states |
| 0x310 | last frame checked for the blow flag (-1 at start) | 0x435e60 R/W |
| 0x314 | state (1 idle .. 0x2b) | 0x443a80 R |
| 0x318 | requested next state; 0 asks for idle | 0x443490 R/W |
| 0x31c | facing, 0..7 | all states |
| 0x320 | fall counter (state 5) | 0x435b60 W |
| 0x324 | stagger duration in ticks / fall flag | 0x435870 R; 0x443490 W |
| 0x328 | mines carried | 0x430f80, 0x449ef0, 0x445bd0, 0x446320 R/W |
| 0x32c / 0x330 / 0x334 / 0x338 | per-layer visibility (ints), and the three per-layer tints (shorts) | 0x444ca0 W |
| 0x340 | sprite set (index of the animation block) | all states R |
| 0x358 | aura sprite sheet | 0x4448b0 R |
| 0x374 | screen object pointer | 0x434bb0 W; 0x440ca0 R |
| 0x378.. | path walker (0x454930 advances it) | 0x4351f0, 0x443490 |
| 0x388 / 0x38c | walk target x, y | 0x443490 W |
| 0x390 / 0x394 | final target x, y | 0x4351f0 R |
| 0x3b0 | current step as a double | 0x4351f0, 0x443490 W |
| 0x3c0 | arrival kind 1..4 (facing 3, 7, 5, 1) | 0x4351f0 R |
| 0x3cc | last click target recorded by the walker | 0x4351f0 R |
| 0x3f0 / 0x3f4 | click reach (attack range) values | 0x449240 R |
| 0x3f8 | pointer to the input state (+8, +0x10, +0x24, +0x2c, +0x5c: window and mouse-button flags) | 0x443490, 0x448xxx R |
| 0x3fc | pointer to the mouse position (x, y) | click handlers R |
| 0x404 / 0x408 / 0x40c | amount box: active flag, buffer, id | 0x441970 W |
| 0x410 | a left click is pending | 0x443490 R/W |
| 0x418 | -1 at construction (guess) | |
| 0x41c | network "request outstanding" flag | 0x4526a0 R/W |
| 0x420 / 0x424 | the outstanding pickup: drop id and owner | 0x4526a0 W |
| 0x430 | an `RKC_MEMORY` object | 0x4408e0 |
| 0x43c | scenario change pending | 0x430f80 W (CHANGESCENARIO); 0x435b60 W |
| 0x440 / 0x444 | scenario id and spawn id to warp to | same |
| 0x454 | -1 (guess) | 0x430f80 W |
| 0x458 | the scenario (owner) the player is in | 0x434cb0 users R |
| 0x460, 0x468, 0x470, 0x474, 0x480 | received network position: flag, owner, x, y, facing | 0x443490 R |
| 0x484, 0x494, 0x498, 0x49c, 0x4a0 | received network walk: flag, mode (0 walk, 1 run, 2 turn), x, y, facing | 0x443490 R/W |
| 0x4a4, 0x4b4, 0x4bc | received facing change: flag, next state, facing | 0x443490 R/W |
| 0x4e0 / 0x4e4 | the two spell sprite helpers (0x32 and 100 entries) | 0x445710 |

Items and containers

| Off | Field | R / W |
|---|---|---|
| 0x4e8 | worn helmet (armor subtype 0) | 0x44ea60 R |
| 0x4ec | worn body armor (subtype 1) | |
| 0x4f0 | worn boots (subtype 3) | |
| 0x4f4 | worn weapon | |
| 0x4f8 | worn shield (subtype 2) | |
| 0x4fc, 0x500, 0x504, 0x508 | worn accessories 1..4 | |
| 0x50c / 0x510 | alternate weapon / alternate shield | 0x430f80 (REPAIR, GETREPAIRPRICE) |
| 0x514 | backpack list (9 x 4 cells); gold is the piles in it | everywhere |
| 0x518 | belt list (4 x 2) | 0x449ef0, 0x44a5f0 |
| 0x51c | warehouse list (9 x 10) | 0x447970 |
| 0x520 + 4 t, t < 10 | storage tab lists | 0x44ab60 |
| 0x548 + 4 i, i < 4 | special-item lists (scenario, collector, extra, attribute medicines) | 0x449ef0, 0x44ae20 |
| 0x558 | selected storage tab | 0x44ab60 R |
| 0x55c + 4 n, n < 10 | EXSTRGn (storage tab unlock values) | 0x4346b0 R; 0x434920 W |
| 0x584 | pointer to the open shop list | 0x450690 W (op 5); 0x4480c0 R |
| 0x588 | shop interaction: 1 browsing, 2 an item is held from the shop | 0x4480c0, 0x446320 R/W |
| 0x58c | shop item held flag | 0x4480c0 W |
| 0x590..0xc9f | equipment record for the network (0x1c4 dwords) | 0x4452c0, 0x445430 |
| 0xca0 | position trail write index | 0x44e960 R/W |
| 0xca4 + 8 k | position trail, 180 (x, y) pairs | 0x44e960 W; 0x44e9e0 R |

Combat, spells, auras

| Off | Field | R / W |
|---|---|---|
| 0x1264 | the target character of the current blow (-1 none) | 0x435e60 R; 0x448740 W |
| 0x1268 | aim angle, double | 0x448740 W |
| 0x127c | selected quick spell (the bar strip) | 0x447570 R/W |
| 0x1280 / 0x1284 | text-input id and state | 0x443490 R |
| 0x1288 | strip mode (attack / magic) | 0x447570 |
| 0x1440 + 4 s, s < 22 | spell state, 3 = learned | 0x430f80 (ops 67, 69); 0x447790 R |
| 0x1498 + 4 s | spell level (cast level, saved as shorts, 0x16 of them) | 0x44f6f0 R/W |
| 0x14f0 + 4 s | spell use counter | 0x44f6f0 R/W |
| 0x1548 | click target id waiting for the player to arrive (-1 none) | 0x443490 R/W |
| 0x154c | mines laid (counter for the network) | 0x445bd0 |
| 0x1550 | cleared when Increased-Power starts | 0x445bd0 W |
| 0x1554 | Increased-Power ticks left (900 at start) | 0x4351f0, 0x443490 R/W; 0x445bd0 W |
| 0x1558 | the Increased-Power aura frame | 0x4448b0 |
| 0x155c, 0x1560 | -1 / 0 at release (guess) | 0x440d00 |
| 0x1570 / 0x1574 | the gold pile waiting in the amount box; list kind (0 backpack, 1 warehouse, 2 storage) | 0x44a6f0, 0x44a9f0, 0x44ab60 W |
| 0x1578 | resists being pushed | 0x435870 R |
| 0x1580 | push direction (double) | 0x435870 R |
| 0x1588 | blink / shake counter; bit 0 chooses the side of the 10 unit shake | all states R; 0x443490 W |
| 0x158c, 0x1590, 0x1594 | size and two arrays of the saved mission state (guess) | 0x44cac0 W |
| 0x159c | SETUNLOCKSW flag, cleared each tick | 0x430f80 W; 0x443490 W |
| 0x15a0 | companion on/off toggle on the bar | 0x445bd0 R/W |
| 0x15a4, 0x15a8 | saved-file fields (guess) | 0x44cac0 W |
| 0x15d8 | a per-player identity number saved in the slot record | 0x445180 R/W |
| 0x15dc / 0x15e0 | Berserker: drain percent (non-zero = on) and level | 0x44ea60 R; 0x44f2f0 R |
| 0x15e4 | Moon: drain percent (non-zero = on) | 0x44f2f0 R |
| 0x15ec | the third toggled spell (Energy Shield, guess) | 0x444be0 R |
| 0x15f0 | hit mark on the player: 0 none, 1 stagger mark, 2 petrified | 0x435870, 0x443cb0 |
| 0x15f4 / 0x15f8 | frames of the berserk and moon auras | 0x444960, 0x444be0 |
| 0x15fc | (guess) | 0x434ef0 R |
| 0x1618 | blow counter | 0x435e60 W |
| 0x161c | push delay ticks | 0x435870 R/W |
| 0x1620 | allows the bow state (guess) | 0x4488c0 R |
| 0x1624 | (guess) set by an NPC order | 0x443490 R |
| 0x1628 / 0x162c | Energy Shield flash: active, frame | 0x444a20 |
| 0x1630 / 0x1634 | Magic Shield flash: active, frame | 0x444b00 |
| 0x1638 / 0x163c | HP / MP regeneration remainder accumulators | 0x44f2f0 R/W |

## Script runner (see section 1 of r1-player-items.md)

| Off | Field |
|---|---|
| 0 | scenario (first dword = network role) |
| 4 | the compiled script |
| 8 / 0xc | enemy-alive count / table (12-byte entries id, value, spare) |
| 0x10 / 0x14 | TEMP count / table |
| 0x18 / 0x1c | NET count / table |
| 0x20 | talk speaker character |
| 0x24 | talk window (0 NPC, 1 companion) |
| 0x28 | talk y offset |
| 0x2c / 0x30 | TALK result operand (type, value) |
| 0x34 | shop list array |
| 0x38 + 8 i, i < 20 | SETMSGDEFINE operand pairs |

## Item instance, as seen through the accessors used here

Accessors live in 0x465000..0x467800 (other round); this lists what the code
in this range reads.

| Accessor | Meaning |
|---|---|
| 0x456210 | category (0 weapon, 1 armor, 2 accessory, 3 consumable, 4 misc) |
| 0x466390 | id within the category |
| 0x4661c0(item, 0) | the item's number: the gold amount of a pile, the pile count... (index 1 is the base price class) |
| 0x466440 | set the amount |
| 0x466480 | special-list index (-1 an ordinary item) |
| 0x466490 | pointer to the fixed cell (x, y) in that list |
| 0x4663e0(item, x, y) | set the cell in the list |
| 0x466110(item, k) | sound clip k of the item (0 pick up, 1 put down, 3 equip, 4 swing) |
| 0x4308a0 / 0x4308b0 | width and height in cells (+0x20, +0x24) |
| 0x467720 | current durability, 0x467710 maximum |
| 0x467780 | required level |
| 0x4672f0 | two-handed weapon flag |
| 0x4669f0 | consumable tail pointer: `[0]` usable on the belt, HP, MP, HP %, MP %, companion HP, companion HP %, pole, distance |
| 0x4677a0 | base block (10 ints: attack, hit, defense, evasion, the four magical, attack speed, walking speed) |
| 0x467740 / 0x466900 / 0x4659a0 | option triple array of a weapon / armor / accessory: option k at `12 k` (value, min, max) |
| 0x467760 / 0x466920 / 0x4659c0 | the elemental triple array of the same (8 triples) |
| 0x427b40 / 0x4663c0 / 0x4670d0 | identified flag test / set on one item / set on a list |
| 0x466b00(list, x, y, w, h) | the item that overlaps a cell rectangle (-1 = any) |
| 0x466b60 | count of items overlapping a rectangle (0, 1 or more) |
| 0x466be0 / 0x466bc0 / 0x466c40 / 0x466f80 | take out of a list / put in at its cell / delete / find a free spot |
| 0x466d70 / 0x466da0 | total gold in a list / spend gold from it |
| 0x4671c0(list, cat, id) | find an item of that kind in the list |

## Option indices seen (item option k, from the summed helpers)

0 attack, 1 defense, 2 hit, 3 evasion, 4..7 the magical four, 8 attack speed,
9 walking speed, 10 HP max, 11 MP max, 12 strength, 13 spell level bonus
(all in 0x44ea60); 17 HP regeneration percent, 18 MP regeneration percent
(0x44f2f0); 19 spell cost cut (0x44f610); 20 chance and 21 value of a proc
(0x44f7a0); 22 and 23 healing potion boosts for HP and MP (0x44a240); 24
chance and 25 value (0x44f990); 26 (0x44f8b0, unread consumer); 27 mine power, 28
mine max, 29 cast speed (0x44ea60); 14, 15, 16 are the stagger resistances
read by 0x450d90 (other round).
