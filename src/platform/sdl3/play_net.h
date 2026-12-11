#ifndef SF_PLAY_NET_H
#define SF_PLAY_NET_H

#include "net_io.h"
#include "play.h"

/* What the title asked for: 0 single player (the default and the only thing that changes nothing),
 * 1 CREATE GAME (host), 2 JOIN GAME (client). Set by the ONLINE pages or by --net-host / --net-join. */
typedef struct {
    int mode;
    char ip[16];        /* the host's address, for mode 2 */
    char bind[64];      /* mode 1: the interface to listen on ("" = all, as the original) */
    int port;           /* 0 = 12648 */
} net_request;
extern net_request g_net_req;

/* The running session as the game loop sees it. */
typedef struct {
    sf_netio *io;
    int mode;
    int running;
    int local_slot;
    unsigned tick;
    /* the other players' drawing state */
    struct {
        int active;
        int32_t x, y;
        int dir, anim;
        float t;
        uint32_t seen;          /* sf_ns_player.updates last applied */
        int sex;                /* 1 male, 0 female */
    } rp[SF_NET_MAX_PLAYERS];
    char_assets ca[2];          /* Player/Female, Player/Male Animation00 (loaded on demand) */
    int ca_loaded[2];
    char gamedir[1536];
} play_net;

/* Builds the local player's record from the game state (stats, spells, the save's worn items). */
void pnet_make_record(sf_np_player *rec, const sf_game *g, const char *name, const sf_ssv *save, int map,
                      int32_t x, int32_t y, int facing);
/* Starts the session of `g_net_req` (mode 1 or 2). Returns 0 on success; `err` says why not. */
int pnet_start(play_net *n, const net_request *rq, const char *gamedir, const sf_np_player *rec,
               char *err, size_t errsz);
void pnet_stop(play_net *n);
/* Once per world tick: pumps the session, sends the local streams, moves the other players. `move` and
 * the target are the local walk (0 walking, 1 running, 2 standing). */
void pnet_tick(play_net *n, sf_game *g, int map, int32_t px, int32_t py, int pdir, int move, int32_t tx, int32_t ty);
/* Fills world->remote[] for the drawing. */
void pnet_apply(play_net *n, sf_world *w, int map);

#endif
