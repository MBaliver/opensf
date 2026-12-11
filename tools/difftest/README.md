# difftest: the original ShadowFlare against OpenSF, by execution

Runs the ORIGINAL `ShadowFlare.exe` headless (Wine inside a private Xvfb), drives it and OpenSF
(`sfplay`) with the same input script from the same save, and compares the saves, the pictures and
the timing. Every `compare.sh` run writes its own `report.md`.

```sh
cmake -S . -B build && cmake --build build          # sfplay and sfinfo
export DIFFTEST_WORK=/tmp/opensf-difftest             # scratch dir, default as shown
tools/difftest/compare.sh tools/difftest/scenarios/walk.in
# -> $DIFFTEST_WORK/results/walk/{orig,osf}/..., report.md, diff_<shot>.png
```

Needs `wine` (tested: wine-11.23, system), `Xvfb`, `xdotool`, `xwd`, `ffmpeg`, `python3` with numpy and
Pillow. About 40 s a run of the original, one scenario ~ 1.5 min.

| script | does |
|---|---|
| `setup.sh` | one-time sandbox, idempotent (called by the others) |
| `run_original.sh INPUT OUTDIR [--slot N] [--load-wait SEC]` | the original, driven by xdotool |
| `run_osf.sh INPUT OUTDIR [--slot N] [--seconds S]` | OpenSF, `sfplay --replay`, offscreen |
| `compare.sh INPUT [--no-run] [--only orig\|osf]` | both, then `compare.py` -> `report.md` |
| `compare.py`, `waitscene.py` | the comparison; the "LOADING is over" detector |
| `scenarios/*.in` | walk, fight, inventory |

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

* Same save, same start map, same inputs at the same ms, OpenSF's RNG is seeded with a constant: OpenSF
  runs repeat (up to the wall-clock/frame phase of when an event meets a tick).
* **The original cannot be made deterministic from outside**: its RNG is not seedable, its timer is wall
  clock, and Wine/xdotool add a few ms of jitter. Two runs of the original on the same script differ by
  ~1 % of the pixels before the first blow and ~20 % once a fight starts (the saves came out equal).
* t = 0 is aligned only to about +-100 ms (the polling of `waitscene.py`; OpenSF's frame 0).
* Not compared: sound; the original's world state beyond what the picture and the save show.
