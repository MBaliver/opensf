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

/* The page the title shows after a failed session (DAT_00482d74, 0x420e60): 0 none, 1 "Network Connection
 * Error!" (the join failed), 2 "Network Communication Error!" (the link was lost), 3 "Network Errors have
 * occurred." (the server cannot start); it stays up for 150 title ticks (DAT_00482d78). */
extern int g_net_error;
extern int g_net_error_ticks;
extern char g_net_error_why[64]; /* a line more for the page when hard mods are on; empty = the original's page */

/* One message-log line (0x453280): age in ticks, colour, text. Newest first. */
typedef struct { int age; uint8_t col[3]; char text[200]; } nlog_line;
typedef struct { int max, fade, n; nlog_line l[29]; } nlog;

/* Another human's player, simulated here (play_actor.c). */
typedef struct net_actor net_actor;
net_actor *actor_new(sf_game *home, int slot, sf_inv *inv, const sf_np_player *rec, int32_t x, int32_t y, int dir);
void actor_free(net_actor *a);
sf_game *actor_game(net_actor *a);
void actor_tick(net_actor *a, sf_game *home, const sf_np_player *rec, const sf_caf *caf);
void actor_order(net_actor *a, const int32_t act[14]); /* a state code of info 0x10 */
void actor_stand(net_actor *a);
void actor_fall(net_actor *a);
int actor_busy(const net_actor *a);
int actor_fallen(const net_actor *a);
int actor_petrified(const net_actor *a);
void actor_draw(const net_actor *a, int *anim, int *dir, int *frame);
void actor_companion_at(net_actor *a, int32_t x, int32_t y, int dir, int passive); /* info 0xa */

/* The running session as the game loop sees it. */
typedef struct play_net {
    sf_netio *io;
    int mode;
    int running;
    int ready;                  /* a client: the join completed (SF_NSE_READY) */
    int local_slot;
    unsigned tick;
    const sf_item_bank *items;
    /* the other players' drawing state */
    struct {
        int active;
        int map;                /* the map it was last placed on */
        net_actor *actor;       /* the player simulated on this machine (play_actor.c) */
        const char_assets *ca;
        int32_t x, y;
        int dir, anim;
        float t;
        uint32_t act_seen;      /* sf_ns_player.act_updates last applied */
        uint32_t eq_seen;       /* sf_ns_player.eq_updates last applied */
        uint32_t hard_seen, soft_seen, walk_seen; /* its hard_updates, soft_updates, walk_updates last applied */
        int walking;            /* the walker runs: 1 walk, 2 run (the states 2 and 3) */
        int32_t gx, gy;         /* its goal */
        int walk_k;             /* ticks since the walk state began */
        sf_walk walk;
        int32_t trail[180][2];  /* its spots of the last 180 ticks (0x44e960) */
        unsigned trail_n;
        int two_hand;           /* the weapon's stance charts (subtype 1 or 3) */
        sf_inv *inv;            /* the worn items, for the equipment layers (only eq[] and eq_st[] are used) */
    } rp[SF_NET_MAX_PLAYERS];
    char_assets ca[2];          /* Player/Female, Player/Male Animation00 (loaded on demand) */
    int ca_loaded[2];
    char gamedir[1536];
    char names[SF_NET_MAX_PLAYERS][25]; /* the last names seen, for the logout line */
    /* the message logs of 0x4e0 (say, 4 lines, fade 50) and 0x4e4 (top left, 29 lines, fade 100) */
    nlog say[SF_NET_MAX_PLAYERS];
    nlog top;
    int banner;                 /* ticks left of the HOST / CLIENT IP line (Game+0xa760) */
    char banner_text[48];
    /* the chat edit box (RETURN, 0x441970) */
    int chat_open, chat_channel, chat_len;
    char chat_text[SF_NET_CHAT_MAX + 1];
    /* the local player, as of the last tick */
    int32_t lx, ly;
    int lmap, last_panim;
    int have_eq;
    int32_t eq_sent_id[SF_NE_N]; /* the worn item ids last seen (a change is re-sent, info 0xd) */
    int eq_wait;
    /* a map change in flight (the client's +0x43c == 2) */
    int waiting, synced_once;
    struct { int map; unsigned next; } drop_ctr[16]; /* host: per scenario, the next ground-object number (from 40000000) */
    int ndrop_ctr;
    struct { int on, map, town; int32_t x, y; int age; } rpo[4]; /* the other players' portals (info 6, 0x10 code 0x16) */
    int nparent; int parent[8][2]; /* map -> its town, cached */
    int xport_wait;             /* ticks to wait for the portal our own Transport opens before the cast goes out */
    int cs_have, cs_map, cs_dir, cs_passive; int32_t cs_x, cs_y; /* the companion position last sent (info 0xa) */
    struct { int map; sf_game *g; } fg[4]; /* host: the games of the maps only clients stand on (foreign_game) */
    int nfg;
    struct { int set; int32_t x, y; int dir, passive; } rc[SF_NET_MAX_PLAYERS]; /* the other players' companions (id 16000000 + slot): the last place told, info 0xa or the snapshot (passive -1: not told) */
    int granting;               /* the game_pickup of a pick-up the host granted */
    char mods[256];             /* the hard mods the session runs with (extras_net_start) */
    int error;                  /* the page to show on the way back to the title (g_net_error) */
    sf_game *g;
    int creating;               /* a ground object made from a message: the funnel does not send it again */
    int32_t pend_drop;          /* client: the ground object a pick-up request is out for (+0x41c) */
    int entry_pending;          /* client: the entry scripts run when the barrier completes */
    int tp_set; int32_t tp_x, tp_y; int tp_dir; /* the client's own spawn, known once the host gave the slot */
} play_net;

extern play_net *g_pnet;        /* the session when one runs (NULL in single player) */

/* What the game tells the network once per world tick. */
typedef struct {
    sf_game *g;
    int map;                    /* the scenario number */
    int32_t px, py;
    int pdir, move;             /* `move`: 0 walking, 1 running, 2 standing; the target is (tx, ty) */
    int32_t tx, ty;
    int panim, spell;           /* the player's animation (P_ANIM_*) and the spell being cast (-1 none) */
    const sf_inv *inv;          /* what is worn, for info 0xd */
    int hp;
    int32_t cast_x, cast_y;     /* the cast's target point (info 0x10 dwords 9 and 10) */
} pnet_in;

/* Builds the local player's record from the game state (stats, spells, the save's worn items). */
void pnet_make_record(sf_np_player *rec, const sf_game *g, const char *name, const sf_ssv *save, int map,
                      int32_t x, int32_t y, int facing);
/* Starts the session of `g_net_req` (mode 1 or 2). Returns 0 on success; `err` says why not. */
int pnet_start(play_net *n, const net_request *rq, const char *gamedir, const sf_np_player *rec,
               const sf_item_bank *items, sf_game *g, char *err, size_t errsz);
void pnet_stop(play_net *n);
/* Once per world tick: pumps the session, sends the local streams, moves the other players, applies what the
 * network says. Returns 0, or the error page (1..3) when the session is lost and the game must go back to
 * the title. */
int pnet_tick(play_net *n, const pnet_in *in);
/* Fills world->remote[] for the drawing. */
void pnet_apply(play_net *n, sf_world *w, int map);
/* The log lines, the say lines over the heads, the IP banner and the chat box. `cam_*`: the camera. */
void pnet_draw(play_net *n, sf_surface *s, int cam_x, int cam_y);
/* The chat box: RETURN opens it (when `can_open`), then text, BACKSPACE, RETURN sends, ESC closes. Returns 1
 * when the event was used. */
int pnet_event(play_net *n, const SDL_Event *ev, SDL_Window *win, int can_open);
/* The local player moved to another map (the game already loaded it): info 0xe, or the hard position when
 * `to_map` is the map it was on (0x41c9a0). */
void pnet_map_changed(play_net *n, int from_map, int to_map, int entry, int reset, int spot, int32_t sx, int32_t sy,
                      int own_portal, int base, int32_t px, int32_t py, int pdir);
/* Whether the client waits for the host's snapshot and barrier after a map change (+0x43c == 2). */
int pnet_waiting(const play_net *n);
/* Host: the local player is about to enter `target`; if clients are there, their map is kept for it to take. */
void pnet_release_map(const char *target);

/* ---- the host-authoritative parts (play_net.c, called from the game's tick) ---- */
int pnet_enemy_id(const sf_game *g, const enemy_t *e);  /* the wire id of an enemy, 0 if it has none */
void pnet_enemy_hurt(sf_game *g, enemy_t *e, int dmg, int spell, int by_partner); /* a local hit landed */
void pnet_enemy_died(sf_game *g, enemy_t *e);           /* host: the enemy dies (info 0x13) */
void pnet_drop_created(sf_world *w, int slot);          /* a drop was made (host: id and 0xb; client: 0xb) */
int pnet_pickup_request(sf_game *g, drop_t *d);         /* client: 1 when the request went out (do not take it now) */
void pnet_picked_up(sf_game *g, drop_t *d);             /* host: it took the drop itself (info 0xc) */
void pnet_script_request(int kind, int id);
void pnet_net_flag(sf_game *g, int32_t id, int32_t value);  /* host: the script stored a NET flag (info 0x21) */
void pnet_enemy_revived(sf_game *g, enemy_t *e, int32_t x, int32_t y, int32_t dir); /* host: RESSURECT (info 0x24) */
enemy_t *pnet_find_enemy(sf_game *g, int32_t id);
/* What the local player does, told to the other machines (info 0x10): the state begun, his mines (0x2c, 0x2d), his companion's
 * orders (0x2e), Increased-Power (0x30); and his companion knocked out (info 0x13). */
void pnet_state(const sf_game *g, int code, int dir, double aim, int enemy, int32_t cx, int32_t cy, int32_t x, int32_t y);
void pnet_mine(const sf_game *g, int code, int serial, int32_t x, int32_t y);
void pnet_companion_order(const sf_game *g, int code);
void pnet_power(void);
void pnet_companion_down(const sf_game *g);
void pnet_chat_send(play_net *n, const char *text, int channel); /* the chat box's line: 0 say, 1 log */             /* client: ROUTINNET (kind 6) or a [CHECKNET] click (0) */

#endif
