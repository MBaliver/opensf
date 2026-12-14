# Handoff: difftest, the world, second half (01020001 .. 99000006)

## Goal
Differential-test OpenSF against the original on 18 scenarios (01020001..01050002, 99000000..99000006): spawns, traps,
chests, scenery, warps, scripts, death/respawn. All options off must equal vanilla. Harness: `tools/difftest`
(`compare.sh`, `run_original.sh`, `run_osf.sh`, `sites.py`, `tickrun.py`). Original runs only in the harness's private Xvfb;
never write the real game folder.

## Done
- 945ff44: Enemy Hole ticks (`hole_tick`, one choose draw per tick when awake). 01050000 matching draws 47 -> 746. Missile throw draws the `& 3` spark roll first (01030000).
- eb7aaf2: a lethal hit draws no stagger roll; the fall's first tick throws the worn item (99000003 frame 52/53).
- 62b04f5: dropped worn item / put-down held item keep their state (`world_spawn_drop_kept`, no re-roll of 48 states). Death scenario agrees through the fall.
- WIP commit (this one): shop hook so INITTRADE rolls every picked item before placement (`sf_shop_slot.seq`, `shop_roll_hook`); town load now 826 draws at tick 1, like the original. Scenario inputs `tools/difftest/scenarios/w<scen>_0.in`, `wdeath_99000003.in`; formats.md "Differential run, round 5".
- Verified: zero warnings, ASan/UBSan clean, the standard scenario/test list passes.

## Last first-mismatch per scenario (non-spark draws, contaminated by mid-run rebuilds, re-run needed)
01020001 #72 (off by one idx, orig 4545d5 jitter); 01020002 #0 (click timing); 01030000 #384; 01030002 #215; 01040000 #280;
01050000 #340 (spark +-1 trace artefact); 01050001 #166 (enemy approach); 01050002 #524 (orig 4546e8 f648 vs OpenSF game_trap f654);
99000001 no enemies, picture 0.0 %; 99000003 #494 (orig key draw 44c9b2 f270 vs OpenSF run_bolt tick 123); 99000005 942, 99000006 903 matched before fixes (not re-measured).
Many "#0 off by one" are the title-loop 10/11 draw noise (`OSF_TITLE_DRAWS`).

## In progress / hypotheses
- 01050001: orig draws the walker jitter pair (4545d5/4545eb) at frames 34, 37; OpenSF does not, enemy approach differs. Enemy-AI agent's domain.
- Walker slides: 01020002 west run stalls at x 84422 (orig 84007), 01030002 88389 vs 88189, 01050000 first wander step (+12,-8) vs (+7,+12). Nav/walk code, owned by the walker agent.
- Respawn load into the Tower town: orig ~492 item rolls, OpenSF 292 before the hook fix; not re-measured.
- Orig draw trace has a +-1 spark glitch (01050000 frame 156, orig 119 vs 120): unexplained, possibly trace-ring artefact; shifts absolute indices.
- 99000003 #494: orig key draw at 44c9b2 vs OpenSF run_bolt.

## Resume
Sandbox kept: `~/.cache/sfdd_a114` (about 1.2 GB; delete when done). Contains work dirs w, w2, w3 (game copy, pfx, seed), `asan/` build,
`run.sh NAME SCEN SPAWN` (needs `WK=<workdir>`, retries OSF_TITLE_DRAWS), `batch.sh WKNAME scen:spawn ...`, `gen.py` (scenario input generator),
`tools/mksave` (`mksave in.Ssv out.Ssv SCEN SPAWN`, decimal scenario id). Build with `export TMPDIR=~/.cache/sfdd_a114/tmp`.
Example: `cd ~/.cache/sfdd_a114; WK=~/.cache/sfdd_a114/w3 ./run.sh wdeath_99000003 99000003 0`.
Then `python3 tools/difftest/sites.py RES build/sfplay --seq`. Do NOT rebuild while a batch runs.

## Next steps
1. Re-run all 18 areas cleanly (no rebuild mid-run), refresh the table above.
2. 01050001 enemy approach/jitter (enemy AI); 99000003 key draw 44c9b2; 01050002 trap timing.
3. Respawn load roll count; CREATEITEMTABLE roll order.
4. Hand walker mismatches to the walker agent.
5. Mark catalog rows verified only where the harness proves them.
