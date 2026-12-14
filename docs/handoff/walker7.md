# Handoff: walker7 (the "enemy walker" first divergence)

Branch: `worktree-agent-a90145ed7a93d4377` (off master 24fb361). Sandbox: `~/.cache/opensf-work/walker7`.

## Finding
The walker itself is not the cause. `0x454930` (straight step, clamp, probe tables, entry rules, wall-follow
way-out table, turn-about, corner table, pass test) and `0x454310` (jitter roll condition, `0x414290`) were
re-read against `src/core/walk.c` / `sf_walker_goal`: no difference. The walker divergences came from its inputs,
the positions of the player and the companion, which the staggers got wrong:

1. **Every hit cuts a running stagger short** (confirmed, `0x443cb0` stores 0 to `+0x324` before its stagger roll,
   unless state 4 with `+0x15f0 == 2`; companion `0x45f9f0` `+0x16c` unless state 5 with `+0x230 == 2`; enemy
   `0x459690` at `0x459766` `+0x27c` unless state 10 with `+0x344 == 2`). The state functions (`0x435870`,
   `0x4616d0`, `0x45bb20`) turn time 0 into counter 0 of time 1: one full 120 push, then idle. Seen: two goblins hit
   the player in one tick, the first staggered (time 10), the second did not; the original pushed once on the first
   one's angle. OpenSF pushed 10 ticks on the **second** goblin's angle (it took the angle from the last hit, not the
   staggering one). Fix: `game.hurt_zero` / `hurt_fx,hurt_fy` (play_game.c `game_player_struck` / `game_player_flinch`,
   sfplay.c), `sf_partner_ai_flinch`, `game_strike_dmg_ex`.
2. **The companion's stagger push** (`0x4616d0`) is the player's formula: `(time - t) * 120 / time`, `0x4140a0` on
   `+0x220`, swept mover mask 0xff, push delay `+0x250`. OpenSF pushed at most 12 units (thousandths vector).
   `partner_ai.c exec_hurt`, `sf_partner_ai_hurt` takes the push delay.
3. **Stagger pushes are stopped by bodies** (`0x414990` with only_walls 0, mask 0xff in all three push states;
   seen: the original's player stopped 6 units into a 48-unit push, his box one unit above a goblin's). Player,
   enemy and companion pushes now pass `game_bodies(..., 0xff)`.

## Scores (same original run, before = master 24fb361, after = this branch)
Fixture runs (the road with en_heavy's golems/gargoyles, left in the Mct by enemy.sh; both sides read it):
fight 301 -> 750, mage_cast3 301 -> 1863, partner_orders 186 -> 1037, warrior_road 1130 -> 1130, en_heavy 2095 -> 2095 (all).
Shipped enemies: fight 499/499, pickup 365/365, warehouse 142/142, mage_cast3 370, partner_orders 245, warrior_road 663: same before and after.
The task's cases: en_heavy's -10/-7 step and warehouse's corner agree on master already (2095/2095, 142/142);
mage_cast3 frame 296 and partner_orders frame 143 did not reproduce on this run's originals.

## Behaviour changes beyond the walker
- Player/enemy/companion stagger: later non-staggering hits end a stagger after one push; push angle from the staggering blow;
  bodies (including the companion, mask 0xff) stop pushes. The companion is pushed ~10x farther than before.
- The enemy-zero rule (`0x459766`) is from the disassembly; no scenario here exercised it.

## Open
- fight (fixture) frame 189: the player's click acts one tick earlier than the original (event lag).
- mage_cast3 (fixture) 570, partner_orders (fixture) 302: companion attack vs enemies (event 17, two draws).
- warrior_road 216 (fixture) / 290: the Warrior's next swing / companion follow start.
- Real mage_cast3 403 (cast timing, game_cast), real partner_orders 196 (companion tick vs script draw).
- Whether the companion blocks the player's/enemies' pushes (mask 0xff says yes; the walkers were found empirically not
  to be blocked by it) is unverified.
- Harness: `enemy.sh` leaves the fixture Mct in the sandbox; restore `Scenario.Mct.orig` before other road scenarios.
