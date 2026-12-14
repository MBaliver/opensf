# Warrior melee and skills, round 2 (handoff, paused)

Goal: compare Warrior melee/skills, Hunter volley, durability-0 break (0x452910/0x450080), female player (sprites, sounds),
class-change offer at Novice 4->5 against the original (tools/difftest). Options for non-vanilla behaviour default OFF.
Final checks still to run: zero warnings, ASan, scenarios 00000000/00000001/00010001/01000000 rc124 at timeout 6, --crop-fight rc0,
--test-script/--test-input/--test-input-live/--test-npc/--test-drug, fight/cast/hunter_fire1 scores.

## Done (WIP commit on this branch; no game-rule code changed yet)
- Tooling: OPENSF_PANIM_LOG in sfplay.c (tick chart t atk_n kind dir hp; run_osf.sh sets it), mksave `dur=N` (weapon durability, word 47).
- Scenarios (tools/difftest/scenarios): war_melee1 (Warrior 15 Short Sword, goblin+golem fixture next to spawn), war_axe (W30 Battle Axe 4000000, noshield),
  war_fsword (W30 Fighting Sword 5000000), war_dagger (W15 Dagger 100). Script: F9, right-click chain, plain left clicks, two-button, held right, held left.
  Fixtures units: ~16 world units per pixel; goblin at dx 900 walks to the player.
- Results (non-spark draws agreeing, `sites.py --score`): war_melee1 415 (all, incl. kill at tick 113, golem hurt, facing/state timeline of panim.log identical);
  war_dagger 826 (all, no difference); war_fsword 565 (first diff frame 389); war_axe 412 (first diff frame 210).
- Findings: the chain/blow/hold/two-button draws and kill timing match for the dagger and short sword. Not yet looked at: the hurt-pose picture differs in w02 of war_melee1 (orig sprite looks different from OpenSF at hurt counter 5; draws equal).

## Open divergences
1. war_fsword frame 389: player RUNS with held left toward cursor into a wall. Original walker state (pdump +0x378..): slide 4 / back 1 (right along a wall) then at x=94640 turns to slide 2 / back 4 and slides +y for 5 ticks, then slide 0 and +x again; the walker `start` is refreshed every tick (slide kept). OpenSF oscillates x 94640/94600 (steps back). Hypothesis: OpenSF's held-left re-aim (sfplay.c ~4136-4153 `player_path`, `sf_walk_start` when gx/gy change) or walk.c turn-about (opposite of back) differs; a DBGW fprintf in `player_walk_step` (play_game.c) printing cur/goal/slide/back before and after was the next step (removed; re-add).
2. war_axe frame 210: after a hurt (state 4) the original resumes walking toward the enemy clicked earlier (state 1 at tick 204, then 2, 3); OpenSF's hurt entry clears `path_n=path_i=0` (sfplay.c ~4468) and idles. Need the original's rule (0x443cb0 / click target +0x1264 persists?). Use TICKRUN_PTGT log (not enabled by default in run_original.sh).

## Not started
Warrior skills (mksave `spell=8:L,15:L,19:L,14:L quick=...`; Warrior 50 learns 4,5,6,8,14,15,19,20), Hunter volley (rolled only with +0x1554 Berserker/Power flag, class 5, 33%),
durability break (`mksave dur=2`, pstat.log has worn durabilities), female (`sex=0`, OPENSF_SFX_LOG; original has no sound log, compare screenshots + decomp ids), Novice 4->5 offer (`mksave 16 4 exp=near`).

## Resume
Work dir (kept): ~/.cache/opensf-work/warrior2 (game copy, results/, seeds/, osfonly.sh, batch.sh, bin/lsw weapon lister, bin/spl class spells).
Run: `export DIFFTEST_WORK=~/.cache/opensf-work/warrior2 TMPDIR=$DIFFTEST_WORK/tmp; tools/difftest/enemy.sh tools/difftest/scenarios/war_axe.in`
(scenarios run SEQUENTIALLY: the fixture rewrites the shared sandbox Scenario.Mct). OpenSF-only rerun: osfonly.sh NAME (copy in docs/handoff/warrior2_osfonly.sh.txt).
Per-frame draw sites: `python3 -I tools/difftest/sites.py $DIFFTEST_WORK/results/NAME build/sfplay A B`.
