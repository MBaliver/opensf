# Enemy AI round 2 (archers, holes, knockback, casters, player blows): handoff

Branch: this worktree (agent-af25a40f1607cc6d8). Sandbox kept for resuming: `~/.cache/opensf-work/enemy7` (game copy, pfx, seed, results/).

## Done
- Commit 368f4f1: enemy missiles. Original's arrow (read from the option object in process memory): speed = record w47 (50), start distance = w48 (200), draw height = w46 (250); old code had them rotated. Arrow is built in the effects pass, so its first tick is the NEXT tick (`missile_t.wait_tick`). en_ranged now 579/579 non-spark draws, 4 enemies identical; en_arrow0..3 (single archers) match. en_melee 1073/1073 still OK.
  The old doc claim "an object made during the pass is ticked in the same pass" is wrong for option objects built via the 0x42fdc0 queue (docs/formats.md ~4075 not yet corrected).
  difftest: compare.sh now passes the ORIGINAL's title-loop draw count (10 or 11, varies run to run) as OSF_TITLE_DRAWS (was fixed 11 and caused false divergences); MISSILE_PROBE=1 logs option objects (tickrun.py TICKRUN_MISSILES, `missiles.log`, `.t` per-frame arrows); DIFFTEST_DISPLAY_BASE sets the first Xvfb display; scenarios en_arrow0..3.
- Uncommitted WIP (committed in the WIP commit that carries this file):
  - Holes: the original crashed on the en_hole fixture because mkfix put char -1 in the model list (fixed in mkfix.py). Holes are ordinary enemy objects (vtable 0x476d98) and the AI picks (0x45cc2b) once PER TICK each. OpenSF now gives holes their Control.aid brain (play_world.c) and ticks them in scenario-file order with a NULL caf (sfplay.c, `eorder`). Result before the logger edit: en_hole 1560/1560 draws identical.
  - Enemy knockback (0x45bb20): integer r = (total-t)*120/total, point via sf_geom_point_from_angle on the angle stored at stagger start (`hit_ang`, replaces hit_ux/uy). Built but NOT yet verified by a scenario.
  - sfplay.c enemy/AI/rect loggers now skip inactive slots instead of stopping at the first one (holes sit in the last slots). enc.py then failed with KeyError: 1 (osf enemies.log starts at tick 1? check the log head; possibly the replay prints tick 0 first) - was investigating.

## Open
- en_caster: with the title-draw fix, 156 draws match, then OpenSF's companion draws one extra walker-goal roll at tick 145. Cause is upstream: the player is hit twice in two ticks (script trap at frame 95, shaman spell at 96). OpenSF restarts the stagger (time 5, push) at the second hit; the original's state 4 lasts only ~3 ticks (frames 95..97, panim.log) and pushes (+115,-34),(+105,-31) vs OpenSF's r=120,96,72. Player pos differs from frame 97 on (orig 90801,5223 vs OpenSF 90801,5224), the companion follows, roll count differs. Look at the player stagger start 0x443cb0 when state is already 4 (not restarted? time summed?). Belongs to the player-hurt/companion owners; just noted.
- en_heavy: walker agent's. en_bat matched 2334 up to the last tick (one walker-goal draw at frame 587, end of run).
- Task 5 (player blows: enemy hurt/death/drops per kind) not started. Idea: scenario with F9 then right-click on a fixture enemy (see fight.in), compare enemy.log/draws.

## Resume
```
cd <worktree>; export DIFFTEST_WORK=~/.cache/opensf-work/enemy7 DIFFTEST_DISPLAY_BASE=150 SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
tools/difftest/enemy.sh tools/difftest/scenarios/en_hole.in [--only osf]   # builds fixture, runs both
python3 tools/difftest/sites.py $DIFFTEST_WORK/results/en_hole build/sfplay --seq   # first differing draw
python3 tools/difftest/enc.py $DIFFTEST_WORK/results/en_hole                        # enemy positions / AI fields
```
--only osf needs the original's results already in the dir (it reads its title draw count). Run enemy.sh one scenario at a time (it rewrites the sandbox Scenario.Mct).

## Next steps
1. Fix enc.py/logger tick start, confirm holes and knockback (en_melee, en_bat, en_caster after change), run the full verification list (build zero warnings, ASan/UBSan, scenario rc124 runs, --test-script/--test-foes etc.; none run yet after the changes).
2. Document in docs/formats.md (arrow words, wait_tick, holes ticking, knockback, title-draw count, correct the same-pass claim).
3. Player stagger on a second hit (above), then task 5.
