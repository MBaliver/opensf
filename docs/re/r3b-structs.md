# RE round 3b: struct fields (0x418000..0x467830)

Offsets are byte offsets from `this`. `guess` marks inferred meanings. Behaviour is
in `r3b-world-effects.md`.

## Game object (`this` of 0x41ce90 / 0x41e4f0, about 0xab00 bytes)

| off | name | meaning | R / W |
|---|---|---|---|
| +0xa010 | scenario list | 0x1a8-byte object (`0x425e00`) | ctor, 0x41d3f0 |
| +0xa014 | text list | holder of a text-object list (`0x4576d0`) | ctor |
| +0xa018 | player manager | 12 bytes (`0x434a60`): count, array, local index | everywhere |
| +0xa01c | text-box manager | 0x28 bytes (`0x457c70`) | ctor |
| +0xa020 | item factory | 0x14 bytes (`0x462a30`): five lists | ctor |
| +0xa024 | AI control | `RKC_RPG_AICONTROL` | ctor |
| +0xa090 | running | 1 while a session runs | 0x41d970 W |
| +0xa0a0 | handshake step | client join step 0..4 | 0x41d970 |
| +0xa0b0, +0xa0b4 | sync masks | bit n = part n of the join received (`0x1fff` = all 13) | 0x418ea0, 0x4190b0 |
| +0xa0b8, +0xa0bc | table 40 | row count and a dword array | 0x41d3f0 W |
| +0xa0c0, +0xa0c4, +0xa0c8 | table 41 | row count and two dword arrays | 0x41d3f0 W |
| +0xa0cc, +0xa0d0 | global vars | count 1000 and 4000-byte zeroed block | ctor |
| +0xa6e4..+0xa6ec | script tables | received ELIV (count `+0xa6e4`, data `+0xa6e8`), TEMP (`+0xa6f4`, `+0xa6f8`), done flag `+0xa6ec` | 0x4190b0 |
| +0xa6f0 | table set | `RKC_RPG_TABLE` | ctor |
| +0xa73c | shadow transparency | passed to `SetShadowTransFlag` | 0x41d3f0 |
| +0xa758 | object display | `RKC_RPGSCRN_OBJECTDISP` | ctor |
| +0xa760, +0xa764 | host/client IP banner | 300-tick counter and text | 0x41d970 |
| +0xa91c | strip DIB | 0x204 x 0x117 x 24 bpp | ctor |
| +0xa974 | sync slots | array of four 0x6c-byte slots (count dword at -4) | ctor, 0x420xxx |
| +0xaaa8, +0xaab4 | work DIBs | 640 x 420 x 8 bpp, grey ramp | 0x41d3f0 |

## Title object (members of the Game, `this` of 0x421a00 / 0x421c50 / 0x4253c0)

| off | name | meaning |
|---|---|---|
| +0x00 | tint | `(0x15 - +8) * 0x32` during the fade |
| +0x04 | scroll | 0..1000 |
| +0x08 | fade counter | 0x14 -> 0 |
| +0x0c | request | 0x1392 / 0x13a0 start game |
| +0x18 | first tick | 1 on open |
| +0x20 | chosen mode | 1 single, 2 network |
| +0x24 | page | 0 title, 1 character list |
| +0x28 | pending action | 0x14 enter, 0xc network, 10 exit |
| +0x38, +0x3c | lists | helper and save list head (nodes 0x168 + 4 = 0x16c bytes, next at +0x168) |
| +0x48 | selected button | 0..2 |
| +0x4c, +0x50, +0x54 | hover | flag and last mouse x, y |
| +0x60 | busy lock | set after a click |

## Save-list node (`0x423890`, 0x16c bytes)

`+0` path string handle (`0x423900`), `+4` preview DIB (12-byte `RKC_DIB`), `+0x168` next node.

## Input entry (0x1c bytes, `0x4562f0`)

`+0` virtual key, `+4` previous state, `+8` current state, `+0xc` changed, `+0x10` pressed
this tick, `+0x14` released this tick, `+0x18` ticks held. The poll object: `+0` count, `+4`
array, `+8/+0xc` previous mouse position, `+0x10/+0x14` mouse x, y (client coordinates), `+0x18`
window handle.

## Scenario list (`0x425e00`)

`+0` count, `+4` array of map slot pointers, `+8` = -1, `+0xc` = 0, `+0x10` BGM number
loaded (-1), `+0x14` BGM tick counter.

## Map slot (0x74 bytes, ctor `0x427690`)

| off | name | meaning |
|---|---|---|
| +0x00 | loaded | flag |
| +0x04 | number | scenario number, -1 empty |
| +0x14 | next id | next option-object id, initially 40000000 |
| +0x18 | players | players on the map |
| +0x30 | object list | 12 bytes |
| +0x34, +0x38 | entries | count and 16-byte entries `{id, ...}` |
| +0x3c | ground block | |
| +0x40, +0x44, +0x48 | object blocks | |
| +0x4c | text list | |
| +0x54 | script | `RKC_RPG_SCRIPT` |
| +0x58 | runner | script runner, 0xd8 bytes |
| +0x5c | effect list | 12 bytes |

## Object-list node (0x10 bytes) and list (12 bytes)

Node: `+0` type (0 scenery/effect object, 1 stateful scenery, 2 enemy, 3 ground item,
4 option object, 5 companion), `+4` class base (0, 1e7, 2e7, 3e7, 5e7, 4e7), `+8` object
pointer, `+0xc` next. List: `+0` count, `+4` sorted index array, `+8` head.

## Effect record (0x3b0 bytes, `0x42fdc0` / `0x429ec0`)

| off | name | meaning |
|---|---|---|
| +0x00 | map | owner map |
| +0x04 | index | running number in the list |
| +0x08 | level / filter | arg 15 (e.g. -1; the mine search compares it) |
| +0x0c | kind | effect kind (dispatch key) |
| +0x10 | source type | 0 = fixed position, 1 = player index, else map object id |
| +0x14 | source id | player index or object id |
| +0x18 | arg 4 | e.g. option shape / life (1) |
| +0x1c | arg 5 | e.g. owner / target id |
| +0x20, +0x24 | arg 6, 7 | speed, height/limit |
| +0x28, +0x2c | angle | a double (low, high) |
| +0x30 | arg 20 | |
| +0x38, +0x3c | arg 18, 19 | |
| +0x40 | chart / arg 14 | animation chart number |
| +0x44 | count | delay or count (arg 12) |
| +0x48, +0x4c | position | when the source is fixed |
| +0x50..+0x5c | box | left, top, right, bottom (arg 11) |
| +0x60 | tick | counter, zeroed on creation, +1 per tick |
| +0x64..+0x197 | attack record | copy of the 0x134-byte attack record (0x4d ints) |
| +0x198..+0x1d7 | handles | sixteen spawned-object ids, -1 |
| +0x298..+0x2d7 | work | sixteen ints, 0 (kind-specific) |
| +0x398 | arg 16 | |
| +0x39c | arg 21 | |
| +0x3a0 | arg 17 | |
| +0x3a4 | arg 22 | always 200 in the calls read |
| +0x3a8 | next | next record |

## Option-spawn record (stack record built by the kinds, passed to `0x429dd0`)

0x1f8-byte local; the fields the kinds fill: `+0` source type, `+4` source id, `+0xc/+0x10`
(copied `+0x18/+0x1c`), `+0x2c` frames, `+0x30/+0x34` box, `+0x3c/+0x40` scale, `+0x48/+0x4c`
position, `+0x60..` the attack record copy; `+0x124` vertical offset and `+0x14c` alpha
(read as option object fields), `+0x130` alpha for the fade effect.

## Player object (additions from 0x443cb0)

| off | name | meaning |
|---|---|---|
| +0x1a0, +0x1a4 | maxHP, HP | |
| +0x1a8, +0x1ac | maxMP, MP | |
| +0x1b8 | defence base | read for the hit record |
| +0x2e0, +0x2e4 | position | |
| +0x308 | frame | frame counter of the state |
| +0x314 | state | 4 = stagger, 5 = fall |
| +0x31c | facing | octant |
| +0x324 | stagger length | ticks |
| +0x4e8, +0x4ec, +0x4f0, +0x4f4, +0x4f8 | worn slots | the five items that lose durability when hit (20, 30, 20, ?, 30 percent) |
| +0x550 | belt | item list searched for item 98000000 |
| +0x1554 | defence-up timer | 900 ticks (set by action 0x30), makes `+0x1b8` x 1.2 |
| +0x15dc, +0x15e4, +0x15ec | Berserker, Moon, Energy Shield | spell states |
| +0x15f0 | stagger kind | 0 none, 1 blood (blow), 2 heavy |
| +0x161c | extra stagger | record `[0x4c]` |
| +0x1628, +0x1630 | Magic Shield, Counter Burst | spell states |
| +0x1578, +0x1580 | knock-back, angle | |
| +0x1588 | hit timer | set to 4 |
| +0x155c, +0x1560 | balloon id, ticks | text balloon of the level-up message (900) |
