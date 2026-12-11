# RE round 4: struct fields (effects, portals, map slot, items)

Offsets are byte offsets from `this`. `guess` marks inferred meanings (2026-12-11: those in the portal and map-slot tables are now settled). Behaviour is in
`r4-effects-tick.md`. Corrections to earlier rounds are marked **fix**.

## Effect record (0x3b0 bytes) - additions and fixes to `r3b-structs.md`

| off | name | meaning |
|---|---|---|
| +0x18, +0x1c | target flags, target id | copied into the option creation struct `+0x10`, `+0x14` (flags: 1 players, 2 kind 5, 4 enemies, 8 kind 1, 0x10 kind 0) (**fix**: r3b called them "option shape / owner") |
| +0x20, +0x24 | speed, height | table 35 at the cast level; 200 (player) or 250 (enemy missiles) / 0 |
| +0x30 | flag | enemy kinds 0, 4, 5, 7: 1 = take the facing from the heading |
| +0x38, +0x3c | free | args 18, 19 |
| +0x44 | wait | ticks to the blow; for the chill effects the stagger time |
| +0x48, +0x4c | own spot | Plasma, Earth Spears, Lightning Storm, Elemental Strike start from here; Ice Blast overwrites it at tick 3 |
| +0x60 | tick | 0 at creation, +1 per call that returns 1 |
| +0x198..+0x1d7 | handles | Elemental Strike keeps the orbs' object ids (`+0x198 + 4i`, init -1) |
| +0x298..+0x2d7 | work | Plasma / Earth Spears / Hell: `+0x298` sticky "stopped"; Lightning Storm `+0x298 + 4j` per lane; Elemental Strike stage `+0x298 + 4i`, last orb x,y `+0x2c4 + 8i` (x) and `+0x2c8 + 8i` (y), counter `+0x318 + 4i`; `+0x2b8` = the ring/strike index k |
| +0x39c | start distance | 200 in all calls read (`0x42a300` adds it to the owner spot) |
| +0x3a0 | cast level | column + 1 for tables 204..207 |
| +0x3a4 | pierce | table 21 at the cast level (**fix**: r3b: "always 200") |

## Screen object base (all classes) - one field

| off | name | meaning |
|---|---|---|
| +0xc0 | light | -1 none; else part `light + 1` of `Dark.njp` is added around the object each frame (read by the darkness pass of `0x41e4f0`, written by `0x42a300`, `0x42ae40`, `0x42b1c0`, `0x42b540`, `0x42d6e0`, `0x42db10`, `0x42e240`, `0x42eeb0`, the dispatcher's inline kinds, and set from the Mct `light` field for scenery) |

## Portal record (0x6c bytes, four of them at Game `+0xa974`, one per player) - confirmed

| off | name | meaning |
|---|---|---|
| +0x00 | owner | player index (-1 = a dead/other portal, tint 600) |
| +0x04 | active | 1 once opened; 0 when the owner walks into the town end |
| +0x08 | source map | scenario number of the field map |
| +0x0c, +0x10 | source spot | x, y |
| +0x14 | destination map | the parent (town) |
| +0x18, +0x1c | destination spot | the town's spawn entry `400 + owner` (+8, +0xc of the entry) |
| +0x20 | age | +1 per `0x4201b0` call |
| +0x24, +0x28, +0x2c, +0x30 | ring alpha | four dwords, 300 each, -50 a tick after the ring's delay (min 0) |
| +0x30 | fourth ring alpha, doubling as the "rings gone" test | confirmed at `0x4201b0` and `0x420970`: it is the same dword as the fourth ring's alpha (the ring loop runs over `+0x24..+0x30`). While it is non-zero the portal's flares are not drawn (`0x4201b0` skips them) and `0x420970` does not test the player at all; it reaches 0 on tick 27 (delay 21, then 300 / 50 = 6 ticks) |
| +0x34..+0x40 | ring grow | 0, +200 a tick up to 1000 (read as shorts too) |
| +0x44..+0x50 | ring delay | 0, 7, 14, 21 |
| +0x54, +0x58 | flare countdown | source end / destination end, `rand() % 90 + 1`, then `rand() % 60 + 30` |
| +0x5c, +0x60 | flare frame | source end / destination end |
| +0x64 | arrived-here lock | 1 while the player stands on the source end after warping |
| +0x68 | free | 0 |

(`0x420970` keeps two flags: `+0x64` = the player stands in the source end's box, `+0x68` = the player stands in the destination end's box; each is set while inside and cleared when outside, and a warp only starts on the first tick inside, confirmed at `0x420970`.)

## Map slot (0x74 bytes) - additions

| off | name | meaning |
|---|---|---|
| +0x08 | id count | `n0 + n1 + n2` of the three id lists of `Scenario.Mct` |
| +0x0c, +0x10 | id arrays | allocated by `0x427b50` (n dwords each, zeroed, then partly filled) |
| +0x1c | bgm number | `0x427b40` (the same two-instruction getter, `mov eax,[ecx+0x1c]`, is shared with the item's identified flag: the decompile has one function for both, see the Item table) |
| +0x20, +0x24, +0x28 | strings | map path (0x104), aid path (0x104), area name (0x100) read by `0x427b50` |
| +0x60, +0x64 | parent id, revive entry | the Mct ints (`0x466430` returns +0x60) |

## Save list node (0x16c bytes, `0x4239b0`)

`+0x04` thumbnail DIB (`Save\%04d.Bmp`, null when it did not load), `+0x08..+0x167` the 0x160-byte
character header (as the first record of a `.Ssv`), `+0x168` next node. The path is returned
by `0x427b20(node)` (the first dword).

## Item (class kinds 0, 1, 2) - additions

| off | kind 0 | kind 1 | kind 2 | meaning |
|---|---|---|---|---|
| attribute triples | +0x114 | +0xec | +0x94 | 39 x {min, max, chance %} (12 bytes) |
| element triples | +0x2e8 | +0x2c0 | +0x268 | 8 x {min, max, chance %} |
| +0x1c | all | | | **identified flag** (0 = not identified): `0x427b40` returns it, the script op CHECKUNOPINIONITEM (55) tests the nine worn items and the `0x467110` list scan for `== 0`; created items start at 0 (confirmed at the script dispatcher's case 55 and `0x467110`) |
| +0xb8, +0xbc | kinds 0, 1 | | | durability max, current |
| +0x320 / +0x348 | kind 1 / 0 | | | -1 on a new item |
| +0x28 | | | | number whose only reader is `0x466110`: below 60 picks the lighter pick-up / blow sound clip, 60 and above the heavier one (confirmed; the field's table meaning is not needed for that) |
