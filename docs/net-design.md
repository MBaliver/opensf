# Network play (phase 5): design and status after milestone 1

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
start sfplay prints the reason and continues offline (the original shows an error page and returns to the
title; not yet done). `SF_SCR_Q_PLAY_MODE` still answers 0 (milestone 2).

## 6. OpenSF-side hardening (not visible on the wire)

Frame bound 1 MiB, record size validation, the host refuses a stale connection id or a non-zero index with id
-1, a client may only speak for its own slot (the original trusts any slot), SO_REUSEADDR on listen,
TCP_NODELAY on the client, full sends. Default bind is 127.0.0.1 only; the original binds 0.0.0.0.

## 7. Limitations of milestone 1

No HOST IP banner; remote players are drawn with their body layers only (no equipment layers); no in-game map
change flow (the session handles 0xe, the game does not); no hurt/death/revive, items, companions, script
net flags or portals applied (relayed or counted only); no chat UI or message log; a lost session does not
return to the title; Windows sockets untested; joining always takes the host's current scenario number.

## 8. Tests

`tests/net_test.c` (215 checks: byte-exact layouts, queue semantics, handshake transcript, seats and ids, bad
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

## 10. Plan for milestone 2

1. Equipment layers on remote players from the 0x710 record; info 0x10 action receiver and animation states.
2. In-game map change (0xe + snapshot + the three barrier packets) with entry spawn placement; per-player maps.
3. HOST/CLIENT IP banner, error pages that return to the title, `PLAYMODE` query from `g_net_req.mode`.
4. Authority for enemies: hurt/death/revive (0x12/0x13/0x24), drops and pickups (0xb/0xc), net flags/script
   requests (0x21/0x22, `ROUTINNET`), companions (0xa), portals.
5. Chat UI and message log, ESC window player list.
6. Windows socket testing; WAN options and the hardening switches (bind address, per-slot validation).
