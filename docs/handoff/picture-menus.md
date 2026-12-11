# Handoff: picture round 6 (title, select, shop, level-up, ...)

Goal: with every OpenSF option off, every screen looks 1:1 like the original at 640x480 (compare pixel by pixel with tools/difftest). Area: title and its pages, load/save, shop, storage, level-up/class-change message, dialogue, death/respawn, visual scenes, epilogue; then re-run every old scenario and report numbers.

## Done (branch commits; numbers = % pixels differing, tolerance 24)
- a4efe20 harness: `# start: title` scripts. `--title --replay F` drives the title and the character select (play_replay.c menu hooks `replay_menu_*`, called from play_title.c / play_select.c); run_original.sh / waitscene.py `--title` anchor t=0 at the first lit frame; run_osf.sh uses `OPENSF_REPLAY_MENU_AHEAD` (default -6 ticks, calibrated; the original's first lit frame is ~6 ticks after its first tick, jitter +-3 run to run). mksave.c gained `expleft=N scen=ID:SPAWN hp=N`.
  Results (scenarios title.in, title_new.in): save list, hover, selection, delete-free pages, mode dialog, select page, name entry, ESC, back: 0.0% (thumbnail, cards, all text). Title main: only the smoke differs (title smoke phase depends on the +-3 tick anchor; at -6 it was 0.0% once). Slide mid-frame (n_slide_mid) 8.9% = tick phase only.
  Fixed: title "User:" name is the registry default (29 dashes, 0x401282..), not "OpenSF"; name box fill (128,128,128)@500 and blue (0,0,255)@500 caret (was black / grey): 0.8% -> 0.0.
  Level-up and class-change messages (levelup.in, classchange.in): 0.1-0.9%, class-change line identical.
- second commit: item tooltip had TWO blank rows under the title (duplicate fix from two merged rounds) -> one (shop_buy s05 8.2% -> 0.1%); tooltip and level-up frame: lines first, fill over them, frame (w+1,h+1) not (w+2,h+2) (level-up L01 col/row mismatch gone). play_ui.c:~1231, ~2890 (the latter unverified), play_game.c draw_levelup_msg.
- shop_buy s00-s07: 0.0-0.5 world, ~0.6 HUD (sparks). shop_services v00-v06 ok except v02 had the tooltip bug (fixed above, not re-run); v07 diverges (player walked elsewhere: gameplay, not picture). talk: positions diverge as before.
- Uncommitted at pause: replay key `Scroll_Lock/Delete/BackSpace`, scenarios credits.in, visual.in, death.in, warehouse.in (WIP, committed as WIP).

## In the middle of
- credits.in (ScrollLock rolls credits, 0x412380) and visual.in (resume in scenario 01000000, `# mksave: 6 5 scen=1000000:0`) were started via compare.sh; no result seen yet. death.in (mksave hp=1 scen=1:0) never run.
- Storage/warehouse: need an NPC/object whose script runs STORAGE (opcode 41). Remote Town Mct has an entry "  Warehouse  " but npcs.log lists only Ostare, Malse, Syria, Kerberos, Gravity, Dune, Harley. warehouse.in (click 50 125 at Harley) went to the wrong place (my screen mapping was off). Find the opener (sfinfo has no script dump; look in src/core/scs.c / opensf scripting) then script walk+talk.

## Open hypotheses
- Roof colour in shop_services v07 differs (original greener): may be a roof/see-through effect or fade; unexplained, check once the walk divergence is fixed.
- Original smoke/title anchor: could read the title object counter at 0x4833b0 (+0x0 fade 20..0, +0x10 tick) with tickrun.py instead of the first-lit-frame heuristic; my reader script did not work yet.

## Resume
```
cd <worktree>; cmake -S . -B build && cmake --build build
export DIFFTEST_WORK=~/.cache/opensf-work/picture6   # sandbox kept (529 MB game copy + wine prefix); delete when done
tools/difftest/compare.sh tools/difftest/scenarios/title.in     # also title_new, levelup, classchange, shop_buy, credits, visual, death
tools/difftest/compare.sh <scn> --only osf                      # rerun OpenSF only (reuses the original's pictures)
```
Reports: $DIFFTEST_WORK/results/<name>/report.md, diff_<shot>.png (orig | osf | diff). Never touch the real game folder; Xvfb :100+, sfplay offscreen.

## Next steps
1. Run credits, visual, death; fix drawing diffs; add storage/warehouse and dialogue/balloon scenarios.
2. Re-run all old scenarios (walk, fight, inventory, cast, pickup, warp, idle, windows, talk, shop_*) on the final build and put numbers in docs/formats.md ("Differential run, round 6"); update the catalog rows (CRLF) only for what the harness proves.
3. Verification list from the task (ASan build, scenarios rc124, --test-* hooks) was NOT run yet.
