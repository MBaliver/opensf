# RE round 1: ShadowFlare.exe 0x430000..0x44ffff

Scope: 173 functions. The range is not only "the player". In address order it
holds: the scenario script runner and its command executor (0x430050..0x434920),
the player manager and the player object's lifecycle (0x434a60..0x434e30), the
player's state handlers (0x434ef0..0x440530), player helpers and click handlers
(0x440b20..0x449ef0), the inventory and window click code (0x44a240..0x44b400),
the save loader and writer (0x44b500..0x44e830) and the equipment helpers
(0x44e960..0x44fe30).

Conventions. "stat s" means the saved header value `stats[s]` (docs/formats.md,
"The character sheet"); in memory it sits at player `+0x28 + 4s`. The effective
block (base stats plus worn items) is at `+0x170 + 4e` where `e = s + 6`.
`T(n)` is `Table.Tbd` table n. Item category numbers: 0 weapon, 1 armor,
2 accessory, 3 consumable, 4 misc (4/0 gold, 4/1 landmine). Ticks are 33 ms.
Nothing here is copied from the decompiler. Entries that were guesses were settled in the 2026-12-11 round; what could not be read says so.

Functions already described in `docs/formats.md` (the seeded "documented"
rows) are listed with their name and a pointer; only what the earlier text
lacks is repeated here.

---------------------------------------------------------------------------

## 1. The script runner (0x430050..0x430ab0, 0x430b30, 0x430c10)

One runner object per loaded scenario (the player's `+0x458` points to the
scenario, whose first dword is the network role: 0 single, 1 host, 2 client).
Fields: `+0` scenario, `+4` the `RKC_RPG_SCRIPT`, `+8` / `+0xc` count and table
of enemy-alive entries (ELIV), `+0x10` / `+0x14` TEMP table, `+0x18` / `+0x1c`
NET table, `+0x20` talk speaker character, `+0x24` talk window (0 NPC box, 1
companion box), `+0x28` talk y offset, `+0x2c`/`+0x30` the TALK result operand
(type, value), `+0x34` the array of shop stock lists, `+0x38` 20 operand
pairs of `SETMSGDEFINE`.

**0x4300e0 init.** Copies the script's TEMP and NET flags (12-byte entries:
id, value, spare). Then, for every character of the scenario whose kind (0x427b20)
is 0..3, appends three NET entries: `c + 100000000` (SHOW, initial value from
the character record `+0x4c`), `c + 200000000` (EXST, `+0x54`) and
`c + 300000000` (MEAN, `+0x50`), grouped by kind of flag so the table stays
sorted for binary search. Characters of kind 2 (enemies) fill the ELIV table
with value 1. The tables are binary-searched (0x430770 / 0x4307d0 / 0x430830),
so the script's own ids must be ascending.

**0x4308c0 / 0x430940 / 0x4309a0 / 0x4309f0 / 0x430a40.** Find a status block
of the wanted type for the character and run its sentence: `[CHECK]` (type 0;
a network client sends the request to the host instead), `[TALKEND]` (type 1;
stores the talk result into the TALK result operand first), `[ENEMYDEAD]` (4),
`[ROUTIN n]` (6), `[RECVNETFLAG]` (2; network mode 2 only: stores the flag then
runs). 0x430ab0 runs a sentence: its commands in order, stopping at the first
that returns 0 (only `IF` propagates its body's result).
0x4304b0 runs every `[ENTRYSCENARIO]` (7) block, 0x430540 every
`[ENDCARDGAME]` (8) block, 0x4305d0 every tick: all `[EXECFUNCTION]` (5) blocks,
then, for the runner whose scenario the local player is in, each `[ONJUDGE c]`
(3) block whose character's box overlaps the local player's box (0x414350).

**0x430b30.** The nearest active player of this scenario (+0x2d8 == 1 and
+0x458 equal), optionally only with HP > 0, whose distance to a point lies in
[min, max] (-1 = unbounded). Used by `GETNEARPLAYERPOS`.

**0x430c10 (INITTRADE b of shop a).** Clears the list, then for each column of
row `b` of T(32): a value other than -1 picks a row of T(33) with columns
(0 category, 1 range lo, 2 range hi, 3 fixed id or -1, 4 count or -1, 5..6
the cell (x, y) where the free-spot search in the 9 x 10 shop grid starts, a negative value meaning 0; 7..9 rolled-attribute parameters). Count -1 means `rand() % 30`.
For each copy: if a fixed id is given, that item; if category is -1, three
categories are tried and one is chosen by a weighted draw over the item
counts found by 0x465500; otherwise one id is drawn from the pool 0x465500
finds for the category and range. The item is created through 0x462d30 and
fitted into the 9 x 10 list by 0x466f80 (placed at the first spot it fits; an
item that does not fit is destroyed). Shop stock layout is in docs/formats.md
"Shop stock and drop tables".

---------------------------------------------------------------------------

## 2. Operand read and write (0x4346b0, 0x434920)

Operand = (type, value). Types 0/1/2: the value itself. 3 ELIVn: the alive
entry of enemy `n + 14000000` (0 when not found). 4 TEMP: the TEMP entry (0 when
missing). 5 NET: the NET entry. 6 / 7: x / y of character `value` (0 when it
does not exist). 8: the network role. 9 CCHECKc: 1 when the local player is in
this scenario, the left button of its `+0x3f8` mouse object is held (`+8 == 1`; an
earlier reading took it for "the item window is up", but `+8` is the held button, see r3a-structs), the
character is among the objects the screen has under the cursor
(topmost first) and the character is within the player's reach (`+0x3f4`);
else 0 (a hold-to-use lever: formats.md "Hold-to-use levers"). Every other case that finds nothing
(ELIV, TEMP, NET of a missing id, CPOSX/Y of a character that does not exist, an unknown type)
returns **-1**, not 0 (`0x4348d2`: `or eax, -1`; an earlier reading said 0). 10: WARP array; 11: SAVE array; 12: QUEST array (three persistent
arrays); 13: EXSTRG at player `+0x55c + 4n` (-1 without a player).
Writes: types 3, 4, 5, 10, 11, 13 (QUEST has no store: `SETQUESTFLAG` writes it).
A NET write in network mode 1 is also broadcast (0x41be40). A missing entry
makes the write a no-op (the executor does not fail).

---------------------------------------------------------------------------

## 3. The command executor 0x430f80

`switch(opcode)`; every case returns 1 except where noted ("falls out" = also
returns 1 without effect). Operand `n` is `OPn`, "eval" = 0x4346b0. The
numbering matches docs/formats.md. What the earlier text did not have:

| Op | What the engine does |
|---|---|
| 0 IF | `a op b`: 0 equal, 1 not equal, 2 `a > b`, 3 `a < b`. When true the body sentence (OP3 value) runs and ITS result is returned; when false returns 1. |
| 2 TALK | Does nothing unless the local player is in this scenario. Reads message OP0 (from the script's message block), speaker OP4 (-1 = the character that triggered), window OP2, y offset OP5 (-1 = the speaker's height +0xe8). Stores speaker +0x20, window +0x24, result operand +0x2c, y offset +0x28 and the 20 `SETMSGDEFINE` operands (a MSG-typed operand becomes the text pointer). The cancel value OP3 goes to the menu (0x458880). Closes all other windows (0x4170f0), converts the speaker's world position to screen (0x417b10), formats the text with sprintf into a buffer sized `len + 0x27ff` and opens the box (0x4530c0). Window 0 uses buffer 0x480540, position (0x480548, 0x48054c); window 1 uses 0x480568, (0x480570, 0x480574). |
| 3 TALKPARTNERSTATUS | Companion status text, window 1 at the speaker's screen y - 0x41 (65): name (row of T(60)), then lines `Level %5d`, `HP %5d`, `Attribute %5s` (8 names: Fire, Water, Earth, Thunder, three more, Metal), `Attack %5d  Defense %5d`, `Hit Rate %5d  Evasion Rate %5d`, `M Defense %5d  M Evasion Rate %5d`, `Attack Speed %5d  Walking Speed %5d`, then `Experience %5d`; at the companion's level cap `Experience Limit`, at level 35 `Experience Max`. Cap = player level / 3 + 2, at most 35. |
| 4 IDENTIFY | Sets the identified flag on the weapon, helmet, body, shield, boots, the four accessories, and every item of the backpack (+0x514) and the warehouse (+0x51c). Not the alternate set, belt, storage tabs, special lists. |
| 5 TRADE a | Opens the trade window on shop list `+0x34 + 4a` (0x450690); sets trade window flag 0x48ce44 and item window flag 0x48ce3c; player `+0x588` = 1, `+0x58c` = 0. |
| 6 INITTRADE a b | 0x430c10 on shop a with row b. |
| 7 HEALLIFE | Player HP = max. Then the companion (character `16000000 + the acting player's number`): only if its HP is above 0 it is set to its maximum. A knocked-out companion (HP 0) is NOT revived. |
| 8 HEALMENTAL | MP = max. |
| 9 REPAIR a | a 0 weapon and alternate weapon, 1 helmet, 2 body, 3 shield and alternate shield, 4 boots, -1 the whole backpack; other values only recompute (0x452910, 0x450080). |
| 10 CREATEITEM | Gold (4/0): amount = `lo + rand() % (hi - lo + 1)`. Piles = `(amount + 9999) / 10000`, each at most 10000, created one after another; the position of pile k is the point plus a vector of length 200 at angle `k * pi/10` (0x4751f8 = 0.31416). Any other item is created once at the exact point. Each drop enters the world through 0x452420. |
| 11..15 | `dst = dst op src`; DIV and REM do nothing when `src == 0`. |
| 16 PLAYSOUND | clip OP0, flag OP1 (non-zero = global), position OP2/OP3 (-1 = the player's own); `0x417260(0, clip, &pos, ownerId, flag)`. |
| 17 CHANGESCENARIO | player `+0x440` = scenario, `+0x444` = spawn, `+0x43c` = 1 (warp pending), `+0x454` = -1. |
| 18..21 C_* | forwarded as (opcode, evaluated operands 1..n-1) to the virtual method at vtable `+0x10` of the character's object for kinds 0, 1, 2, 3 and 5; other kinds ignored. |
| 24 CREATEITEMTABLE | `0x417550(world, owner, OP0, OP1, OP2, 0, 0)`: drops the items of a drop table at a point (docs: "Shop stock and drop tables"). |
| 25 RESSURECT | Only for a kind-2 character: 0x45a140(enemy, position(OP1,OP2), direction OP3). |
| 26 MESSAGEBOXVALUE c x y n r g b | Only for the local player's scenario. Position: the screen position of player `c` when `c < 4` (needs an active player), else of the scenario character. The text is the number printed with a plain `%d`, drawn in font 15 centred on its width (`6 * digits >> 1` left of x), a black copy at (+1, y - 11) first and then at (x, y - 12) in colour (r, g, b), opacity 1000 (corrected: it is centred, not left aligned). |
| 27 MESSAGEBOX c x y msg r g b o | Same position rule. The message text is used as stored (no format substitution), width = 6 px per single-byte character or 12 per double-byte one, line height 12, widest line decides. A black box with 3 px padding is drawn at opacity `o * 500 / 1000` with its bottom at the anchor and top `12 * lines` higher, left edge at `x - width/2`; the text is drawn twice: black at (+1, +1), then in (r, g, b), both with opacity `o`. |
| 28 ROUTIN n | 0x4309f0. 29 ROUTINNET n sends a network packet (type 6). |
| 30 CREATEOPTIONANGLE | Builds an attack record (0x417e70) with its type word 2, life field 9999, then 0x42fdc0 spawns the `OPTION` object OP2 at (OP0, OP1) with direction `OP3 * 0x4751b0` radians (degrees to radians), speed OP7 (read as `radius` of 0x4140a0), OP4 as a count (negative becomes 8), attack fields from OP5, OP6, OP9..OP13. Operand 2 = 0 means "random trap shot": hit effect `0x520f + rand() % 3` (21007..21009). The operand to field mapping is fully decoded in formats.md ("Scenario effects and traps"): OP5 power, OP9 fixed-damage flag, OP10..12 stagger, OP13 spark, OP8 facing (negative becomes 8). |
| 31 / 32 CHECKENEMYLIVE / DEAD | first id in `[OP0, OP1]` whose ELIV entry is 1 / 0, else -1. |
| 33 GETNEARPLAYERPOS | via 0x430b30 with "must be alive" = 1; stores the player index, x and y, or -1 for the index alone. |
| 34 CALCMYPLAYERDIST | distance from the local player (0x4143c0, 0 inside the rect) or -1 for a missing character. |
| 35 CALCANGLE | angle from (OP0, OP1) via 0x414080, truncated to int. |
| 36 CREATEEFFECT | 0x42fdc0 with the visual-only parameter set (effect OP0, position OP1/OP2, height OP3, direction OP5/OP6...). |
| 37 WARPGATE n | Only when the trade, card-game and warp-gate flags (0x48ce44, 0x48ce6c, 0x48ce50) are all 0: closes every window, sets 0x48ce50 and the gate id `0x48d72c = -1 - n`. 38 DELETEWARPGATE n: closes it only if the id matches and this scenario is the local player's. |
| 39 GETRANDAM lo hi dst | `lo + rand() % (hi - lo + 1)` with the C runtime `rand`. |
| 40 CREATEEFFECTCHAR | effect OP0 on character OP1: for a player (0..3) attached with kind 1 at the player's box, otherwise kind 4 at the character's box. |
| 41 STORAGE a | Only when trade and card game are closed. Operand 0 toggles the warehouse window (0x48ce48), any other the storage tabs (0x48ce4c); opening closes the status, magic, gate, map and other windows. |
| 42 / 43 | HP (`+0x1a4`) and max (`+0x1a0`); MP (`+0x1ac`) and max (`+0x1a8`). |
| 44 GETPARTNERKIND | stat 74 (`+0x150`). 45 CHANGEPARTNER k | 0x450500. |
| 46 / 47 SETCHARTRANS / GETCHARTRANS | only for kind-0 characters: field `+0xf4` of the character object. |
| 48 DRAWQUESTNAME q | `0x48d6fc = q`, `0x48d700 = 600`. |
| 49 SETCOMPASSES msg | Only when the message exists and the scenario is the local one: clears the compass clock `0x48d5f4`. |
| 50 | `0x48d6f8` (the spawn id). |
| 52 GETREPAIRPRICE slot | slot 0 weapon + alternate weapon, 1 helmet, 2 body, 3 shield + alternate shield, 4 boots, other: the backpack total (0x467180). |
| 53 / 54 | backpack gold (0x466d70) / spend from the backpack (0x466da0). |
| 55 CHECKUNOPINIONITEM | 1 when any of the nine worn items (not the alternates), a backpack item or a warehouse item is unidentified. |
| 56 ABSOLUTEOBJECTFLAG | local scenario only: object `+0xfc = 1`, `+0x100` show, `+0x104` mean, `+0x108` exist. |
| 58 CHECKITEMEXIST cat id | 1 when the item is in any of the four special lists, the backpack, or one of the nine worn slots. Not the belt, warehouse or storage tabs. |
| 59 DELETEITEM cat id | Deletes the first match, searching the four special lists, the backpack, then the worn slots in the order weapon, body, shield, helmet, boots, accessories 1..4; then recomputes (0x452910, 0x450080). |
| 60 SETUNLOCKSW a | `+0x159c = a`; the player tick clears it every tick. |
| 62 SETQUESTFLAG q v net | v not 2: `quest[q] = v`, sound 0x41. v = 2: if `done[q]` (array 0x48cebc) is 0, set it (and announce when `net` is set in network mode 1); if `quest[q] == 1` set it to 2 with sound 0x42. |
| 63 GETPARTNERLIFE | HP and max of companion `16000000 + n` or (-1, -1) when its HP is below 1. |
| 64 STARTVISUAL id | `0x48d77c = id`, `0x48d778 = 300`, `0x48d780 = 0`. |
| 65 SETTINGRAIN | local only: `0x48d79c = 1`, colour set by 0x41fff0, drops by 0x427a70. |
| 67 MEMORIZEMAGIC s | `+0x1440 + 4s = 3` (state 3 = learned). 69 CHECKMEMORIZEDMAGIC s dst: `state == 3`. |
| 68 "GETEXPERIENCE" p | Misnamed: it GIVES experience. Only below level 100: `needed = T(13)[level - 1][0]`, `exp += needed * p / 100`; once `exp >= needed` it levels up once (0x412fb0), sets exp to 0 (the excess is lost), refills HP and MP, recomputes. |
| 70 ENABLECLASSCHANGE k | `+0x30` (class offered) = 6, 5, 9 for k = 1, 2, 3; other k nothing. 71 GETCLASS: reads `+0x30` back: 0x10 gives 0, 6 gives 1, 5 gives 2, 9 gives 3. |
| 72 CHANGECOLOR | closes windows, sets the dye window flag 0x48ce60 and the stored parts (0x48d7d4.. from the weapon, shield, helmet colours). |
| 73 STARTCARDGAME | toggles 0x48ce6c (only with trade closed); on opening clears the other window flags and initialises the card state (0x403560). 74: `0x48d884`. |
| 75 SETITEMDIRECT cat id | Creates the item; if its special list (`0x466480`) does not already hold one of the kind, puts it at its fixed cell (`0x466490`). |

---------------------------------------------------------------------------

## 4. The player manager (0x434a60..0x434e30)

`DAT_0048ce0c`: `+0` slot count (4), `+4` array of pointers to 0x1648-byte
player objects, `+8` index of the local player (-1 none).
0x434b00 allocates the objects (constructor 0x4408e0), setting `+4` and `+0xc`
to the slot number and `+0x374` to 0. 0x434d30 / 0x434e30 call the per-player
tick (0x443490) and 0x445710 for: the local player (network role 0), every
active player (role 1), or the players that belong to the local machine
(role 2: those whose owner equals the local one; there it also clears
`+0x460`, `+0x4a4` and decrements `+0x1554` once more).

---------------------------------------------------------------------------

## 5. The player tick (0x443490) and its dispatcher (0x443a80)

Order inside one tick (in single player):

1. HP (`+0x1a4`) below 1: force state 5 (fall), `+0x2dc = 1`, `+0x324 = 0`.
2. While the player is the local one (`+0x2d0` bit 0) and no scene change is
   running (`0x48d778 == -1`): when MP is 0 the two shield flash timers
   (`+0x1628`, `+0x1630`) clear; an expired text-input line `+0x1280` is closed
   when `+0x1284 < 0`; when no text box has the keyboard and a click is
   pending (`+0x410 == 1`, set by the window message code, then cleared) the
   click chain runs: `0x453220`, the click-to-act 0x441c00 and the amount box
   answer 0x4429b0, and the text box is refreshed (0x457fa0).
3. Network moves `+0x460` / `+0x4a4` / `+0x484` (position packets): a position
   received for this player's owner is snapped to only when it is not within
   a 1500 x 1500 box of one of the last 180 positions (0x44e9e0); `+0x4a4`
   restores facing when the player is idle (`+0x2dc == 0`); `+0x484` starts a
   walk toward `+0x498/+0x49c` through the path walker.
4. A pending click target `+0x1548` (an NPC id) walks 0x4526a0 when no window
   is up.
5. Aura drawing 0x444ca0 (layers), then, when `+0x2dc == 1`, the state is
   dispatched by 0x443a80 on `+0x314` (or `+0x318` when it is 0, resetting the
   state to 0). Idle with no request returns state 1's handler.
6. If bit 0 of `+0x2d0` is set (the local player): equipment regeneration
   0x44f2f0, the four overlay drawers 0x444a20, 0x444b00, 0x4448b0, 0x444960,
   0x444be0 and the position trail 0x44e960.
7. Every tick: `0x440ca0` (sync the screen object), `0x4506b0`, `0x451a40`,
   `0x451eb0` when HP > 0 (regeneration helpers, outside this range).
8. `+0x1554` (Increased-Power ticks) counts down; every 15th tick sound 0x4c
   plays. `+0x1588` (blink timer) counts down. The three flags `+0x15dc`, `+0x15e4`,
   `+0x15ec` are cleared the first tick MP is 0; the stats are recomputed
   once (0x450080, 0x452910).
9. A last flag (`0x48d7e8 = 2`) when the item window is idle.

0x443a80 states: 1 idle, 2 walk, 3 run, 4 stagger, 5 fall, 7 bare-handed blow,
8/9/10 weapon blow (shared handler with kind 0/1/2), 0xb/0xc, 0xe/0xf,
0x11/0x12 the Warrior's three blows, 0xd Warrior subtype-1 blow, 0x13 bow,
0x14 bowgun, 0x15 Hunter special, 0x16..0x2b casts (see section 6). States 6,
0x10 and anything above 0x2b return -1 (no handler).

**Walking and running (0x4351f0, 0x435530).** `0x450d40` returns the walk
step row `r` (0..9, from the walking speed stat and the overload test; 9 when
Increased-Power is on). Frame = `int(tick * W[r])` with
W = 0.6667, 0.75, 0.8, 0.8333, 0.8571, 1.0, 1.1667, 1.2, 1.25, 1.3333 (the
exact doubles are in the code: x/3, 3/4, 4/5, 5/6, 6/7, 1, 7/6, 6/5, 5/4,
4/3). The step per tick is `+0x300` (walk) or `+0x304` (run) as a double;
the walking step is `int(W[r] * 20)` (constant 0x475200 = the double 20.0; the same product is made at 0x450080 and the run step `+0x304` is twice the walk step); under Increased-Power the row is forced to 9 and the tick step becomes `int(W[9] * 20)` = 26 (0x4352ef).
Every 12th tick (walk) or 8th tick (run) it calls 0x4456d0 with sound 0 (the
footstep slot). The path walker `+0x378` (0x454930) advances the position;
on arrival it picks the facing: arrival kind `+0x3c0` 1,2,3,4 give facing
3, 7, 5, 1, else the facing toward `+0x390/+0x394`, then, if the walker had a
click target (`+0x378 == 1`), the click is replayed through 0x449240. Charts:
idle 0 / walk 1 / run 2 normally; with weapon subtype 1 or 3 (two-handed
types) idle 0x18/0x19, walk 0x1a, run 0x1b/0x1c; bow idle 9.
The body is drawn 10 units to either side alternating by `+0x1588` parity
only while shaking (see the stagger).

**States 8/9/10 (0x435e60).** `kind` 0, 1, 2: charts (5,6), (15,16), (19,20).
First tick: `+0x310 = -1`, `+0x30c = 0`, `+0x1618++`, 0x452bc0 (net announce).
Frame = `tick * (0.6 + 0.1 * step)`; the blow lands on the first frame whose
cell status has bit 0x40: grunt 0x60 (male) / 99 (female), then the target is
`+0x1264` when it is still in reach (0x441720) or the nearest enemy in reach
(0x4415b0, kind 2, facing within an octant on each side); a hit builds the
attack record from `+0x1b4/+0x1b8` and `0x450d90` elemental sums and calls the
target's virtual take-hit (vtable `+0x14`). With weapon durability above 0
there is a 30 % chance (`rand() % 100 < 30`) to wear the weapon down one
point (0x467550). Tick 6 plays the weapon's sound 4 (0x466110).

**Bare-handed (0x439140, state 7).** The same but fixed charts 5 then 6, one
target, effect `21000 + rand() % 4` as the hit effect (a bow weapon type 8 or 9
uses `0x520c + rand() % 3`).

**Stagger (0x435870) and fall (0x435b60).** See docs/formats.md "The player's
stagger". Extra detail read here: the push per tick is `(T - t) * 120 / T`
with `T = +0x324`; `+0x161c` is the push delay, `+0x1578` the "resists
pushing" flag; the petrified mark (`+0x15f0 == 2`) holds frame 0 and draws
with trans `0x4000`. On the fall's first tick: the local player's open windows close (0x451d60,
0x452910, 0x450080), a net message is sent, the voice `0xe - sex` plays,
half of the backpack gold is taken (`0x466d70 / 2` written back with
0x466da0) and effect `0x5212` is spawned on the body. The chart is chart 4
with facing 8 (`+0x31c = 8`: every facing shares the same frame count), one
frame a tick, then it holds the last frame. A counter (`+0x320`) runs; past
119 with the left button held (`+0x2d0` bit 0) the revive request is made:
`+0x440` and `+0x444` take the parent scenario and its revive entry from the
scenario record, `+0x43c = 1`, and the timers `+0x1554`, `+0x15dc`,
`+0x15e4`, `+0x15ec`, `+0x1588` clear.

---------------------------------------------------------------------------

## 6. Cast states 0x16..0x2b

State `0x16 + n` is the cast of spell `n` (n = row of the spell tables).
Each handler starts from `0x451e60(player, n)` (spell level at cast time),
fills the ten-entry pace table `CAST[k] = T(20)[n][0] / 1000 * {0.6, 0.7, 0.8,
1.0, 1.15, 1.3, 1.45, 1.6, 1.75, 1.9}` (the doubles are exactly 0.6 + ... in
the code as `3/5 .. 19/10`; see docs "Cast and swing pace"), applies the
overload test `0x450cd0` (step 0) and starts the chart. When the blow frame
(cell status 0x40) is reached it builds an attack record (0x417e70) filled
from `0x417410(n, level, column)` for columns 5, 4, 3, 1, 0, 0x1c, 0x1d,
0x1e (see the spell table list) and `0x4174b0` for stagger, then spawns the
spell object `10000 + n` (`0x2710 + n`) through 0x42fdc0 with the hit
effect id in the attack record (20000..20005 for the fire and plasma family,
21013 for the ice and scythe family, 21019 Medusa, 21024 Sonic Blade,
`21000 + rand() % 4` for Earth Spears, Mud Javelin and Elemental Strike; the
column below).

| Fn | State | n | Spell | Object | Hit effect id / notes |
|---|---|---|---|---|---|
| 0x43a260 | 0x16 | 0 | Transport | - | calls 0x44f6f0 (use count) and 0x420020 (portal) |
| 0x439730 | 0x17 | 1 | Fire Ball | 10001 | 20000 |
| 0x43ae10 | 0x18 | 2 | Ice Bolt | 10002 | 21013 |
| 0x43a840 | 0x19 | 3 | Plasma | 10003 | 20005 |
| 0x439d10 | 0x1a | 4 | Hell Fire | 10004 | 20001 |
| 0x43b3f0 | 0x1b | 5 | Ice Blast | 10005 | 21013 |
| 0x43ca60 | 0x1c | 6 | Heal | - | heals at the blow frame; voice 0x11 (0x4456d0 arg 0x11) |
| 0x43d290 | 0x1d | 7 | Moon | - | toggle; table 200 (companion) |
| 0x43ceb0 | 0x1e | 8 | Berserker | - | toggle; table 201 (`0xc9`) |
| 0x43d670 | 0x1f | 9 | Energy Shield | - | toggle |
| 0x43e000 | 0x20 | 10 | Earth Spears | 10010 | `21000 + rand() % 4` |
| 0x43beb0 | 0x21 | 11 | Flame Strike | 10011 | 20000 |
| 0x43c490 | 0x22 | 12 | Dread Deathscythe | 10012 | 21013 |
| 0x43b950 | 0x23 | 13 | Lightning Storm | 10013 | 20005 |
| 0x43da20 | 0x24 | 14 | Medusa | 10014 | 21019 |
| 0x43e5e0 | 0x25 | 15 | Sonic Blade | 10015 | weapon swing: grunt 0x9a (154), 21024 |
| 0x43ecf0 | 0x26 | 16 | Mud Javelin | 10016 | `21000 + rand() % 4` |
| 0x43f8d0 | 0x27 | 17 | Identify | - | chart 0xb then identify |
| 0x440180 | 0x28 | 18 | Magic Shield | - | toggle; also 0x452910, 0x450080 |
| 0x440530 | 0x29 | 19 | Counter Burst | - | toggle |
| 0x43fcc0 | 0x2a | 20 | Explosion | - | companion order; uses chart 0xb |
| 0x43f2e0 | 0x2b | 21 | Elemental Strike | 10021 | `21000 + rand() % 4` |

The effect column is the attack record's hit effect (`sf_spell_hit_effect` in
src/core/spell.c already has every value). The spell tables read at cast time are the
ones listed in docs/formats.md "Spells" (columns 0 power slot (T17), 1 hit
(T18), 3 attack-speed, 4 mp, 5 element...), plus T(20) for pace.

---------------------------------------------------------------------------

## 7. Player lifecycle and helpers (0x4408e0..0x441970, 0x444ca0..0x445750)

* 0x4408e0 constructs a player: containers `+0x514` backpack, `+0x518` belt,
  `+0x51c` warehouse, ten storage tabs from `+0x520`, four special lists
  from `+0x548`; zeroes the item pointers `+0x4e8..+0x510`; creates the two
  spell sprite helpers `+0x4e0` (0x32 entries, kind 4) and `+0x4e4` (100 entries,
  kind 0x1d).
* 0x440c20 resets the player for a new scenario: idle state, HP = max, MP =
  max, `+0x15c = 0`, `+0x1548 = -1`, `+0x1588 = 0`.
* 0x440d00 releases everything; the item pointers are freed with 0x465640.
* 0x441550 / 0x441580: distance between boxes (0x4143c0).
* 0x4415b0 / 0x441720 / 0x4417f0: target pickers for a blow. The distance is
  box-to-box (0x441580). A target counts when its facing from the player is
  the player's facing or one of `f +- 1` octants (arithmetic: `(angle + 7) & 7`,
  `(angle + 9) & 7`); 0x4417f0 adds `+- 2` octants when its last argument is 1
  (all targets in the arc). For enemies (kind 2) with the `param_3` flag only
  those with HP above 0 count; for kind 3, `+0xd4` ... (HP at `+0xfc`) is checked.
  The nearest wins (0x4415b0), or all are collected (0x4417f0).
* 0x445180 / 0x445210: a save slot as a 0x2d0-dword record: stats block
  (`+0x10..`, 0x58 dwords), position, facing, spell levels 0x16 shorts at
  `+0x1498`, `+0x15d8`.
* 0x4452c0 / 0x445430: equipment record (0x1c4 dwords) used to send a player's
  gear over the network; each slot is (category, id, item record).
* 0x445630: sum of item weights over the five armor/weapon/accessory slots;
  a shield counts only when the weapon is not two-handed (0x4672f0).
* 0x445750: whether the cursor is over the bar or an open window (a table of
  rectangles gated by the window flags). 0x4458c0 / 0x445a40: the click
  chains.
* 0x444ca0: rebuilds the animation layers: layers 0 and 1 always; the weapon,
  helmet, body and shield layers take their sprite and colour (3 short
  arrays per layer at `+0x330/+0x334/+0x338`) from the item or from the
  default palette at 0x475bf0 (12-byte entries, 16 per slot, 18 slots per sex).
  During states 8..0x12 layer 2 (the weapon trail) is on.
* 0x4456d0: plays a clip (or effect) at the player's position for its
  scenario; the arguments are (kind, id, wait).

---------------------------------------------------------------------------

## 8. Clicks and windows (0x445b50..0x44b400)

Window flags (docs/formats.md "Window flags and keys"): 0x48ce38 STATUS,
0x48ce3c item window, 0x48ce40 MAGIC, 0x48ce44 trade, 0x48ce48 warehouse,
0x48ce4c storage, 0x48ce50 warp gate list, 0x48ce54 mission list, 0x48ce58 help,
0x48ce5c ESC menu, 0x48ce60 dye window, 0x48ce64 map, 0x48ce68 SPECIAL ITEM,
0x48ce6c card game. The "click" chain 0x4458c0 calls in this order: the shared
modal 0x451cb0, ESC-button, the special item return, the quick-spell strip
(0x447570), the bar (0x445bd0), the status window (0x4474b0), the magic window
(0x447790), the item window (0x446320), the special item button (0x448620),
warehouse (0x447970), storage (0x447ca0), the warp gate (0x448490), the card game
(0x45bb10), help (0x448520), trade (0x4480c0), mission list (0x4050f0), options
(0x448550), dye (0x4485d0), map (0x4484c0), card (0x4484f0), mission (...). The
first that returns 1 takes the click.

**Bar clicks (0x445bd0).** Pointer inside the bar band (`y > 0x188`):
* x `0..0x6f`, `y 0x189..0x198`: the companion toggle `+0x15a0` flips;
  switching it on sets the companion's state to 2 (follow) and sends net
  message 0x2e; switching it off sets the order to "stay".
* x `0x18..0x3a`, `y 0x198..0x1ae`: Increased-Power (0x451a00 must say yes);
  sets `+0x1554 = 900` ticks and `0x48d724 = 5`; clears `+0x15dc` and sends 0x30.
* x `0x1ef..0x1ff`, `y 0x1a7..0x1b8`: the mine button: needs `+0x328 > 0` and
  the 10-tick pause `0x48d5d8 == 0` (then set to 10); lays the mine option
  (object id 1000, group `OPTION/00001000`) with `+0x154c++` and net 0x2c.
* x `0x167..0x186`, `y 0x1bf..0x1c9`: window mode 1 (`0x48ce80 = 1`); x
  `0x16f..0x18e`, `y 0x1cf..0x1d9`: mode 0 (the bar's attack/magic sub-menu).
* x `0x218..0x241`, `y 0x1a3..0x1b5`: STATUS; x `0x247..0x27c`, `y 0x1ad..0x1c0`:
  the item window, only when the player's `+0x3f8 + 0x10 == 1`.
* x `0x165..0x1e4` or `0x195..0x214` over the belt rows (`y 0x19d..0x1dc`):
  picks or drops the item on the cursor into belt pocket `(x - 0x165) / 32`
  (pockets are 32 px; 8 pockets), swapping if occupied (placement check
  0x466b00, 0x466be0, 0x466bc0).

**Item window (0x447290 hit regions, then 0x446320 click).** Regions (screen
coordinates, 640x480): 0 helmet x `0x230..0x26f`, y `0x10..0x4f`; 1 body x
`0x230..0x26f`, y `0x58..0xb7`; 2 boots x `0x230..0x26f`, y `0xc0..0xff`; 3 weapon
x `0x1e0..0x21f`, y `0x10..0x8f`; 4 shield x `0x1e0..0x21f`, y `0xa0..0xff`;
5..8 the four accessories at (400, 0x8f), (400, 0xb7), (0x1b8, 0x8f), (0x1b8, 0xb7), 32 x 32;
9 the 9 x 4 grid from (0x150, 0x108); 10 the transfer box (x `0x150..0x187`,
y `0x8c..0xd3`); 11 the mines box (x `0x150..0x17d`, y `0x58..0x85`). (These
slot indices are 0 helmet, 1 body, 2 boots, 3 weapon, 4 shield, which differ
from the save order.)
Placing the cursor item (`DAT_0048ce34`) in a worn slot requires:
category (helmet armor subtype 0, body 1, boots 3, weapon category 0, shield
armor subtype 2, accessories category 2 and width 1), identified, the item's
required level `<=` the player's level (`+0x34`; the level is 0x467780 of the
item), and for the weapon (region 3) and the shield (region 4) one more flag
from the lock tables 0x48d7c0 (weapon, one word per set) and 0x48d7c8 (shield),
indexed by 0x48d7bc, the weapon set in use (0 or 1). They are the saved
weapon / shield set locks (read at load 0x44cac0, cleared when a game starts;
the exe has no other writer), not a class restriction. The set swap 0x451930
(keyboard, 0x4429b0) skips exchanging the weapon with the alternate one when both
weapon lock words (0x48d7c0, 0x48d7c4) are set, and the shield likewise with
0x48d7c8 / 0x48d7cc. Swapping with a worn item sends the old one to
the cursor.
After the change: recompute (0x452910, 0x450080), sound from the item (0x466110).
An overweight player cannot move (stat 10, see 0x450cd0).
Landmines: the mines box deposits a held mine item (cat 4, id 1) while
`mines < max (+0x2c0)` and withdraws one into the cursor when `+0x328 > 0`.
Gold piles on the cursor merge into a pile under it up to 10000
(`10000 - a < b` splits: the target becomes 10000 and the cursor keeps the rest).

**Special-item lists (0x44ae20, 0x449ef0).** Items with a list index (item
`+0x...` read by 0x466480) live in the four lists at `+0x548`; the window shows
the lists at y `0x48`, `0xa8`, `0xe8`, `0x128` (rows 2, 1, 1, 2), 9 wide. A
right click on list 3 uses an attribute medicine through 0x44a240.

**Right clicks.** 0x44a6f0 (item window): over a gold pile with an empty hand
it opens the amount box at (mouse - 24) with the pile (`+0x1570`, list kind
`+0x1574` = 0 backpack, 1 warehouse, 2 storage) and posts messages 0x405 and
0x403 (the text input); on another item it calls 0x44a240 and, if used,
removes it from the list. 0x44a9f0 (warehouse) and 0x44ab60 (storage) do the
same for their lists. 0x44a5f0 (belt pockets): uses the item; if the backpack
holds another item of the same kind that one is spent and the belt item stays
(the belt refills), else the belt item is spent.

---------------------------------------------------------------------------

## 9. Picking up (0x449ef0), using (0x44a240)

**0x449ef0 `pickup(player, drop id, item)`.** Removes the drop from the world
(0x427a00). For an ordinary item (special-list index -1) with the item window
closed:
1. gold (4/0): merged into backpack piles `< 10000`, filling each pile in list
   order and carrying the rest into the next; the unspent rest of the pick
   stays an item;
2. a landmine (4/1): if `+0x328 < +0x2c0` (carried below the max) it is
   consumed and `+0x328++`;
3. a consumable whose tail's first dword (0x4669f0, "usable on the belt") is
   non-zero: placed in the belt (`+0x518`, 4 x 2) at the first free spot
   (0x466f80) with sound 0x30;
4. anything else: the first free spot of the backpack (9 x 4); sound 0x30;
   then recompute (0x452910, 0x450080).
If nothing fits the function returns 0 and the caller puts the drop back
(0x427970). With the item window open (`0x48ce3c == 1`) the item is put into the
hand (`0x48ce34`) instead, and nothing else happens (returns 0 if the hand is
full). A special-list item goes to its fixed cell in its list unless the list
already holds one of that kind (then returns 0); sound `0x4456d0(0, 0x30..)`.

**0x44a240 `use(player, consumable)`.** Tail of the consumable (ints at item
`+4` onward as returned by 0x4669f0): `HP`, `MP`, `HP %`, `MP %`, `companion HP`,
`companion HP %`, `pole`, `distance` (docs: tail [2]..[9]). Boost factors:
`hb = sum over worn items of option 22` and `mb = sum of option 23` (percent):
```
HP  += HP  * (100 + hb) / 100
HP  += ((HP% * maxHP) / 100) * (100 + hb) / 100      then clamp to maxHP
MP  += MP  * (100 + mb) / 100
MP  += ((MP% * maxMP) / 100) * (100 + mb) / 100      then clamp to maxMP
```
(HP and MP are only touched when below their max.) The companion, when its HP
is above 0 and below its max, gains `cHP` and then `cHP% * max / 100`, clamped.
If the alignment point (`+0x74/+0x78`) moves: pole -2 resets it to (0, 0);
pole >= 0 moves it toward that pole by `distance` through 0x44fd10. If HP,
MP, companion HP or the alignment point changed, the sound 0x10 plays and the
function returns 1 (the item is consumed); otherwise it returns 0 and the
item is kept. Only category-3 items are accepted.

---------------------------------------------------------------------------

## 10. Save and load (0x44b500..0x44e830, 0x44cac0)

* 0x44b500 and 0x44b540 append / read n bytes at `*offset` of a memory buffer.
* 0x44b580 writes the save (see docs/formats.md "Saved games").
* **0x44cac0 loads it.** Reads 16 bytes of header text, takes its five digits
  as the format version (`ShadowFlare0005` gives 5), then 0x160 bytes of
  stats, a count, a checksum word and the body decrypted with a 256-byte
  substitution table that sits in the code (so the key table in docs
  formats.md is the same one). Versions older than 3 read fewer slots
  (9 instead of 11 equipped items). The body decodes the nine worn items,
  alternate weapon and shield (version 3+), backpack (list +0x514, with the special-list
  items sorted into their lists by 0x466480), belt, warehouse, ten storage
  tabs (version 2+), the four special lists (version 3+), then the WARP, SAVE,
  QUEST arrays and the ten EXSTRG values, the mission array (22 entries at
  `+0x1440`), spell levels (`+0x1498`), counters (`+0x14f0`).
  After reading, the engine **recomputes** twelve base stats instead of
  trusting the file: for the class held at each level (bytes at `+0xed`, one
  per level) it adds the growth tables T(900 + 2 * slot + (1 - sex)),
  column = number of levels already spent in that class, row k adding to:
  row 0 attack speed (stat 4), 1 walking speed (5), 2 HP max (6), 3 MP max (8),
  4 strength (10), 5 attack (11), 6 defense (12), 7 magic attack (15), 8 magic
  defense (16), 9 hit (13), 10 evasion (14), 11 magic hit (17), **12 also
  stat 14** (not 18 as docs/formats.md says for level-ups). Slots: novice 0,
  warrior (6) 1, wizard (9) 2, hunter (5) 3; classes 0x10 = 0, 6 = 1, 9 = 2,
  5 = 3 via a 17-entry table. The level-1 row (column 0) is written first, so
  the saved values of those twelve stats are discarded. In the shipped
  tables row 12 equals row 10, so the odd destination changes nothing
  visible except that stat 18 keeps its saved value.
* 0x44e830 writes the 391 x 114 piece of the screen at the bottom of
  `0x48d710` to a bitmap (the screenshot of the bar).

---------------------------------------------------------------------------

## 11. Equipment helpers (0x44e960..0x44fe30)

Worn items in the helpers' order (`local[9]`): helmet `+0x4e8`, body `+0x4ec`,
boots `+0x4f0`, weapon `+0x4f4`, shield `+0x4f8` (skipped when the weapon is
two-handed, 0x4672f0), accessories `+0x4fc..+0x508`. A weapon or armor with
durability 0 contributes nothing (neither base nor options). Option k of an
item is the dword at `options + 12 k` (value; min and max follow).

* **0x44ea60** builds the effective block (docs "The character sheet"). New
  here: effective clamps are attack, defense, hit, evasion and the four
  magical values at least 1, HP max and MP max at least 1, strength at least 0,
  mine max at least 1, attack speed, walking speed and cast speed 0..255.
  Affinity scaling `v += v * aff / 100` happens before the clamps; four
  pairs at +10 each (attack and defense, hit and evasion, magic attack and
  defense, magic hit and evasion) add 10 % to HP max, attack speed, MP max
  and cast speed. Berserker (`+0x15dc != 0`) then multiplies the twelve
  values by `100 + T(201)[row][level - 1]` percent (rows 1..12 in the order
  attack speed, walking speed, HP max, MP max, attack, defense, magic attack,
  magic defense, hit, evasion, magic hit, magic evasion), level from `+0x15e0`, then
  clamps again; finally HP and MP are cut to their maxima.
* **0x44f2f0** (every third tick, `0x48ce98 % 3 == 0`, HP above 0): HP regen
  percent = sum of option 17 of the worn items + 5 for the special item
  98000003 (cat 4 id `0x5d75c83` found in the special list at `+0x550`);
  MP regen percent = sum of option 18 + 5 for 98000004 + `+0x15e4` + `+0x15dc`
  (the Moon and Berserker drains, which are negative). Each step is
  `max * pct / 100` with a remainder accumulator (`+0x1638` HP, `+0x163c` MP):
  the remainder `step % 100` accumulates; at +-100 it moves one whole point.
  HP stays at 1 or more (the regen never kills), MP at 0 or more, both capped.
* **0x44f610** MP cost = base - sum of option 19, at least 1.
* **0x44f6f0** `use_counter(spell, kind)`: with `kind == 1` only spells 7..9
  count, with `kind == 0` spells 7..9 do not; the counter at
  `+0x14f0 + 4 spell` increments and, when it reaches `T(27)[spell][level - 1]`,
  is reduced by it and the spell level (`+0x1498 + 4 spell`, below 20) rises
  and the stats are recomputed (0x452a90).
* **0x44f7a0 / 0x44f990** a proc roll: the chance is the sum of option 20
  (resp. 24) over the worn items, the value the sum of option 21 (resp. 25) of those
  that carry a chance; returns the value when `rand() % 100 < chance`, else 0.
  0x44f7a0 is the reflection of 0x443cb0: when an enemy still alive hits the player with a melee blow (record word 0x26
  equal to 1, attacker kind 2) the roll's value, plus T17[19] while Counter
  Burst is on, is the percent of the damage sent back to the striker (halved
  against rank 100 enemies). 0x44f990 is the absorption: the blows (0x435e60
  and the other blow and shot states, 0x437fe0) store its result in attack record word
  0x27, and the enemy hit routine 0x459690 turns a non-zero word into the
  orbs that fly back to the striker.
* **0x44f8b0** sum of option 26, the gold amount percent: the enemy death coin
  roll adds it to 100 when it scales the coin's amount (0x45a030; the player is
  the killer's `+0x2a4 % 10`, and a network client never makes the roll).
* **0x44faa0** true when a worn weapon, helmet, body, boots or shield has
  durability `<= max * p / 100`.
* **0x44fba0 / 0x44fd10 / 0x44fca0 / 0x44fe30** affinity: the alignment
  point `(+0x74, +0x78)` against eight poles `(0, 20000)`, `(-20000, -20000)`
  ... (the 16-entry pole table is in the code), element value
  `(20000 - distance) / 2000` (0 to 10, +10 when the flag is set), plus the
  eight elemental values of each worn item (weapons and armor carry two sets,
  base and rolled), plus the same eight values of every accessory-type misc item
  (category 2, size not 1x1) in the backpack (charms), then clamped to
  -10..10 (0x44fca0). 0x44fd10 moves the alignment point toward pole `i`
  by at most `d` per call, landing exactly when closer.
* **0x44e960 / 0x44e9e0** a ring of the last 180 player positions (index
  `+0xca0 mod 180`, entries at `+0xca4`); `0x44e9e0(x, y, w, h)` is true if
  any entry lies in the box. Used to ignore a network position that is only
  a stale echo of where the player has been.
