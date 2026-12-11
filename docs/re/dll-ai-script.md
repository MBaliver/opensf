# RE: RKC_RPG_AICONTROL.dll and RKC_RPG_SCRIPT.dll

Scope: every non-library function of the two DLLs (139 + 201 rows of `catalog.csv`). Nothing here is
copied from the decompiler; "unverified" marks what was not read or not traced. Addresses
`0x1000xxxx` are DLL addresses, `0x4xxxxx` are `ShadowFlare.exe` (the callers). Differences with
OpenSF are in `dll-ai-script-divergences.md`.

Headline results.

* **Neither DLL contains any game logic.** Both are data containers with a file reader (and, for
  the script DLL, the source-text compiler that the shipped game never calls). The behaviour that
  `formats.md` attributes to "AICONTROL evaluates the lists" is entirely in the exe: the chooser
  `0x45c9f0`, the action starters `0x459340` and the per-state code (`r2-enemies-objects.md`), and
  the script executor `0x430f80` with its operand reader `0x4346b0` (`r1-player-items.md`).
* **Of the 340 rows, 105 are game code and 235 are the MSVC runtime** (statically linked C and C++
  runtime, the exception-handling support, the small-block heap, `stdio`, `sscanf`, `atoi`): 44 +
  61 rows documented, 127 + 182 rows now `library`. The old catalog marked only the rows whose
  Ghidra name looked like a CRT symbol.
* The exe's `Control.aid` loader ignores the result of `ReadFile` (the call at the end of the resource loader that precedes
  `0x412900`): a missing or truncated file leaves a partial or empty chain
  and the game goes on (enemies then never think).
* Settled open points: CCHECKc (section 3.4), action 8, the cell bits 0x400/0x800/0x1000 and the
  three trailing params (section 1.5).

---------------------------------------------------------------------------

## 1. RKC_RPG_AICONTROL.dll

### 1.1 Object model (size, fields)

All containers are singly linked lists; the exe only ever walks them by index.

| class | size | fields |
|---|---|---|
| `AICONTROL` | 4 | `+0` head of the chain of lists |
| `AILIST` | 0x10 | `+0` next list, `+4` name (GlobalAlloc'd, Shift-JIS), `+8` walk speed (default 10), `+0xc` array of **18** `AIEVENT` objects (the allocation is preceded by its count word 0x12) |
| `AIEVENT` | 8 | `+0` unused (0), `+4` head of the chain of `AIDATA` entries |
| `AIDATA` | 0x48 | `+0` next, `+4` event number, `+8` action number, `+0xc` six condition words, `+0x24` nine parameter words |

The three iteration APIs are index based and O(n): `AICONTROL::Get(i)` (NULL for `i < 0` or past
the end), `AILIST::Get(event)` (NULL outside 0..17, constant time, 8-byte stride) and
`AIEVENT::Get(i)`. The exe calls `AICONTROL::Get(+0x1a4)`, `AILIST::Get(event)`,
`AIEVENT::GetCount/Get`, `AIDATA::GetCondition/GetParameter/GetActionNo/Copy` and
`AILIST::GetWalkPointSpeed` (alias of `AIDATA::GetActionNo`, same address `0x100020b0`; the
walk speed is the list's `+8`). `GetFromName`, `GetNo`, `WriteFile` and all `Insert/Delete/Copy`
are editor code; the exe imports none of them (`GetFromName` is never called, so the step from
the stat block's behaviour name to the list index in the enemy's `+0x1a4` is not in the DLL and
was not found in the exe: unverified).

Quirk: `AILIST::GetAIData(event, index)` bounds-checks the second argument against 0..17 instead
of the event (never used by the exe).

### 1.2 Constructor defaults (`0x10001940`)

A fresh entry has event 0, action 0, conditions all 0 and parameters
`priority 100, ticks -1, weight 100, speed 0, walk 60, pause 15, 0, 0, 0`. They only matter for
the editor: `ReadFile` overwrites all nine parameters and all six conditions of every entry. A
fresh list is named "No ActionList Name" with walk speed 10.

### 1.3 `ReadFile` (`0x10001600`), the loader

1. Releases the current chain, opens the file, reads 16 bytes, forces byte 15 to 0.
2. Requires the first **12** bytes to equal `RKC_AIDATA v`; the version is `atoi` of bytes 12..14
   (`001` in the shipped file). Anything after those 12 bytes is not checked beyond atoi.
3. Reads `nlists` and `nevents` (two i32). No range check on either.
4. For each list: appends a node, reads `name_len`, reads that many bytes into a **1024-byte
   stack buffer** (no bounds check), terminates it, `SetName`. If the version is above 0 it reads
   the walk speed i32 (list `+8`); version 0 keeps the default 10.
5. For each of `nevents` event numbers: if `AILIST::Get(e)` is NULL (e >= 18) the event's data is
   **not read** and the stream desynchronises; otherwise it reads `count` and, for each entry, the
   action i32, then 36 bytes (9 params) and 24 bytes (6 conditions). Entries are appended in file
   order and get their event number set.
6. Any short read returns 0 and leaves the chain partly built; success closes the file. Trailing
   bytes are never looked at. The shipped file parses to its last byte (91936 bytes, 64 lists, 18
   events each, 1338 entries, 64 unique names).

`WriteFile` (`0x10001300`) writes the same layout, always as version 001, with the real event
count 18.

### 1.4 What the shipped `Control.aid` actually uses

Actions used: 0, 1, 2, 3, 5, 6, 7, 9, 10. Never used by data: 4 (third melee slot), 8, 11 (the
walk-home action is internal). No entry has weight 0 and no event has all-zero weights. Entries of
an event with mixed priorities: 260 events; events with more than one entry: 399. List walk
speeds seen: 0, 8, 20, 25, 30, 35, 40, 60 (units per tick, scaled by the enemy's move speed word).
44 (list, action) pairs use an action for which the list has no entry in that action's own
"finished" event (for example the dragon's melee and spell actions); those lists depend on the
fallback to event 0 (below), which is why the fallback rule matters.

### 1.5 How the exe consumes the lists (corrections to earlier notes)

* **The chooser `0x45c9f0(event)`** builds its candidate list by calling `AIEVENT::Insert(list, 0)`
  for every entry that passes: **each new candidate goes to the head**, so the candidate list is in
  *reverse* file order. The roll `rand() % sum_of_weights` is then walked cumulatively over that
  reversed list. Same odds as forward order, different entry for a given roll.
* If the weight sum is 0 the roll is -1 and the cumulative test `-1 < weight_so_far` is true for
  the first candidate: the **first candidate of the reversed list (the last listed) is chosen**.
  `r2-enemies-objects.md` says a zero sum chooses nothing; that is wrong. The shipped data has no
  zero weights, so it does not show.
* The "nothing chosen, event 1..10, 16 or 17: re-run for event 0" rule is confirmed, but note
  where `+0x200` is reset: the chooser tests `+0x200 == -1`, and its caller (`0x4591a6`, the
  enemy tick) consumes a choice by copying `+0x200` out and writing -1 back to `+0x200` and
  `+0x1fc` before it calls the action starter. So the test means "nothing chosen this call".
* **Distance conditions** call `0x459500(this, out, min, max, 1)`: the nearest of the four player
  slots (same scenario, HP > 0) by box-to-box distance (`0x4143c0`) inside `[min, max]` (-1 =
  open), and **only when no player qualified the companion** (character `16000000 + n`, alive
  flag, not hidden). So a distance condition can be satisfied by the companion.
* **HP conditions** use `hp * 100 / max_hp` (C integer division) against the min/max percent, each
  bound ignored at -1.
* **Action 8** (`0x45c5e0`): resets the action timer and sets `+0x1fc = 8`, raises no event and
  starts no state. Chosen once it would freeze the enemy's AI until a stagger; no data uses it.
  Nothing to implement; OpenSF correctly never chooses it.
* **Cell bits** `0x400 / 0x800 / 0x1000` of an animation cell crossed this tick: sound slot 0 / 1 /
  2 (`0x45a2a0`), bit `0x40` is the strike. OpenSF already reproduces this
  (`enemy_cell_sounds`); the "not reproduced yet" text in `formats.md` is stale.
* **Params 6, 7, 8:** `param[6]` non-zero = the walk state draws animation 9 (run) instead of 1;
  `param[7]` = approach/retreat jitter interval in ticks (0 = 1); `param[8]` = its chance in
  percent. Implemented in OpenSF (`SF_AIP_RUN`, `SF_AIP_JITTER_*`); `formats.md` still lists them
  as unknown.

---------------------------------------------------------------------------

## 2. RKC_RPG_SCRIPT.dll: object model and the binary reader

### 2.1 Classes

| class | fields |
|---|---|
| `SCRIPT` (0x1c) | `+0` TEMP flag count, `+4` TEMP array, `+8` NET flag count, `+0xc` NET array, `+0x10` sentence block, `+0x14` status block, `+0x18` message block |
| flag entry (12 bytes) | `id`, initial value, third word = the flag's name pointer, set only by the text compiler (zero for a binary-loaded script; r1 calls it "spare") |
| `MESSAGE` (0x10) | `+0` id, `+4` name (compile only), `+8` text pointer (the stored bytes, inverted back), `+0xc` next |
| `STATUS` (0x14) | `+0` network flag ("param": 1 for `[CHECKNET]`), `+4` block type, `+8` character number, `+0xc` sentence index, `+0x10` next |
| `SENTENCE` (8) | `+0` first command, `+4` next sentence |
| `COMMAND` (0x10) | `+0` opcode, `+4` operand count, `+8` array of operands (type, value), `+0xc` next |

Several accessors share an address because they are the same field read (`0x10005e00`:
`SCRIPT::GetNetFlag()` and `STATUS::GetSentence`; `0x10005e10`: `MESSAGE::GetID`,
`COMMAND::GetOpecode`, `STATUS::GetNetworkFlag`, `SCRIPT::GetTempFlagCount`; and so on). Each
catalog row carries the first Ghidra name.

### 2.2 `ReadBinary` (`0x10005590`)

Layout exactly as in `formats.md`. What the earlier text lacked:

* The magic check compares only the first **12** bytes (`ScenaScriptV`); the three version digits
  go through `atoi` and are ignored. Any `ScenaScriptVnnn` loads.
* **No validation at all**: counts are used as read (`GlobalAlloc(count * 12)`, `count * 8`), a
  negative or huge count is not rejected, indexes in `IF` bodies and status blocks are not checked
  against the sentence count at load time.
* TEMP and NET entries are stored in 12-byte slots (the third word stays 0, `GlobalAlloc` with
  `GPTR`). The text compiler sorts both arrays ascending by id before writing; the exe's lookups
  (`0x430770` and friends) binary-search them, so a binary file must keep ids ascending.
* Strings: `id`, `len`, then `len` bytes; an allocation of `len + 1` zeroed bytes, the bytes are
  bitwise inverted in place. `len == 0` reads nothing. The DLL's own writer stores `strlen` bytes
  without the NUL; the shipped files' lengths therefore may or may not count the NUL
  (`formats.md` says NUL-terminated); both decode the same.
* Status entries are appended in file order. `STATUSBLOCK::Get(index)` is a list walk.
* Sentences are appended in file order; their position is the sentence number used everywhere.
* On a short read the function returns 0 and leaves what it has. The exe checks the result of the
  scenario load (unverified where it reports it).

### 2.3 Block selection (this is what the exe runs)

`STATUSBLOCK::Get(type, character)` (`0x10006940`) returns the **first** node in file order whose
type and character number match; the second overload `Get(index)` is used to iterate.

* `[CHECK]` (0), `[TALKEND]` (1), `[RECVNETFLAG]` (2), `[ENEMYDEAD]` (4), `[ROUTIN n]` (6) go
  through `Get(type, character)`: **only the first block with that header runs**, even if the
  file has more (exe `0x4308c0`, `0x430940`, `0x4309a0`, `0x430a40`, `0x4309f0`). In a single
  player game the "param" (`[CHECK]` or `[CHECKNET]`) is ignored; in network mode 2 a block with
  param 1 is forwarded to the host.
* `[EXECFUNCTION]` (5), `[ENTRYSCENARIO]` (7), `[ENDCARDGAME]` (8) and `[ONJUDGE]` (3) iterate the
  whole chain in file order, so every such block runs. Per tick (`0x4305d0`): all `[EXECFUNCTION]`
  sentences first, then, only for the runner of the local player's scenario, every `[ONJUDGE c]`
  whose character exists and whose box overlaps the local player's box (`0x414350`, closed
  intervals on both axes, boxes = position + rect). There is no entry latch: it runs on every tick
  of the overlap.
* A sentence is run by `0x430ab0`: commands in order; it stops at the first command that returns 0.
  The executor returns 1 for every opcode except `IF`, which returns its body's result, so in
  practice a sentence always runs to the end. An out-of-range sentence index runs nothing.
* The shipped scripts have **one duplicated header**: `Scenario/01020001`, `[CHECKNET 10040001]`
  twice (sentences 73 and 98). Only the first ever runs in the original.
* Shipped statuses: 1922 over 36 files. `[CHECKNET]` on objects 635, `[CHECK]` on objects 111 and
  on NPCs 25, `[ONJUDGE]` 118 (all on objects); `[ROUTIN n]` ids 11000..41003 (no character, the
  id is stored as the target).

### 2.4 Opcodes seen in the shipped scripts

Operand counts per opcode (all shipped uses agree): 0:4 1:2 2:6 3:2 4:0 5:1 6:2 7:0 8:0 9:1 10:6
11..15:2 16:4 17:2 18:1 19:1 20:6 21:2 22:1 23:1 24:3 25:4 26:7 27:8 28:1 29:1 30:14 31:3 32:3
33:6 34:2 35:3 36:7 37:1 38:1 39:3 40:2 41:1 42:2 43:2 44:1 45:1 46:2 48:1 49:1 50:1 51:20 52:2
53:1 54:1 55:1 56:4 57:1 58:3 59:2 60:1 61:1 62:3 63:2 64:1 65:4 66:1 72:0.
Never used by any shipped script: 47 (GETCHARTRANS), 67..71, 73..75 (MEMORIZEMAGIC ...
SETITEMDIRECT, STARTCARDGAME, GETCARDGAMERESULT); 72 (CHANGECOLOR) occurs with no operands.
`ROUTINNET` offline does nothing (`0x419050` sends a packet only when the network role is 2).

---------------------------------------------------------------------------

## 3. The text compiler (never called by the game)

`ReadText` (`0x10004910`), `ReadSentence` (`0x10004650`), `AnalyzeCommand` (`0x10001340`),
`AnalyzeOPERAND` (`0x10004100`), `AnalyzeOPERAND_NETFLAG` (`0x100045a0`), `AnalyzeCharacterNo`
(`0x10001180`), `AnalyzeOperator` (`0x10001280`), `WriteBinary` (`0x10005970`) form the script
compiler that produced the shipped `.Scs`. The exe never calls them; they are the source of the
names and the grammar below.

### 3.1 Source grammar

* Lines are read with `fgets` (4096 bytes), CR/LF stripped, tabs and spaces trimmed (Shift-JIS
  aware); empty lines and lines starting with `;` are skipped.
* `[MSG<n>]` or `[MSG name]` opens a message; following lines up to the next header are its
  text. `[INITTEMP]` and `[INITNET]` open flag lists of lines `name,value` or `id,value`.
* Block headers: `[CHECK c]`, `[CHECKNET c]` (status param 1), `[TALKEND c]`, `[ONJUDGE c]`,
  `[EXECFUNCTION]`, `[ENTRYSCENARIO]`, `[ENDCARDGAME]` (characters of the last three stored as
  -1), `[ENEMYDEAD c]`, `[ROUTIN n]` (the id is stored as the target), `[RECVNETFLAG f]`
  (the flag through `AnalyzeOPERAND_NETFLAG`). A block's lines form a sentence that ends at
  `[END]`/`END` or the next header. Every header becomes a status entry whose sentence index is
  the new sentence's position.
* `IF a op b` followed by indented lines compiles to opcode 0 with four operands `a, op, b,
  sentence` where the body is a **new sentence appended at the end of the sentence block**
  (which is why sentence numbers are not in source order).
* Character names: `PLAYER` 0, `E<n>` 14000000+n, `I<n>` 16000000+n, `O<n>` 10000000+n,
  `P<n>` 12000000+n, `R<n>` 4+n (the meaning of 4..9999999 is unknown; the only shipped
  characters in that range are the `[ROUTIN]` ids).
* Operands: message name, declared TEMP/NET name, `TEMPn`, `NETn`, `ELIVn`, `MSGn`, `PLAYMODE`,
  `EXSTRGn`, `CPOSXc`, `CPOSYc`, `CCHECKc`, `SHOWc`/`EXSTc`/`MEANc` (NET ids `c + 1e8/2e8/3e8`),
  `WARPn`, `SAVEn`, `QUESTn`, a character name, or a number.
* Commands are matched by name prefix in a fixed order, longest names first where one is a
  prefix of another (`TALKPARTNERSTATUS`, `TALKPARTNER`, `TALK`; `ROUTINNET` before `ROUTIN`;
  `CREATEITEMTABLE` before `CREATEITEM`, `CREATEEFFECTCHAR` before `CREATEEFFECT`). Operands are
  space separated through `sscanf`. Optional operands fall back to fixed values: `TALK` result
  operand `(1, -1)` (no variable), cancel `(1, -1)`, speaker `(0, -1)`, y offset `(0, -1)`,
  window `(0, 0)`; `TALKPARTNER` fixes window `(0, 1)`.

### 3.2 `WriteBinary`

Writes in the order of section 2.2 with TEMP and NET entries as `(id, value)` pairs; messages with
`strlen` bytes (inverted, no NUL); statuses as four i32; sentences as `n_cmds` and per command
`opcode`, `n_ops`, the operand array.

### 3.3 Character states `SHOWc`, `EXSTc`, `MEANc`

Plain NET variables with the id offsets above; the engine (not the DLL) appends them at load
(`r1-player-items.md` section 1).

### 3.4 CCHECKc (operand type 9), settled

The DLL only stores it (type 9, value = character number). The exe (`0x4346b0` case 9)
evaluates it to 1 when **all** hold: the operand reader's runner is the one of the local player's
scenario; the character exists in that scenario; the local player's `+0x3f8` mouse object has its
`+8` field equal to 1 (the left button is held; `r1-player-items.md` section 2 once read it as the item window being up, which is wrong);
the screen's display list has an entry, searched from the last (topmost) entry down, that passes
the hover test `0x417070(…, 0x80000000)`; that entry's character number equals `c`; and the
distance between the entry's box and the player's box (`0x4143c0`) is at most the player's reach
field `+0x3f4`. Otherwise 0. It is read-only.

Use in the shipped data: 27 operands in 11 scenarios (`00000004`, `00010000`, `00010001`,
`00010003`, `01020000`, `01020001`, `01030000`, `01030001`, `01040000`, `01040001`, `01050000`),
all on the objects `10041000..10041003`, each inside an `[EXECFUNCTION]` that copies the value
into a TEMP variable every tick; the whole mechanism is the hold-to-use lever of `formats.md` (for instance `00010001` sentence 100: `TEMP1000002 = CCHECK
10041000`, then branches on `PLAYMODE`, `TEMP1000047`, `TEMP1000046`).

---------------------------------------------------------------------------

## 4. Function index

Game-code rows (all `documented`; the one-line summary of each is in `catalog.csv`).

AICONTROL (44): `0x10001000..0x100020b0`: `AICONTROL` ctor, dtor, `Get`, `GetNo`, `GetCount`,
`Insert`, `Delete`, `Copy`, `Release`, `WriteFile`, `ReadFile`, `GetFromName`; `AIDATA` ctor,
dtor, `Copy`, `Release`, `SetActionNo`, `GetCondition`, `SetCondition`, `SetEventNo`,
`GetParameter`, `SetParameter`, `GetEventNo`, `GetActionNo`; `AIEVENT` ctor, dtor, `Get`, `GetNo`,
`GetCount`, `Insert`, `Delete`, `Copy`, `Release`; `AILIST` ctor, dtor, `Release`, `GetCount`
(18), `Get`, `Copy`, `GetEventNoFromAIDataNo`, `GetAIDataFromAIDataNo`, `SetName`,
`GetAIDataCount`, `GetAIData`.

SCRIPT (61): `0x10001000..0x10006940`: the script object (ctor, dtor, `Release`, the compiler
group of section 3, `ReadBinary`, `WriteBinary`, the block getters and the flag lookups), then the
container classes `COMMAND`, `MESSAGE`, `MESSAGEBLOCK`, `SENTENCE`, `SENTENCEBLOCK`, `STATUS`,
`STATUSBLOCK` (ctor, dtor, `Release`, `Get`, `GetNo`, `GetCount`, `Insert`, `Delete`,
`GetMessageNoFromName`, `GetFromID`, and the two-argument `STATUSBLOCK::Get(type, character)`).

Runtime rows (now `library`, subsystem `crt`): AICONTROL `0x100020c0..0x10005dc3` (127 with the
32 already marked), SCRIPT `0x1000697c..0x1000cb05` (182 with the 42 already marked): `operator
delete`, `malloc`/`free` and the small-block heap, `atoi`, `sscanf`, `fgets`, `fopen`/`fclose`,
`_output`, `_flsbuf`, the multibyte and locale tables, the per-thread data, the C++ exception
frame handler (magic `0x19930520`), vector constructor/destructor loops and the `DllMain` body.
The names are role guesses from the first lines of each function; none of it is game logic.
