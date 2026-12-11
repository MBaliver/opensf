# RE round 4: where OpenSF differs from the original (spell handlers, frame tick, map change)

Sorted by impact on play, highest first. Each entry: the original (address, function), what OpenSF
does (file:line, worktree of 2026-12-10, master e216810), the impact. Details of the original are
in `r4-effects-tick.md` (section numbers in brackets). "Not checked" means OpenSF's behaviour was
not traced. The spell handlers themselves (`0x42a860` .. `0x42eeb0`, `0x42d380`) were compared
tick by tick against `run_step` and found to agree: ticks, counts, boxes, lives, sounds, effect ids
and strike windows (details at the end).

## 1. DONE (spell objects now light the darkness; enemy kinds 3/6 with item 4) Spell objects light the darkness (`0x42ae40`, `0x42b1c0`, `0x42b540`, `0x42d6e0`, `0x42db10`, `0x42e240`, `0x42eeb0`, `0x42a300`, dispatcher; the draw loop in `0x41e4f0`) [1.2, 3 step 20]

* Original: after creating its option objects each handler sets the object's `+0xc0` (the `light`
  field) to 0 or 1: Fire Ball and Ice Bolt missiles, the third piece (10000032) of every Plasma and
  Lightning Storm bolt, Flame Strike's balls, Dread Deathscythe's blades, Elemental Strike's orbs
  (light 0) and its four blast objects (light 1), the Sonic Blade blade, enemy kinds 3 and 6,
  Medusa's and Mud Javelin's missiles. The darkness pass adds `Dark.njp` part `light + 1` (90 x 60
  .. 120 x 80, peak 245..247) at the object's screen spot every frame, so each of these glows and
  lights the ground around it while it lives. `formats.md` "The darkness" says only scenario
  objects get a `light`; that is wrong for these.
* OpenSF: `draw_darkness` (src/platform/sdl3/play_ui.c:2791) adds part 3 around the player
  (2812) and part `light + 1` around **scenario objects only** (2815-2821, `w->sobjs`); missiles,
  spell effects and enemy shots add nothing.
* Impact: high on screen. Every map is dark outside an ellipse around the player (the corners
  are black), so a Fire Ball or an Ice Bolt flying away, a Lightning Storm ring, Flame Strike
  and Elemental Strike orbs, Sonic Blade and Dread Deathscythe blades are lit and visible in the
  original but drop into the black in OpenSF; the area around Elemental Strike's blasts is lit.
  No effect on the numbers.

## 2. DONE (map change saves over the session's own file) A map change saves the game in the original (`0x426200` -> `0x44b580`, `0x4181d0`) [5]

* Original: when the local player enters another map, `0x426200` first writes the explored mask
  of the map being left (`0x4181d0`, `Save\M_%08d_%02d.msk`) and, once the old map had been
  loaded, calls the save writer `0x44b580` for the local player: the `.Ssv` of the running
  character is rewritten at **every** map change (portal, Transport, warp gate, scenario door,
  respawn). The saved scenario is the PARENT id (`+0x60` of the map being left), not the map itself (see formats.md, corrected 2026-12-11).
* OpenSF: the save is written only by F5 and by the ESC menu's "Save and ..." rows
  (src/platform/sdl3/sfplay.c:2891-2903) and at the finale (3613-3616), and only over OpenSF's own
  file (`own_save`, 2894-2895) unless `--save-out` is given. `game_save` also writes the mask
  (play_world.c:811-823), but only then.
* Impact: high for persistence. The original keeps progress made since the last menu save (items,
  experience, quest flags up to the last door); OpenSF loses it on a crash or a close. Visible
  only after quitting. Needs a switch (a save over the user's own character is the original's
  behaviour; OpenSF's choice not to touch it is a safety setting, not a fidelity one).

## 3. DONE (one 33 ms logic tick, no catch-up; see formats.md "The logic clock") The logic tick is one 33 ms step with no catch-up; OpenSF mixed three clocks (`0x41e4f0`, `RKC_DBFCONTROL`) [3]

* Original: everything of the game (players, objects, effects, script, windows) advances once per
  frame tick, every 33 ms (30.3 a second) on the logic thread, in the order of section 3
  (player ticks, world tick, portals, draw). A slow frame is not caught up: the game slows down.
  The player's walk, swing and cast are steps of that tick.
* OpenSF: the main loop (src/platform/sdl3/sfplay.c:2145 on) keeps independent accumulators.
  Windows, the vision tick and the map window use `0.033f` (2960, 3028, 3044); the enemy, missile,
  spell and companion tick uses `SF_AI_TICK_MS = 33` with a **catch-up of up to 5 ticks**
  (3414-3416, `src/core/aid.h:20`); the player's death, hurt and attack timers use `1/30 s`
  (2999, 3095, 3154-3166) - 33.33 ms, 1 % slower than the original's 33 ms; and the player
  walks and animates by elapsed time (`spd * dt`, `panim_t += 22 * dt`, 3229-3245; enemies
  `260 * dt`, 3512) instead of per tick. `dt` is capped at 0.05 s (2153).
* Impact: medium. At a steady 60 Hz the three clocks agree to about 1 % (player blows 1 % slower
  than enemies and spells), so a frame-perfect timing (a swing against a wind-up, a spell wait
  against a stagger) drifts over a long fight. On a slow machine OpenSF catches up where the
  original slows. Walking is smooth between ticks, so positions are not on the original's 30.3 Hz
  grid. Not checked: whether `if (dead) ai_ticks = 0` (3417) matches the original, whose world tick
  keeps running while a player is down.

## 4. DONE Lightning Storm's sound is played at the centre, not at the last lane (`0x42e240`) [2.9]

* Original: after the lanes of a ring are processed, sound 0x15 is played at the position of the
  last lane computed (`P_{N-1}`), once per ring.
* OpenSF: `run_sfx(g, 0x15, r->ox, r->oy)` at the caster's spot (play_game.c:4407).
* Impact: low. The sound has no fall-off or pan (flat volume, hard cut at 3000), so it differs
  only for a listener 2800..3200 units from the caster.

## 5. DONE Where some spell sounds are placed (`0x42d6e0`, `0x42db10`, `0x42eeb0`) [2.7, 2.8, 2.11]

* Original: Flame Strike's 0x13, Dread Deathscythe's 0x5e and Elemental Strike's 0x13 are played
  at the **last start spot** (180 units ahead of the caster on the last fan angle).
* OpenSF: at the caster (`run_sfx(g, 0x13, r->x, r->y)`, play_game.c:4373, 4474, 4495).
* Impact: negligible (same 3000 cut-off, up to 180 units apart).

## 6. DONE A spell whose caster vanished (`0x42ae40` and every handler) [1.2]

* Original: each tick re-reads the owner from the player manager or the map object list; a
  missing player leaves the owner spot (0, 0) (the locals are zeroed first), a missing object
  leaves it at 0 too, so a Fire Ball cast by a body that has disappeared flies from (0, 0)
  + 180.
* OpenSF: keeps the last spot (play_game.c:4341-4351).
* Impact: negligible for single player (the caster is the player or a living enemy at the wait);
  only reachable when an enemy dies during its wait.

## 7. DONE The chill effect with a stagger time of 0 (`0x42d380`) [2.6]

* Original: the effect ends on its first tick (the 11000033 end piece is created at once, the
  ice piece has life 0).
* OpenSF: `game_chill` gives the ice piece life 1 when the time is 0 (play_game.c:2765).
* Impact: negligible (one tick of ice on a body that was not staggered).

## Checked and equal (no entry needed)

* `0x42a860` Hell Fire: flash at tick 3, at the wait the shake, 10000000 animation 1 then 0,
  sounds 0x1d, 0x17, the +-150 blow on tick 0 (`run_step` 4412-4429).
* `0x42ae40`, `0x42b1c0`: flash at tick 0, missile at the wait 180 ahead, life -1, box +-50, sounds
  0x13 / 0x5e (`run_missile` 4317-4338).
* `0x42b540`, `0x42e7e0`: every 4 / 8 ticks from the wait, `k * 200 + 250` / `k * 300 + 250`,
  the sticky stop, N from tables 205 / 206, end at `W + 4N` / `W + 8N` (4376-4397).
* `0x42e240`: four rings, `k * 200 + 350`, per-lane stop, end at `W + 16` (4398-4411).
* `0x42cd70`: own clock from tick 3, `L`, `L + 4`, `L + 15`, sounds at `L + 4 + 3j + 2`, end at
  `L + 22` (4430-4453).
* `0x42db10`, `0x42eeb0`, `0x42d6e0`: fan formula, life 90 / chart length, homing 20, stage
  list and strike windows (4363-4373, 4454-4523, `es_blast` 4262).
* `0x42d380` chill: 11000028, one of 11000029..32 for the stagger time, 11000033 at the end
  (play_game.c:2756-2768).
* The shake's 3000 radius and the sounds' 3000 cut-off with no fall-off (play_game.c:2651,
  play_audio.c:158, tested at play_audio.c:253-255).
* The explored mask clearing 68 x 46 cells around `((x - 340) / 10, (y - 230) / 10)`
  (play_world.c:865).
* The item roll `0x465730`, `0x466570`, `0x467310` (`sf_loot_roll_attrs`, src/core/loot.c:263):
  the second draw is skipped only for weapons with `min == max`.
* The portal slots `0x420020`, `0x4201b0`, `0x420970`: all described in `formats.md`
  "Transport's portal" and consistent with the fields read here.
* The free-box test of the line spells uses `sf_nav_box_walkable` (play_game.c:4383, 4403):
  `0x4145b0` with flags 2 blocks on ground cells with bit 0 and on scenery objects, as the nav grid
  does (solid scenery is blocked in `game_sync_objects`, play_game.c:1725). Not checked: whether
  the nav grid's "blocked" bit is exactly the ground bit 0 and not also bit 1.

## Checked in the last round (all DONE)

* **`if (dead) ai_ticks = 0` did not match** (`0x41e4f0` runs the world tick whatever the player's
  state; the fall only waits 120 ticks for a click). Fixed: the world goes on while the player lies
  fallen; he is no target (enemies are given nobody to see, shots and effects pass through him, the
  blow search skips him), HP stays 0. Hook: `--test-clock 60 --test-fall` (enemy ticks do not stop).
  The enemies' own pick of the companion as the target: DONE, see 10 below.
* **The nav grid's "blocked" bit is exactly the ground judge's bit 0**, confirmed in `0x4145b0`
  (mode 0: `judge & 1`; mode 1, the projectile test, adds `& 2 == 0`), which is what `nav->blocked` and
  `nav->proj_blocked` (src/core/nav.c) already hold.
* **Enemy shot kinds 0..7** compared with `game_enemy_throw`: they differed (folder = kind instead of
  the table, start at the enemy instead of 50 ahead, aimed at the player at the strike instead of the
  angle of the attack's first tick, range-limited instead of endless, no height, hit sound 0x15 instead
  of 7, no light on kinds 3 and 6). Fixed for what the shipped enemies use (all kind 1) and for the
  folder, box, sound and light of every kind; the rest is listed in `formats.md` ("An enemy's missile").

## Combat leftovers (2026-12-10)

### 8. DONE Enemy missile kinds 2, 4, 5, 7 and the aim at the nearest target (`0x45a2f0`, `0x42a300`, `0x459500`)

* Original: kind 2 is a strip that stands and draws (its box is set only for directions 1, 3, 5, 7 and
  an enemy passes 8); kinds 4 and 5 carry a second body effect (20000, 21013), kind 5 leaves the ice mark and kind 7
  the stone mark; the record's body spark is `21007 + rand % 3` for kinds 0, 4, 5, 7, else `21000 + rand % 4`;
  kinds 3 to 6 glow (`+0xc0` = 0). At the first tick of the attack the facing and the missile's angle come from
  the nearest living target in `[0, range]`, players first, the companion when none qualifies; with nobody
  in range they stay (the angle is the facing's own).
* OpenSF before: kind 2 flew as a shot, kinds 4/5/7 had no extra effect or mark, the facing and aim always
  pointed at the player.
* Now: `game_enemy_throw`, `enemy_pick`, `enemy_tick` (melee start); `missile_t.mark`. Hook:
  `--crop OUT --test-foes "$SF" 00000001`. Not modelled: the `+0x3c` record words of kinds 4 and 5 (unknown use).

### 9. DONE The body spark on the player for every blow and missile that lands (`0x443cb0` tail)

* Original: after the hit roll passes (a miss never calls the hurt routine) the routine always creates the
  attack's word `0x22` effect on the player, then word `0x4a`, then with word `0x48` set 20 % of the time
  21011 / 21012 on a random chart; shields, 0 damage and death change nothing.
* OpenSF before: no spark on the player for an enemy's blow or missile; a spell's hit effect was made before
  its roll (shown on a miss), a trap's only if it dealt damage.
* Now: `game_player_sparks`, from `game_enemy_hits` and `game_shot_roll` after the roll. Hook:
  `--crop OUT --test-foes "$SF" 00000001` (400 blows: a spark on every landed one, none on misses, the extra
  one about 20 %; a kind-4 missile leaves both effects).

### 10. DONE Enemies choose the companion when no player qualifies, also while the player is down (`0x459500`, `0x4593f0`)

* Original: every target search (approach, retreat, facing, spells, distance conditions) takes the
  nearest living player, else the nearest companion that can be targeted; a fallen player (HP 0) is not
  a candidate, so the enemies go for the companion.
* OpenSF before: `enemy_tick` looked only at the player (a fallen one became a point 1000000 units off); the
  companion was hit only by the blow search and the shots' boxes.
* Now: `enemy_tick` takes `enemy_pick`'s target (the player, else the companion, else nobody); the chooser
  gets the player's gap or -1 and the companion's separately; sfplay passes the player's real spot. Hook:
  `--crop OUT --test-foes "$SF" 00000001` (`foes chase` lines).

### 11. DONE The selection mask for the enemies in the companion's dash and leap (`0x460a00`, `0x460420`, `0x459f60`)

* Original: every object the strike box finds must pass `0x417070(id, 0x80000000)`; an enemy's bit 31 is its MEAN
  entry being non-zero (none counts as set) with its scenario record registered live.
* OpenSF before: only scenery objects were masked; every enemy in the box was struck.
* Now: `enemy_flag(g, e, 1) != 0` for an enemy the box finds itself (a linked scenery object's enemy is struck
  through that object's bit). Hook: `PTEMASK=1 --test-partner dash|leap` (no strike lands; without it they do).

### 12. DONE The leap's doubled clip 0x2d (`0x460420`)

* Original: at the landing tick the clip is played twice, at the old spot before the companion moves and at
  the new one after the strike block (`0x2e` in between).
* OpenSF before: one play, at the new spot.
* Now: `sf_pt_tick_out.sfx_pre_id` / `sfx_post_id` (Leap only). Hook: `--crop OUT --test-partner leap "$SF" 00000001`
  prints each clip with its tick and spot and checks the two `0x2d`.

### 13. DONE The player's walk step is the engine's, with a switch for OpenSF's old fixed stride (`0x450080`, `0x450d40`, `0x4351f0`, `0x435530`)

* Original: `trunc(W[r] * 20)` units a tick (run: twice; Increased-Power Mode 26 and 53), the animation at
  `floor(ticks * W[r])` frames, `r` from the walking-speed stat (0 when overloaded). Only the player's: the
  companion and the enemies have their own tables.
* OpenSF before: 420 and 720 units a second and 22 / 24 frames a second whatever the stat.
* Now: the engine's by default (`sf_pstat_walk_units`, `sf_pstat_walk_frame`); the old pace behind "Fixed Walk
  Speed" on the OpenSF Options page, off by default. Hooks: `--crop OUT --test-walkstep`, `--test-clock 60 [--fixed-walk]`,
  `--crop-osf OUT` (the page).
