# RE: `RKC_NETWORK.dll` (TCP transport for network play)

Source: Ghidra decomp `RKC_NETWORK.dll.c` and `objdump -d -M intel` of the DLL where the decompiler
lost arguments or mislabelled methods (`Initialize` x2, `ConnectThread`, `SocketComparisionThread`,
`RecvSub`/`SendSub`), read 2026-12-10. `confirmed` = read in the function (or its disassembly);
`guess` = inferred. The byte-level wire description is in `dll-network-protocol.md`; this file is
the function-by-function reading and the object layouts.

**Do not trust the Ghidra method names of one-line accessors.** Many exports share one address
(`0x10002280`, `0x10002290`, `0x100022a0`, `0x10003460`, `0x10003bf0`, `0x10003c00`,
`0x10003ce0`), and Ghidra picked one class name per address. The exe decomp therefore shows
`RKC_NETWORK_SERVER::GetConnectionCount` where `PACKET::GetInfoID` is meant, and so on. Section 3
lists every alias.

The DLL is small: the game code is the first ~125 rows (up to `0x10003ec0`); then 17 `WSOCK32`
ordinal thunks; then the statically linked MSVC (VS 2003) C runtime, which is marked `library`
(`crt_*`). The DLL imports only `WSOCK32` (by ordinal) and `KERNEL32`: no `select`, `setsockopt`,
`ioctlsocket`, `WSAGetLastError`. Every socket is blocking, with default options.

## 1. How the game uses it (confirmed, grep of `ShadowFlare.exe.c`)

- One global `RKC_NETWORK` object (`DAT_00482d24`) holds a server and a client object. The game
  always makes both; the host uses the server, a joining player the client.
- **Host** (`0x41e4f0` area, near line 23159 of the exe decomp): `Server.Initialize(3, 3, null, 15,
  0, 15)`, then `Server.Start()`, then `Server.GetIP(buf)` to print "HOST IP Address : a.b.c.d".
  That is 3 client slots, 3 lines (so 6 sockets per slot), no login, name/password lengths 15
  (unused without a login).
- **Client** (near line 22858): `Client.Initialize(&ip, 3, null, 15, 0, 15)` then
  `Client.Connect(120000)`. A failed Initialize or Connect shows the failure screen.
- Per tick the game takes the global mutex (`SetMutex`/`ResetMutex`), walks the server slots
  (`GetConnection(i)`, `GetStatus == 2` = joined), reads `GetRecvPacket(line, info)` or walks
  `GetRecvPacketBlock()` with `GetNext`, and queues with `SetSendPacket`. Lines used:
  0 (43 call sites), 1 (18), 2 (2). Line 1 is the "latest state" lane (it passes `replace` = 1,
  `disc` = a player id: see `client_set_send_packet`), line 2 carries one 0x20-byte message.
- A joined slot is dropped by `Connection.Release()`; the whole network is dropped by
  `Server.Release()` and `Client.Release()` (leaving a game).

## 2. Object layouts (confirmed from constructors and field use)

All fields are 32-bit, little-endian, `this` offsets. Sizes are the `operator new` sizes.

### 2.1 `RKC_NETWORK` (8 bytes, `0x10001000`)

| offset | field |
|---|---|
| `+0` | `RKC_NETWORK_SERVER *` (`GetServer`, alias of `0x10003bf0`) |
| `+4` | `RKC_NETWORK_CLIENT *` (`GetClient`, alias of `0x10002280`) |

The module global `DAT_1000dcf0` is the one unnamed mutex (`CreateMutexA(0,0,0)`) created in the
constructor and closed in the destructor. Everything in the DLL, including every packet field
setter and every queue method, takes it; it is recursive (a Win32 mutex), so nesting is fine.
There is exactly one per process, shared by the server and client halves.

### 2.2 `RKC_NETWORK_CLIENT` (0x1d0 bytes)

| offset | field |
|---|---|
| `+0x000` | "initialised" flag; the constructor clears it and no code ever sets it to 1, so `Release` never reaches `WSACleanup` (confirmed) |
| `+0x004` | connected flag (`GetActiveFlag`): 1 once every socket joined; `Release` clears it |
| `+0x008` | `WSADATA` (0x190 bytes) |
| `+0x198` | server IPv4, 4 bytes, network order as written by `a.b.c.d` |
| `+0x19c` | socket count = 2 * `lines` |
| `+0x1a0` | thread slot table, `+0x19c` entries of 0x14 bytes (2.8) |
| `+0x1a4` | socket table, `+0x19c` i32, -1 = none |
| `+0x1a8` | u16 port, 0x3168 (12648) set by the constructor |
| `+0x1ac` | result of the connect thread: 0 running, 1 ok, 2 failed |
| `+0x1b0` | send queue `PACKETBLOCK *` |
| `+0x1b4` | receive queue `PACKETBLOCK *` |
| `+0x1b8` | send serial counter (next `id` to stamp), starts 0, never reset |
| `+0x1bc` | connection id (-1 until the server assigns one) |
| `+0x1c0` | name length (Initialize arg 6) |
| `+0x1c4` | password length (Initialize arg 4); `Release` zeroes it |
| `+0x1c8` | `USERINFO` copy, `GlobalAlloc` 0x14 bytes copied from the argument (shallow: name and password pointers stay the caller's), or 0 |
| `+0x1cc` | by-name flag (Initialize arg 5): 0 login by id, else by name |

### 2.3 `RKC_NETWORK_SERVER` (0x1dc bytes)

| offset | field |
|---|---|
| `+0x000` | started flag (`GetActiveFlag`, alias `0x10003bf0`): set by `Start`, cleared by `Release` |
| `+0x004` | initialised flag: set at the end of `Initialize`; `Release` calls `WSACleanup` only when it is 1 |
| `+0x008` | port, i32 0x3168 (constructor) |
| `+0x00c` | connection slot count (Initialize arg 1; the game passes 3) |
| `+0x010` | table of `slots` pointers to `CONNECTION` |
| `+0x014` | `SOCKETCOMP *` (list of sockets still in the handshake); its `+0` points back at the server |
| `+0x018` | next connection id to hand out; starts 0, only ever incremented, not reset by `Release` |
| `+0x01c` | sockets per connection = 2 * `lines` (Initialize arg 2 * 2; the game: 6) |
| `+0x020` | `WSADATA` (0x190 bytes) |
| `+0x1b0` | `sockaddr_in` (16 bytes): family 2, port `htons(0x3168)` at `+0x1b2`, address `htonl(0)` at `+0x1b4` |
| `+0x1c0` | listening socket |
| `+0x1c4` | accept thread handle |
| `+0x1c8` | send serial counter, **shared by all connections** (the connection's `SetSendPacket` reads `*(server+0x1c8)`), starts 0 |
| `+0x1cc` | password length (Initialize arg 4) |
| `+0x1d0` | name length (Initialize arg 6) |
| `+0x1d4` | `USERINFOBLOCK *` (Initialize arg 3); 0 = no login |
| `+0x1d8` | by-name flag (Initialize arg 5) |

### 2.4 `RKC_NETWORK_SERVER_CONNECTION` (0x28 bytes)

| offset | field |
|---|---|
| `+0x00` | connection id (the value the client received; -1 when free) |
| `+0x04` | user id (login), -1 when free or without login |
| `+0x08` | `SERVER *` owner |
| `+0x0c` | socket count (copied from the server) |
| `+0x10` | status: 0 free, 1 joining, 2 active (`GetStatus`, alias `0x100022a0`) |
| `+0x14` | peer IPv4, 4 bytes |
| `+0x18` | thread slot table (`GlobalAlloc` count*0x14) |
| `+0x1c` | socket table (count i32, -1 = not joined) |
| `+0x20` | send queue block |
| `+0x24` | receive queue block |

### 2.5 `RKC_NETWORK_PACKET` (0x1c bytes, singly linked)

| offset | field |
|---|---|
| `+0x00` | `line`: which socket pair carries it (-1 = scratch node, never matched) |
| `+0x04` | `id`: the sender's running send serial (`GetID`) |
| `+0x08` | `size`: payload bytes (`GetSize`, alias of `0x10003460`) |
| `+0x0c` | `info`: message type (`GetInfoID`) |
| `+0x10` | payload pointer (`GlobalAlloc`) (`GetData`) |
| `+0x14` | `disc`: the replace key; always -1 on received packets |
| `+0x18` | next node |

`PACKETBLOCK` is 4 bytes: the head pointer. `USERINFOBLOCK` is the same shape and shares its
constructor (`0x10003ce0`).

### 2.6 `RKC_NETWORK_USERINFO` (0x14 bytes)

`+0` id (-1), `+4` name (`GlobalAlloc` string copy), `+8` password (same), `+0xc` user data
pointer, `+0x10` next. Login is implemented in the DLL but the game never uses it.

### 2.7 `SERVER_SOCKET` node (0x10) and `SOCKETCOMP` (8)

Handshake bookkeeping. Node: `+0` `SOCKETCOMP`'s owner server pointer, `+4` thread handle, `+8`
the accepted socket, `+0xc` next. `SOCKETCOMP`: `+0` server, `+4` list head. Nodes are inserted at
the head and are only freed when `SOCKETCOMP` is destroyed (a long-lived server grows this list by
one node per accepted socket).

### 2.8 Thread slot (0x14 bytes, `client+0x1a0`, `connection+0x18`)

`+0` owner pointer (client or connection), `+4` thread handle (0 = none), `+8` socket index `i`,
`+0xc` role flag, `+0x10` line = `i / 2`. Role flag: **client** even `i` = 1 (receives), odd `i` =
0 (sends); **server** even `i` = 0 (sends), odd `i` = 1 (receives). So each line is two TCP
connections, `2k` carries host to client, `2k+1` carries client to host.

## 3. Function notes

Addresses are `0x1000xxxx`. `net` rows in the catalog are `documented`.

### 3.1 `RKC_NETWORK` (`0x1000..0x1110`)

- `0x10001000` ctor: creates the mutex, `new` SERVER (`0x1dc`) into `+0`, `new` CLIENT (`0x1d0`)
  into `+4`.
- `0x100010b0` dtor: destroys server then client, `CloseHandle(mutex)`.
- `0x100010f0` `SetMutex`: `WaitForSingleObject(mutex, INFINITE)`, returns 1.
- `0x10001110` `ResetMutex`: `ReleaseMutex`, returns 1.
- `0x10001130..0x10001220`: `operator=` copies (already `library`).

### 3.2 Client (`0x10001240..0x10002060`)

- `0x10001240` ctor: `+0, +4, +0x19c, +0x1a4, +0x1a0, +0x1b8, +0x1c4, +0x1c8` cleared, port
  `0x3168` at `+0x1a8`, two new empty `PACKETBLOCK`s into `+0x1b0` / `+0x1b4`.
- `0x10001300` dtor: `Release`, delete both blocks.
- `0x10001340` `Release`: if `+0` is 1 `WSACleanup` (never true, see 2.2). For every thread slot
  with a handle: `TerminateThread`, handle = 0. `GlobalFree` the slot table. For every socket
  not -1: `shutdown(s, 2)`, `closesocket(s)`, -1; `GlobalFree` the socket table. Count = 0;
  release both queues; `+0x1c4` = 0; free `+0x1c8`; `+0` = `+4` = 0. A connection thread that
  fails calls this on its own client, so one failed socket tears down every line.
- `0x10001460` `Initialize(ip*, lines, userinfo*, pwLen, byName, nameLen)`: takes the mutex, calls
  `Release` if `+0` is 1 (never), releases the mutex, `WSAStartup(0x101)` into `+8` (non-zero =
  fail, returns 0). Stores the 4 ip bytes at `+0x198`. `+0x19c` = 2 * lines. Allocates the socket
  table (4 bytes each, filled -1) and slot table (0x14 each): slot `i` = {client, 0, i, even ? 1 :
  0, i / 2}. If `userinfo` is non-null, `GlobalAlloc(0x40, 0x14)` and copies 5 dwords to `+0x1c8`.
  Stores `nameLen` at `+0x1c0`, `pwLen` at `+0x1c4`, `byName` at `+0x1cc`. Returns 1. It does not
  connect. Repeated calls without `Release` leak the earlier tables (the init flag is never 1).
- `0x100015c0` `Connect(timeoutMs)`: `+0x1ac` = 0; `CreateThread(ConnectThread)`; if the thread
  could not start returns 0 (without Release). Loop: while `GetTickCount() - start < timeoutMs`:
  `+0x1ac == 1` returns 1, `== 2` breaks, else `Sleep(10)`. On break or timeout:
  `TerminateThread(thread)` then `Release`, return 0. The game passes 120000.
- `0x10001660` `GetIP`: `client + 0x198`.
- `0x10001670` `GetIP`/`GetMyIP` (server and client export the same code): `gethostname` into a
  256-byte buffer, `gethostbyname`, copies the first 4 bytes of `h_addr_list[0]` to the caller.
  Returns the machine's first address, not necessarily the LAN one; a failed lookup would crash
  (the result is dereferenced unchecked).
- `0x100016c0` `ConnectThread`: see the protocol doc, section 3, for the byte sequence. Formats the
  server IP with `"%d.%d.%d.%d"` (`0x1000d040`), `inet_addr`, `htons(port)`. For each socket
  index `i` in `0..count-1`: `socket(AF_INET, SOCK_STREAM, 0)`, `connect`, `Send(i)`,
  `Send(connection id)`; on the first socket (`id == -1`) also login data then `Recv` of the new
  connection id and (with a userinfo copy) the user id; any failure or `connect == -1` ends the
  loop after `shutdown`+`closesocket` of that socket. All sockets in: creates one thread per slot
  (`CreateConnectionThread`); success sets `+0x1ac = 1` and `+4 = 1`, failure `+0x1ac = 2`. Frees
  the two temporary buffers, `ExitThread`. The connect loop is sequential: socket `i + 1` is not
  opened until socket `i` finished its handshake.
- `0x10001a60` `SetSendPacket(line, size, info, data, disc, replace, front)`: under the mutex. If
  `replace == 1`: walk the send queue and unlink-and-free every node with `disc == disc` and
  `line == line`; the new packet goes where the first removed node was (index 0 if it was the
  head, else after the node that preceded it). If nothing was removed or `replace != 1`: index 0
  when `front != 0`, else the tail (`GetCount`). `Insert(index)` then `SetParam(line, serial,
  size, info, data, disc)` (payload copied), serial = `+0x1b8`, which is then incremented. Returns
  the serial of the new packet. Note `disc == -1` with `replace == 1` would match every other
  line-same packet with disc -1; the game uses real keys when it replaces.
- `0x10001b90` `GetRecvPacket(line, info)`: under the mutex, first node of the recv queue with
  `line` equal and (`info` argument == -1 or node info equal). Does not remove it.
- `0x10001be0` `CreateConnectionThread(n)`: `CreateThread(proc, slot n)`; stores the handle in the
  slot; returns whether a handle came back. The thread entry stub (`0x10002000`) loads the slot,
  reads the index from `slot+8` and jumps into `ConnectionThread`.
- `0x10001c40` `ConnectionThread(n)`: sender or receiver by the role flag (`slot+0xc`).
  *Receiver:* `Recv(4)` length (the `Recv` itself acks), under the mutex insert a scratch node at
  the queue head with line -1 and `AllocateData(length)`, release the mutex, `Recv(length)`, take
  the mutex again and split the buffer into records (`id`, `size`, `info`, payload), each
  appended at the tail with `line` = the slot's line and `disc` = -1, until the consumed bytes
  equal `length` exactly, delete the scratch node. A zero length skips the split. *Sender:*
  forever: under the mutex, count nodes of this line; if any, build one aggregate: size = sum of
  (12 + size), scratch node at the head with line -1, then walk the original list head to tail and
  append `id`, `size`, `info`, payload of every node of this line to it and delete the node.
  Outside the mutex `Send(length, 4)` then `Send(aggregate)`, delete the aggregate. Then
  `Sleep(1)`, whether or not it sent. On any failed Send/Recv: take the mutex, slot handle = 0,
  `Release(client)` (this terminates the other threads), release, `ExitThread`.
  No bound is placed on `length` (it feeds `GlobalAlloc` directly) or on the record sizes (an
  inconsistent frame overruns the buffer).
- `0x10002010` `DeleteRecvPacket(node)`: `PACKETBLOCK::Delete(recv, node)`.
- `0x10002030`/`0x10002040`: `GetSendPacketBlock`/`GetRecvPacketBlock`.
- `0x10002050` `GetConnectionID`: `+0x1bc`. `0x10002060` `GetUserInfo`: `+0x1c8`.

### 3.3 Packets and queues (`0x10002070..0x10002560`)

- `0x10002070` ctor: `line = -1`; `id`, `size`, `info`, `data`, `next` = 0 (`disc` is left uninitialised).
- `0x10002090` dtor and `0x100020a0` `Release`: under the mutex, `line = -1`, `id = size = next =
  0`, free the payload. (`disc` and `info` are not cleared.)
- `0x100020f0` `SetParam(line, id, size, info, data, disc)`: stores, `GlobalAlloc(0, size)`, copies
  `size` bytes. With `size == 0` the allocation is empty and nothing is copied.
- `0x10002160` `AllocateData(size)`: `size` and an uninitialised `GlobalAlloc(0, size)`.
- `0x100021a0` `SetLine`, `0x100021d0` `SetID`, `0x10002200` `SetDisc`, `0x10002230` `SetInfoID`:
  field stores under the mutex (`+0`, `+4`, `+0x14`, `+0xc`).
- `0x10002260` `GetNext` (`+0x18`), `0x10002270` `GetDisc` (`+0x14`).
- Alias getters (shared code, which class applies depends on the caller):
  `0x10002280` `mov eax,[ecx+4]` = `CLIENT::GetActiveFlag` (connected), `RKC_NETWORK::GetClient`,
  `PACKET::GetID`, `CONNECTION::GetUserID`, `USERINFO::GetUserName` (really the name pointer).
  `0x10002290` `[ecx+0xc]` = `SERVER::GetConnectionCount` (slot count), `PACKET::GetInfoID`,
  `USERINFO::GetUserData`. `0x100022a0` `[ecx+0x10]` = `PACKET::GetData`,
  `CONNECTION::GetStatus`. `0x10003460` `[ecx+8]` = `SERVER_SOCKET::Get` (socket),
  `USERINFO::GetPassword`, `PACKET::GetSize`. `0x10003bf0` `[ecx]` = `SERVER::GetActiveFlag`,
  `CONNECTION::GetID`, `USERINFO::GetID`, `PACKET::GetLine`, `RKC_NETWORK::GetServer`.
  `0x10003c00` `[ecx] = arg` = `CONNECTION::SetID`, `USERINFO::SetID`.
- `0x100022b0` dtor / `0x100022c0` `Release` of `PACKETBLOCK`: under the mutex free every node
  (which frees its payload), head = 0.
- `0x10002310` `Insert(i)`: `new` node (0x1c, constructed); `i == 0` head, else after node `i - 1`
  (`Get(i - 1)`; `i` past the end dereferences null, callers never do that).
- `0x100023b0` `Get(i)` walks `i` links, null past the end. `0x100023f0` `Delete(node)`: unlink
  by pointer, free (dtor + delete), 1, or 0 if absent. `0x10002460` `Delete(i)`: head or after
  `Get(i-1)`; 0 on an empty list. `0x100024e0` `GetCount()`; `0x10002520` `GetCount(line)`
  counts nodes whose `line` matches; `0x10002560` `GetNo(node)` index or -1.

### 3.4 Server (`0x100025b0..0x10002c70`)

- `0x100025b0` ctor: `+0xc, +0x10, +0, +4` = 0, port `0x3168` at `+8`, `+0x1c4` = 0, new
  `SOCKETCOMP` (8 bytes) at `+0x14` with `+0` = this, `+0x1c8, +0x18, +0x1d4` = 0.
- `0x10002630` dtor: `Release`, delete `SOCKETCOMP` (kills the handshake threads).
- `0x10002660` `Release`: under the mutex: `TerminateThread` the accept thread, `WSACleanup` if
  `+4 == 1`, delete every connection object (their dtors close sockets and kill their threads),
  free the table, `+0xc = +0 = +4 = 0`, `+0x1d4 = 0`. It does not close the listening socket
  (leaked; `WSACleanup` invalidates it) and does not touch handshake threads (only the dtor does).
- `0x10002700` `Initialize(slots, lines, userinfoBlock, pwLen, byName, nameLen)`: mutex, `Release`
  if `+4 == 1`, `WSAStartup(0x101)` into `+0x20` (non-zero returns 0). `sockaddr_in` zeroed,
  family 2, `htons(+8)`, `htonl(0)` (INADDR_ANY). `socket(2,1,0)` into `+0x1c0` (-1:
  `WSACleanup`, return 0). `bind` (-1: `WSACleanup`, return 0). `+0x1c = 2 * lines`, `+0xc = slots`;
  `GlobalAlloc(0x40, slots * 4)` table; each slot is a new `CONNECTION` (0x28) with `+8` = server,
  `+0xc` = `+0x1c`, a socket table of -1 and a slot table 0x14 per socket, `{conn, 0, i, even ? 0 :
  1, i / 2}`. Sets `+0x1d4 = userinfoBlock`, `+0x1cc = pwLen`, `+0x1d0 = nameLen`, `+0x1d8 =
  byName`, `+4 = 1`; returns 1. No `SO_REUSEADDR`: restarting a host right after a crash can fail
  to bind (guess, Windows behaviour).
- `0x10002970` `GetConnection(id, ip*, userId)`: under the mutex, first slot whose status is
  **2** and: with `ip == null`: `id >= 0` -> `slot.id == id`; `id < 0 && userId >= 0` ->
  `slot.userId == userId`; with `ip`: all four bytes equal. Null if none.
- `0x10002a10` `GetUseConnection`: same but status `!= 0` (joining or active).
- `0x10002ac0` `GetEmptyConnection`: first slot with status 0 (null = table full = no seat).
- `0x10002b20` `GetActiveConnectionCount`: slots with status `!= 0`.
- `0x10002b70` `Start`: needs `+4`; `listen(sock, 1)` (backlog 1); on -1 `Release`, return 0;
  `CreateThread(accept loop)` into `+0x1c4` (fail: `Release`, 0); `+0 = 1`; return 1.
- `0x10002be0` `Stop`: `Release`, 1.
- `0x10002bf0` accept thread: `accept(listen, &sa, &16)` forever; each socket goes to
  `SOCKETCOMP::InsertComparisionSocket`; breaks (and exits) when `accept` returns -1.
- `0x10002c50` `GetSocketCount` (`+0x1c`); `0x10002c60` `GetConnection(i)` plain index,
  no range check; `0x10002c70` `GetUserInfoBlock` (`+0x1d4`).

### 3.5 Connection (`0x10002c80..0x10003440`)

- `0x10002c80` ctor: `+0x10 = +0x1c = +0xc = 0`, two new empty blocks into `+0x20` / `+0x24`,
  `+0 = +4 = -1`.
- `0x10002d20` dtor: `Release`, delete both blocks, free the slot table and socket table.
- `0x10002d80` `Release`: under the mutex: status 0; `TerminateThread` every started slot;
  `shutdown(2)` + `closesocket` every socket not -1 (set -1); release both queues; id and user
  id = -1. This is the host-side "kick" and the cleanup after any thread failure.
- `0x10002e50` `CreateConnectionThread(n)`: as the client's; if the handle is 0 it `Release`s the
  connection and returns 0.
- `0x10002eb0` `ConnectionThread(n)`: the client's loop on the server side (roles reversed, see
  2.8). Sender loop and receiver loop are identical to the client's; the packet queues are
  `+0x20` (send) and `+0x24` (recv); on a failed transfer it releases **this connection only**.
- `0x10003240` `SetSendPacket`: identical queue logic to the client's but on `+0x20`, and the
  serial comes from the server-wide counter (`*(server + 0x1c8)++`), so ids are unique across
  connections, not per connection.
- `0x10003360` `GetRecvPacket(line, info)`, `0x100033b0` `DeleteRecvPacket(node)`.
- `0x100033c0` `GetIP` (`+0x14`), `0x100033d0` `GetSocket(n)`, `0x100033e0` `SetStatus`,
  `0x100033f0` `SetIP` (4 bytes), `0x10003400` `SetSocket(n, s)`, `0x10003420` `SetUserID`,
  `0x10003430` / `0x10003440` the two queue getters.

### 3.6 Handshake side of the server (`0x10003450..0x10003910`)

- `0x10003450` `SERVER_SOCKET` ctor: `+0 = +4 = +0xc = 0`.
- `0x10003470` `SocketComparisionThread` (one per accepted socket; the name is the original's
  spelling). Sequence, all values through `TRANSFER::Recv`/`Send`, so each is acked:
  1. allocate a password buffer (`+0x1cc + 1`) and a name buffer (`+0x1d0 + 1`) when those
     lengths are non-zero; `getpeername` for the peer IPv4;
  2. `Recv(idx, 4)`; fail, or `idx < 0` or `idx >= socketCount`: close the socket, end;
  3. `Recv(cid, 4)`;
  4. `GetUseConnection(cid)` (any non-free slot with that id):
     - **found**: only if its status is 1 and `socket[idx] == -1`: `SetSocket(idx, sock)` and go
       to the join check; otherwise close the socket;
     - **not found**: if there is a userinfo block, authenticate (see the protocol doc, 3.3);
       then `GetEmptyConnection` (none: close). If `cid == -1` send the new connection id
       (`+0x18`) and, with a userinfo block, the user id. Then `SetStatus(1)`, `SetIP`, `SetID(+0x18)`,
       `+0x18++`, `SetSocket(idx, sock)`, `SetUserID` (login only);
  5. join check: count leading sockets that are not -1; when it reaches `socketCount` every
     slot thread is created (`CreateConnectionThread` 0..n-1, stop at the first failure) and
     status becomes 2. A failure to create a thread has already `Release`d the slot.
  Any failed step closes the socket (`closesocket`, no `shutdown`) and ends the thread.
  The mutex is taken **after** `Recv(idx)` and held to the end, including the later blocking
  `Recv`/`Send` calls, so one slow handshake blocks every other use of the DLL (including the
  game's per-tick calls) until its socket answers or dies (confirmed from the call order;
  consequence: a peer that stops talking mid-handshake freezes the host. Guess: the original
  game never hit this on a LAN).
  A `cid != -1` that is not found (stale id) falls into the new-slot path without sending an
  id: it creates a slot with a fresh id the client never learns (confirmed in the branch,
  harmless only because well-behaved clients send `-1` first).
- `0x10003870..0x10003890` `SOCKETCOMP` ctor / dtor / `Release`: dtor and `Release` terminate
  every handshake thread and free the list.
- `0x10003910` `InsertComparisionSocket(sock)`: mutex; `getpeername` (result unused); new node
  (0x10) at the list head with owner = server, socket = `sock`; `CreateThread`; on failure
  unlinks and frees the node, `shutdown(2)` + `closesocket`, returns 0.

### 3.7 `RKC_NETWORK_TRANSFER` (`0x10003a10..0x10003b40`)

The class holds no data; it is the only place that touches `recv`/`send`.

- `0x10003a30` `RecvSub(sock, buf, n)`: `n == 0` returns 1; else loop `recv(sock, buf + got, n -
  got, 0)`; 0 (peer closed) or -1 returns 0; `Sleep(1)` after **every** call (even the last);
  until `got == n`.
- `0x10003a90` `Recv`: `RecvSub`, then `SendSub(&0xFFFFFFFF, 4)` as the acknowledgement;
  returns 1 only if both worked.
- `0x10003ae0` `SendSub(sock, buf, n)`: calls `send` once; 0 or -1 returns 0 (so `n == 0` is a
  failure, since `send` returns 0). After the first call it compares the running total with the
  last return, which is equal on the first pass, so it returns 1 even when `send` took fewer
  than `n` bytes; the loop and its `Sleep(1)` are dead code for all practical purposes. A
  blocking Winsock `send` normally takes the whole buffer, so this never showed. An
  implementation must send everything.
- `0x10003b40` `Send`: `SendSub`, then `RecvSub(4)`, and returns 1 only if that word is
  `0xFFFFFFFF`. A different value fails the transfer.

### 3.8 `USERINFO` and `USERINFOBLOCK` (`0x10003b90..0x10003ea0`)

- `0x10003b90` ctor (`id = -1`, rest 0), `0x10003bb0` dtor `GlobalFree`s the password (`+8`), the
  user data (`+0xc`, so the pointer given to `SetUserData` must be a `GlobalAlloc` block) and the
  name (`+4`).
- `0x10003c10` `SetPassword`, `0x10003c80` `SetUserName`: free the old string, `GlobalAlloc(0x40,
  strlen + 1)` and copy.
- `0x10003c70` `SetUserData(ptr)`.
- `0x10003ce0` `PACKETBLOCK`/`USERINFOBLOCK` ctor: head = 0. `0x10003cf0` dtor and `0x10003ea0`
  `Release`: `Delete(0)` until it returns 0.
- `0x10003d00` `Append`: new node at the tail. `0x10003d80` `Get(i)`, `0x10003da0`
  `GetFromID(id)`, `0x10003dc0` `GetFromName(name)` (byte compare, case-sensitive),
  `0x10003e20` `Delete(i)` (0 if out of range), `0x10003e80` `GetCount`.

### 3.9 WSOCK32 ordinals (`0x10003ec0..0x10003f20`, `library`)

Plain `jmp [iat]` thunks. Ordinal to API: 1 `accept`, 2 `bind`, 3 `closesocket`, 4 `connect`, 5
`getpeername`, 8 `htonl`, 9 `htons`, 10 `inet_addr`, 13 `listen`, 16 `recv`, 19 `send`, 22
`shutdown`, 23 `socket`, 52 `gethostbyname`, 57 `gethostname`, 115 `WSAStartup`, 116
`WSACleanup`. (confirmed by the argument shapes at each call site.)

## 4. The C runtime (`0x10003f26..0x100091e6`, `library`, `crt_*`)

Visual Studio 2003 Release, statically linked, nothing of the game. Clusters:

- C++ exception handling (`0x10003f3f..0x10004e7a`, `0x10004ee1`, `0x10006dd9`, `0x10006fd9`):
  `__CxxFrameHandler`, `FindHandler`, `__TypeMatch`, `CatchIt`, `BuildCatchObject`,
  `__DestructExceptionObject`, `_CallSETranslator`, plus the EH helpers and the already-library
  `__global_unwind2`, `__local_unwind2`, `__abnormal_termination`, `__NLG_Notify1`,
  `__CallSettingFrame@12`.
- Threads and process: `crt_init_dll` (`0x10004470`), `crt_mtinit`/`crt_mtterm`/`crt_getptd`/
  `crt_freeptd` (per-thread data in a TLS slot), `crt_doexit`/`crt_cexit`/`crt_initterm`.
- Heap: `crt_free`, `crt_heap_alloc`, `crt_heap_init`/`term`, the small-block heap `crt_sbh_*`,
  `crt_calloc`, `crt_callnewh`, `_malloc`/`__nh_malloc` (already library).
- stdio and low-level I/O: `crt_sprintf`, `crt_output` (printf engine) and its helpers,
  `crt_flsbuf`, `crt_flush`, `crt_fclose`, `crt_write`, `crt_lseek`, `crt_close`, `crt_commit`,
  the handle table (`crt_ioinit`, `crt_lock_fhandle`, `crt_get_osfhandle`, `crt_free_osfhnd`).
- Startup: `crt_setargv`, `crt_setenvp`, `crt_parse_cmdline`, `crt_get_environment_strings`.
- Strings and locale: `crt_strcpy`, `crt_strcat`, `crt_strcspn`, `crt_strpbrk`, `crt_stricmp`,
  `crt_strnicmp`, `crt_tolower`, `crt_isctype`, `crt_setmbcp` and the multibyte tables,
  `crt_lcmapstringa`, `crt_getstringtypea`, `crt_wctomb`, `crt_memmove`/`crt_memcpy`.
- Errors: `crt_abort`, `crt_raise`, `crt_nmsg_write`, `crt_errno`, `crt_dosmaperr`.

The game code uses `sprintf` (`0x1000441e`) once (the dotted-quad), `strncpy` (`0x10004320`, already
library) twice in the handshake, and `operator new/delete`.

## 5. Things OpenSF must reproduce or can safely improve

Exactness for interoperability (the protocol doc has the bytes):
- The two-sockets-per-line layout and role by index parity.
- The 4-byte `0xFFFFFFFF` acknowledgement after every length word and every payload.
- The handshake order, including the connection id round trip on socket 0 only.
- The frame format, with the per-record `id`, `size`, `info`.

Behaviours that are original quirks and not wire-visible (OpenSF may fix them behind a switch):
`SendSub` partial-send bug, the mutex held through a whole handshake, no length bounds, packet
lists leaked by `SOCKETCOMP`, the listening socket not closed in `Release`, `WSACleanup` never
called by the client, and the unvalidated `gethostbyname` result in `GetIP`.
