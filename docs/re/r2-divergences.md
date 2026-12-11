# RE round 2: where OpenSF differs from the original (0x450000..0x467830)

> Partly fixed on master after this list was written: **7. Mine arming** (`31a4c72`: touches count from the child's tick 45, blast one tick later, expiry at 300). Check its age window `[+0x15c, +0x160]` against that.

Sorted by impact on play, highest first. Every entry: the original (address,
function), what OpenSF does (file:line, worktree of 2026-12-10, master
64b1a30), the impact. Details of the original are in `r2-enemies-objects.md`.
"Not checked" is stated where OpenSF's behaviour was not traced.

## 1. `[ENEMYDEAD]` and ELIV fire at the hit, not after the corpse (0x459690 / 0x45bec0)

**DONE** (re-read: `0x4309a0` runs the status-block type 4 sentence, i.e. `[ENEMYDEAD]`; `ELIVn` flips in the same `0x430750(id, 0)` call, so ELIV stays 1 until then, not 0 as the entry said). `game_corpse_tick`, `sf_corpse_*`, test `--test-corpse`. The corpse fades (alpha), plays chart 8 when it has one, effect 21010 on the first tick. The loot, experience and the death cry stay at the hit (a tick early at most).

* Original: the killing hit starts the death state (11). The corpse plays the
  death animation (anim 3), then fades over 120 ticks; **the scenario is told of
  the death only when the counter reaches `anim length + 119`** (`0x430750(id,
  0)` then `0x4309a0(-1, id)`), about 4 seconds after the animation ends. The
  loot and gold are rolled on the first tick of the state, the experience at the
  hit (`0x4134a0`), the death cry at counter 1, effect 21010 on the body on the
  first tick.
* OpenSF: `game_strike_dmg_ex` (src/platform/sdl3/play_game.c:2234-2245) calls
  `game_enemy_killed` and `game_enemy_state(g, e, 1)` in the same tick as the
  hit; `game_enemy_state` (play_game.c:2205-2213) sets the dead flag and runs
  `[ENEMYDEAD]` at once. formats.md says "after the death animation plus 120
  ticks"; the code does not wait.
* Impact: high for scripted fights (bosses, Enemy Holes, spawners): doors open,
  sounds and `RESSURECT` loops start seconds early; `ELIV` reads 0 early so the
  goblin spawner may react while the corpse is still falling. Not checked: how
  `sfplay` draws the corpse (fade 120 ticks) and effect 21010.

## 2. The enemy blow needs the target in front of it (0x45a2f0, 0x453d50, 0x453fa0)

**DONE** (`sf_enemy_blow_target`, `sf_blow_sector`, test `--test-sector`).

* Original: at the strike frame the enemy searches the player with `0x453d50`:
  nearest player within `range[slot]` whose octant from the enemy is its facing
  or facing +-1 (mod 8); and the companion with `0x453fa0`: **exactly** the
  facing octant. The facing was set when the attack began (toward the nearest
  target within `[0, range]`) and **does not follow the target during the
  animation**. No hit if nobody is in the sector. (Answers the open question:
  the facing is required.)
* OpenSF: `enemy_tick` (play_game.c:2036-2053): `gap <= range[slot]` only;
  `e->dir` is set once at the start of the attack (play_game.c:2146, 2157-2158)
  but never tested at the blow.
* Impact: high. A player who steps out of the 3-octant sector (about 135
  degrees) during the wind-up takes no damage; an attack on a target that
  moved behind it misses completely. OpenSF is much more generous.

## 3. Enemies prefer players over the companion (0x4593f0, 0x459500)

**DONE** (`enemy_tick` no longer swaps the target; the companion is only found by the blow search of item 2).

* Original: every "who is my target" search (chooser distance conditions, the
  retreat/approach target, the spell target, the facing at the start of a
  melee blow) takes the nearest living **player** at any distance; the companion
  is considered only when no player qualifies, and the INACTIVE (passive)
  companion is skipped. The companion is otherwise hit only incidentally: by the
  blow search when it stands in the exact facing octant and no player does, by
  area shots, spells and traps (`0x45e1e0`).
* OpenSF: `enemy_tick` (play_game.c:1974-1983) swaps the target to the
  companion whenever it is nearer than the player, and then the enemy approaches
  and attacks the companion.
* Impact: high on balance. In the original the dog does not draw aggro by
  standing nearer; OpenSF's companion tanks the enemies it stands next to and
  dies more often (900-tick KO).

## 4. Fixed-damage attacks (word 0x25 = 1) (0x412a40 via 0x459690)

**CORRECTED 2026-12-10**: the enemy's own blow, missile and spell records set word `0x25` to 0 explicitly (`0x45a2f0`, `0x45ac90`), so no enemy attack is fixed. The creators that set it to 1 (found by scanning every attack-record builder): the player's hurt routine `0x443cb0` (the reflected hit, player side, not in this round); the companion's blow and dash (`0x45fff0`, `0x460420`) set it to 0. So nothing in this round's range is fixed damage: item 4 needs no code here. `0x417180` sets "word 0x25 = 1" on the *option creation* record (a different struct whose attack record sits at word 41 of it), not on an attack.

* Original: an attack record whose word `0x25` is 1 deals its word 4 (attack
  power) as damage, with no rand, no defense, no elemental factor.
* OpenSF: not modelled (also noted in formats.md); all hits go through the
  normal roll.
* Impact: none in this round (confirmed 2026-12-11): the only builder that sets the word is the player's reflect in `0x443cb0` (damage taken x reflect percent / 100 onto a melee attacker, see r2-enemies-objects.md); no spell, trap, mine or enemy sets it.

## 5. Wander rectangle is anchored where the wander begins (0x45c3c0)

**DONE** (`enemy_t.wander_x/y`, set when a wander starts and the previous action was not a wander: `0x45c3c0` only re-anchors when `+0x1fc != 1`, so a wander that follows a wander, or a stagger, keeps its anchor).

* Original: on entering action 1 the rect is words 2..5 of the stat block
  **plus the enemy's position at that moment**, a random point in it is picked at
  the start of each walk cycle (`param[4]` walk ticks, then `param[5]` pause).
  Because the rect re-anchors on every new wander action, an enemy drifts away
  from its spawn point in a random walk; only the "player far away: walk home"
  rule (and action 11) brings it back.
* OpenSF: `enemy_tick` (play_game.c:2128-2146) picks `home + rect` every cycle,
  so wandering enemies stay inside a fixed box around the spawn.
* Impact: medium. Different patrol behaviour; enemies in the original wander
  farther and meet the player at odd places. Measured 2026-12-11: all 61 shipped `Control.aid` lists that contain wander also contain an approach entry, and the engine itself adds the walk-home action 11 (never in the data); the wander code has no bound of its own, so the drift is only cut by those interruptions.

## 6. Approach and retreat jitter (params 7, 8 of `Control.aid`) (0x454310)

**DONE** (`sf_walker_goal` in src/core/aid.c, test `--test-walker`). Detail found on re-reading: the roll also happens whenever the walker has reached its last goal, and the companion retreat mode (2) always returns "arrived" (never relevant: players come first).

* Original: while approaching or retreating, every `param[7]` ticks the walker
  rolls `rand % 100 < param[8]` and then aims at a point rotated by a random
  angle in **-60..+60 degrees** from the straight line to the target; between
  rolls it keeps its last goal. This makes enemies zigzag and circle.
* OpenSF: approach and retreat walk straight at/away from the target
  (play_game.c:2118-2127); `SF_AIP_*` (src/core/aid.h:46-51) names only params
  0..5.
* Impact: medium (feel and difficulty: enemies are easier to hit and to kite).

## 7. Run animation of walking enemies (0x45b7c0)

**DONE** (`E_ANIM_RUN` when the entry's `param[6]` is set; wander, approach and retreat all use it when their entry has it; the walk home keeps anim 1).

* Original: the walk state draws anim 1, **or anim 9 (run) when the current
  `Control.aid` entry's `param[6]` is non-zero**. The frame step uses the walk
  speed index, the facing comes from the walker's slide direction.
* OpenSF: always `E_ANIM_WALK` (play_game.c:2162-2166, play.h:88-92).
* Impact: low to medium; visual only, affects enemies whose list uses param 6.

## 8. The landmine's arming window and trigger (0x45e1e0; creator 0x42bd40 is outside this round)

**DONE / CHECKED against master `31a4c72`** (2026-12-10): the option tick tests `[+0x15c, +0x160]` against the age *before* the increment (`+0xc8`, first tick = age 0) and treats start -1 as "never". `0x42bd40` builds the child with start `0x2d` (45) and end -1 (open) for the local player's mine, and -1/-1 for a mine owned by another player (network only). That is what master does (`sf_mine_can_strike` = age >= 45 on the pre-increment age, blast one tick later, 300-tick life); now written as `sf_mine_window`. The entry text below describes the code before that fix.

* Original: the option object tests touches only while its age is in
  `[+0x15c, +0x160]` (`+0x160 == -1` = open end). The mine is an ordinary
  option object with target flags (enemies), "one shot" `+0x2b8`, and a judgement
  box set by its creator; it is never "triggered" by anything but the object
  tick's box test against enemies with HP > 0 and `+0x34c == 0`. The static
  pattern is drawn from `+0x128 < 0` with pattern index `+0x144`; no code in the
  tick switches the pattern at the arming age. What kind of object `0x3e9` the
  blast is, and whether the end of life itself explodes, belongs to the creator
  (settled 2026-12-11: the creator `0x42bd40` builds the child with window 45..open and blasts when the child is gone; see the DONE note above).
* OpenSF: `src/platform/sdl3/play_game.c:2837-2860`: the first enemy box inside
  +-150 triggers it **at any age** (only the beep waits for age 40), and it also
  blasts when its life runs out (`life <= 1`).
* Impact: medium. A mine laid under an enemy detonates at once in OpenSF; in the
  original it is inert until the window opens at age 45 (confirmed 2026-12-11, `0x42bd40`; the beep and the pattern change come at 40). The blast also happens when the child's 300-tick life runs out: the mine blasts whenever its child is gone, whatever ended it.

## 9. The companion's blow: facing octant, sound, reach (0x45fff0)

**DONE except the drawing of the miss effect** (`partner_blow_target`, `sf_blow_sector`, clip 0x2c on a hit only, the 0x13/0x17 removed; the miss does nothing visible yet: effect 20012 is `OPTION 11000011`, a static `Pattern.Njp` text with its own rising handler in `0x429ec0` case `0x4e2c`, not ported). Test: `--test-sector`.

* Original: on cell 0x40 the target is `0x453fa0(2, +0xf4 = 159, 1)`: the
  nearest enemy within gap 159 **in exactly the companion's facing octant** and
  with bit 31 set; a miss plays the miss effect `0x417a60`; a hit plays clip
  **0x2c**; cell 0x400 plays clip 0x5f.
* OpenSF: `src/platform/sdl3/play_game.c:3560-3582` hits `pt->ai.target` if the
  gap is within `SF_PT_ATK_REACH`, else the nearest enemy in reach; no facing
  test. `partner_strike_enemy` (play_game.c:3224-3237) plays `0x17` or `0x13`
  at the target, not `0x2c`; and no miss effect.
* Impact: low-medium. The companion in OpenSF can hit enemies it is not looking
  at; sounds differ. (The facing is set by the combat order, so most blows land
  anyway.)

## 10. Companion auto-engage filter (0x453e50 + 0x4541c0)

**DONE** (`enemy_shown_or_mean`; the fallback of a missing net entry is the character record's initial SHOW/MEAN, and the original gives a missing entry -1, which passes).

* Original: the nearest enemy within 1200 with HP > 0 that passes the SHOW /
  MEAN test: it is skipped only when both screen-object entries
  (`100000000 + id` and `300000000 + id`) exist and hold 0. (The helper returns
  -1 for a missing entry and callers test `!= 0`.)
* OpenSF: `pt_host_find_nearest_enemy` (play_game.c:3192-3208): any active
  non-dead enemy. The SHOW/MEAN state the scripts set (SETINACTIVE-like
  hiding) is not consulted.
* Impact: low: the companion may attack scripted/hidden enemies (e.g. Enemy
  Hole pieces before they show). Everything else of the test (1200 both
  ways, 1500 break-off, 5-tick wait) matches `src/core/partner_ai.c:242-292`.

## 11. Gold drop position and loot position (0x45a030, 0x45a000)

**DONE** (`game_enemy_killed`: position `(x + box right, y + box bottom + 100)`; the bonus was a literal 0 in OpenSF and is now the worn items' option 26, as `0x44f8b0` sums it; the formula itself was right). Test `--test-loot`.

* Original: gold appears at `(x + box_right, y + box_bottom + 100)` of the
  enemy; the table loot at the corpse position (`0x417550`); gold amount
  `(rand % (max - min + 1) + min) * (100 + gold bonus) / 100`, min 1, and
  only if `rand % 100 < chance`.
* OpenSF: gold at `(x + 60, y + 60)` (play_game.c:2194-2197); amount rule as
  `sf_combat_gold_drop` (not re-checked against the formula here).
* Impact: low (placement of the coin).

## 12. Enemy ice/stone mark side effects and extra effects (0x459690)

**PARTLY DONE**: the 20 % extra spark (`game_extra_spark`, word 0x48 per attack kind, test `--test-loot`) is in. **The 5x blood burst 20013 + sound 0x3d is not**: only attacks with word `0x27` != 0 trigger it, and the only builders that set it do so from `0x44f990`, the option 24/25 absorption roll of the player's weapon blows (`0x435e60`, `0x437fe0`, `0x438a90`, `0x439140`); no enemy, companion, mine or spell sets it. Absorption is not implemented in OpenSF (player/items round), so there is nothing to trigger it; when it is, call a blood burst from the hit (effect 20013 = `OPTION 11000012`, own handler `0x429ec0` case `0x4e2d`).

* Original: on a staggering hit the attack's words add: five blood effects
  20013 around the body (word 0x27), 20 % extra spark 21011/21012 (word 0x48),
  second effect (word 0x4a), the weapon's on-hit effect (word 0x49); ice
  effects 21015..21018 for the stagger time and sound 0x77.
* OpenSF: partial (`game_weapon_fx`, `game_chill`, play_game.c:2281...); the
  blood burst (20013 x5, sound 0x3d) and the 20 % spark were not found.
* Impact: low (visual). Not checked line by line.

## 13. Enemy spawn phase, event 11/12/14/15 chain (0x458de0, 0x45c350..0x45c780)

* Original: waits and walks raise events 11, 12, 14, 15 each tick while their
  timer is below `param[1]`; action 8 does nothing; the walk-home action (11)
  walks at `list.walk_speed` for 90 ticks then raises event 0. A new enemy
  starts with `+0x298 = rand % 120` (confirmed 2026-12-11: the phase of the 120-tick network position sync `0x45cd80`).
* OpenSF: `sf_ai_think` (src/core/aid.c) already mirrors the event chain
  (docs); the `+0x298` phase is only used by the network sync (settled above; the `rand()` draw is kept).
* Impact: negligible.

## Open questions settled

* **Enemy must face the target:** yes, 8-way, +-1 octant for players, exact for
  the companion (item 2).
* **Attack word 0x25 = 1:** fixed damage = attack power (item 4).
* **Mine arming:** an age window on the object tick (item 8); the pattern/palette
  change is not in the tick.
* **Companion run animation 2:** the original really draws anim 2 for state 4
  (run) in the follow/return case: it runs at gap >= 600 (walk, anim 1, for
  160..599). The streak is part of sheet 2 (`r2-enemies-objects.md`, "Which
  animation sheet").
* **Companion auto-engage 0x4541c0:** see item 10; the test is "SHOW (index 0)
  or MEAN (index 1) entry missing or non-zero".

## Open questions left

* `0x467590` is the copy of a weapon template into a new item (settled 2026-12-11: its only caller
  is the item factory `0x462d30` case 0, and formats.md no longer calls it the Mct copy). The
  getters `0x467780/0x467790` are identical code folded across classes, so they also serve the
  scenery's `+0xe8/+0xec`.
* The dash and explosion bodies (`0x460a00`, `0x461c40`) were not re-derived.
* `0x45e1e0` target flag bit 3 (people): checked 2026-12-11 over all 49 call sites of the effect creator `0x42fdc0` (its 4th argument is the target flags): the literals are 0, 1, 4, 0x13 and 0x14, the registers resolve to 0, 1 or 0x13, none has bit 3. The sites at `0x433316` and `0x4334c3` take it from variables (script operands, not followed), so only scenario data can make a people shot - still open (data). The ids `+0x2cc..` are only written by the option object's own tick (settled: the constructor fills 500 words with -1).

* **Dropped items (0x458930) DONE 2026-12-10:** the class that draws a dropped item is the ground-item object (node type 3), not `0x45d620` (stateful scenery). Animation `ground_pat`, chart 8, frame 0, the item tint, the two-bounce fall with its landing clip; the rarity 3 halo is not done. Hook: `--crop-drops T`.

* **Enemy attack/spell frame step DONE 2026-12-11 (confirmed, 0x45a2f0 / 0x45ac90):** the frame is `ftol(ticks * speed)` with the speed a double (not a running float sum, which drifted by one frame for speeds 0.3, 0.4, 0.6, 0.8); cells are scanned only while the frame is inside the chart, the frame is then held at the last one and reaching it ends the state; a spell entry sets facing and angle `+0x260` from the nearest target and the cast uses that angle; a cast raises no event 17 (only the end raises `slot + 5`); only Earth Spears draws a random hit effect for an enemy cast. The spawn phase `+0x298 = rand % 120` is drawn at map load (done 2026-12-11, see formats.md "Audit of `0x457d10..0x4659c0`").
