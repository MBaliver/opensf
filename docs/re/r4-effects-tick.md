# RE round 4: spell effect handlers, the frame tick, portals, map load and the thin rows (0x418000..0x467830)

Source: `ShadowFlare.exe` (Ghidra decomp; `.orig.bak` disassembly for 0x427b50 and the float
constants), read 2026-12-10. `confirmed` = read in the function; `guess` = inferred. Struct
fields are in `r4-structs.md`; where OpenSF differs: `r4-divergences.md`. Earlier rounds:
`r3b-world-effects.md` section 6 (dispatcher `0x429ec0` and the kinds table),
`docs/formats.md` "Spell objects and their hits" (what each spell does to the player's eyes).
This file adds what those left out: exact ticks, constants, the sounds, and the rows that had
no name.

Constants used below (read from the exe's data): `0x475160` = 6.283184 (the "full turn" every
spell fan uses, not 2 pi), `0x4751f0` = 2.5132736, `0x4751e8` = 0.5, `0x4751b0` =
0.01745328888888889 (pi / 180 rounded), `0x4751e0` = 2.0943946666666666.

---

## 1. Common machinery of the effect handlers

### 1.1 `0x42fdc0` effect_create (31 callers) (confirmed)

`this` = the map's effect list (`+0x5c` of the map slot). It inserts a new 0x3b0-byte record at the
**head** (`0x42fbb0(0, 0)`: index 0) and fills it from its 22 arguments (the arguments come
after `this` in the order listed; `p10`, `p11`, `p13` are pointers, null = leave the field 0):

| arg | record field | meaning |
|---|---|---|
| p1 | `+0x0c` | kind (dispatch key of `0x429ec0`) |
| p2, p3 | `+0x10`, `+0x14` | source type (0 spot, 1 player, else map object) and id |
| p4, p5 | `+0x18`, `+0x1c` | **target flags** and **target id** (they land in the option creation struct at `+0x10` / `+0x14`) |
| p6, p7 | `+0x20`, `+0x24` | speed (table 35) and drawing height (200 or 250 for the casters) |
| p8, p9 | `+0x28`, `+0x2c` | the aim, a double (low, high dword) |
| p10 | `+0x48`, `+0x4c` | own spot (x, y), copied when the pointer is not null |
| p11 | `+0x50..+0x5c` | box (left, top, right, bottom) |
| p12 | `+0x44` | wait / count in ticks |
| p13 | `+0x64..+0x197` | attack record, 0x4d dwords |
| p14 | `+0x40` | chart (8 = "from the angle") |
| p15 | `+0x08` | level / filter |
| p16 | `+0x398` | free |
| p17 | `+0x3a0` | **the cast level** (the count tables are read at column `level - 1`) |
| p18, p19 | `+0x38`, `+0x3c` | free |
| p20 | `+0x30` | flag: 1 = chart from the angle for the enemy kinds |
| p21 | `+0x39c` | the start distance (200 in every call read; `0x42a300` uses it) |
| p22 | `+0x3a4` | **pierce switch** (table 21 at the cast level) |

The tick counter `+0x60` starts 0, the 16 handles `+0x198..` start -1, the 16 work ints
`+0x298..` start 0. Correction to `r3b-structs.md`: `+0x3a4` is the pierce switch, not "always
200"; the 200 is `+0x39c`.

The world tick order is objects, then effects, then script (`0x4274f0`); inside the list the
newest record comes first. A record created by the player's own tick (which runs before the
world tick, step 14 in section 3) therefore runs its tick 0 in the same frame.

### 1.2 The option creation struct, as the handlers fill it (confirmed)

`0x417180` fills defaults; then each handler sets what it needs and calls
`0x429dd0(map, option id, struct)`, which takes the next object id (`map +0x14`, post-increment),
builds an object of class 50000000 and returns the new id (0 = failed). The struct fields
(offsets as `formats.md` lists them, "Option objects"): `+0x00/+0x04` owner kind and id,
`+0x08` homing, `+0x0c` turn (degrees a tick), `+0x10/+0x14` target flags and id, `+0x1c` life
(-1 forever), `+0x20..+0x2c` box, `+0x30` facing follows heading, `+0x34` chart, `+0x38` heading
(double), `+0x40/+0x44` walls stop / end on a wall, `+0x48` speed, `+0x4c/+0x50` start,
`+0x54` height, `+0x58` animation, `+0x70` frames a tick x 1000, `+0x8c/+0x90` strike window,
`+0x94` drawn, `+0x98` strike all (1) or nearest (0), `+0x9c` rides its owner, `+0x1e8` ends on
a touch, `+0x1f0` pierce.

* **Where the shot starts** is `owner spot + 180 (0xb4) along the heading` (`0x4140a0`:
  `x + (int)(cos a * d)`, `y - (int)(sin a * d)`, truncation toward zero). The owner spot is read
  *at that tick*: spot kind 0 = record `+0x48/+0x4c`, kind 1 = the player's `+0x2e0/+0x2e4`
  (from the player manager, by index), else the map object's `+0x18/+0x1c`.
* **`0x4140f0(angle)`** maps an angle to the 8 facings (`1,2,..7,0` in 0xe2-wide sectors of a
  0xe10 = 3600 circle: result 1 for angles below 0xe2 and above 0xd2f).
* **The light.** After creating some objects a handler writes **object `+0xc0` = 0 (or 1)**.
  `+0xc0` is the `light` field of every screen object: the frame tick's darkness pass stamps
  `Dark.njp` part `+0xc0 + 1` around every shown object whose `+0xc0` is not -1 (see
  `formats.md` "The darkness" step 3; that section says "everything else is created with -1",
  which is wrong for these objects). The ones that get a light: Fire Ball missile
  (`0x42ae40`), Ice Bolt missile (`0x42b1c0`), the third piece of every Plasma and Lightning
  bolt (`0x9896a0` = 10000032, `0x42b540`, `0x42e240`), Flame Strike's balls (`0x42d6e0`),
  Dread Deathscythe's blades (`0x9896d1`, `0x42db10`), Elemental Strike's orbs (`+0xc0 = 0`) and
  its stage objects (`+0xc0 = 1`, part 2, 120 x 80), the Sonic Blade blade and enemy kinds 3 and 6
  (`0x42a300`, `+0xc0 = 0`), and Medusa / Mud Javelin in the dispatcher. Part 1 is 90 x 60, peak
  245. Hell Fire, Ice Blast and Earth Spears set none.
* **`0x4145b0(map, ignore_char, pos*, box*, skip_chars, flags, mode)`** (14 `0x4145b0` calls in
  the effect handlers; `flags = 2`, `mode = 0` everywhere here) is the "is this box free" test of the
  line spells: the box is the rectangle `pos + box`. It returns 0 (blocked) when (1) any scenery
  collision object of the map's judgement block overlaps it, (2) with `skip_chars = 0`, a character
  of the character block overlaps it that is *not* a player slot (character number >= 4 or < 0)
  and whose class number `0x427b20` is 0 (`flags & 2`; classes 1, 2, 4, 3, 5 are bits 4, 8, 0x10,
  0x20, 0x40) - so with 2 only **class-0 bodies** (the scenery objects, class 0 in the `0x427b50`
  loader) block, not enemies, NPCs or the companion -,
  or (3) a ground judge cell overlapped has bit 0 set. Players (character numbers 0..3) block only
  when `flags & 1`.
* **`0x417260(clip, id, pos*, map, flag)`** (sound, called "event" in the earlier notes): returns
  at once unless the map number equals the local player's map (`-1` = anywhere); with `flag == 0`
  and a position it also returns when the position is more than **3000** units from the local
  player (`0x414310` = Euclidean distance, truncated). Else `Play(bank 0, clip id)` at the
  global volume `DAT_0048d8e4`, no pan, no fall-off. The clip is the second argument: 0x13 fire,
  0x15 bolt, 0x16 heavy blast, 0x17, 0x1d Hell Fire, 0x5e ice, 0x4f portal open, 0x33 portal flare.
* **`0x412690(shake, map, axis, duration, amplitude, pos*)`** starts the screen shake
  (`+0 axis`, `+4 duration` 8, `+8 amplitude` 6, `+0xc` 0, `+0x10` map): it needs the local
  player's map, and returns when the position is more than **4000** away; the callers add their
  own test `distance < 0xbb9` (3001), so the effective radius is 3000.

---

## 2. The spell effect handlers (record kinds 10001..10021, enemy kinds 0..7)

All handlers have the form `handler(record) -> 1 to go on, 0 to delete the record`. `t` = the
record's tick `+0x60`, `W` = the wait `+0x44`, `N` = the count read from a table at row 0, column
`+0x3a0 - 1` (the cast level), `S` = the start spot (see 1.2). "Ahead(d)" = `0x4140a0` from the
owner spot. Option ids are the immediates; id = 10000000 + n for `0x9896xx` (`0x989680` =
10000000), `0xa7d8c0` = 11000000, `0xb71b00` = 12000000.

### 2.1 `0x42a300` effect_spawn_enemy_shot (`this` = record, arg = shape 0..4) - confirmed

Called for record kinds 0, 4, 5, 7 (shape 0), 1, 2, 3 (shapes 1..3), 6 (shape 4), and 10015
(Sonic Blade, kind `0x271f`, called with the option id `0x9896da` through the dispatcher). It
creates **one** option object at once and returns 0; it has no ticks of its own. The struct:
owner = record `+0x10/+0x14`, target flags/id = `+0x18/+0x1c`, heading = record `+0x28`, the
attack copy, height `+0x24`, speed `+0x20`, pierce `+0x3a4`, start = owner spot +
`ahead(+0x39c)` (the distance 200) or the record's own spot for kind 0. Per kind:

| kind | chart (struct `+0x34`) | box | life | other |
|---|---|---|---|---|
| 0, 4, 5, 7 | `+0x30 == 1`: facing from the heading and flag `+0x30 = 1`; else `+0x40` (8 = from the heading) | -30..+30 | forever | hit sound clip 7; walls stop and end it |
| 1 | from the heading | -30..+30 | forever | as above |
| 3 | from the heading | -30..+30 | forever | as above, then `+0xc0 = 0` (light 0) |
| 2 | `+0x40` (1, 3, 5, 7: a box that is a long strip: 0..360 x -60..60 turned by the chart) | strip | the chart's frame count (CHAR type 5 number 2) | strike window 5..30, no hit sound |
| 6 | `+0x40` (8 = heading) | -160..+159 | forever | hit sound 0x14, hit effect word 0x521f (21023), `+0xc0 = 0` |
| 10015 | facing from the heading | -80..+79 | **7** | hit sound 155 (0x9b), strike window 0..forever, strikes every body, `+0xc0 = 0` |

After creation: kind 5 clears `+8` and sets `+0xc` of the object's `+0x3c` sub-record to 0 / 1,
kind 4 the opposite, kinds 0 and 7 clear both, kinds 1 and 2 nothing (confirmed in the tail of the shot creator `0x42a300`, up to `0x42a818`). The `+0x3c` pointer of a player or companion is the per-layer visibility int array (the same array `SetObject` skips layers by when `vis[i] != 1`, dll-rpgscrn-function.md): `+8` = layer 2, `+0xc` = layer 3, so these kinds show one of the two extra layers and hide the other.
Return 0 for all.

### 2.2 `0x42a860` hell_fire (10004) - confirmed

Record ticks `t = 0..W`:
* `t == 3`: flash option 10000002 (`0x989682`) on the owner spot (kind 1 players: only if the
  player's map `+0x458` is this map), box point `(right+1, bottom+1)`, life = frame count of
  chart 8 of its animation 0, not striking. (If `W < 3` it never plays.)
* `t == W` (checked after the flash, so both happen when `W == 3`): the owner spot is read again;
  if the local player is within 3000 the **shake** (axis 0, 8 ticks, amplitude 6); two options
  10000000 (`0x989680`): first animation **1** with box point `(left-1, top-1)` then animation
  **0** with box point `(right+1, bottom+1)`, both on the owner spot, height 200, life = the frame
  count of chart 8 of animation 1; sounds **0x1d** and **0x17** on the spot; then the **unseen
  blow**: option id -1 (no graphic), box = record box +-150 (`(l-150, t-150, r+150, b+150)`),
  strikes on tick 0 only, hits every body, drawn 0, height 200, the attack, the pierce switch.
  Returns 0.
* Every other tick returns 1 after `t++`.

### 2.3 `0x42ae40` fire_ball (10001) and `0x42b1c0` ice_bolt (10002) - confirmed

Identical in shape:
* `t == 0`: flash on the owner spot, chart 8 of animation 0 for its length, box point
  `(right+1, bottom+1)`, no strike. Fire Ball: option 10000012 (`0x98968c`); Ice Bolt:
  11000027 (`0xa7d8db`).
* `t == W`: **one missile** at `ahead(180)` along the heading (`+0x28`): option 10000010
  (`0x98968a`) / 10000040 (`0x9896a8`), facing chart from the heading, speed `+0x20`, height
  `+0x24`, box -50..+49, life **-1**, strike window 0..forever, nearest body only (`+0x98 = 0`),
  walls stop it and end it, ends on the tick it touches a body (`+0x1e8 = 1`), pierce = `+0x3a4`.
  Then `+0xc0 = 0` on the missile (light 0). Sound **0x13** (Fire Ball) / **0x5e** (Ice Bolt) on the
  start spot. Return 0.
* The owner for a player (kind 1) is read from the player manager at that tick; there is no map
  test here (Hell Fire has one).

### 2.4 `0x42b540` plasma (10003, table 205) - confirmed

Returns 1 until `t + 1 == W + 4 * N`. For `t >= W` and `(t - W) % 4 == 0` (strike k = 0, 1, ..):
* point `P = ahead(own spot +0x48, aim, k * 200 + 250)` (k = the work int `+0x2b8`);
  the free-box test with box (-100, -100, 100, 100) at `P`; a blocked box sets the sticky stop
  flag `+0x298`.
* If not stopped: option 10000030 (`0x98969e`) with animation `rand() % 4` (Microsoft `rand`,
  the signed-remainder form), box -100..+100, strike window 0..0 (the first tick), every body;
  option 10000031 (`0x98969f`) and 10000032 (`0x9896a0`) as pure graphics (no strike);
  `+0xc0 = 0` on 10000032; sound **0x15** at `P`.
* `k` goes up on every strike tick, stopped or not.

### 2.5 `0x42cd70` ice_blast (10005) - confirmed

Its own clock; `W` is **not** read. `L` = frame count of chart 8 of animation 0 of option
10000051 (`0x9896b3`). The handler runs every tick:
* `t == 3`: the record's own spot (`+0x48/+0x4c`) := the owner spot now; option 10000051 at the
  spot, height 0, box point `(right+1, bottom+1)`, life `L`.
* `t == L`: option 10000050 (`0x9896b2`) at height 200.
* `t == L + 4`: the blow: option id -1, box = record box +-150, tick 0 only, every body; shake
  if the player is within 3000.
* `t == L + 15`: option 10000052 (`0x9896b4`) at height 200, `+0x80` flag in its struct.
* `L + 4 <= t <= L + 22` and `(t - L - 4) % 3 == 2`: sound **0x16** at the spot.
* returns 0 when `t + 1 == L + 22`.

### 2.6 `0x42d380` chill_effect (record kinds 21015..21018; arg = 0..3) - confirmed

The ice on a body (`0x5217 + rand % 4` is chosen by the hit routines `0x443cb0`, `0x459690`).
* `t == 0`: option 11000028 (`0xa7d8dc`) at the source's spot, **rides its owner**
  (`+0x9c = 1`), life = chart length; then option `11000029 + arg` (`0xa7d8dd + arg`) with life =
  the record's `+0x44` (the stagger time), same placement.
* `t == max(W - 1, 0)`: option 11000033 (`0xa7d8e1`) at the source, riding, then return 0.
  Return 1 and `t++` before that.

### 2.7 `0x42d6e0` flame_strike (10011, table 204) - confirmed

* `t == 0`: flash 10000012 on the owner spot, as Fire Ball's.
* `t == W`: for i = 0..N-1: aim_i = aim - i * 6.283184 / N; start `ahead(180)`; option 10000010
  with **homing 1 and turn 20** (struct `+0x08 = 1`, `+0x0c = 0x14`), facing follows heading
  (`+0x30 = 1`), speed `+0x20`, height `+0x24`, box -80..+79, **life 90**, strike window
  0..forever, nearest body, ends on a touch, walls stop and end, pierce `+0x3a4`, target id
  `+0x1c` (so the orbs chase it; -1 flies straight), `+0xc0 = 0`. Sound **0x13** on the last
  start spot. Return 0.

### 2.8 `0x42db10` dread_deathscythe (10012, table 204) - confirmed (formula in formats.md)

* `t == 0`: flash 11000027 (`0xa7d8db`) on the owner spot; and N scythes 10000080 (`0x9896d0`)
  at `ahead(150)` on each fan angle, **standing** for the wait: life = `W`, box -50..+49, height
  `+0x24`, no strike, facing chart.
* fan: N == 1: the aim; else `span = N * 2.5132736 / T204[0][29]`, angle_i = `aim - span/2 +
  (span / N) * (1 - N%2) * 0.5 + i * span / (N - 1)`.
* `t == W`: N blades 10000081 (`0x9896d1`) at `ahead(180)` on each fan angle, speed `+0x20`,
  height `+0x24`, box -50..+49, life 90, strike window 0..forever, nearest body, ends on a touch
  and on walls, pierce `+0x3a4`, hit effect words 0x521d (21021) then 0x521e (21022) both with the
  blade's facing, `+0xc0 = 0`; sound **0x5e** on the last start. Return 0.

### 2.9 `0x42e240` lightning_storm (10013, table 204) - confirmed

Returns 1 until `t + 1 == W + 16`. For `t >= W` and `(t - W) % 4 == 0` (ring k = 0..3, k in the
work int `+0x2b8`), for each lane j = 0..N-1:
* point `P_j = ahead(own spot, aim + j * 6.283184 / N, k * 200 + 350)`; free-box test with
  (-100, -100, 100, 100); a blocked lane sets its own sticky stop flag (`+0x298 + 4j`).
* if the lane is open: bolt as in Plasma (10000030 with animation `rand() % 4`, strike on tick 0,
  10000031, 10000032, light on 10000032).
After all lanes: sound **0x15** at the position of the **last lane computed** (`P_{N-1}`, not
the centre), then `k++`.

### 2.10 `0x42e7e0` earth_spears (10010, table 206) - confirmed

Returns 1 until `t + 1 == W + 8 * N`. For `t >= W` and `(t - W) % 8 == 0`: `P = ahead(own spot,
aim, k * 300 + 250)`; free-box test with (-150, -150, 150, 150) at `P` (sticky stop `+0x298`); if
open: option 10000060 (`0x9896bc`) at `P`, box -150..+150, strike on tick 0, every body; sound
**0x16** at `P`; shake when the local player is within 3000. `k++` every strike tick.

### 2.11 `0x42eeb0` elemental_strike (10021, table 207) - confirmed

N = T207[0][level-1] (1, 3, 5). Work ints `+0x298..+0x397` are cleared on the first tick.
* `t == 0`: flash 11000210 (`0xa7d992`) on the owner spot.
* `t == W`: for i = 0..N-1: aim - i * 6.283184 / N, start `ahead(180)`, option 10000100
  (`0x9896e4`) with homing 1 and turn 20, speed `+0x20`, height `+0x24`, box -80..+79, **life =
  frame count of its chart 8**, frames a tick x 1000 = `speed * 1000 / 30` (struct `+0x70`),
  nearest body, ends on a touch, pierce `+0x3a4`; the handle goes to `+0x198 + 4i`; `+0xc0 = 0`.
  Sound **0x13** on the last start spot.
* `t > W`: for each orb i whose object is gone and whose stage is 0, stage = 1 (the orb's last
  spot stays in `+0x2c4 + 8i`, kept up to date while it lives).
* for every orb with stage s in 1..4 whose counter `(+0x318 + 4i) % 4 == 0`: option
  `{12000000, 11000033, 10000030, 10000060}[s - 1]` (`0xb71b00`, `0xa7d8e1`, `0x98969e`,
  `0x9896bc`) at the orb's last spot, box -240..+239, the **even stages (2, 4: ice, earth) strike
  on tick 0** with hit effect `{20000, 21013 (0x5215), 20005 (0x4e25), 21000}[s - 1]`, every
  body, `+0xc0 = 1` (light 1); stage 3 adds 10000031 and 10000032 as graphics; stage 4 adds the
  shake (within 3000) and sound **0x16**; every stage plays **0x13**; stage++. The counter
  increments every tick once the stage is non-zero.
* ends (returns 0) when every orb's stage is 5.

### 2.12 The inline kinds 10014 / 10016 and the spawn kinds (`0x429ec0`)

Already in `r3b-world-effects.md` section 6 (Medusa 10000070 at 180, Mud Javelin 10000110 then
10000111, the `0x42b860` table of option ids). Not re-read here.

---

## 3. The frame tick `0x41e4f0` (confirmed order; `this` = the Game object)

Runs on the DBF logic thread, once per 33 ms (about 30.3 a second, no catch-up, per the notes on
`RKC_DBFCONTROL`). Order:

1. `0x4275a0` the map slot BGM tick (clip 500 once when a track is set).
2. `DAT_0048d8cc != 0` (a scene change is pending): 1 becomes 2; return 0 (frame skipped).
3. `+0xa090 == 0` (no session): `0x41d970` game_start_session; return its result.
4. `+0xa980 == 0` clears `+0xa978`; `+0xa980 := 0`.
5. The four pending text boxes `+0xa6e0`, `+0xa6dc`, `+0xa6d4`, `+0xa6d8`: each non-zero id
   is removed from the window list (`0x457e60(id)`) and cleared.
6. `+0xa094 == 1` -> return 1 (do nothing more); `+0xa09c == 1` -> `0x4023d0(0, 0)` (title);
   `+0xa098 == 1` -> `0x4023d0(2, 0)` (restart the game state).
7. `DAT_00482774` (window active): `0x4562f0` input poll.
8. `+0xa0a4 += 1` (frame counter); `0x41c7b0` net pump: 0 -> return 0.
9. Local player `+0x43c == 2` -> return 1 (it is leaving).
10. The idle counter: when the two scroll target ints of the local player (`+0x3fc` -> x, y)
    equal the previous pair, `+0xa978 += 1`.
11. `DAT_0048d8d4` redraw state machine (windowed mode): 1 -> 2 (and, when `DAT_0048d8d8 == 1`, the
    counter `DAT_0048d8e0 := 0` and a repaint); in state 2 a repaint every 4th frame, the counter
    wrapping at 16; state 3 with `DAT_0048d8d8 == 1` -> -1; any state >= 0 returns 0.
12. Local player `+0x43c == 1` (a map change was asked): `0x41c9a0` announces it; return 1.
13. `+0xa92c := 0` if 1; the clear byte; `0x40ede0` rebuilds the pick list; the player's
    pressed-mouse flag `+0x1624` is cleared when `DAT_0048ce3c == 0`.
14. **`0x434d30` player_tick_all** (every active player on the local machine; single player: the
    local one).
15. `DAT_00482cd4 != -1` (a warp requested by the script or the net): the local player gets
    `+0x440 = DAT_00482cd4`, `+0x444 = DAT_00482cd8`, `+0x43c = 1`, `+0x454 = -1`; the flag
    resets.
16. A window with flag 0xc0000000 open and not (the answer box `DAT_0048ce10` with `DAT_0048d708
    == 1`): `0x4170f0` closes all windows.
17. The view: window mode (`0x416fb0`) 1 = left half open: view (0,0)..(319,411), scroll
    origin = player's pixel - (160, 240) and `+0xa008 = 0`; 0x10 = right half: view
    (320,0)..(639,411), origin - (160, 240), `+0xa008 = 320`; 0x11 both: no view; else view
    (0,0)..(639,411), origin - (320, 240). `0x412720` adds the shake offset; the
    scroll goes to the screen object (`0x4032a0`, `0x4576b0`, `0x4030b0`).
18. **`0x4274f0` world tick** (objects, effects, script) - unless `DAT_0048ce5c`, `DAT_0048ce60`
    and `DAT_0048d7e8` are all 0, in which case `0x40ee70` draws the name tag first.
19. The four portal slots `+0xa974 + 0x6c * i`: `0x4201b0` (draw and step) then `0x420970`
    (enter check).
20. If the player manager's local player `+0x43c != 2`: `0x4030f0` render_world; then, when
    `+0xa744 == 1`, view mode != 0x11, and `+0xa9f8 != 2000`: the **darkness pass** (an 8 bit
    640 x 420 DIB filled with Dark.njp part 0, part 3 around every local-map player slot, part
    `+0xc0 + 1` around every other shown object of the map with `+0xc0 != -1` (skipping class
    20000000 with `+0xd4 < 1` and class 40000000 with `+0xfc <= 0`), the palette ramp from `+0xa9f8`,
    queued on screen 0x12 with flags 0x1009, then the two work DIBs swap `+0xaaa4`).
21. `DAT_0048d70c == 1` (thumbnail capture) renders layers 0x14, 0x13, 0x12 into `DAT_0048d710`
    and sets it to 2 (only when the view mode is 0).
22. `0x417300` talk balloon, `0x4039f0` bar, `0x412220` new-mission banner, `0x404760` all
    windows, `0x41fe20` the falling-sprite list (confirmed: the rain of SETTINGRAIN, five `rand()` draws per streak), the
    network banner (`+0xa760` counter: the host address text drawn twice at y 5 and y 4, shadow
    and white), `0x457f60` window update (each window's per-tick), `0x434e30` player_after_tick_all.
23. `DAT_0048d71c == 1` (the screenshot key): renders the frame into a 640 x 480 x 24 DIB and
    writes `ScreenShot%08d.Bmp` for the first free index below 100000000.
24. `0x416bb0` pick box, `0x4087b0` cursor and drag, `0x412380` credits.
25. The explored mask: when the real pixel position of the player differs from
    `+0xa9a0/+0xa9a4`, `0x418370(mask, (x - 340) / 10, (y - 230) / 10, 68, 46)` clears that
    rectangle of the explored-map DIB (`DAT_0048d7b0`), then stores the position.
26. `DAT_0048d7e8 -= 1` when non-zero; `0x41f4d0` debug overlay; the first string packet of
    the Game object at (0, 0).

---

## 4. The portal slots (Transport spell) - `0x420020`, `0x4201b0`, `0x420970` (confirmed)

The Game object `+0xa974` is an array of **four 0x6c-byte portal records**, one per player
(`formats.md` "Transport's portal" describes them; the fields are in `r4-structs.md`).
* `0x420020(slot, owner, map, pos*)` portal_open: finds the map slot of `map`; its parent
  (`+0x60`, a town) must be loaded (loads it) and must differ from `map`; for the local owner
  the free-box test of -80..+79 at the spot must pass (else 0). Fills: owner, source map,
  source spot, destination = the parent, destination spot = the town's spawn entry `400 + owner`
  (`0x427930(parent, owner + 400)`: its `+8/+0xc`), `+0x20 = 0`, four ring records
  (alpha 300, grow 0, delay 0, 7, 14, 21), two flicker counters `rand() % 90 + 1`, `+0x64 = 1`,
  `+4 = 1`. Returns 1.
* `0x4201b0(slot, vsblock)` portal_tick: for each end that is on the local player's map: event
  0x4f on tick 0; each of the four rings whose delay has passed (`delay <= age`) is inserted as a
  map object (OPTION 10000020, `0x989694`, pattern k, status 0x90); the flare
  (chart 8 of animation 0) plays when its counter reaches 0 with sound 0x33 on frame 0, then waits
  `rand() % 60 + 30`; the owner's name is drawn above the end when the local scroll point is
  within 32 px. Each ring then loses 50 alpha (min 0) and gains 200 grow (max 1000) per tick.
  `+0x20 += 1` once per call.
* `0x420970(slot)` portal_enter_check: if the local player is not already changing map, and
  its box overlaps the source end's -50..+50 box, one-shot (flag `+0x64`): player `+0x440` =
  destination map, `+0x444 = 100` (entry group 100), `+0x43c = 1`, `+0x454 = owner`. On the
  destination end: `+0x440` = source map, `+0x444 = -1`, `+0x448/+0x44c` = the source spot (an exact
  spot), `+0x43c = 1`, `+0x454 = -1`; if the entering player is the owner, the portal closes
  (`+4 = 0`) and `+0x450 = 1` (arrived by its own portal), else `+0x450 = 0`.

---

## 5. Maps, scenarios and the player's entry

* `0x427b50` **map_load_mct** (was catalogued "map free impl, not decompiled"; the decompile fails
  because of the 0xc5e4-byte stack frame, `__alloca_probe` at `0x467f60`; read with objdump).
  Loads `Scenario\<folder>\Scenario.Mct` into the map slot `this` (signature `MCED DATA v0000`,
  `0x4803d0`) and then `Scenario.Scs` through the slot's script object (`+0x54`, `0x47350c`). The
  file layout is the one in `formats.md` "Scenario map control": two 0x104-byte path strings (into
  `+0x24`, `+0x20`), ints `+0x60`, `+0x64`, `+0x1c`, a 0x100-byte string (`+0x28`), the script file, three
  id lists (counts `n0 n1 n2`, then `n * 4` bytes each; the slot's `+8` becomes `n0 + n1 + n2`
  and `+0xc`, `+0x10` get two arrays of that many dwords), then four object sections, each
  `count` followed by records (a header: id, model id, name length, name, 4 colour bytes, label
  y, x, y, rect[4], dir; then the section's tail, with the `char_header` layout as in formats.md):
  scenery objects (record tail read as one 0x34-byte block; **class 0, ids 10000000 + i**), NPCs
  (0x2c-byte tail; **class 10000000, ids 12000000 + i**), enemies (0x13c-byte tail; **class
  20000000, ids 14000000 + i**), then the extra **placed items** (class 30000000, ids
  18000000 + i): `0x462d30` makes the item from the record, `0x4663e0` sets its extras, and a kind-4
  item (coin stack) with count 0 gets a random count `rand() % (hi - lo + 1) + lo`
  (`0x466440`). Each object is built by `0x429dd0`-like `0x4298c0(class, id)` and its init call
  `0x453aa0`, the record body copied to object `+0x4c`. Returns 0 on any read error. The "extra"
  section is empty in the shipped files.
* `0x426200` **scenario_list_enter_map** (6 callers: portal, warp, script, load, host sync)
  `(list, player_index, map_number, entry, reset, pos*, entry_base)`: (1) loads the destination
  slot if not loaded (`0x426000`); (2) removes the player's landmines from the **old** map's
  effect list (`0x42fef0`); (3) `reset == 1`: `0x440c20(player)` and the player's counter `+0x15d8`
  += 1; (4) **same map** as the player's: the spot comes from `pos*` (`entry == -1`) or from the
  spawn point `entry_base + entry * 4` (`entry_base == -1` -> the player's own index `+4`): spot
  `+8/+0xc`, facing `+4` -> player `+0x31c`; then resets `+0x460`, `0x44e960(player, 1)`,
  `+0x1248 = -1`, `+0x1588 = 0`, puts the **companion** (object `16000000 + index`) 200 units away at
  facing - 2.0943946666666666 (`0x4751e0`) rad (and resets it with `0x45f4f0` unless its state
  is 6), and clears the player's state fields (`+0x2dc = 0`, `+0x314 = 1`, `+0x318 = 0`, `+0x308 = 0`);
  for the local player it also closes all windows, resets the shake, clears the screen
  and the falling sprites; (5) **another map**: first the explored mask of the old map is written
  (`0x4181d0`), and for the local player the posts `0x405`, `0x403`, and - when a map was loaded -
  **`0x44b580`, the full save writer, runs** (the save file is rewritten on every map change),
  it waits for the drawing flag, plays the new BGM (`0x4275e0`), then (single player) releases the
  old map's blocks, effect list, object list, free-checks every character the old map used
  against the new map's list (unloads patterns not shared), deletes the UPDIB pages 7000..8999,
  reads the new map (`ReadMapFile`, ground and object blocks 7000..), copies the status-1 objects
  into block 3 (shadow copies), loads each needed character, paints the first frame, and then
  places the player as in (4). Host and client branches differ only in who owns the slot.
* Map slot accessors: `0x427a70` set_scenario_number (+4), `0x427b20` get_loaded_flag (+0),
  `0x427b40` get_bgm_number (+0x1c). `0x427970(map, item, extra, id)` map_spawn_world_item:
  `0x466bc0(item list +0x4c, item)`, takes `id` (or `+0x14++` when -1), makes an object of class
  30000000 in the object list (`+0x30`) and calls its init (virtual +4) with `{item, extra}`;
  returns the id. `0x427a00(map, id, item_index)` map_remove_world_item: finds the object by id,
  frees it (`0x429be0`) and removes the item index from the item list (`0x466be0`); returns 1/0.
  `0x42ffd0` script_runner_ctor: zeroes the 0xd8-byte runner's first fields and allocates its
  0x44-byte block (a count of 16 and sixteen 4-byte string holders; `+0x34`).
* `0x4555e0` character_list_scan: lists the folders under `Character\OBJECT`, `PEOPLE`,
  `ENEMY` (node type `+0x24` = 0, 1, 2; anim block `+0x14` = 5000, 5004, .. counting on from one
  type to the next; `+0x10` = 2000, 2001, ..), `ITEM` (type 4, `+0x14` from 2000 step 4, `+0x10` from
  0x44c), `PARTNER` (type 3, 3000, 800), `Option` (type 5, 4000, 900); each node's folder name goes
  to `+8` (as an integer, `atoi`), its animation file is loaded (`0x455fe0`), a failure shows
  a message box, and the node is loaded for types 0..2 (and unloaded again for 3..5 by `0x456080`
  with 0).
* `0x4181d0` explored_mask_write: converts the mask holder's DIB (`this+8`) to 1 bpp and writes
  `Save\M_%08d_%02d.msk` named from `this+4`; the first byte is replaced by the 8-bit sum of all
  bytes (1 when the sum is 0) while the file is written, then restored.

---

## 6. Network senders and dispatchers (rows 0x418430..0x41c4e0) - confirmed shapes

Three packet lines exist (reliable 0x10/0x20/0x30 sizes: the `SetSendPacket(channel, size,
info id, data, ...)` calls). Info ids: 4/5/0xb/0xc/0xe/0xf/0x12/0x13/0x14..0x1f/0x21/0x23/0x24
client side line 1; 7/8/9/0xd/0xf/0x10/0x11 line 2.
* `0x418430` net_client_dispatch (line 1): 4 -> `0x418640`, 5 -> `0x418750`, 0xb -> `0x418a80`,
  0xc -> `0x418b00`, 0xe -> `0x418e20`, 0xf -> `0x418ea0`, 0x12 -> `0x419ad0`, 0x13 -> `0x419bb0`,
  0x14..0x1f and 0x23 -> `0x4190b0`, 0x21 -> `0x418fb0`, 0x24 -> `0x418880`.
* `0x418550` net_client_dispatch_b (line 2): 7 -> `0x418830`, 8 -> `0x418900`, 9 -> `0x4189b0`,
  0xd -> `0x418d40`, 0xf -> `0x418ea0`, 0x10 -> `0x418f70`, 0x11 -> `0x418d80`.
* `0x419da0` net_host_dispatch (line 1): 0xb -> `0x41aa80`, 0xc -> `0x41ab20`, 0xe -> `0x41ad70`,
  0x12 -> `0x41bfa0`, 0x13 -> `0x41c300`, 0x22 -> `0x41bf00`.
* `0x419e70` net_host_dispatch_b (line 2): 7 -> `0x41a720`, 8 -> `0x41a810`, 9 -> `0x41a8f0`,
  0xd -> `0x41ac90`, 0x10 -> `0x41aed0`, 0x11 -> `0x41c590`.
* Senders: `0x419b70(data)` net_client_send_info12 (size 0x20, id 0x12, only if the local player
  exists); `0x41c250(data)` net_server_send_info12 (size 0x20) to every other player (slots 1..)
  that is a human (`+0x2d8 == 1`) and whose map (`+0x458` number) equals the packet's first int;
  `0x41c4e0(data)` the same for id 0x13 (size 0x30); `0x419050(a, b, c, d)` net_client_send_info22
  (size 0x10, id 0x22, mode 2 only); `0x41be40(map, who, value)` net_server_send_info21 (size 0xc,
  id 0x21) to every human player 1..3 on `map` (all of them when `who < 0`).
* `0x41bf00` net_host_recv_info22(packet): checks that the sender (`data[1]`) is a human whose map
  equals `data[0]`, then `data[2] == 0` -> `0x4308c0(flag table of the map, player, data[3])`
  (set a script flag) and `data[2] == 6` -> `0x4309f0(...)` (clear/other flag op).
* `0x419b70`, `0x41c250` etc. do nothing in single player.

---

## 7. Title, save list and the thin UI rows

(Layout of the title object: `r3b-world-effects.md` section 3.) New names, all confirmed unless marked:

| addr | name | what |
|---|---|---|
| `0x420b50` | title_load_assets | reads `System\Title\Pattern\Title.njp` into UPDIB 4 and ten `Smoke%02d.Njp` (UPDIB 5, 7, .. 23) with `Smoke%02d.Caf` into char anim blocks 0..9; 0 on any failure |
| `0x420c40` | title_init | UPDIB host, shadow flag 1, char anim index 10, the 640 x 480 clip, loads the title assets (`0x420b50`), allocates **57 (0x39) key entries** from the dwords `0x47fca4..0x47fd88`, `+0 = 0x14` (fade counter), `+8 = 1` if any `Save\*.Ssv` exists, `+0xc` = the save scan result, ten random smoke phases `rand() % 90`, plays `System\Title\Music\BGM00.Voc` into clip 500 |
| `0x420df0` | title_free | clears the screen, releases UPDIB 4 and the ten smoke pages and char anims |
| `0x421920` | select_load_assets | `System\Select\Pattern\Select.njp` into UPDIB 4 |
| `0x421bf0` | select_free | frees `+0x30`, releases voc clip 500, clears the screen, releases UPDIB 4 |
| `0x4239b0` | save_list_scan | frees the old list, then for slots 0..5 opens `Save\%04d.Ssv`, reads the 0x10 + 0x160-byte header into a new 0x16c-byte node, loads `Save\%04d.Bmp` as its thumbnail (+4) and appends the node (list head `*list`, next at `+0x168`) |
| `0x423b60` | save_list_delete | deletes `Save\%04d.Ssv` (the node's path), then the same name with the last 4 characters replaced by the thumbnail extension, unlinks the node and frees it; returns the DeleteFile result |
| `0x423ca0` | title_page0_tick | the title's first page, the top menu (confirmed at `0x423ca0`: the box x 393..465, y 451..462 sets phase 1000, the quit icon box x 576..632, y 8..19 or ESC sets 2000, both play clip 0x37 and also free the pending list `+0x34`): `+0xc` is a phase counter (0 idle, 1000..1999 and 2000..2999 two exits that count up, 1022 (0x3fe) -> `0x4023d0(0, 0)`, 2022 (0x7e6) -> posts WM `0x406`); two columns with hit boxes x 168..302 and x 390..489, y 107..378, and UP/DOWN/LEFT/RIGHT/ESC/RETURN (input slots 4..7, 0, 9, 10) moving `+0x48`; sounds 0x3a (move), 0x37 (click); brightness `+4` eases by `(5 - n % 1000) * 1000 / 15` |
| `0x424d80` | title_exit_page_tick | the "10" page: UP/DOWN move `+0x48` (0..2), the YES box x 219..420 y 208..219 (`+0x28 = 0xb` back to the buttons), the second box y 242..253; sound 0x3a / 0x37 |
| `0x425830` | title_network_page_tick | the "0xc" page: the address text box (`0x457630` text), a confirm box x 369..406 y 276..288 writes `%d.%d.%d.%d` into `+0x2c`, `+0x28 = 0x14` (enter game), sound 0x38; a cancel box x 233..306 y 276..288 |
| `0x422e30` | title_load_page_tick | the character list: up/down/left/right over the 6 slots, delete (DELETE key, `0x4228b0`), card draw `0x421e10`, RETURN/click starts the game with sound 0x37 |
| `0x421e10` | title_draw_save_card | draws one slot: "No Data", or Level, class (Hunter, Warrior, Witch/Wizard, Mercenary by the saved class and sex), Name, Strength etc. lines and the thumbnail |
| `0x4228b0` | title_delete_confirm_tick | the delete box: "No.%d  %s", "Are you sure you want to delete this saved data?", YES = `0x423b60`, NO/ESC close; sounds 0x3a, 0x37 |
| `0x41fff0` | text_color_set | stores three bytes at `+10`, `+9`, `+8` (parameters in that order); confirmed: SETTINGRAIN's r, g, b (its only caller is the script command, `0x430f80`) |
| `0x457fa0` | window_choice_input | window `+0x10` open: no choices -> a left click confirms (`*(+0x20) = -1`, closes by id `+0x14`), a right click cancels; with choices: hover finds the choice (`0x457bb0(x, y, +0x18)`), a left click plays clip **0x39**, stores its index in `*(+0x20)` and closes; a right click stores `+0x24` when it is not -1 |

---

## 8. Item rows

* `0x465730`, `0x466570`, `0x467310` item_kind2/kind1/kind0_roll_or_import(`this`, `src`): with
  `src == 0` **roll a new item**: for the 39 attribute triples `{min, max, chance%}` (12 bytes each,
  at `+0x94` / `+0xec` / `+0x114`) and the 8 elemental triples (`+0x268` / `+0x2c0` / `+0x2e8`):
  `rand() % 100 < chance` -> `min + rand() % (max - min + 1)` (kind 0, weapons: no second
  `rand` when `max == min`), else 0; then the item's `+0x1c` = 0 (and, kinds 1 and 0, `+0xbc = +0xb8`,
  the durability, and `+0x320` / `+0x348` = -1). With `src != 0` **import a saved item**: the
  template (`0x462b60(factory, kind, number)`) clamps each saved value to its `[min, max]` (the
  eight element values from `+0x9c` of the save), the attribute at index 16 (`0x10`) is the
  template's own value, durability = the saved one capped at the template's `+0xb8`, `+0x1c` and
  `+0x320` / `+0x348` copied from the save record. Returns 1.
* `0x466810` item_kind1_copy(`this`, `other`): base strings (`0x465ad0`), ten dwords at `+0x90`,
  `+0xb8`, `+0xc0`, `+0xc4`, `+0xe8`, the 39 + 8 triples, `+0x50..+0x58`, `+0x320`.
* `0x466110` item_clip_for(`action`): returns a sound clip number: action 0, 1 (pick up / put
  down): `0x30` when the item's `+0x28` is below 60 else `0x2f` (coin stacks with `+0x14 == 0`:
  `0x55`); action 2: 0xf (coin stack `0x55`); action 3: `0x5d` for kind 2 else `0x31`; action
  4: `(+0x28 > 59) + 1` (the swing sound clip 1 or 2; confirmed at the callers: the player's attack-animation tick calls `0x4456d0(clip)` = play that clip at the player's spot, clip 1 when no weapon is held, and no sound at all when this returns -1); kind 2 always `0x5d` for actions 0..2. Called from the player's attack state (action 4)
  and the inventory clicks (0, 1, 3).
* `0x466f80` item_grid_find_free(`grid`, w, h, iw, ih, out*, by_column, start*): finds the first
  free `iw` x `ih` rectangle in a `w` x `h` grid (cells tested by `0x466b60`); row-major when
  `by_column == 0` (y outer, x inner), column-major otherwise; the scan starts at `start*` (negative
  components count as 0); writes the top-left to `out*`, returns 1/0.

---

## 9. The thin rows (accessors, destructors, list helpers) - read in full, confirmed

All of these are 8..40 instruction functions. Facts they show, by family (struct offsets are
also in `r4-structs.md`):

* **Message log** (`0x4532a0..0x4534b0`): the header `+0 period`, `+4 capacity (400)`, `+8`
  first argument of init, `+0xc` head, `+0x10` third argument of init; a **line node** is 0x14
  bytes: `+0 age` (`0x453330` adds 1), `+4 length`, `+8 text` (a `GlobalAlloc` copy, set by
  `0x4532b0`, freed by `0x4532a0` / `0x453300`), `+0xc colour` (`0x453340` copies one dword),
  `+0x10 next`. `0x453390(index)` inserts a new node at an index (0 = head), `0x453420(index)`
  unlinks and frees one (returns 1, 0 when empty), `0x453470` get, `0x453490` count, `0x4534b0`
  / `0x453380` remove from the head until empty.
* **Player manager** (12 bytes: `+0` count, `+4` array of player pointers, `+8` local index;
  `0x434a90` / `0x434a80` free every player with `0x440b20` and set count 0, local index -1);
  `0x434c10(manager, object block, index)` deletes the player's screen object (`+0x374`) from the
  object block when the player is a human (`+0x2d8 == 1`); `0x4452b0` stores the player's map
  slot at `+0x458`; `0x439120` / `0x439130` are states 0x14 (bowgun) / 0x13 (bow) calling the
  shared bolt state `0x437fe0`.
* **Window release handlers** (`0x44a8c0..0x44ade0`; the pointer is `+0x3fc` of the player,
  x then y): STATUS (`DAT_0048ce38`), the warp gate list (`0x48ce50`) and window `0x48ce64` close
  when the pointer is left of x 320 and above y 412; the ESC window (`0x48ce5c`) and the producers
  window (`0x48ce60`, also `0x410360(0x482df4)`) when above y 412. `0x44a8f0` clears a quick slot
  when the MAGIC window (`0x48ce40`) is open and a click lands on a 32-wide cell from x 29 at
  y 356..387 (the eight cells at `DAT_0048d508`). `0x44a9b0` is true on the bar area
  (x 589..639, y 402..413) or below y 411.
* **Character list** (`0x455e60..0x456270`): a node is 0x2c bytes: `+0` folder path (alloc),
  `+4` loaded, `+8` number, `+0x10` anim block, `+0x14..+0x20` four UPDIB pages (the `+0x14`,
  `+0x18`, `+0x1c`, `+0x20` of a type-0..2 node are 5000 + 4k + 0..3), `+0x24` type, `+0x28`
  next; `0x455f50` init (all -1), `0x455ee0(type, number)` find (22 callers), `0x455e60` append
  at the tail, `0x455f10` free all, `0x455f90` / `0x455f80` free a node. `0x455fe0` stores the
  folder and loads `<folder>\Animation.Caf` into the node's anim (returns 0 when missing);
  `0x456080(node, 1)` loads `Animation.Caf` or the patterns, `0x456180(node, 0)` deletes the four
  UPDIB pages of a node of type 0, 1, 2 (types 3, 4, 5 are never unloaded); `0x456220` /
  `0x458820` / `0x458850` / `0x457a30` are field setters (offsets 8, 8, 0xc, 0x10).
* **Cell block** (`0x456240..0x456410`): count `+0`, array `+4` of 0x1c-byte cells; init sets
  four ints to -1; `0x456410(i)` is bounds-checked (0 outside). It backs the 57-key input table.
* **Window and list of windows** (`0x456460..0x457f60`, `0x4587d0`): a window has `+4` id, `+8`
  flags (0x201 = a balloon, `0xc0000000` = modal), `+0x10..+0x1c` rectangle, `+0x3c` string
  list, `+0x40` font, `+0x44` / `+0x48` caret column / row, `+0x50` next (`+0x14 * 4` in the
  decompile); `0x456500` resets fields (colour bytes `0xe0` at `+0x25`, `+0x26`); `0x457590`
  posts WM `0x401` with the caret pixel; `0x4575f0` anchors a balloon at `(x - w / 2 - 12,
  y - h + 16)`; `0x457630` adds a line and returns its length; `0x457660` sets the first line;
  `0x457690` / `0x4576b0` get / set the rectangle. The window list (`+4` head, `+0x1c` choice
  list): `0x457e60(id)` remove (13 callers), `0x457f10(id)` find, `0x457d10` delete all,
  `0x457ce0` destructor, `0x457f60` per-tick update of each window, `0x4587d0` true when a
  modal window exists. All take the global lock `0x482770`.
* **String list / choice list** (`0x4576e0..0x457b90`): a string node is 12 bytes (`+0`
  length, `+4` text, `+8` next), insert / remove / get / count / clear by index; a choice node
  is 0x14 bytes (`+4`, `+8` position, `+0x10` next; the init colours `0xc0`, `0x80`, `0x80`,
  `0x80`), `0x457b60(x, y)` finds the choice at a position.
* **Object classes' destructors** (`0x4539b0`, `0x4539d0`, `0x4539e0`, `0x4588e0`, `0x458900`,
  `0x458eb0`, `0x45d0a0`, `0x45d0c0`, `0x45dcd0`, `0x45f470`, `0x45f490`): the base object
  frees its tint buffers (`+0x30`, `+0x3c`, `+0x40`, `+0x44`, ..) and each class resets its vtable
  (`0x476d30` object, `0x476d70` talk object, `0x476dc0` world item, `0x476e38` companion);
  the deleting forms free `this` when bit 0 of the argument is set. `0x458da0` copies a linked
  map object's spot (`+0xcc`) into the object's `+0x18/+0x1c` and clears `+8`.
* **Item classes**: base ctor `0x4659e0` (vtable `0x476e64`, tints at `+0x50..` = 1000), the
  per-kind vtables `0x476e60` (kind 2), `0x476e68` (1), `0x476e6c` (3), `0x476e70` (4),
  `0x476e74` (0); each destructor ends in `0x465a90` -> `0x465aa0` which frees the two name
  strings at `+4` and `+8`. `0x465e60(kind, sub, number)`
  matches `+0xc`, `+0x10`, `+0x14` (-1 = any). Exports `0x4658a0` (kind 2), `0x466720` (1),
  `0x4674d0` (0): copy the first dword of each of the 39 attribute triples to `out[0..38]` and
  of the 8 element triples after them, return 1 (1 and nothing when `out` is null).
  `0x466a90` reads a coin stack's count (`+0x40`). Item lists (a singly linked list through
  `+0x8c`): `0x466ac0` / `0x466ab0` free all, `0x466cb0` get, `0x466d50` count,
  `0x466cd0` the **fullest** coin stack that is not full (kind 4, number 0, count != 10000),
  `0x466d10` the **emptiest** coin stack (kind 4, number 0, count < 10001), `0x467110` returns 1
  when **some** item has flag `0x427b40` (+0x1c) equal to 0 and 0 when all are non-zero or the
  list is empty (the catalog said "every item"; confirmed: the flag is the item's `+0x1c` identified flag and the caller is script op 55 CHECKUNOPINIONITEM, so this is "any item is unidentified"). Field getters: `0x4663b0` (`+0x48` address), `0x466400` (`+0x50`),
  `0x466410` (`+0x58`: the map's text/flag holder), `0x466420` (`+0x5c`: the effect list),
  `0x466430` (`+0x60`: parent id), `0x466450` (`+0x68`), `0x466470` (`+0x74`), `0x465990`
  (`+0x2c8`), `0x466940` / `0x466950` (`+0x320` get / set), `0x467810` (`+0x348` set),
  `0x467730` (`+0xc4`), `0x467750` (`+0xc8 + 4i`), `0x4677b0` (`+0xf0` address), `0x4677c0` /
  `0x4677d0` / `0x4677e0` / `0x4677f0` (`+0xfc`, `+0x100`, `+0x104`, `+0x108`). They are the
  same machine code folded across the player, item and map classes, so one name serves several
  structs.
* `0x430090` script_runner_free_flags frees the three flag tables at runner `+0xc`, `+0x14`,
  `+0x1c` and zeroes them; `0x462a50` frees an item factory's five lists.
