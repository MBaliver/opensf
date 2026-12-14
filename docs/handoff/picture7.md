# Handoff: picture round 7 (name entry, title anchor, credits)

Branch `worktree-agent-a9ff0cb2e85307fb1`, off master 7e7bf32. Numbers are % of pixels differing (tolerance 24),
each before/after pair measured against the same stored original run.

## Commits
- 31a012a Replay: menu keys type their character into the name box.
- 725d923 Credits roll as the original; the difftest OpenSF game copy links ShadowFlare.exe.
- f15f365 Title anchor by the title object's own tick; a rebuilt title takes its smoke phases from the logic thread's stream.
- (this file) handoff and verification.

## Findings
1. **The new character lost its typed name (harness bug).** In `play_replay.c` the text event that menu keys should
   send sat under `case OP_TEXT`, behind an `e->op == OP_KEYDOWN` test, so it never fired. The name box stayed empty and
   OK did nothing. The event now goes out with the key-down and keeps the script's spelling (`key B` types `B`).
   title_new: n_typed 0.2 -> 0.0, n_mode 33.7 -> 0.0, n_mode_hover 33.7 -> 0.0.
2. **Credits (ScrollLock, 0x412380).** Three causes:
   - The harness's OpenSF game folder (`$WORK/osf/game`) had no ShadowFlare.exe. `staff_load` reads the credit
     strings from the exe, so the roll never started. setup.sh now links it.
   - Phase: the key handler 0x4026e0 (window thread) sets the clock 0x48d760 (game object 0x482df4 + 0xa96c) to 0.
     0x412380 draws at t and only then counts, so the first frame shows t = 0. OpenSF counted first and was one tick
     (2 px) ahead. Fixed with `g_win.staff_new`.
   - Layer: 0x412380 is called from the frame (0x41f383) after the bar is drawn, so the lines run OVER the HUD.
     OpenSF clipped them under the bar. draw_staff is now called after draw_hud.
   credits (world %): c02 0.6 -> 0.0, c03 1.9 -> 0.0, c04 3.5 -> 0.0, c05..c08 3.7 -> 0.0 (c07 0.1). HUD: 0.3..1.0
   (bar sparks and belt icons).
3. **Title anchor.** The title object is 0x482770 + 0x5bc = 0x482d2c (built by 0x420c40, called from the state
   switcher 0x4023d0). +0x0 is the fade count, +0x10 the tick (drawn, then counted at 0x4218ee). The handoff's 0x4833b0
   was wrong. tickrun.py publishes any address through `TICKRUN_ADDR`. For `# start: title` scripts, run_original.sh
   puts t = 0 at title tick 0 (`TITLE_T0=N` moves it); the events then go by the wall clock, and events.log shows the
   title tick. OpenSF's menu clock now starts 2 ticks in (`OSF_MENU_AHEAD`, default 2, was -6), calibrated on one
   original run (n_main at ahead 0/2/4/-2: 2.7/0.0/0.9/4.8). The title counter stops at Character Creation.
   title_new: n_main 8.9 -> 0.0, n_hover_new 2.0 -> 0.0. Fresh title.in run: all shots 0.0 except t_back_title 0.6.
4. **A rebuilt title's smoke stream.** The draw trace shows the first title's 10 start phases (0x420d98) on a thread of
   their own, but a title built again (BACK from Character Creation) is built by the logic thread. Its 10 draws follow
   the first title's 10 smoke restarts (0x4218c2) in that stream. OpenSF now draws a rebuilt title's phases from sf_crt.
   Verified: at the same title tick (38) n_title_again matches at 0.04%.
5. **Partner bar text (round 5's 7% HUD):** already fixed. partner_orders (fresh original run): HUD 0.3..1.1%; the rest
   is bar sparks and belt icons, and the partner text is identical. No cursor-shape difference showed in title_new,
   title, credits or visual. The tooltip border was skipped (the items agent fixed it).

## Still open
- n_title_again 1.7 / t_back_title 0.6: the original's rebuilt title starts about 3 ticks later in wall time than
  OpenSF's (BACK press to title tick 0: about 24.7 ticks against 21). The smoke matches when the ticks agree. My guess
  is the time it takes to load the title's assets on the logic thread; this is not confirmed. A harness fix would
  re-anchor when the title counter restarts.
- n_slide_mid 8.9: the original's slide is 2 ticks (10 px) further along. The select page has no counter we read yet
  (find the select object near 0x482770 the same way and anchor by it).
- visual.in v06/v07 15.5: after the click that ends the Visual, the original walks the player for the 4 ticks the button
  stays held (ticks 389..392, 5 u a tick). OpenSF takes one step. This is the held-button walker path after a modal
  closes (sfplay.c in_s / the walker), left to the walker agent. Aligned by the 3 px camera offset, 1.7% remains.
- partner_orders o04..o07 world 1.4..3.4: the companion's position (gameplay).

## Verification (final build)
Zero warnings (normal and ASan/UBSan builds). ctest passes. With the ASan build, scenarios 00000000, 00000001,
00010001 and 01000000 each end rc 124. `--test-script`, `--test-input`, `--test-title` and
`--title --test-slot 0 --test-flow exit` each end rc 0. No sanitizer reports in the logs.
