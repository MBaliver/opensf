# difftest: the original ShadowFlare against OpenSF, by execution

Runs the ORIGINAL `ShadowFlare.exe` headless (Wine inside a private Xvfb), drives it and OpenSF
(`sfplay`) with the same input script from the same save, and compares, tick by tick: every `rand()` draw
and who asked for it, the pictures, the sounds, HP and MP, positions, and the save at the end. Every
`compare.sh` run writes its own `report.md`.

```sh
cmake -S . -B build && cmake --build build          # sfplay and sfinfo
export DIFFTEST_WORK=/tmp/opensf-difftest             # scratch dir, default as shown
# DIFFTEST_DISPLAY_BASE=140 picks the private Xvfb display range (default 90); OSF_TITLE_DRAWS=10 if the original shows 10 title draws (0 matching draws means retry with it)
tools/difftest/compare.sh tools/difftest/scenarios/walk.in
# -> $DIFFTEST_WORK/results/walk/{orig,osf}/..., report.md, diff_<shot>.png
```

Needs `wine` (tested: wine-11.23, system), `Xvfb`, `xdotool`, `xwd`, `ffmpeg`, `python3` with numpy and
Pillow. About 40 s a run of the original, one scenario ~ 1.5 min.

| script | does |
|---|---|
| `setup.sh` | one-time sandbox, idempotent (called by the others) |
| `run_original.sh INPUT OUTDIR [--slot N] [--load-wait SEC]` | the original, driven by xdotool |
| `run_osf.sh INPUT OUTDIR [--slot N] [--seconds S]` | OpenSF, `sfplay --replay`, offscreen (`OSF_SECONDS` = the timeout, default 60; `SFPLAY` = the binary) |
| `compare.sh INPUT [--no-run] [--only orig\|osf]` | both, then `compare.py` -> `report.md`; `enemy.sh` does it for a scenario with `# fixture:` lines |
| `record.sh SCEN...` | records originals afresh into `$DIFFTEST_BASE/results`; can run several at once |
| `round.sh OUT JOBS [SCEN...]` | OpenSF against those recordings, `JOBS` at a time (all 145 by default); one verdict line each |
| `net2.sh SCEN OUT` | two OpenSF on 127.0.0.1: the host plays the scenario, the client watches; both position logs |
| `compare.py`, `waitscene.py` | the comparison; the "LOADING is over" detector |
| `tickrun.py`, `patch_trace.py`, `xin.py` | starts the original and reads its memory; the `rand()` and sound trace of the sandbox exe; the input injector |
| `sites.py RES SFPLAY --seq` | the draws, one by one: index, asking function, tick. `--score` only counts equal indices: it does **not** see two sides drawing in another order |
| `sounds.py RES --list` | the sound effects, by clip and tick |
| `scenarios/*.in` | the 145 input scripts |
| `../sfsetscen` (built with `sfplay`) | writes a copy of a save that resumes in another scenario: `build/sfsetscen IN OUT 0 0` = Remote Town. Every `.in` names its area with a `# seed ID SPAWN` line (or `scenario=` in its `# mksave:` line), so the result does not depend on where `$DIFFTEST_WORK/seed/0000.Ssv` stands |

Looking at a round (`look/`, each takes result directories, `OUT/*/results/*`):

| script | shows |
|---|---|
| `pairs.py SFPLAY RES...` | which OpenSF function sits at each `rand()` caller of the original; a rare pair is a different order inside the tick |
| `picrank.py MIN RES...` | every picture that differs by MIN % or more, worst first |
| `sndsum.py RES...` | per clip: matched, missing, extra, shifted |
| `vitals.py RES...` | the ticks where HP or MP differ |
| `badrec.py BASE/results` | recordings that stalled (record those again) |
| `zoom.py OUT.jpg BASE SCEN:SHOT...` | the busiest window of a difference, enlarged |
| `phase.py`, `shift.py`, `first.py` | which frame, or which offset in pixels, a region of the picture matches best |

A round is finished when nothing in these lists is unexplained. Look at the pictures: a percentage hides small
things (a two-line name drawn as one was 0.1 %).

## Safety and what the sandbox is

* Never your display: `run_original.sh` starts its own `Xvfb :NN` (first free from 90) with
  `DISPLAY=:NN`, `WAYLAND_DISPLAY` unset. Pictures are `xwd -root` of that Xvfb, cropped to the 640x480
  window (found with `xdotool getwindowgeometry`) and converted by ffmpeg.
* Sound off: `WINEDLLOVERRIDES=...;winealsa.drv,winepulse.drv,winejack.drv,wineoss.drv,winecoreaudio.drv=d`
  (Wine falls back to its null driver); OpenSF runs with `SDL_AUDIO_DRIVER=dummy`.
* The real game folder and the Steam Proton prefix are only read. `setup.sh` copies the game to
  `$DIFFTEST_WORK/game` (reflink copies) and then
  * replaces `ShadowFlare.exe` and every DLL that has a `*.orig.bak` by that backup (the installed exe,
    `RKC_UPDIB.dll` and `RKC_DBFCONTROL.dll` are widescreen-patched),
  * removes `ddraw.dll` and `ddraw.ini` (cnc-ddraw), so DirectDraw is Wine's own and the game is 640x480,
  * keeps its own `Save/` (a copy of `Save/0000.Ssv` + `.Bmp`, kept in `$DIFFTEST_WORK/seed`, never copied back),
  * uses its own `WINEPREFIX=$DIFFTEST_WORK/pfx` (win64, `mscoree,mshtml,winemenubuilder` disabled).
* Every run resets `Save/` and `SFlare.Cfg` of the copy. The scripts kill only their own Xvfb and
  `wineserver -k` of their own prefix (trap on exit).
* The original is started `ShadowFlare.exe /w` (windowed). Its input is delivered by xdotool to that
  Xvfb. Two things it needs that are easy to miss: a **mouse press must be held ~150 ms** and a **key
  press ~150 ms** (shorter ones are lost: the game polls), and the **window must be focused**
  (`xdotool windowfocus`; there is no window manager).

## What a run does

1. Original: waits for the title, then clicks the same positions OpenSF's title code uses: LOAD GAME
   (320,402), the slot's card, OK (585,456), SINGLE MODE (320,246). `waitscene.py` polls the screen until
   the HUD bar appears (LOADING over): that instant is **t = 0** of the script (`--load-wait` adds a delay).
   OpenSF: `sfplay --save Save/0000.Ssv --save-out OUT/Save/0000.Ssv --replay FILE` starts in the world;
   t = 0 is its first frame.
2. The script's events run at their times; `shot` takes a picture.
3. `Save and Exit` in the script writes the save: the original's own `Save/0000.Ssv`, OpenSF's `--save-out`.

## Input script format (`--replay FILE`, `run_original.sh INPUT`)

One event a line, `#` starts a comment, times in **ms from t = 0, non-decreasing**, mouse positions in
640x480 game pixels. Same file for both runners.

```
T move X Y            mouse to X,Y
T click X Y [l|r]     move at T, press at T+300, release at T+450 (left by default)
T down [l|r]          T up [l|r]
T key NAME            press at T, release at T+150;  keydown / keyup for held keys
T shot NAME           picture of the frame at T: NAME.png (640x480 game area)
T end                 stop (OpenSF leaves the loop; the original is left to the cleanup)
```

A script with a `# start: title` line starts at the Title Screen instead of a loaded save. Its t = 0 in the original
is the instant the title object's tick (`0x482d3c`, published by tickrun.py via `TICKRUN_ADDR`) was 0 (`TITLE_T0=N`
moves it); the events then go by the wall clock. OpenSF's menu clock starts `OSF_MENU_AHEAD` ticks in (default 2,
calibrated on title_new.in: n_main and n_hover_new 0.0%). A title built again after Character Creation starts ~3
ticks later in the original than in OpenSF (wall time; unexplained, perhaps its asset load).

Key names are xdotool's (`Escape`, `Return`, `space`, `Tab`, `F1`..`F9`, `Shift_L`, `Control_L`,
`Caps_Lock`, arrows, a single letter). Constants (300/150/150) are in `play_replay.c` and
`run_original.sh`.

**Clock.** In OpenSF the replay clock is the game's own: frames that ran a 33 ms tick x 33 ms
(`SF_TICK_MS`). OpenSF paces its ticks on the wall clock, so this equals wall time (measured 33.0 ms per
tick), but it is deterministic about *when* the event meets a tick. The original is paced by its own timer;
`run_original.sh` fires events by the wall clock (3 ms jitter, logged in `events.log`: planned and actual).
OpenSF's `replay: shot at tick N (world ticks M, T ms)` lines in `osf.log` give each shot's tick.

## The `--replay` hook in sfplay

`src/platform/sdl3/play_replay.[ch]` (parser, event feeder, shot writer) plus a few lines in `sfplay.c`
(option, one call before `SDL_PollEvent`, one before the frame upload, `replay_free`). Events are pushed
with `SDL_PushEvent`; the mouse position is also warped (`SDL_WarpMouseInWindow`), because the game reads
`SDL_GetMouseState`. Pictures go to `$OPENSF_REPLAY_OUT/NAME.ppm` (the frame with the cursor, before the
window scaling). No game logic is touched. Run it offscreen:
`SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy sfplay --fps 60 --save S --save-out O GAMEDIR --replay FILE`.
Needs the OpenSF video config of `run_osf.sh`: 640x480 (`opensf-video.cfg` in the cwd, written by
`setup.sh`), every OpenSF extra switch off, Display Darkness off (the original under Wine draws no darkness overlay, so it would never match).

## Determinism: what is and is not controlled

**The original's clock is read, not guessed (`tickrun.py`).** The original's game object is static (0x482df4) and
its frame counter (`+0xa0a4`, 0x48ce98) goes up once per 33 ms logic tick. `run_original.sh` starts wine through
`tickrun.py` (inside `unshare -Ur`: the exe is a process of the wineserver, not ours, so reading
`/proc/PID/mem` needs CAP_SYS_PTRACE in a user namespace of our own; without `unshare` it falls back to the wall
clock), which writes the counter to `OUT/tick`. Every script event is then fired when the counter reaches
`t0_tick + (t + 16) / 33`, so an input meets the same tick as in OpenSF (whose replay clock is also ticks x 33 ms).
A tick that does not move for 0.4 s (load screen, game exited after Save and Exit) hands over to the wall clock.
`events.log` has `planned_ms actual_ms tick+N op ...`; the report shows the original's tick next to each shot.

**The rand() stream is read too** (`RNG_PROBE=0` switches it off). The original never calls `srand`: the CRT
starts `holdrand` at 1 in each thread's `_tiddata` (`{tid, thandle, errno, doserrno, fpds, holdrand}`, `+0x14`), so the
count of `rand()` calls is the number of LCG steps from seed 1. `tickrun.py` finds the logic thread's block (tid small,
thandle -1, holdrand a state of the first 3M draws), and logs `tick draws...` to `OUT/rng.log`; OpenSF logs `tick
draws` of `sf_crt` (`OPENSF_RNG_LOG`, set by `run_osf.sh`). Section 4 of the report compares them at the shots.
OpenSF seeds `sf_crt` with 1 (`--seed N` for others), the same stream.

**One patch, in the sandbox copy only** (`setup.sh`, never the real folder): `RKC_DBFCONTROL.dll`'s
`GetFramePerSecond` (0x10001ab0, `8b 41 70 c3` = `mov eax,[ecx+0x70]; ret`) is replaced by `mov eax,30; ret`. The
HUD bar sparks (0x4039f0) draw `rand()` once per free slot of `2 * fps` slots, two bars, every logic tick, and `fps` is
the MEASURED paint rate: the original's `rand()` stream would depend on how fast Wine paints. 30 is the logic rate
(about 120 draws a tick; 60 would overflow the 128-entry slot arrays and hang the game). Checked byte by byte,
idempotent.

How the two runs are lined up:

* **Load.** The original's 376 draws before its first logic tick are 11 of the title loop, 127 enemy phases and 238 of the save loader
  (it builds every item of the save as a new, rolled item first). `run_osf.sh` passes `--skip-draws 11` (the title loop's draws, because
  `--save` starts in the world). The title constructor's 10 draws are on another thread's stream and never reach `sf_crt`.
* t = 0: the original's is the tick at which `waitscene.py` sees the HUD (T0, written to `events.log`); `compare.sh` passes it to
  `run_osf.sh --t0 T0` (`OPENSF_REPLAY_T0`), so OpenSF fires an event at tick T0 + 1 + (t + 16) / 33, the same state.
* **Events at the original's ticks** (2026-12-14): `compare.sh` hands OpenSF `osf_events.py`'s rewrite of the script
  (`OSF_EVENTS`, default `orig/events.log`; set it empty to replay the planned times): each event at the tick it fired at
  in the original (`tick+N`), and a mouse press or release at the frame the game took it (`orig/input.log`, tickrun's
  `TICKRUN_INPUT`: the player's input block `+0x3f8` words `+0x8`/`+0x10` left held/pressed, `+0x24`/`+0x2c` right,
  logged when they change) minus one. The original fires late now and then (`tick+402` for a planned 400) and takes a
  fired press 2..3 frames later in about one click in ten (seen: `tick+400` taken in frame 403 in three scenarios of
  one batch, `tick+300` in 303 in `hunter_fire1`); with planned times those showed as "cast timing" differences.
* **Memory watch:** `TICKRUN_WATCH=ADDR,[PTR]+OFF,..` (hex or decimal) makes `run_original.sh` log those dwords to
  `orig/watch.log` as `epoch_ms v..` whenever one changes (-1 for a null pointer). Title scripts always log the creation
  page's `0x482d9c`/`0x482da0` (the portrait slide counter, `0x423ca0`) to `orig/page.log`; `events.log` notes the t0 epoch.
* **Lost trace records** (fixed 2026-12-14): the rand() cave takes its ring slot (`lock xadd`) before it writes the
  record, so `tickrun.py` could copy a slot still all zero; the record then had thread 0, fell out of the logic
  thread's stream and every later index was one short (`mage_cast3`: one bar spark "missing" at frame 130).
  `tickrun.py` now copies up to the first record whose thread field is unwritten; `trace.py` keeps an all-zero record
  of an older run in the logic stream (frame 0, so it is in no per-frame list and the score skips it).
* **Sound** is compared by what the game asks `RKC_DSOUND::Play` for (`orig/sound.log`: frame, clip, pan, volume, caller), not by listening.
* **The key and mouse log.** `orig/input.log` and `orig/keys.log` hold the frame each press was taken in. When the original stalls, the
  recorder keeps the script's gaps between events (before 2026-12-22 it fired the late ones all at once, and a click could be lost).
* **The scene as the engine holds it.** `TICKRUN_SCENE=FILE` writes every screen object: block (S = the map's, D and E = the frame's two),
  number, position, sheet, pattern, status, height, sort box, object number, opacity and tint; every 90 ticks or at
  `TICKRUN_SCENE_AT=T,T,..`. The quickest way to settle why a picture differs.

**The trace has no lost records.** The cave claims a record slot (`lock xadd` on the count) before it writes it, the
`_tiddata` word last; `tickrun.py` copies only records whose `_tiddata` is written. Runs made before 2026-12-14 can hold
an all-zero record (copied half-way): `trace.load` keeps it as a draw of its neighbour's thread and frame, so the
original's indices do not fall one short from there on (the former "+-1 spark glitch").

**Event lag and the load frame.** compare.sh runs OpenSF with the events at the frame the original took them (lag 0) and
one tick later (lag 1) and keeps the better. The lag is the same for every press: a world click and the Save-and-Exit YES
both act on the frame after the one their press is taken in (`en_ranged`: YES fired at tick 585, taken in frame 586,
the save key draw `0x44c9b2` in frame 586 before its sparks). What looked like a window press taken a frame early in `warp`
(474/475 at lag 1, 475 with the YES at lag 0 by hand) was the map load: the original loads a new map in a frame of its own
(the frame counter moves; that frame has the save key and the item rolls and no world tick, no sparks), OpenSF loads it at
the end of the trigger's tick, so after every warp (and every respawn after a fall) OpenSF's tick number was one behind
the original's frame number and every later event acted one frame late. `sfplay` now runs that frame as a tick of its
own with no world in it (`load_tick`, warrior10/drops10, for a gate and the respawn alike), so the replay clock counts
it with no extra step: a second count on top of it (query10's `replay_ticks++` at the load) put every later event a frame
early (`death` 674, `warrior_road` 663, `w99000003_0` 1077 until 2026-12-15's fix-b3). At lag 1: `warp` 480/480.

**After `end`.** The original keeps running ~3 s after the script's `end` (`run_original.sh` waits for a Save and Exit,
~90..120 frames). `OSF_END_EXTRA=MS` (run_osf.sh, `OPENSF_REPLAY_END_EXTRA`) keeps OpenSF running that long past `end`,
so `sites.py --score` compares the whole of the original's run (the area scenarios use 4500).

**Speed.** OpenSF's side runs on virtual time (`OPENSF_REPLAY_VCLOCK`, a frame every 1/60 s with no waiting), so a run
takes as long as the CPU needs and does not depend on the machine's load; `OSF_VCLOCK=` runs it on real time (same scores,
checked on 10 scenarios). When the original's run has `orig/input.log`, compare.sh runs OpenSF once at event lag 1
(`OSF_LAGS="0 1"` tries both, as runs without input.log do); the best trial is kept, not run again.

## Frame pairing

OpenSF's `--replay` draws at the end of the tick (no sub-tick interpolation). Each shot also writes the five ticks before and
after (`NAME_m5.ppm` .. `NAME_p5.ppm`); `compare.py` keeps the closest (shown as `frame m1/p1`). One tick off is the normal jitter
of the recorder's screen grab; more than two is a finding or a stalled recording. The default `opensf-video.cfg` uses click
range 3, as the seed `SFlare.Cfg`, and the engine-fault fixes that are on by default (`fix_crowd`, `fix_props`) are off here.

## Enemy scenarios (`enemy.sh`, `enc.py`, `mkfix.py`)

Boss maps: a scenario's `# spawnat: SCENARIO X Y` line makes `compare.sh` move spawn 0 of that map's sandbox `Scenario.Mct` to (X, Y), and `# bosspatch: ATK HP` also sets every rank-100 enemy's melee and spell powers and HP (`mctpatch.py`; the pristine file is kept as `.orig` and put back before every other scenario). `python3 -I mctpatch.py MCT --list` prints a map's spawns and enemies (rank, HP, melee powers, position).

`enemy.sh scenarios/en_X.in` reads `# fixture:` lines (`AINAME:char:index:dx:dy[:capatk[:drop]]`; capatk 0 keeps the attacks, drop sets the drop table row), rewrites the sandbox's `Scenario/00000001/Scenario.Mct` (pristine copy kept as `.orig`) with those enemy records and runs `compare.sh`; `TICKRUN_MINENEMIES` (default: number of specs) is how many enemy objects the memory probe waits for. `enc.py RESULT_DIR` prints the first frame where each enemy's position or AI fields differ. `sites.py RES build/sfplay --cnt` lists frames whose non-spark draw count differs (walker-goal rolls excluded).

**Item template lists** (`TICKRUN_ITEMS=FILE TICKRUN_ITEMS_AT=F1,F2,..`, passed through `run_original.sh`'s environment):
at those frames tickrun.py writes the item manager's five template lists (`[0x48ce14] + cat * 4`, linked by `+0x8c`) as
`frame cat n id:rarity:level:weight:mask ...`, to check what the drop and shop pickers (`0x465500`) can choose from.
`TICKRUN_SCENERY=FILE` writes, at frames 5 and 30, `frame addr x y l t r b` of every scenery object (vtable `0x476de8`)
with its display box (`+0x20..+0x2c`), the rectangle the display sort uses. `MISSILE_PROBE=1` logs the option objects'
boxes the same way (`missiles.log`).
