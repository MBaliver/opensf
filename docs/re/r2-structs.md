# RE round 2: struct fields (0x450000..0x467830)

Offsets are byte offsets from the object pointer (`this`). "R" = read by,
"W" = written by (function addresses). Sizes are 4 bytes unless noted.
`guess` marks inferred meanings. Behaviour is in `r2-enemies-objects.md`.

## Base object (every character, item and effect; ctor 0x453960)

| off | name | meaning | R / W |
|---|---|---|---|
| +0x00 | vtable | virtual methods: `+0xc` = remove/disable, `+0x14` = hurt(attack record, attacker pos), `+0x18` = per-tick post step | all |
| +0x04 | id | object number (`14000000 + n` enemy, `16000000 + player` companion, `40000000 + n` item) | 0x453aa0 W |
| +0x08 | flags | bit 31 = targetable (SHOW/MEAN), `0xc0000000` tested by the window list | 0x459f60, 0x45d420, 0x45e080, 0x45ff50 W; 0x453fa0, 0x459500 R |
| +0x0c | kind | class number 0..5 (`FUN_00456210`) | 0x453aa0 W |
| +0x10 | facing | octant 0..7 (8 = non-directional chart) | 0x453d50, 0x453fa0, melee, walk, stagger |
| +0x14 | char | character sheet handle (0 = none) | 0x453aa0 W |
| +0x18, +0x1c | x, y | world position | everywhere |
| +0x20, +0x24, +0x28, +0x2c | box | left, top, right, bottom relative to the position | 0x453a40, 0x45e1e0, 0x45a030 |
| +0x30 | name | string handle | 0x454130 |
| +0x38 | ncells | cell count of the character | 0x453aa0 |
| +0x3c, +0x40, +0x44, +0x48 | tints | per-cell int and three short arrays (1 / 1000 / 1000 / 1000) | 0x453aa0 W |
| +0x58 | screen obj | `RKC_RPGSCRN_OBJECT` | 0x453aa0 W |
| +0x5c | map | owner map index | 0x453aa0 W |
| +0x60 | misc | cleared on revive | 0x45a140 |

## Walker (embedded at enemy `+0x2b0`, companion `+0x198`; setup 0x454210)

| off | name | meaning |
|---|---|---|
| +0x00 | mode | goal mode 0..6 (see notes) |
| +0x04 | range | gap at which a follow ends / a retreat ends |
| +0x08, +0x0c | start | the position when the walk began |
| +0x10, +0x14 | goal | current goal point |
| +0x18, +0x1c | own | own position (copy) |
| +0x20, +0x24 | cur | position being moved |
| +0x28..+0x34 | box | the mover's box |
| +0x38 (8) | speed | double, units per tick |
| +0x40 | ticks | limit for mode 3 |
| +0x44 | counter | ticks since start |
| +0x48 | slide | wall-follow axis 0..4 |
| +0x4c | back | the axis to return to |
| +0x50 | owner id | |
| +0x54 | target | object id or player index |
| +0x58..+0x64 | rect | goal rectangle (mode 3) |
| +0x68 | map | |
| +0x6c | flag | 0: stops when the goal would be passed |
| +0x70 | jitter % | chance per roll |
| +0x74 | jitter n | ticks between rolls |

## Enemy object (ctor 0x458de0, size >= 0x350)

| off | name | meaning | R / W |
|---|---|---|---|
| +0x98 | | set to -1 on revive | 0x45a140 W |
| +0xb8 | active | 1 = on a map that is drawn | 0x45b7c0 R |
| +0xc4, +0xc8, +0xcc, +0xd0 | roam rect | stat block words 2..5 (wander rect relative to the position it is added to) | 0x45c3c0 R |
| +0xd4 | hp | current HP | 0x459690, 0x45a140, 0x45c9f0 |
| +0xd8 | element | 0..5 (words 7) | 0x459690, 0x45a2f0 |
| +0xdc | rank | stat word 8 (attack record word 0x22 source) | 0x45a2f0 |
| +0xe4 | max hp | | 0x459690, 0x45c9f0, 0x45a140 |
| +0xe8 | defense | (target block word 2 for `0x412a40`) | 0x459690 |
| +0xec | evasion | physical evasion tested by the option tick and the companion | 0x45e1e0, 0x460420 |
| +0xf0 | | target block word | 0x459690 |
| +0xf4 | magic evasion | | 0x45e1e0 |
| +0xf8 + 4s | melee dmg | per slot s attack power words 24..26 | 0x45a2f0 |
| +0x104 + 4s | melee hit | per slot hit rate | 0x45a2f0 |
| +0x110 + 4s | melee range | per slot range (words 27..29) | 0x45a2f0, 0x45c9f0 |
| +0x11c + 4s | melee chart | per slot anim chart (anim = 4 + n) | 0x45a2f0 |
| +0x134 + 4s | spell id | | 0x45ac90 |
| +0x140 + 4s | spell level | | 0x45ac90 |
| +0x14c + 4s | spell power | | 0x45ac90 |
| +0x158 + 4s | spell hit bonus | | 0x45ac90 |
| +0x164 + 4s | spell chart | anim = 7 + n | 0x45ac90 |
| +0x180 | drop table | | 0x45a000 |
| +0x184 | missile id | effect id, -1 none | 0x45a2f0 |
| +0x188 | missile arg | | 0x45a2f0 |
| +0x18c | missile arg | | 0x45a2f0 |
| +0x190 | missile speed | | 0x45a2f0 |
| +0x194 | missile slot | melee slot that fires it | 0x45a2f0 |
| +0x198 | gold chance | % | 0x45a030 |
| +0x19c, +0x1a0 | gold min, max | | 0x45a030 |
| +0x1a4 | ai list | index into Control.aid | 0x45c9f0, 0x45c900 |
| +0x1a8 + 4s | melee stagger chance | | 0x45a2f0 (record word `0x29`) |
| +0x1b4 + 4s | melee stagger time | | 0x45a2f0 |
| +0x1c0 + 4s | melee hold | | 0x45a2f0 |
| +0x1cc | stagger chance resist | | 0x459690 R |
| +0x1d0 | stagger time resist | | 0x459690 R |
| +0x1d4 | push immune | 1 = always holds | 0x459690 R |
| +0x1dc | move speed | permille | 0x45c3c0, 0x45c600, 0x45c780 |
| +0x1e0 | | | |
| +0x1e4 | net counter | | 0x45ce90, 0x45a210 |
| +0x1e8 | frame | | all states |
| +0x1ec | accumulator | fractional frame counter | 0x45a2f0 |
| +0x1f0 | last frame | frame handled at the last tick | 0x45a2f0 |
| +0x1f4 | state | 1..3 melee, 4..6 spell, 7 idle, 8 walk, 10 stagger, 11 death | 0x459290 |
| +0x1f8 | request | requested state | 0x45c350 .. 0x45c900 |
| +0x1fc | ai action | current action number or -1 | 0x45c9f0 |
| +0x200 | chosen | chosen action | 0x45c9f0 |
| +0x204 | event | event to raise at the next think | 0x45c350 ..; 0x45a2f0, 0x45bb20 |
| +0x208 | timer | ticks since the action began | actions |
| +0x20c | ai entry | copy of the chosen `Control.aid` entry (priority, ticks, weight, speed, walk, pause, 3 params) | 0x45c9f0 W |
| +0x254 | restart | 1 = "just entered a state" | states |
| +0x258 | dead | 1 once dead | 0x45bec0 W, 0x45a140 W |
| +0x260 (8) | aim | angle to the target (double) | 0x45a2f0, 0x45ac90 |
| +0x268..+0x274 | wander rect | absolute rect for action 1 | 0x45c3c0 W |
| +0x278 | walk timer | pause + walk countdown | 0x45c3c0 |
| +0x27c | stagger time | ticks of the stagger | 0x459690 W, 0x45bb20 |
| +0x280, +0x284 | target | kind (0 player, 1 companion) and id | 0x45c600 |
| +0x288..+0x294 | damage tally | per player | 0x459690, 0x45bec0 |
| +0x298 | phase | `rand() % 120` | 0x458de0 |
| +0x29c | killed by spell | | 0x459690 |
| +0x2a0 | | | 0x459690 |
| +0x2a4 | killer id | | 0x459690, 0x45a030 |
| +0x2a8 | opacity | permille | 0x45bec0 |
| +0x2b0 | walker | embedded, see above | |
| +0x2c8, +0x2cc | goal | the walker's current goal (copy) | 0x45b7c0 |
| +0x2f8 | slide | slide axis copy | 0x45b7c0 |
| +0x328 | hold | stagger holds (no push) | 0x459690 W, 0x45bb20 |
| +0x330 (8) | push angle | double | 0x459690 W, 0x45bb20 |
| +0x338 | hit shake | set to 4 when 0 after a hit (`0x459f44`); counts down one a tick to 0 (`0x45927f`); the draw of each state offsets the body by (+10, -10) when the counter is odd and (-10, +10) when it is even or 0 (confirmed 2026-12-11), a four-tick flinch | 0x459f44, 0x459279 W; 0x45ab82, 0x45b4c1, 0x45b70d, 0x45ba62, 0x45bd55, 0x45c206 R |
| +0x33c | home | home point (2 words) | 0x45c900 |
| +0x344 | mark | 0 none, 1 ice, 2 stone | 0x459690, 0x45bb20 |
| +0x348 | push delay | | 0x459690, 0x45bb20 |
| +0x34c | untargetable | non-zero: option objects skip it | 0x45e1e0 R |

## Attack record (37 words, 0x25; built into option objects at `+0x174`, enemy at `+0xc4` for the companion copy)

Index = word number. Used by `0x412a40`, `0x459690`, `0x45e1e0`, `0x45a2f0`.

| word | meaning |
|---|---|
| 0 | attacker class (0 player, 1 companion, 2 enemy) |
| 1 | blow kind (3 = spell; 0 = plain) |
| 2 | attacker id (`% 10` = player index) |
| 3 | effect flag: 1 ice, 2 stone |
| 4 | attack power (fixed damage when word `0x25` = 1) |
| 7, 8 | per-element levels (attacker) used with table 24 |
| 0x20 | the attack's plain element for non-players (settled in r3a: `0x459690` compares it with `target_element ^ 1`; the `+ 1` of the older note was the `- 1` of a table row index) |
| 0x22, 0x23 | body effect id, parameter |
| 0x24 | hit rate |
| 0x25 | 1 = fixed damage |
| 0x27 | 1 = blood effects |
| 0x28 | hold flag |
| 0x29, 0x2a | stagger chance (-1 = table 25), bonus |
| 0x2b, 0x2c | stagger time (-1 = table 25), bonus |
| 0x2d + e | spell: hold per enemy element |
| 0x36 + e | spell: stagger chance per enemy element |
| 0x3f + e | spell: stagger time per enemy element |
| 0x48 | 1 = 20 % extra spark |
| 0x49 | player weapon on-hit effect id (or -1) |
| 0x4a, 0x4b | second body effect id, parameter |
| 0x4c | push delay |

## Option object (missile, spell object, jet, mine; ctor 0x45e120)

| off | name | meaning |
|---|---|---|
| +0x18, +0x1c | x, y | position |
| +0x20..+0x2c | box | judgement box (relative) |
| +0xc4 | finished | 1 = to be deleted |
| +0xc8 | age | ticks |
| +0xcc | move counter | |
| +0xd0, +0xd4 | stick kind, id | stick to a player (1) or map object |
| +0xd8 | homing | 1 = homing |
| +0xdc | turn rate | degrees per tick |
| +0xe0 | target flags | 1 players, 2 companion, 4 enemies, 8 people, 0x10 scenery |
| +0xe4, +0xe8 | owner filter | id, on |
| +0xec | life | ticks, -1 infinite |
| +0xf8 | | read for scenery status |
| +0x100 | wall flag | 1 = stop on walls |
| +0x108 (8) | heading | radians |
| +0x110 | wall test | 1 |
| +0x114 | die on wall | 1 |
| +0x118 | speed | units per tick |
| +0x11c, +0x120 | destination | |
| +0x128 | sprite id | < 0 static pattern |
| +0x140 | anim speed | permille |
| +0x144 | pattern | |
| +0x148..+0x158 | tint words | |
| +0x15c, +0x160 | window | active ages start, end (-1 none, open) |
| +0x164 | draw | 1 = draw |
| +0x168 | strike all | 1 = every body, 0 = nearest only |
| +0x16c | track | 1 = sticks to `+0xd0/+0xd4` |
| +0x170 | resolve | 1 = apply the hit and play the miss effect |
| +0x174..+0x208 | attack record | 37 words; word 1 at `+0x178` |
| +0x204 | hit rate | = record word 0x24 |
| +0x29c | homing alive | |
| +0x2a8, +0x2ac | hit sound | clip, bank |
| +0x2b0 | wall sound | |
| +0x2b8 | one-shot | 1 = finish on first touch |
| +0x2c0 | pierce | 1 = note touched ids |
| +0x2c8 | touched count | |
| +0x2cc.. | touched ids | up to 500 |

## Companion (ctor 0x45f410; `+0x214` = owner player)

| off | name | meaning |
|---|---|---|
| +0x84, +0x8a | counters | count down each tick |
| +0xc0 | | 1 |
| +0xc4.. | stat block | 37 words copy |
| +0xe0 | element | (attack element), also attack speed word in 0x45fff0 (`attack_speed`) |
| +0xe4 | | |
| +0xe8 | walk speed | `/ 5` = units per tick |
| +0xec | run speed | `/ 5` |
| +0xf4 | reach | 159 (blow reach) |
| +0xf8 | max hp | |
| +0xfc | hp | |
| +0x100 | stagger words | attack record stagger source |
| +0x104 | hit | hit rate |
| +0x108 | defense | |
| +0x10c | evasion | |
| +0x118, +0x11c | magic defense, magic evasion | |
| +0x120 | | cleared on companion switch |
| +0x128 | reach (fetch/combat) | 150 |
| +0x138 | hp max copy for respawn | |
| +0x148, +0x14c, +0x150 | leap stagger words | |
| +0x154 | AoE | row 17 value (leap and explosion box) |
| +0x158 | frame | |
| +0x15c | tick | |
| +0x160 | last frame | |
| +0x164 | state | 1..10 |
| +0x168 | busy | |
| +0x16c | stagger time | |
| +0x184 | order | 0 follow, 1 fetch, 2 combat, 3 leap, 5 dash, 6 explosion |
| +0x188 | next state | |
| +0x18c | target id | |
| +0x190, +0x194 | ground point | |
| +0x198 | walker | embedded |
| +0x210 | order cooldown | 45 after leap, dash, explosion |
| +0x214 | owner | player object |
| +0x218 | hold | |
| +0x220 (8) | push angle | |
| +0x228 | facing flip | |
| +0x22c | bark counter | |
| +0x230 | mark | 2 = stone |
| +0x234 | bar frame | |
| +0x238 | hit flag | set when it landed a blow |
| +0x23c | owner passive | remembered |
| +0x250 | push delay | |
| +0x254 | wait | 5 ticks before moving |
| +0x258 | regen rem | remainder |

## Player object fields met in this range

`+0x150` companion number; `+0x154` companion level; `+0x158` its exp;
`+0x15c` respawn countdown (900 / 600); `+0x15a0` passive flag; `+0x1590/+0x1594`
saved companion arrays; `+0x156c` saved companion HP; `+0x170` stat block;
`+0x198` attack speed stat; `+0x19c` move speed stat; `+0x1a0/+0x1a4` max/HP;
`+0x1a8/+0x1ac` max/MP; `+0x1b0` carry limit; `+0x1c0` physical evasion;
`+0x1d0` magic evasion; `+0x2c0` ; `+0x2c8` skill bonus; `+0x2cc` spell speed
stat; `+0x2d0` bit 0 = local player; `+0x2d8` slot in use; `+0x2e0/+0x2e4`
position; `+0x31c` facing; `+0x4e8/+0x4ec/+0x4f0` head/body/feet; `+0x4f4`
weapon; `+0x4f8` shield; `+0x4fc..` belt slots; `+0x50c/+0x510` weapon set II;
`+0x1498` skill levels; `+0x1548` pickup request; `+0x1550` total kills (not the level; the Increased-Power gate `0x451a00`);
`+0x155c/+0x1560` level-up message window id and counter (900 down; `0x451a40`); `+0x15dc/+0x15e4/+0x15ec` HUD flags.

## Item objects (0x462d30)

Kind 0 record 0x34c bytes: `+0xb8` id, `+0xbc` durability, `+0xc4`, `+0xe8`,
`+0xec`, `+0xfc..+0x110`, 39 triples at `+0x114`, 8 triples at `+0x2e8`,
`+0x348`. Kind 4 (coin stack, 0x90 bytes): count at `+0x40` (max 10000).
All kinds: `+0xc` kind, `+0x14` number, `+0x18` stackable flag, `+0x8c` next.
