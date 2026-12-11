# Fixes found while settling the guesses in docs/formats.md (lines 1..1864), not applied

These sit inside code other agents are editing (the player blow states, the effect objects and
missiles, the warp list, the help window, the item tooltips) or inside the hover tag, so each is
written down exactly instead of being edited. Addresses are the original's `ShadowFlare.exe`.

## 1. Trap damage: element -1 reads the magic defense (play_game.c, trap branch of `game_shot_roll`)

`0x412a40` (enemy attacker on the player, physical) multiplies the player's defense by
`T11[resist[element] + 10] / 10`, where `resist[]` starts at target word 5. A trap's record carries
element -1, so the index is target word 4: the player's MAGIC defense. `RKC_RPG_TABLE GetValue` returns -1
outside the table's 21 rows, so for a magic defense above 10 the multiplier is -1 and the damage goes UP
by `defense / 10`.

The core function is written and committed: `sf_combat_trap_hits_player(&g->ct, &g->crng, attack,
defense, magic_defense)` (`src/core/combat.c`). The change is one call in `game_shot_roll`, the trap
branch (`if (b->trap)`):

```
- : sf_combat_enemy_hits_player(&g->ct, &g->crng, b->attack, game_blow_def(g, ps[1]), 0);
+ : sf_combat_trap_hits_player(&g->ct, &g->crng, b->attack, game_blow_def(g, ps[1]), g->eff[SF_PS_M_DEFENSE]);
```

Same RNG draw count (one). The companion path (`0x412a40` key `0x10002`) has no table and is not affected.

## 2. Trap shooters (kinds other than 2) are endless (play_game.c, `game_trap`, line `SF_MISSILE_RANGE`)

`0x42a300` (the creation of the option object) sets life -1 for every kind except 2 (life = the
chart's frame count): the missile flies until a wall or a body. `game_trap` passes `SF_MISSILE_RANGE`
(1800) as its range; pass the endless value the enemy throw uses (`OPT_FOREVER`).

## 3. Enemy missile kind 6: the 21023 effect is the record's word 0x4a (play_game.c, `game_enemy_throw`)

`0x42a300` kind 6 stores `0x521f` (21023) in the record's word `0x4a`, the second body effect, which
is played on the body the missile hits (like kind 4's 20000 and kind 5's 21013). OpenSF sets
`impact_asset` (an effect where it lands) and leaves `hit_fx2` at 0. Fix: `b->hit_fx2 = kind == 4 ? 20000 : kind == 5 ? 21013 : kind == 6 ? 21023 : 0;`
and drop the `impact_asset` block. No shipped enemy throws kind 6, so nothing in the data shows it; no landing effect of its own was found in `0x42a300`.

## 4. The hover name tag's height is the character's label_y (play_ui.c, the hover tag)

`0x40ee70`, the branch that draws a named object's tag (the one that tests the object's `+0x30` name
pointer): `y = screen y of the object - [object + 0x34]`, with `+0x34` the Mct entry's `label_y` (NPC
32..90, enemy 60..120). The text's top is at that y, its black plate runs from y - 2 to y + 13
(500/1000 opacity) and a second plate from y - 3 to y + 14. OpenSF lifts every tag by a fixed 40 (24 for drops).
`label_y` is available as `w->mct.npcs[i].label_y` and `w->mct.enemies[i].label_y`. The enemy tag
(class 2) has its own layout further down in the same function; port both together.

## 5. Not settled (needs more tracing, nothing to apply yet)

- Which of the tail words 71..77 of an enemy record are the spell and walk speed indices (the consumers
  `0x45ac90` `+0x170 + 4 * slot` and `0x45a2f0` `+0x128 + 4 * slot` are confirmed; the loader's word-to-offset map is not).
- Whether a trap jet (kind 2) strikes once or on every tick of its 5..30 window.
- How the mouse pick list `0x48d54c` (read by `CCHECKn`) is filled.
- The storage window's tab and CLOSE icon numbers (22, 23, 25, 27, 28).

## Status (2026-12-11)
All entries above are DONE (commit "Apply the pending guess fixes"): trap defense call site, endless trap shots, kind-6 hit_fx2, hover tag label_y, hit clips of bolts and spells (bolts clip 7, spells only their own sound).
Also settled and implemented: storage tab/CLOSE patterns (0x49, 0x4a, 0x4b+t, 0x55+t), jet strike every tick 5..30, landmine first tick, walker flag 1 for approach and retreat, the world keeps running under visuals and the card table (0x41e4f0 has no gate). Confirmed without code change: enemy tail words 71..77, the pick list is the game object's +0xa758 rebuilt by 0x4165d0 each tick, droplets one frame a tick, CREATEEFFECT 20009 only sets height and a point box, mine blast uses the physical defense.
