#include "netpkt.h"
#include <string.h>

/* ---- bounded little-endian writer / reader ---- */
typedef struct { uint8_t *p; size_t cap, len; int err; } wr_t;
typedef struct { const uint8_t *p; size_t n, pos; int err; } rd_t;

static void w_raw(wr_t *w, const void *src, size_t n) {
    if (w->err || w->len + n > w->cap) { w->err = 1; return; }
    if (n) memcpy(w->p + w->len, src, n);
    w->len += n;
}
static void w_zero(wr_t *w, size_t n) {
    if (w->err || w->len + n > w->cap) { w->err = 1; return; }
    memset(w->p + w->len, 0, n);
    w->len += n;
}
static void w8(wr_t *w, unsigned v) { uint8_t b = (uint8_t)v; w_raw(w, &b, 1); }
static void w16(wr_t *w, unsigned v) { uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; w_raw(w, b, 2); }
static void w32(wr_t *w, uint32_t v) {
    uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    w_raw(w, b, 4);
}
static int w_done(const wr_t *w) { return w->err ? -1 : (int)w->len; }

static const uint8_t *r_raw(rd_t *r, size_t n) {
    if (r->err || r->pos + n > r->n) { r->err = 1; return NULL; }
    const uint8_t *q = r->p + r->pos;
    r->pos += n;
    return q;
}
static uint32_t r8(rd_t *r) { const uint8_t *q = r_raw(r, 1); return q ? q[0] : 0; }
static uint32_t r16(rd_t *r) { const uint8_t *q = r_raw(r, 2); return q ? (uint32_t)q[0] | (uint32_t)q[1] << 8 : 0; }
static uint32_t r32(rd_t *r) {
    const uint8_t *q = r_raw(r, 4);
    return q ? (uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24 : 0;
}
static int32_t ri32(rd_t *r) { return (int32_t)r32(r); }
static int r_done(const rd_t *r, int exact) { return r->err || (exact && r->pos != r->n) ? -1 : 0; }

#define W_INIT(name, buf, cap) wr_t name = { buf, cap, 0, 0 }
#define R_INIT(name, buf, n) rd_t name = { buf, n, 0, 0 }

/* ---- player record ---- */
static void w_player(wr_t *w, const sf_np_player *p) {
    w32(w, (uint32_t)p->slot); w32(w, (uint32_t)p->scenario); w32(w, (uint32_t)p->entry);
    w32(w, (uint32_t)p->serial); w32(w, (uint32_t)p->x); w32(w, (uint32_t)p->y); w32(w, (uint32_t)p->facing);
    w_raw(w, p->stat, sizeof p->stat);
    w_raw(w, p->equip, sizeof p->equip);
    for (int i = 0; i < 22; i++) w16(w, (uint16_t)p->spells[i]);
}
static void r_player(rd_t *r, sf_np_player *p) {
    p->slot = ri32(r); p->scenario = ri32(r); p->entry = ri32(r); p->serial = ri32(r);
    p->x = ri32(r); p->y = ri32(r); p->facing = ri32(r);
    const uint8_t *q = r_raw(r, sizeof p->stat);
    if (q) memcpy(p->stat, q, sizeof p->stat);
    q = r_raw(r, sizeof p->equip);
    if (q) memcpy(p->equip, q, sizeof p->equip);
    for (int i = 0; i < 22; i++) p->spells[i] = (int16_t)r16(r);
}
int sf_np_enc_player(uint8_t *buf, size_t cap, const sf_np_player *p) {
    W_INIT(w, buf, cap);
    w_player(&w, p);
    return w_done(&w);
}
int sf_np_dec_player(const uint8_t *buf, size_t n, sf_np_player *p) {
    R_INIT(r, buf, n);
    r_player(&r, p);
    return r_done(&r, 1);
}
void sf_np_player_name(const sf_np_player *p, char out[25]) {
    memcpy(out, p->stat, 24);
    out[24] = '\0';
}
void sf_np_set_name(sf_np_player *p, const char *name) {
    memset(p->stat, 0, 24);
    size_t n = strlen(name);
    memcpy(p->stat, name, n > 23 ? 23 : n); /* the game's names are at most 15; keep a NUL */
}

/* ---- equipment record ---- */
int sf_np_export_len(int slot) { return slot >= SF_NE_ACC0 ? 192 : 200; }
void sf_np_equip_empty(sf_np_equip *e, int slot) {
    memset(e, 0, sizeof *e);
    e->slot = slot;
    for (int i = 0; i < SF_NE_N; i++) e->id[i] = -1;
}
int sf_np_enc_equip(uint8_t *buf, size_t cap, const sf_np_equip *e) {
    W_INIT(w, buf, cap);
    w32(&w, (uint32_t)e->slot);
    for (int i = 0; i < SF_NE_ACC0; i++) { /* weapon, helmet, armour, shield, boots: id, 200 bytes */
        w32(&w, (uint32_t)e->id[i]);
        w_raw(&w, e->data[i], 200);
    }
    for (int i = SF_NE_ACC0; i < SF_NE_N; i++) w32(&w, (uint32_t)e->id[i]);
    for (int i = SF_NE_ACC0; i < SF_NE_N; i++) w_raw(&w, e->data[i], 192);
    int n = w_done(&w);
    return n == SF_NP_EQUIP_SZ ? n : -1;
}
int sf_np_dec_equip(const uint8_t *buf, size_t n, sf_np_equip *e) {
    R_INIT(r, buf, n);
    memset(e, 0, sizeof *e);
    e->slot = ri32(&r);
    for (int i = 0; i < SF_NE_ACC0; i++) {
        e->id[i] = ri32(&r);
        const uint8_t *q = r_raw(&r, 200);
        if (q) memcpy(e->data[i], q, 200);
    }
    for (int i = SF_NE_ACC0; i < SF_NE_N; i++) e->id[i] = ri32(&r);
    for (int i = SF_NE_ACC0; i < SF_NE_N; i++) {
        const uint8_t *q = r_raw(&r, 192);
        if (q) memcpy(e->data[i], q, 192);
    }
    return r_done(&r, 1);
}

/* ---- fixed messages ---- */
int sf_np_enc_join(uint8_t *buf, size_t cap, const sf_np_join *j) {
    W_INIT(w, buf, cap);
    w32(&w, j->a); w32(&w, j->b); w32(&w, j->c);
    w_player(&w, &j->rec);
    return w_done(&w);
}
int sf_np_dec_join(const uint8_t *buf, size_t n, sf_np_join *j) {
    R_INIT(r, buf, n);
    j->a = r32(&r); j->b = r32(&r); j->c = r32(&r);
    r_player(&r, &j->rec);
    return r_done(&r, 1);
}

int sf_np_enc_portals(uint8_t *buf, size_t cap, const sf_np_portal p[4]) {
    W_INIT(w, buf, cap);
    for (int i = 0; i < 4; i++) {
        w32(&w, (uint32_t)p[i].active); w32(&w, (uint32_t)p[i].owner); w32(&w, (uint32_t)p[i].map);
        w32(&w, (uint32_t)p[i].x); w32(&w, (uint32_t)p[i].y);
    }
    return w_done(&w);
}
int sf_np_dec_portals(const uint8_t *buf, size_t n, sf_np_portal p[4]) {
    R_INIT(r, buf, n);
    for (int i = 0; i < 4; i++) {
        p[i].active = ri32(&r); p[i].owner = ri32(&r); p[i].map = ri32(&r); p[i].x = ri32(&r); p[i].y = ri32(&r);
    }
    return r_done(&r, 1);
}

int sf_np_enc_pos(uint8_t *buf, size_t cap, const sf_np_pos *m) {
    W_INIT(w, buf, cap);
    w32(&w, (uint32_t)m->slot); w32(&w, (uint32_t)m->map); w32(&w, (uint32_t)m->serial);
    w32(&w, (uint32_t)m->x); w32(&w, (uint32_t)m->y);
    w8(&w, m->kind); w8(&w, m->companion); w8(&w, m->reset); w8(&w, (uint8_t)m->spell3);
    w16(&w, (uint16_t)m->berserker); w16(&w, (uint16_t)m->moon);
    w8(&w, m->facing); w8(&w, m->energy_shield); w8(&w, m->magic_shield); w8(&w, m->pad);
    return w_done(&w);
}
int sf_np_dec_pos(const uint8_t *buf, size_t n, sf_np_pos *m) {
    R_INIT(r, buf, n);
    m->slot = ri32(&r); m->map = ri32(&r); m->serial = ri32(&r); m->x = ri32(&r); m->y = ri32(&r);
    m->kind = (uint8_t)r8(&r); m->companion = (uint8_t)r8(&r); m->reset = (uint8_t)r8(&r);
    m->spell3 = (int8_t)r8(&r);
    m->berserker = (int16_t)r16(&r); m->moon = (int16_t)r16(&r);
    m->facing = (uint8_t)r8(&r); m->energy_shield = (uint8_t)r8(&r); m->magic_shield = (uint8_t)r8(&r);
    m->pad = (uint8_t)r8(&r);
    return r_done(&r, 1);
}

int sf_np_enc_walk(uint8_t *buf, size_t cap, const sf_np_walk *m) {
    W_INIT(w, buf, cap);
    w32(&w, (uint32_t)m->slot); w32(&w, (uint32_t)m->map); w32(&w, (uint32_t)m->serial);
    w32(&w, (uint32_t)m->kind); w32(&w, (uint32_t)m->x); w32(&w, (uint32_t)m->y);
    w8(&w, m->facing); w8(&w, m->unlock_flag); w16(&w, m->pad);
    return w_done(&w);
}
int sf_np_dec_walk(const uint8_t *buf, size_t n, sf_np_walk *m) {
    R_INIT(r, buf, n);
    m->slot = ri32(&r); m->map = ri32(&r); m->serial = ri32(&r); m->kind = ri32(&r);
    m->x = ri32(&r); m->y = ri32(&r);
    m->facing = (uint8_t)r8(&r); m->unlock_flag = (uint8_t)r8(&r); m->pad = (uint16_t)r16(&r);
    return r_done(&r, 1);
}

int sf_np_enc_chat(uint8_t *buf, size_t cap, const sf_np_chat *m) {
    size_t len = strnlen(m->text, SF_NET_CHAT_MAX);
    W_INIT(w, buf, cap);
    w32(&w, (uint32_t)m->slot); w32(&w, (uint32_t)m->channel); w32(&w, (uint32_t)m->map);
    w32(&w, (uint32_t)len);
    w8(&w, m->col_c); w8(&w, m->col_b); w8(&w, m->col_a); w8(&w, 0);
    w_raw(&w, m->text, len);
    w_zero(&w, 4); /* the NUL and three spare bytes: the original allocates strlen + 0x18 (0x4522b0) */
    return w_done(&w);
}
int sf_np_dec_chat(const uint8_t *buf, size_t n, sf_np_chat *m) {
    R_INIT(r, buf, n);
    m->slot = ri32(&r); m->channel = ri32(&r); m->map = ri32(&r);
    int32_t len = ri32(&r);
    m->col_c = (uint8_t)r8(&r); m->col_b = (uint8_t)r8(&r); m->col_a = (uint8_t)r8(&r); (void)r8(&r);
    /* the receiver (0x4189b0) drops a packet whose size is not strlen + 0x18 */
    if (r.err || len < 0 || len > SF_NET_CHAT_MAX || n != (size_t)len + 0x18) return -1;
    memcpy(m->text, buf + r.pos, (size_t)len);
    m->text[len] = '\0';
    return 0;
}

int sf_np_enc_companion(uint8_t *buf, size_t cap, const sf_np_companion *m) {
    W_INIT(w, buf, cap);
    const int32_t *v = &m->map;
    for (int i = 0; i < 8; i++) w32(&w, (uint32_t)v[i]);
    return w_done(&w);
}
int sf_np_dec_companion(const uint8_t *buf, size_t n, sf_np_companion *m) {
    R_INIT(r, buf, n);
    int32_t *v = &m->map;
    for (int i = 0; i < 8; i++) v[i] = ri32(&r);
    return r_done(&r, 1);
}

int sf_np_enc_pickup(uint8_t *buf, size_t cap, const sf_np_pickup *m) {
    W_INIT(w, buf, cap);
    w32(&w, (uint32_t)m->map); w32(&w, (uint32_t)m->drop); w32(&w, (uint32_t)m->picker);
    return w_done(&w);
}
int sf_np_dec_pickup(const uint8_t *buf, size_t n, sf_np_pickup *m) {
    R_INIT(r, buf, n);
    m->map = ri32(&r); m->drop = ri32(&r); m->picker = ri32(&r);
    return r_done(&r, 1);
}

int sf_np_export_len_cat(int category) {
    static const int len[5] = { 200, 200, 192, 0, 4 };
    return category >= 0 && category < 5 ? len[category] : -1;
}
int sf_np_enc_drop(uint8_t *buf, size_t cap, const sf_np_drop *m) {
    int el = sf_np_export_len_cat(m->category);
    if (el < 0) return -1;
    W_INIT(w, buf, cap);
    w32(&w, (uint32_t)m->map); w32(&w, (uint32_t)m->drop); w32(&w, (uint32_t)m->x); w32(&w, (uint32_t)m->y);
    w32(&w, (uint32_t)m->category); w32(&w, (uint32_t)m->item); w32(&w, (uint32_t)m->identified);
    w_raw(&w, m->exp, (size_t)el);
    w32(&w, 0); /* the original allocates 0x20 + export bytes and fills 0x1c + export: four bytes of slack at the end (interop) */
    return w_done(&w);
}
int sf_np_dec_drop(const uint8_t *buf, size_t n, sf_np_drop *m) {
    R_INIT(r, buf, n);
    m->map = ri32(&r); m->drop = ri32(&r); m->x = ri32(&r); m->y = ri32(&r);
    m->category = ri32(&r); m->item = ri32(&r); m->identified = ri32(&r);
    if (r.err) return -1;
    int el = sf_np_export_len_cat(m->category);
    if (el < 0 || (n != (size_t)SF_NP_DROP_HDR + (size_t)el && n != (size_t)SF_NP_DROP_HDR + 4 + (size_t)el)) return -1;
    m->export_len = el;
    memset(m->exp, 0, sizeof m->exp);
    memcpy(m->exp, buf + r.pos, (size_t)el);
    return 0;
}

int sf_np_enc_mapchg(uint8_t *buf, size_t cap, const sf_np_mapchg *m) {
    W_INIT(w, buf, cap);
    const int32_t *v = &m->slot;
    for (int i = 0; i < 9; i++) w32(&w, (uint32_t)v[i]);
    return w_done(&w);
}
int sf_np_dec_mapchg(const uint8_t *buf, size_t n, sf_np_mapchg *m) {
    R_INIT(r, buf, n);
    int32_t *v = &m->slot;
    for (int i = 0; i < 9; i++) v[i] = ri32(&r);
    return r_done(&r, 1);
}

int sf_np_enc_i32(uint8_t *buf, size_t cap, int32_t v) {
    W_INIT(w, buf, cap);
    w32(&w, (uint32_t)v);
    return w_done(&w);
}
int sf_np_dec_i32(const uint8_t *buf, size_t n, int32_t *v) {
    R_INIT(r, buf, n);
    *v = ri32(&r);
    return r_done(&r, 1);
}

#define DWORDS_CODEC(NAME, TYPE, FIELD, COUNT)                                              \
    int sf_np_enc_##NAME(uint8_t *buf, size_t cap, const TYPE *m) {                          \
        W_INIT(w, buf, cap);                                                                 \
        for (int i = 0; i < (COUNT); i++) w32(&w, (uint32_t)m->FIELD[i]);                    \
        return w_done(&w);                                                                   \
    }                                                                                        \
    int sf_np_dec_##NAME(const uint8_t *buf, size_t n, TYPE *m) {                            \
        R_INIT(r, buf, n);                                                                   \
        for (int i = 0; i < (COUNT); i++) m->FIELD[i] = ri32(&r);                            \
        return r_done(&r, 1);                                                                \
    }
DWORDS_CODEC(action, sf_np_action, d, 14)
DWORDS_CODEC(death, sf_np_death, d, 12)

#define STRUCT_CODEC(NAME, TYPE, COUNT)                                                      \
    int sf_np_enc_##NAME(uint8_t *buf, size_t cap, const TYPE *m) {                          \
        W_INIT(w, buf, cap);                                                                 \
        const int32_t *v = (const int32_t *)m;                                               \
        for (int i = 0; i < (COUNT); i++) w32(&w, (uint32_t)v[i]);                           \
        return w_done(&w);                                                                   \
    }                                                                                        \
    int sf_np_dec_##NAME(const uint8_t *buf, size_t n, TYPE *m) {                            \
        R_INIT(r, buf, n);                                                                   \
        int32_t *v = (int32_t *)m;                                                           \
        for (int i = 0; i < (COUNT); i++) v[i] = ri32(&r);                                   \
        return r_done(&r, 1);                                                                \
    }
STRUCT_CODEC(hurt, sf_np_hurt, 8)
STRUCT_CODEC(netflag, sf_np_netflag, 3)
STRUCT_CODEC(scriptreq, sf_np_scriptreq, 4)
STRUCT_CODEC(revive, sf_np_revive, 6)

/* ---- lists ---- */
int sf_np_enc_player_list(uint8_t *buf, size_t cap, const sf_np_player *p, int n) {
    W_INIT(w, buf, cap);
    for (int i = 0; i < n; i++) w_player(&w, &p[i]);
    return w_done(&w);
}
int sf_np_dec_player_list(const uint8_t *buf, size_t n, sf_np_player *p, int max) {
    if (n % SF_NP_PLAYER_SZ) return -1;
    int count = (int)(n / SF_NP_PLAYER_SZ);
    if (count > max) return -1;
    for (int i = 0; i < count; i++)
        if (sf_np_dec_player(buf + (size_t)i * SF_NP_PLAYER_SZ, SF_NP_PLAYER_SZ, &p[i]) != 0) return -1;
    return count;
}

/* Number of dwords per snapshot list entry and whether the list carries a leading count. */
static int snap_shape(int info, int *entry_dwords) {
    switch (info) {
    case SF_NI_SNAP_OBJ0: case SF_NI_SNAP_OBJ1: case SF_NI_SNAP_COMPANIONS:
    case SF_NI_SNAP_NETFLAGS: case SF_NI_SNAP_ELIV: *entry_dwords = 3; return 1;
    case SF_NI_SNAP_ENEMIES: *entry_dwords = 5; return 1;
    case SF_NI_SNAP_MINES: *entry_dwords = 4; return 1;
    default: return 0;
    }
}
int sf_np_enc_snaplist(uint8_t *buf, size_t cap, int info, const sf_np_snaprec *r, int n) {
    int ed;
    if (!snap_shape(info, &ed) || n < 0) return -1;
    if (n == 0) return 0; /* nothing: a packet of size 0 */
    W_INIT(w, buf, cap);
    w32(&w, (uint32_t)n);
    for (int i = 0; i < n; i++) {
        const int32_t v[5] = { r[i].a, r[i].b, r[i].c, r[i].d, r[i].e };
        for (int k = 0; k < ed; k++) w32(&w, (uint32_t)v[k]);
    }
    return w_done(&w);
}
int sf_np_dec_snaplist(const uint8_t *buf, size_t n, int info, sf_np_snaprec *r, int max) {
    int ed;
    if (!snap_shape(info, &ed)) return -1;
    if (n == 0) return 0;
    R_INIT(rd, buf, n);
    int32_t count = ri32(&rd);
    if (rd.err || count < 0 || count > max || n != 4 + (size_t)count * (size_t)ed * 4) return -1;
    for (int i = 0; i < count; i++) {
        int32_t v[5] = { 0, 0, 0, 0, 0 };
        for (int k = 0; k < ed; k++) v[k] = ri32(&rd);
        r[i] = (sf_np_snaprec){ v[0], v[1], v[2], v[3], v[4] };
    }
    return count;
}

static int item_entry_size(int info) {
    switch (info) {
    case SF_NI_SNAP_ITEM0: return 0xe0;
    case SF_NI_SNAP_ITEM1: return 0xdc;
    case SF_NI_SNAP_ITEM2: return 0xd4;
    case SF_NI_SNAP_ITEM3: return 0x10;
    case SF_NI_SNAP_ITEM4: return 0x14;
    default: return -1;
    }
}
int sf_np_enc_snapitems(uint8_t *buf, size_t cap, int info, const sf_np_snapitem *r, int n) {
    int es = item_entry_size(info);
    if (es < 0 || n < 0) return -1;
    W_INIT(w, buf, cap);
    for (int i = 0; i < n; i++) {
        const sf_np_snapitem *it = &r[i];
        w32(&w, (uint32_t)it->id);
        if (info == SF_NI_SNAP_ITEM0) w32(&w, 0); /* the second dword of kind 0 is never written */
        w32(&w, (uint32_t)it->item); w32(&w, (uint32_t)it->x); w32(&w, (uint32_t)it->y);
        if (info == SF_NI_SNAP_ITEM3) continue;
        w32(&w, (uint32_t)it->identified); /* kind 4: the count */
        if (info == SF_NI_SNAP_ITEM4) continue;
        w_raw(&w, it->exp, info == SF_NI_SNAP_ITEM2 ? 192 : 200);
    }
    return w_done(&w);
}
int sf_np_dec_snapitems(const uint8_t *buf, size_t n, int info, sf_np_snapitem *r, int max) {
    int es = item_entry_size(info);
    if (es < 0 || n % (size_t)es) return -1;
    int count = (int)(n / (size_t)es);
    if (count > max) return -1;
    R_INIT(rd, buf, n);
    for (int i = 0; i < count; i++) {
        sf_np_snapitem *it = &r[i];
        memset(it, 0, sizeof *it);
        it->id = ri32(&rd);
        if (info == SF_NI_SNAP_ITEM0) (void)ri32(&rd);
        it->item = ri32(&rd); it->x = ri32(&rd); it->y = ri32(&rd);
        if (info == SF_NI_SNAP_ITEM3) continue;
        it->identified = ri32(&rd);
        if (info == SF_NI_SNAP_ITEM4) continue;
        it->export_len = info == SF_NI_SNAP_ITEM2 ? 192 : 200;
        const uint8_t *q = r_raw(&rd, (size_t)it->export_len);
        if (q) memcpy(it->exp, q, (size_t)it->export_len);
    }
    return r_done(&rd, 1) == 0 ? count : -1;
}

int sf_np_snap_bit(int info) {
    if (info >= SF_NI_SNAP_PLAYERS && info <= SF_NI_SNAP_NETFLAGS) return 1 << (info - SF_NI_SNAP_PLAYERS);
    if (info == SF_NI_SNAP_ELIV) return 1 << 12;
    return 0;
}

int sf_np_line(int info) {
    switch (info) {
    case SF_NI_POS: case SF_NI_WALK: case SF_NI_CHAT: case SF_NI_EQUIP: case SF_NI_ACTION: case SF_NI_RECORD:
        return 1;
    case SF_NI_COMPANION: return 2;
    case SF_NI_BARRIER: return -2; /* one on each of the three lines */
    case SF_NI_SLOT: case SF_NI_JOIN: case SF_NI_PLAYER_LIST: case SF_NI_PLAYER_JOINED: case SF_NI_PLAYER_LEFT:
    case SF_NI_PORTALS: case SF_NI_ITEM_DROP: case SF_NI_ITEM_PICKUP: case SF_NI_MAPCHG: case SF_NI_HURT:
    case SF_NI_DEATH: case SF_NI_NETFLAG: case SF_NI_SCRIPT_REQ: case SF_NI_REVIVE:
        return 0;
    default:
        return (info >= SF_NI_SNAP_PLAYERS && info <= SF_NI_SNAP_NETFLAGS) || info == SF_NI_SNAP_ELIV ? 0 : -1;
    }
}

int sf_net_build_b = 1;
uint32_t sf_net_build_c = SF_NET_BUILD_C;

uint32_t sf_net_mods_hash(const char *const *key, int n) {
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) {
        uint32_t h = 2166136261u; /* FNV-1a */
        for (const char *c = key[i]; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
        sum += h;
    }
    return n > 0 && !sum ? 1 : sum;
}

int sf_net_build_scan(const uint8_t *exe, long len) {
    static const uint8_t MOV[6] = { 0xC7, 0x05, 0xBC, 0xE2, 0x48, 0x00 };
    for (long i = 0; exe && i + 10 <= len; i++)
        if (exe[i] == MOV[0] && !memcmp(exe + i, MOV, sizeof MOV))
            return exe[i + 6] < 100 && !exe[i + 7] && !exe[i + 8] && !exe[i + 9] ? exe[i + 6] : -1;
    return -1;
}
