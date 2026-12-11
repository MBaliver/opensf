# RE: where OpenSF differs from `RKC_FONTMAKER`, `RKC_FILE`, `RKC_MEMORY`, `RKC_WINDOW` and `RKC_DBFCONTROL`

Sorted by impact on play and on looks, highest first. Each entry: the original (function, address),
what OpenSF does (file:line in this worktree, master ee50672), the impact. Details of the original
are in `dll-small.md`. Checked against `src/platform/sdl3/play_ui.c` (text), `play_world.c`,
`sfplay.c` (window, loop), `src/core/upd.c`, `sfcfg.c`, `ssv_write.c`.

The honest summary: `RKC_FONTMAKER` draws nothing while the game runs (it only writes the two font
files when they are missing), so OpenSF's text is compared with **the shipped `Font01.njp` /
`Font00.njp` and with the engine's layout rules the DLL fixes (6 x 12 cell, 6 px advance)**, which
OpenSF already reads. The big-ticket item is the frame clock in `RKC_DBFCONTROL`; the text
differences are small (1 to 2 px) but affect every string. `RKC_FILE`, `RKC_MEMORY` and `RKC_WINDOW`
have nothing OpenSF has to copy; they are listed for the three or four behaviours they imply.

## 1. The game tick: one 33 ms-gated step on its own thread, render decoupled; OpenSF runs three clocks off the render loop (`RKC_DBFCONTROL` logic thread `0x10001bd0`, timer callback `0x10001c50`)

* Original: a high-priority thread runs the whole game tick (`0x4024a0` -> title `0x420e60`, select
  `0x421c50` or game `0x41e4f0`) and then waits until a 1 kHz multimedia-timer counter is **33
  counts past the end of the previous wait** (`Sleep(1)` polling): the period is 33 to about 35 ms
  (28.5 to 30.3 ticks a second), the tick's own run time counts against the 33 ms, a late tick is
  never made up. Rendering is on another thread, paced by the same ticks: a tick's packets are drawn
  while the next tick runs (one tick of latency), and **if the previous frame is still being drawn
  the new frame is dropped without slowing the logic**. The window thread does no game work.
* OpenSF: one loop on the render rate (`src/platform/sdl3/sfplay.c:2216-2230`, frame cap 3788-3792 or
  vsync 2195) with `dt` capped at 0.05 s, and independent accumulators: `0.033f` for windows and the
  vision tick, `SF_AI_TICK_MS = 33` with a catch-up of up to 5 ticks for enemies, missiles and
  spells, `1/30 s` for player timers, elapsed-time walking for the player (details and file:line in
  `r4-divergences.md` section 3).
* Impact: medium, and it is the one that reaches play. The original's real tick is **33-35 ms**
  (the 30.3 Hz figure used elsewhere is the upper bound), OpenSF's timers are 33, 33.33 and
  elapsed-time, so a long fight drifts by up to about 5 %; on a slow machine OpenSF catches up where
  the original slows down. A faithful mode needs a single fixed-step loop with a 33 ms step
  (a 33.5 ms average is the closest honest value) that runs the logic once per step and renders once
  per step; frames the original would drop (draw still busy) are not an OpenSF concern.

## 2. The window's close button is ignored in the original; in OpenSF it quits at once (`WM_CLOSE` in `0x402b30`)

* Original: `WM_CLOSE`, `WM_DESTROY`, `WM_ERASEBKGND` return 0 in the window procedure, so the close
  box, Alt+F4 and the system-menu Close do nothing. The game exits only through "Save and Exit" /
  "Save and Return to Title" in the ESC window and EXIT on the title, which post `WM_USER+6`
  (that path writes `SFlare.Cfg` and the save).
* OpenSF: `SDL_EVENT_QUIT` ends the game at once from the game loop (`sfplay.c:2295`, `goto done`)
  and from the title (`play_title.c:866`), select (`play_select.c:497`) and end screens
  (`play_endgame.c:153`), whether or not anything is saved.
* Impact: medium for the user, none for the rules. Closing the window in OpenSF loses the progress
  since the last save, which the original makes hard to do by accident. (An OpenSF switch would be
  the way to reproduce it: "ignore the close button".)

## 3. Text width is `6 n - 1` in OpenSF, `6 n` in the engine (`text_px_width`, play_ui.c:256-264) -- DONE

**DONE (2026-12-10).** `text_px_width` is `6 n`; the three callers that added the 1 back (`magic_text`, the compass text, the hero tag) lost it, so only the strings that were centred or right-aligned by the old width moved (by the engine's rule now).

* Original: the advance is the 6 px cell, no kerning; every layout rule in the exe uses `6 * n`
  (the text box `w = 6 * widest + 8`; the centred `Save and Exit` is
  `x = 0xb0 + (0x120 - 6 * n) / 2`).
* OpenSF: `count * 6 - 1`, which drops the last blank column of the last cell. Centred and
  right-aligned text computed from it is shifted right by half a pixel to a whole pixel (integer
  division), and the truncating loops (`play_keys.c:466`, `498`) cut one pixel later than the
  engine's cell count.
* Impact: low, visible: 0 or 1 px to the right on every centred string and 1 px to the right on
  right-aligned ones that go through `text_px_width` (the OpenSF-written screens: key page, volume
  panel, error lines `play_select.c:325`, `sfplay.c:3682-3696`). The engine-faithful windows that go
  through `win_text` with their own coordinates are not affected.

## 4. `draw_text`'s `y` is the capital's top, the engine's is the cell's top (`font_cell` play_ui.c:174-185, `win_text` play_ui.c:3854) -- DONE

**DONE (2026-12-10).** `draw_text`, `draw_text_alpha`, `draw_glyph` and `draw_shadow_text` take the cell's top. Every call site (about 120) was rewritten to keep its pixels (`y - 2`, literals folded) and then audited against the exe's `SetStringsPacket` rows where the exe has one: the item window's Total Gold (`0x408a80`, y 30) and the box-less windows already agreed (their authors had added the 2); **the character name box was 2 px high** (exe (194, 411), OpenSF had cell top 409) and is fixed. Right-aligned numbers: the engine draws them one digit per **8 px** (`0x405590`), OpenSF with the 6 px advance (status window, item window, store): **still different, not changed** (a separate port of `0x405590`). OpenSF's own screens (key page, volume panel, shop panel, error lines, title version line) keep their positions.

* Original: a glyph is a 6 x 12 cell placed at the text origin; the shipped Font01 has capitals on
  rows 2..9, small letters on 4..9, descenders to 11, so the visible capital top is origin + 2.
* OpenSF: `font_cell` starts the cell at `y - 2`, so `draw_text(y)` puts the **capital top at `y`**.
  `win_text` adds 2 back (`y + 2`, shadow `y + 3`) so engine coordinates work there, but every
  other `draw_text` caller that was given an engine coordinate (HUD, card game, name box, anything
  not through `win_text`) is 2 px high unless its author compensated.
* Impact: low (a constant 2 px), but easy to get wrong in a new window. Not audited call site by call
  site (not checked); the windows already ported are said in `formats.md` to match to the pixel.

## 5. `Font00.njp` is never loaded; its users draw with Font01 (`play_world.c:168`, `sfplay.c:544`) -- DONE

**DONE (2026-12-10).** Font00 is loaded with Font01 (`g_font0`, `text_face`). **Entry corrected:** the "card game" is not the blackjack but the title's *save cards* (`formats.md` "Card brightness"); the exe's `file 0` users are the name box (`0x423ca0`), the save cards (`0x421e10`, 28 strings), the delete-confirm lines (`0x4228b0`), the mission text (`0x40cea0`) and the top line of `0x41e4f0` (not ported). All of them but the last draw with Font00 now.

* Original: two faces, Font00 = MS Mincho 6 x 12 (lower case drawn as **small capitals**, upper case
  as 7-row serif capitals) and Font01 = MS Gothic 6 x 12 (mixed case, `FontMaker` `0x4016b0`).
  The name-entry box (`0x456550`, `formats.md`: 6 x 12 text at (194, 411)) and the card game's
  stats text use Font00 (`formats.md` lines 3253 and 3281); everything else uses Font01.
* OpenSF: loads Font01 only; Font00 users draw with Font01's glyphs (`g_font`), so the typed
  character name and the card game's labels have lower-case letters where the original has small
  capitals.
* Impact: low-medium (a visible change of letter shapes in two screens). Loading Font00 and a
  per-call `font` argument to `draw_text` would fix it.

## 6. Bytes `>= 0x80`: the engine shows katakana and Shift-JIS pages, OpenSF shows Latin-1 with its own accents (`draw_glyph`, play_ui.c:188-250)

* Original: single bytes `0xa1..0xdf` are half-width katakana in the shipped font; a lead byte
  `0x81..0x9f` / `0xe0..0xfc` plus a valid trail byte (`0x40..0x7e`, `0x80..0xfc`) is a 12 x 12
  glyph from patterns 1..64 (page = lead byte, 16 x 16 cells by trail byte). An invalid pair draws
  nothing (the generator skips it).
* OpenSF: reads UTF-8 and folds it to Latin-1 (`next_latin1`, play_ui.c:95), draws the base letter
  of the Font01 cell plus two rows of its own accent marks (pt-BR support), never reads patterns
  1..64, and converts Japanese strings to ASCII elsewhere (`scs_text_to_ascii`).
* Impact: none for the shipped English strings; it is OpenSF's translation feature, not a difference
  in the original's behaviour. Listed so nobody mistakes the Latin-1 rows of the font for accents:
  the original has none. With `Font01.njp` absent OpenSF falls back to its own 5 x 7 face
  (play_ui.c:221), while the original regenerates the file from the system's MS Gothic / MS Mincho
  (section 7).

## 7. Missing font files: the original makes them, OpenSF falls back (`0x4016b0`, `RKC_FONTMAKER::SaveNJPFile`)

* Original: if `Font00.njp` or `Font01.njp` is missing it writes it at start-up from MS Mincho /
  MS Gothic 12 px through GDI (1-bit, no anti-aliasing), 65 patterns, version `002`.
* OpenSF: never writes them; without the file it draws the 5 x 7 face (`play_ui.c:221-250`) and
  keeps going.
* Impact: none with the shipped game folder (both files are there, version 003). Only a stripped
  install would differ, and the look would depend on the machine's fonts in the original.

## 8. Window: resizable, letterboxed, own start mode; the original is a fixed 640 x 480 window or exclusive 640 x 480 x 16 (`RKC_DBFCONTROL::GetStyle/GetExStyle/GetPosition/Initialize`)

* Original: windowed = `WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX`, client **exactly 640 x 480**,
  not resizable; full screen = a `WS_POPUP | WS_EX_TOPMOST` window at (0, 0), DirectDraw exclusive,
  mode switch to 640 x 480, 16 bpp, a flip chain with one back buffer and a vsync-waiting `Flip`.
  The mode is `SFlare.Cfg` field 0 overridden by `/w` and `/f`. One instance only (named mutex).
* OpenSF: `SDL_CreateWindowAndRenderer(... SDL_WINDOW_RESIZABLE)` at `SCREEN_W * scale`
  (`sfplay.c:2191-2194`), desktop-fullscreen toggle, letterbox scaling, nearest-neighbour; the start
  mode comes from OpenSF's own cfg (`opensf-video.cfg`; `sfcfg.c:18` reads field 0 only as the
  default). No single-instance guard.
* Impact: look only, by design (OpenSF's video switches; with them at the original's values the
  picture is the same 640 x 480 one). 16 bpp output (RGB565 quantisation of the original's 24-bit
  frame in full-screen mode) is not reproduced: the original's full-screen picture has 5-6-5 colour
  precision, the windowed one 8-8-8. Not compared pixel by pixel (not checked).

## 9. DONE 2026-12-10: `SFlare.Cfg` is written by the original at exit; OpenSF now writes it too (`0x401d10`, `RKC_FILE::Create` mode 1)

**Done** (docs/formats.md, "`SFlare.Cfg` is written on exit"): `sfcfg_save` writes the sixteen words as the engine does on every exit, after copying the old file once to `SFlare.Cfg.opensf-bak`; "Screen Mode at Start" is now only the start mode. The text below is the original finding.

* Original: the ESC window's choices (screen mode, fade, shadows, darkness, click range, priority,
  volumes) are saved to `SFlare.Cfg` (64 bytes, truncating create) when the game exits through
  "Save and Exit" (the file in the game folder carries a recent timestamp).
* OpenSF: reads it (`sfcfg.c`, validation as the engine) as defaults and keeps the player's choices
  in `opensf-video.cfg`; it never touches `SFlare.Cfg` (`formats.md`).
* Impact: low; a deliberate choice (OpenSF must not change the original's settings file). A user
  who switches between the two programs sees the settings diverge.

## 10. Writes: the original truncates the target first; OpenSF writes a temporary file and renames (`RKC_FILE::Create` mode 1 = `CREATE_ALWAYS`; `ssv_write.c:207-214`)

* Original: save files and `SFlare.Cfg` are opened with `CREATE_ALWAYS` and written in place, any
  short write fails the whole save, the half-written file is left behind.
* OpenSF: `fopen(tmp)` then `rename` (`src/core/ssv_write.c:207-214`).
* Impact: none for play; OpenSF is the safer one and should stay so. Noted because the original's
  corrupt-save behaviour is a real thing a bug report may describe.

## 11. Focus: neither pauses; the original also stops polling input while inactive (`WM_ACTIVATEAPP` -> `0x482774`, read in `0x41e4f0` and `0x421c50`)

* Original: the tick runs whether or not the window is active; the input poll (`0x4562f0`) runs only
  while the flag is set, so an inactive window sees no new input but the world keeps going.
* OpenSF: no focus handling at all in the game loop (no `SDL_EVENT_WINDOW_FOCUS_*` handler); SDL stops
  delivering keyboard events to an unfocused window, and the world keeps going, the same as the
  original. Held-key state across a focus change was not compared (not checked).
* Impact: none known.

## 12. Sparks scale with the measured frame rate in the original (`RKC_DBFCONTROL::GetFramePerSecond`, used by `0x4039f0`)

* Original: the bottom bar allocates `2 * fps` spark slots, where `fps` is the number of frames
  painted in the last 1000 ms (30 on a healthy machine, fewer when frames are dropped).
* OpenSF: a fixed 60 slots (`formats.md`, "The bottom bar's animation").
* Impact: negligible; the original's rate is only 30 when drawing keeps up.

## 13. Screen clear colour: two scenes clear to a colour, not black (`RKC_DBFCONTROL::SetScreenClear` / `Clear`)

* Original: `Clear` / `SetScreenClear` are called 11 times in the exe. Nine pass no colour (black); two
  scene set-ups (the calls at lines 24922-24928 and 25102-25105 of `ShadowFlare.exe.c`, inside the
  title / select / game state builders) pass a colour and turn on the per-frame clear, so every
  frame starts from that colour and anything the tick does not cover shows it.
* OpenSF: composes into its own surface; which colour those two scenes use and whether OpenSF's
  background matches it was **not checked**.
* Impact: unknown, probably none (a colour that the scene's full-screen packets cover). Listed so the
  next reader of those two state builders looks at it.

## Audit 2026-12-10 (DLL pass)

DONE: 2 (close button ignored; "Window Close Button Quits" option, off), 11 (focus handled for sound only).

Audit 2026-12-11: 1 DONE (title and select also tick once a frame, no catch-up); 8 partly DONE (`/w` `/f` command line honoured). Left: 7 (missing-font generation, RKC_FONTMAKER rows stay documented), 6, 12, 13.
