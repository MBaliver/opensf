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
    int32_t tx, ty;         /* the soft position / walk target */
    int32_t move;           /* 0 walking toward (tx, ty), 1 running toward it, 2 not moving */
    uint32_t updates;       /* bumped on every position or walk message: the game polls it */
} sf_ns_player;

enum { SF_NSE_NONE = 0, SF_NSE_JOINED, SF_NSE_LEFT, SF_NSE_READY, SF_NSE_FAILED, SF_NSE_CHAT, SF_NSE_REFUSED };
typedef struct { int kind, slot, channel; uint8_t col[3]; char text[256]; } sf_nsev;

enum { SF_NS_EVQ = 64 };

typedef struct {
    int mode;
    int local;              /* our slot: 0 on the host, the host's answer on a client */
    sf_ns_player pl[SF_NET_MAX_PLAYERS];
    sf_nhost *host;
    sf_nclient *client;
    int join_state;         /* client: 0 connecting, 1 wait info 0, 2 wait 2, 3 wait 6, 4 wait the snapshot, 5 running */
    int snap_mask;
    sf_np_portal portals[4];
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
/* The connected human players (excluding us) the host sends to; client: 1 if connected. */
int sf_nsess_peers(const sf_nsess *s);

#endif
