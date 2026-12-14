# Combat round 8 (combat8): volley, Warrior skills, durability break, Novice 4 -> 5, drugs in a fight

Branch `worktree-agent-a9d998cf36f2a66df` (master + `merge-items4`). Sandbox `~/.cache/opensf-work/combat8`.

## Commits
- `4b7eb69` Enemy stagger keeps its AI action and timer (0x45bb20); difftest `# kills:` for Increased-Power scenarios;
  hunter_volley(2), Warrior skill, durability and Novice 4->5 scenarios.
- `1d64c4d` Sonic Blade's blade first ticked on the next tick; the player's stagger push stops at enemy bodies; scenarios.
- drug_fight scenario; this file.

## Findings (original addresses)
1. **Enemy stagger and the AI (`0x459690`, `0x45bb20`, enemy tick `0x458f70`).** The hurt routine leaves the AI event
   `+0x204` and action `+0x1fc` alone. While the busy word `+0x254` is 1, the tick skips the choice (`0x45c9f0`) and the
   action (`0x459340`). The action timer `+0x208` still counts every tick (`0x459254`). The stagger's last tick sets
   state 7 and raises event 16 only if the event is -1. A cut approach therefore resumes. It is no longer walking
   (`0x45c8d4`: state != 8), so it raises its end event 10 on the next tick, and the choice comes one tick later than in
   OpenSF. OpenSF used to clear the event at the hit, freeze the timer, and raise 16 with the action dropped.
   Fix: `aid.c` `sf_ai_stagger_begin` / `_end`, and `play_game.c` (timer counts in ST_HIT, a walk ends).
2. **Sonic Blade (`0x43e5e0`).** The blade object is made inside the player's tick, so it is first ticked on the next
   tick, like a bolt. OpenSF struck one tick early. Fix: `born_in_pass` in `game_cast_own`.
3. **Player stagger push (`0x435870` -> `0x414990`, mask 0xff).** Enemy bodies stop the push. OpenSF tested walls only,
   so a Warrior pushed into a goblin went 70 units through it. Fix: `sfplay.c` P_ANIM_HURT uses `game_bodies`, as the
   lunge does.
4. **Hunter volley (`0x438a90`).** It agrees draw for draw. A volley does not set the hold-fire latch, and the held
   button keeps shooting. Increased-Power Mode needs the kill count `+0x1550`, which is not saved. The new scenario line
   `# kills: N` makes `tickrun.py` write N into the original's process memory in its first ticks (never into a file),
   and OpenSF sets `power_charge` (`OPENSF_KILLS`). **Open:** the target gather (`0x427ad0`, the engine's box query over
   judgement objects) does not list enemies in slot order. In hunter_volley2 three volleys matched slot order and the
   fourth (frame 158) was reversed, which swaps the arrows' random waits between the two golems. Neither slot order nor
   its reverse fits all four. It needs the DLL's query order (RKC_RPGSCRN).
5. **Durability break, melee (war_dur, Short Sword `dur=2`).** Nothing special happens at 0 in either game: no message,
   the chain goes on, and each landed blow still draws the 30 % wear roll. The weapon's base block (hit -20, attack -100)
   leaves the derived stats on the tick it reaches 0. Golem HP after each blow, the draws and the saves agree.
   **Bowgun (hunter_dur `dur=2`).** Each shot spends a point. At 0 the state still plays (state 0x14 four more times)
   and looses nothing. All 212 draws agree.
6. **Novice 4 -> 5 (novice_class5, `expleft=1`).** The kill levels him to 5 and the class becomes Warrior (6) in both.
   No offer window appears; at level 5 the change is automatic. The saves agree field by field, and the pictures after
   the level-up agree (0.1 %).
7. **Drugs mid-fight (drug_fight).** Belt keys 1 and 2 during a golem fight give the same draws (288/288), and the same
   belt refill from the bag (bag 17 -> 16) in both saves.

## Scores (non-spark draws agreeing; before/after against the same stored original run)
| scenario | before | after | note |
|---|---|---|---|
| hunter_volley | n/a (needs `# kills:`) | 408/408 all | |
| hunter_volley2 | 121 | 430 | then the gather order (finding 4) |
| war_sonic | 109 | 286/286 all | |
| war_heal | 239 | 238 | positions now equal after the push (they were 70 units apart); the rest is the original taking the 3800 and 5300 presses one tick late (both lags tried by compare.sh) |
| war_berserk | - | 298/298 all | |
| war_iceblast | - | 245/245 all | |
| war_counter | - | 365/365 all | |
| war_hellfire / war_medusa / war_explosion | - | 298 / 277 / 294 | everything up to Save and Exit, which the original takes 1-2 ticks later (harness) |
| war_dur | - | 309/309 all | |
| hunter_dur | - | 212/212 all | |
| novice_class5 | - | 272 | then a scenario-script `exec_move` draw one tick early (frame 227/228, not combat) |
| drug_fight | - | 288/288 all | |
| war_melee1 | 417 | 417 all | regression check (an earlier base run gave 163, not reproduced) |
| en_melee | 1123 | 1123 all | regression check |
| mage_cast2 | 401 | 401 | regression check (Sonic Blade change); first mismatch 0x42e3c1, frame 362, not touched |

## Still open
- The volley's target order (finding 4).
- novice_class5 frame 227: the scenario script's `exec_move` draws one tick before the original's `0x431c70`.
- war_dur picture: the golem's look in the frame differs (the original draws it lighter/translucent in d01); the draws agree.
- mksave `hp=` has no effect at level 50 (HP is not kept in the save), so war_heal lets the goblins hurt the player first.
- Sound (break/level-up clips) is not compared.

## Checks (final build)
Zero warnings (Release and ASan/UBSan in `~/.cache/opensf-work/combat8/asan`); ctest 2/2; `timeout 6` on
00000000/00000001/00010001/01000000 gave rc 124 (ASan build); `--test-script`, `--test-input`, `--test-input-live`,
`--test-foes --crop`, `--crop f.png --crop-fight 30 GAME 00000001`, `--test-drug` all exit 0 with no sanitizer reports.

## Resume
```
export DIFFTEST_WORK=$HOME/.cache/opensf-work/combat8 DIFFTEST_DISPLAY_BASE=900 SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy TMPDIR=$DIFFTEST_WORK/tmp
tools/difftest/enemy.sh tools/difftest/scenarios/hunter_volley2.in --only osf
python3 -I tools/difftest/sites.py $DIFFTEST_WORK/results/hunter_volley2 build/sfplay --seq
```
Before running a non-fixture scenario on map 00000001, copy `Scenario.Mct.orig` back.
