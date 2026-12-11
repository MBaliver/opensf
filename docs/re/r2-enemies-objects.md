# RE round 2: 0x450000..0x467830 (enemies, objects, companion, items)

Source: `ShadowFlare.exe` (Ghidra decomp), read 2026-12-10. Everything here is
written from the code. `confirmed` means read in the function, `guess` means
inferred. Struct offsets are collected in `r2-structs.md`; places where OpenSF
differs are in `r2-divergences.md`. Network branches (`DAT_00482db0`: 0 single,
1 server, 2 client) are described only where they change single-player play.

What the range holds (by address):

| range | what |
|---|---|
| 0x450080..0x450f80 | the player object (Pl): stat rebuild, companion bind, equipment helpers, the companion's status sheet |
| 0x451930..0x452f30 | player object: weapon-set swap, network senders and receivers |
| 0x4530c0..0x453880 | message log and talk lines |
| 0x453960..0x4542f0 | the base `Object` class: init, nearest-target searches, SHOW/MEAN lookup |
| 0x454310, 0x454930 | the walker (goal controller and wall-sliding step), used by enemies and the companion |
| 0x4555e0..0x458ed0 | character/animation list, text balloons and window lists (screen UI helpers), enemy constructor |
| 0x459290..0x45c9f0 | enemy states and AI actions |
| 0x45ce90..0x45e190 | enemy net sync, world item and effect objects |
| 0x45e1e0 | the option object tick (missiles, spell objects, traps, mines) |
| 0x45f410..0x462980 | the companion |
| 0x462a30..0x467820 | the item system: item kinds 0..4, stacks, grids, record accessors |

---

## Base object (`Object`: ctor 0x453960, init 0x453aa0)

`0x453aa0` (init): stores owner map index `+0x5c`, object number `+4`, kind
number `+0xc` and the start position and box. The class is picked from the
number range of the id: `< 10000000` class 0, `10000000..19999999` class 1
(people, companion), `20000000..29999999` class 2, `30000000..39999999` class 4
(no drawing, box zeroed, facing 8), `40000000..49999999` class 3,
`50000000..59999999` class 5. It then creates the screen object
(`RKC_RPGSCRN_OBJECT`, kept at `+0x58`) and a per-cell tint buffer (four arrays
with one entry per cell of the character: `+0x3c` ints = 1, `+0x40/+0x44/+0x48`
shorts = 1000 each, i.e. 100.0 % tint). `0x453c60` plays sound clip `p2` at the
object's position.

`0x453a40` and `0x453a70`: the edge-to-edge box gap (`FUN_004143c0`) between
this object's box and a player (`+0x2e0/+0x2e8`) or another object
(`+0x18/+0x20`). This is the "gap" of every range test.

### Target searches

* `0x453ca0(range, need_alive)`: nearest **player** (0..3, same map, slot
  `+0x2d8 != 0`, alive when asked: HP `+0x1a4 > 0`) within `range`; returns the
  player index or -1.
* `0x453d50(range, alive)`: nearest player within the gap `range` **whose
  direction from this object is its facing (`+0x10`), facing + 1 or facing - 1
  (mod 8)**. Direction is `FUN_00413ec0(dx, dy)` (the 8-way octant). Used by
  the enemy's melee blow. Returns the player index or -1.
* `0x453e50(kind, range, filter)`: nearest object of class `kind` in the map
  within gap `range` (class 2 = enemy, class 5 = a companion) with, when
  `filter == 1`: an enemy must have HP (`+0xd4`) > 0 and pass the SHOW/MEAN test
  (`0x4541c0`, below) for index 0 **or** index 1; a companion must have HP
  (`+0xfc`) > 0 and its owner's INACTIVE flag (`+0x15a0`) must not be 1. The
  companion's auto-engage uses it.
* `0x453fa0(kind, range, filter)`: the same, but the target must also have bit
  31 of `+8` set (visible/targetable) **and its direction from this object must
  be exactly this object's facing** (no +-1). Used by the companion's blow
  (kind 2) and by the enemy's blow on the companion (kind 5).
* `0x4593f0(out, need_hp)`: the enemy's general "who do I go for": the nearest
  living player (any distance) wins; only when there is none, the nearest
  companion (`0x453e50(5, unlimited, 1)`; a companion whose owner is INACTIVE
  is skipped). Output: `[0]` = 0 player / 1 companion, `[1]` = id, `[2]` = gap.
* `0x459500(out, min, max, alive)`: the same idea with a gap window: nearest
  player with `min <= gap <= max` (`-1` = open); only if no player qualifies,
  the nearest companion (object `16000000 + 0..3` with bit 31 set, HP > 0 when
  `alive == 1`, owner not INACTIVE). **Players are always preferred over the
  companion, whichever is nearer.**

`0x4541c0(index)` (the SHOW/MEAN lookup): finds the scenario's screen-object
entry numbered `100000000 + id` (index 0), `300000000 + id` (index 1) or
`200000000 + id` (index 2) through `0x430830` and returns its `+4` field; with
no entry it returns **-1**. Callers test `!= 0`, so an enemy with no such entry
passes (-1 is non-zero). The companion's auto-engage filter (`0x453e50`,
filter 1, index 0 *or* 1) therefore excludes an enemy only when its entry
exists and holds 0 for both indexes. Index 1 (300000000) sets bit 31 of the
object's `+8` (`0x459f60`, `0x45d420`, `0x45e080`: targetable); index 2
(200000000) becomes the screen object's status (visible). `confirmed`.

### The walker (setup 0x454210, goal step 0x454310, move 0x454930)

A small controller object embedded at `enemy+0x2b0` and `companion+0x198`.
`0x454210` fills: `+0x68` map, `+0x50` owner id, `+0x20/+0x24` its position,
`+8/+0xc` start point, `+0x10/+0x14` goal, `+0x28..+0x34` box, `+0x38` (double)
speed in world units per tick, `+0` **mode**, `+0x54` target id, `+4` range,
`+0x58..+0x64` goal rectangle, `+0x40` tick limit, `+0x6c` flag, `+0x70`
jitter chance %, `+0x74` jitter interval; and resets the tick counter `+0x44`
and the wall-follow fields `+0x48`, `+0x4c`.

`0x454310` (goal step; returns 1 while there is somewhere to go), by mode:

| mode | meaning |
|---|---|
| 0 | stand: goal = own start |
| 1 | follow a map object (id `+0x54`): done when the gap to it is <= range; else goal = its position, optionally jittered |
| 2 | keep away from a map object: done when gap >= range; goal = the point at range + 1 from it on the line |
| 3 | random point inside the rect: picked once (tick 0), held until `+0x40` ticks |
| 4 | follow a **player** (`+0x54` = player index), like mode 1 |
| 5 | keep away from a player, like mode 2 |
| 6 | a point 30 degrees off the line to the centre of the rectangle. **Never started** (confirmed 2026-12-11): the 18 callers of the walker setup `0x454210` pass only modes 0..5: the enemy's wander 3 (`0x45c4fd`), home 0 (`0x45c998`), retreat 5 / 2 (`0x45c715`), approach 4 / 1 (`0x45c892`); the companion 3 and 0 (`0x45d220`, `0x45d2e5`); the player 0, 1 and 4 (`0x44225a`, `0x44378d`, `0x448f39..0x449917`); the objects at `0x4623f7..0x462772` 4 and 1. The branch is dead code |

Jitter (modes 1, 2, 4, 5): every `+0x74` ticks (0 counts as 1), with chance
`+0x70` %, the goal is rotated by `(rand % 2001 - 1000) * 0.0010472` rad, i.e. a
random angle of **-60..+60 degrees** about the straight line to the target
(`FUN_00414290`); otherwise the goal is the target itself. The tick counter
`+0x44` runs on. `confirmed` (the constant is read from the exe).

`0x454930` (move): asks `0x454310` for the goal, steps toward it by the speed
using `0x414990` (wall-checked step) and `0x4145b0` (probe). When blocked it
**wall-follows** with `+0x48` (the current slide axis 1..4) and `+0x4c` (the
axis it wants to return to): it probes the four neighbour cells, takes the free
side and keeps sliding until the straight line to the goal is clear, then
clears both fields. Returns 0 when it arrived or cannot progress (it then
reports its own position). The owner reads the slide field to pick its facing:
slide 1 -> facing 3, 2 -> 7, 3 -> 5, 4 -> 1, else facing = octant toward the
goal.

Probe order (confirmed 2026-12-11, `0x454930` while the slide `+0x48` is 0): the wall-checked step is tried first. When it stops the walker short on **both** axes of the intended step, the four neighbour cells are probed with `0x4145b0` in the order **intended x, intended y, opposite x, opposite y** and the first free one becomes the slide. Slide codes: 1 = toward -y, 2 = toward +y, 3 = toward -x, 4 = toward +x; the return axis `+0x4c` is the intended direction on the other axis. Example for a step toward +x, +y: probe x+1 (slide 4, return 2), then y+1 (slide 2, return 4), then x-1 (slide 3, return 2), then y-1 (slide 1, return 4); if none is free the walker stays and returns 0. The other three diagonals are the same order with the signs of their own step. When only one axis was stopped and the other still advanced, no probe is made: the slide goes along the axis that advanced (x stopped, y advanced toward +y: slide 2, return 4). Steps along a single axis use shorter variants of the probes (not read line by line).

---

## Enemy object

Constructor `0x458de0`: frame `+0x1e8` = 0, state `+0x1f4` = 7 (idle), AI
action `+0x1fc` = -1, requested state `+0x1f8` = 0, `+0x298` = `rand() % 120`
(a phase 0..119; confirmed 2026-12-11: read only by the enemy's network sync tick `0x45cd80`, which fires when the global frame counter `0x48ce98` modulo 120 equals the phase and HP `+0xd4` is above 0, and sends the enemy's position to the other players (message class `0x20`, sub-type `0x0a`) - the phase staggers the traffic; no effect without a network game, but the `rand()` draw itself happens in the constructor), `+0x1e4` = 0 (net sync).

### State dispatcher `0x459290(state)` and the action starter `0x459340(action)`

Enemy states (`+0x1f4`): 1..3 melee slot 0..2; 4..6 spell slot 0..2; 7 idle;
8 walk; 9 nothing; 10 stagger; 11 death. `0x459290` returns -1 for anything
else. `+0x1f8` is the *requested* state, `+0x204` the event the AI raises next.

`0x459340(action)` is the AI action table, one function per `Control.aid`
action number:

| action | function | what it does |
|---|---|---|
| 0 wait | `0x45c350` | on entry: timer `+0x208` = 0, `+0x1fc` = 0, request state 7. Raises event **11** while `+0x208 < param[1]` (the ticks), else event **0**. |
| 1 wander | `0x45c3c0` | on entry sets the wander rect = words 2..5 of the stat block (`+0xc4..+0xd0`) **plus the current position** (not the spawn point), timer 0, `+0x278 = param[5] + param[4]` (pause + walk). Whenever `+0x278 == param[5] + param[4]` it starts the walker in mode 3 (random point in that rect) with speed `param[3] * move_speed / 1000` and tick limit `param[4]`, requests state 8 and zeroes `+0x278`. While the action runs with the state not 8, `+0x278` is raised to at least `param[4]`. Event **12** while `+0x208 < param[1]`, else event **1**. |
| 2, 3, 4 melee 0..2 | `0x45c560(slot)` | if not already this action: timer 0, `+0x1fc = slot + 2`, state `+0x1f4 = 0`, request state `slot + 1`. No event of its own. |
| 5, 6, 7 spell 0..2 | `0x45c5a0(slot)` | the same with `+0x1fc = slot + 5`, request state `slot + 4`. |
| 8 | `0x45c5e0` | resets the timer and `+0x1fc = 8`; nothing else. No entry of the shipped `Control.aid` uses action 8 (scanned 2026-12-11 over all 64 lists: the actions present are 0, 1, 2, 3, 5, 6, 7, 9 and 10; 4 and 8 never occur). |
| 9 retreat | `0x45c600` | on entry picks the target: with "use distance" in the entry's condition the nearest in `[min, max]` (`0x459500`), else the nearest of all (`0x4593f0`); none -> event 9. Starts the walker in mode **5** (the target is a player) or **2** (the companion) with range **10000** (keep going), speed `param[3] * move_speed / 1000`, jitter interval `param[7]`, chance `param[8]`; requests state 8. Event **14** while `+0x208 < param[1]`, else event **9**. |
| 10 approach | `0x45c780` | the same with walker mode **4** (player) or **1** (companion), range **0** (until touching); event **15** while the timer is below `param[1]`, else event **10**. |
| 11 | `0x45c900` | walk home (`+0x1fc = 0xb`): walker mode 0 toward the home point `+0x33c`, speed `list.walk_speed * move_speed / 1000`, ticks 150; request state 8; event -1 until the timer passes 90, then event 0. |

So the **three unknown `Control.aid` params** (formats.md): `param[6]` is read
by the walk state (non-zero = it draws the *run* animation 9 instead of the
walk animation 1), `param[7]` is the approach/retreat jitter interval in ticks
and `param[8]` the jitter chance in percent. `confirmed`.

### The AI chooser `0x45c9f0(event)`

Reads the list of the enemy's behaviour (`+0x1a4` = index into `Control.aid`)
and its event. For every entry: with "use distance" it must find a target in
`[min, max]` (`0x459500`, alive); with "use HP" the integer
`hp * 100 / max_hp` must be `>= min` and `<= max` (each bound ignored at -1).
Passing entries join a candidate list (each is `Insert`ed at index 0, so the list is the **reverse** of the file order); when an entry's priority (`param[0]`) is
**greater** than the best so far the list is emptied first, but a lower
priority entry listed later is still added (as formats.md says). Then
`rand() % sum_of_weights` (`param[2]`, raw, a zero or negative weight included) picks one
cumulatively over that reversed list; a weight sum of 0 takes no random number and rolls -1, which the
first candidate walked (the last in the file) beats, so it is chosen (an earlier note here said "chooses
nothing": wrong). A chosen entry stores its action in `+0x200`, a copy in
`+0x20c`, and sets `+0x1fc = -1` and `+0x204 = -1`, so the action starter
re-initialises. If nothing was chosen and the event is 1..10, 16 or 17, the
chooser re-runs for event 0. `confirmed`.

### The state functions

Melee and spell frames advance by the speed table (index from the stat block:
attack words 71..73, spell words 74..76): `0.3, 0.4, 0.6, 0.8, 1.0, 1.5, 2,
2.5, 3, 4` frames per tick (an accumulator `+0x1ec` is multiplied by the speed
and truncated into the frame `+0x1e8`). The cell flags of the cells crossed
this tick (from `+0x1f0 + 1` to the current frame) are collected: **0x40 =
strike**, **0x400 / 0x800 / 0x1000 = sound slot 0 / 1 / 2** (`0x45a2a0`: clip =
`0x480a20[anim + (slot + 3 * char) * 10]`, falling back to
`0x4809a8[anim + slot * 10]`, none when -1; the tables are in formats.md).
`+0x254` is a "just entered" flag.

**Melee, `0x45a2f0(slot)` (states 1..3, anim = `4 + chart[slot]`).**

1. First tick of the state: frame 0, `+0x254 = 1`. **The facing is decided now**:
   the nearest live target within `[0, range[slot]]` (`0x459500`, so players
   first, the companion only if no player qualifies) sets the facing `+0x10` to
   the octant toward it and the angle `+0x260`; if nothing is in range the
   facing is left alone (and `+0x260` follows the current facing). The branch
   for the missile slot (`+0x194 == slot` with a missile effect `+0x184 != -1`)
   does the same.
2. Every tick: frame advance, sound cells.
3. On the strike cell (0x40):
   * **missile slot**: builds an attack record and creates the missile object
     (`0x42fdc0`, class 4) of effect `+0x184`, speed `+0x190`, aimed with the
     angle `+0x260/+0x264`, box from `+0x188`. Per effect id: 0 arrow (hit
     effect `0x520f + rand % 3` = 21007..21009), 4 (+ body effect 20000), 5
     (`0x5215`, attack word 3 = 1 ice), 7 (`0x521b`... word 3 = 2 stone),
     everything else a spark `21000 + rand % 4`.
   * **melee blow**: the target is searched twice: the player with
     `0x453d50(range[slot], 1)` (nearest player in the facing octant +-1) and the
     companion with `0x453fa0(5, range[slot], 1)` (**exact** octant). If a
     player was found: roll `0x413e00(hit[slot], player physical evasion
     +0x1c0)`; a miss plays the miss effect (`0x417a60`); a hit calls the
     player's hurt routine `0x443cb0`; if that call left the **enemy itself** in
     state 11 (confirmed 2026-12-11, `0x443cb0`: when the player takes a melee blow from an enemy and has a reflect percentage - the worn-gear value `0x44f7a0`, plus the table-0x13 value for the level of the `+0x1630` buff while it lasts - the routine builds a record with word `0x25` = 1 (fixed damage) of `damage taken * percent / 100`, at least 1, halved when the attacker's `+0xdc` is 100, and calls the attacker's own hurt method, which can kill it) the enemy runs the death function `0x45bec0` at once and
     the melee function returns. If no
     player was in the sector but the companion was: the same roll against
     `+0x10c` and the companion's hurt method (vtable `+0x14`). If neither: no
     effect. A landed blow plays **clip 6** and raises event **17** ("its blow
     reached the target") if no event is pending.
4. At the last frame: `+0x254 = 0`, state 7 and, if no event is pending
   (`+0x204 == -1`), event `slot + 2` (`2, 3, 4` = "melee n finished").

There is **no cooldown and no range check at the blow**: the target must be
found by the facing-limited gap search at the strike frame.

**Spell, `0x45ac90(slot)` (states 4..6, anim = `7 + spell_anim[slot]`).** The
target is the nearest player or companion (`0x4593f0`: players first); the
facing and angle are set toward it on entry. On the strike cell the spell
object is created (class 4, kind `spell id + 10000`, attack record type 3 = a
spell, whose per-spell fields come from the spell table through
`0x417410(spell, level, column)`: column 5 the element, column 1 the power
(+ the slot's bonus word), columns `0x1e / 0x1c / 0x1d` the stagger chance,
time and hold, columns 3 and 4 the object's speed and life; `0x4174b0` fills the
sound pair). The body effect depends on the spell id: ids 1 and 0x10 -> 20000;
2, 5, 0xc -> `0x5215`; 3, 0xd -> `0x4e25`; 4 -> `0x4e21`; 0xa -> spark
`21000 + rand % 4`; 0xb and 0x15 -> 20000 / 21000; 0xe -> `0x521b`. Ends like
the melee state with event `slot + 5` (`5, 6, 7`).

**Idle, `0x45b600` (state 7):** anim 0; the frame `+0x1e8` counts up one per
tick; the cell flags of the current frame (modulo the chart) fire the sound
slots.

**Walk, `0x45b7c0` (state 8):** on entry frame 0. Moves with the walker; when
it cannot move the state becomes 7. Facing: from the slide field (1 -> 3, 2 ->
7, 3 -> 5, 4 -> 1) else toward the walker's goal. Animation: **anim 1 (walk),
or anim 9 (run) when the current AI entry's `param[6]` is non-zero**. The frame
step follows the walk speed index (stat word 77, same 0.3..4 table). Sound
cells slot 1.

**Stagger, `0x45bb20` (state 10), entered by the hit function `0x459690`:**
anim 2, drawn over `+0x27c` ticks: frame = `tick * frames / time`, the last
tick the last frame. The push moves it each tick `(time - tick) * 120 / time`
world units along the angle `+0x330` (away from the attacker), through the wall
test `0x414990`, **unless** the hold flag `+0x328` is set or the push delay
`+0x348` is still counting (it counts down once per tick). With the stone mark
`+0x344 == 2` the frame is held at 0 (tint flag 0x4000). At the end
(`tick == time - 1`): state 7 and, if none is pending, event **16** ("flinch
over"). A stagger time of 0 is raised to 1.

**Death, `0x45bec0` (state 11):** the counter `+0x1e8` starts at 0. On the
first tick: `+0x254 = 1`, opacity `+0x2a8 = 1000`, `+0x348 = 0`; as host tell
the clients (`0x41c4e0`); unless a client: loot `0x45a000` then gold `0x45a030`;
dead flag `+0x258 = 1`; effect **0x5212 (21010)** with a random direction 0..7
on the body. With a character: facing forced to 8 when its anim 3 has a chart 8;
the **death cry** (`0x4815d8[char]`, formats.md) plays at counter 1; the death
animation is anim 3 with frame = counter, its cell sound flags (slots 0..2)
firing. Once the counter passes the animation length - 1 the last frame stays
and the opacity falls `(len - counter + 119) * 1000 / 120` per mille over the
following **120 ticks**. When `counter >= len + 119` (at once with no
character): the object is disabled (`0x430750(id, 0)`) and the scenario is told
(`0x4309a0(-1, id)`), which fires `[ENEMYDEAD]`. The facing is reset to 0.

**Loot `0x45a000`:** rolls the drop table `+0x180` at the corpse position
(`0x417550`). **Gold `0x45a030`:** skipped on a client; the killer is player
`+0x2a4 % 10`; `bonus = gold bonus of that player (0x44f8b0) + 100`; if
`rand() % 100 < chance (+0x198)` a gold item (kind 4) is created at
`(x + box_right(+0x28), y + box_bottom(+0x2c) + 100)` with amount
`((rand % (max - min + 1) + min) * bonus / 100)`, at least 1 (`+0x19c` min,
`+0x1a0` max) and announced (`0x452420`).

**Revive `0x45a140(pos, facing)` (script `RESSURECT`):** only when HP <= 0.
Resets the timers, `+0x1f4 = 7`, `+0x258 = 0`, `+0x288..+0x294 = 0` (damage per
player), HP = max HP (`+0xe4`), position and facing set, `0x430750(id, 1)`
(object enabled again); as server re-sends (`0x45ce90`). `0x45a210` is the
client-side apply of a state packet: position and state 7; a packet HP <= 0
puts it in state 11 with the counter at 10000 (a long-faded corpse).

### The hit function `0x459690(attack, attacker_pos)`

Called by every hit on an enemy (blow, missile, spell, companion).

* Returns at once when HP `+0xd4 < 1` or the attacker id `attack[2] < 0`. The
  attacker's player index is `attack[2] % 10`.
* Damage: if `attack[4] > 0`, `dmg = 0x412a40(attack, target block)` (the
  shared damage function; when the attack's word `0x25` is 1 it returns word 4
  as **fixed damage**: no roll, no defense, no element, see divergences); else 0.
* Stagger (only for an enemy that has a character). The element row of table
  24 (`0x18`): for a player attacker the attacker's level word at index
  `7 + (element ^ 1) - 1` (1..10 -> row level - 1) gives
  `bonus_chance = T24[row][0]`, `bonus_time = T24[row][1]`; for a non-player the
  row 5 (a fixed level 6) when the attack's word `0x20` equals `(element ^ 1) +
  1`, else 0. Table 25 row `r = min(dmg * 50 / max_hp, 49)`.
  `chance = attack[0x29]`, or `T25[r][0]` when it is -1; for a spell
  (`attack[1] == 3`) `chance = attack[0x36 + enemy_slot]`. Then `chance +=
  attack[0x2a] - enemy.stagger_resist(+0x1cc) + bonus_chance` (min 0); it
  staggers when `rand() % 100 < chance`. `time = attack[0x2b]` or `T25[r][1]`
  (spell: `attack[0x3f + slot]`), `time += attack[0x2c] - enemy.time_resist
  (+0x1d0) + bonus_time` (min 1). `hold = attack[0x28] != 0` (spell:
  `attack[0x2d + slot] != 0`); without hold the time is **capped at 15**. An
  enemy with the push-immune flag (`+0x1d4 == 1`) always holds. Here `slot`
  = `+0xd8` of the enemy (its element, `0..5`).
* On a stagger (unless it already has the stone mark in the stagger state):
  `+0x27c` = time + the attack's push delay `attack[0x4c]`, `+0x344 = 0`, state
  10, frame 0, `+0x254 = 1`, hold `+0x328`, delay `+0x348 = attack[0x4c]`; the
  push angle `+0x330 = bearing(enemy - attacker)`; unless holding, the facing
  `+0x10` = the octant of `angle - pi` (**the enemy turns to face the attacker**).
* Applying the damage (not on a client): per-player damage tally `+0x288 + 4 *
  player` += min(dmg, remaining HP); HP -= dmg (floor 0). At 0: killer fields
  `+0x2a0 = 0`, `+0x2a4 = attacker id`, `+0x29c = (kind == spell)`,
  `0x4134a0` (experience and kill bookkeeping) and the three HUD refreshes
  (`0x44f6f0` with 7, 8, 9 on the local player when its `+0x15e4`, `+0x15dc`,
  `+0x15ec` are set). Otherwise the HP bar update `0x41c250` (host). On a
  **client** the damage is sent (`0x419b70`) and the local HP is lowered but
  never below 1.
* Side effects: attack word `0x27` != 0 with an attacker: five blood effects
  **0x4e2d (20013)** around the enemy (`rand % 3000 - 1500` thousandths of a
  radian off the attack angle + pi) and sound 0x3d. Ice (attack word 3 == 1)
  when it staggered: `+0x344 = 1`, effects **`0x5217 + rand % 4` (21015..21018)**
  with the time as life, sound **0x77**; stone (word 3 == 2): `+0x344 = 2`.
  Words `0x22/0x23` and `0x4a/0x4b` play extra body effects (id, parameter);
  word `0x48` != 0: 20 % chance of an extra spark `0x5213 + rand % 2` in a
  random direction. Word `0x49` != -1 and the attacker a player: the weapon's
  on-hit item effect `0x44f6f0(player, word, 0)`.
* At the end, HP <= 0 -> state 11, counter 0, `+0x254 = 1`. If `+0x338 == 0` it is set to 4 (confirmed 2026-12-11: the four-tick hit-shake counter, see `+0x338` in r2-structs.md).

---

## World item objects, effect objects (0x45d020..0x45e190)

* **Correction (2026-12-11):** type 1 (vtable `0x476dc0`) is the **NPC** class (the Mct loader `0x427b50` creates it for
  every NPC, numbered 12000000 + id); the Mct scenery objects are the class-0 effect object. Read "stateful scenery" below as "NPC".
* **Correction (2026-12-10):** `0x45d020..0x45d850` is the **stateful scenery** object (node type 1, id 10000000), not the
  dropped item; the dropped item is node type 3 (`0x458890`, tick `0x458930`), see formats.md "The dropped item".
* `0x45d020`: constructor of the stateful scenery object (once called the world item); `0x45d5d0`
  init from a record (position `+4/+8`, state 1); `0x45d620`: state 1 (anim 1
  looped); `0x45d710`: state 3 (anim 2 once, holds the last frame unless the
  chart loops); `0x45d850(n)`: states `n + 4`, anim `n + 3`, with a loop window
  `[+0x184 or last frame, +0x188]` when `+0x180` is set.
* `0x45d420`: `+8 = 0`; bit 31 from SHOW index 1 (300000000); screen status from
  index 2.
* `0x45dca0..0x45dcf0`: constructor/destructor of the **screen effect** object.
* `0x45ddd0`: the screen-effect tick: active when SHOW index 0 (or the preset
  flag `+0x100`) says so; draws a balloon sprite and an animation attached to
  the object, frame `+0xc4`, ends with the object's virtual `+0xc`.
* `0x45e080`: the scenery (OBJ) object's per-tick status: `+8` bit 31 from SHOW
  index 1, status from index 2 or, when the object has its own switch
  `+0xfc != 0`, from `+0x108`.
* `0x45e100` init position from a record; `0x45e120` constructor of the **option
  object** (its list of already-touched ids `+0x2cc..`, 500 entries of -1,
  `+0x29c = 1` homing alive); `0x45e170/0x45e190` destructor.

---

## The option object tick `0x45e1e0` (missiles, spell objects, jets, mines)

Confirms and extends "Spell objects and their hits" in formats.md. One call is
one 33 ms tick.

1. **Movement.** `+0xd8 == 1` (homing): re-aims at its target (`+0xe0 == 1` = a
   player index `+0xe4`, else a map object): the heading `+0x108` (double,
   radians) is turned toward the bearing by at most `turn_rate (+0xdc) *
   0.0174533` rad per tick, only while the target is still ahead (the product of
   `(target - start)` and `(target - pos)` positive on either axis); when the
   target is dead or gone homing ends (`+0x29c = 0`). Then position = old
   position moved by speed `+0x118` along the heading. Not homing: `+0x16c == 0`
   gives `start + speed * age` along the heading (so a plain missile flies a
   straight line from where it was created); `+0x16c == 1` keeps the position or
   sticks to the object/player named by `+0xd0 / +0xd4`.
2. **Active window.** Hits are tested only when `+0x15c != -1`, the age
   `+0xc8 >= +0x15c` and (`+0x160 == -1` or age `<= +0x160`). Outside the window
   the object moves and draws but touches nothing. **This is the landmine's arming
   rule:** the object exists from age 0 and can only trigger for ages inside
   `[start, end]`. (confirmed 2026-12-11 from the creator `0x42bd40`: the local player's mine child is built with start 45 (`0x2d`) and end -1 (open); a mine owned by another player gets -1 / -1 and never triggers; the child's life is 300.)
3. **Touch list.** The judgement box is `pos + box (+0x20..+0x2c)`. The screen
   engine returns every object whose box touches it; each is a candidate; the
   nearest is remembered for "nearest only" objects.
4. **Targets, by flags `+0xe0`**: bit 0 players (character number < 4, slot in
   use, HP `+0x1a4 > 0`, and when `+0xe8` is set only the player `+0xe4`),
   bit 1 the companion (class 5, HP > 0, owner INACTIVE `+0x15a0 == 0`, and the
   owner filter), bit 2 enemies (class 2, HP `+0xd4 > 0` **and `+0x34c 
   == 0`**: an enemy whose `+0x34c` is set cannot be hit), bit 3 people (class
   1: they only stop the shot), bit 4 scenery (class 0, screen status bit 0 and
   `+0xf8 == 0`: only blocks, plays sound `+0x2b0`).
5. **Each body once.** With `+0x2c0 == 1` ("pierce") the touched ids are kept in
   the list `+0x2cc..` (up to 500) and skipped; with `+0x2c0 == 0` the first touch
   ends the object when `+0x2b8 == 1`.
6. **Hit roll** when `+0x168 == 1` (strike all): `0x413e00(hit, evasion)` with the
   hit rate = the attack record's word `0x24` (`+0x204`) and the evasion: the
   player `+0x1c0` (or magic `+0x1d0` when the record's word 1, the kind, is 3),
   the companion `+0x10c` (`+0x11c`), the enemy `+0xec` (`+0xf4`). A miss plays the
   miss effect `0x417a60` when `+0x170 == 1`. A hit with `+0x170 == 1` calls the
   target's hurt routine (`0x443cb0` for a player; the vtable `+0x14` method for
   the companion and enemies) with the attack record `+0x174` and the object's
   position; then the object's own sound (`+0x2a8/+0x2ac`) once.
7. **Nearest-only mode** (`+0x168 == 0`): only the nearest candidate is
   resolved, same roll.
8. **Wall stop**: with `+0x110 == 1` the step is probed (`0x4145b0`, then
   `0x414990`); a blocked step ends the object when `+0x114 == 1` and plays
   `+0x2b0`.
9. **Drawing.** Only when `+0x164 == 1`. A sprite id `+0x128 < 0` draws a static
   pattern (the mine) with pattern index `+0x144` and tint words
   `+0x148..+0x158`; otherwise the animation frame is `+0x140 * age / 1000`
   (permille speed), clamped to the last frame unless the chart loops. The
   original has no frame logic that switches the mine's pattern at the arming
   age in this function: the second (armed) pattern is set by the **mine object** itself (`0x42bd40`): when its own counter reaches 40 it writes 1 into the child's pattern `+0x144` (confirmed 2026-12-11).
10. **Life.** `+0xc8` (age) += 1 each tick; at `age >= +0xec` (-1 = infinite)
    the object is finished (`+0xc4 = 1`) and the virtual `+0xc` deletes it.

---

## The companion (0x45f410..0x462980)

Constructor `0x45f410`, init `0x45f4f0`: state `+0x164 = 2` (idle), frame
`+0x158 = 0`, busy `+0x168 = 0`, order `+0x184 = 0`, next state `+0x188 = 0`,
bark counter `+0x22c`, facing flip `+0x228`, order cooldown `+0x210`, bar
frame `+0x234`, walk-wait `+0x254`, `+0x258` regen remainder, `+0xc0 = 1`.

**Per-tick driver `0x45f670`** (`+0x214` = its owner, the player object):

* Gap `g` to the owner from `0x453a40`. The body box `+0x20..` = `+0x138..`
  (`param_1[0x4e..0x51]`).
* If the owner is alive (`+0x1a4 > 0`) and not in the respawn wait
  (`+0x15c == 0`): HP (`+0xfc`) < 1 and not state 6 -> state 6 (knocked out),
  busy, no order. Otherwise when not busy: **passive regeneration** (owner
  `+0x15a0 == 1`): HP += `max_hp / 1000` with the remainder in `+0x258`
  (carry at 1000), capped at max (`+0xf8`); the **leash** for network play
  (stored owner position more than 299 away); then the order handler by
  `+0x184`: 0 follow (`0x4622b0`), 1 fetch (`0x4624e0`), 2 combat (`0x462610`),
  3 leap, 5 dash, 6 explosion (`0x462790 / 0x4627b0 / 0x4627d0` set the next
  state 7 / 9 / 10 and the **order cooldown 45 ticks**, clearing the order).
* While the owner waits to respawn it (`+0x15c > 0`) the counter counts down;
  at 0 the companion appears at the owner's position, state 8 (respawn), HP =
  max, order 2.
* The requested next state `+0x188`: if busy, the current animation finishes
  first (the busy flag clears at the end of attack, leap, hurt, ...); else
  `+0x164` takes it and the state function `0x45f960` runs.
* Afterwards `+0x84 / +0x8a` count down and the owner's passive flag is
  remembered at `+0x23c`.

**State dispatcher `0x45f960`:** 1 attack (`0x45fff0`), 2 idle (`0x461230`), 3
walk (`0x461390`), 4 run (`0x461510`), 5 hurt (`0x4616d0`), 6 knocked out
(`0x461990`), 7 leap (`0x460420`), 8 respawn (`0x4610b0`), 9 dash (`0x460a00`),
10 explosion (`0x461c40`).

### Which animation sheet each state draws (answers the open question)

State 3 (walk) draws **anim 1**; state 4 (run, `0x461510`) draws **anim 2**;
the dash (state 9) and the fetch and combat approach (they request state 4)
also draw anim 2. So the original **does** use animation 2 for the follow
and return run. The follow logic (`0x4622b0`) walks (state 3, anim 1) at gap
160..599 and runs (state 4, anim 2) from gap 600. Idle is anim 0 (bark anim 9),
hurt anim 3, knocked out anim 4 (chart 8), attack anim 5, leap anims 6 and 7
(chart 8), respawn anim 7. In states 3 and 4 the walker `+0x198` follows the
owner player (mode 4, range 159); when it cannot move the state falls back to
2. The streak is in the sprite art of sheet 2 (as formats.md says).

### Follow, `0x4622b0` (order 0)

Let `g` = gap between the companion and its owner.

1. If the owner's `+0x15a0 == 0` (not passive) and `g < 0x4b0` (**1200**): the
   nearest enemy within gap **1200** of the companion (`0x453e50(2, 1200, 1)`:
   HP > 0 and the SHOW/MEAN test); if one exists: order `+0x184 = 2`, next state
   `+0x188 = 2` and return. So both the player-to-companion gap and the
   companion-to-enemy gap must be below 1200.
2. If `g >= 4000`: it teleports to the owner's position `+ (200, 200)` (no
   search for a walkable spot in this function) and returns.
3. `g < 600`: if `g < 160`: if the state is not 2, `+0x188 = 2`; and sets the
   wait counter `+0x254 = 5`. For `160 <= g < 600`: if `+0x254 != 0` it counts
   it down and returns (**5 ticks of waiting before moving**); otherwise, if
   not already in state 3 or 4, it starts the walker (mode 4, target = the
   owner's player index `id % 10`, range 159, speed `+0xe8 / 5`, i.e. the walk
   speed) and sets the next state 3.
4. `g >= 600`: if not already running: if walking, the next state becomes 4 and
   the walker's speed is set to `+0xec / 5` (the run speed); else the walker is
   started with the run speed and the next state is 4.

### Fetch, `0x4624e0` (order 1)

Valid while the gap to the owner is < 4000 and the target `+0x18c` is a world
item (class 3): when the gap to the item exceeds `+0x128` (150) it starts the
walker in mode 1 toward it, run speed, state 4; when close it writes the item id
into the **owner's `+0x1548`** (the pickup request) and ends the order. Anything
else: order 0, state 2.

### Combat, `0x462610` (order 2)

If the gap to the owner is more than 1499 (`> 0x5db`): order 0. Otherwise
re-find the nearest enemy within 1200 (`0x453e50`); none: order 0. If the gap
to the enemy `<= +0x128` (**150**): facing = octant toward the enemy, next
state 1 (attack). Else if the gap > 100 (150 - 50) and not already running:
walker mode 1 toward it with the run speed, next state 4.

### Attack, `0x45fff0` (state 1, anim 5)

The frame is `ftol(counter * attack_speed / 128)` (`+0xe0`, i.e. 96/128/160
frames out of 128 per tick, table 800+k row 0). Cell flags: **0x400** plays
clip **0x5f**; **0x40** is the strike: the nearest enemy (class 2) within gap
`+0xf4` (159) **in the companion's exact facing octant** (`0x453fa0`, bit 31 of
the enemy set); with HP > 0, `0x413e00(+0x104, enemy evasion +0xec)`; a miss
plays the miss effect `0x417a60`; a hit builds an attack record (attacker kind
1, element `+0xe0`... the owner's `+0x154`, hit effect `21000 + rand % 4`, word
overrides, the companion's stagger words) and calls the enemy's hurt method with
the companion's position, flag `+0x238 = 1`, clip **0x2c**. At the last frame:
busy 0, state 2. Note: the strike has **no range test beyond the facing-limited
search**, so a companion that attacks while not looking at an enemy hits nothing.

### Leap (state 7, order 3), `0x460420`

Windup = anim 6 (chart 8). At the tick equal to its length: clip **0x2d**; the
landing point is the target's position if the target `+0x18c` still exists and
the path test `0x4145b0` passes, else the stored ground point `+0x190/+0x194`.
The strike box becomes `+-(+0x154 / 2)` on both axes (table 800+k row 17;
**one value for both axes**). Then anim 7 plays; on its cell **0x40**: clip
**0x2e** and every object whose box touches the strike box (skipping itself and
those failing `0x417070` bit 31) is handled:
* scenery (class 0) with `+0xec == -1` and `+0xe8 == 1` while the owner's flag
  `+0x2d0 & 1`: runs the scenario `[CHECK]` block (`0x4308c0`) as the owner;
* scenery with `+0xec != -1`: replaced by the enemy `14000000 + value`;
* an enemy with HP > 0: `0x413e00(+0x104, +0xec)` then an attack record (kind 1,
  element `+0xe0`, owner's `+0x154`, spark `21000 + rand % 4`, stagger words
  `+0x14c/+0x148/+0x150`) and the enemy's hurt method; flag `+0x238 = 1`.
At the end: busy 0, state 2.

### Dash (state 9, order 5), explosion (state 10, order 6)

`0x460a00` and `0x461c40` were not re-derived this round; the numbers (29
ticks, 0..9 windup, charge `30 + 8 * (t - 10)`, hits every 4 ticks, 5-tick
hitstop, ±152 box) stay as written in formats.md "Orders". Structure
rechecked: both run through the same per-object resolver as the leap.

### Hurt, knocked out, respawn, idle

* **Hurt** (state 5, anim 3): frame = `tick * frames / time (+0x16c)`; the push
  each tick is `(time - tick) * 120 / time` along `+0x220` (angle) unless the
  hold `+0x218` is set or the delay `+0x250` > 0 (counts down); the stone mark
  `+0x230 == 2` holds frame 0 (tint 0x4000); at tick `time - 1` -> idle.
* **Knocked out** (state 6, anim 4 chart 8): entry: busy 1, `+0x250 = 0`;
  frame 0: effect **0x5212 (21010)** with a random direction; the owner's
  respawn counter `+0x15c` is set to **900**, or **600** if the owner holds the
  special item flag `0x5d75c82` (`98000002`); the owner informs the others. The
  body shows `min(tick, len - 1)`; it fades from tick `len + 59` over 60
  ticks (`(len - tick + 59) * 1000 / 60 + 1000`) and is gone after `len + 119`.
* **Respawn** (state 8, anim 7 chart 8): appears at the owner, plays once,
  then busy 0, state 2, order 0.
* **Idle** (state 2, anim 0): the bark counter `+0x22c` runs; at **180** ticks,
  if table 60 column 6 (`flags[1]`) is non-zero, clip **0x58** plays; at 210 it
  resets to 0 (with `flags[1] == 0` it resets at 180).

### Other companion functions

* `0x45f550`: draws the HP bar (character class 5, sprite `0xa7d8e8`) above it
  while the owner's `+0x15e4 != 0` and the state is not 7, 8, 10 and HP > 0.
* `0x45ff50`: sets bit 31 of `+8` (targetable) unless the state is 7, 10, 6 or 9,
  or the owner is dead; copies the owner's cell tints (`+0x12c/+0x130/+0x134`).
* `0x462980`: sends position and facing to the server (client only).
* `0x4501c0`: **creates the companion** of a player: id `16000000 + player`,
  character from table 60 at the owner's companion number (`+0x150`), body box
  `(-80, -80, 79, 79)`, position = the owner's; link `+0x214` = owner; stats
  built by `0x413830 / 0x4136f0 / 0x4138b0` from tables 800+; HP = the owner's
  saved `+0x156c` clamped to the maximum (0 -> maximum); if the owner is in the
  respawn wait (`+0x15c != 0`) it is created already knocked out (busy 1, state
  6, frame 5000, HP 0). `0x4503d0` rebuilds the stats of an existing companion
  (same builders) and copies the 37-word stat block to `companion + 0xc4`.
* `0x450500`: **switch companion**: saves the current one's level and exp into
  the arrays `+0x1590/+0x1594`, loads the new (`+0x150 = number`), clears
  `+0x15c`, rebuilds, full HP, `+0x120 = 0`. `0x4505d0` stores the companion's HP
  into the owner `+0x156c`.
* `0x4506b0`: ticks the companion's talk balloon (`+0x1280` handle, `+0x1284`
  frames) above its head and deletes it.
* `0x4507a0`: builds and opens the companion's `TALKPARTNERSTATUS` sheet (name
  from table 60, the six element names). Text layout not read line by line.

---

## The player object: stat helpers

* `0x450080` (stat rebuild): runs `0x44ea60` on the stat block `+0x170`, clamps
  HP `+0x1a4 <= +0x1a0` and MP `+0x1ac <= +0x1a8`, `+0x300 = ftol(...)` and
  `+0x304 = 2 *` that, clamps `+0x328 <= +0x2c0`, rebuilds the companion if one
  is out.
* `0x450630`: the idle stance state of the player by the weapon subtype
  (`0x4663a0` of `+0x4f4`): 0 -> 8, 1 -> 10, 3 -> 9, 4 -> 0x13, 5 -> 0x14,
  none/other -> 7.
* `0x450c60 / 0x450cd0 / 0x450d40`: **speed grades 0..9** from attack speed
  `+0x198`, spell speed `+0x2cc` (`table4[min(stat,255) / 32][0] + 1`, clamped)
  and move speed `+0x19c` (`(stat + 32) / 32`, clamped); all 0 when the carried
  weight (`0x445630`) exceeds the limit `+0x1b0`.
* `0x450d90(mode, field)`: sums an equipment field over the worn items (head,
  body, feet `+0x4e8/+0x4ec/+0x4f0`, shield `+0x4f8`; the weapon `+0x4f4` unless
  `0x4672f0` says it does not count; plus the four belt/misc slots `+0x4fc..`):
  field 0 = record `+0xe`, summed over the items; 1 = `+0xf`, summed (a zero entry adds nothing); 2 = a flag from `+0x10`, 1 if any counted item has it. Confirmed 2026-12-11 by their consumers, the player's attack-record builders (the blow builders `0x435e60`, `0x4364e0`, `0x4372b0`, `0x437910`, `0x437fe0`, `0x438a90`, `0x439140`), which store them into record word `0x2a` (stagger-chance bonus), `0x2c` (stagger-time bonus) and `0x28` (hold flag: the target is not pushed). `mode == 1`
  reads only the weapon.
* `0x450f80(value)`: counts entries equal to `value` in the `+0xec` byte array.
* `0x451930`: swaps weapon set I and II (weapon `+0x4f4` with `+0x50c`, shield
  `+0x4f8` with `+0x510`) unless the lock globals forbid; toggles `DAT_0048d7bc`.
* `0x451a00`: true if the kill counter `+0x1550` (total kills, not the level) is above 49, or if the special `0x5d75c81` (98000001) is held and the counter is at least 30. Confirmed 2026-12-11: it is the gate of Increased-Power Mode (blinking button in `0x4039f0`, key P in `0x4429b0`, the button click in `0x445bd0`, reset of the counter in `0x4134a0`; see formats.md).
* `0x451a40 / 0x451cb0`: (corrected 2026-12-10: not a pick-up frame) the tick and the
  click test of the level-up message window (`+0x155c` window id, `+0x1560` counter
  from 900): it slides to the top right after 60 ticks; see formats.md.
* `0x451d60`: **death drop**: picks one of the nine worn/held item slots at
  random and throws it 200 units away (`0x4140a0`), clears the slot.
* `0x451e60(n)`: effective skill level: `skill[n] (+0x1498)` plus 2 when
  `+0x1554`, clamped 1..20, plus `+0x2c8`, clamped 1..30.
* `0x451eb0, 0x451f00, 0x452060, 0x452160, 0x4522b0, 0x452420, 0x4526a0,
  0x452910, 0x452a90, 0x452bc0, 0x452da0, 0x452e00, 0x452f30`: the player's
  network state: senders (every 90 ticks `DAT_0048ce98 % 0x5a`, position when it
  changes or every 30 ticks), chat text, item add (`0x452420`), item pick-up
  request (`0x4526a0`), the stat and spell blocks (0x710 and 0x8b8 bytes),
  receivers. No single-player behaviour.

---

## Screen helpers, text lists, balloons (0x4530c0..0x458ed0)

Not game rules; short notes so the catalog can be read:

* `0x4530c0`: starts a **talk balloon** (record number or id) for a player:
  stops a balloon already open (state 1), then `0x456550` creates the type-6
  window; `0x453220` reports its tick to the scenario.
* `0x453280..0x4534d0`: the **message log** (linked list of 0x14-byte lines:
  tick, text, colour): add, delete, count, expire after `+4` ticks.
* `0x453530 / 0x453810`: draw the log lines (fading `1000 * age / period`) at
  the player's feet or at the top left (x 5, y 4 + 14 per line); `0x453700` adds a
  line and appends it to `Log/Log_%04d%02d%02d.log`.
* `0x4555d0..0x4562d0`: the character sheet list (0x2c-byte nodes, type at
  `+0x24`, number at `+8`) that loads and unloads `Animation.Caf` and the
  patterns of a character folder (types 3, 4, 5 are never unloaded);
  `0x4555e0` scans `Character/OBJECT*` (limits 5000 / 2000).
* `0x456440..0x458ed0`: the **text balloon/window** engine (0x54-byte windows,
  0x1c-byte cells, string lists, click hit test on a choice `0x457bb0`, sound
  0x39 when a choice is picked): constructors, destructors, lists, `0x456550`
  create, `0x456bb0` update, `0x4581c0` draw. Only leaf behaviour was read.

---

## Item system (0x462a30..0x467820)

Not enemy code, but it sits in the range.

* `0x462a60` frees the five lists (heads `+0..+0x10`, next pointer `+0x8c`) of
  the item factory: one list per **item kind 0..4** (kind 0 = 0x34c bytes, 1 =
  0x324, 2 = 0x2cc, 3 = 0xb8, 4 = the **coin stack**, 0x90). `0x462b60(kind,
  number)` finds the template; `0x462c30(item)` its index in its list;
  `0x462d30(kind, number, extra)` **creates an instance** by cloning the template
  (constructors `0x4671f0 / 0x4664b0 / 0x4656b0 / 0x466960 / 0x466a00`, copy
  `0x467590 / 0x466810 / 0x465900 / 0x4669b0 / 0x466a50`, then the instance data
  `0x467310 / 0x466570 / 0x465730 / 0x466a70`) and sets its count (`+0x18` 1 or 2
  keep theirs, else `1`).
* `0x462f80` (1659 lines) loads `SFItemDataV0000` (the `Item.Ibn` loader). Not
  read this round.
* `0x467590` is the copy of an item **record of kind 0** (0x34c bytes): base
  (`0x465ad0`), ten words at `+0x90`, `+0xb8, +0xc0, +0xc4, +0xe8, +0xec,
  +0xf0, +0xf4, +0xf8`, 39 triples at `+0x114` (stride 12), 8 triples at
  `+0x2e8`, `+0xc8..` words, `+0x50/+0x54/+0x58`, `+0xfc..+0x110`, `+0x348`.
  formats.md names `0x467590` the copy of the **Mct scenery entry** (with
  `+0xe8` partner_use and `+0xec` linked_enemy); the code shows an item-like
  layout. Settled 2026-12-11: `0x467590` copies a weapon template into a new item (its only caller is the item factory `0x462d30`, case 0). Getters `0x467710..0x467820`:
  `+0xb8`, `+0xbc` (durability; `0x467550` lowers it, returns 0 at 0), `+0xc4`,
  `+0xe8`, `+0xec`, `+0xfc..+0x10c`, `+0x348`, and the arrays `+0x114`
  (`0x467740(i)` = base + `(3 i + 0x45) * 4`) and `+0x2e8` (`0x467760(i)`).
* `0x466da0` removes `n` coins from stacks; `0x466e10` adds coins to a grid,
  filling existing stacks first (a stack holds at most **10000**), then new
  stacks in free cells; `0x466f80, 0x466b00, 0x466b60` grid occupancy tests.
* `0x4653a0 / 0x465500`: **template search**: walk the template list of kind
  `k`, keep entries whose class byte (`+0x18` 0..3) is allowed by four flags,
  whose class mask `0x4664a0` intersects a mask, and whose level (`+0xc0` for
  kinds 0 and 1, `+0x90` for kinds 2 and 3) is in `[min, max]` (-1 = open);
  `0x465500` returns the last/best match's number, `0x4653a0` the first whose
  value `0x4663d0` exceeds a floor (used by the drop/shop generators).
* `0x4661c0(item, sell)`: the **item value**: `count/base (+0x40)` plus
  `T34[i][0] * |bonus_i|` over the 8 triples (`+0x2e8` kind 0, `+0xec` kind 1,
  `+0x268` kind 2 arrays), plus `T34[8 + i][0] * |stat_i|` over the 39 triples
  at `+0x114` (index 0x10 uses `T34[0x18]` with the two-hand flag), where
  `T34` is table `0x22`. With `sell == 1` the value is scaled by
  `current / max durability` (`+0xbc / +0xb8`; 1 when the item has none); then
  `/ 4`, minimum 1 (the returned value is the shop price per formats.md).
  `0x4667a0`: **repair cost** `(max - cur) * (value / 10) / max`, at least 1
  (0 when whole); `0x467140` repairs all of a list; `0x467180` sums the costs;
  `0x466800` sets durability = max.
* `0x4672f0(item)`: true when the weapon subtype is 1 or 3, else its `+0x110`
  flag (the two-handed test used by `0x450d90`).
* `0x465cb0`: draws an inventory icon with its frame; when the durability is
  below 10 % and the global tick `& 15 < 8` it blinks the warning icon.
* `0x465ad0..0x466110`: item base copy (strings `+4/+8`, fields `+0xc..+0x6c`),
  getters/setters; `0x466110(weapon, 4)` is the clip index mentioned in
  formats.md (2 for weight >= 60 else 1).
