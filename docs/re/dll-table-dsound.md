# RE: `RKC_RPG_TABLE.dll` (parameter tables) and `RKC_DSOUND.dll` (audio)

Source: Ghidra decomp `RKC_RPG_TABLE.dll.c` and `RKC_DSOUND.dll.c`, plus `objdump -d -M intel` of the
two DLLs where the decompiler lost arguments (`RKC_DSOUND_VOICE::Play`, `Stop`, `Initialize`), read
2026-12-10. `confirmed` = read in the function (or its disassembly); `guess` = inferred. Where
OpenSF differs: `dll-table-dsound-divergences.md`. Round files for the exe: `r1`..`r4`.

Both DLLs are small. The game-specific code is the first ~45 functions of each (up to `0x10002600` in
TABLE, `0x10002300` in DSOUND). Everything after that is the statically linked MSVC C runtime (VS 2003
Release: `entry`, SEH unwinding, `_malloc`/small-block heap, `sscanf`/`_input`, `strcmp`, `_stricmp`,
`atoi`, stdio `_read`/`_write`/`fclose`, locale/ctype tables, TLS). Those rows are marked `library`
in the catalog with a `crt_*` name (section 4 lists what each cluster is). Neither DLL touches
`Item.Ibn` (no `Ibn`/`SFItemData` string in either; the item reader is in `ShadowFlare.exe`, see
`r1-player-items.md`).

How the exe uses them (confirmed, grep of `ShadowFlare.exe.c`): of the whole TABLE API it calls only
`ReadBinaryFile` (once, at game start, `System/Game/Parameter/Table.Tbd`, near line 22568 of
`ShadowFlare.exe.c`; the return value is ignored), `GetFromTableNo` (95 call sites), `GetValue`
(186), `GetStrings` (11), `GetRowCount` (6), `GetColCount` (2) and `Release`. Of DSOUND it calls
`Initialize(hwnd, 1000)`, `ReadVocFile`, `ReleaseVoc`, `Release`, `~RKC_DSOUND`, `Play`,
`GetPlayStatus` (title music only) and `SetVolume` (music volume only). `Stop`, `GetVolume`,
`GetVoice`, `SetVocCount` and every `RKC_DSOUND_VOICE` accessor are never called by the game.

---

## 1. `RKC_RPG_TABLE.dll`

### 1.1 Objects (confirmed)

`RKC_RPG_TABLE` (4 bytes): `+0` head of a singly linked list of `RKC_RPG_TABLEDATA`.

`RKC_RPG_TABLEDATA` (0x18 bytes, `operator new(0x18)`):

| offset | field |
|---|---|
| `+0x00` | `table_no`, set to `-1` by the constructor and by `Release` |
| `+0x04` | `rows` |
| `+0x08` | `cols` |
| `+0x0c` | `int **values`: `rows` row pointers, each `cols` i32 |
| `+0x10` | `char ***strings`: `rows` row pointers, each `cols` `char*` (null = no string) |
| `+0x14` | `next` |

Every array is `GlobalAlloc(GPTR = 0x40, ...)`: zero filled, so a cell that was not written reads
`0` and a string cell reads null.

### 1.2 The list (all confirmed)

| fn | behaviour |
|---|---|
| `0x10001080` ctor | head = null |
| `0x10001090` dtor, `0x100010a0` `Release` | walk the list, run `~RKC_RPG_TABLEDATA` and free each node (the next pointer is read first), head = null |
| `0x100010e0` `Get(i)` | `i < 0` gives null; else walks `i` links; null when the list is shorter (no error) |
| `0x10001110` `GetNo(node)` | index of the node by pointer, `-1` when absent |
| `0x10001140` `GetCount` | length of the list |
| `0x10001160` `Insert(i, node)` | `i == 0`: new head. `i > 0`: the node goes **after** element `i - 1`; if that does not exist returns null and inserts nothing. With `node == null` it allocates a fresh `RKC_RPG_TABLEDATA` (0x18 bytes, constructed), otherwise links the given node. Returns the node |
| `0x10001270` `Delete(i, out)` | empty list gives 0; `i == 0` unlinks the head; else needs element `i - 1` and its successor (0 if missing). With `out` non-null the node is handed back unfreed (return 1); otherwise it is destroyed and freed (return 1) |
| `0x100012e0` `GetFromTableNo(no)` | linear search by `table_no` from the head; **first match wins**; null when absent. This is the lookup the exe uses (`DAT_0048d4e4` / `this+0xa6f0`) |
| `0x100014b0`, `0x100014d0` | the compiler's `operator=` (24-byte and 4-byte copies) |
| `0x10001000` `table_buf_write(src, n, base, &pos)` | copies `n` bytes to `base + pos`, `pos += n`. **No bounds check** |
| `0x10001040` `table_buf_read(base, n, dst, &pos)` | copies `n` bytes from `base + pos`, `pos += n`. **No bounds check** |

The exe never checks for a null result of `GetFromTableNo`: `RKC_RPG_TABLEDATA::GetValue(null, ...)`
reads `this+4` and faults. A missing table or a missing `Table.Tbd` is a crash in the original, not a
default.

### 1.3 `RKC_RPG_TABLEDATA` accessors (confirmed)

| fn | behaviour |
|---|---|
| `0x10002090` ctor | rows = cols = 0, arrays null, `table_no = -1` |
| `0x100020b0` dtor, `0x100020c0` `Release` | frees every row of `values`, the `values` array, every non-null string cell, every row of `strings` and the array; rows = cols = 0, `table_no = -1` |
| `0x100024e0` `GetRowCount`, `0x100024f0` `GetColCount`, `0x10002510` `GetTableNo` | return `+4`, `+8`, `+0` |
| `0x10002500` `GetTable`, `0x10002550` `GetStringsTable` | return the raw `+0x0c` / `+0x10` pointers |
| `0x10002520` `GetValue(row, col)` | `row < 0`, `row >= rows`, `col < 0` or `col >= cols` gives **`-1`**; else `values[row][col]` |
| `0x10002560` `GetStrings(row, col)` | same range test, gives **null**; else the string pointer (null for an empty cell) |

`-1` is also a legal stored value, so a caller cannot tell an out-of-range read from a stored `-1`;
the game never tests for it.

### 1.4 Binary file, `ReadBinaryFile` `0x10001a40` / `WriteBinaryFile` `0x100014e0` (confirmed)

This is `Table.Tbd`; the layout is the one in `docs/formats.md` ("Parameter tables"). What the DLL does
beyond that:

Read:

1. `Release()` first: the existing list is dropped even when the new file turns out to be bad (a
   failed read leaves a partial or empty list). Allocates a 0x1fa000-byte scratch buffer.
2. Opens the file, reads 16 bytes, forces byte 15 to 0 and compares the **first 12 bytes**
   (`"TABLE DATA V"`, `0x10007860`, case-insensitive: it takes the CRT lock, so it is
   the C runtime `_strnicmp`: confirmed 2026-12-11 at `0x10007860`: compares at most 12 bytes, stops at either NUL, folds `A..Z` by `+0x20` in the C-locale path (the locale `tolower` otherwise), returns -1 / 0 / 1) against the signature
   `"TABLE DATA V000"`. The three version digits and the `0x1a` terminator are **not checked**.
3. Reads an i32 flag. `0`: reads an i32 size, then that many raw bytes. Non-zero (any value):
   reads a 16-byte LZ header (`+8` = decoded size, `+12` = packed payload size, the same two
   fields `sf_lz_header` reads), then the payload, and hands header+payload to
   `RK_LzDecodeMemoryToMemory` (`RK_FUNCTION.dll`); the decoded bytes replace the scratch buffer.
4. Parses with `table_buf_read` (no bounds check): i32 count; per table `Insert(i, null)` at the end,
   then i32 `table_no`, `rows`, `cols`; `values[r][c]` (rows outer) as i32; then for every cell
   (rows outer) an i32 length. Length 0 leaves the cell null. Otherwise it allocates `len + 1`
   zeroed bytes, copies `len` bytes and inverts every byte (`~b`). So the stored length is the exact
   byte count and the in-memory string gets its terminator from the zero fill (the writer, below,
   does not store the NUL; formats.md's "NUL-terminated" holds only because the shipped file was
   written with the NUL counted).
5. No size, count or trailing-byte check anywhere. Bytes after the last table are ignored.

Write (not used by the game; it is the editor's half): fills a 0x1fa000-byte buffer with the same
stream (`GetCount`, then per table `table_no`, `rows`, `cols`, the integer cells, then per cell
`strlen` and the inverted bytes **without** the NUL, length 0 for a null string), tries
`RK_LzEncodeMemoryToMemory`; if it returns 1 writes flag `1`, the LZ block (header 0x10 + packed
size); otherwise writes flag `0`, the raw size and the raw bytes. Header: `"TABLE DATA V000"` then
`0x1a` (byte 15 is overwritten right before the write). No bounds check: a table set larger than
2 MB overflows the buffer (the shipped file decodes to 460,385 bytes).

### 1.5 Text tables, `ReadAllTextTable` `0x10001300`, `RKC_RPG_TABLEDATA::ReadTextTable` `0x100021d0`, `table_text_is_integer` `0x10002170` (confirmed; the game does not call them)

`ReadAllTextTable(dir)`: sets the "last root" (`RK_SetLastRoot`) to `dir`, lists the files matching
`dir + "Table*.txt"` (`RK_CheckFilesExist`, entries of 0x140 bytes with the name at `+0x2c`). For each
file the **table number is `atoi` of the three characters after "Table"** (name bytes 5..7, so
`Table012.txt` is table 12; non-numeric gives 0), the table is appended at the end of the list
(`Insert(GetCount)`), filled by `ReadTextTable(dir + name)` and given that number **after** the read
(the read resets it to `-1`). Any file that fails to read aborts with 0 (the file list is leaked).
The loop is files in directory order, so duplicate numbers are possible; `GetFromTableNo` then
returns the first.

`ReadTextTable(path)`: `Release()`, reads the whole file, then two passes.

* Pass 1 counts. Shift-JIS lead bytes (`RK_CheckSJIS(b) == 1`) are skipped together with the byte
  after them. `TAB` becomes NUL and, while still on the first row (`rows == 0`), counts a column.
  `LF` becomes NUL. `CR` becomes NUL, counts a column if still on the first row, and **counts a row**.
  So `cols` = tabs in row 0 plus 1, and `rows` = number of `CR`s: a file with LF-only line ends, or
  whose last line has no `CR`, loses that row, and all-`LF` text has `rows == 0` which makes the read
  fail (returns 0).
* Pass 2 fills. A token starts at the first byte that is not NUL and ends at the next NUL. **An empty
  cell makes no token**, so the cells after it shift one column left (a text table cannot hold an
  empty cell). A token is numeric when `table_text_is_integer` accepts it: only digits and at most
  one `-`, which must come before any digit; a lead byte or any other character makes it a string
  (`"-"` alone is numeric). Numeric tokens go through `sscanf("%d")` into `values[r][c]` (`"-"` fails
  the scan and leaves 0); other tokens are copied (`strlen + 1`) into `strings[r][c]` and
  `values[r][c]` stays 0. The column index wraps at `cols` and moves to the next row, so a row with
  extra cells spills into the next one, and more cells than `rows * cols` write past the row array.

### 1.6 What the exe reads (cross-check, confirmed)

`GetFromTableNo` keys seen in the exe include `0x07`, `0x0b`, `0x0d`, `0x17`, `0x1b`, `0x28`, `0x29`,
`100..105`, `600 + n`, `700 + n`, `800 + n`, `900`, `901` (see `docs/formats.md` for what each holds).
All reads go through `GetValue` / `GetStrings`, so every out-of-range read in the game yields `-1` (numbers)
or null (strings), never a default of 0.

---

## 2. `RKC_DSOUND.dll`

### 2.1 Objects (confirmed)

`RKC_DSOUND` (0x10 bytes): `+0` `IDirectSound*`, `+4` number of bank slots, `+8` array of
`RKC_DSOUND_VOC` (0x114 each), `+0xc` ready flag.

`RKC_DSOUND_VOC` (0x114 bytes, one bank slot): `+0` loaded flag (1 after a successful `Read`),
`+4` byte (always 0), `+0x108` clip count, `+0x10c` `extra` (copies beyond the first),
`+0x110` pointer to the voices (`new[]` with the element count stored in the four bytes before it).

`RKC_DSOUND_VOICE` (0x124 bytes, one DirectSound buffer; **copy `c` of clip `i` is
`voices[c * count + i]`**): `+0x000` name (char[256]), `+0x100` size in bytes (`-1` while an alias is
unresolved), `+0x104` source clip index for an alias or `-1`, `+0x108` `WAVEFORMATEX` (18 bytes),
`+0x11c` `IDirectSoundBuffer*`, `+0x120` `HGLOBAL` with the raw clip image (non-PCM only).

The game passes 1000 as the slot count (`Initialize(hwnd, 1000)`): slot 0 is `Voice00.Voc`, slot 500
is the music (title music `System/Title/Music/BGM00.Voc` or a `System/Game/Music/BGMnn.Voc`).

### 2.2 `RKC_DSOUND` methods (confirmed)

| fn | behaviour |
|---|---|
| `0x10001000` ctor | ds = null, ready = 0 |
| `0x10001010` dtor, `0x10001150` `Release` | destroys the slot array (every voice releases its buffer and image), releases the `IDirectSound`, ready = 0 |
| `0x10001020` `GetSoundObject` | returns `+0` |
| `0x10001030` `Initialize(hwnd, slots)` | `DirectSoundCreate(NULL, &ds, NULL)` (imported by ordinal 1); returns 0 if `ds` is null. Then `SetCooperativeLevel(ds, hwnd, 1)` = **`DSSCL_NORMAL`** (result ignored), stores `slots`, allocates `slots` empty `RKC_DSOUND_VOC`, ready = 1, returns 1. No primary-buffer format is set |
| `0x100010f0` `ReadVocFile(path, slot)` | 0 without a device; `VOC::Read`; on failure `VOC::Release` on the slot and return 0. No slot range check |
| `0x10001210` `ReleaseVoc(slot)` | `slot == -1` releases every slot, else that one. Needs a device |
| `0x10001270` `SetVocCount(n)` | needs a device and `n >= 1`; destroys the slot array and makes a new empty one of `n` slots. **Not called by the game** (`Initialize` already makes 1000) |
| `0x100011a0` `Play(slot, clip, loop, pan, volume)` | -1 without a device, else `VOC::Play`; returns that result. No range check on `slot` or `clip` |
| `0x100011e0` `Stop(slot, clip)` | `VOC::Stop` (copy 0 only), needs a device |
| `0x10001360` `GetVoice(slot, clip)` | `&voices[clip]` (copy 0); null without a device |
| `0x100013a0` `GetPlayStatus(slot, clip)` | 0 without a device; else status of **copy 0** of the clip |
| `0x100013d0` `SetVolume(slot, clip, v)` | `VOC::SetVolume` on **copy 0** only |
| `0x10001400` `GetVolume(slot, clip)` | -1 without a device, else the `IDirectSoundBuffer::GetVolume` of copy 0 (-1 if the call fails) |
| `0x10001430`, `0x10001450`, `0x10001470` | compiler `operator=` |

There is **no dB or pan conversion in the DLL**. Volume and pan are passed straight to DirectSound
in its own units (1/100 dB attenuation, `-10000..0`; pan `-10000..10000`). The mapping from the
option slider (0..200) to the volume is the exe's: `v = p * 3000 / 200 - 3000`, with `p == 0` meaning
`-10000` (`ShadowFlare.exe` near line 13666 of the decomp, `docs/formats.md` line 1737, "OpenSF's window is the original's"). The exe
always passes pan 0.

### 2.3 `RKC_DSOUND_VOC::Read` `0x100014d0` (confirmed)

`Read(ds, path)` first calls `Release()` on the slot (the previous bank, and with it any music that
was playing, is destroyed: **reading a bank always stops and replaces what was in the slot**), opens
the file and reads 16 bytes (byte 15 forced to 0). Three layouts:

* **`VoiceData  V001` (exact, case-sensitive `strcmp` against `"VoiceData  V001"`; two spaces)**:
  `i32 count` (`>= 0`; 0 is accepted), then per clip: `char[256] name`, `WAVEFORMATEX` (18 bytes),
  `u32 size`, `size` bytes. `extra = 0`. Every clip is PCM-assumed (see below). No flags, no second
  name, no aliases.
* **Anything else whose first 12 bytes are `"VoiceData  V"`** (`_strncmp(…, 12)`; the three digits
  go through `atoi`): `i32 count` (**must be `> 0`**), then if the number is `>= 3` an `i32 extra`
  (**must be `>= 0`**; fewer than 3 gives `extra = 0` and no extra word). So **V002** is V003
  without the `extra` word. The signature is not compared further; "V005" parses as V003.
  Per clip:
  * `i32 flags`. Only bit 0 is tested.
  * `char[256] name` into the voice.
  * bit 0 clear (a real clip): `char[256]` skipped (read into a scratch buffer and dropped; formats.md
    shows the pair as one 512-byte name, which is the same bytes), `WAVEFORMATEX` (18 bytes) at
    `+0x108`, `u32 size` at `+0x100`, then the data.
    * `wFormatTag == 1` (PCM): `IDirectSound::CreateSoundBuffer` with a `DSBUFFERDESC` of size
      0x24, **flags `0xC2` = `DSBCAPS_STATIC | CTRLVOLUME | CTRLPAN`** (no frequency control, no
      `GLOBALFOCUS`/`STICKYFOCUS`, no `GETCURRENTPOSITION2`), `size` bytes and that format; `Lock`
      the whole buffer, read the payload into it, `Unlock`. A failed `CreateSoundBuffer` is not
      checked (the buffer pointer stays null and a later `Lock` call on null faults).
    * any other tag: no DirectSound buffer; `GlobalAlloc(0, size)` and the bytes are kept as a raw
      image (`+0x120`) for `PlaySound`.
  * bit 0 set (an **alias**): only the name follows; `size = -1`.
* After the clips: **alias resolution**. For every voice with `size == -1`, the first other clip whose
  name is equal case-insensitively (`FUN_10006040` = `_stricmp`) is its source: the alias gets
  `DuplicateSoundBuffer` of the source buffer, a copy of the source's format and size, and
  `+0x104 = source index`. No source found fails the whole load.
* After that, the **extra copies**: for `c = 1..extra`, for each clip `i`, the voice at
  `c * count + i` is a `DuplicateSoundBuffer` of the original (or, for an alias, of its source's
  buffer), with the format and size copied. Names are not copied. A duplicate shares the sample
  memory and has its own play cursor, volume and pan. Total voices: `(extra + 1) * count`.
* On success sets `+0 = 1` and returns 1; every failure path (short read, bad count, missing alias
  source) returns 0 and the caller releases the slot.

All 9 shipped banks are V003 PCM with flags 0, so only that path is exercised by the game.

### 2.4 `VOC::Play` `0x10001dc0` and the voice methods (confirmed)

`VOC::Play(clip, loop, pan, volume)`:

1. For copy `c = 0 .. extra`: `IDirectSoundBuffer::GetStatus` of `voices[c * count + clip]`; the
   first copy that is **not playing** (`DSBSTATUS_PLAYING`, bit 0) is played and the function
   returns `c * count + clip`. (Return value = voice index, not the copy number.)
2. If every copy is playing it looks for the copy with the highest play cursor
   (`GetCurrentPosition`) to take over, but the running maximum starts at `0xffffffff` and the test
   is `max <= cursor`, which a real cursor never satisfies, so the choice stays `-1` and the call
   **returns -1 without touching anything**. Nothing is ever cut off.
3. No range check on `clip`. An empty slot (never read, or a failed read) has a null voice array, so
   `Play` and `GetPlayStatus` fault on it.

`VOICE::Play(loop, pan, volume)` `0x10002060`:

* `wFormatTag == 1` and a buffer present: `Stop()` (stops only if playing), `SetCurrentPosition(0)`,
  `SetPan(pan)`, `SetVolume(volume)`, `Play(0, 0, flags)` with `flags = DSBPLAY_LOOPING (1)` when
  `loop == 1`, else 0. So every start rewinds, and pan/volume are set on **each** start (an
  already-running voice keeps the volume it was started with when the exe's volume option changes).
* any other tag with an image: `PlaySoundA(NULL, 0, 0)` (stops whatever PlaySound was playing),
  then `PlaySoundA(image, 0, SND_MEMORY | SND_ASYNC (5))`, or `| SND_LOOP` (`0xd`) when `loop == 1`.
  Volume and pan are ignored and there is one global PlaySound channel.

`VOICE::Stop` `0x10002130`: PCM: `GetStatus`; if playing, `IDirectSoundBuffer::Stop` (the cursor stays
where it is). Other tags: `PlaySoundA(NULL, 0, 0)`. `VOICE::SetVolume(v)` = `IDirectSoundBuffer::SetVolume(v)`
(no clamping, no null check). `GetVolume` = the buffer's volume or -1. `GetPlayStatus` = `status & 1`
of the buffer (faults on a null buffer). The remaining voice accessors (`GetName`, `GetSize`,
`GetFormat`, `GetBuffer`, `SetName`, `SetSize`, `SetFormat`, `SetBuffer`, `SetImage`) are plain
field reads/writes (`SetName` is an unbounded `strcpy` into the 256-byte name).
`VOICE::Release` and the destructor release the buffer (`IDirectSoundBuffer::Release`) and free the
image; the constructor zeroes size, buffer and image and sets `+0x104 = -1`.

`VOC::Release` `0x10001d70` destroys the voice array and zeroes `+0`, `+4`, `+0x108`, `+0x10c`.
`VOC::GetPlayStatus/SetVolume/GetVolume/Stop` (`0x10001f50..0x10001fb0`) are `voices[clip]`
wrappers: **copy 0 only**, no range check.

### 2.5 What this means for the sounds (confirmed unless marked)

* Polyphony per clip is `extra + 1` (5 for `Voice00.Voc`), first idle copy, never stolen. Different
  clips never limit each other.
* The mixer is DirectSound's. `DSSCL_NORMAL` is the cooperative level and the buffers have **no
  global/sticky focus flag**, so DirectSound mutes them while the game window is not in the
  foreground (the documented DirectSound behaviour; not tested under Wine, **guess** for what
  Proton does).
* Music is slot 500, clip 0, looped by the hardware loop flag (`DSBPLAY_LOOPING`) of one static
  buffer: gapless, with no streaming. Reloading the slot (`ReadVocFile`) always restarts it.
  `Play` on a music buffer that is already playing does nothing (single copy, all busy).

---

## 3. CRT clusters (`library`)

Not game code; listed so the catalog rows are not left `unread`. Names are inferred from what each
function calls, not from symbols (only `entry`, `_malloc`, `_strcmp`, `_strlen`, `_strncmp`,
`_strncpy`, `_memset`, `__allmul`, `__allshl`, `__exit`, `__amsg_exit`, `__fclose_lk`, `__freebuf`,
`__fptrap`, `RtlUnwind` came named from Ghidra's library match).

| cluster (TABLE addresses; DSOUND has the same set at other addresses) | what it is |
|---|---|
| `0x10002601..0x10003500` | C++ exception / SEH frame handling (`__CxxFrameHandler`, unwinding helpers, `RtlUnwind` calls); only used by the DLLs' own `try`/unwind tables |
| `0x1000354c..0x10003739` | per-thread data (`_getptd`, TLS alloc/get/set/free) |
| `0x1000378f`, `0x10004269`, `0x10005c99` ... | ctype / `isspace`, `isdigit`, `GetStringTypeA/W` wrappers |
| `0x100029a2`, `0x10002a2d` | **`atoi`** (skip white space, sign, digits); `0x10002a38` is **`sscanf`** (builds a string pseudo-FILE with flag `0x49` and runs the scanf engine `0x10003844`, 681 lines). In TABLE `sscanf` is called with the format `"%d"` (`0x1000b060`) |
| `0x10002a6c`, `0x10002b45` (`entry`) | CRT start-up (`GetVersion`, heap/TLS/stdio/environment init, `GetCommandLineA`) |
| `0x10002c15`..`0x100058c0` | `free`, `malloc`, small-block heap, `HeapAlloc/Free/Realloc`, `VirtualAlloc/Free`, heap locks |
| `0x100043a8..0x10004476`, `0x10005c82` | `exit`, `_cexit`, `_amsg_exit` and the "runtime error" message box path |
| `0x10004499`..`0x100049af` | `_ioinit`, `GetModuleFileNameA`, `_setargv`, `_setenvp` |
| `0x100061f0..0x1000710f` | `setlocale`/code-page tables (`GetCPInfo`, `GetOEMCP`, `LCMapString`) |
| `0x10006d2d..0x10007e7d` | stdio low level (`_read`, `_write`, `_lseek`, `_close`, `_flush`, `fclose`) |
| `0x10005750`, `0x100073a0`, `0x10007860`, `0x10007790` | `strcmp`, `strncmp`, `_strnicmp`, `_stricmp` (DSOUND `0x10006040` is `_stricmp`, used for the alias match in `Read`) |

`FUN_100025b4` (TABLE) is `operator delete`; `FUN_100025bf` is `operator new`; both just call the CRT
`free` / `malloc`. `FUN_10002306` / `0x10002311` / `0x10002776` / `0x1000237b` / `0x100027de` /
`0x100027f6` (DSOUND) are the MSVC array `delete[]`, `vector constructor iterator`, `vector destructor
iterator` and their SEH helpers: the voice and slot arrays are `new[]` blocks whose first dword is the
element count.
