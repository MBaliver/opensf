# Magician spells round 2: handoff (WIP)

Goal: differential-test Counter Burst (19), Explosion (20), Elemental Strike (21), Mud Javelin (16), Transport (0), Identify (17) on open ground; higher spell levels (10/15/20); support spells; companion active; Counter Burst reflection. Avoid the enemy wall-slide (another agent). Options for non-vanilla behaviour default OFF.

## Done
- Found and fixed one divergence: the player's stagger roll while casting. The original (hurt routine, state test `0x15 < state < 0x25`) always staggers only in cast states 0x16..0x24 (spells 0..14). Spells 15..21 (Sonic Blade, Mud Javelin ... Elemental Strike, states 0x25..0x2b) roll the ordinary chance. OpenSF forced SF_FLINCH_ALWAYS for every cast: `game.hurt_mode` in src/platform/sdl3/sfplay.c now needs `pcast_spell` 0..14. Effect seen: Counter Burst cast, goblin hit at frame 53, original has no stagger/push (player stays put), OpenSF pushed him 330 units and the companion then woke. After the fix mage_cast4 (old fixture) agrees on every non-spark draw site through frame ~145.
- New scenarios (not yet run to completion, except an earlier mage_cast4 variant): tools/difftest/scenarios/mage_cast4..9.in (4: Counter Burst+Explosion; 5: Elemental Strike+Mud Javelin; 6: Transport+Identify; 7: Fire Ball L20 + Explosion L15; 8: Elemental Strike L10 + Flame Strike L20; 9: companion active (space) + Energy Shield + Fire Ball L15). They use `# mksave ... scenario=1:0` and `# fixture:` goblins (enemy.sh).
- Not yet verified: the full checklist (zero warnings built ok; ASan, scenarios rc124, --crop-fight, --test-* not run), catalog untouched, docs/formats.md not yet updated with the stagger finding.

## Key harness finding
The HUD spark draws make the original's rand() index drift against OpenSF after ~150 frames (spark count per frame jitters by a few). After the drift, `sites.py --seq/--score` fail and value-dependent branches (hit/miss, extra spark 20 %) differ by noise, not by bug. Judge by `sites.py RES build/sfplay --cnt N` (per-frame site lists) only up to the first index drift (`--seq` shows it, compare osf index vs orig index). So keep scenarios short: cast early (500 ms), enemies arriving before frame ~140. Also: with no enemy in reach a cast draws nothing, so fixtures are needed (plain mage_cast3 has no enemies near the spawn; its "292 draws" were mostly goblin walk goals).

## Resume
- Work dirs kept: ~/.cache/opensf-work/spells2/{w,w1,w2,w3} (sandbox games, Wine prefixes; w = first, w1..w3 for parallel runs). Delete when done.
- Helper: /tmp/claude-1000/s/333485451971/scratchpad/runsc.sh WORKNUM SCENARIO (may be gone): `export DIFFTEST_WORK=.../spells2/w1; tools/difftest/enemy.sh tools/difftest/scenarios/mage_cast4.in; python3 -I tools/difftest/sites.py $DIFFTEST_WORK/results/mage_cast4 build/sfplay --cnt 30`. ~2.5 min per scenario, 3 in parallel is fine (separate DIFFTEST_WORK each).
- Player cast states: state = 0x16 + spell id (ptgt: `PTGT=1 enemy.sh ... --only orig`, log orig/ptgt.log col 3).

## Next steps
1. Run mage_cast4..9 (first runs were interrupted by the pause); read `--cnt` and `--seq` up to the drift; fix real differences (spell level damage/MP/duration, Counter Burst reflect draws 0x44418d, Explosion/Elemental Strike draws, companion active casts).
2. Add the stagger finding to docs/formats.md (Magician spells section), mark confirmed.
3. Open question: companion woke in OpenSF after the player was pushed (partner choose at tick 63, state 3) while the original's inactive companion stayed put until hit; probably only a consequence of the stagger bug, recheck once a hit pushes the player in the original.
4. Full verification checklist from the task, then commit per milestone.
