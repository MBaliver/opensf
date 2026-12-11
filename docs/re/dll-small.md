# RE: the five small engine DLLs: `RKC_FONTMAKER`, `RKC_FILE`, `RKC_MEMORY`, `RKC_WINDOW`, `RKC_DBFCONTROL`

Source: Ghidra decomp `RKC_FONTMAKER.dll.c`, `RKC_FILE.dll.c`, `RKC_MEMORY.dll.c`, `RKC_WINDOW.dll.c`,
`RKC_DBFCONTROL.dll.c`, plus `objdump -d -M intel` of the DLLs in the game folder where the decompiler
lost arguments (the DBFCONTROL timer callback and draw thread, the `CreateSurface` description, the
`SetCooperativeLevel` flags) and of `ShadowFlare.exe` (the window procedure's jump table, the tick
callback). Read 2026-12-10. `confirmed` = read in the function or its disassembly; `guess` = inferred.
Where OpenSF differs: `dll-small-divergences.md`. The two shipped copies of `RKC_DBFCONTROL.dll`
(`.dll` and `.dll.orig.bak`) are byte for byte equal, so the decomp is the original code.

The game code of each DLL is the first few dozen functions (up to `0x10001c30` in FONTMAKER,
`0x10001230` in FILE, `0x10001160` in MEMORY, `0x10001520` in WINDOW, `0x10001cb0` in DBFCONTROL).
The rest of FILE, MEMORY, WINDOW and FONTMAKER is the statically linked MSVC C runtime, the same
code at other addresses as in `dll-table-dsound.md` section 3 (marked `library`, subsystem `crt`,
`crt_*` names in the catalog; section 6 below). DBFCONTROL links the C runtime dynamically
(`msvcrt`: `terminate`, `initterm`, `malloc`, `free` are import thunks), so only a few helpers follow
its game code.

How the exe uses them (confirmed, count of call sites in `ShadowFlare.exe.c`):

| DLL | functions the exe calls |
|---|---|
| FONTMAKER | ctor, `Initialize` (2), `SaveNJPFile` (2), dtor: all in `0x4016b0`, once at start-up and only when `Font00.njp` / `Font01.njp` are missing |
| FILE | ctor, `Create` (5), `Read` (25), `Write` (18), `Close`, dtor: `SFlare.Cfg` (read `0x401eb0`, write `0x401d10`), the save file (write `0x44b580`, read `0x44cac0`), `Item.Ibn` (`0x462f80`); `RKC_DSOUND.dll` also uses it for `.Voc`. `Seek`, `GetSize`, `GetHandle`, `operator=` are never called |
| MEMORY | ctor (19), `Allocation` (31), `Get` (195), `Release` (15), dtor (68), `GetSize` (1). `Copy`, `Clear`, `operator=` are never called |
| WINDOW | ctor (1, `0x4024e0`) and dtor (4, a no-op). `Show`, `Resize`, `VScroll`, `HScroll` are never called: the exe uses the object only as a plain struct for its window |
| DBFCONTROL | `Initialize`, `SetPaintFunction`, `StartAll`, `StopAll`, `GetDrawingFlag` (6), `GetCurrentDBF` (11), `Clear` (8), `GetFramePerSecond` (4), `SetClipRect` (3), `SetScreenClear` (3), `GetSurface` (2), `GetStyle`, `GetExStyle`, `GetPosition`, dtor. `Redraw`, `Draw`, `Paint`, `DrawEnd` and the thread bodies are called only from inside the DLL (and `Paint` / `DrawEnd` from the window procedure) |

---

## 1. `RKC_FONTMAKER.dll`: the font file generator

**What it is.** An offline tool inside the game: it draws the 256 single-byte characters and the
Shift-JIS double-byte characters with the Windows GDI into 8-bit DIB sections and writes them as a
pattern file (`NJudgeUniPat`), the `Font00.njp` / `Font01.njp` the engine then loads like any other
sprite sheet. **It does not draw text while the game runs.** Every string on screen is a sprite
packet cut from those two files (`SetStringsPacket`, the text box `0x456550`); glyph advance, line
height, colour, shadow, clipping and alpha live in the exe, not here. The shipped game folder has both
files (`System/Common/Pattern/Font00.njp`, `Font01.njp`, 325178 and 324485 bytes), so in a normal run
`0x4016b0` finds them (`RK_CheckFileExist`) and the DLL is never called. If a file is missing the
exe creates it, at first run, from the fonts installed on the machine.

### 1.1 The call (`0x4016b0`, confirmed)

For each missing file: `GetDC(hwnd)`, `Initialize(hdc, 6, 12, face)`, `SaveNJPFile(hdc, path)`,
`ReleaseDC`. Cell **6 x 12** for both. The face names are Shift-JIS strings at `0x47d104`
(**`ＭＳ 明朝`**, MS Mincho, for `Font00.njp`) and `0x47d0d0` (**`ＭＳ ゴシック`**, MS Gothic, for
`Font01.njp`). The same MS Gothic 12 px face is set as the IME composition font right after
(`ImmSetCompositionFontA`), with the IME context detached from the window.

### 1.2 Object (`RKC_FONTMAKER`, 0x2c bytes, confirmed)

| offset | field |
|---|---|
| `+0x00` | cell width (6) |
| `+0x04` | cell height (12) |
| `+0x08` | `HFONT` |
| `+0x0c` | `BITMAPINFO*` of the single-byte DIB (`GlobalAlloc(GPTR, 0x428)`: 0x28 header + 256 colours) |
| `+0x10` | pixel pointer of that DIB section |
| `+0x14` | its `HBITMAP` |
| `+0x18` | its row stride: width rounded up to a multiple of 4 (6 gives 8) |
| `+0x1c`, `+0x20`, `+0x24`, `+0x28` | the same four for the double-byte DIB: `BITMAPINFO*`, pixels, `HBITMAP`, stride (12 for 12 px) |

`operator=` (`0x100014c0`) is the compiler's 11-dword copy; the ctor zeroes the pointers; the dtor and
`Release` free the two bitmaps, the two info blocks and the font.

### 1.3 `Initialize` (`0x10001250`) and `CreateDIB` (`0x100012b0`, confirmed)

`Initialize(hdc, w, h, face)`: `Release`, store w/h, then
`CreateFontA(height = h, width = 0, escapement 0, orientation 0, weight 400, no italic / underline /
strike-out, charset = 1 (DEFAULT_CHARSET), out-precision 0, clip-precision 0, quality 0 (default),
pitch-and-family = 1 (FIXED_PITCH), face)`, then `CreateDIB`. A positive height is the cell height
including internal leading, so the glyph's ink position inside the 12 px cell is whatever the face's
own ascent gives (the shipped Font01 has capitals on rows 2..9, small letters 4..9 and descenders to
row 11, matching `formats.md`).

`CreateDIB`: two top-level 8-bpp bottom-up `DIBSECTION`s (`BI_RGB`, `DIB_RGB_COLORS`):
**w x h** (single byte) and **2w x h** (double byte). Both get the same colour table
(`SetDIBColorTable` on a memory DC): **index 0 = (0x40, 0x80, 0x40)** (a green, so that black text is
not index 0), **index 1 = white**, **indices 2..255 = black**. Any failed allocation returns 0.

### 1.4 Rendering one glyph (confirmed)

`DrawNormalFont(hdc, ch)` and `DrawDoubleFont(hdc, two bytes)`:

1. `DrawDoubleFont` first rejects an invalid Shift-JIS pair and returns 0: lead byte must be
   `0x81..0x9f` or `0xe0..0xfc`, trail byte `0x40..0x7e` or `0x80..0xfc`. `DrawNormalFont` accepts
   every byte (it always returns 1).
2. A memory DC is created, the DIB and the font are selected, `SetBkMode(TRANSPARENT)`.
3. The DIB is zeroed (index 0), `GdiFlush`, `TextOutA(hdc, 0, 0, bytes, 1 or 2)`, `GdiFlush`. No
   `SetTextColor`, so the text is the default black and GDI picks one of the black palette entries.
   With an 8-bpp palettized surface GDI does not anti-alias: every glyph is **1 bit**.
4. Normalisation pass over `w x h` (or `2w x h`): every pixel that is non-zero and is **not `0x7b`**
   (`'{'`) becomes **1**; zero stays 0. The `0x7b` exception is odd (a pixel with that index would
   stay as it is); nothing in the shipped fonts has it (their pixels are only 0 and 1, checked on
   both files), so it never mattered. Reason unknown.

So a glyph is a monochrome mask: ink = 1, everything else 0; the engine tints it with the colour of
the packet (see `formats.md`, "The engine's font").

### 1.5 `SaveNJPFile(hdc, path)` (`0x100014e0`, confirmed)

Writes an `NJudgeUniPat002` file through `RKC_FILE` (create mode 1, truncating) and returns 1 only if
every write worked (on a failure the file is left half written and the function returns 0, no
clean-up):

* 16-byte signature `NJudgeUniPat002\0` (the version the DLL writes; the shipped files are version
  **003**, which also has the two sizing hints, see below), then `i32 65` = number of parts.
* **Part 0**: 8 bpp, **96 x 192** (16 x 16 cells of 6 x 12). Cell `(c % 16, c / 16)` holds byte `c`
  (`0x00..0xff`; control characters are drawn too, as whatever the face has for them). Each cell is
  copied with `TransferToDIB(dst, x = 6 * (c % 16), y = 12 * (c / 16), cell, key = -1)`. It is
  written **uncompressed**: `i32 8, i32 w, i32 h, i32 0` then `stride * h` bytes. (Rows are bottom-up
  as in every DIB.)
* **Parts 1..64**: the Shift-JIS pages. Lead bytes `0x80..0x9f` (parts 1..32) then `0xe0..0xff`
  (parts 33..64); lead `0x80` and `0xfd..0xff` are not valid Shift-JIS, so their cells stay empty
  (`DrawDoubleFont` returns 0, nothing is copied). Each page is **192 x 192**: a 16 x 16 grid of
  **12 x 12** cells, trail byte `t` at column `t & 15`, row `t >> 4`
  (`x = 12 * (t & 15)`, `y = 12 * (t >> 4)`). Each page is LZ-packed with `RK_LzEncodeMemoryToMemory`
  (the `RCLIB-L` format of `formats.md`); when the packer reports success the part is written as
  `i32 8, i32 w, i32 h, i32 1` + header and payload (`0x10 + packed size` bytes), otherwise
  `i32 0` and the raw bytes. `GlobalAlloc`ed temporary, freed after each page.
* **Patterns**: `i32 65`, then for pattern `n` (0..64): `i32 1` entry, rect `(0, 0, 96 or 192, 192)`
  (96 for pattern 0), `i32 0` (palette), one entry `{a 0, part n, x 0, y 0, b 0, c 1000, d 1000}`.
* **Palettes**: `i32 1`, then 256 RGBQUADs: index 1 white, all the others zero. No name trailer.

Pattern `n` is part `n`, so pattern 0 is the 6 x 12 grid and patterns 1..64 are the double-byte
pages, in that lead-byte order.

**The shipped files are not this DLL's output.** Both are `NJudgeUniPat003`: the header `65 parts`,
then `i32 2377728` (= 96 x 192 + 64 x 192 x 192, the total pixel bytes) as the version-3 sizing hint,
and part 0 is **LZ-packed** here (the DLL writes it raw). So they were written by a later build of the
same tool (or repacked); the layout is compatible and `src/core/upd.c` reads both. Decoded, the pixels
are only 0 and 1 in both files. Font01 (MS Gothic) letters: `A` is a 4-wide capital at columns 1..4,
rows 2..9; digits are bold 5-wide; bytes `0xa1..0xdf` are the half-width katakana; `0x80..0x9f` hold
a few marks. Font00 (MS Mincho) draws the lower-case letters as small capitals (rows 4..9), the
upper case as 7-row serif-style capitals, and its digits are the same bold digits.

### 1.6 Small accessors (confirmed)

`GetNormalDDBitmap` (`+0x14`), `GetDoubleDDBitmap` (`+0x24`), `GetNormalDIBitmap` (`+0x10`),
`GetDoubleDIBitmap` (`+0x20`): return the field. `RK_LzEncodeMemoryToMemory` (`0x10001c30`) is the
import thunk of `RK_FUNCTION.dll`.

### 1.7 What this means for OpenSF's text

* The advance is the cell width, **6 px per character, no kerning**, line height = the cell height,
  **12 px** (both are the `Initialize(…, 6, 12)` arguments). `text width = 6 * n`, not `6 * n - 1`.
* A glyph's ink sits inside the cell (capitals from row 2). The engine places the cell at the text
  origin, so the visible capital top is origin + 2.
* Bytes `>= 0x80` are not Latin-1: single bytes `0xa1..0xdf` are katakana in the shipped font, lead
  bytes `0x81..0x9f` / `0xe0..0xfc` followed by a valid trail select the 12 x 12 page glyphs.
* Font00 and Font01 are different faces (Mincho small capitals, Gothic mixed case).

---

## 2. `RKC_FILE.dll`: a thin Win32 file wrapper

Object: 4 bytes, `+0` the `HANDLE` (0 = closed; a failed `CreateFileA` leaves `-1` there).

| fn | behaviour (confirmed) |
|---|---|
| `0x10001220` ctor | handle = 0 |
| `0x10001230` dtor | `CloseHandle` if non-zero (also on a stored `-1`, which fails harmlessly), handle = 0 |
| `0x10001000` `Create(path, mode)` | mode **0**: read, `GENERIC_READ`, share read, `OPEN_EXISTING`. Mode **1**: write, `GENERIC_WRITE`, no sharing, **`CREATE_ALWAYS`** (an existing file is truncated at once). Mode **2**: `GENERIC_READ | GENERIC_WRITE`, no sharing, `OPEN_ALWAYS`. Mode **3**: as 2 and seeks to the end (append). Any other mode returns 0. Returns 1 when the handle is not `INVALID_HANDLE_VALUE`. All with `FILE_ATTRIBUTE_NORMAL`, no security, no template |
| `0x10001100` `Close` | `CloseHandle` if non-zero (returns 0 when that fails), handle = 0, returns 1 |
| `0x10001130` `Write(buf, n)` | `WriteFile`; returns 0 if the byte count written differs from `n` (a short write is a failure), else `WriteFile`'s result |
| `0x10001160` `Read(buf, n)` | `ReadFile`; returns **0 on a short read** (so reading the last 4 bytes of a file one byte short fails the whole call), else `ReadFile`'s result |
| `0x10001190` `Seek(off, whence)` | whence 0 / 1 / 2 maps to begin / current / end; anything else returns 0; `SetFilePointer`, returns 1 unless it gives `0xffffffff` |
| `0x100011e0` `GetSize` | `-1` when the handle is 0, else `GetFileSize` (low dword) |
| `0x10001200` `operator=`, `0x10001210` `GetHandle` | copy / return the handle |

Gameplay impact (confirmed from the call sites, no new behaviour in the DLL itself):

* **Saves and the settings file are written in place.** `0x44b580` (the save) and `0x401d10`
  (`SFlare.Cfg`) both call `Create(path, 1)`, which truncates the existing file *before* the first
  `Write`; there is no temporary file and no rename. A crash, a full disk or a failed write midway
  leaves a truncated save. `SFlare.Cfg` is **written by the original**: all sixteen fields, 64 bytes,
  at game exit (`0x401d10`, the `WM_USER+6` path); the file in the game folder is rewritten by
  playing (its timestamp follows the last session).
* Every reader (`0x401eb0` for `SFlare.Cfg`, `0x44cac0` for saves, `Item.Ibn`) tests each `Read`:
  a short or failed read makes the whole load fail, with the rules already in `formats.md`
  (`SFlare.Cfg`: a bad file is rejected as a whole).
* A mode-0 open uses share-read only: the original cannot read a file another process holds open for
  writing.

---

## 3. `RKC_MEMORY.dll`: an owned `GlobalAlloc` block

Object: 8 bytes, `+0` size, `+4` the pointer (a `GMEM_FIXED` handle, which is the address).

| fn | behaviour (confirmed) |
|---|---|
| `0x10001000` ctor | size = pointer = 0 |
| `0x10001010` dtor, `0x10001020` `Release` | `GlobalFree` if non-null, pointer = 0, size = 0 |
| `0x10001040` `Allocation(n, zero)` | `Release` first (frees the previous block); `n < 1` returns null. `zero == 1` allocates with `GPTR` (`0x40`, **zero-filled**); any other value allocates with flags `0` (**uninitialised**). Stores size and pointer, returns the pointer (null on failure with the size left 0) |
| `0x10001090` `Copy(src, n, off)` | returns 0 when `n < 1` or `n > size - off` (**bounds-checked**, but `off < 0` is not checked), else copies `n` bytes to `block + off`, returns 1 |
| `0x100010e0` `Clear(byte, n, off)` | `n == 0` gives 0; `n < 0` means the whole block; the same bounds check; fills with the byte |
| `0x10001140` `GetSize`, `0x10001150` `Get` | size / pointer |
| `0x10001160` `operator=` | copies the two dwords (a shallow copy: both objects would free the same block) |

The exe uses only `Allocation`, `Get`, `Release`, `GetSize` and the ctor / dtor; `Copy` and `Clear`
are dead code. Of the 31 `Allocation` calls in the exe, 14 pass `zero == 1` (the 2 MB save buffer of `0x44b580`,
the 0x8c4-byte records, the `Item.Ibn` buffers, string buffers), 14 pass `0` (the per-record arrays
of 0x8b8 / 0xe0 / 0xdc / 0xd4 / 16 / 0x14 bytes at lines 20283..21430 of `ShadowFlare.exe.c`, which
look like loaders that fill them straight away) and 3 pass a variable. Which of the uninitialised
blocks are read before they are written was not traced (not checked). No gameplay impact is known:
nothing in the DLL itself depends on uninitialised memory.

---

## 4. `RKC_WINDOW.dll`: a scrollable-window helper the game does not use

The class is a generic "window with scroll bars" (the author's reusable library); the game keeps
the object as a **plain struct** for its main window and never calls a method except the ctor and the
(empty) dtor. The layout is confirmed from the ctor and from how `0x402520` fills it:

| offset | field |
|---|---|
| `+0x000` | `HWND` |
| `+0x004` | `HMENU` (`GetMenu`) |
| `+0x008` | class name, 0x100 bytes (the exe copies `"SHADOW FLARE"`) |
| `+0x108` | window title, 0x400 bytes (the exe copies `"ShadowFlare for Window98/Me/2000" (confirmed, the whole string)`) |
| `+0x508` | `WNDCLASSA` (10 dwords, style 8 = `CS_DBLCLKS`, window procedure `0x402b30`, icon resource 0x65, arrow cursor) |
| `+0x530` | shown flag |
| `+0x534` | scroll-bars-in-use flag |
| `+0x538` / `+0x540` | vertical / horizontal scroll position |
| `+0x53c` / `+0x544` | vertical / horizontal line step |
| `+0x548` / `+0x54c` | content width / height |

The ctor zeroes the strings' first bytes, the class block and the six scalars; the dtor does
nothing; `operator=` is a 0x154-dword copy (the whole 0x550-byte object).

Methods the game never calls (confirmed by the call list above): `Show(1)` is
`SetWindowPos(hwnd, 0, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_SHOWWINDOW)`, then
`Resize` if the scroll flag is set; `Show(0)` hides it (`SWP_HIDEWINDOW`). `Resize` sets the scroll
bars (range `content - 1`, page = client size) or clears them when the client is at least as big as
the content, and clamps the positions. `VScroll` / `HScroll(code, pos)` handle the `SB_*` codes
(0 line up, 1 line down, 2 page up, 3 page down, 4 / 5 thumb track, with the `-0x70000001` sentinel
meaning "read the thumb from `GetScrollInfo`"), clamp to `0 .. content - client` and call
`SetScrollInfo`.

### 4.1 The window, message loop and focus (all in the exe; confirmed)

The main window's behaviour is not in this DLL. What the exe does, from `0x4022e0`, `0x402520`,
`0x402b30` and the DBFCONTROL style functions (section 5.5); the rest of the start-up is in
`r3a-core-ui-combat.md`.

* **One copy only**: a named mutex `"SHADOW FLARE for WIN Denyusha ..."`; a second start returns 0.
* **Mode**: `SFlare.Cfg` field 0 (`this+0xb148`, which is the global `0x48d8b8`) is "windowed"; the
  command line overrides it afterwards (`/w` or `/W` = windowed, `/f` or `/F` = full screen; Shift-JIS
  double bytes are skipped). The same flag is both the window style and the DBFCONTROL mode.
* **Windowed**: `WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX` (`0x00ca0000`), ex-style `WS_EX_ACCEPTFILES`
  (`0x10`), default position, created 640 x 480 then resized by `0x401580` so that the **client** is
  640 x 480. **Not resizable, no maximise box.** Drawing goes through GDI (`BitBlt`).
* **Full screen**: `WS_POPUP` (`0x80000000`), ex-style `WS_EX_TOPMOST` (`0x08`), at (0, 0); DirectDraw
  exclusive mode at **640 x 480, 16 bpp**, a flipping primary surface with one back buffer (section
  5.3).
* **Message loop** (`0x4022e0`): `PeekMessage`; when the queue is empty `WaitMessage()`; otherwise
  `GetMessage` / `TranslateMessage` / `DispatchMessage`. It does **no game work and no timing**: the
  game tick runs on DBFCONTROL's logic thread (section 5). The loop ends on `WM_QUIT`
  (`PostQuitMessage` after `WM_USER+6`).
* **Window procedure** `0x402b30`, from the jump table at `0x402fa8` (messages 1..0x1c) and the
  compares: `WM_CREATE`, `WM_DESTROY`, **`WM_CLOSE`**, `WM_ERASEBKGND` and `WM_VSCROLL` (`0x115`) all
  return 0 and do nothing, so **the window's close box, Alt+F4 and the system-menu Close do not quit
  the game** (the exit is the options window's "Save and Exit" / the title's EXIT, which post
  `WM_USER+6`). `WM_SIZE` repaints; `WM_PAINT` runs `0x402920` (the present, which rebuilds a
  640 x 480 picture from the back buffer); **`WM_ACTIVATEAPP` (`0x1c`) stores `wParam` in
  `0x482774`** and returns 0; `WM_SETCURSOR` calls `SetCursor(NULL)` (hides the cursor) for a client-area position while
  the global `0x48d8d4` is negative (confirmed in the disassembly at `0x402bd0..0x402c28`: for a client position inside 640 x 480 with the global negative it calls `SetCursor(NULL)` and returns 0; every other case calls `DefWindowProc(WM_SETCURSOR)`); `WM_USER` (`0x400`) is the draw thread's
  "frame ready" message (by the shape of the calls): with `0x48d8d4 >= 0` it only calls `DrawEnd`, otherwise
  it takes the window DC and runs `RKC_DBFCONTROL::Paint(dc, mode)`; `0x401..0x406` and the
  keyboard / mouse / IME messages feed the game's input (not read here).
* **Focus**: the flag `0x482774` is read by exactly two functions, the game tick `0x41e4f0` and the
  character-select tick `0x421c50`; each calls the input poll `0x4562f0(DAT_0048d8b4)` **only while
  the flag is non-zero**. When the window is not the active application the tick still runs in
  full (logic thread, scripts, enemies, the clock), it just does not read new keyboard / mouse
  state, so the player's last polled input is not refreshed. **Nothing pauses the game when the
  window loses focus.** (DirectSound mutes the music itself when the window is not in the
  foreground, see `dll-table-dsound.md`.)
* **Cursor / IME**: `ImmAssociateContext(hwnd, 0)` detaches the IME, so typed text arrives as plain
  `WM_CHAR`.

---

## 5. `RKC_DBFCONTROL.dll`: the frame clock, the two threads and the present

**This is the game's heartbeat.** "DBF" is a double-buffered frame: `RKC_DBFCONTROL` owns two
`RKC_DBF` objects (each a 640 x 480 24-bit `RKC_DIB` plus the id of a `RKC_UPDIB` packet block and a
clip rectangle), a **logic thread** that calls the game's tick, a **draw thread** that renders the
queued packets and a 1 ms multimedia timer that is the clock.

### 5.1 Object layout (`RKC_DBFCONTROL`, 0x144 bytes; confirmed)

| offset | field |
|---|---|
| `+0x00` | draw enabled (`EnableDraw` / `DisableDraw`; `Draw` and `Paint` do nothing when 0) |
| `+0x04` | **drawing flag**: 1 from `Redraw` until `DrawEnd` (guarded by the mutex) |
| `+0x08` | running (set by `StartAll`, cleared by `StopAll`) |
| `+0x0c` | **current buffer** (0 / 1): the one the logic tick is building |
| `+0x10` | **millisecond counter** (incremented by the timer callback) |
| `+0x14` | "draw thread has work" flag |
| `+0x18` | logic thread's acknowledgement while stopped |
| `+0x1c` | `HWND` |
| `+0x20` / `+0x44` | `RKC_DBF` 0 and 1, 0x24 bytes each: `+0` `RKC_UPDIB*`, `+4` packet block id, `+8` the 24-bpp `RKC_DIB`, `+0x14` clip `RECT` |
| `+0x68` | frames painted since the last reset |
| `+0x6c` | windowed (the `Initialize` mode argument) |
| `+0x70` | **frames per second** as last measured |
| `+0x74` / `+0x84` | logic thread handle / draw thread handle |
| `+0x78` | multimedia timer id |
| `+0x7c`, `+0x80` | screen-clear flag and its colour |
| `+0x120`, `+0x124` | width, height (640 x 480) |
| `+0x128`, `+0x12c`, `+0x130` | `IDirectDraw`, primary surface, back buffer |
| `+0x134` | **tick callback** (the exe's `0x4024a0`) |
| `+0x138` | paint callback (`0x401510`, which forwards to `0x4026d0`) |
| `+0x13c` | mutex (unnamed `CreateMutex`) |
| `+0x140` | `HBITMAP` (windowed mode back buffer) |

### 5.2 Start-up: `Initialize` (`0x100012f0`) and `StartAll` (`0x10001a10`) (confirmed)

`Initialize(hwnd, updib, block0, block1, windowed, tick_cb, w, h, clip, clear_flag, clear_colour,
fps)`, called by `0x4016b0` with `windowed = SFlare.Cfg field 0`, the tick callback `0x4024a0`,
640 x 480, clip `(0, 0, 639, 479)`, no clear, and a 13th argument `0x1e` (30) **that the function
never stores or uses**: the rate is not configurable, it is fixed in the thread (5.4). It stores the
arguments, creates the two 24-bpp 640 x 480 DIBs and, then:

* **Windowed** (`windowed != 0`): `CreateCompatibleBitmap` of the window DC for the back buffer.
* **Full screen**: `DirectDrawCreate(NULL, …)`, `SetCooperativeLevel(hwnd, DDSCL_EXCLUSIVE |
  DDSCL_FULLSCREEN = 0x11)`, `SetDisplayMode(640, 480, 16)`, `CreateSurface` with
  `DDSD_CAPS | DDSD_BACKBUFFERCOUNT`, one back buffer, caps `PRIMARYSURFACE | COMPLEX | FLIP`
  (`0x218`), `GetAttachedSurface(DDSCAPS_BACKBUFFER)`. Any failure returns 0.

`StartAll`: when not running, creates the **logic thread** (suspended, then `THREAD_PRIORITY_HIGHEST`
= 2, resumed), the **draw thread** (default priority) and the 1 ms periodic **`timeSetEvent(1, 1,
callback, this, TIME_PERIODIC)`**, then `EnableDraw`, running = 1. `StopAll` reverses it (clears
running, waits for the logic thread's acknowledgement and for the draw thread to go idle, suspends
both, closes the logic thread handle, `DisableDraw`); the exe calls it before changing state
(`0x4023d0` first waits until the drawing flag is 0) and at shutdown (`0x401b90`).

### 5.3 The clock and the logic thread (`FUN_10001bd0`; confirmed)

* The timer callback (`0x10001c50`, disassembled) does one thing: `counter (+0x10) += 1`, every
  millisecond.
* The logic thread loops forever. While `running != 1` it sets the acknowledgement flag and
  `Sleep(1)`s. Otherwise, each pass:
  1. **Calls the tick callback** (`0x4024a0`), which dispatches on the exe's state (`+0x59c`):
     0 title -> `0x420e60`, 1 character select -> `0x421c50`, 2 game -> `0x41e4f0`, anything else
     returns 0. This is where all of the game's logic runs.
  2. **If the callback returned 1**: when at least 1000 ms of the counter have passed since the last
     measurement, `fps (+0x70) = frames painted (+0x68)`, `+0x68 = 0`; then `Redraw`.
  3. **Waits** (`Sleep(1)` polling) until `counter - last_start >= 33` (`< 0x21` loops), then sets
     `last_start = counter`.
* So **one tick per 33 ms of timer counts, no catch-up**: the reference is the counter value at the
  end of the previous wait, the tick's own run time counts against the 33 ms, a tick that takes
  longer than 33 ms is followed by the next one at once but never by two, and time lost is not made
  up. The `Sleep(1)` polling adds up to about one millisecond (more when the machine is busy): the
  real period is **33 to about 35 ms, 28.5 to 30.3 ticks a second**, a little slower than the "30.3 a
  second" the other notes give (that is the upper bound). The counter itself counts timer callbacks,
  so a loaded machine that drops timer events runs the game slower, not catching up.
* The message loop of the exe is independent: the logic thread runs even while a window is dragged
  or a message box is up.

### 5.4 `Redraw`, `Draw`, the draw thread, `Paint` (confirmed)

* `Redraw` (called at the end of a tick): if the drawing flag is not 1 **and** the "draw has work"
  flag is 0, it flips `+0x0c` (the buffer just built becomes the one to draw), sets the drawing flag
  and "draw has work". Whether or not it flipped, it then calls `RKC_UPDIB::FlushVSBlock` on the
  (now) current buffer's packet block, which empties it for the next tick. **When the previous frame
  is still being drawn, the flip is skipped and the flush throws away the packets of the tick that
  was just built: that frame is simply not shown.** The logic is never held back by drawing.
* The draw thread (`0x10001c60`, disassembled) polls: if "has work" is 1 it runs `DrawFunction`
  (`Draw` of the other buffer, then clears "has work") and **`SendMessage(hwnd, WM_USER, 0, 0)`**,
  which makes the UI thread run `Paint`; otherwise `Sleep(1)`. `Draw`: when the clear flag is set it
  fills the target DIB with the clear colour, then `RKC_DBF::Draw` = `RKC_UPDIB::Render(block, dib,
  …, clip)` of the packets built by the tick. So a frame shown is **always one tick behind the
  input that built it plus the thread hand-off** (the tick builds frame N, the draw thread renders it
  while tick N+1 runs).
* `Paint(hdc, mode)`: nothing unless draw is enabled. Windowed: select the back-buffer bitmap into a
  memory DC, `TransferToDDB` the frame, call the paint callback, `BitBlt` `SRCCOPY` to the window.
  Full screen: restore a lost surface (`DDERR_SURFACELOST`), `GetDC` the back buffer,
  `TransferToDDB`, paint callback, `ReleaseDC`, then **`Flip(primary, NULL, DDFLIP_WAIT)`**
  (vsync-locked; a lost primary is restored). Every path ends in `DrawEnd`: frames painted `+= 1`,
  drawing flag = 0. The painted count over 1000 ms is the `GetFramePerSecond` value.
* `GetFramePerSecond` is used by one thing only: the bottom bar's sparks (`0x4039f0`) allocate
  `2 * fps` spark slots, so the number of sparks scales with the measured paint rate (60 slots at 30
  fps, `formats.md` "The bottom bar's animation").

### 5.5 Style, position, clip, clear (confirmed)

* `GetStyle(mode)` (mode -1 means the stored mode): `mode == 1` (windowed) gives `0x00ca0000`
  (`WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX`); anything else `0x80000000` (`WS_POPUP`).
  `GetExStyle`: windowed `0x10`, else `0x08` (`WS_EX_TOPMOST`). `GetPosition`: windowed
  `CW_USEDEFAULT` (`0x80000000`) both ways, else `(0, 0)`.
* `SetClipRect(rect)` sets the clip of both buffers; `GetClipRect(rect, i)` reads buffer `i`'s.
* `Clear(colour*)` fills both DIBs (zero bytes when null); `SetScreenClear(flag, colour)` makes `Draw`
  clear its target before rendering each frame.
* `GetSurface(0)` is the back buffer, any other value the primary; `GetCurrentDBF` is `DBF[+0x0c]`
  (the exe adds its packets to that block); `GetDrawingFlag` reads `+4` under the mutex;
  `GetDrawThreadHandle`, `GetWindowHandle`, `GetThreadDrawFlag`, `GetDrawCount`, `FlushDrawCount`
  are plain accessors. `EnableDraw` / `DisableDraw`: set / clear `+0` (`DisableDraw` then waits until
  the drawing flag is 0).
* `RKC_DBF` (0x24 bytes: updib, block id, DIB, clip) has plain `Draw`, `Flush`, `Release`,
  `GetDIBitmap`, `GetVSBlockNo`, `Set/GetClipRect`, the ctor / dtor and `operator=`.

---

## 6. CRT clusters (`library`)

Names are inferred from what each function calls and from the same code in
`dll-table-dsound.md` section 3; none of it is game code. FONTMAKER, FILE, MEMORY and WINDOW start
their C runtime right after the game code (`0x10001c36`, `0x10001250`, `0x10001180`, `0x10001540`)
with the same layout: SEH / C++ exception helpers, `entry` and `DllMain` start-up, `_malloc` and the
small-block heap, `_strlen`, `_strncpy`, `_memset`, `_strcmp` (FONTMAKER only), the lock helpers, the
runtime-error message box path, and the `RtlUnwind` import thunk. DBFCONTROL's few helpers
(`0x10001cc0..0x10001dc2`) are the MSVC array constructor / destructor iterators for
`RKC_DBF[2]`, `0x10001e20` the C++ `terminate` filter, `0x10001e36` the CRT `DllMain` helper
(atexit table with `initterm`), `0x10001f90` `DisableThreadLibraryCalls`.
