# RE: where OpenSF would need hooks or changes for the original's network protocol

Sorted by importance for reaching Phase 5 (multiplayer compatible with the original), highest first. Each
entry: what the original does (message and function, see `exe-netmsg.md` for layouts), what OpenSF has now
(file:line, worktree of 2026-12-10 at master 137c14b; the `src/` was not touched), what to add. OpenSF has no
network code at all (`grep` for socket, connect, recv, send in `src/` finds nothing; `net` appears only in the script opcode names), so every
entry is a gap, not a mismatch; "offline difference" marks the few places where today's single-player
behaviour already differs from the original.

## 1. One player, one world: the game state is not per player

* Original: four player objects (`0x434b00`), each with its own scenario pointer (`+0x458`), state machine,
  stats, equipment, companion and portal slot; the host keeps **every** map any player is on loaded and ticks
  them all (`0x4274f0`, `0x434d30`), a client ticks only its own map. Every message carries a slot and a map
  number and is dropped when the map does not match.
* OpenSF: `sf_game` (src/platform/sdl3/play.h:573) holds one world `w` (573-574), one inventory, one set of
  stats, `px, py` (585) and one `partner_t partner` (630); `game_tick_objects` (play_game.c:3212) and the main
  loop (sfplay.c:3516-3531) tick that single world with that single player; `sfplay.c` is the player state
  machine, not an object.
* Needed: a `player[4]` array (slot, in-use, role, map number, serial, stats, equipment record, state,
  position/trail, portal slot, companion) and a set of loaded worlds keyed by scenario number (host: all
  occupied maps; client: the local one). Everything below assumes this split exists. The serial
  (`player+0x15d8`) must be kept per player: packets with a stale serial are dropped (info 7, 8, 0x10).

## 2. Single player is host mode in the original (`DAT_00482db0`, title `+0x20`) [exe-netmsg 1]

* Original: the title's first button sets mode 1; `0x41d970` mode 1 starts a TCP server on port 12648 and shows
  `HOST IP Address ...` for 300 ticks. Script operand `PLAYMODE` returns 1 in a normal session
  (`0x4346b0`). Unverified by running the game.
* OpenSF: `game_query` answers 0 for `SF_SCR_Q_PLAY_MODE` (play_game.c:943, the default arm; the query is read at
  scr.c:45 and scr.c:192) and has no banner.
* Needed: decide whether OpenSF's single player reports PLAYMODE 1 (original) or 0 (current); check the
  shipped scripts for `PLAYMODE` tests first (none of the opcodes read here compare it with 0, only
  `ROUTINNET` and the 0x22 sender test for 2). Host mode needs the listening socket and the banner
  (`Game+0xa760` 300 ticks) behind an option; with the option off the game is single-player as today.
* Offline difference, scr.c:189-194: `ROUTINNET n` runs `[ROUTIN n]` **locally when mode is 2**. In the original
  mode 2 sends info 0x22 kind 6 to the host and runs nothing locally; modes 0 and 1 do nothing
  (`0x419050` returns unless mode 2; the host runs the block only when the request arrives, `0x41bf00`).
  Harmless offline (mode is 0), wrong once mode 2 exists: change to "send request" in mode 2.

## 3. Enemy authority: hits, HP floor, deaths, revive [5.6]

* Original: the attacker's machine rolls the hit; a client subtracts the damage locally (floor 1) and sends
  info 0x12 (`0x459690` -> `0x419b70`); the host credits `min(HP, dmg)` to `enemy+0x288 + 4 * slot`, applies the
  damage, snaps a far enemy to the reported position (leash, 300 units) and relays; at HP 0 the host's death state
  sends info 0x13 with the four damage totals; each machine then runs the kill reward for its own player;
  info 0x24 spreads a script revive.
* OpenSF: `game_strike_dmg_ex` (play_game.c:2479-2498) applies `e->hp -= dmg` and runs `game_enemy_killed`
  (2386, called at 2444 and sfplay.c:1354, 1586); the per-enemy `dealt` (play.h:137) is **one** number
  ("the player has dealt"), `game_resurrect` (play_game.c:1144) is the script revive, enemies are
  `enemy_t` (play.h:120-157) with `mct_idx` (132) as the only stable id.
* Needed: `dealt[4]`; a stable enemy object id = the Mct enemy id (the original uses object numbers
  20000000 + n, `0x4299e0`); hit hook after the damage roll (send 0x12 on a client, apply and relay on the
  host); the client-side "HP never below 1" rule; death hook (host sends 0x13 with the damage array, client
  runs `game_enemy_killed` for the local player from the packet); revive hook (0x24 with the counter
  `+0x1e4`). Enemy motion stays local (no stream), so the same deterministic AI inputs are not needed.
  Player damage stays local to the victim (`game_player_struck`, play_game.c:1976): only the fall (0x13 kind 0)
  is sent.

## 4. Map change, snapshot and barrier [5.5, 8]

* Original: `player+0x43c = 1` makes the next tick run `0x41c9a0`: move now (`0x426200`), send info 0xe (client)
  or relay it (host) and wait (`+0x43c = 2`) for the snapshot (info 0x14..0x1f, 0x23, thirteen parts) and the three
  info 0xf markers; entry scripts then run.
* OpenSF: `game.warp_pending` (set at play_game.c:1437, 1547, 4910 and sfplay.c:3057) is handled once per frame
  at sfplay.c:3442-3446 (`game_load_world` and the portal re-entry at 1196-1211), which replaces the one world.
* Needed: split "request" (`+0x43c`, destination `+0x440`, entry `+0x444`, spot `+0x448/+0x44c`, own-portal
  `+0x450`, base `+0x454`, reset `+0x1598`) from the move; a snapshot writer for the host (players, class 0/1
  objects, five ground-item kinds with their export, enemies with `+0x1e4`/HP, companions, mines, the NET and
  ELIV tables) and a reader for the client (build the script runner only when complete,
  `r1-player-items.md` section 1); the barrier. The original's mask `Game+0xa0b0/0xa0b4` is never cleared after the
  first join, so a later map change builds the runner from the previous map's tables (exe-netmsg 5.5, unverified);
  decide whether to reproduce or fix it.
* The original autosaves at every map change (`r4-divergences.md` section 2); a host that moves remote players
  does **not** save them.

## 5. Ground items, loot and pick-ups [5.4]

* Original: ground objects have numbers assigned by the host's map counter (`map+0x14`, objects
  30000000 + n); a client drop is sent with id -1 and appears only after the host's echo (info 0xb); a pick-up is
  a request (info 0xc) that the host grants by broadcasting and deleting the object, or refuses with id -1; enemy
  loot is rolled only when `mode != 2`; the host adds the object to the first map when the scenario is unknown.
* OpenSF: `drop_t` (play.h:339-348) has no id; the array is `world.drops[MAX_DROPS]` (play.h:514, MAX_DROPS = 32 at
  58); `game_drop_table` (play_game.c:1073) rolls and places locally; `game_pickup` (1631) is called from
  sfplay.c:2819, 3338 and the companion fetch (play_game.c:4168). The item instance is `sf_econ_state`
  (econ.h:53) whose byte size per category is `sf_econ_state_size` = 200, 200, 192, 0, 4 (econ.h:64): exactly the
  network export sizes (`0x465ea0`), so the save's per-instance bytes are a good candidate for the wire format
  (to be confirmed against `0x4674d0/0x466720/0x4658a0/0x466a90`).
* Needed: an id on `drop_t`; `game_pickup` split into request / grant (the client keeps a copy and an
  "outstanding" flag `+0x41c..+0x430` and handles the three answers, `0x418b00`); host-only loot rolls
  (`game_drop_table`, gold: `enemy_drop_gold` `0x45a030`); the item copy for a pick-up that finishes on another
  map. There is no trade message: free-for-all drops are the whole item exchange between players. A decision is
  needed on the original's trust model (any client can name any drop id and any picker slot; nothing is
  validated).

## 6. Script net features [5.7]

* Original: `[CHECKNET]` blocks, `ROUTINNET` and net flags run on the host; the host's writes to `NET` operands
  go to every client on the map (info 0x21); `[RECVNETFLAG f]` blocks run on clients; a quest finished with
  `SETQUESTFLAG q 2 net` reaches everyone (info 0x21 with flag -1) and plays clip 0x42; `SHOWc/EXSTc/MEANc`
  flags travel in the snapshot NET table.
* OpenSF: `ST_CHECK` is run by the click code (play_game.c:1690, 1705, 1726) without distinguishing
  `param == 1`; `SF_SCS_ST_RECVNETFLAG` is declared (scs.h:96) but never run; the `NET` store (scr.c:57-64) and
  `SETQUESTFLAG` (scr.c:302-313) have no broadcast and ignore the third operand; `GETMYPLAYERNO` answers 0
  (play_game.c:943).
* Needed: a per-mode hook on the three places (client click on a `[CHECKNET]` target sends 0x22 kind 0;
  `ROUTINNET` sends 0x22 kind 6; host `NET` store and quest completion send 0x21), a receive hook that
  stores the flag and runs `ST_RECVNETFLAG` (`0x430a40`), and `GETMYPLAYERNO` from the slot.

## 7. Other players on screen: states, equipment, records [5.2, 4]

* Original: every state function ends with `0x452bc0` (info 0x10: state code, facing, aim, target, position);
  the receiver feeds the remote player's state machine through `+0x4a8..+0x4bc` (`0x443490`). Position (info 7,
  8) arrives as soft targets for the walker. Equipment (info 0xd) and the whole record (0x11) rebuild the worn
  items, which drive the sprite layers. The sender's spell auras (Berserker, Moon, third toggle, Energy and
  Magic Shield flashes) travel in info 7.
* OpenSF: the player's animation and equipment layers are built from the one local inventory (`sf_inv`,
  play.h:458) in sfplay.c; `sf_game` (play.h:573-640) has no second player state, so no code path draws one.
* Needed: remote players as full player objects drawn with the same layers (equipment record to layers), a
  walker that consumes a received target (`+0x484..`), and an "action receiver" that reproduces `0x41cbe0`
  (state codes < 0x2c copy fields; 0x16 portal; 0x2c/0x2d mines; 0x2e companion order; 0x30 Increased-Power).
  The record must be usable both ways (export `0x445210`, import `0x445180`): see `ssv.c` / `pstat.c` for the
  stat block, whose 0x58 dwords are the same stat block as the save (`r1-structs.md`).

## 8. Companions [5.3]

* Original: a client streams its companion (info 0xa, line 2) which the host relays; the host's own companion
  is not streamed in the code read, so clients simulate it; orders travel as action 0x2e; a knocked-out
  companion sends info 0x13 kind 1; the owner's companion toggle `+0x15a0` rides on info 0xa.
* OpenSF: `partner_t` (play.h:551, 630), orders `partner_order_*` (play_game.c:4074-4100), AI in partner_ai.c.
* Needed: partner state per player; the streaming rule (owner machine simulates, others replay the received
  position); order and death hooks. What vtable `+0x20` of the companion does on the host is unknown (guess:
  nothing is sent).

## 9. Portals and mines [5.2, 9]

* Original: the Transport cast is info 0x10 with code 0x16 and the portal spot; every machine opens the sender's
  portal slot, also on other maps; info 6 gives a joiner the open portals; mines are action 0x2c / 0x2d and
  snapshot part 0x1e.
* OpenSF: `game_portal_open` (play_game.c:4851) opens the one portal of the one player; portal travel is handled
  in sfplay.c:1196-1211; mines `game_lay_mine` (play_game.c:3485) with `minerun_t` (3164, 3453).
* Needed: four portal slots (owner, source map and spot, ring timers) and the owner's name above each end;
  `game_lay_mine` keeping the per-player serial (`+0x154c`) and sending the lay and the detonation.

## 10. Chat, logs, names

* Original: RETURN opens an 800-character edit box (`0x441970`); SHIFT+RETURN sends channel 1; text goes to
  every machine as info 9; the log has two windows (`+0x4e0` speech at the feet, `+0x4e4` top-left) and a dated
  file `Log\Log_YYYYMMDD.log` (`0x453700`); `Player [%s] login/logout ... world.` lines in (0xe0, 0xe0, 0x40);
  the ESC window lists up to four players with name, level and map (`0x4103c0`).
* OpenSF: RETURN is already bound to dialogue and the respawn prompt (sfplay.c:2444, 2509, play_ui.c:1951) and to
  the gold prompt (sfplay.c:1739, 2319); there is no message log (`grep` for msglog, log_line finds nothing) and the
  ESC window rows are at play_ui.c:4570-4571 without a player list.
* Needed: a chat box that does not collide with the dialogue RETURN, the two log windows, the login/logout
  lines, and the player rows in the ESC window.

## 11. Kill rewards and stat records

* Original: each machine runs `0x4134a0` for its own player when a death packet arrives; the experience formula
  uses `table[damage * 10 / maxHP] * enemy exp / 100` with the per-player damage totals of the packet; level-ups
  and counters are then sent whole as info 0x11 (host copies everything except `+0x150..+0x15c`).
* OpenSF: `game_enemy_killed` (play_game.c:2386-2413) uses `sf_combat_exp_gain(&g->ct, &e->es, e->dealt)`
  (combat.h:271) with the single `dealt`.
* Needed: pass the damage share of the local slot; send the record after the level-up.

## 12. Wire robustness and trust

* Original: no checksum, no length check on most receivers (a short info 0xb or 0x10 reads past the packet),
  no check that the sender owns the slot it names (info 7, 8, 9, 0xd, 0x10, 0x11, 0xc), the Huffman and LZ memory
  decoders trust their headers (section 13 of `exe-netmsg.md`).
* Needed (OpenSF's own rule, not the original's): validate every length, every slot against the connection that
  sent it, every id against its table; keep the original's accept-anything behaviour only behind a compatibility
  switch so original clients can still join.

## 13. Things that are not network-specific but were found here

* `r1-structs.md` / `r3b-world-effects.md` call `player+0x15a4/+0x15a8` map x, y; they are the **scenario number
  and the entry id** the character enters at (they are the 2nd and 3rd arguments of `0x426200`). OpenSF's save
  loader (`ssv.c`) should be checked for the same assumption.
* The catalog name `map_replace_item_at` (`0x427a40`) is wrong: it removes the ground object `id` from the map
  and frees its item (used by the host after a pick-up and by clients on another player's pick-up).
* `0x4627f0` (no catalog row) is the companion's net hook: mode 1 calls vtable `+0x20`, otherwise
  `0x462980`; `0x462810` is the companion's vtable `+0x1c` (info 0xa receiver).
