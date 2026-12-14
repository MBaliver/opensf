# Handoff: the female character and the finale (2026-12-14)

Branch `worktree-agent-a2ca0033b26f9fbef` (off master 4d99486). Sandbox `~/.cache/opensf-work/female9` (display base 1300).

## Commits
- 1b396b9 Finale: `epilogue.in`, mksave `quest=N:V`, talk box Enter/Space after the world tick (0x458080), catalog 0x458080 / 0x417bd0, formats.md finale notes
- 8fb3769 Female: `female_walk/war/death/mage/hunter.in`, `title_female.in`; status row labels (0x405750), ESC on the name (0x423ca0), the fall's first tick (0x435b60), pick box while fallen, replay typed keys; formats.md "the female character and the finale", catalog rows
- (last) this file

## How the finale is reached
`# mksave: 6 30 scenario=1000000:0 save=11:1 quest=10:2` (Cold Svalt Town, QUEST10 = 2 = Gargoyles beaten, SAVE11 = 1). Walk right (click 600,200), click the Captain (Alex, 12000000) at 530,150, Return twice:
MSG1000030 (SAVE11 = 2, a gold pile at his feet), MSG1000031, then `[TALKEND]` runs `C_MOVABLE` + `STARTVISUAL 0`: `Waiting.njp` pattern 4,
120-tick fade, input locked to tick 300, a click closes it, the game goes on (no credits, no photo, no save of its own). OpenSF's credits after
the epilogue stay behind "Credits after the Last Epilogue" (off). The original's `0x417bd0` is called from the world draw `0x4030f0`.

## Findings (fixed, confirmed against the original)
- Talk box keys (0x458080) are read in the player's input step 0x443494 next to the click's 0x457fa0: Enter/Space now take effect after the world
  tick like a click. Before, `[TALKEND]` ran one tick early (the Captain's wander roll one frame early, the epilogue fade one tick ahead).
- Status window first row (0x405750): class name = the engine's space-padded strings (" Hunter ", " Warrior", " Witch ", " Wizard ", "Mercenary";
  table index sex x 17 + class) from (22, 42), the hero name at (92, 42), black copies at +1,+1. OpenSF centred the class on x 48 and put the name at
  94 ("Witch" 5 px off, "Warrior" 1 px, name 2 px; affects the man too).
- Character creation (0x423ca0): ESC on the name sets the highlight `+0x48` back to 0 (the man) whoever was chosen.
- The fall (0x435b60): its first state tick (the one that throws the item) also draws frame 0 and moves the counter; OpenSF held frame 0 a tick
  longer. The respawn wait is one shorter (`DEATH_WAIT - 1`) so the town's load still comes one frame ahead of the original's sparkless load frame,
  the convention every OpenSF warp follows (keeps the draws in order). Same for the man (`death.in`).
- The pick box (0x416bb0) is drawn while the player lies fallen.
- Harness: `play_replay.c` had the typed-character push (what the name box reads) inside the OP_TEXT case (merge damage), so `key a` in a
  `# start: title` script never typed: the name box stayed empty and OK did nothing.
- Her voice on the fall is 0xe (OpenSF `OPENSF_SFX_LOG=1`, `--test-clock 30 --test-fall`); blows 0x63..0x65 by code. The harness has no sound.

## Scores (same stored original run before and after; world % of pictures; draws = non-spark draws index for index)
| scenario | draws before -> after | pictures before -> after |
|---|---|---|
| epilogue (new) | first diff frame 544 (Captain's wander one frame early) -> no difference (219/219) | e11 2.4 -> 0.1; e04/e05 mean abs 0.8/1.8 -> 0.8/0.8 (0.0 % at tolerance; the original paints a tick late); save field for field equal, `.Bmp` 0.0 % |
| title_female (new) | (title screens are not tick-synced) | n_typed 0.2 -> 0.0, n_mode 33.0 -> 0.0, n_mode_hover 33.0 -> 0.0, n_esc 15.8 -> 0.0, n_back_hover 15.8 -> 0.0; n_slide_mid 5.4 (man 7.5 too), n_main 6.9 / n_title_again 2.3 (title animation) |
| female_walk (new) | all equal | all <= 0.4; f_status 0.2 -> 0.1 (labels now on the original's pixels) |
| female_war (new) | 415/415 | 0.8 / 0.3 / 1.1 (blow effects, as the man's war_melee1) |
| female_death (new) | 666/666 before and after; fall frames one tick late -> aligned | d02/d03 0.8/0.7 -> 0.7/0.6 (pick box) |
| death (man, rerun) | 229 (an extra OpenSF draw at tick 495, before the fall, not looked into), load frame 733 before and after; fall frames aligned | - |
| female_hunter (new) | 292, then the 6th shot two ticks late in the original: its press landed at tick+301 for 300 (harness) | <= 0.7 |
| female_mage (new) | 371, then a `00000001` script trap the man's mage_cast1 misses too (368 in the same sandbox) | 1.0 / 0.4 / 1.5 (man 1.3 / 0.8 / 1.5) |

## Checks
Zero-warning build (build/ and an ASan/UBSan build in `~/.cache/opensf-work/female9/build-asan`), ctest 2/2, smoke 00000000 / 00000001 /
00010001 / 01000000 rc 124 with both, `--test-script`, `--test-input`, `--test-title`, `--crop-epilogue`, `--crop-endgame` rc 0. The ASan
smoke runs with `SDL_VIDEO_DRIVER=offscreen` report LeakSanitizer leaks inside unknown modules (the GPU driver the offscreen renderer
loads); with `SDL_VIDEO_DRIVER=dummy` or `SDL_RENDER_DRIVER=software` there are none. No UBSan reports.

## Open
- n_slide_mid (the portrait slide mid-way) differs for both sexes: the title screens have no tick sync.
- Behind the 00000005 gate the original hides a goblin and the companion that OpenSF draws faded (occluder fade, picture area).
- `death.in`: OpenSF's extra draw at tick 495. `mage_cast1` / `female_mage`: a script trap in 00000001 a frame apart.
- The `windows` scenario (man) was not rerun after the status-row fix; expect the w_status labels to match now.
- Sound is not compared by the harness (gendered clips checked only in OpenSF's log).
