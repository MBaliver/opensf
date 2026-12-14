# Player state round 1 (pstate1): stagger on a second hit, bowgun second shot, Warrior melee

Branch `worktree-agent-aa5e7852edcc0706a` (off master 24fb361). Sandbox `~/.cache/opensf-work/pstate1`.

## Commits
- `ab3d698` Player stagger: a later hit zeroes the stagger time; mkfix surveys 00000001's pristine Mct.
- `585b65c` cherry-pick of the warrior2 WIP (8de2054): war_* scenarios, OPENSF_PANIM_LOG, mksave `dur=`.
- `856678a` Player: a left click on an enemy out of reach chases it (walker mode 1) and strikes at the end of the chase.

## Findings (original addresses)
1. **Stagger on a second hit (`0x443cb0`, `0x435870`).** The hurt routine zeroes the stagger time `+0x324` on every
   call, after the wear rolls and before the HP test, unless the player is in a petrified stagger. If the stagger roll
   then fails, the time stays 0. The state function (`0x435870`) turns time 0 into counter 0, time 1. On the next tick
   it pushes the full 120 units and ends. In `en_caster` the trap staggers at frame 95 and the shaman's spell (roll
   failed) cuts it at 96. Pushes are 120 then 120, and the wall clips the second to about 110, which explains the
   (+115,-34),(+105,-31) seen. OpenSF: `game.hurt_cut` (play_game.c `game_player_struck`, cleared when a stagger
   starts); the player step in sfplay.c sets `phurt_t 0, phurt_time 1`.
2. **Harness bug (mkfix.py).** The fixture survey read every scenario's current `Scenario.Mct`, including 00000001's,
   which is the previous fixture after the first run. So every `enemy.sh` run after the first one picked different
   enemy records (an enemy's HP went 300 -> 400) and `--only osf` reruns no longer matched the stored original (en_caster
   scored 40 instead of 157 on an unchanged build). It now surveys `Scenario.Mct.orig` for 00000001. **Other agents'
   `--only osf` reruns of fixture scenarios have been affected by this too.**
3. **Bowgun second shot (bolt_wear): nothing to fix in master.** Every bolt's absorption roll lands on the original's
   frame (189, 210, 234, 259, 283, 307, 331, 380) up to the last one. The last one is at 406 in the original and 404 in
   OpenSF only because the original received that press 96 ms late (events.log: planned 13100 ms, delivered 13196 ms;
   the earlier presses came 4 ticks before their state, this one 6). The "15 vs 21 ticks" in the task was the hold_req
   bug that round 6 already fixed (`0x4488c0` evaluated only while the state is free).
4. **A left click on an enemy out of reach (`0x449240` kind 2).** If the weapon is not a bow and the box gap is above the
   reach (159, `+0x3f4`), the click sets up walker mode 1 toward the enemy object: range 150 (`+0x3f0`), jitter 0. Every
   tick the goal is the enemy's spot of that tick, without restarting the walker. While the gap is above 150 one
   `rand() % 100` is drawn (`0x454412`, case 1 of `0x454310`). When the walk ends, the arrival check
   `0x449240(target, 1)` starts the weapon's blow at the enemy (`0x4497f3`) whether it is in reach or not. OpenSF walked
   a fixed path to the click-time spot, drew nothing and swung 9 ticks later. That was the war_axe f210 divergence: not
   the hurt (the state timeline after the hurt already agreed), but the chase.
   OpenSF: `chase_enemy` in sfplay.c.
   (The right click `0x449a40` does not walk. It sets the blow state directly, as OpenSF already does.)

## Scores (non-spark draws agreeing, same stored original run before/after)
| scenario | before | after | note |
|---|---|---|---|
| en_caster | 157 | 267 | player positions equal for the whole run; next: frame 228, the original draws 0x42b680 (Plasma effect `0x42b540`, a bolt every 4 ticks) that OpenSF does not: enemy spell/effect area |
| bolt_wear | 497 | 497 | first mismatch = the original's late input delivery (above) |
| war_axe | 400 | 671 (all) | positions equal |
| war_melee1 | - | 415 (all) | fresh original run, after only |
| war_dagger | - | 817 (all) | fresh original run, after only |
| war_fsword | - | 664 (all) | fresh run; the wall slide of the warrior2 notes did not show up in this run |

## Still open
- en_caster frame 228: Plasma (0x42b540..0x42b860) draws one more `rand()` in the original (enemy caster effect).
- boss_dusty "first Warrior blow three ticks late": not run. It needs the hand-patched 00010004 Mct and a level-20 seed
  (scratch tools that are not in the repo). The right click does not walk in the original (`0x449a40`), so this round's
  chase fix does not explain it.
- An enemy that dies during a chase: OpenSF keeps walking to its last spot. In the original, the walker case 1 finds no
  target and ends, and the arrival check finds nothing. Not modelled.
- The warrior2 handoff's other items (Warrior skills, volley, durability break, female, Novice 4->5) were not started.

## Checks run (final build)
Zero warnings; ASan/UBSan build (separate dir) with no sanitizer reports; ctest 2/2; `timeout 6` on 00000000,
00000001, 00010001 and 01000000 gave rc 124; `--test-script`, `--test-input`, `--test-input-live`, `--test-foes`
(`--crop`), `--crop-fight 30` and `--test-drug` all pass.

## Resume
```
export DIFFTEST_WORK=$HOME/.cache/opensf-work/pstate1 DIFFTEST_DISPLAY_BASE=300 SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy TMPDIR=$DIFFTEST_WORK/tmp
tools/difftest/enemy.sh tools/difftest/scenarios/en_caster.in --only osf
python3 -I tools/difftest/sites.py $DIFFTEST_WORK/results/en_caster build/sfplay --seq
```
Before a non-fixture scenario on map 00000001 (bolt_wear, hunter_*), copy `Scenario.Mct.orig` back over the sandbox's
`Scenario/00000001/Scenario.Mct`. enemy.sh leaves the fixture in place.
