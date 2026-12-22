/* A multiplayer session on top of the transport (netlink): the join sequence, the player table and the
 * per-player streams of the original (docs/re/exe-netmsg.md 5.1, 5.2, 6), without any game state: the
 * game feeds its own player in (sf_nsess_set_local, sf_nsess_local_tick) and reads the others out
 * (`pl[]`, sf_nsess_event). Host (mode 1) and client (mode 2) share this struct.
 *
 * Not thread safe by itself: the platform layer holds one lock around every call, and around the
 * transport calls that touch the same queues. */
#ifndef SF_NETSESS_H
#define SF_NETSESS_H

#include "netlink.h"

enum { SF_NS_HOST = 1, SF_NS_CLIENT = 2 };

typedef struct {
    int in_use;
    int reserved;           /* host: the slot is promised to a connection that has not sent info 1 yet */
    int32_t conn_id;        /* host: the connection of a remote player */
    sf_np_player rec;       /* the last full record (join, snapshot, info 0x11) */
    char name[25];
    int32_t map;            /* scenario number the player is on */
    int32_t serial;
    int32_t x, y, facing;   /* the last hard position (info 7 kind 1, records) */
    int32_t tx, ty;         /* the walk target */
    int32_t move;           /* 0 walking toward (tx, ty), 1 running toward it, 2 not moving */
    uint32_t updates;       /* bumped on every position or walk message: the game polls it */
    uint32_t hard_updates;  /* a position to stand on at once: records, info 7 kind 1, a map change (x, y, facing) */
    uint32_t soft_updates;  /* info 7 kind 0: a position to check the walk against (sx, sy, sfacing) */
    uint32_t walk_updates;  /* info 8 (move, tx, ty, facing) */
    int32_t sx, sy, sfacing;
    /* what the player wears (info 0xd, or the record), for drawing the equipment layers */
    sf_np_equip eq;
    int eq_ok;
    uint32_t eq_updates;
    /* the last action (info 0x10, state codes below 0x2c: 0x452bc0 / 0x41cbe0) */
    int32_t act[14];
    uint32_t act_updates;
} sf_ns_player;

enum { SF_NSE_NONE = 0, SF_NSE_JOINED, SF_NSE_LEFT, SF_NSE_READY, SF_NSE_FAILED, SF_NSE_CHAT, SF_NSE_REFUSED,
       SF_NSE_MSG,       /* a message the game applies: `info`, the sender's slot, the raw payload in `data` */
       SF_NSE_SYNCED };  /* the barrier of a map change completed (the client may run again) */
/* `data` of an SF_NSE_MSG event is heap memory the receiver owns: free it with sf_nsev_free. */
typedef struct { int kind, slot, channel; uint8_t col[3]; char text[256]; int info; uint32_t len; uint8_t *data; } sf_nsev;
void sf_nsev_free(sf_nsev *e);

enum { SF_NS_EVQ = 256 };

typedef struct {
    int mode;
    int local;              /* our slot: 0 on the host, the host's answer on a client */
    sf_ns_player pl[SF_NET_MAX_PLAYERS];
    sf_nhost *host;
    sf_nclient *client;
    int join_state;         /* client: 0 connecting, 1 wait info 0, 2 wait 2, 3 wait 6, 4 wait the snapshot, 5 running */
    int snap_mask;          /* Game+0xa0b4: the parts received; never cleared after the join (0x4190b0) */
    int barrier_bits;       /* Game+0xa0b0: one bit per line's 0xf marker; never cleared either */
    int waiting;            /* client: +0x43c == 2, a map change waits for the host's snapshot and barrier */
    sf_np_portal portals[4];
    /* host: fills one part (info 0x15..0x1f, 0x23) of the world snapshot of `map` for `slot`; returns the
     * payload size (0 = empty part, which is still sent) */
    int (*snap_cb)(void *user, int slot, int map, int info, uint8_t *buf, size_t cap);
    void *snap_user;
    sf_np_player local_rec; /* what we put in the join request and in the host's list */
    int failed;
    sf_nsev ev[SF_NS_EVQ];
    int ev_head, ev_n;
    /* the local stream's change detection (0x452e00, 0x451eb0) */
    sf_np_walk last_walk;
    int have_walk;
    /* counters for tests and diagnostics */
    unsigned dropped_infos, bad_packets;
} sf_nsess;

void sf_nsess_host_init(sf_nsess *s, sf_nhost *h, const sf_np_player *local);
void sf_nsess_client_init(sf_nsess *s, sf_nclient *c, const sf_np_player *local);
/* One game tick's network work: accept and drop players, run the join, dispatch received packets. */
void sf_nsess_tick(sf_nsess *s);
int sf_nsess_event(sf_nsess *s, sf_nsev *out); /* pops one event, 0 when none */
/* The local player's current state, for the host's player list and the info 0x11 record. */
void sf_nsess_set_local(sf_nsess *s, int32_t map, int32_t x, int32_t y, int32_t facing);
/* Called once per game tick after the player moved: sends info 7 every 90 ticks and info 8 when the
 * walk changed (or every 30 ticks). `move` as in sf_ns_player. */
void sf_nsess_local_tick(sf_nsess *s, unsigned tick, int32_t map, int32_t x, int32_t y, int facing,
                         int move, int32_t tx, int32_t ty);
void sf_nsess_send_chat(sf_nsess *s, int channel, const char *text);
void sf_nsess_free(sf_nsess *s);   /* frees the payloads of queued events */
/* The local player changed map (0x41c9a0): sends info 0xe (the host to every human, a client to the host)
 * and a client then waits for the snapshot and the barrier (sf_nsess_waiting). `same_map`: the destination
 * is the map it was on; then only the hard position goes (info 7 kind 1, replace 0). */
void sf_nsess_local_mapchange(sf_nsess *s, const sf_np_mapchg *m, int same_map, int32_t x, int32_t y, int facing);
static inline int sf_nsess_waiting(const sf_nsess *s) { return s->waiting; }
/* A message of the game's own (infos 0xa, 0xb, 0xc, 0x12, 0x13, 0x21, 0x22, 0x24 and the hard
 * position): the host sends it to `to` (a slot 1..3, or -1 = every human), a client to the host. */
void sf_nsess_send(sf_nsess *s, int to, int line, int info, const void *d, uint32_t n, int32_t disc, int replace);
/* The same for every human except `except` that is on `map` (-1 = any map). Host only. */
void sf_nsess_send_map(sf_nsess *s, int except, int map, int line, int info, const void *d, uint32_t n,
                       int32_t disc, int replace);
/* The local action (info 0x10): `a->d[3]` is the state code. Sent to the host, or to every human. */
void sf_nsess_send_action(sf_nsess *s, const sf_np_action *a, int replace);
/* The local equipment (info 0xd, disc slot + 4, replace 1) and the whole record (info 0x11). */
void sf_nsess_send_equip(sf_nsess *s, const sf_np_equip *e);
void sf_nsess_send_record(sf_nsess *s, const sf_np_player *r);
/* The game placed a remote player at its entry spawn (after the info 0xe message event). */
void sf_nsess_place_remote(sf_nsess *s, int slot, int32_t x, int32_t y, int facing);
/* The connected human players (excluding us) the host sends to; client: 1 if connected. */
int sf_nsess_peers(const sf_nsess *s);

#endif
