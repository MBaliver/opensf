# RE: the network protocol of ShadowFlare.exe, message by message

Source: `ShadowFlare.exe` (Ghidra decomp, `ShadowFlare.exe.orig.bak` read with objdump where the decompiler
failed: `0x418640`, `0x419f60`), `RKC_NETWORK.dll` for the transport, `RK_FUNCTION.dll` for section 13.
Read 2026-12-10. Written from the code; nothing was run. "Confirmed" = read in the function; "guess" =
inferred and marked. All integers are little-endian i32 unless a width is given. Offsets in packets are
hex byte offsets from the start of the payload; offsets on objects (`player+0x..`) are in
`r1-structs.md` / `r2-structs.md`. Where OpenSF would need hooks: `exe-netmsg-divergences.md`.

Terms: **H** the host (mode 1), **C** a client (mode 2), **line** the TCP connection a packet travels
on (0, 1, 2), **info** the message id, **slot** a player index 0..3 (0 = the host's own player).

---

## 1. Play modes: single player is mode 0 (CORRECTED, confirmed by running the original)

`DAT_00482db0` is the play mode: 0 single player, 1 host (server), 2 client. It is the field `+0x20` of the
title object at `0x482d90` (`this` of `0x421c50`). Who writes it: the **mode dialog `0x424d80`** writes **0**
for SINGLE MODE (`title+0x20 = 0`, then page `0x14`); the **ONLINE MODE page `0xb` (`0x4253c0`)** writes
**1** for CREATE GAME (first box x241..398, y208..219; page `0x14`, clip `0x38`) and **2** for JOIN GAME
(second box x240..399, y243..252; page `0xc`, clip `0x37`); BACK (x284..356, y279..290) and ESC go to page
10. Up/Down move the selection (clip `0x3a`), Enter acts on it. The mode dialog's ONLINE box (x220..420,
y208..219) opens page `0xb` (clip `0x37`; Enter on selection 0 does the same with clip `0x38`).
Page `0xc` (`0x425830`): a 15 character box at (243,225) with the label "Host IP Adress" (shadow
(0xf4,0xce) black, (0xf3,0xcd) white), OK (hover x369..406, y276..288; enabled only when the text is not
empty; parses `%d.%d.%d.%d` into `title+0x2c`, then page `0x14` clip `0x38`), BACK (hover x233..306,
y276..288; ESC too; page `0xb` clip `0x37`) and a paste button (box x375..391, y229..243, also Ctrl+V).

`0x41d970` has a distinct `DAT_00482db0 == 0` branch (role 0, no sockets). Mode 1 creates the local player
with role 1, calls `RKC_NETWORK_SERVER::Initialize(3, 3, null, 0xf, 0, 0xf)` and `Start`, and prints
`HOST IP Address : %03d.%03d.%03d.%03d` for 300 ticks (`Game+0xa760 = 300`); if the server cannot start
(port in use) it shows error 3 and returns to the title. Mode 2 is the client path (section 6).

**An earlier version of this section said "single player is host mode (mode 1)". That was wrong**: it was
read from the first button of `0x4253c0` without noticing that the title's SINGLE MODE button is on the
mode dialog `0x424d80` and writes 0. Interop test (`docs/net-design.md`, section 9): the original in
CREATE GAME listens on 12648 and accepted an OpenSF client; the original in single player does not listen.
The code guarded by `mode == 1` (hit relays, death records, drops, net flags) therefore only runs when
hosting. `PLAYMODE` (`0x4346b0`) returns this variable: 0 in single player, 1 host, 2 client.

---

## 2. Transport (RKC_NETWORK.dll; confirmed from the DLL, what the exe relies on)

* TCP, port 12648 (0x3168). The client opens **6 sockets** = 3 lines x 2 (`Initialize(ip, 3, ...)`; the DLL
  stores `2 * lines`, `lea eax,[edx+edx]` at DLL `0x100014ae`); the server `Initialize(3, 3, ...)` = 3 lines
  per connection, up to 3 connections. Socket index `2*line` carries host to client, `2*line+1` client to
  host. A connection is "ready" (status 2) only when all 6 sockets have arrived. (An earlier version said
  3 sockets; wrong, `dll-network-protocol.md` had it right. Confirmed on the wire: six connections per
  client, indices 0..5.)
* Per socket, client to server, the first thing is `u32 socket index` (0..2) then `u32 connection id`
  (-1 on socket 0). The server answers socket 0 with `u32 connection id` (a counter from 0); sockets 1..5
  send the id they were given and get no answer. Every value is an acknowledged transfer (the receiver
  answers `0xFFFFFFFF`; DLL `0x10003a30..0x10003b40`). No user info is used (the game passes null). The client
  gives up after 120000 ms (`Connect(120000)`).
* Frame (both ways, per socket): `u32 length` then records until `length` is used: `u32 serial` (the
  sender's running packet number), `u32 size`, `u32 info`, `size` bytes. Each socket thread packs every
  queued packet of its line into one frame, sends it, sleeps 1 ms.
* `SetSendPacket(line, size, info, data, disc, replace, front)`: `replace == 1` first deletes every queued
  packet with the same `line` and `disc` (the new packet takes the place of the first deleted one);
  `front != 0` queues at the head. `disc = -1` with `replace = 0` means "never replaced". Receivers see
  `(line, serial, size, info, data)`.
* The receive queue is one list in arrival order across the 6 sockets. A packet whose handler returns 1 is
  deleted; a packet with no handler for its (line, info) **stays queued forever** (the join request is
  handled this way, section 6.2). Order across lines is not guaranteed; order inside a line is.
* No compression, checksum, encryption or authentication anywhere: `RK_Huffman*` and `RK_Lz*` are never
  called by the network code (section 13). Any client may claim any slot id in its packets (the host only
  refuses id 0 for infos 7 and 8).

Lines used: **0** = state and events (everything reliable), **1** = per-player streams (7, 8, 9, 0xd, 0x10,
0x11), **2** = companion stream (0xa) and the sync barrier copy of 0xf.

---

## 3. Dispatch tables

Client (`0x41c7b0` -> per packet by `line`):

| line | dispatcher | info -> handler |
|---|---|---|
| 0 | `0x418430` | 4 `0x418640`, 5 `0x418750`, 0xb `0x418a80`, 0xc `0x418b00`, 0xe `0x418e20`, 0xf `0x418ea0`, 0x12 `0x419ad0`, 0x13 `0x419bb0`, 0x14..0x1f and 0x23 `0x4190b0`, 0x21 `0x418fb0`, 0x24 `0x418880` |
| 1 | `0x418550` | 7 `0x418830`, 8 `0x418900`, 9 `0x4189b0`, 0xd `0x418d40`, 0xf `0x418ea0`, 0x10 `0x418f70`, 0x11 `0x418d80` |
| 2 | `0x418600` | 10 `0x418940`, 0xf `0x418ea0` |

Host (`0x41c7b0`, per connection):

| line | dispatcher | info -> handler |
|---|---|---|
| 0 | `0x419da0` | 0xb `0x41aa80`, 0xc `0x41ab20`, 0xe `0x41ad70`, 0x12 `0x41bfa0`, 0x13 `0x41c300`, 0x22 `0x41bf00` |
| 1 | `0x419e70` | 7 `0x41a720`, 8 `0x41a810`, 9 `0x41a8f0`, 0xd `0x41ac90`, 0x10 `0x41aed0`, 0x11 `0x41c590` |
| 2 | `0x419f30` | 10 `0x41c6b0` |

Info 1 (join request), 0 (slot), 2, 6 are consumed outside the dispatchers (section 6). Info 3 and 0x20
are never used.

### Per-tick pump `0x41c7b0` (called from `game_frame_tick` after the input poll, confirmed)

* Mode 1: if the server is not active, error 3 and back to the title. Else `0x419f60` (accept new
  connections and finish pending joins), `0x41a450` (drop lost connections), then each connection's
  packets in queue order through the table above.
* Mode 2: if the client is not active, error 2 and back to the title. Else the client's packets through its
  table. (The join states 1..4 of `0x41d970` run instead of this pump until the join is done:
  `Game+0xa090 == 0`.)
* After the pump, `+0x43c == 1` (a map change is pending on the local player) runs `0x41c9a0`
  (section 8); `+0x43c == 2` makes the tick skip the player's own tick (the client waits for the sync).

---

## 4. The player record (0x8b8 bytes), used by infos 1, 2, 4, 0x11 and the snapshot

Written by `0x445210`, read by `0x445180` (confirmed). 0x22e dwords.

| off | size | field |
|---|---|---|
| 0x000 | 4 | player slot (`player+4`) |
| 0x004 | 4 | scenario (map) number the player is on (`player+0x458 -> +4`); 0 if none |
| 0x008 | 4 | entry id (spawn) to enter the map at. Not written by `0x445210`; the join code writes it (`player+0x15a8`); stale in other uses |
| 0x00c | 4 | serial `player+0x15d8` (counts map changes/resets; packets from an older serial are dropped) |
| 0x010 | 4 | x (`player+0x2e0`) |
| 0x014 | 4 | y (`player+0x2e4`) |
| 0x018 | 4 | facing 0..7 (`player+0x31c`) |
| 0x01c | 0x160 | the stat block `player+0x10 .. 0x16f` (0x58 dwords): name (24 bytes, NUL padded), then the 82 saved stats (sex, class, ..., level at +0x34, ..., companion row/level/exp/KO at +0x150..+0x15c). `r1-structs.md` |
| 0x17c | 0x710 | the equipment record (section 4.1) |
| 0x88c | 0x2c | 22 spell levels as i16 (`player+0x1498`, one per spell, 4-byte stride in memory) |

**On join** the client overwrites +0x004 with `player+0x15a4` (the scenario number it will enter) and +0x008
with `player+0x15a8` (the entry id): these two fields of the saved file are a scenario number and a spawn
id, not map coordinates (`r1-structs.md` and `r3b-world-effects.md` call them "x, y" by mistake: they are
passed as `param_2` and `param_3` of `0x426200`, which looks the scenario up by number).

### 4.1 Equipment record (0x1c4 dwords = 0x710 bytes; info 0xd and inside the player record)

`0x4452c0` writes it from the worn items of the local player, or copies the cached `player+0x590..0xc9f` of a
remote one; `0x445430` caches it and, **only if the receiver is not the local player** (`+0x2d0 & 1 == 0`),
frees the worn items and rebuilds them with `item_create` (`0x462d30`).

| dword | content |
|---|---|
| 0 | player slot |
| 1 | weapon (`+0x4f4`) item id or -1; dwords 2..0x33 = its 200-byte export (kind 0, `0x4674d0`) |
| 0x34 | helmet (`+0x4e8`) id or -1; 0x35..0x66 = kind 1 export (200 bytes, `0x466720`) |
| 0x67 | body armor (`+0x4ec`); 0x68..0x99 kind 1 export |
| 0x9a | shield (`+0x4f8`); 0x9b..0xcc kind 1 export |
| 0xcd | boots (`+0x4f0`); 0xce..0xff kind 1 export |
| 0x100..0x103 | accessory ids (`+0x4fc..+0x508`) or -1 |
| 0x104 + 0x30 i | accessory i: kind 2 export, 0xc0 bytes (`0x4658a0`), i = 0..3 |

Item export sizes by kind (`0x465ea0`): weapon 200, armor 200, accessory 0xc0, consumable 0, misc (coin
stack) 4 (the count). The export is the bonus triples and extras of the item (`r1-player-items.md`).

---

## 5. Messages

Each entry: id, direction, line, size, `disc/replace` of the send, when it is sent, layout, what the receiver
does. "Map number" is `field_4` of the scenario (`0x456230`). Receivers that need "the same map" compare the
packet's map number with the receiving player's own scenario number.

### 5.1 Join and leave

**0 slot assignment** H -> C, line 0, 4 bytes. `0x419f60`, right after a connection reaches status 2 and a free
slot (1..3, `+0x2d8 == 0 && +0x2d4 == 0`) exists. Payload `i32 slot`. The host marks the slot reserved
(`+0x2d4 = 1`, connection id stored at `+8`). No free slot: the connection is released (dropped).
Receiver: `0x41d970` state 1: `DAT_0048e2b0 = slot`, `player_manager.local = slot` (`0x434ce0`).

**1 join request** C -> H, line 0, 0x8c4 bytes, `0x41d970` state 1 right after getting the slot. Layout: `i32
2, i32 1, i32 0` (the build id triple `DAT_0048e2c0/2bc/2b8`, set by `0x420c10`), then the 0x8b8 player
record (section 4) of the freshly created local player. The client first builds its player (name and stats
from the chosen save, role 2), enters its saved map locally (`0x426200`), and exports the record with
[1] = `player+0x15a4`, [2] = `player+0x15a8`. Receiver: `0x419f60`. A mismatch of the triple releases the
connection and ends the accept loop for this tick. The packet is not handled by the dispatchers, so it
stays queued until `0x419f60` takes it with `GetRecvPacket(line 0, info 1)`.

**2 player list** H -> C, line 0, `n * 0x8b8` bytes, answer to info 1. One record per player with
`+0x2d8 == 1` on the host (slot 0 first); the joining slot is not in use yet so it is not in the list.
Receiver: `0x41d970` state 2: for each record: `players[rec[0]]` is initialised (`0x440f70` with the name at
rec+0x1c, `0x440c20`), `0x445180(rec)`, role = 1 if the slot is 0 (the host) else 2, `0x426200(slot, rec[1],
entry 0, no reset, no pos, base -1)`, then `x, y, facing = rec[4], rec[5], rec[6]`. The client also exports
its own record into `DAT_0048d9f8` for later.

**6 portal slots** H -> C, line 0, 0x50 bytes, sent right after info 2. 4 x 5 dwords from `0x420b00`: `{active
(+4), owner (+0), source map (+8), x (+0xc), y (+0x10)}` of the four portal slots (`Game+0xa974 + 0x6c *
i`). Receiver: `0x41d970` state 3 through `0x420b30`: a slot with `active == 1` is opened with `0x420020(slot,
owner, map, &pos)`. Slots with active 0 are ignored (an open portal on the client is never closed by this
message).

**4 player joined** H -> every other human C, line 0, 0x8b8 bytes. Sent by `0x419f60` after the new player is
built on the host and the snapshot (info 0x14..) has been queued; the record is re-exported on the host
(`0x445210`) so [4..6] are the position the host placed it at (the entry spawn). Receiver `0x418640`: if
`players[rec[0]]` is not in use: `0x440f70`, `0x440c20`, role = (slot != 0) + 1, `0x445180`, `0x426200(slot,
rec[1], rec[2], 0, 0, -1)`, then position and facing from rec[4..6], and the log line `Player [%s] login to
this world.` in colour (0xe0, 0xe0, 0x40) in the local player's top-left log (`+0x4e4`). Packets for a slot
already in use are ignored.

**5 player left** H -> every other human C, line 0, 4 bytes `i32 slot`. `0x41a450` when the connection of a
human player is gone (or `GetConnection` returns null). Receiver `0x418750`: ignored unless the slot is in use;
logs `Player [%s] logout from this world.` (same colour); if the player had a map: `0x4505d0` (store the
companion's HP), `0x42fef0` removes that player's mines from the map's effect list; then `0x4201a0` clears the
player's portal slot and `0x440d00` frees the player.
The host does the same itself, and additionally removes the player's object from the map's object block and,
when it was the last player on that map, releases the map (`0x41a450`, confirmed).

### 5.2 Per-player streams (line 1; `disc` = a player key, `replace` = 1 unless noted)

**7 position** both ways, line 1, 0x20 bytes. Senders `0x452060` (C) and `0x452160` (H, to every human incl.
others of its own `+0x2d8 == 1`; H only if the player has `+0x2d0 & 1` = is the local player). Layout:

| off | size | field |
|---|---|---|
| 0x00 | 4 | player slot |
| 0x04 | 4 | map number |
| 0x08 | 4 | serial `player+0x15d8` |
| 0x0c | 4 | x |
| 0x10 | 4 | y |
| 0x14 | 1 | kind: 0 = soft (the walker will go there), 1 = hard (set position now) |
| 0x15 | 1 | 1 = also put the companion at (x+200, y+200) |
| 0x16 | 1 | 1 = reset: serial is accepted whatever it is, the receiver rebuilds its stats and increments its serial |
| 0x17 | 1 | `player+0x15ec` (third toggled spell flag, signed byte) |
| 0x18 | 2 | `player+0x15dc` Berserker drain (signed word) |
| 0x1a | 2 | `player+0x15e4` Moon drain (signed word) |
| 0x1c | 1 | facing |
| 0x1d | 1 | `player+0x1628` Energy Shield flash |
| 0x1e | 1 | `player+0x1630` Magic Shield flash |
| 0x1f | 1 | padding |

Sent: from `player_tick` through `0x451eb0` every 90 ticks (`DAT_0048ce98 % 90 == 0`; the senders return
without sending on other ticks when called with kind 0 and replace 1) with kind 0, byte 0x15 = 0, replace 1;
and with kind 1, byte 0x15 = 1, byte 0x16 = the reset flag `player+0x1598`, replace 0, when the player arrives on
a map (`0x41c9a0`, section 8). `disc` is the key of the receiving connection's player slot on the host and the
player's own slot on a client; a client sends only to the host. The host's relay of a received packet (`0x41a720`)
uses `disc = sender slot` and `replace = 1 - byte[0x14]`, so a hard position is never dropped. The host sends
its own packet only if its player is local (`+0x2d0 & 1`) and to every human 1..3. Receivers: C `0x418830`, H `0x41a720` (ignores slot 0, applies, then relays
to every other human). Apply = `0x451f00`: copies the three spell-state values (and runs `0x450080`, the
stat rebuild, when they changed); if the packet's map equals the player's map and (its serial equals the
player's or the reset byte is 1): kind 0 stores the 8 dwords at `player+0x464` and sets `+0x460 = 1` (the walker
reads it: "received network position"), kind 1 sets x, y, facing, clears `+0x460`, updates the position trail
(`0x44e960`), the walker (`0x4542f0`) and, if byte 0x15 is 1, moves the companion (object `16000000 + slot`)
to (x + 200, y + 200) with its state cleared. A reset (byte 0x16 == 1) also runs `0x440c20` and increments
the receiver's serial.

**8 walk** both ways, line 1, 0x1c bytes. Senders `0x452e00` (C) and `0x452f30` (H, to every human). `disc =
player key + 0xc`, `replace = 1`. Sent from `player_tick` when something changed or every 30 ticks.

| off | size | field |
|---|---|---|
| 0x00 | 4 | player slot |
| 0x04 | 4 | map number |
| 0x08 | 4 | serial |
| 0x0c | 4 | kind: 0 = walking (state 2) toward a target, 1 = running (state 3), 2 = anything else |
| 0x10 | 4 | x: walk target x (`player+0x388`) for kinds 0/1, else the position |
| 0x14 | 4 | y (same) |
| 0x18 | 1 | facing |
| 0x19 | 1 | `player+0x159c` (the SETUNLOCKSW flag) |
| 0x1a | 2 | padding |

Change test: facing, map, kind, x, y or the flag differ from the last sent copy (`player+0x128c`, 7 dwords) or
`tick % 30 == 0`. Receivers C `0x418900`, H `0x41a810` (ignores slot 0; applies; relays to the others).
Apply = `0x452da0`: if map and serial match, copies 7 dwords to `player+0x488`, sets `+0x484 = 1` and
`+0x159c = byte 0x19`; the walker (`0x443490`) consumes `+0x494` kind, `+0x498/+0x49c` target and `+0x4a0`
facing.

**9 chat** both ways, line 1, `strlen + 0x18` bytes, no `disc`, `replace = 0`. Sender `0x4522b0` (only for the local
player, only when the player is local `+0x2d0 & 1`), called by `player_hotkeys_and_text_answer` (`0x4429b0`)
when the chat edit box finishes with a non-empty line (RETURN opens the box, `0x441970`; SHIFT held at that
moment sets channel 1).

| off | size | field |
|---|---|---|
| 0x00 | 4 | sender slot |
| 0x04 | 4 | channel: 0 = say (shown at the speaker's feet), 1 = a log line shown in the top-left log of every machine (SHIFT+RETURN) |
| 0x08 | 4 | map number of the sender |
| 0x0c | 4 | text length n (without NUL) |
| 0x10 | 1 | colour component C (third argument of the log call: 0xe0 or 0xc0) |
| 0x11 | 1 | colour component B |
| 0x12 | 1 | colour component A |
| 0x13 | 1 | padding |
| 0x14 | n + 1 | text, NUL-terminated (the string the player typed; for channel 1 the sender already prefixed `[name] `) |

Text is shown with the log call `0x453700(log, text, A, B, C, kind)`: channel 0 into the sender's own log
`+0x4e0` (kind 1, the line at the character's feet), channel 1 into the local player's log `+0x4e4` (kind 2,
top-left, also appended to `Log\Log_YYYYMMDD.log`). The sender prints its own copy locally (channel 0: raw text
in (0xe0,0xe0,0xe0); channel 1: `[%s] %s` with its name in (0xc0,0xc0,0xc0)) before sending. Receivers check
`size == n + 0x18`, ignore their own slot, and channel 0 needs the sender's slot in use. The host relays the
packet unchanged to every human except the sender (line 1), then shows it itself. No map filter, no length
limit on the wire (the edit box limit is 800 characters, `0x441970` argument), no profanity or flood control.

**0xd equipment** both ways, line 1, 0x710 bytes (section 4.1). `0x452910` (`player_equipment_send`, catalog name
"player_stats_send" is wrong: it sends the equipment, not stats) from the local player after anything that
changes what is worn: the weapon-set swap, item window clicks, pick-ups into the pack, dye, many spell/blow
states (the state functions call it after a change) and scripts. `disc = player key + 4`, `replace = 1`. C sends to
the host only (line 1); H sends to every human. Receivers C `0x418d40` (slot must be in use) and H `0x41ac90`
(relays to the others); both apply with `0x445430`.

**0x11 full record** both ways, line 1, 0x8b8 bytes (section 4). `0x452a90` (named `player_spells_send` in the
catalog; it sends the **whole record**): after level-up and stat changes (`on_enemy_killed` `0x4134a0`, script
SETSTAT-type ops `0x430f80`, the status window clicks `0x4474b0`, `player_use_consumable` `0x44a240`, spell use
counters `0x44f6f0`). No `disc`, `replace = 0`. Receivers C `0x418d80` and H `0x41c590`: save the receiver's own
`+0x150..+0x15c` (companion row, level, exp, KO flag: these four are **not** taken from the packet), apply the
record with `0x445180` (stats, equipment, position fields, spell levels, serial), restore the four. H relays to
the others (line 1).

**0x10 action** both ways, line 1, 0x38 bytes = 14 dwords. Sender `0x452bc0` (called by every blow, bolt, cast,
hotkey and click state) only for the local player. Two shapes:

* **Automatic** (argument null): `[0]` map, `[1]` serial, `[2]` slot, `[3]` state code = `player+0x314`, `[4]`
  unset (stack garbage; receivers store it and never read it), `[5]` facing (`+0x31c`), `[6],[7]` the 8-byte
  aim angle (`+0x1268`), `[8]` target character (`+0x1264`, -1 none), `[9]` `+0x1274`, `[10]` `+0x1278`
  (the two ints the cast states read for the target point), `[11]` x, `[12]` y, `[13]` unset. `disc = slot + 8`,
  `replace = the caller's flag`.
* **Explicit** (caller builds the block; the same 14 dwords; `disc = -1`, `replace = 0`): code in `[3]`:
  `0x2c` lay a mine (`[8]` the mine serial `player+0x154c`, `[9],[10]` x, y), `0x2d` detonate/remove a mine
  (`[8]` serial), `0x2e` companion order (`[4]` order code `companion+0x184`, `[8]` target id, `[9],[10]`
  target x, y; also sent by SPACE with `[4]` 0 or 2 for the INACTIVE toggle), `0x30` Increased-Power
  (`[6],[7]` = -1.0). Explicit blocks for state codes below 0x2c (casts that need extra fields) also exist
  (`[9],[10]` are then the cast target).
* `0x16` (the Transport cast, portal open) is a normal state code whose `[9],[10]` hold the portal position,
  see section 9.

Receivers C `0x418f70`, H `0x41aed0`: the sender's slot (`[2]`) must be in use. H also relays to every human
except the sender (line 1): `disc = slot + 8`, `replace = 1` for state codes below 0x2c except 0x16, `-1`/0
for the rest. Apply = `0x41cbe0` (same function on both): the packet's serial `[1]` must equal the sender
player's `+0x15d8`; code 0x16 opens the portal (`0x420020(slot, owner [2], map [0], &[9])`) even if the receiver
is on another map; then the sender must be on map `[0]` and the receiver on `[0]` too (the host skips its own
map test: `mode == 1`). Codes below 0x2c: copies the 14 dwords to `player+0x4a8` and sets `+0x4a4 = 1` (the
state machine `0x443490` takes `+0x4b4` next state and `+0x4bc` facing), `+0x1268 +0x126c +0x1264 +0x1274
+0x1278 +0x1270 = [6] [7] [8] [9] [10] [5]`, and snaps x, y to `[11], [12]`. Code 0x2c: creates the mine
(effect kind 1000, source 1, owner `[2]`, count 0x14, serial `[8]`, at `&[9]`, speed 200) unless a mine with that
owner and serial exists. 0x2d: the matching mine is detonated (`0x429eb0(mine, 1)`) if the sender is on the
receiver's map, else removed (`0x42ff20`). 0x2e: sets the sender's companion (id `16000000 + slot`) to order
2: `+0x184 = [4]`, `+0x18c = [8]`, `+0x190/+0x194 = [9],[10]`, `+0x164 = 2`, only if the companion's HP
(`+0xfc`) is above 0. 0x30: `+0x1550 = 0`, `+0x1554 = 900`. Codes 0x2f and above 0x30 are ignored.

### 5.3 Companions (line 2)

**0xa companion position** C -> H -> other C, line 2, 0x20 bytes. Only a client sends (`0x462980`, called by the
companion's net hook at `0x4627f0`; the host's own companions call the host path of that hook, vtable
`+0x20`, which sends nothing in the code read here). Condition: the companion exists (`+0x238 != 0`), its owner is
the local player (`id % 10 == local slot`), mode 2. `disc = companion id`, `replace = 1`.

| off | size | field |
|---|---|---|
| 0x00 | 4 | map number (`companion+0x5c`) |
| 0x04 | 4 | companion object id |
| 0x08 | 4 | an enemy's revive count (`+0x1e4`), else unset |
| 0x0c | 4 | x |
| 0x10 | 4 | y |
| 0x14 | 4 | facing |
| 0x18 | 4 | an enemy's HP (`+0xd4`), else unset |
| 0x1c | 4 | the owner's companion toggle `player+0x15a0` |

Receiver H `0x41c6b0`: finds the scenario by `[0]`, the object `[1]` must be class 5; runs the object's
vtable `+0x1c` (enemy `0x45cd20`, person `0x45db90`, companion `0x462810`: copies the 8 dwords to `companion+0x64`, sets `+0x60 = 1`, and if the id's
`% 10` is not the local slot, stores `[7]` in that owner's `+0x15a0`), then relays to every human whose slot is
not `id % 10` (line 2). Receiver C `0x418940`: map must equal the local map, runs vtable `+0x1c` of the object
`[1]` whatever its class. The host sends the same message for its own companion (`0x462870`), for people (`0x45dbc0`, every 150 ticks)
and for living enemies (`0x45cd80`, every 120 ticks each; `[2]` = revive count, `[6]` = HP). See `docs/net-design.md` section 9f.

### 5.4 Items (line 0)

**0xb item drop** both ways, line 0, `0x20 + export size` bytes. Sender `0x452420` (`item_add_send`) for the
local player whenever an item lands on the ground: left-click with a carried item, death drop
(`0x451d60`), enemy loot (`roll_drop_table` `0x417550`, `enemy_drop_gold` `0x45a030`, host only), scripts, the
pick-up that could not be absorbed.

| off | size | field |
|---|---|---|
| 0x00 | 4 | map number |
| 0x04 | 4 | drop id: the ground object number assigned by the host; **-1 from a client** |
| 0x08 | 4 | x (`item+0x48`) |
| 0x0c | 4 | y (`item+0x4c`) |
| 0x10 | 4 | category 0 weapon, 1 armor, 2 accessory, 3 consumable, 4 misc/coin |
| 0x14 | 4 | item id in its category |
| 0x18 | 4 | identified flag (`item+0x1c`) |
| 0x1c | n | the item export (n = 200, 200, 0xc0, 0, 4 by category) |

Host (mode 1) path: adds the object to the map (`0x427970`, the id comes from the map's next-object counter),
optionally flags it (`ground object +200 = 1` when `param_3 == 1`: enemy loot and drops onto a map other than the
host's; purpose not traced), and sends the packet with the real id to **every** human (line 0), including the
dropper. Client path: sends with id -1 and **does not add the item locally**; the item appears when the host's
echo arrives. Receiver H `0x41aa80`: builds the item (`item_create`, cell, flag), finds the scenario `[0]` (if it
is not loaded the drop goes on the host player's own map), and calls `0x452420` itself, i.e. assigns the id and
re-broadcasts. Receiver C `0x418a80`: only if `[0]` equals the local map: creates the item and spawns it
(`0x427970(map, item, 0, id [1])`) with the host's id. A client therefore sees its own drop only after one
round trip; an item dropped on a map the client is not on is never created there.

**0xc item pick-up** both ways, line 0, 12 bytes: `{map number, drop id, picker slot}`.

* Client wants an item (`0x4526a0`, click on a ground item, or the walk-then-click state): if a request is
  already outstanding (`player+0x41c != 0`) nothing happens; else sends it, sets `+0x41c = 1`, `+0x420 = drop id`,
  `+0x424 = map`, and keeps a copy (category `+0x428`, id `+0x42c`, export in `+0x430`).
* Host receives (`0x41ab20`): finds the scenario `[0]` and the ground object `[1]` (class 3). If found: sends the
  same packet to **every** human (the picker included), then deletes the object and frees its item
  (`0x427a40`). If not found: sets `[1] = -1` and sends the packet to the picker only (a refusal).
  The host does not check that the picker slot is the sender.
* Client receives (`0x418b00`): if the picker is the local player and a request is outstanding: if the packet's
  map equals both the pending map and the local map and the ids match, the ground object is removed from the map
  (`0x427a00`) and the item is given to the player (`0x449ef0`); if the pack could not take it the item is
  dropped again (`0x452420`, new info 0xb). With a different map (the player left meanwhile) the item is rebuilt
  from the stored copy and given or dropped. With id -1 (refusal) nothing is created. The outstanding flag is
  cleared. If the picker is somebody else: the local request for the same object is cancelled, and if the packet
  is for the local map the ground object is removed and its item freed.
* Host's own pick-up (mode 1, `0x4526a0`): takes the item (`0x449ef0`) and sends info 0xc to every human; if it
  could not take it, drops it again.
* **Trade**: there is no trade message. Items move between players only by drop (0xb) and pick-up (0xc);
  nothing stops a player picking up another player's drop, and any item is free for all.

### 5.5 Map change, barrier, snapshot

**0xe map change** both ways, line 0, 0x24 bytes. Sent by `0x41c9a0` (called from `game_frame_tick` when
`player+0x43c == 1`), section 8. Layout (9 dwords):

| off | field |
|---|---|
| 0x00 | slot |
| 0x04 | map number the player is leaving |
| 0x08 | destination map number (`player+0x440`) |
| 0x0c | entry id (`+0x444`); -1 = use the exact spot at 0x14/0x18; 100 = portal entry group |
| 0x10 | reset flag (`+0x1598`, set on death): the move increments the serial and runs the stat reset |
| 0x14 | exact spot x (`+0x448`) |
| 0x18 | exact spot y (`+0x44c`) |
| 0x1c | 1 = arrived by its own portal (`+0x450`) |
| 0x20 | entry base (`+0x454`): the owner of the portal, or -1 (then the slot is used); the spawn looked up is `base + 4 * entry id` |

Receiver H `0x41ad70`: slot in use and old != new map. If entry id is -1 and `[7] == 1` the mover's portal
slot is cleared (`0x4201a0`). `0x426200(slot, dest, entry, reset, &[5], base)` moves the remote player (the host
loads the destination map if needed). If the connection exists: `0x41afc0(slot)` queues the snapshot of the new
map (5.5, line 0), then three packets info 0xf on lines 0, 1, 2 with payload 0, 1, 2. Then relays info 0xe to every
other human (line 0). Receiver C `0x418e20`: slot in use, same portal-clear rule, `0x426200` on the mover (the
client only has a map object for it if that scenario is loaded).

**0xf sync barrier** H -> C, **one packet on each of lines 0, 1, 2**, 4 bytes `i32 line index`. `0x41ad70`,
after the snapshot. Receiver `0x418ea0` (three dispatchers route it): `Game+0xa0b0 |= 1 << index`. If the local
player is waiting (`+0x43c == 2`) and `Game+0xa0b0 == 7` and the snapshot mask `Game+0xa0b4 == 0x1fff`:
`+0x43c = 0`, and in mode 2 the map's entry scripts run (`0x4304b0`, `[ENTRYSCENARIO]` blocks) and the fade
flag `DAT_0048d8d4 = 1`. Purpose (guess): the three TCP streams are not ordered with respect to each other, so
the client waits until a marker has arrived on every line, i.e. everything the host queued on each line before the
map change was delivered. `+0xa0b0` is **never cleared** after the first complete sync in the code read, so on
later map changes the test `== 7` is already true after the first marker; only `+0x43c == 2` and the snapshot bits
gate it (quirk, unverified in play).

**World snapshot, infos 0x14..0x1f and 0x23** H -> one C, line 0, built by `0x41afc0(slot)`. Sent (a) after a join
(`0x419f60`) for the joiner's map, and (b) after every map change of that client (info 0xe). The client's
`0x4190b0` ORs the part's bit into `Game+0xa0b4`; the full set is `0x1fff`:

| info | bit | content | entry |
|---|---|---|---|
| 0x14 | 1 | all in-use players except the receiver, any map | 0x8b8 player record each |
| 0x15 | 2 | class 0 objects (scenery) of the map | `i32 count`, then `{id, x, y}` x count; empty packet (size 0) if none |
| 0x16 | 4 | class 1 objects (people/NPCs) | same layout |
| 0x17 | 8 | ground items kind 0 | 0xe0: `{object id, 0, item id, x, y, identified, 200-byte export}` |
| 0x18 | 0x10 | ground items kind 1 | 0xdc: `{object id, item id, x, y, identified, 200-byte export}` |
| 0x19 | 0x20 | ground items kind 2 | 0xd4: `{object id, item id, x, y, identified, 0xc0-byte export}` |
| 0x1a | 0x40 | ground items kind 3 | 0x10: `{object id, item id, x, y}` |
| 0x1b | 0x80 | ground items kind 4 | 0x14: `{object id, item id, x, y, count}` |
| 0x1c | 0x100 | enemies (class 2) | `i32 count`, then 0x14 each: `{id, revive counter (+0x1e4), x, y, HP (+0xd4)}`; empty if none |
| 0x1d | 0x200 | companions (class 5) not owned by the receiver (`id % 10 != slot`) | `i32 count`, then `{id, x, y}`; empty if none |
| 0x1e | 0x400 | landmines (effect kind 1000) | `i32 count`, then 0x10 each: `{owner slot, x, y, serial}`; empty if none |
| 0x1f | 0x800 | NET flag table of the map's script runner (`runner+0x18` count, `+0x1c` table) | `i32 count`, then 12 bytes each `{flag id, value, spare}` |
| 0x23 | 0x1000 | enemy-alive (ELIV) table (`runner+8`, `+0xc`) | same layout |

The NET table includes the script's declared flags plus `SHOWc`, `EXSTc`, `MEANc` flags of every object
(ids + 100000000, +200000000, +300000000, `0x4300e0`). The correct assignment of 0x1f / 0x23 (the earlier
note in `r3b-world-effects.md` swapped them; confirmed by the sender reading `+0x18/+0x1c` for 0x1f and
`+8/+0xc` for 0x23).

Client apply: 0x14 sets `Game+0xa6ec = 0` and, for each record whose slot is in use (`+0x2d8 == 1`) and is not the
local player, `0x445180`. 0x15/0x16 set the position of the existing object with that id (`0x45e100`,
`0x45d5d0`, which also clears the NPC's state fields), only if the class matches. 0x17..0x1b create the
ground object (`objlist_insert(list, 30000000, id)`, `object_init`, `item_create`, cell, identified flag, then
the object's vtable `+4` attaches the item). 0x1c: for each enemy found: position, `+0x1e4`, state 7 (idle),
HP <= 0 -> state 11 faded corpse (`0x45a210`). 0x1d: sets the companion's `+0x18/+0x1c` position (skipping own).
0x1e: creates the mine if none with that owner and serial exists. 0x1f, 0x23: freed and copied to
`Game+0xa6e4/0xa6e8` and `+0xa6f4/0xa6f8`. After every part, if the mask is `0x1fff` and `+0xa6ec == 0`, the
script runner of the map is built (`0x4300e0` with the NET and ELIV tables) and `+0xa6ec = 1`. Because the
mask is never cleared after the join, on a **later** map change the runner is built right after the first part
(0x14) with the tables of the previous snapshot (quirk, unverified in play; first join is correct because
`0xa0b4` starts at 0).

### 5.6 Combat and deaths (line 0)

Authority (confirmed): every machine simulates enemies, missiles and effects of the map its local player is
on; there is no stream of enemy positions. The attacker's machine rolls the hit. Hit points and deaths are
decided by the host; clients keep a copy of HP that never drops below 1 until the host says dead. Damage to a
player is computed and applied only on that player's own machine.

**0x12 enemy hurt** C -> H and H -> C, line 0, 0x20 bytes. Sender: `enemy_take_hit` `0x459690` when the
attacker is the local player or its companion (`id % 10 == local slot`) and damage > 0: `0x419b70` (C, to the
host) or `0x41c250` (H, to every human on the same map). Layout:

| off | field |
|---|---|
| 0x00 | map number |
| 0x04 | attacker id from the attack record: the player slot, or a number above 9 for a companion (`% 10` is always the slot) |
| 0x08 | enemy object id |
| 0x0c | 1 if the attack record's kind is 3 (a spell), else 0; stored by the host as `+0x29c`, the killer's "by spell" flag |
| 0x10 | damage |
| 0x14 | 1 if the attacker id > 9 (a companion) |
| 0x18 | enemy x |
| 0x1c | enemy y |

Client side: HP -= damage locally (floor 1) right after sending. Host receiver `0x41bfa0`: the enemy `[2]`
must be class 2 with HP > 0. Credits `min(HP, damage)` to `enemy+0x288 + 4 * ([1] & 3), milestone 2 check: the index is masked with 0x80000003, the killer slot stays [1] mod 10` (the per-player
damage array), HP -= damage. If HP <= 0: HP = 0, position = reported, `+0x29c = [3]`, `+0x2a0 = 0`,
`+0x2a4 = [1] mod 10` (the killer slot), and `on_enemy_killed` (`0x4134a0`) runs for the host's own player. Else,
if `[5] == 0` and the host's enemy is 300 or more units from the reported position, the host snaps it there
(the leash). Then relays the packet (info 0x12, line 0) to every human whose slot is not `[1]` and who is on
map `[0]`. Client receiver `0x419ad0`: the enemy must be class 2 on the local map: HP -= damage (floor 1), position
= `[6],[7]`.

**0x13 death** both ways, line 0, 0x30 bytes. Layout (12 dwords): `[0]` map, `[1]` kind (0 player, 1 monster or
companion), `[2]` id (player slot, enemy id or companion id).
For kind 1 from an enemy (`enemy_state_death` `0x45bec0`, host only): `[3]` `+0x2a0`, `[4]` killer slot `+0x2a4`,
`[5..8]` the four per-player damage totals `+0x288..+0x294`, `[9]` kind `+0x29c`, `[10],[11]` x, y.
For a companion knocked out (`companion_state_knocked_out` `0x461990`): kind 1, `[2]` = companion id, `[10],[11]`
= x, y (owner side sends: C via `0x419d60`, H via `0x41c4e0`).
For a player fall (`player_state_fall` `0x435b60`, `+0x1a4 == 0`): kind 0, `[2]` = slot; sent by the dying
player's machine.
Host receiver `0x41c300`: kind 1: if the id is a companion (class 5) not owned by the host, sets its `+0xfc = 0`;
relays to every human (the sender included). Kind 0: the player's `+0x1a4 = 0` (HP) and `+0x1598 = 1` (reset on
respawn), relayed to the humans except the dying slot. Client receiver `0x419bb0`: map must match: kind 1 + enemy:
HP 0, position = `[10],[11]`, per-player damage = `[5..8]`, then `on_enemy_killed(enemy, [9], [4])` runs for
the local player, then if the local slot is the killer (`[4] == local`) the three toggled spell auras are
re-applied (`0x44f6f0`); kind 1 + companion of another player: `+0xfc = 0`; kind 0: the player `[2]`'s HP 0 and `+0x1598 = 1`.

**0x24 enemy revive** H -> C, line 0, 0x18 bytes: `{map, enemy id, revive counter (+0x1e4, already
incremented), facing (+0x10), x, y}`. Sent by `0x45ce90` from the revive routine `0x45a140` (script
RESSURECT, `enemy_revive`) in mode 1 to every human. Receiver `0x418880`: map must equal the local map, enemy
class 2: `0x45cfe0` runs `0x45a140(pos, facing)` and sets `+0x1e4 = [2]`.

**Kill rewards**: each machine runs `on_enemy_killed` (`0x4134a0`) for its **own** local player from the death
packet (the damage array tells it its share: `exp = table(damage * 10 / maxHP) * enemy.exp / 100`); the
kill counters, the "killed by weapon" stat and the level-up happen locally and are then sent as info 0x11.
**Loot**: only mode != 2 rolls the drop table (`enemy_state_death` calls `0x45a000` and `0x45a030`); the items
reach clients as info 0xb with host-assigned ids. So the host decides everything that can be picked up.

### 5.7 Script messages

**0x22 script request** C -> H, line 0, 0x10 bytes: `{map number, slot, kind, id}`. Sender `0x419050`
(returns without sending unless mode 2): kind 0 from `script_run_check` (`0x4308c0`): the player clicked a
character whose `[CHECK]` block has the network flag (`[CHECKNET c]`); `id` = the character number c; kind 6
from the script op `ROUTINNET n` (op 29, `id` = n). Host receiver `0x41bf00`: the sender slot must be in use
and on map `[0]`: kind 0 runs `0x4308c0(runner of that map, slot, c)` (the CHECK block runs on the host, as the
player), kind 6 runs `0x4309f0` (`[ROUTIN n]`). Other kinds are ignored. `ROUTIN n` (op 28) always runs the
block locally on whichever machine executes it; scripts call it themselves when `PLAYMODE != 2`.

**0x21 flag / quest** H -> C, line 0, 12 bytes: `{map number or -1, flag id or -1, value}`. Sender `0x41be40(map, who,
value)` to every human 1..3 whose map equals `map`, or all of them when `who < 0`. Two uses (confirmed):

* `script_store_operand` (`0x434920`) case NET (operand type 5) on the host: after storing a NET flag `n`, calls
  `0x41be40(map number, n, value)`: the new value of the net flag reaches every client on that map. The write is
  done by the host's script; clients cannot set net flags.
* op 62 `SETQUESTFLAG q v net` on the host with v == 2 (finished), the flag's reported marker `DAT_0048cebc[q]`
  not yet set and `net != 0`: `0x41be40(-1, -1, q)` to everyone.
Client receiver `0x418fb0`: `who < 0`: if `DAT_0048ceb8[value] == 1` it becomes 2 and a message clip 0x42 plays
(the quest-completed jingle); else if the packet's map equals the local map, `0x430a40(runner, who, value)`: stores
the value into the NET table entry and runs `[RECVNETFLAG f]` (status type 2) of the script. (Both only run in
mode 2.)

**ROUTINNET / CHECKNET summary**: a client's click on a `[CHECKNET]` character and its `ROUTINNET` call are run
by the host; the host's script changes flags and sends 0x21 back; `[RECVNETFLAG]` blocks on the clients react.
Nothing else in the script system is networked: `TEMP` flags, `ELIV` and `SAVE` stay local.

---

## 6. Session lifecycle

### 6.1 Start (host)
`0x41d970` mode 1: slot 0 = local player (role 1), build it from the chosen save, `0x426200` onto the saved map,
start the server (3 lines), banner 300 ticks. `+0xa090 = 1` (running).

### 6.2 Join (client), the 5 states of `Game+0xa0a0`
0: `Initialize(ip, 3)` and `Connect(120000)` -> 1: wait for info 0 -> create the local player, enter the saved map,
export the record, send info 1 -> 2: wait for info 2 (the player list), build every remote player -> 3: wait for
info 6 (portal slots) -> 4: process packets 0x14..0x1f and 0x23 until the mask is `0x1fff`: then `+0xa090 = 1`,
the banner `CLIENT IP Address : ...` for 300 ticks, `DAT_0048d8d4 = 1` (fade in), `0x4304b0` (entry scripts).
Any failure shows error 1 for 150 ticks and returns to the title (`DAT_00482d74/78`).
Host side (`0x419f60`, every tick): finds connections with status 2 that have no slot, assigns one (info 0); for a
reserved slot with a queued info 1: checks the build triple, builds the new player (role 2, `0x426200` with
[1],[2], logs the login in the host's top-left log), sends info 2, info 6, the snapshot (`0x41afc0`), then sends info 4
to every other human.

### 6.3 Joining mid-game
The same sequence at any time: the server is always running, there is no "lobby". The joining player enters at the
map and entry in its own save (info 1 [1],[2]); the host loads that map if it is not loaded.

### 6.4 Leaving
Host: `0x41a450` every tick finds players that are in use but have no connection (socket closed); cleans them and
sends info 5. Client: a dead link makes `0x41c7b0` show error 2 and return to the title. There is no explicit
"goodbye" message; the character is not saved by the network code.

### 6.5 Save and character exchange
There is no file transfer. A joining player sends its character as the 0x8b8 record (name, 82 stats, equipment,
spell levels, position). Everyone keeps the others' records in memory only. Each player's own file is written by
the normal save code (`0x44b580` on every map change of the local player, `r4-divergences.md` section 2) and is
never sent. The host does not persist a client's character; level-ups and stats of a client reach the host only
as info 0x11 and are used for display and combat tables there.

---

## 7. What the player's tick sends and when (`0x451eb0` and the state functions)

| every tick / event | message |
|---|---|
| `player_tick` (`0x443490`) every 90 ticks | 7 (soft position) |
| `player_tick` when walking target, kind, facing or flag changed, or every 30 ticks | 8 |
| any blow, bolt, cast or click state | 0x10 (automatic or explicit) |
| equipment, pack, belt changes | 0xd |
| level-up, stat change, spell use | 0x11 |
| text box finished | 9 |
| drop an item | 0xb; pick up | 0xc |
| arrive on a map | 0xe, then 7 hard position |
| fall to 0 HP | 0x13 kind 0 |
| enemy hit by me or my companion (client) | 0x12 |
| companion step (client) | 0xa |
| Transport cast | 0x10 with state 0x16 |
| mine, companion order, Increased-Power | 0x10 explicit 0x2c / 0x2d / 0x2e / 0x30 |
| `CHECKNET` click, `ROUTINNET` (client) | 0x22 |

Host-only: 0x12 relays and its own 0x12, 0x13 for enemy and companion deaths, 0x24 revive, 0x21 flags, 0x14..
snapshot, 0xf barrier, 4, 5, the relays of 7, 8, 9, 0xa, 0xd, 0xe, 0x10, 0x11, 0xb/0xc echoes.

---

## 8. Map change in detail (`0x41c9a0`, `0x426200`)

`player+0x43c = 1` is set by warps, portals, scripts (`CHANGESCENARIO`) and respawn; `+0x440` destination,
`+0x444` entry id, `+0x448/+0x44c` exact spot, `+0x450` own-portal flag, `+0x454` entry base, `+0x1598` reset.
Next tick `0x41c9a0` (client): moves the local player now (`0x426200`: tears down the old map when no other
player of the machine is on it, loads the new one, places the player at the spawn, clears the walker), then
if the destination equals the map it was on, it sends only info 7 hard (`replace = 0`, reset byte = the reset
flag) and sets `+0x43c = 0`; otherwise it sends info 0xe and sets `+0x43c = 2` (waiting for the host's snapshot
and barrier, section 5.5). The host does the same but for a real change it sends info 0xe to every human and sets
`+0x43c = 0` at once (its own map is complete locally). In both cases the player's state becomes 1 (idle), the
request 0, and `+0x1598 = 0`.

---

## 9. Portals and other players' names

* Transport (state 0x16): the caster's `0x10` explicit/automatic packet carries code 0x16 with the portal
  spot in `[9],[10]`; `0x41cbe0` opens the sender's portal slot on every machine, even on other maps
  (`0x420020(slot, owner, map, pos)`: needs the map's parent town; on the owner's machine it also needs a free
  box). Entering a portal is a normal map change (info 0xe with entry group 100 or the exact spot and the
  own-portal flag, `[7]`/`[8]`); on arrival by its own portal the owner's portal closes locally and the host
  clears the slot (`0x4201a0`) when `[3] == -1 && [7] == 1`. Joining players get the open portals by info 6.
* The owner's name is drawn above each portal end (`0x4201b0`, when the camera is within 32 px). The other
  players' names are otherwise shown only in the ESC window (`0x4103c0`, rows of `PLAYER  :` or the 3 other
  slot labels, `[name padded] Lv.%3d` and the map name, y = 0x156 + 13 i), in the login/logout log lines, and in
  chat lines. Names come from `player+0x10` (24 bytes) via the info 4 / 2 / 1 records.

---

## 10. Authority summary (who owns what)

| thing | owner | how others learn |
|---|---|---|
| a player's position, state, equipment, stats | that player's machine | 7, 8, 0x10, 0xd, 0x11 (host relays) |
| player HP, hits taken | that player's machine | 0x13 kind 0 only on death |
| enemy motion and AI | every machine for its own map (no stream) | resync only through hit packets (0x12 position, leash), snapshot (0x1c) and revive (0x24) |
| enemy HP and death | host | 0x12 (HP down, floor 1 on clients), 0x13 (dead) |
| hit roll (hit/miss/damage) | the attacker's machine | the damage in 0x12 |
| kill experience, kill counters | each machine for itself | from the 0x13 damage array |
| loot, dropped items | host assigns ids; rolls for enemies | 0xb echo to every human |
| pick-up | host arbitrates by deleting the object | 0xc to everyone; a missing object means refusal |
| companions | owner's machine (client sends 0xa); host's own: not streamed | 0xa relay, 0x10 code 0x2e orders, 0x13 deaths |
| mines | placed by the owner's 0x10 code 0x2c; detonated by 0x2d | snapshot 0x1e on join |
| script net flags | the host's script | 0x21 |
| quests | the host decides "finished" | 0x21 with who == -1 |
| portal slots | the caster's cast, spread by the 0x10 code 0x16 | info 6 on join |

---

## 11. Message table

Directions: H>C host to client, C>H, both = either way (host relays to the others where noted). `n` = number
of records. Lines in brackets are the TCP lines.

| id | name | dir | line | payload bytes | sender | receiver | what |
|---|---|---|---|---|---|---|---|
| 0 | slot_assign | H>C | 0 | 4 | `0x419f60` | `0x41d970` s1 | the client's slot |
| 1 | join_request | C>H | 0 | 0x8c4 | `0x41d970` s1 | `0x419f60` | build ids (2,1,0) + player record |
| 2 | player_list | H>C | 0 | 0x8b8 n | `0x419f60` | `0x41d970` s2 | all players in use |
| 4 | player_joined | H>C | 0 | 0x8b8 | `0x419f60` | `0x418640` | new player record |
| 5 | player_left | H>C | 0 | 4 | `0x41a450` | `0x418750` | slot gone |
| 6 | portal_slots | H>C | 0 | 0x50 | `0x419f60` | `0x41d970` s3 | 4 x 5 dwords |
| 7 | player_pos | both | 1 | 0x20 | `0x452060` / `0x452160` | `0x418830` / `0x41a720` | position, spell flags |
| 8 | player_walk | both | 1 | 0x1c | `0x452e00` / `0x452f30` | `0x418900` / `0x41a810` | walk target |
| 9 | chat | both | 1 | strlen + 0x18 | `0x4522b0` | `0x4189b0` / `0x41a8f0` | text, channel, colour |
| 0xa | companion_pos | C>H>C | 2 | 0x20 | `0x462980` | `0x41c6b0`, `0x418940` | companion position |
| 0xb | item_drop | both | 0 | 0x20 + export | `0x452420` | `0x41aa80` / `0x418a80` | ground item (host echo with id) |
| 0xc | item_pickup | both | 0 | 0xc | `0x4526a0`, `0x41ab20` | `0x41ab20` / `0x418b00` | request, grant, refusal |
| 0xd | player_equipment | both | 1 | 0x710 | `0x452910` | `0x41ac90` / `0x418d40` | worn items |
| 0xe | map_change | both | 0 | 0x24 | `0x41c9a0` | `0x41ad70` / `0x418e20` | player moved map |
| 0xf | sync_barrier | H>C | 0, 1, 2 | 4 | `0x41ad70` | `0x418ea0` | one per line |
| 0x10 | player_action | both | 1 | 0x38 | `0x452bc0` | `0x41aed0` / `0x418f70` | state, cast, mine, order, portal |
| 0x11 | player_record | both | 1 | 0x8b8 | `0x452a90` | `0x41c590` / `0x418d80` | stats after change |
| 0x12 | enemy_hurt | both | 0 | 0x20 | `0x419b70` / `0x41c250` | `0x41bfa0` / `0x419ad0` | damage to an enemy |
| 0x13 | death | both | 0 | 0x30 | `0x419d60` / `0x41c4e0` | `0x41c300` / `0x419bb0` | enemy, companion, player |
| 0x14 | snap_players | H>C | 0 | 0x8b8 n | `0x41afc0` | `0x4190b0` | bit 1 |
| 0x15 | snap_objects0 | H>C | 0 | 4 + 12 n | `0x41afc0` | `0x4190b0` | bit 2 |
| 0x16 | snap_objects1 | H>C | 0 | 4 + 12 n | `0x41afc0` | `0x4190b0` | bit 4 |
| 0x17 | snap_items0 | H>C | 0 | 0xe0 n | `0x41afc0` | `0x4190b0` | bit 8 |
| 0x18 | snap_items1 | H>C | 0 | 0xdc n | `0x41afc0` | `0x4190b0` | bit 0x10 |
| 0x19 | snap_items2 | H>C | 0 | 0xd4 n | `0x41afc0` | `0x4190b0` | bit 0x20 |
| 0x1a | snap_items3 | H>C | 0 | 0x10 n | `0x41afc0` | `0x4190b0` | bit 0x40 |
| 0x1b | snap_items4 | H>C | 0 | 0x14 n | `0x41afc0` | `0x4190b0` | bit 0x80 |
| 0x1c | snap_enemies | H>C | 0 | 4 + 0x14 n | `0x41afc0` | `0x4190b0` | bit 0x100 |
| 0x1d | snap_companions | H>C | 0 | 4 + 12 n | `0x41afc0` | `0x4190b0` | bit 0x200 |
| 0x1e | snap_mines | H>C | 0 | 4 + 0x10 n | `0x41afc0` | `0x4190b0` | bit 0x400 |
| 0x1f | snap_net_flags | H>C | 0 | 4 + 12 n | `0x41afc0` | `0x4190b0` | bit 0x800 |
| 0x21 | net_flag | H>C | 0 | 0xc | `0x41be40` | `0x418fb0` | NET flag / quest done |
| 0x22 | script_request | C>H | 0 | 0x10 | `0x419050` | `0x41bf00` | CHECKNET / ROUTINNET |
| 0x23 | snap_eliv | H>C | 0 | 4 + 12 n | `0x41afc0` | `0x4190b0` | bit 0x1000 |
| 0x24 | enemy_revive | H>C | 0 | 0x18 | `0x45ce90` | `0x418880` | enemy revived |

(3 and 0x20 are unused. The earlier table in `formats.md` listed 0x0e as 36, 0x12 as 32, 0x13 as 48, 0x10
as 56: these are the sizes above, 0x24, 0x20, 0x30, 0x38.)

---

## 12. Not verified, to check against the running game

* Mode 1 is the single-player button (section 1); the title's `+0x20` labels in `r3b-*` call it "1 = single".
* `Game+0xa0b0` and `+0xa0b4` are never cleared after the join (section 5.5); what happens on a second map
  change is predicted from the code only.
* Who writes `ground object +200` and what it does; what vtable `+0x20` of the companion does on the host
  (`0x4627f0`).
* The size of the three-socket accept path was read, not the user-info path (unused: the game passes null).
* Item export contents (bonus triples) are in `r1-player-items.md`; the receiver trusts the sender's bytes
  (no size check anywhere on the wire, an oversized or short packet reads past the buffer).

---

## 13. RK_FUNCTION.dll: the 25 rows that were `read`

None of these is used by the network code. The exe uses `RK_CheckFileExist`, `RK_CheckFilesExist` and
`RK_LzDecodeMemoryToMemory` only; the other DLLs use `RK_CheckFilesExist` and the Lz memory pair; the Huffman
codec, the file/memory Lz variants, `RK_SelectFilename`, `RK_SelectDirectory`, `RK_GetFileLastWrite`,
`RK_SetFileLastWrite`, `RK_CheckDriveEffective`, `RK_SetAbsoluteDirNameLayer`, `RK_FilenameCompareWildCard` have
no caller in the exe or in any other engine DLL (searched the decompiles). All paths are Shift-JIS aware
(`RK_CheckSJIS`) and backslash based. Conventions: cdecl, results `1` ok, `0` "nothing to do" or "not this
format", `-1` error, unless stated. Header copies (`hdr`) are optional (null allowed) for the encoders and
for the Huffman decoders, **required** (written to) for the Lz decoders.

### 13.1 Files and dialogs

* **`RK_CheckFileExist(path, find_data_out)`** `0x100010d0`: copies the path to a 256-byte stack buffer (no
  length check), `RK_CutLastRoot` (drops a trailing `\`), `FindFirstFileA`. 0 if nothing matches (wildcards work,
  the first match decides), 1 for a file, 2 for a directory; when `find_data_out` is not null it receives the 0x140-byte
  `WIN32_FIND_DATAA`.
* **`RK_CheckDriveEffective(letter)`** `0x100011a0`: `GetLogicalDrives()` bit `(letter + 0x9f) & 31` (so `'a'` and `'A'`
  are bit 0); true when set.
* **`RK_GetFileLastWrite(path, SYSTEMTIME*)`** `0x100011c0`: `FindFirstFileA` (wildcards allowed), the last-write
  time converted to **local** time; 1 / 0.
* **`RK_SetFileLastWrite(path, SYSTEMTIME* local)`** `0x10001220`: local to file time, then opens the existing file
  (`CreateFileA` read+write, no sharing, `OPEN_EXISTING`) and `SetFileTime` the write time; 1 / 0; the result of the
  time conversions is not checked.
* **`RK_SelectFilename(hwnd, title_out, path_out, initial_dir, mode, filter, ...)`** `0x100012b0`: a varargs list
  of filter strings after `mode` (terminated by null; each string is `description\npattern\n...`, every `\n` becomes
  NUL, the whole list ends with a double NUL); an empty list uses the built-in `All Files(*.*)\n*.*`. Fills an `OPENFILENAME`
  (size 0x4c, buffers 260 bytes, flags `0x180c` = file/path must exist, no change of the current directory, hide
  read-only) and calls `GetOpenFileName` (mode 0) or `GetSaveFileName` (mode 1); mode 2 returns true without a dialog.
  Returns whether the dialog accepted. Unused.
* **`RK_SelectDirectory(hwnd, title, path_out, preselect, mode)`** `0x10001490`: `SHBrowseForFolderA`; flags 0x4002
  (also files, no domains below) when `mode == 1` else 3 (folders only, no domains); a non-null `preselect` string is
  selected when the dialog opens (callback `0x10001460`: `BFFM_INITIALIZED` -> `BFFM_SETSELECTION` with the string).
  Returns whether a path came out (`SHGetPathFromIDList`). Unused.
* **`RK_CheckFilesExist(pattern, list_out)`** `0x10001550`: `FindFirst/NextFile` once to count, `GlobalAlloc(0x40, n *
  0x140)`, a second pass fills an array of `WIN32_FIND_DATAA`, `*list_out` = the array, returns n (0 = no match; the
  second pass trusts the count). Directories and `.` / `..` are included when the pattern matches them (callers filter by
  attribute). The path is copied to a 256-byte buffer without a length check.
* **`RK_ReleaseFilesExist(list_ptr)`** `0x10001640`: `GlobalFree(*list_ptr)` and null it.

### 13.2 Huffman codec (`RCLIB-H`), `0x10001660..0x100031d0` (never used by the game)

A static, byte-wise Huffman coder. Shared helpers: `rk_huffman_count_*` (256 nodes of 16 bytes `{u8 symbol, u32 count,
node* left, node* right}`, counts per byte), `rk_huffman_build_tree` (`0x100017b0`: a pointer array sorted by count
descending with a stable bubble sort; the two smallest at the end are merged, left = the second smallest, right =
the smallest, the parent inserted before the first element whose count is **smaller** than the sum; an input with a
single distinct byte gets a dummy second leaf with count 1 and sets a flag), `rk_huffman_assign_codes` (`0x10001910`:
walks the tree appending `'0'` for left and `'1'` for right into a text buffer, then packs the text MSB first into a
table of 256 entries of 0x22 bytes `{i16 bit length, 32 bytes of bits}`), `rk_huffman_header_fields` (`0x10001b50`).

**File format** (all the encoders write it, all the decoders read it):

| off | size | field |
|---|---|---|
| 0 | 7 | `RCLIB-H` |
| 7 | 1 | 0x1a (the decoders overwrite it with NUL and compare only the first 7 bytes) |
| 8 | 4 | original size in bytes (sum of the counts) |
| 0xc | 4 | payload size in bytes = ceil(total code bits / 8) |
| 0x10 | 2 | `total bits & 7`: the number of valid bits in the last payload byte (0 = all 8) |
| 0x12 | 2 | number of distinct symbols `n` (1..256) |
| 0x14 | 5 n | for each distinct symbol in ascending order: `u8 symbol, u32 count` |
| 0x14 + 5 n | payload | the codes concatenated, each code MSB first, bits packed MSB first into bytes, the last byte zero padded |

The decoder rebuilds the identical tree from the (symbol, count) list with the same builder, so the tree shape is
fixed by the counts and the tie rules above. A file with one distinct byte is stored with n = 2 (the dummy), the
size and the bit count are lowered by one, and the real byte is code `0`.

* **`RK_HuffmanEncodeFileToFile(in_path, out_path, hdr_out)`** `0x10001c50`: counts bytes (read in 0x400-byte
  chunks; `-1` if the input cannot be opened or is empty), builds codes, computes the header and **refuses to
  write** (returns 0, output untouched) unless `payload + 5 * (n + 4) < original size` (the header and table are
  counted as 5 bytes per symbol plus 20). Otherwise opens the output (`-1` if it cannot), writes the header
  (0x14 bytes), the table, then re-reads the input and writes the codes through `RK_WriteBitFile`, flushes, closes
  and optionally copies the 0x14-byte header to `hdr_out`. Returns 1.
* **`RK_HuffmanEncodeMemoryToFile(src, len, out_path, hdr_out)`** `0x10001ee0`: the same from a memory block.
* **`RK_HuffmanEncodeMemoryToMemory(src, len, out_ptr, hdr_out)`** `0x100020d0`: allocates `GlobalAlloc(0, payload +
  5 (n + 4))`, zero filled (exactly header + table + payload), `*out_ptr` = block, writes header, table and the packed
  bits directly (the buffer's zero fill supplies the last byte's padding). The caller learns the size from
  the header (`0x14 + 5 n + payload`).
* **`RK_HuffmanEncodeFileToMemory(in_path, out_ptr, hdr_out)`** `0x10002320`: reads the file twice (count, then encode).
* **`RK_HuffmanDecodeFileToFile(in_path, out_path, hdr_out)`** `0x100026b0`: reads the 0x14-byte header (`-1` if it
  cannot be read; 0 if the first 7 bytes are not `RCLIB-H`), the `n` pairs (the table is indexed by the symbol byte so
  a corrupt `n` above 256 only re-reads entries), rebuilds the tree (`-1` if the counts are all zero), then reads the
  payload in 0x400-byte blocks, `ceil(payload size / 1024)` blocks, the last one `payload size & 0x3ff` bytes (a
  short read is an error, -1), and walks the tree one bit per step, MSB first: 0 left, 1 right; a null child is
  an error (-1), a leaf writes its symbol and restarts at the root. In the last byte only the number of bits given
  by header +0x10 are used (8 when it is 0). It does **not** check that the output reaches the original size.
* **`RK_HuffmanDecodeFileToMemory(in_path, out_ptr, hdr_out)`** `0x10002a70`: the same into `GlobalAlloc(0, original size)`
  (unzeroed). The loop emits one byte per leaf with no bound check against the allocated size: a header that
  under-states the original size lets the stream overflow the heap block.
* **`RK_HuffmanDecodeMemoryToMemory(src, len, out_ptr, hdr_out)`** `0x10002d70`: returns -1 when `len < 0x14`,
  0 on a wrong magic, -1 when the tree cannot be built; reads the table and the payload with no check against `len`
  (a header claiming more than is present reads beyond the buffer) and writes with no bound on the allocated
  original size (same overflow as above).
* **`RK_HuffmanDecodeMemoryToFile(src, len, out_path, hdr_out)`** `0x10002f60`: the same, writing to a file in
  0x400-byte chunks.
* **`RK_WriteBitFile(fp, bytes, nbits, mode)`** `0x100031d0`: a bit writer with **global state** (not thread safe, one
  stream at a time): a 0x400-byte buffer, a byte index and a bit position (7 = the top bit). `mode 0` resets it (index
  0, bit 7, first byte 0); `mode 1` appends `nbits` bits taken from `bytes`, each source byte MSB first, setting the
  bits MSB first in the buffer and `fwrite`-ing the whole 0x400 bytes when the buffer is full (returns 0 if that
  write fails); `mode 2` flushes: if anything is pending (`index != 0` or `bit != 7`) it writes `index + 1` bytes.
  Returns 1.

Round trip: encoder and decoder agree (the decoder's block count uses the **payload** size at header +0xc, read here
as such: `in_stack` offsets +0xc and +0x10 of the decoders are payload size and last-byte bit count, not the
original size). The bit writer's modes are used in the order 0, 1 ..., 2 by every encoder.

### 13.3 LZ codec (`RCLIB-L`, an LZSS with a 4 KiB ring), the six file/memory variants

Format (`RK_LzDecodeMemoryToMemory` was already documented in `dll-rpgscrn-function.md`): 16-byte header
`"RCLIB-L"`, 0x1a, `u32 original size`, `u32 packed size` (the packed payload excluding the header), then groups of
one flag byte and up to 8 tokens, flag bits MSB first, bit 0 = literal byte, bit 1 = match `{b0, b1}`:
ring position `b0 | (b1 & 0xf0) << 4`, length `(b1 & 0x0f) + 3` (3..18). The ring is 4096 bytes, written from
`0xFEE`, every output byte also goes into the ring; the decoder starts with a zeroed ring. The encoder uses the same
ring with the tree match finder (`rk_lz_insert_node` / `delete_node`): longest match at most 18, a match shorter than
3 is a literal; the first 18 input bytes are the look-ahead; the flag byte is written after its tokens are
collected (up to 17 bytes buffered).

* **`RK_LzEncodeFileToFile(in, out, hdr_out)`** `0x10003500`: -1 if the input cannot be opened or the output cannot be
  created or written; 0 when the input is empty (nothing is written and the output file is not created); else writes
  the 16-byte header first, the groups, then seeks back and rewrites the header with the final sizes (original =
  bytes read, packed = bytes written after the header); copies the 16 bytes to `hdr_out` (4 dwords). Returns 1. It
  never refuses to expand: the result can be larger than the input.
* **`RK_LzEncodeFileToMemory(in, out_buf, out_cap, hdr_out)`** `0x10003960`: 0 when `out_cap < 0x10` or the input is
  empty; the output must fit in `out_cap` including the header or the function returns 0 (no partial result is
  reported); the header is written at `out_buf[0..16)` and copied to `hdr_out` (both are written).
* **`RK_LzEncodeMemoryToFile(src, len, out_path, hdr_out)`** `0x10004160`: as the file version from a memory block;
  0 on an empty input.
* **`RK_LzDecodeFileToFile(in, out, hdr_out)`** `0x100045a0`: reads the 16-byte header **into `hdr_out`** (required), -1
  when a file cannot be opened or the header read fails, 0 when the first 7 bytes are not `RCLIB-L`; then decodes until
  the input ends (the header sizes are not used), 1.
* **`RK_LzDecodeFileToMemory(in, out_ptr, hdr_out)`** `0x100047b0`: the same, into `GlobalAlloc(0, original size)`; no
  bound check against that size: a stream with more tokens than the header declares overflows the block.
* **`RK_LzDecodeMemoryToFile(src, len, out_path, hdr_out)`** `0x10004b00`: -1 when `len <= 0x10` or the output cannot
  be created; 0 on a wrong magic; the header is copied to `hdr_out` (required), decoded until `len`.
  (`RK_LzDecodeMemoryToMemory` returns -1 when `len < 0x11`, the same condition.)

### 13.4 Path helpers

* **`RK_SetAbsoluteDirNameLayer(path)`** `0x10005060`: normalises a **directory path in place** that must end
  with a backslash: splits it at backslashes (each component is stored in a 0x104-byte block, so a component of
  260 or more characters overflows), drops `.` components, and for each `..` removes it with the component before
  it; then rebuilds the string as every remaining component followed by `\`. Returns 1 when done, 0 when a `..`
  has nothing before it (the path is left unchanged). The characters after the **last** backslash are written
  through a pointer one slot past the allocated pointer array (undefined behaviour), so a path that does not end
  in `\` is not safe. Unused.
* **`RK_FilenameCompareWildCard(pattern, name)`** `0x100053c0`: DOS-style 8.3 match, true/false. Each string is cut at its
  **last** dot; a pattern with a dot never matches a name without one and vice versa (so `*.*` does not match
  `readme`). Walking both: a Shift-JIS pair must match byte for byte; the pattern's dot must be at the name's dot;
  `?` matches any one character; an ASCII letter is compared case-insensitively (A-Z only); `*` before the dot
  makes the base names match whatever they are (the rest of the base in the pattern is skipped) and continues after
  both dots, `*` after the dot (or with no dot) matches the rest. The strings must end together. Unused.

## Interop confirmations (milestone 3)

Seen on the wire in both directions: enemy ids are 14000000 + the Scenario.Mct id; drop ids count from 40000000 per
scenario and the 0xb length is 0x20 + the export (4 bytes of slack after it); the host sends NPC 0xa
(12000000 + n) every 150 ticks and the client one 0xa for its companion (16000000 + slot, toggle 1) at join; the
snapshot enemy/NPC/ELIV lists are ordered by object id ascending; the NET flag table (0x1f) can hold 529 entries.
The error page (0x420e60) draws Title.njp pattern 5 at alpha 1000 (ebp = 0x3e8 throughout), keyed (flag 4) over the cleared screen, and the text in Font00 at
(0x40, 0x60 + 13 i) in E0E0E0 over a black +1,+1 shadow.
