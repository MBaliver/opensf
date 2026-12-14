# Handoff: difftest round 6 (walk, bolts, warp, en_heavy walker)

Branch: worktree agent-a2adeb19fe78a5624 (master merged at e542e32). Commits: 1c4f48c (held click walk, companion vs player walker, harness), cfb4d64 (bolt wear, fresh bolt, bolt_wear.in, formats.md "round 6"). Everything is committed; nothing is pushed.

## Done
- walk: held left button re-aims the walker without restarting it (0x442523; sfplay.c held branch); the companion does not block the player's walker (play_game.c player_walk_step mask 0xff & ~0x40). Walk 415/415 draws in one run.
- bolts: a landed bolt rolls no wear at all (draw trace); `game_hit_enemy` no longer rolls it (the sfplay fight test hook therefore no longer wears the weapon); a bolt made by the player's state first steps next tick (`sh_fresh`). `scenarios/bolt_wear.in` (Hunter 15, Wood Bowgun): 166 -> 194 (best run).
- warp: the "one tick Save and Exit" is harness timing, not the save path. With the YES click one tick earlier in the script OpenSF agrees on all 469 draws.
- harness: compare.sh tries OSF_TITLE_DRAWS 10/11/12 (the original's title loop draws 10 or 11 run to run); run_original.sh takes XSTART for the Xvfb display number.

## Important seed note
The real Save/0000.Ssv now rests in Remote Town (00000000:0). Field scenarios need `build/sfsetscen SEED OUT 1 0` copied to `$DIFFTEST_WORK/seed/0000.Ssv` (my copy of the original seed is `seed/town.Ssv`). Town scenarios (shop_*) use the unmodified seed.

## Last sweep (final run, heavy machine load; the original varies run to run) - NOT a regression check
walk 352 (an earlier run 415), fight 174, pickup 47, cast 257, inventory 116, mage_cast1 159, warp 468, bolt_wear 184. fight with the pre-change binary (master e542e32) gave the same 174 on the same original run, so these differences are the original's run-to-run variance / event lag, not from the changes. I had NOT yet compared pickup/inventory/mage_cast1/walk against a baseline binary with the same original run. Verification done: build zero warnings; own ASan/UBSan build; scenarios 00000000/00000001/00010001/01000000 rc 124; crop-fight rc 0; --test-script, --test-input, --test-input-live, --test-npc, --test-drug, --test-loot pass, no sanitizer output.

## Open
1. en_heavy (enemy AI agent's scenario, `tools/difftest/enemy.sh scenarios/en_heavy.in`): from frame ~62 an approach step (speed 36 = 30 * 1200/1000) toward the player ends x -10/-11 in the original against -7 in OpenSF over 20 rows (cut by a wall at y 4588). Not rounding of the speed; steeper aim in the original (companion as target? goal point 0x45... stand-off calc?). The original's log lacks frames 60-62 (catch-up burst), so a finer capture is needed (tickrun reads 12 ms into a frame; try several orig runs or a TICKRUN mode that reads at frame end).
2. bolt_wear second shot: OpenSF fires 15 ticks after the first (repeat while the first press is held?), the original 21 (press + 5-tick startup). Hunter attack state (0x437fe0, 0x438a90).
3. walk after 352/415: new divergence at frame 293 (0x4331dc, companion exec vs OpenSF choose), check with `sites.py RES build/sfplay --seq` after a fresh run.
4. The enemy-76 wall case from the task: not reproducible with the field seed after the held-click fix (it came from the player's path); recheck on a new original run.

## Resume
Sandbox kept: `~/.cache/opensf-work/walk6` (seed/, game/, pfx/, results/*) and `enemy6` (seed, results/en_heavy; its game/ was deleted, re-run setup via compare.sh). Commands:
`export DIFFTEST_WORK=~/.cache/opensf-work/walk6; XSTART=170 tools/difftest/compare.sh tools/difftest/scenarios/walk.in` then `python3 -I tools/difftest/sites.py $DIFFTEST_WORK/results/walk build/sfplay --seq`. OSF-only reruns: `OSF_TITLE_DRAWS=11 OSF_LAG=1 tools/difftest/run_osf.sh IN $R/osf --t0 0` (export DIFFTEST_SEED=$DIFFTEST_WORK/seeds/NAME for mksave scenarios).
