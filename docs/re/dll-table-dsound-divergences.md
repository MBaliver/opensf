# RE: where OpenSF differs from `RKC_RPG_TABLE.dll` and `RKC_DSOUND.dll`

Sorted by impact on play, highest first. Each entry: the original (function, address), what OpenSF
does (file:line in this worktree, master 6375da3), the impact. Details of the original are in
`dll-table-dsound.md`. Checked against `src/core/tbd.c`, `voc.c`, `sfx.c` and
`src/platform/sdl3/play_audio.c`. `ibn.c` and `econ.c` have nothing to compare: neither DLL reads
`Item.Ibn` (the item reader is in `ShadowFlare.exe`), and `econ.c` only consumes table cells.
Nothing here changes what the shipped game data does today; the first entries are the places where
the two engines would part ways on a data file or a call the shipped game never makes, and the rest
are audible or latent differences.

The honest summary: for the shipped `Table.Tbd`, `Voice00.Voc` and the seven `BGMnn.Voc` files OpenSF
does what the DLLs do (table lookup by first match, five copies, first idle copy, no stealing, volume
set per play, music restarted on every load). The differences below are edge behaviour and
platform behaviour.

## 1. A cell read outside its table is `-1` in the original, a caller-chosen default in OpenSF (`RKC_RPG_TABLEDATA::GetValue` `0x10002520`, `GetFromTableNo` `0x100012e0`)

* Original: `GetValue(row, col)` returns **`-1`** when `row < 0 || row >= rows || col < 0 || col >= cols`;
  `GetStrings` returns null. The exe uses the value as is (186 call sites) and never checks for a
  missing table (a null `GetFromTableNo` result crashes).
* OpenSF: `sf_tbd_get_int(t, row, col, fallback)` (src/core/tbd.c:141-143) returns the caller's
  `fallback`, and `sf_tbd_find` returning null also gives the fallback. 24 call sites pass `0`
  (spell.c:11-13, 38, 154, 159; loot.c:153, 161, 191, 224, 230; pstat.c:160, 169, 198, 292, 738;
  combat.c:259), one passes `1000`, one passes `1` (spell.c:173), 13 pass `-1`.
* Impact: latent. In-range reads are identical. An out-of-range read in the original yields `-1`
  (for instance a level column past the table's width), in OpenSF `0`. Which sites can actually
  go out of range with the shipped tables was not traced (not checked); for those the original's
  behaviour is "use -1", which OpenSF does not reproduce. A missing `Table.Tbd` is a crash in the
  original and a game with zero stats in OpenSF.

## 2. Alias clips (`flags` bit 0) are not understood (`RKC_DSOUND_VOC::Read` `0x100014d0`)

* Original: V002/V003 clip entry: `i32 flags`, `char[256] name`; when bit 0 is **clear** a second
  `char[256]` (dropped), the 18-byte format, `u32 size` and the data follow; when bit 0 is **set**
  nothing follows. The clip then shares the buffer of the first other clip with the same name
  (case-insensitive) and takes its format and size; an alias with no source fails the whole load.
* OpenSF: `sf_voc_parse` reads `flags` (src/core/voc.c:32), then always 512 bytes of name (34), the
  format and the payload (43-52). The flag is stored and never used.
* Impact: none with the shipped files (all flags are 0). A bank that uses aliases would be parsed
  as garbage from the first alias on, or rejected. `docs/formats.md` already describes the alias
  rule; the code does not follow it.

## 3. `V001` and `V002` banks, and the loose signature test (`Read` `0x100014d0`)

* Original: exact `"VoiceData  V001"` selects the old layout (`i32 count >= 0`, then per clip
  `char[256] name`, format, size, data; no flags, no second name, no `extra`). Otherwise any
  signature starting `"VoiceData  V"` is accepted and its three digits are read with `atoi`:
  below 3 there is no `extra` word, from 3 on there is one (and it must be `>= 0`). `count` must be
  `> 0` there. Byte 15 and the digits' value are not otherwise checked.
* OpenSF: `memcmp(magic, "VoiceData  V", 12)` then three decimal digits (src/core/voc.c:15-21),
  and **always** the V003 layout: `count`, `extra` (23-24), and clips with `flags`. Rejects
  non-digit version characters (the original reads `atoi`, so `"V0a1"` is version 0), accepts a
  negative `extra` (the original fails the load) and a `count` of 0 (V002+ fails).
* Impact: none with shipped data (nine V003 files). V001/V002 files would misparse.

## 4. Non-PCM clips are played as raw PCM (`VOICE::Play` `0x10002060`, `Read`)

* Original: `wFormatTag == 1` becomes a DirectSound buffer. Any other tag keeps the bytes as a
  memory image and plays them with `PlaySoundA(image, SND_MEMORY | SND_ASYNC [| SND_LOOP])`, ignoring
  volume and pan, on one global channel that each new such sound cuts.
* OpenSF: `format_tag` is stored (src/core/voc.c:43) but never looked at; `audio_spec_for_clip`
  (src/platform/sdl3/play_audio.c:5-10) maps `bits == 16` to S16 and everything else to U8.
* Impact: none with shipped data (all 160 + 7 clips are PCM). A WAV-image clip would be noise.

## 5. The music loop: hardware loop vs requeueing (`VOICE::Play` `0x10002060`, flag `DSBPLAY_LOOPING`)

* Original: music is one static DirectSound buffer started with `DSBPLAY_LOOPING`: gapless, no
  streaming, no per-frame work. The track keeps looping whatever the game does.
* OpenSF: the clip is queued once into an SDL stream and `audio_update_bgm`
  (src/platform/sdl3/play_audio.c:101-106) appends the whole clip again whenever fewer than half of it
  remains queued. That is checked once per call; a long stall of the frame loop (a map load, a
  paused window, the debugger) longer than half the track's length lets the queue run dry and the
  music ends in silence until the next call. Also `au->muted` stops the refill (101).
* Impact: low in normal play (tracks are minutes long, the check runs every frame), but it is a
  different mechanism and the one place where music can stop by itself. A `loop` flag on the
  stream (or queueing the clip twice and requeueing on the first half) would match the original.

## 6. Sounds mute with the window in the original (`Initialize` `0x10001030`, `Read` buffer flags `0xC2`)

* Original: `SetCooperativeLevel(hwnd, DSSCL_NORMAL)` and buffers created without
  `DSBCAPS_GLOBALFOCUS` / `STICKYFOCUS`: DirectSound silences them while the game window is not the
  foreground window and resumes them when it is (the buffers keep their cursor).
* OpenSF: `SDL_OpenAudioDevice` (src/platform/sdl3/play_audio.c:78) plays regardless of focus; the
  only silencing is the OpenSF mute toggle (175-185, `sfplay.c:2480`) and the ESC volume.
* Impact: audible when the window is in the background (original silent, OpenSF keeps playing the
  music and any sound already queued). Whether Wine/Proton honours the focus rule was not tested
  (guess: it does for the default focus mode).

## 7. A music index out of range or a missing track (`ReadVocFile` `0x100010f0`, exe table `0x4275e0`)

* Original: the exe indexes its 11-entry path table with the `.Mct` `bgm_id` unchecked, then
  `ReadVocFile(path, 500)`. `VOC::Read` releases the slot first, so a missing file (`BGM07..10`
  do not ship) leaves slot 500 empty with a **null voice array**; the next `Play` or `GetPlayStatus`
  on it dereferences null (confirmed 2026-12-11: `RKC_DSOUND_VOC::GetPlayStatus` and the voice's `Play` index the voice array with no null check, so an empty slot reads address `0x11c`: an access violation. The shipped data cannot reach it: every `Scenario.Mct` bgm id is 0..6 and those files ship).
  An index beyond the table reads a stray pointer.
* OpenSF: `audio_load_bgm` returns early for `idx > 10` and **keeps the previous track playing**
  (src/platform/sdl3/play_audio.c:20); a missing file for `idx` 7..10 stops the old track and stays
  silent (34-36), as the original's `Release` does.
* Impact: low. OpenSF is safer than the original here; the only observable difference is the
  `idx > 10` case (previous music continues instead of undefined behaviour). Not a regression.

## 8. Which copy a play returns (`VOC::Play` `0x10001dc0`, `DSOUND::Play` `0x100011a0`)

* Original: returns the **voice index** `copy * count + clip` of the buffer that started, or -1.
* OpenSF: `audio_play_sfx` returns the **copy number** `k` (src/platform/sdl3/play_audio.c:155) or -1.
* Impact: none today: the exe discards the result of every `Play`. It matters only for a caller that
  stores the handle; the docs and `--audio-test` (`st_check("hit 0x13 play ...")`) use the copy number.

## 9. "Is this copy still playing" (`GetStatus`, `DSBSTATUS_PLAYING`)

* Original: a copy is busy while its buffer's play cursor has not reached the end (hardware/mixer
  state, exact to the sample).
* OpenSF: busy = queued bytes `> 0` or bytes still available in the stream
  (`voice_busy`, src/platform/sdl3/play_audio.c:108-110). The stream can drain while the device still
  holds the last chunk (one device buffer, tens of ms), so a copy frees slightly early and a new play of
  the same clip can overlap the tail of the previous one.
* Impact: very low: the original's rule "5 copies, first idle" is kept; only the instant a copy becomes
  free differs by the device latency.

## 10. A volume of 0 skips the play (`SetVolume`, exe `0x411319`)

* Original: slider position 0 maps to DirectSound volume `-10000` (silent), and the sound **still
  starts and occupies a copy** for its length.
* OpenSF: `audio_play_sfx` returns -1 when `sfx_vol <= 0.001` (src/platform/sdl3/play_audio.c:128), so
  nothing starts. The gain curve itself matches (`10^(h/2000)`, `esc_pos_gain`).
* Impact: none audible (the sound was inaudible). It would matter only for code that reads the
  returned copy or the busy state at volume 0.

## 11. Copy count handling (`Read` `0x100014d0`, `Initialize` `0x10001030`)

* Original: `extra + 1` copies of every clip, no upper bound, built from `DuplicateSoundBuffer`; `extra < 0`
  fails the load (V003). Slot count is 1000.
* OpenSF: `sf_sfx_copies` gives `extra + 1` for `extra > 0`, else 1 (src/core/sfx.c:17-19) and
  `audio_alloc_voices` caps it at 32 (src/platform/sdl3/play_audio.c:67-71); a negative `extra` is
  accepted as "1 copy". Streams are created lazily on first play (146-148), not at load.
* Impact: none for the shipped 4 (5 copies). Only a mod bank with more than 31 extra copies or a
  negative `extra` would differ.

## 12. `Table.Tbd` loader strictness (`ReadBinaryFile` `0x10001a40`)

* Original: checks only the first 12 bytes of the signature (case-insensitively), takes any non-zero
  flag as "compressed", has no limits on sizes or counts, ignores bytes after the last table, and does
  not bound-check reads. A bad file is a partial/empty list (the list is released first) and the exe
  ignores the return value.
* OpenSF: requires exactly `"TABLE DATA V000"` (src/core/tbd.c:46), rejects more than 10000 tables
  (61), more than 100000 rows, 1000 columns or 1,000,000 cells (74-75), strings over 65536 bytes (91),
  payloads over 64 MB (20, 30), and any decoded stream that is not consumed exactly (104-106).
* Impact: none for the shipped file (parses to the last byte). A hand-edited table with trailing
  bytes, a different version digit or a very large table is accepted by the original and rejected by
  OpenSF.

## 13. Behaviour that exists only in the original's library (no OpenSF counterpart, none used by the exe)

* `ReadAllTextTable` / `ReadTextTable` (`Table*.txt`, tab-separated CRLF text; the number from the file
  name; empty cells shift the row left): not implemented. The exe never calls them, so nothing is lost.
* `WriteBinaryFile`, `Insert`, `Delete`, `GetNo`, `GetCount`: editor-side, never called by the exe.
* `RKC_DSOUND::Stop`, `GetVolume`, `GetVoice`, `SetVocCount`, pan (`SetPan` is always 0 from the exe)
  and `loop` for effects: never used by the game. OpenSF has no pan and no stop except its own mute
  (src/platform/sdl3/play_audio.c:175-185), which the original lacks.

## 14. Mixing and format details left to the platform (guess, not tested)

* Original: DirectSound mixes at the device's format; at `DSSCL_NORMAL` the primary buffer is the
  legacy 8-bit 22.05 kHz mono default on old Windows, and the DLL never sets another format. On
  current Windows/Wine the mixer ignores that. Each copy of a clip is a duplicate sharing sample
  memory, with its own cursor.
* OpenSF: each play gets an SDL stream per copy at the clip's own rate/format, converted and mixed by
  SDL3 (src/platform/sdl3/play_audio.c:146-148).
* Impact: sample-rate conversion and mixing differ in the last bits; loudness is the same by
  construction. Unmeasured.

## Audit 2026-12-10 (DLL pass)

DONE: 1 (-1 cells), 2/3 (V001/V002/aliases), 5 (music kept a full clip ahead), 6 (focus mutes; "Sound in Background" option, off), 8 (Play returns the voice index), 10 (volume 0 plays), 11 (negative extra fails), 12 (lax Tbd loader). Left: 4 (non-PCM), 7, 9, 13, 14.

## Audit 2026-12-11 (DLL pass 2)

DONE (confirmed): 4 (a clip that is not PCM, or whose format DirectSound would refuse, makes no
sound: the original has no buffer for it and `VOC::Play` faults on the null buffer, so OpenSF keeps it
silent via `clip_playable`; the PlaySound path is never reached by the game); 5 (the music stream
refills itself from the SDL get-callback in the audio thread whenever less than one clip is queued,
so a stalled main loop cannot end it, like the hardware loop flag). `VOC::Read` also now treats byte
15 of the signature as 0 (the original forces it before the `V001` compare). The 71 remaining
`documented` rows of RKC_RPG_TABLE / RKC_DSOUND / RK_FUNCTION are implemented, replaced or unused.
Left documented: the RK_FUNCTION rows the exe calls (CheckFileExist, CheckFilesExist,
ReleaseFilesExist, CheckSJIS, CheckStringSJIS, SetLastRoot), not compared this pass.
