# Guesses still open after the second pass (agent a7333)

No fix is pending in the areas other agents were editing (player blow states, effect objects and
missiles, warp list, help window, item tooltips): everything in the help window and tooltip guesses
was settled and matched OpenSF already (see docs/formats.md, "Help"). What follows could not be
settled from the binaries alone, with the reason, so that nobody mistakes it for confirmed.

1. **Hit clips of bolts and spells** (formats.md "The player's blow", "An enemy's blow": "bolts and
   spells keep their old hit clips"). Needs a sweep of every missile's and spell object's tick for
   its own `Play` calls (0x45e1e0 and the handlers 0x42ae40..0x42eeb0, 0x45a2f0's missile throw);
   not done: an owner is editing exactly that code.
2. **Landmine first tick, +-1** (formats.md landmine "Guesses"): the tick on which the child's first
   `0x45e1e0` run happens relative to the mine's own `0x42bd40` depends on the order in which the
   object manager ticks a freshly made object (inside `0x4274f0`, whose body is not in the
   decompile: `0x427b60..0x4295cf` is missing there). Only a run of the game settles it.
3. **Effect first tick vs the option's first draw** (formats.md, the one-frame note): same missing
   decompile range, and the effect list's position in the frame is only known from `0x41e4f0`'s
   call order, not from a measured frame.
4. **The droplets' frame rate** (formats.md): the option's `+0x70` for the blood droplets is set by
   the spawner in code that was not located.
5. **Speaker `+0xe8` for an enemy or the player** (formats.md, TALK point): the original adds
   whatever the object holds (an enemy's defense; a player's experience, `0x434347`); which object a
   routine's TALK resolves to is a run-time fact.
6. **Walker flag `+0x6c` of the enemy approach / retreat / walk-home calls** (formats.md "The callers'
   arguments"): the 15 argument words of `0x454210` interleave with DLL getter calls; the pop sizes are
   not visible, so the push that carries the flag cannot be picked out statically.
7. **Tie order of the pick list** (formats.md, selection): depends on the engine's screen-object list
   order.
8. **Does the original hold the world under the card table / `STARTVISUAL`?** The reads of `0x48ce6c`
   and `0x48d778` found are all input gates and the view-mode word, never an object tick, so the
   original probably keeps the world running; OpenSF holds it. Not changed: the input paths (spell
   keys, keyboard walk) were not audited for what they would do under a table.
9. **Net**: which side receives `ROUTINNET`'s packet 0x22 / 6 (phase 5).

## Status (2026-12-11)
Landmine first tick: settled (child age = s - 1, blast on the touch frame), implemented. Enemy missile and spell hit clips: done (option's own sound only).
