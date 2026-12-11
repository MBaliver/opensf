/* The sockets under the network core: one I/O thread (poll) moves bytes between TCP sockets and the
 * sans-IO transport of src/core/netlink.c; the game thread takes the lock once per tick and reads the
 * session (src/core/netsess.c). See docs/net-design.md. POSIX sockets; Windows maps them in net_io.c. */
#ifndef SF_NET_IO_H
#define SF_NET_IO_H

#include "netsess.h"

typedef struct sf_netio sf_netio;

/* Host: listen on `bind_ip:port` (NULL = every interface, as the original) and play slot 0 with `local`.
 * Returns NULL and fills `err` when the port is taken (the original shows error 3 / 1 and returns to the title). */
sf_netio *netio_host_start(const char *bind_ip, int port, const sf_np_player *local, char *err, size_t errsz);
/* Client: connect to `ip:port` in the background (the original waits 120 s); progress comes as session
 * events (SF_NSE_READY or SF_NSE_FAILED). */
sf_netio *netio_join(const char *ip, int port, const sf_np_player *local, char *err, size_t errsz);
void netio_stop(sf_netio *io);

int netio_mode(const sf_netio *io); /* SF_NS_HOST or SF_NS_CLIENT */
/* One game tick: runs the session under the lock. */
void netio_tick(sf_netio *io);
int netio_event(sf_netio *io, sf_nsev *ev);
/* The local player's state and streams (see netsess.h). */
void netio_local_tick(sf_netio *io, unsigned tick, int32_t map, int32_t x, int32_t y, int facing, int move,
                      int32_t tx, int32_t ty);
void netio_send_chat(sf_netio *io, int channel, const char *text);
/* The session itself, under the lock (call netio_unlock when done): for the game's own sends and the
 * host's snapshot callback. Never call anything that blocks in between. */
sf_nsess *netio_lock(sf_netio *io);
/* The address shown in the HOST / CLIENT IP line: the host's bind address (or its first interface), the client's end. */
void netio_my_ip(sf_netio *io, uint8_t ip[4]);
void netio_unlock(sf_netio *io);
/* Copies the player table. Returns our slot (-1 while joining) and whether the session is running. */
int netio_players(sf_netio *io, sf_ns_player out[SF_NET_MAX_PLAYERS], int *running);

#endif
