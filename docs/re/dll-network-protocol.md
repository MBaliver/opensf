# ShadowFlare network transport: wire protocol (`RKC_NETWORK.dll`)

Spec of the transport under the game's multiplayer, written so that a host and clients can be
implemented from it and interoperate with the original. Source: `RKC_NETWORK.dll` (see
`dll-network.md` for the function-level reading, with addresses and object layouts), read
2026-12-10. Tags: **confirmed** = read in code or disassembly; **guess** = inferred. This file
covers the transport only. The meaning of the messages (the `info` types and their payloads) is
the game's and lives in the exe (`docs/formats.md`, "Network play"; not decoded here).

All integers are **little-endian 32-bit** unless said. The original is x86 Windows, blocking
Winsock 1.1 (`WSOCK32`, `WSAStartup(0x101)`), TCP/IPv4 only.

## 1. Topology and limits

- One **host** (listens) and up to **three clients** (the game gives the server 3 connection
  slots: `Initialize(3, 3, ...)`). The host also plays, so four players in all. There is no
  peer-to-peer traffic in the DLL: clients connect only to the host (guess: any relaying between clients is done by the game on the host).
- Port **12648** (0x3168), fixed in both constructors, TCP. The host binds `INADDR_ANY`, calls
  `listen(sock, 1)` (backlog **1**: a second simultaneous SYN beyond the one in accept can be
  refused by the OS) and accepts in a loop. The client address is given as 4 bytes; the text
  form it connects to is `"%d.%d.%d.%d"`.
- Each client uses **6 TCP connections** to the host, not one: 3 **lines** (0, 1, 2), each a pair
  of sockets (section 2). `Initialize(.., lines = 3, ..)` on both sides. Every line is a
  separate ordered FIFO; ordering between lines is not defined.
- Seats: a free slot is any slot of status 0. Joining reserves a slot at the first socket; when
  all 3 are taken the next client is closed during the handshake (section 3.2).
- Connection ids are handed out by a counter starting at 0 that never resets and never reuses
  (0, 1, 2, ... for the host's lifetime), so ids can exceed 2 even with 3 seats.
- No timeouts anywhere on the wire: no keep-alive, no heartbeat, no read/write timeout, no
  `SO_KEEPALIVE`. A dead peer is noticed only when `recv`/`send` fail (peer close, reset). The
  only timer is the client's connect timeout (section 6).
- No checksum, no version, no magic number, no encryption. A frame is trusted as is.

## 2. Sockets and roles

Socket index `i` runs `0 .. 2*lines - 1` (0..5 in the game). Line `L = i / 2` (integer division).

| index parity | data direction | client thread | host thread |
|---|---|---|---|
| even (`2L`) | host to client | receives | sends |
| odd (`2L + 1`) | client to host | sends | receives |

Each socket carries bulk data in **one direction only**; the other direction carries only
acknowledgements (section 4). The client opens socket `i` before `i + 1`, in index order.

## 3. Handshake (client opens a socket, then the host's handshake thread answers)

Every value is moved with the acknowledged transfer of section 4 (`Send(x)` = send the bytes, then
wait for the ack; `Recv(x)` = read the bytes, then send the ack). Written `C>H` / `H>C`.

For each index `i` from 0 up to `2*lines - 1`, on a fresh connection:

```
C   socket(), connect(host_ip, 12648)          (failure: give up the whole connect)
C>H u32 i                                      socket index
C>H i32 cid                                    connection id; -1 on index 0, the id received on index 0 afterwards
if i == 0 (cid == -1):
    [login data, section 3.3: only if the client has a userinfo]
    H>C i32 id                                 the connection id the host assigned (counter value)
    [H>C i32 userid                            only if the host has a userinfo block (login)]
    [C   reads userid                          only if the client has a userinfo copy]
```
For `i > 0` nothing else is exchanged: the host attaches the socket to the slot with that `cid`
and the client moves on.

The game does not use login (`userinfo` is null on both sides), so the game's handshake is exactly:

```
socket 0:  C>H i=0 | C>H cid=-1 | H>C id          (3 acknowledged transfers)
socket n:  C>H i=n | C>H cid=id                   (n = 1..5; 2 acknowledged transfers each)
```

### 3.1 Host side, step by step (confirmed)

One handshake thread per accepted socket. It `getpeername`s the peer IP and allocates temporary
name and password buffers when the configured lengths (below) are non-zero. Then:

1. `Recv(i)`; fail, or `i < 0`, or `i >= 2*lines`: close the socket.
2. `Recv(cid)`.
3. Look up a slot with that connection id and status != 0.
   - **Found**: it must have status 1 (joining) and `socket[i] == -1`; else close the socket.
     Store the socket at `socket[i]`.
   - **Not found**: authenticate if the host has a userinfo block (3.3); take the first slot with
     status 0 (none: close). If `cid == -1`: `Send(next_id)` then, with a userinfo block,
     `Send(userid)` (a failed `Send` closes the socket). Then the slot gets status 1, the peer IP,
     id = `next_id`, `next_id += 1`, `socket[i] = this socket`, and the user id (login).
     (If `cid != -1` here the id is **not** sent: a client with a stale id gets a slot it cannot
     address. A conforming client never does this.)
4. If every `socket[0..n-1]` is set, the slot's `2*lines` connection threads start and the status
   becomes 2 (active). Until then the earlier sockets just sit idle, unread.

The handshake thread holds the process-wide mutex from just after step 1's `Recv` to its end,
including the blocking reads and writes. So the host handles one handshake at a time, and a peer
that stalls mid-handshake blocks the host's other network calls until it answers or disconnects.
A client that connects socket 0 and then never sends the rest leaves its slot in status 1 for
the rest of the host's life (no joining timeout), still counted by `GetActiveConnectionCount`
(that counts every non-free slot) and unavailable to others.

### 3.2 Full host / "no seat"

When no slot is free the new socket is closed right after it sent `i` and `cid`. For the
client this is a failed `Recv` of the id on socket 0 (the peer closed): `Connect` returns 0.

### 3.3 Login (implemented in the library, unused by the game; **guess**: never exercised)

Enabled only when the host's `Initialize` got a user-info block. Parameters: `nameLen`
(host `+0x1d0`; the game's 15), `pwLen` (host `+0x1cc`, 15), `byName` flag (`+0x1d8`).
Between `cid = -1` and the id replies, on socket 0 only:

```
C>H  byName == 0:  i32 userid                     (the client's userinfo id)
     byName != 0:  u8 name[nameLen]               zero-padded copy of the user name
C>H  (if the client userinfo has a password) u8 password[pwLen]   zero-padded
```
Host: by name, `GetFromName` (exact, case-sensitive `strcmp`), unknown name closes; by id, the id
is taken as is. If an active slot (status 2) already has that user id: close (no double login).
`GetFromID` must find the user. Then it reads `pwLen` bytes and requires a `strcmp` match with
the stored password (a client without a password sends nothing and the host waits for the bytes
forever). Then it replies with the connection id and the user id as in section 3. The client
must have been initialised with the same `nameLen`, `pwLen`, `byName` as the host or the streams
desynchronise (the original shares them as compile-time constants in the game).

## 4. Acknowledged transfer (the only primitive) (confirmed)

```
Send(sock, bytes[n]):   send(bytes); then read 4 bytes; success iff they equal FF FF FF FF
Recv(sock, n):          read exactly n bytes; then send FF FF FF FF
```
- `n == 0` is never sent (a zero-length `send` returns 0 and is treated as a failure). A
  zero-length `Recv` is a no-op that still sends the ack.
- Ack = the 32-bit value -1, 4 bytes `FF FF FF FF`. Anything else, or EOF/error while waiting,
  fails the transfer.
- Reading: `recv` until all `n` bytes are in; **`Sleep(1)` after every `recv` call**, including
  the last. A `recv` returning 0 or -1 fails the transfer.
- Sending: a single `send` call; the original treats a short count as success (bug). A new
  implementation should loop until everything is sent: it stays compatible.
- Consequence: strictly stop-and-wait per socket. Each logical frame costs two round trips
  (length, then body) plus at least 1-2 ms of receiver sleeps. A sender must not write the
  next item before the ack of the previous one arrives, and the ack bytes travel on the same
  socket in the opposite direction (never mixed with data, as data only flows one way after
  the handshake).
- A failed transfer on any socket of a slot ends the whole connection (section 7).

## 5. Data frames (after the handshake) (confirmed)

Only the sending role writes data, one frame at a time, each frame as two acknowledged transfers:

```
Send  u32 length                      bytes of the body that follows; > 0
Send  body[length]:  repeated records, back to back, filling exactly `length`:
        u32 id                        sender's send serial of this packet
        u32 size                      payload bytes
        u32 info                      message type (InfoID)
        u8  payload[size]
```
- `length = sum(12 + size)` over the records of that frame; at least one record (a frame is only
  built when the line's queue is non-empty).
- The receiver splits the body in order, appends each record to its receive queue tagged with the
  socket's line, and never validates `size`: a record that overruns `length` corrupts the loop
  (it only stops on exact equality). Implement the checks; a conforming sender never trips them.
- A frame holds **every** packet queued for that line at the moment it is built (not a fixed
  number). The packets leave the queue as the frame is built; if sending fails the packets are
  lost with the connection.
- `id` is a send serial. Client: its own counter, from 0, +1 per packet, never reset. Host: one
  counter for the whole server, from 0, +1 per packet of any connection; it is not reset when a
  connection ends. The receiver stores `id` in the packet (`GetID`); the transport neither checks
  order nor duplicates (TCP gives ordering), and the exe can look at it.
- Maximum size: none. `length` is used as an allocation size unchecked (`GlobalAlloc`);
  a character record is 2232 bytes (`docs/formats.md`), so frames of a few KB are normal.

### 5.1 Send thread timing

Each send-role thread loops forever: take the mutex; if any queued packet has this line, build
one frame from all of them (removing them); release the mutex; if a frame was built, send
`length` then the body; then `Sleep(1)` regardless. So a thread polls its queue about once per
millisecond plus the time of any transfer. There is no batching delay; Nagle is not disabled (no
`TCP_NODELAY`), and frames are two separate `send`s of 4 bytes and `length` bytes, each waiting
for an ack, so latency is in practice about 2 RTT per frame, per line.

### 5.2 Receive thread

Loop: `Recv(4)` -> `length`; allocate `length` bytes; `Recv(length)`; split; free. A zero
`length` is accepted and ignored (never sent by the original). Failure of either `Recv` ends the
connection.

## 6. API-level semantics visible on the wire (queue model)

Each side has per-connection **send** and **receive** queues of packets `{line, id, size, info,
payload, disc}`:

- `SetSendPacket(line, size, info, data, disc, replace, front)` appends (or prepends) to the
  send queue; the payload is copied; the new packet's `id` is the next serial; returns the id.
  - `front != 0`: the packet goes to the head, so it leaves first within its line.
  - `replace == 1`: before inserting, every queued (not yet sent) packet with the same `line` and
    the same `disc` is dropped, and the new one takes the position of the first dropped one.
    This is the "only the newest state of a thing" lane. `disc` is not sent; it is local.
  - `line` selects the socket pair. Valid lines are `0 .. lines-1` (0..2). A packet on any other
    line is never sent (it sits in the queue forever; the original does not guard this).
  - Host: `Connection.SetSendPacket` for one connection (a targeted send);
    **broadcast** is done by the game calling it once per active slot (the DLL has no
    broadcast call). Packets for different clients carry different `id`s.
  - Client: `Client.SetSendPacket` goes to the single host.
- Receiving appends each record with `disc = -1` at the queue tail. `GetRecvPacket(line, info)`
  returns the first matching packet (`info == -1` = any) without removing it; the game removes
  it with `DeleteRecvPacket` after handling. Order inside a line is the sender's order.
- The game's use: line 0 general and reliable traffic (43 call sites), line 1 frequent state
  (18; typically with `replace`), line 2 one 0x20-byte message; the exact usage is the exe's.

### 6.1 Connect timing (client)

- `Connect(timeoutMs)`: starts the join thread; the caller polls its result every **10 ms** and
  gives up when `GetTickCount() - start >= timeoutMs`. The game passes **120000** (120 s). On
  timeout the join thread is killed and every socket opened so far is closed.
- Each step of the handshake is a blocking Winsock call with no timeout of its own, so the 120 s
  is the only bound (a host that accepted but stopped answering is waited out).
- If every socket joined the client is "connected" and the 6 connection threads (3 receive,
  3 send) start immediately.

## 7. State machine and teardown

Host slot status (`GetStatus`):

```
0 free ---(first socket accepted, ids sent)---> 1 joining
1 joining ---(all 2*lines sockets attached)---> 2 active   (threads started)
1 or 2 ---(Connection.Release, or any thread's transfer fails)---> 0 free
```
Client: `connected` flag 0 until the last socket is joined, then 1; a failure or `Release` sets 0.

Leaving, either side (confirmed):
- Any failed `Send`/`Recv` in any connection thread ends the whole connection: the thread
  clears its slot handle, and the connection (host: that slot only; client: the whole client)
  is released. Release terminates the other threads, then for every socket does
  `shutdown(s, SD_BOTH)` and `closesocket(s)`, and empties both packet queues (unsent and
  unread packets are lost).
- A host that releases a slot (the game's kick, a failed transfer) therefore makes the client's
  receive threads fail their `recv`, and the client releases itself; the reverse for a client
  that quits. There is no "bye" message: leaving is a TCP close on all sockets.
- A host `Release` (leaving the game) terminates the accept thread and deletes all slots. It
  leaves the listening socket to `WSACleanup`; a host that restarts immediately may find the
  port busy (guess: `SO_REUSEADDR` is not set, Windows semantics).
- A slot freed this way is reusable at once by the next joiner, with a **new** connection id.

Failure reporting to the game is by polling: `GetStatus != 2` on a slot, `GetActiveFlag == 0` on
the client. There are no callbacks and no error codes.

## 8. Quick reference

| item | value |
|---|---|
| transport | TCP/IPv4, blocking, WSOCK32 v1.1 |
| port | 12648 (0x3168) |
| host listen | `INADDR_ANY`, backlog 1 |
| client slots on host | 3 (`GetEmptyConnection` = first status-0 slot) |
| lines / sockets per client | 3 lines / 6 sockets, even = host to client, odd = client to host |
| join order | socket 0 first, ids exchanged there; then sockets 1..5 |
| per-transfer ack | `FF FF FF FF` (4 bytes) after each length word and each body |
| frame | `u32 length` + records `u32 id, u32 size, u32 info, payload` |
| endianness | little-endian |
| send poll | `Sleep(1)` after every loop pass; `Sleep(1)` after every `recv` |
| connect timeout | 120000 ms (game), polled every 10 ms |
| ids | client: own counter; host: one server-wide counter; connection ids from a never-reset counter |
| checksums / sequence checks / keep-alive / version | none |
| login | optional, unused by the game (3.3) |

## 9. Implementation notes for OpenSF (phase 5)

- Interop minimum: section 2 (6 sockets), section 3 (handshake order), section 4 (acks), section
  5 (frames). Skipping the acks makes the original block forever in `RecvSub(4)`.
- Do not copy `Sleep(1)` into receive paths unless matching the original timing matters (it only
  adds latency; the peer does not depend on it).
- A conforming host should: serialise handshakes (or at least give each socket its own read
  timeout, which the original lacks), close and free half-joined slots on a timer, bound
  `length` (suggest well under 1 MiB; a full character set is 3 * 2232 bytes), validate record
  sizes, and send fully. None of these changes the bytes on the wire.
- Tests (phase 5, milestone 1): `tests/net_test.c` (byte-exact layouts, the handshake transcript of sections 3-5
  in memory, full host + 2 clients), `tests/net_io_test.c` (two sessions over real 127.0.0.1 sockets). Interop
  with the original was run once in each direction inside a private network namespace (`unshare -Urn`, only
  `lo`, because the original's server binds 0.0.0.0): the original accepted a six-socket OpenSF client (handshake
  and acks exactly as in sections 3-5) and an OpenSF host accepted the original's client; see `docs/net-design.md`
  section 9. Never run the original against a real network.
