# RE round 3a: where OpenSF differs from the original (0x401000..0x418000)

Sorted by impact on play, highest first. Every entry: the original (address, function), what OpenSF
does (file:line of this worktree, master 4d32f10), the impact. Details of the original are in
`r3a-core-ui-combat.md`. "Not checked" is stated where OpenSF's behaviour was not traced. The
combat formulas of `0x412a40` / `0x413e00` were compared side by side with `src/core/combat.c`,
`src/core/partner_ai.c:sf_partner_calc_damage` and the callers in `play_game.c`; the rest of
that table (hit roll, enemy-on-player, physical player-on-enemy, companion-on-enemy and
enemy-on-companion, fixed damage excepted) **matches**.

## 1. The companion's gear bonus comes from the wrong place (0x4138b0, 0x40aed0) — DONE (2026-12-10, `sf_pstat_companion_gear`)

* Original: the companion's stats are `T(800 + kind)` summed over its levels, **plus the nine worn items'
  "Companion ..." options** (item option triples 30..38: Companion HP, Attack, Hit Rate, Defense,
  Evasion Rate, Magical Attack, Magical Hit Rate, Magical Defense, Magical Evasion Rate; item record
  offsets `+0x168 .. +0x1c8`). Each of the nine fields is then raised to at least 1, the Moon table 200
  is applied and the result clamped. The **player's own bonuses play no part**.
* OpenSF: `play_game.c:1797-1804` builds `partner.gear[]` as the difference between the player's effective
  stats and the stats without gear (`HP max`, then attack .. magic evasion), and `partner_stats`
  (`play_game.c:3437-3445`) adds it to the companion. The comment says "the engine hands the companion the
  bonuses of the player's worn gear"; the code of `0x4138b0` says it hands it the items' companion options.
* Impact: high on balance. Any player who wears armour or a weapon gets a stronger companion than the
  original gives (the player's HP max, attack, defense ... bonuses are added 1:1), while items that carry
  a real "Companion ..." option (if any exist in the shipped `Item.Ibn`; **not checked against the data**)
  do nothing. Fix: read option triples 30..38 of the nine worn items instead. The tooltip lines for those
  options are also missing (entry 5).

## 2. Player spells use the wrong damage formula against enemies (0x412a40 spell branch) — DONE (2026-12-10, `sf_combat_spell_hits_enemy`)

* Original: an attack record whose word 1 is 3 (every player spell: `0x439730` and its siblings write
  `word 1 = 3`, `word 0x20 = T19[spell]`, `word 4 = T17[spell][level - 1] + Pl+0x1c4`) is handled by the
  **spell branch**: `(rand() % 3 + 9) * attack * m / 100 - magic defense`, where `m` is rolled first:
  `10 + (rand() & 3)` when the spell's element is the **opposite** of the enemy's (`e ^ 1`), `7 + (rand() & 3)`
  when it is the **same**, else 10. The player's elemental levels (the T7 table) are **not consulted** for spells.
* OpenSF: `game_spell_on_enemy` (`play_game.c:2798-2804`) calls `sf_combat_player_hits_enemy`
  (`src/core/combat.c:219-225`): `attack * (rand() % 3 + 9) * T7[affinity(enemy.element ^ 1) + 10] / 100 - m_defense`.
  formats.md states the same rule for "blows (and spells)".
* Impact: high for casters. Different multiplier range (the spell's own element against the enemy's: 0.7..1.3 in
  random steps, versus the player's alignment level through T7), different RNG order (the original draws `rand() & 3` before
  the damage roll, and none when the element is unrelated), so spell damage numbers differ on every hit. The
  companion's spells already use the right formula (`partner_ai.c:752`), so the two are inconsistent inside OpenSF.

## 3. Facing and every "direction" test use screen sectors, the original uses world sectors (0x413ec0) — DONE (2026-12-10, `sf_world_dir8`; every caller passes a world delta, checked)

* Original: `0x413ec0(dx, dy)` (and `0x4140f0(angle)`) classify the **world** delta: `a = atan2(-dy, dx)` in tenths of a degree,
  45-degree sectors centred on 0, 45, ..., 315 degrees returning `1, 2, 3, 4, 5, 6, 7, 0`. It sets the player's facing toward the
  click target (`+0x31c`, from `+0x390 - +0x2e0`), the enemy's facing, the blow sectors (`0x453d50`, `0x453fa0`)
  and the companion's facing.
* OpenSF: `sf_world_dir8` (`src/core/obl.c:25-35`) first projects the delta to the **screen** (`sx = (dx - dy) * 15`, `sy = (dx + dy) * 10`) and
  classifies it with tan(22.5 deg) = 0.414 bands. The eight main directions agree (checked: world (1,0) -> 1, (1,1) -> 0, (0,1) -> 7, (0,-1) -> 3,
  (-1,0) -> 5, (1,-1) -> 2) but the sector boundaries differ: world delta (2, 1) is octant **0** in the original and **1** in
  OpenSF; (1, 2) is 7 / 0 ... roughly a third of all directions get another facing.
* Used at `play_game.c:2123`, `2128` (the blow sector), `2256` (enemy facing), `1528`, `partner_ai.c:72, 214, 325, 579`, `sfplay.c:811, 2554, 2612, 2631,
  2648, 2678, 2714, 2736, 3167, 3201, 3388` (player facing).
* Impact: medium to high. Sprites face another octant than the original on diagonal-ish approaches, and the "no hit unless the
  target is in the facing sector" rule (`sf_blow_sector`) accepts / rejects different positions. Not checked: whether any caller deliberately
  passes screen deltas (then only the world-space callers need the new function).

## 4. The level-up and class-change sounds are wrong (0x412fb0) — DONE (2026-12-10)

* Original: a level-up plays **clip 0x3f** at the player (`0x4456d0(P, 0, 0x3f, 0)`, at the end of the level-up). The forced switch
  to Warrior at level 5 plays **clip 0x40** first (`0x4456d0(P, 0, 0x40, 0)`).
* OpenSF: `sfplay.c:3239-3244` plays clip `0x38` at gain 0.8 on a new level (0x38 is the original's menu "OK"
  click) and nothing for the level-5 class switch.
* Impact: audible, every level-up; low gameplay impact.

## 5. The item tooltip lacks eight option lines and the special-weapon line (0x40aed0) — DONE (2026-12-10; also the two rate lines now follow options 20 / 24)

* Original: after the 30 shared option lines come `Companion HP`, `Companion Attack`, `Companion Hit Rate`, `Companion Defense`,
  `Companion Evasion Rate`, `Companion Magical Attack`, `Companion Magical Hit Rate`, `Companion Magical Defense`, `Companion Magical Evasion Rate`
  (triples 30..38), then, from triple 16: **`High damage attack`** for a weapon (item kind 0) whose word is 0, **`Avoidance of counter attacks`** for
  armour or an accessory whose word is non-zero.
* OpenSF: `play_ui.c:880-917` (`OPT_LBL`) lists options up to 30 (`Companion HP`, index 30) only; no companion lines 31..38, no high damage / counter line.
* Impact: low (text), but it hides the very options entry 1 depends on.

## 5b. The STATUS window has ten tooltips, OpenSF draws one (0x405750) — DONE (2026-12-10, `draw_sheet_tooltip`; formats.md corrected)

* Original: besides the bowgun "Revision of Attack" note it shows a tooltip over each of the eight elemental-level rows (`Effect of Fire / Attack %+d%%`, `Water / Defense`, `Earth / Hit Rate`,
  `Thunder / Evasion Rate`, `Holy / Magical Attack`, `Dark / Magical Defense`, `Gel / Magical Hit Rate`, `Metal / Magical Evasion Rate`, with an extra `Maximum HP / Speed of Attack /
  Maximum MP / Speed of Chant +10%` line at level 10) and one over the level / experience box (`Next Level` and `T13[level - 1]`, not at level 100).
* OpenSF: `draw_sheet_tooltip` (`play_ui.c:2412-2431`) only draws the bowgun note; its comment and formats.md call it "the STATUS window's one tooltip". No element or Next Level tooltip.
* Impact: low (information a player reads off the window; the element effect tooltip is the only place the game tells what an elemental level does).

## 6. The bottom bar is a static copy of the art (0x4039f0, 0x403950) — DONE (2026-12-10; the MP bar was also half its length; the sparks' look was read 2026-12-11 and matches)

* Original: the HP bar's width moves **2 px a tick** toward `hp * 206 / hpmax` (min 1 while alive); the lost part is shown with pattern 2 as a trailing
  chunk, and `fps * 2` spark slots per bar start sparks (1 in ~16 per slot per tick, pattern 6 of sheet 10, layer 7) along the filled part; the MP bar eases **4 px a tick**.
  The level is drawn as **digits from Bar patterns 0x13 + d** with a pop (scale 1500 -> 1000 over 8 ticks, tens and hundreds one step later). The EXP bar
  (pattern 14, `exp * 109 / T13[level - 1]`) blinks at tint 1500 on `(tick & 3) < 2` when it is **above 89 %**, and is hidden at level 100.
* OpenSF: `play_ui.c:2330-2375` clips the pattern at the exact width at once (no easing, trail or sparks), prints the level with the 7 px text font at (50, 53), and
  the EXP bar (`exp_pm`) has no blink. (The companion gauge blink and the power-button blink are right.)
* Sparks (read 2026-12-11, `0x4039f0`): pattern 6 of sheet 10 (layer/flag word 7) at x = `age * age * speed / 200` from 0x53 (HP) / 0x6c (MP), y = 0x1ab (HP) / 0x1c6 (MP) + offset (0..7) + `rand & 1`, scale 1000 (even speed) or 2000 (odd) on both axes, third blend value `(22 - 7 * (speed & 1)) * speed`; the spark ends when x reaches the filled width - 3. OpenSF's `bar_sparks` and the draw in `play_ui.c` use the same numbers.
* Impact: low (look and feel); the lag of the HP bar is the thing a player notices when taking a big hit.

## 7. The ESC window is a different window (0x4103c0) — DONE (2026-12-10: the original's rows and layout, the dB curve, toggles apply on close; OpenSF's rows on the OpenSF page)

* Original: a fixed layout over Status.njp patterns `0x3a/0x3b` with rows at y 0x56 + 0x10 i (Screen Mode at Start, the three transparency / darkness
  toggles, Save Image, Click Range ON/OFF), a click range row (y 0xb6), a click priority row (y 0xc6), two **volume sliders drawn
  with Status pattern 0x78 / 0x44 whose value maps linearly to -3000 .. 0 hundredths of dB over 200 px** (`p * 3000 / 200 - 3000`, 0 px = -10000 = silence), then
  Mission List, MAP, HELP, Save and Return to Title, Save and Exit. Changes in the toggle rows are held in local copies and applied when the window closes.
  `SFlare.Cfg` is written on "Save and Exit" (and never read back during play). (DONE 2026-12-10: OpenSF writes it on exit and "Screen Mode at Start" no longer switches the display.)
* OpenSF: `play_ui.c:4182-4290` (`menu_walk`) draws a see-through dark panel with 22 rows, adds Aspect, Window Size, Key Bindings, OpenSF Options,
  Return to Game, Save, Exit without Saving, uses linear 0..100 % sliders and writes its own `opensf-video.cfg` (the original file is read-only by design).
* Impact: low for play (the extra rows are OpenSF's own), but the original rows (positions, the dB mapping, applying on close) are not reproduced; the volume
  curve differs (dB steps vs a linear gain; check `sf_sfcfg_gain`).

## 8. Kills with no weapon count as weapon subtype 0 (0x4134a0) — DONE (2026-12-10)

* Original: for a weapon kill the subtype counter is only touched when a weapon is equipped (`Pl+0x4f4 != 0`); kinds 8 and 9 (staff, rod) count as magic kills; an
  unarmed kill adds to the total (`+0xc0`) only.
* OpenSF: `play_game.c:2353-2355` passes `weapon ? subtype : 0` to `sf_pstat_count_kill` (the function documents "-1 when unarmed"), so unarmed kills add to counter 0 (sword).
* Impact: low (the class offer percentages at every level-up from 5: `pct[0] + pct[1] + pct[3] >= 50` for the Warrior offer is inflated by fist kills).

## 9. Companion training does not check who killed or whether the companion lives (0x4134a0) — DONE (2026-12-10: the HP test; every kill OpenSF resolves is the player's or his companion's)

* Original: the companion gets +1 exp only when `killer_id % 10 == player index` **and** the companion object is alive (`+0xfc > 0`); if its level is already at the cap
  its exp is reset to 0. Other kills do not touch it.
* OpenSF: `play_game.c:2358` runs `sf_pstat_companion_kill` on every kill when `partner.active`, with no HP test.
* Impact: low in single player (a KO'd companion should not train: while it counts down 900 ticks it still levels in OpenSF).

## 10. Documented sounds and effects of the table are missing (0x40da90 and others) — sounds DONE 2026-12-10 (`card_clip`)

(The occluder-fade half of this entry is DONE 2026-12-10: see formats.md "The occluder fade". The blackjack deal / win / loss clips `0x2c` / `0x40` / `0x41` are DONE 2026-12-10, `--crop-card TICKS HITS` plays a hand; the two characters animated beside the table are not drawn.)

* Original: blackjack deals play clip `0x2c`, a win `0x40`, a loss `0x41`; the occluder fade of `0x4032c0` fades class-0 objects with `+0xe0 != 1` and
  scenery by status (details in section 2 of the notes).
* OpenSF: `docs/formats.md` states the card sounds are left out (`src/core/card.c` only does the logic). The fade-occluder option exists (`sfplay.c:531`) but its
  50 x 60 box above the player's feet and the exclusion of classes 1..5 were not compared (not checked).
* Impact: low; no script of the shipped game starts the table.

## 11. DONE 2026-12-10: `0x4145b0` / `0x414990` (the free-area test and the swept move) and the walker `0x454930`

**Done** (docs/formats.md, "The free-area test and the swept move"): `sf_nav_area_free` and `sf_nav_move_swept` in `nav.c` follow the decomp (exact wall rectangles, judge-cell attribute bits and modes, the start-overlap rule, the longer-axis stepping with interpolation), and are used by the companion's dash and Explosion order, option objects in flight (mine debris) and the stagger push of the player and the enemies. **Then also done (commit "The walker, as the engine's")**: the slide hints (`sf_nav_move_slide`) and the walker itself (`sf_walk_move`, `src/core/walk.c`): click-to-move, the enemies' approach / retreat / wander / walk home and the companion's follow move the body's box over the exact rectangles and the other bodies (the engine's mask `0xff`; the companion's first try mask 2), with the wall-follow; see docs/formats.md, "The walker". (Measured before: the centre stopped 80 units nearer a wall, walls narrower than a cell blocked a whole cell, bodies never blocked.) OpenSF keeps its own A* for *where* the player heads (the original has none). The `+ 1` quirks above are as before.

* Original: `0x4145b0` blocks on wall objects, on characters selected by a 7-bit class mask (player, class 0, 1, 2, 4, 3, 5) with a "mode 1" exception
  (`+0xf8 == 1` objects pass) and on ground cells with attribute bit 0 (bit 1 ignored in mode 1); `0x414990` steps one pixel along the dominant axis with integer interpolation and
  returns the **last free position** (plus the slide bookkeeping).
* OpenSF: `src/core/nav.c` works on a cell grid (`sf_nav_box_walkable`) and the movement code does its own sliding; characters are not part of the free test
  the same way (not checked in detail).
* Impact: unknown; the per-pixel stopping point differs from the grid test by up to a cell. Needs a headless side-by-side before it can be rated.

## 12. Odds

* `0x4022e0`: the original refuses to start a second copy (named mutex); OpenSF has no such check. Intended (the original's rule is a Windows convenience).
* `0x4014a0`: `/w` and `/f` command-line switches are not read (OpenSF has its own video options).
* `0x4016b0`: the original **detaches the IME** and creates `Font00/Font01.njp` at first run; OpenSF reads the files when present (formats.md "Font01.njp").
* **Settled 2026-12-10 (word `0x20` of an attack record): plain element.** `r2-structs.md` says "`element + 1` tag for non-players"; the enemy blow creator
  `0x45a2f0` stores `this+0xd8` (the plain element) and `0x412a40` compares it with `target_element ^ 1` and `target_element` directly. The `+ 1` in the
  r2 stagger note (`0x459690`: "equals `(element ^ 1) + 1`") should be re-read against 0x459690 (not in this range).

Answer to the open question above, read again in `0x459690` (disassembly at `0x4597e0`): with `e` the target's element the code computes
`k = (e / 2) * 2 - (e % 2)` and then tests `attack[0x20] == k + 1`; `k + 1` is `e ^ 1` for every `e` (0 -> 1, 1 -> 0, 2 -> 3 ...), and for a player attacker the
same `k` indexes the attacker's level word `7 + k` (= `6 + (e ^ 1)`, as in `0x412a40`). So word `0x20` is the attack's **plain element**, compared with the opposite
of the target's: the `+ 1` in the r2 note was the `- 1` of the table row index. OpenSF already uses the plain element (`partner_opposed`, `sf_combat_spell_stagger`'s element).

## Status of the rest of the list (2026-12-10, the parity branch)

* **0x4032c0 occluder fade (DONE 2026-12-10 for class-0 scenario objects too, see formats.md "The occluder fade"; `+0xe0` is the floor-layer flag):** compared with `blit.c`. The box (50 x 60 on the feet), the "drawn after the player" test and the exclusion flag agree for map objects. Fixed:
  the translucency is **set to 500**, OpenSF halved the object's own. ~~Not done: class 0 scenario objects~~ now done: the actor list carries a `fadeable` flag and the drawn rectangle of each frame is taken from its patterns.
* **0x4145b0 / 0x414990 (free area, swept move):** compared and partly fixed 2026-12-10, see entry 11.

* **Digit advance (0x405590) DONE 2026-12-10 (`draw_num8`):** the STATUS and ITEM windows draw every number at 8 px a digit with the engine's positions, black shadow and stat palette (formats.md, "The number drawer"). Hooks: `--crop-sheet`, `--crop-inv`.
