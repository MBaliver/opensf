/* ShadowFlare network messages: byte-exact encode/decode of every packet the original sends or
 * receives (docs/re/exe-netmsg.md). Pure functions over byte buffers, C11 + libc only.
 *
 * Every integer on the wire is little-endian. `enc_*` writes into `buf` (capacity `cap`) and returns
 * the size, or -1 when it does not fit; `dec_*` reads exactly the packet's payload and returns 0, or
 * -1 when the size or a field is wrong (the original trusts everything; OpenSF checks). */
#ifndef SF_NETPKT_H
#define SF_NETPKT_H

#include <stddef.h>
#include <stdint.h>

enum {
    SF_NET_PORT = 12648,       /* 0x3168 */
    SF_NET_LINES = 3,
    SF_NET_SOCKS = 6,          /* 2 per line */
    SF_NET_MAX_PLAYERS = 4,    /* slot 0 is the host's own player */
    SF_NET_CHAT_MAX = 800,     /* the edit box limit (0x441970); not a wire limit */
};

/* The `info` field of a record. Lines: 0 state and events, 1 per-player streams, 2 companions. */
enum {
    SF_NI_SLOT = 0, SF_NI_JOIN = 1, SF_NI_PLAYER_LIST = 2, SF_NI_PLAYER_JOINED = 4, SF_NI_PLAYER_LEFT = 5,
    SF_NI_PORTALS = 6, SF_NI_POS = 7, SF_NI_WALK = 8, SF_NI_CHAT = 9, SF_NI_COMPANION = 0xa,
    SF_NI_ITEM_DROP = 0xb, SF_NI_ITEM_PICKUP = 0xc, SF_NI_EQUIP = 0xd, SF_NI_MAPCHG = 0xe,
    SF_NI_BARRIER = 0xf, SF_NI_ACTION = 0x10, SF_NI_RECORD = 0x11, SF_NI_HURT = 0x12,
    SF_NI_DEATH = 0x13, SF_NI_SNAP_PLAYERS = 0x14, SF_NI_SNAP_OBJ0 = 0x15, SF_NI_SNAP_OBJ1 = 0x16,
    SF_NI_SNAP_ITEM0 = 0x17, SF_NI_SNAP_ITEM1 = 0x18, SF_NI_SNAP_ITEM2 = 0x19, SF_NI_SNAP_ITEM3 = 0x1a,
    SF_NI_SNAP_ITEM4 = 0x1b, SF_NI_SNAP_ENEMIES = 0x1c, SF_NI_SNAP_COMPANIONS = 0x1d,
    SF_NI_SNAP_MINES = 0x1e, SF_NI_SNAP_NETFLAGS = 0x1f, SF_NI_NETFLAG = 0x21, SF_NI_SCRIPT_REQ = 0x22,
    SF_NI_SNAP_ELIV = 0x23, SF_NI_REVIVE = 0x24,
};

/* The build triple the host compares in the join request (set by 0x420c10): 2, 1, 0 in chapter 1's
 * game and 2, 4, 0 in the one with chapters 1 to 4. The middle number is the running game's. */
enum { SF_NET_BUILD_A = 2, SF_NET_BUILD_C = 0 };
extern int sf_net_build_b;
/* The third number as sent and compared: SF_NET_BUILD_C, or the hash of the hard mods this session runs with. */
extern uint32_t sf_net_build_c;
/* 0 for no key, else a non-zero number that does not depend on the keys' order. */
uint32_t sf_net_mods_hash(const char *const *key, int n);
/* The middle number out of ShadowFlare.exe: the operand of 0x420c21's mov [0x48e2bc], imm32. -1 = not found. */
int sf_net_build_scan(const uint8_t *exe, long len);

/* ---- sizes ---- */
enum {
    SF_NP_PLAYER_SZ = 0x8b8, SF_NP_STAT_SZ = 0x160, SF_NP_EQUIP_SZ = 0x710, SF_NP_JOIN_SZ = 0x8c4,
    SF_NP_PORTALS_SZ = 0x50, SF_NP_POS_SZ = 0x20, SF_NP_WALK_SZ = 0x1c, SF_NP_CHAT_HDR = 0x14,
    SF_NP_COMPANION_SZ = 0x20, SF_NP_PICKUP_SZ = 12, SF_NP_DROP_HDR = 0x1c, SF_NP_MAPCHG_SZ = 0x24,
    SF_NP_ACTION_SZ = 0x38, SF_NP_HURT_SZ = 0x20, SF_NP_DEATH_SZ = 0x30, SF_NP_NETFLAG_SZ = 12,
    SF_NP_SCRIPTREQ_SZ = 0x10, SF_NP_REVIVE_SZ = 0x18,
    SF_NP_EXPORT_MAX = 200,
};

/* ---- the player record (0x8b8): info 1 (after the triple), 2, 4, 0x11, 0x14 ---- */
typedef struct {
    int32_t slot;
    int32_t scenario;     /* +4: the map the player is on (the join: the scenario it enters) */
    int32_t entry;        /* +8: spawn id to enter at (the join writes it; stale elsewhere) */
    int32_t serial;       /* +0xc: player+0x15d8 */
    int32_t x, y;         /* +0x10, +0x14 */
    int32_t facing;       /* +0x18 */
    uint8_t stat[SF_NP_STAT_SZ];   /* +0x1c: name[24] then 82 i32 stats = the .Ssv header */
    uint8_t equip[SF_NP_EQUIP_SZ]; /* +0x17c: the equipment record, see sf_np_equip */
    int16_t spells[22];            /* +0x88c: spell levels */
} sf_np_player;

int sf_np_enc_player(uint8_t *buf, size_t cap, const sf_np_player *p);
int sf_np_dec_player(const uint8_t *buf, size_t n, sf_np_player *p);
/* The name inside the stat block (24 bytes, NUL padded) as a C string of at most 24 chars. */
void sf_np_player_name(const sf_np_player *p, char out[25]);
void sf_np_set_name(sf_np_player *p, const char *name);

/* The equipment record (info 0xd and inside the player record): dword 0 slot, then weapon, helmet,
 * body armour, shield, boots (id or -1, 200 bytes of export), four accessory ids, four 192-byte exports. */
enum { SF_NE_WEAPON, SF_NE_HELMET, SF_NE_ARMOR, SF_NE_SHIELD, SF_NE_BOOTS, SF_NE_ACC0, SF_NE_N = 9 };
typedef struct {
    int32_t slot;
    int32_t id[SF_NE_N];                 /* -1 = nothing worn */
    uint8_t data[SF_NE_N][SF_NP_EXPORT_MAX]; /* export bytes: 200 (slots 0..4) or 192 (accessories) */
} sf_np_equip;
int sf_np_export_len(int slot); /* 200 or 192 */
void sf_np_equip_empty(sf_np_equip *e, int slot);
int sf_np_enc_equip(uint8_t *buf, size_t cap, const sf_np_equip *e);   /* SF_NP_EQUIP_SZ */
int sf_np_dec_equip(const uint8_t *buf, size_t n, sf_np_equip *e);

/* ---- fixed-size messages ---- */
typedef struct { uint32_t a, b, c; sf_np_player rec; } sf_np_join;      /* info 1: 0x8c4 */
int sf_np_enc_join(uint8_t *buf, size_t cap, const sf_np_join *j);
int sf_np_dec_join(const uint8_t *buf, size_t n, sf_np_join *j);

typedef struct { int32_t active, owner, map, x, y; } sf_np_portal;      /* info 6: four of these, 0x50 */
int sf_np_enc_portals(uint8_t *buf, size_t cap, const sf_np_portal p[4]);
int sf_np_dec_portals(const uint8_t *buf, size_t n, sf_np_portal p[4]);

typedef struct {                      /* info 7, line 1, 0x20 */
    int32_t slot, map, serial, x, y;
    uint8_t kind;                     /* 0 soft (the walker goes there), 1 hard (set position) */
    uint8_t companion;                /* 1: also put the companion at (x+200, y+200) */
    uint8_t reset;                    /* 1: the serial is accepted whatever it is */
    int8_t spell3;                    /* +0x17 */
    int16_t berserker, moon;          /* +0x18, +0x1a: drains */
    uint8_t facing;                   /* +0x1c */
    uint8_t energy_shield, magic_shield; /* +0x1d, +0x1e flashes */
    uint8_t pad;
} sf_np_pos;
int sf_np_enc_pos(uint8_t *buf, size_t cap, const sf_np_pos *m);
int sf_np_dec_pos(const uint8_t *buf, size_t n, sf_np_pos *m);

typedef struct {                      /* info 8, line 1, 0x1c */
    int32_t slot, map, serial;
    int32_t kind;                     /* 0 walking toward (x, y), 1 running toward it, 2 other (x, y = position) */
    int32_t x, y;
    uint8_t facing, unlock_flag;      /* +0x18, +0x19: player+0x159c */
    uint16_t pad;
} sf_np_walk;
int sf_np_enc_walk(uint8_t *buf, size_t cap, const sf_np_walk *m);
int sf_np_dec_walk(const uint8_t *buf, size_t n, sf_np_walk *m);

typedef struct {                      /* info 9, line 1, strlen + 0x18 bytes (text at 0x14, NUL, 3 spare zero bytes) */
    int32_t slot, channel, map;       /* channel 0 say (at the feet), 1 top-left log */
    uint8_t col_c, col_b, col_a;      /* the log call's colour bytes (0x10..0x12) */
    char text[SF_NET_CHAT_MAX + 1];
} sf_np_chat;
int sf_np_enc_chat(uint8_t *buf, size_t cap, const sf_np_chat *m);
int sf_np_dec_chat(const uint8_t *buf, size_t n, sf_np_chat *m);

typedef struct {                      /* info 0xa, line 2, 0x20 */
    int32_t map, id, count, x, y, facing, hp, toggle; /* count, hp: an enemy's (0x45cd80) */
} sf_np_companion;
int sf_np_enc_companion(uint8_t *buf, size_t cap, const sf_np_companion *m);
int sf_np_dec_companion(const uint8_t *buf, size_t n, sf_np_companion *m);

typedef struct { int32_t map, drop, picker; } sf_np_pickup; /* info 0xc, 12 bytes */
int sf_np_enc_pickup(uint8_t *buf, size_t cap, const sf_np_pickup *m);
int sf_np_dec_pickup(const uint8_t *buf, size_t n, sf_np_pickup *m);

typedef struct {                      /* info 0xb: 0x1c bytes + the export of the category */
    int32_t map, drop, x, y, category, item, identified;
    int32_t export_len;               /* 200, 200, 192, 0, 4 by category */
    uint8_t exp[SF_NP_EXPORT_MAX];
} sf_np_drop;
int sf_np_export_len_cat(int category);
int sf_np_enc_drop(uint8_t *buf, size_t cap, const sf_np_drop *m);
int sf_np_dec_drop(const uint8_t *buf, size_t n, sf_np_drop *m);

typedef struct {                      /* info 0xe, line 0, 0x24 */
    int32_t slot, from_map, to_map, entry, reset, x, y, own_portal, base;
} sf_np_mapchg;
int sf_np_enc_mapchg(uint8_t *buf, size_t cap, const sf_np_mapchg *m);
int sf_np_dec_mapchg(const uint8_t *buf, size_t n, sf_np_mapchg *m);

int sf_np_enc_i32(uint8_t *buf, size_t cap, int32_t v); /* infos 0 (slot), 5 (left), 0xf (barrier line) */
int sf_np_dec_i32(const uint8_t *buf, size_t n, int32_t *v);

typedef struct { int32_t d[14]; } sf_np_action; /* info 0x10, 0x38 bytes; layout in exe-netmsg 5.2 */
int sf_np_enc_action(uint8_t *buf, size_t cap, const sf_np_action *m);
int sf_np_dec_action(const uint8_t *buf, size_t n, sf_np_action *m);

typedef struct { int32_t map, attacker, enemy, spell, damage, companion, x, y; } sf_np_hurt; /* 0x12 */
int sf_np_enc_hurt(uint8_t *buf, size_t cap, const sf_np_hurt *m);
int sf_np_dec_hurt(const uint8_t *buf, size_t n, sf_np_hurt *m);

typedef struct { int32_t d[12]; } sf_np_death; /* 0x13: [0] map, [1] kind, [2] id, ... */
int sf_np_enc_death(uint8_t *buf, size_t cap, const sf_np_death *m);
int sf_np_dec_death(const uint8_t *buf, size_t n, sf_np_death *m);

typedef struct { int32_t map, who, value; } sf_np_netflag; /* 0x21 */
int sf_np_enc_netflag(uint8_t *buf, size_t cap, const sf_np_netflag *m);
int sf_np_dec_netflag(const uint8_t *buf, size_t n, sf_np_netflag *m);

typedef struct { int32_t map, slot, kind, id; } sf_np_scriptreq; /* 0x22 */
int sf_np_enc_scriptreq(uint8_t *buf, size_t cap, const sf_np_scriptreq *m);
int sf_np_dec_scriptreq(const uint8_t *buf, size_t n, sf_np_scriptreq *m);

typedef struct { int32_t map, enemy, counter, facing, x, y; } sf_np_revive; /* 0x24 */
int sf_np_enc_revive(uint8_t *buf, size_t cap, const sf_np_revive *m);
int sf_np_dec_revive(const uint8_t *buf, size_t n, sf_np_revive *m);

/* ---- info 2 and 0x14: n player records back to back ---- */
enum { SF_NP_LIST_MAX = SF_NET_MAX_PLAYERS };
int sf_np_enc_player_list(uint8_t *buf, size_t cap, const sf_np_player *p, int n);
int sf_np_dec_player_list(const uint8_t *buf, size_t n, sf_np_player *p, int max); /* count, or -1 */

/* ---- the world snapshot parts (infos 0x15..0x1f, 0x23); a part with nothing in it is size 0 ---- */
typedef struct { int32_t a, b, c, d, e; } sf_np_snaprec; /* up to five dwords; the meaning is per part */
enum { SF_NP_SNAP_MAX = 2048 };
/* 0x15 0x16 {id,x,y} (a,b,c); 0x1c {id,revive,x,y,hp} (a..e); 0x1d {id,x,y}; 0x1e {owner,x,y,serial}
 * (a..d); 0x1f 0x23 {flag,value,spare} (a,b,c). `info` selects the shape. */
int sf_np_enc_snaplist(uint8_t *buf, size_t cap, int info, const sf_np_snaprec *r, int n);
int sf_np_dec_snaplist(const uint8_t *buf, size_t n, int info, sf_np_snaprec *r, int max); /* count or -1 */
/* Ground items: infos 0x17..0x1b. Entry sizes 0xe0, 0xdc, 0xd4, 0x10, 0x14. */
typedef struct {
    int32_t id, item, x, y, identified; /* kind 4: `identified` holds the count */
    int32_t export_len;
    uint8_t exp[SF_NP_EXPORT_MAX];
} sf_np_snapitem;
int sf_np_enc_snapitems(uint8_t *buf, size_t cap, int info, const sf_np_snapitem *r, int n);
int sf_np_dec_snapitems(const uint8_t *buf, size_t n, int info, sf_np_snapitem *r, int max);

/* The snapshot's completion mask: bit k for info 0x14 + k (k = 0..11 for 0x14..0x1f), bit 12 for 0x23. */
enum { SF_NP_SNAP_ALL = 0x1fff };
int sf_np_snap_bit(int info); /* the Game+0xa0b4 bit of an info, 0 when it is not a snapshot part */

/* The line a message travels on (the original's table), -1 when unknown. */
int sf_np_line(int info);

#endif
