# Network play (phase 5): design and status after milestone 3

Goal: wire compatibility with the original (an OpenSF client can join an original host and the other way
round) while every OpenSF option off = the original's single player. Protocol facts live in
`docs/re/dll-network.md`, `docs/re/dll-network-protocol.md`, `docs/re/exe-netmsg.md`; this file is the
implementation design and what is done.

## 1. What was settled in milestone 1 (all from the binary, plus the interop runs of section 9)

* Transport: TCP 12648, **six** sockets per client (3 lines x 2; even index host to client, odd index client
  to host), handshake per socket `u32 index`, `i32 connection id` (-1 on socket 0), socket 0 answered with the
  id; every value is an acknowledged transfer (`0xFFFFFFFF`). Frame = `u32 length` + records `{u32 id, u32 size,
  u32 info, payload}`. Host: 3 connections, backlog 1, no timeouts. No login in the game itself.
* Play modes: single player = 0, CREATE GAME = 1, JOIN GAME = 2 (corrects the older docs, see exe-netmsg.md 1).
* Host accept order (0x419f60): reserve slot 1..3 + info 0; join info 1 (0x8c4 bytes: build triple (2,1,0) +
  0x8b8 player record; mismatch releases the connection); info 2 (player list without the joiner), info 6
  (portals), mark in use, log `Player [%s] login to this world.`, snapshot (13 parts always sent, size 0 when
  empty, order 0x14,0x17,0x18,0x19,0x1a,0x1b,0x15,0x16,0x1c,0x1d,0x1e,0x1f,0x23), then info 4 to the others.
* Client join states (0x41d970): connect, wait info 0 then send info 1, wait 2, wait 6, take line-0 snapshot
  parts until mask 0x1fff, run.
* Chat wire size is strlen + 0x18 (text at 0x14), receiver drops other sizes.
* Relay rules of the host: info 7 line 1 replace by kind, 8 replace, 0xd by slot, 0x10 replace for codes < 0x2c
  except 0x16, 0x11 no replace.

## 2. Module layout

Platform independent, `src/core/` (no sockets, no SDL, no clocks):

* `netpkt.[ch]` pure codecs for every packet (player record 0x8b8, equipment 0x710, join, portals, pos, walk,
  chat, companion, items, map change, action, hurt, death, net flag, script request, revive, player list,
  snapshot lists). Bounds-checked LE reader/writer; decode returns an error instead of reading past the buffer.
* `netlink.[ch]` sans-IO transport state machine: per-socket handshake/ack/frame state (`sf_nsock`), the send
  queue with the original's `SetSendPacket` replace/front rules, the host (`sf_nhost`: 3 connections, ids from
  0, never reused) and client (`sf_nclient`). The platform feeds received bytes in and takes bytes to send out.
* `netsess.[ch]` session over the link: player table (4 slots), host accept/join/drop logic, snapshot send,
  dispatch and relay of 7/8/9/0xd/0x10/0x11/4/5/0xe, client join states, local pos/walk senders, event queue
  (JOINED, LEFT, READY, FAILED, CHAT, REFUSED). Messages the milestone does not apply are counted
  (`dropped_infos`) but kept protocol-correct (relayed, not misparsed).

Platform, `src/platform/sdl3/`:

* `net_io.[ch]` POSIX sockets (Winsock shim under `_WIN32`, untested), one poll thread.
* `play_net.[ch]` glue to the game: builds the local player record from the save/game state, per-tick drain,
  remote-player walker and drawing. `play_netpage.[ch]` ONLINE MODE pages 0xb/0xc (title and save select).
  `play_title.c`/`play_select.c`/`play_mode.c` open them (`MODE_ONLINE`).

## 3. Threading

One I/O thread (`net_io.c`, poll loop, non-blocking connect with the original's 120 s deadline) and one mutex.
The I/O thread only moves bytes between sockets and `sf_nsock` buffers and runs the link state machine; the
game thread is the only one that runs the session (`netio_tick`) and touches game state. So the 33 ms tick
never blocks on a socket and the core stays single-threaded in its logic. Shutdown: stop the thread, let the
core release its socket pointers, then free the platform sockets (the order matters; ASan caught it).

## 4. How messages enter the fixed 33 ms tick

Once per world tick (after the scripts, before drawing) `pnet_tick` calls `netio_tick`: it takes the lock,
drains the received packets into the session (dispatch, relay, snapshot), turns local state into packets
(`sf_nsess_local_tick`: info 7 every 90 ticks or on change, info 8 on change or every 30 ticks) and queues
the session events. The game applies them (`pnet_apply`) before drawing: remote players walk toward the target
at the original's speeds (walk 420, run 720 units per second, snap if more than 3000 away). Nothing the
network says changes the world outside that point, so a tick is deterministic given its inputs.

## 5. PLAYMODE and sfplay

`g_net_req.mode`: 0 off (no network code runs, single player is byte-for-byte what it was), 1 host, 2 client.
Set by `--net-host`, `--net-join IP`, `--net-bind IP`, `--net-port N` or by the ONLINE pages (title and save
select; CREATE GAME, JOIN GAME with the IP box). The session starts after the world is loaded; if it fails to
start the title shows the error page (section 7).


## 6. OpenSF-side hardening (not visible on the wire)

Frame bound 1 MiB, record size validation, the host refuses a stale connection id or a non-zero index with id
-1, a client may only speak for its own slot (the original trusts any slot), SO_REUSEADDR on listen,
TCP_NODELAY on the client, full sends. Default bind is 127.0.0.1 only; the original binds 0.0.0.0.

## 7. Milestone 2 (implemented; items confirmed from the binary, see docs/re/exe-netmsg.md)

- **PLAYMODE / MY_PLAYER_NO** answer `g->net_mode` / `g->net_slot`. Starting a session can fail: the title then
  shows the error page (3 = server could not start, 1 = join failed, 2 = link lost; 150 ticks, three text
  lines + the support line, drawn by the title tick) and the game returns to the title.
- **Banner** `HOST IP Address : xxx.xxx.xxx.xxx` / `CLIENT IP Address : ...` for 300 ticks at x = 635 - 6 len, y 4,
  colour (0xe0,0xe0,0), black shadow +1,+1. **Message logs**: say (4 lines, fade 50) over the speaker, top-left
  log (29 lines, fade 100), line life 400 ticks, `Log\YYYYMMDD.log` appended. **Chat box** (RETURN; SHIFT+RETURN
  = log channel), **ESC player list** (`PLAYER  :`, `HOST    :`, `CLIENT n:` rows).
- **Remote players** get equipment layers from the 0x710 record (info 0x10 action/animation states, 0x16+n cast).
- **Map change** (0xe, snapshot of 13 parts, three barrier packets, `barrier_bits`/`snap_mask` never cleared,
  as the original), spawn id `entry*4 + slot`, a same-map change sends only the hard info 7. A client waits
  (`sf_nsess_waiting`) and skips ENTRYSCENARIO until SYNCED.
- **Authority**: enemies are simulated on every machine; the host decides HP and death (0x12 hurt with the
  4-entry damage array indexed `[1] & 3`, 0x13 death, 0x24 revive); a client keeps HP >= 1 until 0x13. The
  host assigns ground object ids (0xb) and arbitrates pickups (0xc) by deleting the object. Net flags: the host
  sends 0x21 before storing, a client applies and runs `[RECVNETFLAG]`; a client's `[CHECKNET]` click and
  `ROUTINNET` become a 0x22 request run by the host (`ROUTINNET` in mode 2 runs nothing locally).
- **Hardening**: a client may only speak for its own slot (equipment, record, action, pick-up, hurt attacker,
  death kind 0, script request); the host refuses client-sent NETFLAG/REVIVE.

### Limits of milestone 2

The host simulates only its own map (snapshot parts of other maps are empty, remote players on other maps are
neither tracked nor drawn); companion 0xa is relayed but not applied; remote portals and mines (0x16, 0x2c-0x30)
are parsed but not drawn; the cast spell index is guessed from the selected spell and Transport is not sent;
remote idle/walk stance charts are approximated; the quest jingle on 0x21 with who < 0 is missing; the error page
background and the text fade (darken instead of alpha) are approximations; the enemy wire id
(14000000 + enemy id) is an assumption; Windows sockets untested; the milestone 2 behaviours were verified
OpenSF-to-OpenSF (net_test, net_io_test, two offscreen sfplay processes on localhost, ASan/UBSan clean) but not
yet re-run against the original through the interop scripts of section 9.

## 8. Tests

`tests/net_test.c` (241 checks: byte-exact layouts, queue semantics, handshake transcript, seats and ids, bad
frames, full host + 2 clients, build mismatch refusal), `tests/net_io_test.c` (two sessions over real
127.0.0.1 sockets, port argument), both in ctest. End to end: two sfplay instances (offscreen) on localhost,
the client's walk shows on the host (netlog, screenshot). All of it also clean under ASan/UBSan.

## 9. Interop with the original (Wine, private Xvfb, private network namespace)

The original's server binds 0.0.0.0, so both runs happen inside `unshare -Urn` (only `lo`), with a small TCP
proxy that logs every byte. Scripts used are in the session scratch only (not committed).

* Original host (ONLINE MODE > CREATE GAME driven with xdotool) + OpenSF client: the six-socket handshake, info
  0/2/6, the 13-part snapshot and the join all completed. The client logged `login to this world` for the
  host's player, the host's HUD showed `Player [Player] login to this world.` and later the logout; position
  (7) and walk (8) packets of both sides flowed (the original's host relayed its own walking at ~1 packet a
  second). Our client left cleanly, the original kept running.
* OpenSF host + original client (ONLINE MODE > JOIN GAME > 127.0.0.1): the original connected through all six
  sockets, sent info 1 (0x8c4 bytes, accepted), received list/portals/snapshot, entered the game, and for 26 s
  exchanged 7/8/0xa packets with the host. The OpenSF host saw the original's player (spawned at the entry
  position) and logged `Player [Matt] login to this world.`. The session ended when the OpenSF host process
  was stopped by its test timeout, and the original then showed its own "Network Communication Error" page,
  as expected.

Not covered: item/combat traffic, map changes during a session, three players, the original's behaviour on a
malformed packet.

## 9b. Milestone 3 interop results (both directions, same method as section 9)

Environment: a sandbox copy of the game with its own Wine prefix, a private Xvfb, `unshare -Urn`, a logging TCP
proxy, xdotool for the original's menus and `--replay` scripts for OpenSF (new replay op `text STR` types chat).
Verified byte for byte on the wire against the original:

* Chat, both channels (say / log), both directions.
* Hurt (0x12) and death (0x13): layouts match; the enemy wire id is confirmed as 14000000 + the enemy's Scenario.Mct
  id (a hit on 14000101 is accepted by the original host and by the OpenSF host). An OpenSF host arbitrates the
  original client's hits, kills, sends 0x13 and the loot.
* Drops and pickups (0xb / 0xc): the original's 0xb is 0x20 + the item export (the export is written at 0x1c with
  4 bytes of slack at the end), ids count per scenario from 40000000 (a drop sent with id -1 is echoed with its
  number). OpenSF's encoder was 4 bytes short and its decoder too strict; both fixed, both directions work.
* Equipment (0xd): unequip gives 0xd with item -1 plus a 0xb drop; the remote picture updates. OpenSF re-sent 0xd
  whenever durability changed; it now re-sends on item id changes only.
* Map change (0xe + snapshot 0x14..0x23 + barrier 0xf): OpenSF client through a door into the original host's
  map works. An original client joining on another map than the OpenSF host receives a snapshot byte-identical
  to the original's for the same map (0x15, 0x16, 0x1f, others empty); for the host's own map everything but the
  live enemy positions is identical. The original orders enemy lists by object id (boss last): the snapshot parts
  0x15/0x16/0x1c/0x23 are now sorted so. The NET flag table has 529 entries on the original, so
  `SF_NP_SNAP_MAX` is 2048.
* Companions (0xa): the original client sends one for its companion at join (id 16000000 + slot); the original
  host sends its wandering NPCs (12000000 + n) every 150 ticks. OpenSF applies both (NPC position and direction,
  remote companions drawn with their own partner assets) and sends the same.
* Error page: the original draws Title.njp pattern 5 (stone frame over the (41,4,0) fill, opaque, alpha 1000 all
  along) and the text in E0E0E0 over a black +1,+1 shadow; OpenSF now draws the same page (the last differences,
  font and line pitch, went on 2026-12-22, section 9f).
* Quest jingle: a 0x21 with who < 0 (host script SETQUESTFLAG 2 with net != 0, first time) makes the client
  turn its quest state 1 into 2 and play clip 0x42 (global); OpenSF sends and receives it.

Not exercised against the original: NET flag packets with the real scripts of a town with CHECKNET characters
(OpenSF-to-OpenSF and unit tests only), 0x24 revive, real Transport portals and mines (the available save is a
warrior without spells; checked OpenSF-to-OpenSF and by layout), a door taken by the original client into the
OpenSF host's map.

### What milestone 3 added

* Per-player maps on the host: scratch worlds (`world_load_scratch`, up to four cached) for every occupied map
  other than the host's own, used for the snapshot, for hurt arbitration, kills (no loot, no AI) and drops.
* Remote portals (4 pieces, owner name on hover) and mines (0x2c lay, 0x2d remove) are drawn; the portal of a
  remote player is read from the session; a mine goes with its owner leaving the map.
* The cast action code is 0x16 + spell index with the cast position; Transport (spell 0) is sent when the local
  portal becomes active.

### Limits after milestone 3

(The first three limits of that milestone are gone: sections 9d, 9e; the error page's font: 9f.) Windows sockets untested; no WAN
options.

## 9c. The other players' walk (2026-12-22)

Read from `0x443490`, `0x451f00`, `0x452da0`, `0x44e960`, `0x44e9e0`; `play_net.c` `remote_walk`.

* A walk message (info 8) waits while the player is busy (a blow, a cast, a stagger). Its goal equal to the player's spot stops the walk
  (kind 2 also turns him); otherwise the engine's walker goes there over walls and bodies: kind 0 at the walk step, kind 1 at the run step, kind 2
  walking when nearer than 1000 units, else running. A walk already under way only gets the new goal and speed.
* The steps come from the player's own statistics and worn items (`+0x300`, `+0x304`), so the accessories of info 0xd are read too.
* Every tick the player's spot goes in a ring of 180. A soft position (info 7 kind 0) is ignored when it lies in the box
  `x - 750 .. x + 1500`, `y - 750 .. y + 1500` of any of them; otherwise he is put there and the ring starts anew. A hard position
  (kind 1, a record, a map change) always places him.
* Players (character numbers 0 to 3) block each other, the enemies and the people (`0x4145b0`, kind bit 1).

Checked with two OpenSF on localhost: the client's picture of the host ends every walk on the host's own spot.

## 9d. Every map with a player lives, and the enemies see everybody (2026-12-22)

* The original's host ticks every map that has a player (`0x4274f0`: play mode 1, the count at scenario `+0x18`); a map without one stands
  still in memory. `foreign_game` (`play_net.c`): each map only clients stand on is an `sf_game` of its own without a player (world, script
  runner, enemy tables), sharing the host's quest and save variables; `game_foreign_tick` runs its people, enemies, items, shots, effects and
  script after the host's own map. Kills there play out and roll their loot (the gold uses the killer's worn items, `0x45a030`), NET flags,
  revives and script requests carry that map's number. When its last player leaves, or the host walks in, it goes through the same store of
  visited maps as in single player, so nothing starts anew. Its entry scripts do not run on the host (`0x4304b0` is for the local player only).
* Enemies pick among all the living players of the map, then among the companions (`0x4593f0`, `0x459500`, `0x453d50`, `0x453fa0`), on every
  machine. A blow, shot or spell that reaches another human is rolled and shown there (miss text, sparks, clip, event 17) but takes nothing:
  the damage is worked out on that player's own machine (`0x443cb0`).
* A client's info 0xa carries the companion's INACTIVE flag (`+0x15a0`); it was a constant 1.

Not kept: the shots in flight on a map at the very tick the host leaves it to its clients.

Checked with two OpenSF on localhost: host in Remote Town and a client fighting in 00000001 (the enemies' walks agree on both sides, the kill
comes back as info 0x13 and two 0xb), both on one map (each enemy takes the nearer of the two), and the host leaving that map and coming back.

## 9e. The other players act on every machine (2026-12-22)

* The original runs every player's states on every machine (`0x443490`, `0x443a80`); info 0x10 only names the state his own machine began,
  and it starts when he is free (`+0x4a4`, `+0x2dc`). `play_actor.c` does the same: each human on a map of ours is an `sf_game` of his own
  (`sf_game.home` = the map's game, `actor` = 1 + slot) with his sheet, worn items and companion on the shared world, so his blows, bolts,
  spells, lasting spells, staggers and companion run through the rules of `play_game.c`.
* No HP changes there: `game_strike_dmg_ex` rolls the stagger and shows the sparks of his blow, but the HP comes in info 0x12 (`0x459690`); an
  enemy's blow on him is rolled whole (miss, wear, shields, stagger), its damage counts on his machine only (`0x443cb0`, `0x45f9f0`).
* What is made during his turn (`game_turn`, `sf_world.maker`) carries his number (`missile_t.owner`, runs, mine tails), acts for him and
  goes when he leaves the map (`0x42fef0`). Sounds are heard from where this machine's player stands (`audio_ear`).
* Sent, each on the first tick of the state (`0x452bc0`): 7 bare hand, 8 / 9 / 0xa a swing (weapon subtype 0 / 3 / 1), 0xb 0xe 0x11 and 0xc 0xf
  0x12 the Warrior's three blows (subtype 0, 3), 0xd the spin, 0x13 bow, 0x14 bowgun, 0x15 the Hunter's volley, 0x16 + the spell; with the
  facing, the aim angle, the target's id, the cast's point and the spot. A stagger and a fall are not told as states: the stagger is
  rolled on each machine, the fall is info 0x13 kind 0, a companion's knock-out 0x13 kind 1 with id 16000000 + slot.
* The Warrior's first two blows go on into the next by themselves on every machine (`0x4364e0`), and every machine rolls the Hunter's special for
  itself (`0x437fe0`), as in the original. OpenSF only drops the word for a chained blow that has just begun here (it would play twice).
* 0x2c a mine laid, 0x2d blown (another human's mine lies and beeps, and blows only on his word), 0x2e an order to the companion
  (`[4]` = 1 fetch, 3 leap, 5 dash, 6 explosion; 0 and 2 the INACTIVE key), 0x30 Increased-Power.
* A companion of another human plays its own AI here; the place told in info 0xa moves it only when it is 300 or more away (`0x45f670`).

Checked with two OpenSF on localhost (also under the address and undefined-behaviour sanitizers): mage with eight spells, Elemental Strike and
Mud Javelin, bowgun, mines, Explosion, Warrior's chain, companion orders, and a change of maps.

## 9f. The original and OpenSF in one game again (2026-12-22)

Method of section 9, now kept as `tools/difftest/interop.sh` (and `interop_proxy.py`). Both directions, saves from `mksave.c`:

* The state codes with spell, aim angle, point and spot; Transport and its portal; mines (0x2c / 0x2d with their numbers); bowgun bolts;
  companion orders; kills and drops; a client through a door out of the host's map and back; info 0x24 with its count. The bytes agree,
  apart from fields the original leaves unset. Each side's pictures show the other's spells, mines, companion and the same enemies.
* **The host streams places** (info 0xa), which OpenSF did not do: every living enemy on its own tick of every 120 (`+0x298`, the number
  rolled when it is built) with HP and revive count (`0x45cd80`), every person each 150 ticks (`0x45dbc0`), its own companion when it moved or
  its INACTIVE flag changed (`0x462870`).
* **What a client does with them**: an enemy (`0x45cd20`, `0x45907b`) with another revive count is ignored; else it takes the HP and, by
  distance: under 300 nothing, under 1800 it drops what it does and walks there (action 11, `0x45c900`, at the list's own walking speed, 90
  ticks at most before it thinks again), beyond that it is put there. This goes on with nobody near. A person does not wander by itself on a
  client: it walks to the place told (`0x45d27f`).
* SPACE sends the companion's order in hand (0); the INACTIVE flag itself rides on info 0xa. Every player's companion starts INACTIVE.
* These senders and receivers are reached through object vtables only, so the decompiler's function list missed them, with 27 others; the
  whole executable was searched for code outside the list and `catalog.csv` now has them.
* **Revive, falls, knock-outs**, both ways: 0x24 with the count and the same place; a player's fall (0x13 kind 0) and his return in the tower
  town; a companion's knock-out (0x13 kind 1, relayed by the host; seen with OpenSF as the client only).
* **The error page** (`0x420f75`) is the whole tick: nothing else is drawn or counted for its 150 ticks and no key or click is read. Pattern 5
  is keyed (flag 4) over the cleared screen, the text is `Font00` at a pitch of 13. OpenSF's picture is now equal to the original's, pixel by
  pixel (error 2; the texts of 1 and 3 come from the exe's table).
* Three OpenSF players on localhost, in and out of each other's maps, under the address and undefined-behaviour sanitizers: no reports.

Not seen against the original: info 0x30 (Increased-Power) and the town scripts' 0x21 / 0x22 (OpenSF-to-OpenSF and by layout only).

## 9g. Soft and hard mods (OpenSF's own)

Every OpenSF switch has a class (`OSF_EXTRAS` in `play.h`; the older ones in `osf_walk`'s table, `play_ui.c`), shown on the OpenSF
Options page:

* **soft**: changes no message, random draw or thing another machine simulates or sees (drawing, windows, local input, the bag's own
  order). Works in every session, with the original too.
* **hard**: changes any of those. Works only when every player has it. Today: `auto_gold` (it asks for shared gold, info 0xc, that nobody
  clicked for; the host still arbitrates).
* **solo**: hard, and the messages cannot carry it, so it is off in every session: `pet_bag` (no message says that the companion left),
  `pet_fetch` (the item would stay on the others' ground), "Fixed Walk Speed" (the others walk every player at the engine's pace), "Path
  Finding on Clicks" (info 8 tells the walk's end, not its way), "Credits after the Last Epilogue" (the host would leave for the title).

**The agreement.** The third number of the join request's build triple is 0 in the original. Here it is `sf_net_build_c`: 0 with no hard mod
running, else the sum of the FNV-1a hashes of their keys (`sf_net_mods_hash`: no order, and a new mod changes no old set's number). The
host compares it as the original does, so a player with hard mods never shares a session with the original nor with another hard set.
Do not rename the key of a hard mod: it is what the machines compare. If a hard mod's behaviour changes, give it a new key.

**The option.** "Hard Mods in Network Games" (`hard_net`, off): off, hard mods are left out of the session and the triple is the original's, so
a hard mod turned on for single player costs no crossplay. `pnet_start` fixes the set (`g_x_net`); a hard switch or the option flipped in the
ESC window counts from the next session on.

**A refusal** closes the connection without a word, as in the original. A client whose link goes while it waits for the answer to its join request
says so on stderr and in `Log\YYYYMMDD.log`, and with hard mods on the error page's empty fourth line reads "Every player must have the
same hard mods on."; without any the page is the original's.

## 10. Plan for milestone 4

1. Interop for what the save did not allow: done (section 9f), except town scripts with 0x21/0x22.
2. (Foreign maps: done, section 9d. What the other players do, on every machine: done, section 9e.)
3. (The error page's font: done, section 9f.)
4. Windows socket testing; WAN options and hardening switches (bind address, per-slot validation).
