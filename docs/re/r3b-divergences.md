# RE round 3b: where OpenSF differs from the original (0x418000..0x467830)

Sorted by impact on play, highest first. Each entry: the original (address,
function), what OpenSF does (file:line, worktree of 2026-12-10, master 4d32f10),
the impact. Details of the original are in `r3b-world-effects.md` (section
numbers in brackets). "Not checked" means OpenSF's behaviour was not traced.

## 1. DONE 2026-12-10: Misses show no "MISS" text (0x429ec0 kind 20012, created by 0x417a60)

**Done** (see docs/formats.md, "The miss text"). Correction to the entry: the miss option object is a *pattern* (animation -1), the "height" 400 is both the start height and the floor it bounces off (the compare is strict `<`), and there are twelve call sites, not nine (the nine count the player-side ones).

* Original: every failed hit roll (the player's blow, bolt or spell on an enemy,
  the companion's blow, an enemy's blow or missile on the player) calls
  `0x417a60(player, enemy)`, which queues effect 20012 on the target (source type
  1 for the player at `+0x2e8`, type 6 for an enemy; height 400). The effect spawns
  OPTION 11000011 once and moves it: speed 500/10 per tick, bounces at the height
  limit with speeds 300 then 200, decelerates by 100 per tick, then fades its alpha
  by 100 a tick from 1000 and dies at 0 [6, kind 20012]. Nine call sites.
* OpenSF: no code. `effect_folder` (src/platform/sdl3/play_game.c:3306-3326) has no
  20012; docs/formats.md:1439 still says "not drawn yet".
* Impact: high on screen (every miss, both ways), none on the numbers.

## 2. DONE 2026-12-10: Energy Shield and Magic Shield apply to the wrong hits, and an absorbed hit skips the rest of the hurt routine (0x443cb0)

**Done** (docs/formats.md, "Energy Shield, Magic Shield and Counter Burst"). Corrections to the entry: `0x44f6f0(0x12, 0)` is the spell-use counter (spell exp), not a cancel, so a Magic Shield is never cancelled by a big hit; and the "all five buffs off at MP 0" is **right** (the player's own tick does it, `0x443xxx` and the end of the tick function): only `game_buff_mp` calling it from the hurt routine was wrong, now each shield is switched off alone there. Also fixed: the Energy Shield's defense percentage and the x 1.2 timer apply to arrows and traps too (kind != 3).

* Original [7]: the damage kind decides. Kind 3 (a spell) goes through the Magic Shield
  (`D = (100 - T17) * D / 100`, min 1, spell cancelled if D > 19). Every other kind
  (blows, arrows, trap jets) goes through the Energy Shield: with the shield on and MP
  > 0 the whole `D` is taken from MP (floor 0, the overflow is lost) instead of HP.
  After either, the routine goes on: death save, equipment wear rolls, Counter Burst,
  and the **stagger roll with `D`** (an absorbed hit still staggers). Only the shield
  that was drained is switched off at MP 0 (Magic Shield `+0x1628`, Counter Burst
  `+0x1630`); the Energy Shield is not cancelled by this routine.
* OpenSF: `game_player_struck` (play_game.c:1954-2007) decides by its `melee` flag, not by the damage
  kind: enemy melee blows pass 1 (play_game.c:2027), but enemy **arrows and trap jets pass 0**
  (play_game.c:2848, 2863, 2878), so they are reduced by the Magic Shield (1973-1987) and never absorbed by the Energy
  Shield (1969-1972). The absorbed melee hit returns at once (1971: `return 0`): no durability wear
  (1989-2004), no stagger roll (2005). `game_buff_mp` (play_game.c:1950-1957) clears **all** five buffs at MP 0
  (Moon, Berserker, Energy Shield, Magic Shield, Counter Burst), which this routine does not do.
* Impact: with Energy Shield on, an absorbed blow never flinches the player and never wears armour;
  against archers and traps the two shields do the opposite of what they should. Medium to high in
  shield builds; the "all buffs off at MP 0" part is not checked against the frame tick (a drain
  elsewhere may do it).

## 3. DONE 2026-12-10: Blood spray 20013 and clip 0x3d on enemy hits are missing (0x459690; handler 0x429ec0 kind 20013)

**Done** (docs/formats.md, "The blood burst"). Found: `[0x27]` is set only by the absorption roll `0x44f990` of the player's eight weapon records, and the blood needs the attacker to be the player; the five sprays start 250 units behind the enemy and fly 100 a tick.

* Original [6]: when the attack record's word `[0x27]` is set and the attacker object exists, the enemy's hurt routine queues **five**
  effects 20013 (OPTION 11000012, a chart-8 missile of 60 ticks, box +-30) at angle
  `(rand % 3000 - 1500) * 0.001 + atan2(attacker - enemy) + pi` and plays clip **0x3d** at the enemy.
* OpenSF: no code and no 20013 in `effect_folder` (play_game.c:3306-3326); no `0x3d` clip anywhere in src/.
  `game_extra_spark` (play_game.c:2501-2507) only does the 20 % spark.
* Impact: high visually on every flagged blow (the blood burst and its sound). `[0x27]` is set only by the absorption roll `0x44f990` over the player's worn items (see the Done note above), so the blood needs the player to hold an absorb item and land a blow.

## 4. DONE 2026-12-10: The Explosion spell is an instant area hit, not the companion's state 10 (0x461c40)

**Done** (docs/formats.md, "The companion's Explosion"; the spell exp per landed hit, word `0x49`, done 2026-12-10, see "Spell experience"). Corrections to the entry: the level slot 0x15 is real (a quirk, kept: the table row 0x14 is read at the Elemental Strike's level); the order goes to the click's ground point, not the enemy nearest the player; the record's power is the literal 1, so every enemy in the box takes 1 damage (and the stagger of the spell tables), not a "magical attack built from T17 columns": `0x417410` returns table 19 for every column >= 5.

* Original [13]: the companion enters state 10: windup anim 6, jumps to the order target at the blast
  frame (clip 0x2d), blasts at the anim-7 cell whose status has bit 0x40 (clip 0x2e, effect 21031 with the shake):
  a **640 x 640** box on the companion, every enemy in it with HP > 0 hit by a *magical* attack record built from the
  player's own record and `T17[0x14]` columns 1, 5, 0x1c, 0x1d, 0x1e plus effect 21000 + rand % 4.
  The state lasts `N6 + N7` ticks (anim 6 + anim 7 frames).
* OpenSF: `game_explosion` (play_game.c:4500-4535) teleports the companion 100 left of the enemy nearest the player
  (within 1000), then hits everything within a **300** radius **at once** with `attack * 2 + power` through the physical
  player formula (4524-4525), stagger chance 100, time 10. No windup, no blast frame, no effect 21031, no clips 0x2d/0x2e.
* Impact: high for the Witch/Wizard line's Explosion: timing, area (a 640 square against a 300 circle),
  damage formula and visuals all differ. (The magical-formula claim is read from the record kind `[1] = 3`.)

## 5. DONE 2026-12-10: Spell refusals of the click do not match (0x441c00, 0x449a40)

**Done**; the Identify busy test is done with the Identify window (2026-12-10, formats.md "The Identify spell's pick"). See docs/formats.md, "Right click: spell refusals and aim".

* Original [10, 11]: with the plain right click (no SHIFT) only **Berserker** is refused in Power mode;
  Moon and Energy Shield are refused only with SHIFT + right click. Also refused: Sonic Blade (15) without a weapon of
  subtype 0, 1 or 3; Identify (17) while `+0x1624 == 1`; Heal (6) at full HP; Transport (0) when `0x466460(map) == 0`.
  MP is taken at the click, before the cast animation.
* OpenSF: `game_can_cast` (play_game.c:4648-4659) refuses Moon, Berserker and Energy Shield for every cast while
  `power_ticks != 0` (already noted in docs/formats.md), has no Sonic Blade weapon test and no Identify test;
  Transport is refused by `!has_mct || scen_no == mct.parent_id`. The original's test (confirmed 2026-12-11, `0x466460` returns map slot `+0x70`; the Mct loader `0x427b50` fills `+0x70` with the **second of the three trailing ints** `tail[1]`, read at `0x42950e`) refuses Transport when `tail[1] == 0`: the two towns and the 99000000 scenario carry 0, all other shipped maps 1. The towns agree with `scen_no == parent_id`; any map with `tail[1] == 0` that is not its own parent (the 99000000 scenario) would differ. The same getter is read at `0x4423ac`, `0x4427fd` (the click casts) and `0x444e48` (so docs/formats.md's "tail never read back" is wrong for `tail[1]`).
  MP is spent at the click too (sfplay.c:2705-2716): same.
* Impact: low to medium: a Power-mode player cannot cast Moon / Energy Shield with the plain click; Sonic Blade
  can be cast with a bow or no weapon (the original does nothing).

## 6. DONE 2026-12-10: Right click on an enemy casts any selected spell; the original does so for ten spells only (0x449a40)

* Original [11]: the spell goes to the enemy under the cursor only for spells 1, 2, 3, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x15
  (Fire Ball, Ice Bolt, Plasma, Flame Strike, Dread Deathscythe, Lightning Storm, Medusa, Sonic Blade, Mud Javelin,
  Elemental Strike). Any other spell (Hell Fire, Ice Blast, Earth Spear, buffs) is cast at the ground point of the click.
* OpenSF: sfplay.c:2700-2716 aims every spell at the hovered enemy's position (`cast_tx = world.enemies[hover_idx].x`).
* Impact: low (the target point differs by the enemy's offset from the click for ground spells).

## 7. DONE 2026-12-10: Companion dash: fixed 152 box, no [CHECK] of partner-usable scenery (0x460a00)

**Done** (docs/formats.md, "The companion's dash"; the object selection mask for scenery done 2026-12-10; the leap's own strike record done 2026-12-10 (see "The companion's leap"); the `(-10, +10)` draw offset of the companion's states done 2026-12-10, see "The companion's draw offset"). Corrections to the entry: the box is (-152, -152, 150, 150) (79 * 19 / 10 = 150, not 152); the dash record has stagger chance 100, time 10, push delay 3 and word `0x48` = 0, so **no extra spark** (formats.md said it had one: wrong); a miss shows no miss text; the attacker point is 100 behind the enemy along the dash.

* Original [12]: the hit box is the companion's own attack box (`+0x138..+0x144`, each x1.9); on every
  4th tick from counter 10 it also runs the `[CHECK]` block (`0x4308c0`) of every in-box scenery object with `+0xe8 == 1`
  and no link (only when the owner is the local player); a linked object redirects the hit to its enemy.
* OpenSF: `partner_box_hits(.., out.dash_half)` with `SF_PT_DASH_HALF = 152` (src/core/partner_ai.h:36),
  play_game.c:3955-3966 handles enemies only; the Leap branch (3944-3953) has the scenery check, the dash does not (both now share the resolver and the mask).
  The direction is a unit vector in thousandths (src/core/partner_ai.c:580) instead of the exact angle.
* Impact: low to medium (doors or levers a dash should trigger stay shut; box shape differs by companion).
  The tick numbers (29 ticks, 10 windup, 30 + 8n, hit-stop 5, `& 3`) match.

## 8. Shield and counter feedback is missing (0x443cb0)

* Original [7]: a Magic Shield hit queues effect 21029 (0x5225, option 11000241) and plays clip 0x3c; a Counter Burst
  reflect queues 21030 (0x5226, option 11000251) and plays 0x3c; the equipment reflect queues 20014 (0x4e2e, option
  11000013) at the attacker's facing; the reflected blow carries hit effect `0x4e2f + rand % 3` (20015..20017).
  The reflect only runs when HP is still above 0 and the attacker is alive.
* OpenSF: `effect_folder` has 20014..20017 but nothing creates 21029/21030 (absent from play_game.c:3306-3326); no clip 0x3c.
  The reflect (play_game.c:1957-1968) runs **before** the damage is applied and is rolled by
  `sf_pstat_reflect` chance. The original's roll `0x44f7a0` (confirmed 2026-12-11) sums, over the nine worn slots `+0x4e8..+0x508`, the option record's `+0xf0` (chance) and, for items whose chance is non-zero, `+0xfc` (value), then makes **one** `rand() % 100` draw and returns the value sum when the draw is below the chance sum, else 0 (the slot `+0x4f4` item is skipped when it is kind 1 and `0x4672f0` is true). `sf_pstat_reflect` sums the same two options, so the formula agrees; whether OpenSF skips that same slot under the same condition (`slot_counts`) and draws once is the part still to compare.
* Impact: low (visual and sound), plus an ordering difference: a reflect that would have run at the player's last HP
  point does not run in the original.

## 9. DONE 2026-12-10: No level-up message (0x450fb0; not an equipment-change message)

**Done** (docs/formats.md, "The level-up message"). Corrections to the entry: only the level-up routine `0x412fb0` calls it, **no equipment change makes one**; the lines are `+%4d` with a literal `+` (not `%+4d`), `Acquired [%s]` and the occupation lines have square brackets, spells 6 and 7 are `Heal` and `Moon`; the window is black at 25 % with grey text, centred in 640 x 416, slides to the top right after 60 ticks and a click in it (after 30 ticks) closes it. `0x451a40` / `0x451cb0` were catalogued as a pick-up frame: they are this window's tick and click.

* Original [8]: after a level-up or an equipment change the stat difference is listed in a balloon for 900 ticks:
  `Level %d`, `HP %+4d`, `MP`, `Attack Speed`, `Walking Speed`, `Strength`, `Attack`, `Defense`, `Hit Rate`, `Evasion Rate`,
  the magical five, `Acquired %s` per new spell, and the occupation-change lines.
* OpenSF: no code (grep for "Acquired" finds nothing in src/); `play.h:594` only refills HP on level-up.
* Impact: medium for feedback (the player is not told which spell was learned or that a class change is possible);
  no effect on numbers.

## 10. The title's mode page (single / network / exit) is skipped (0x4253c0, 0x421c50)

* Original [3]: after the character is chosen a three-button page (hit boxes (242..398, 209..219), (240..400, 243..253),
  (285..355, 280..290), UP/DOWN/RETURN/ESC keys, sounds 0x38, 0x37, 0x3a) decides single player (state 0x14 starts the game),
  network (0xc) or back. The fade is 20 ticks of `(0x15 - n) * 50` brightness.
* OpenSF: play_title.c has its own pages (main, saves, delete confirm; clicks at play_title.c:698-770) and no mode page.
* Impact: none for single player (OpenSF has no network); noted for completeness.

## 11. Not compared (read, OpenSF not traced)

* DONE 2026-12-10: World tick order [4] (objects, effects, script) and the effect list's order [6] (newest first) were traced and fixed: see docs/formats.md, "The tick's order". They differed: OpenSF ticked the spell objects and mine tails before the missiles and the enemies and companion after them (an enemy's missile first moved a tick late), the script at the start of the frame, and the effects oldest first.
* The map slot's next id `+0x14` = 40000000 and the sorted object list [5] have no counterpart; OpenSF keeps arrays.
  The effect list [6] ticks newest first (inserted at the head, 0x42fbb0(0, 0)); OpenSF's order of simultaneous effects was traced and fixed (the DONE note above).
* New character [14] (5 mines, companion inactive, 4 + 4 potions in both lists, Leather Cloth): src/core/newchar.c and
  docs/formats.md already carry the same numbers; the sheet ids (600/700 + 1..4, 500..504) are not used by OpenSF.
* Save writer [15]: the encoding (signed sum, XOR with the random byte, inverse S-box) matches `sf_ssv_serialize_key`
  (src/core/ssv_write.c:148-189) and `src/core/sbox.c`.
* Belt keys: `belt_use` (play_ui.c:2932-2946) consumes the backpack copy first like 0x4429b0 does.
* Network handlers (0x418430..0x41cbe0): multiplayer only; OpenSF has none by design.
* BGM: the 11 files BGM00..BGM10 into clip 500 [4]: OpenSF lists the same files (play_audio.c:13-36).
