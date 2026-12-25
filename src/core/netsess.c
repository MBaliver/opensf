#include "netsess.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- events ---- */
static void ev_push(sf_nsess *s, int kind, int slot) {
    if (s->ev_n >= SF_NS_EVQ) return;
    sf_nsev *e = &s->ev[(s->ev_head + s->ev_n++) % SF_NS_EVQ];
    memset(e, 0, sizeof *e);
    e->kind = kind;
    e->slot = slot;
}
int sf_nsess_event(sf_nsess *s, sf_nsev *out) {
    if (!s->ev_n) return 0;
    *out = s->ev[s->ev_head];
    s->ev[s->ev_head].data = NULL; /* the payload now belongs to the caller */
    s->ev_head = (s->ev_head + 1) % SF_NS_EVQ;
    s->ev_n--;
    return 1;
}
void sf_nsev_free(sf_nsev *e) {
    free(e->data);
    e->data = NULL;
    e->len = 0;
}
void sf_nsess_free(sf_nsess *s) {
    sf_nsev e;
    while (sf_nsess_event(s, &e)) sf_nsev_free(&e);
}
/* A message for the game: the payload is copied (the packet is freed by the queue). */
static void msg_event(sf_nsess *s, int info, int slot, const void *d, uint32_t n) {
    if (s->ev_n >= SF_NS_EVQ) { s->dropped_infos++; return; }
    ev_push(s, SF_NSE_MSG, slot);
    sf_nsev *e = &s->ev[(s->ev_head + s->ev_n - 1) % SF_NS_EVQ];
    e->info = info;
    if (n) {
        e->data = malloc(n);
        if (!e->data) { e->len = 0; return; }
        memcpy(e->data, d, n);
        e->len = n;
    }
}

/* ---- helpers ---- */
static sf_nend *peer_end(sf_nsess *s, int slot) { /* the endpoint that reaches `slot` (host side) */
    if (s->mode != SF_NS_HOST || slot <= 0 || slot >= SF_NET_MAX_PLAYERS || !s->pl[slot].in_use) return NULL;
    sf_nconn *c = sf_nhost_find(s->host, s->pl[slot].conn_id);
    return c ? &c->e : NULL;
}
static void set_record(sf_nsess *s, int slot, const sf_np_player *r) {
    sf_ns_player *p = &s->pl[slot];
    p->rec = *r;
    p->rec.slot = slot;
    sf_np_player_name(r, p->name);
    p->map = r->scenario;
    p->serial = r->serial;
    p->x = p->tx = r->x;
    p->y = p->ty = r->y;
    p->facing = r->facing;
    p->move = 2;
    p->updates++;
    p->hard_updates++;
    p->eq_ok = sf_np_dec_equip(r->equip, SF_NP_EQUIP_SZ, &p->eq) == 0;
    p->eq_updates++;
}
static void send_to_all_but(sf_nsess *s, int except, int line, int info, const void *d, uint32_t n, int32_t disc,
                            int replace) {
    for (int i = 1; i < SF_NET_MAX_PLAYERS; i++) {
        if (i == except) continue;
        sf_nend *e = peer_end(s, i);
        if (e) sf_nend_send(e, line, info, d, n, disc, replace, 0);
    }
}
int sf_nsess_peers(const sf_nsess *s) {
    int n = 0;
    if (s->mode == SF_NS_CLIENT) return s->join_state == 5;
    for (int i = 1; i < SF_NET_MAX_PLAYERS; i++)
        if (s->pl[i].in_use) n++;
    return n;
}

void sf_nsess_host_init(sf_nsess *s, sf_nhost *h, const sf_np_player *local) {
    memset(s, 0, sizeof *s);
    s->mode = SF_NS_HOST;
    s->host = h;
    s->local = 0;
    s->local_rec = *local;
    s->pl[0].in_use = 1;
    set_record(s, 0, local);
    s->join_state = 5;
}
void sf_nsess_client_init(sf_nsess *s, sf_nclient *c, const sf_np_player *local) {
    memset(s, 0, sizeof *s);
    s->mode = SF_NS_CLIENT;
    s->client = c;
    s->local = -1;
    s->local_rec = *local;
}

void sf_nsess_set_local(sf_nsess *s, int32_t map, int32_t x, int32_t y, int32_t facing) {
    s->local_rec.scenario = map;
    s->local_rec.x = x;
    s->local_rec.y = y;
    s->local_rec.facing = facing;
    if (s->local >= 0) {
        sf_ns_player *p = &s->pl[s->local];
        p->rec.scenario = map; p->rec.x = x; p->rec.y = y; p->rec.facing = facing;
        p->map = map; p->x = x; p->y = y; p->facing = facing;
    }
}

/* ---- the host's snapshot for one joiner (0x41afc0): all thirteen parts, always, in the original's order ---- */
static void send_snapshot(sf_nsess *s, int slot, sf_nend *e) {
    uint8_t buf[SF_NET_MAX_PLAYERS * SF_NP_PLAYER_SZ];
    sf_np_player recs[SF_NET_MAX_PLAYERS];
    int n = 0;
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++)
        if (i != slot && s->pl[i].in_use) {
            recs[n] = s->pl[i].rec;
            recs[n].slot = i;
            n++;
        }
    int len = sf_np_enc_player_list(buf, sizeof buf, recs, n);
    if (len >= 0) sf_nend_send(e, 0, SF_NI_SNAP_PLAYERS, buf, (uint32_t)len, -1, 0, 0);
    /* the items, then the objects, enemies, companions, mines, flags: the game fills them (snap_cb); a part
     * with nothing in it is an empty packet, the client counts parts */
    static const int order[] = { SF_NI_SNAP_ITEM0, SF_NI_SNAP_ITEM1, SF_NI_SNAP_ITEM2, SF_NI_SNAP_ITEM3,
                                 SF_NI_SNAP_ITEM4, SF_NI_SNAP_OBJ0, SF_NI_SNAP_OBJ1, SF_NI_SNAP_ENEMIES,
                                 SF_NI_SNAP_COMPANIONS, SF_NI_SNAP_MINES, SF_NI_SNAP_NETFLAGS, SF_NI_SNAP_ELIV };
    enum { PART_CAP = 1 << 16 };
    uint8_t *part = s->snap_cb ? malloc(PART_CAP) : NULL;
    for (size_t i = 0; i < sizeof order / sizeof order[0]; i++) {
        int pl = 0;
        if (part) {
            pl = s->snap_cb(s->snap_user, slot, s->pl[slot].map, order[i], part, PART_CAP);
            if (pl < 0 || pl > PART_CAP) pl = 0;
        }
        sf_nend_send(e, 0, order[i], pl ? part : NULL, (uint32_t)pl, -1, 0, 0);
    }
    free(part);
}

/* ---- host ---- */
static void host_drop(sf_nsess *s, int slot) {
    sf_ns_player *p = &s->pl[slot];
    uint8_t b[4];
    int was_in_use = p->in_use;
    memset(p, 0, sizeof *p);
    if (!was_in_use) return;
    sf_np_enc_i32(b, sizeof b, slot);
    send_to_all_but(s, slot, 0, SF_NI_PLAYER_LEFT, b, 4, -1, 0);
    ev_push(s, SF_NSE_LEFT, slot);
}

static void host_accept_and_join(sf_nsess *s) {
    sf_nhost *h = s->host;
    /* 0x41a450: players whose connection is gone leave */
    for (int i = 1; i < SF_NET_MAX_PLAYERS; i++) {
        sf_ns_player *p = &s->pl[i];
        if (!(p->in_use || p->reserved)) continue;
        sf_nconn *c = sf_nhost_find(h, p->conn_id);
        if (!c) {
            if (p->in_use) host_drop(s, i);
            else memset(p, 0, sizeof *p);
        }
    }
    /* 0x419f60 loop 1: a free slot for each new active connection */
    for (int k = 0; k < SF_NL_SLOTS; k++) {
        sf_nconn *c = sf_nhost_conn(h, k);
        if (c->status != 2) continue;
        int has = 0;
        for (int i = 1; i < SF_NET_MAX_PLAYERS; i++)
            if ((s->pl[i].in_use || s->pl[i].reserved) && s->pl[i].conn_id == c->id) has = 1;
        if (has) continue;
        int free_slot = -1;
        for (int i = 1; i < SF_NET_MAX_PLAYERS && free_slot < 0; i++)
            if (!s->pl[i].in_use && !s->pl[i].reserved) free_slot = i;
        if (free_slot < 0) { /* the original releases the connection when no slot is free */
            sf_nconn_release(c);
            ev_push(s, SF_NSE_REFUSED, -1);
            continue;
        }
        s->pl[free_slot].reserved = 1;
        s->pl[free_slot].conn_id = c->id;
        uint8_t b[4];
        sf_np_enc_i32(b, sizeof b, free_slot);
        sf_nend_send(&c->e, 0, SF_NI_SLOT, b, 4, -1, 0, 0);
    }
    /* loop 2: the join request of a reserved slot */
    for (int i = 1; i < SF_NET_MAX_PLAYERS; i++) {
        sf_ns_player *p = &s->pl[i];
        if (p->in_use || !p->reserved) continue;
        sf_nconn *c = sf_nhost_find(h, p->conn_id);
        if (!c) continue;
        sf_npkt *pk = sf_npq_find(&c->e.recvq, 0, SF_NI_JOIN);
        if (!pk) continue;
        sf_np_join *jn = malloc(sizeof *jn);
        if (!jn) continue;
        int ok = sf_np_dec_join(pk->data, pk->size, jn) == 0 && jn->a == SF_NET_BUILD_A &&
                 jn->b == (uint32_t)sf_net_build_b && jn->c == sf_net_build_c;
        sf_npq_remove(&c->e.recvq, pk);
        if (!ok) { /* a build mismatch (or garbage) releases the connection */
            free(jn);
            memset(p, 0, sizeof *p);
            sf_nconn_release(c);
            s->bad_packets++;
            ev_push(s, SF_NSE_REFUSED, i);
            break;
        }
        /* the list of everyone in use now (the joiner is not in it yet), then the portal slots */
        sf_np_player recs[SF_NET_MAX_PLAYERS];
        int n = 0;
        for (int j = 0; j < SF_NET_MAX_PLAYERS; j++)
            if (s->pl[j].in_use) { recs[n] = s->pl[j].rec; recs[n].slot = j; n++; }
        uint8_t lb[SF_NET_MAX_PLAYERS * SF_NP_PLAYER_SZ];
        int len = sf_np_enc_player_list(lb, sizeof lb, recs, n);
        if (len >= 0) sf_nend_send(&c->e, 0, SF_NI_PLAYER_LIST, lb, (uint32_t)len, -1, 0, 0);
        uint8_t pb[SF_NP_PORTALS_SZ];
        sf_np_enc_portals(pb, sizeof pb, s->portals);
        sf_nend_send(&c->e, 0, SF_NI_PORTALS, pb, SF_NP_PORTALS_SZ, -1, 0, 0);
        p->reserved = 0;
        p->in_use = 1;
        set_record(s, i, &jn->rec);
        send_snapshot(s, i, &c->e);
        /* 0x419f60: everybody else hears about the new player (the host itself uses the event) */
        uint8_t rb[SF_NP_PLAYER_SZ];
        sf_np_enc_player(rb, sizeof rb, &p->rec);
        send_to_all_but(s, i, 0, SF_NI_PLAYER_JOINED, rb, SF_NP_PLAYER_SZ, -1, 0);
        ev_push(s, SF_NSE_JOINED, i);
        free(jn);
    }
}

static void chat_event(sf_nsess *s, int slot, const sf_np_chat *m) {
    if (s->ev_n >= SF_NS_EVQ) return;
    ev_push(s, SF_NSE_CHAT, slot);
    sf_nsev *e = &s->ev[(s->ev_head + s->ev_n - 1) % SF_NS_EVQ];
    e->channel = m->channel;
    e->col[0] = m->col_a; e->col[1] = m->col_b; e->col[2] = m->col_c;
    size_t n = strnlen(m->text, sizeof e->text - 1);
    memcpy(e->text, m->text, n);
    e->text[n] = '\0';
}

static void apply_pos(sf_nsess *s, int slot, const sf_np_pos *m) {
    sf_ns_player *p = &s->pl[slot];
    if (m->map != p->map) return; /* 0x451f00: the packet's map must be the player's */
    if (m->serial != p->serial && !m->reset) return; /* a stale serial */
    if (m->kind == 0) {
        p->sx = m->x; p->sy = m->y; p->sfacing = m->facing; /* only checked against the trail (0x443490) */
        p->soft_updates++;
    } else {
        p->x = p->tx = m->x; p->y = p->ty = m->y;
        p->facing = m->facing;
        p->move = 2;
        p->hard_updates++;
    }
    if (m->reset) p->serial++;
    p->updates++;
}
static void apply_walk(sf_nsess *s, int slot, const sf_np_walk *m) {
    sf_ns_player *p = &s->pl[slot];
    if (m->map != p->map || m->serial != p->serial) return;
    p->move = m->kind;
    p->tx = m->x; p->ty = m->y;
    if (m->kind == 2) { p->x = m->x; p->y = m->y; }
    p->facing = m->facing & 7;
    p->updates++;
    p->walk_updates++;
}

/* One packet from `from` (a remote player's slot on the host, 0 = the host on a client). Returns 1 when
 * the packet was consumed. */
static int dispatch(sf_nsess *s, int from, const sf_npkt *pk) {
    int host = s->mode == SF_NS_HOST;
    switch (pk->info) {
    case SF_NI_POS: {
        sf_np_pos m;
        if (sf_np_dec_pos(pk->data, pk->size, &m) != 0) { s->bad_packets++; return 1; }
        if (host) {
            if (m.slot != from) { s->bad_packets++; return 1; } /* OpenSF: a client may only speak for itself */
            apply_pos(s, from, &m);
            send_to_all_but(s, from, 1, SF_NI_POS, pk->data, pk->size, m.slot, 1 - (int)m.kind);
        } else {
            if (m.slot < 0 || m.slot >= SF_NET_MAX_PLAYERS || m.slot == s->local || !s->pl[m.slot].in_use) return 1;
            apply_pos(s, m.slot, &m);
        }
        return 1;
    }
    case SF_NI_WALK: {
        sf_np_walk m;
        if (sf_np_dec_walk(pk->data, pk->size, &m) != 0) { s->bad_packets++; return 1; }
        if (host) {
            if (m.slot != from) { s->bad_packets++; return 1; }
            apply_walk(s, from, &m);
            send_to_all_but(s, from, 1, SF_NI_WALK, pk->data, pk->size, m.slot + 0xc, 1);
        } else {
            if (m.slot < 0 || m.slot >= SF_NET_MAX_PLAYERS || m.slot == s->local || !s->pl[m.slot].in_use) return 1;
            apply_walk(s, m.slot, &m);
        }
        return 1;
    }
    case SF_NI_CHAT: {
        sf_np_chat *m = malloc(sizeof *m);
        if (!m) return 1;
        if (sf_np_dec_chat(pk->data, pk->size, m) == 0 && m->slot >= 0 && m->slot < SF_NET_MAX_PLAYERS &&
            m->slot != s->local && (host ? m->slot == from : 1)) {
            if (host) send_to_all_but(s, from, 1, SF_NI_CHAT, pk->data, pk->size, -1, 0);
            if (m->channel != 0 || s->pl[m->slot].in_use) chat_event(s, m->slot, m);
        } else {
            s->bad_packets++;
        }
        free(m);
        return 1;
    }
    case SF_NI_EQUIP: { /* 0x41ac90 / 0x418d40: apply with 0x445430, the host relays */
        sf_np_equip *q = malloc(sizeof *q);
        if (!q) return 1;
        int ok = pk->size == SF_NP_EQUIP_SZ && sf_np_dec_equip(pk->data, pk->size, q) == 0 &&
                 q->slot >= 0 && q->slot < SF_NET_MAX_PLAYERS && s->pl[q->slot].in_use && q->slot != s->local &&
                 (!host || q->slot == from);
        if (ok) {
            sf_ns_player *p = &s->pl[q->slot];
            p->eq = *q;
            p->eq_ok = 1;
            p->eq_updates++;
            memcpy(p->rec.equip, pk->data, SF_NP_EQUIP_SZ);
            if (host) send_to_all_but(s, from, 1, SF_NI_EQUIP, pk->data, pk->size, q->slot + 4, 1);
        } else {
            s->bad_packets++;
        }
        free(q);
        return 1;
    }
    case SF_NI_RECORD: { /* 0x41c590 / 0x418d80: the record, but the receiver keeps its companion fields */
        sf_np_player *r = malloc(sizeof *r);
        if (!r) return 1;
        if (sf_np_dec_player(pk->data, pk->size, r) == 0 && r->slot >= 0 && r->slot < SF_NET_MAX_PLAYERS &&
            s->pl[r->slot].in_use && r->slot != s->local && (!host || r->slot == from)) {
            int slot = r->slot;
            memcpy(r->stat + 0x140, s->pl[slot].rec.stat + 0x140, 16); /* player +0x150..+0x15f */
            set_record(s, slot, r);
            if (host) send_to_all_but(s, from, 1, SF_NI_RECORD, pk->data, pk->size, -1, 0);
        } else {
            s->bad_packets++;
        }
        free(r);
        return 1;
    }
    case SF_NI_ACTION: {
        sf_np_action a;
        if (sf_np_dec_action(pk->data, pk->size, &a) != 0) { s->bad_packets++; return 1; }
        int sender = a.d[2], code = a.d[3];
        if (sender < 0 || sender >= SF_NET_MAX_PLAYERS || !s->pl[sender].in_use || sender == s->local ||
            (host && sender != from)) {
            s->bad_packets++;
            return 1;
        }
        if (host) /* 0x41aed0: the relay (replace for the plain states) goes before the apply */
            send_to_all_but(s, from, 1, SF_NI_ACTION, pk->data, pk->size, code < 0x2c && code != 0x16 ? sender + 8 : -1,
                            code < 0x2c && code != 0x16 ? 1 : 0);
        sf_ns_player *p = &s->pl[sender];
        if (a.d[1] != p->serial) return 1; /* 0x41cbe0: a stale serial */
        if (code == 0x16) { /* Transport: the sender's portal opens wherever the receiver is */
            s->portals[sender] = (sf_np_portal){ 1, a.d[2], a.d[0], a.d[9], a.d[10] };
            msg_event(s, SF_NI_ACTION, sender, pk->data, pk->size);
        }
        int mymap = s->local >= 0 ? s->pl[s->local].map : 0;
        if (a.d[0] != p->map || (!host && a.d[0] != mymap)) return 1; /* the host skips its own map test */
        if (code < 0x2c) {
            memcpy(p->act, a.d, sizeof p->act);
            p->act_updates++;
        } else if (code == 0x2c || code == 0x2d || code == 0x2e || code == 0x30) {
            msg_event(s, SF_NI_ACTION, sender, pk->data, pk->size);
        }
        return 1;
    }
    case SF_NI_PLAYER_JOINED: {
        sf_np_player r;
        if (host || sf_np_dec_player(pk->data, pk->size, &r) != 0) { s->bad_packets++; return 1; }
        if (r.slot < 0 || r.slot >= SF_NET_MAX_PLAYERS || r.slot == s->local) return 1;
        if (s->pl[r.slot].in_use) return 1; /* "packets for a slot already in use are ignored" */
        s->pl[r.slot].in_use = 1;
        set_record(s, r.slot, &r);
        ev_push(s, SF_NSE_JOINED, r.slot);
        return 1;
    }
    case SF_NI_PLAYER_LEFT: {
        int32_t slot;
        if (host || sf_np_dec_i32(pk->data, pk->size, &slot) != 0) { s->bad_packets++; return 1; }
        if (slot > 0 && slot < SF_NET_MAX_PLAYERS && slot != s->local && s->pl[slot].in_use) {
            memset(&s->pl[slot], 0, sizeof s->pl[slot]);
            memset(&s->portals[slot], 0, sizeof s->portals[slot]); /* 0x4201a0 */
            ev_push(s, SF_NSE_LEFT, slot);
        }
        return 1;
    }
    case SF_NI_MAPCHG: {
        sf_np_mapchg m;
        if (sf_np_dec_mapchg(pk->data, pk->size, &m) != 0) { s->bad_packets++; return 1; }
        if (m.slot < 0 || m.slot >= SF_NET_MAX_PLAYERS || !s->pl[m.slot].in_use || m.slot == s->local) return 1;
        if (host && (m.slot != from || m.from_map == m.to_map)) { s->bad_packets++; return 1; }
        if (m.entry == -1 && m.own_portal == 1) memset(&s->portals[m.slot], 0, sizeof s->portals[m.slot]); /* 0x4201a0 */
        s->pl[m.slot].map = s->pl[m.slot].rec.scenario = m.to_map;
        if (m.reset) s->pl[m.slot].serial++;
        s->pl[m.slot].updates++;
        msg_event(s, SF_NI_MAPCHG, m.slot, pk->data, pk->size); /* the game places the mover at the entry */
        if (host) {
            sf_nend *e = peer_end(s, from);
            if (e) { /* the mover gets the snapshot of its new map and a barrier marker on each line */
                send_snapshot(s, from, e);
                for (int line = 0; line < SF_NET_LINES; line++) {
                    uint8_t b[4];
                    sf_np_enc_i32(b, sizeof b, line);
                    sf_nend_send(e, line, SF_NI_BARRIER, b, 4, -1, 0, 0);
                }
            }
            send_to_all_but(s, from, 0, SF_NI_MAPCHG, pk->data, pk->size, -1, 0);
        }
        return 1;
    }
    case SF_NI_BARRIER: { /* 0x418ea0 */
        int32_t line;
        if (host || sf_np_dec_i32(pk->data, pk->size, &line) != 0 || line < 0 || line > 2) { s->bad_packets++; return 1; }
        s->barrier_bits |= 1 << line;
        if (s->waiting && s->barrier_bits == 7 && s->snap_mask == SF_NP_SNAP_ALL) {
            s->waiting = 0;
            ev_push(s, SF_NSE_SYNCED, s->local);
        }
        return 1;
    }
    case SF_NI_COMPANION: case SF_NI_ITEM_DROP: case SF_NI_ITEM_PICKUP: case SF_NI_HURT: case SF_NI_DEATH:
    case SF_NI_SCRIPT_REQ: {
        /* what the host accepts from a client and what a client accepts from the host (the dispatch tables of
         * exe-netmsg.md section 3); the game applies them (it knows the objects) and does its own relaying */
        if (host && pk->info == SF_NI_COMPANION && pk->line != 2) { s->bad_packets++; return 1; }
        msg_event(s, (int)pk->info, from, pk->data, pk->size);
        return 1;
    }
    case SF_NI_NETFLAG: case SF_NI_REVIVE:
        if (host) { s->bad_packets++; return 1; } /* host to client only */
        msg_event(s, (int)pk->info, from, pk->data, pk->size);
        return 1;
    default:
        if (sf_np_snap_bit((int)pk->info) && !host) { /* a snapshot after the join (a map change) */
            s->snap_mask |= sf_np_snap_bit((int)pk->info);
            if (pk->info == SF_NI_SNAP_PLAYERS) {
                sf_np_player *recs = malloc(sizeof(sf_np_player) * SF_NET_MAX_PLAYERS);
                int n = recs ? sf_np_dec_player_list(pk->data, pk->size, recs, SF_NET_MAX_PLAYERS) : -1;
                for (int i = 0; i < n; i++) {
                    int sl = recs[i].slot;
                    if (sl < 0 || sl >= SF_NET_MAX_PLAYERS || sl == s->local || !s->pl[sl].in_use) continue;
                    set_record(s, sl, &recs[i]);
                }
                free(recs);
            } else {
                msg_event(s, (int)pk->info, 0, pk->data, pk->size);
            }
            return 1;
        }
        s->bad_packets++;
        return 1;
    }
}

static void drain(sf_nsess *s, sf_nend *e, int from) {
    for (sf_npkt *pk = e->recvq.head; pk;) {
        sf_npkt *nx = pk->next;
        /* the join request waits for the accept loop (0x419f60: GetRecvPacket(0, 1)) */
        if (!(s->mode == SF_NS_HOST && pk->info == SF_NI_JOIN)) {
            dispatch(s, from, pk);
            sf_npq_remove(&e->recvq, pk);
        }
        pk = nx;
    }
}

/* ---- client join ---- */
static void client_tick(sf_nsess *s) {
    sf_nclient *c = s->client;
    if (c->state == 3 || (s->join_state > 0 && c->state != 2)) {
        if (!s->failed) { s->failed = 1; ev_push(s, SF_NSE_FAILED, -1); }
        return;
    }
    if (s->join_state == 0) {
        if (c->state != 2) return;
        s->join_state = 1;
    }
    sf_npkt *pk;
    if (s->join_state == 1) {
        if (!(pk = sf_npq_find(&c->e.recvq, 0, SF_NI_SLOT))) return;
        int32_t slot;
        int ok = sf_np_dec_i32(pk->data, pk->size, &slot) == 0 && slot > 0 && slot < SF_NET_MAX_PLAYERS;
        sf_npq_remove(&c->e.recvq, pk);
        if (!ok) { s->failed = 1; ev_push(s, SF_NSE_FAILED, -1); return; }
        s->local = slot;
        sf_np_join *jn = malloc(sizeof *jn);
        if (!jn) return;
        jn->a = SF_NET_BUILD_A; jn->b = (uint32_t)sf_net_build_b; jn->c = sf_net_build_c;
        jn->rec = s->local_rec;
        jn->rec.slot = slot;
        uint8_t *buf = malloc(SF_NP_JOIN_SZ);
        int len = buf ? sf_np_enc_join(buf, SF_NP_JOIN_SZ, jn) : -1;
        if (len > 0) sf_nend_send(&c->e, 0, SF_NI_JOIN, buf, (uint32_t)len, -1, 0, 0);
        free(buf);
        free(jn);
        s->pl[slot].in_use = 1;
        set_record(s, slot, &s->local_rec);
        s->pl[slot].rec.slot = slot;
        s->join_state = 2;
    }
    if (s->join_state == 2) {
        if (!(pk = sf_npq_find(&c->e.recvq, 0, SF_NI_PLAYER_LIST))) return;
        sf_np_player *recs = malloc(sizeof(sf_np_player) * SF_NET_MAX_PLAYERS);
        int n = recs ? sf_np_dec_player_list(pk->data, pk->size, recs, SF_NET_MAX_PLAYERS) : -1;
        for (int i = 0; i < n; i++) {
            int sl = recs[i].slot;
            if (sl < 0 || sl >= SF_NET_MAX_PLAYERS || sl == s->local) continue;
            s->pl[sl].in_use = 1;
            set_record(s, sl, &recs[i]);
            ev_push(s, SF_NSE_JOINED, sl);
        }
        free(recs);
        sf_npq_remove(&c->e.recvq, pk);
        if (n < 0) { s->failed = 1; ev_push(s, SF_NSE_FAILED, -1); return; }
        s->join_state = 3;
    }
    if (s->join_state == 3) {
        if (!(pk = sf_npq_find(&c->e.recvq, 0, SF_NI_PORTALS))) return;
        sf_np_dec_portals(pk->data, pk->size, s->portals);
        sf_npq_remove(&c->e.recvq, pk);
        s->join_state = 4;
    }
    if (s->join_state == 4) {
        /* 0x41d970 state 4: only the snapshot parts are taken; other packets wait for the pump */
        for (sf_npkt *q = c->e.recvq.head; q;) {
            sf_npkt *nx = q->next;
            int bit = q->line == 0 ? sf_np_snap_bit((int)q->info) : 0;
            if (bit) {
                s->snap_mask |= bit;
                if (q->info == SF_NI_SNAP_PLAYERS) {
                    sf_np_player *recs = malloc(sizeof(sf_np_player) * SF_NET_MAX_PLAYERS);
                    int n = recs ? sf_np_dec_player_list(q->data, q->size, recs, SF_NET_MAX_PLAYERS) : -1;
                    for (int i = 0; i < n; i++) {
                        int sl = recs[i].slot;
                        if (sl < 0 || sl >= SF_NET_MAX_PLAYERS || sl == s->local || !s->pl[sl].in_use) continue;
                        set_record(s, sl, &recs[i]);
                    }
                    free(recs);
                } else {
                    msg_event(s, (int)q->info, 0, q->data, q->size);
                }
                sf_npq_remove(&c->e.recvq, q);
            }
            q = nx;
        }
        if (s->snap_mask == SF_NP_SNAP_ALL) {
            s->join_state = 5;
            ev_push(s, SF_NSE_READY, s->local);
        }
    }
}

void sf_nsess_tick(sf_nsess *s) {
    if (s->mode == SF_NS_HOST) {
        host_accept_and_join(s);
        for (int i = 1; i < SF_NET_MAX_PLAYERS; i++) {
            sf_nend *e = peer_end(s, i);
            if (e) drain(s, e, i);
        }
        return;
    }
    client_tick(s);
    if (s->join_state == 5 && !s->failed) drain(s, &s->client->e, 0);
}

/* ---- the local player's streams ---- */
static void send_all(sf_nsess *s, int line, int info, const void *d, uint32_t n, int32_t disc, int replace) {
    if (s->mode == SF_NS_HOST) send_to_all_but(s, 0, line, info, d, n, disc, replace);
    else if (s->join_state == 5) sf_nend_send(&s->client->e, line, info, d, n, disc, replace, 0);
}

void sf_nsess_local_tick(sf_nsess *s, unsigned tick, int32_t map, int32_t x, int32_t y, int facing,
                         int move, int32_t tx, int32_t ty) {
    if (s->local < 0 || (s->mode == SF_NS_CLIENT && s->join_state != 5)) return;
    if (s->waiting) return; /* +0x43c == 2: the tick skips the player until the host's barrier */
    sf_ns_player *me = &s->pl[s->local];
    sf_nsess_set_local(s, map, x, y, facing);
    uint8_t b[SF_NP_POS_SZ];
    if (tick % 90 == 0) { /* the soft position, replace = 1 */
        sf_np_pos m = { s->local, map, me->serial, x, y, 0, 0, 0, 0, 0, 0, (uint8_t)facing, 0, 0, 0 };
        if (sf_np_enc_pos(b, sizeof b, &m) > 0) send_all(s, 1, SF_NI_POS, b, SF_NP_POS_SZ, s->local, 1);
    }
    sf_np_walk w = { s->local, map, me->serial, move, move == 2 ? x : tx, move == 2 ? y : ty,
                     (uint8_t)facing, 0, 0 };
    int changed = !s->have_walk || w.map != s->last_walk.map || w.kind != s->last_walk.kind || w.x != s->last_walk.x ||
                  w.y != s->last_walk.y || w.facing != s->last_walk.facing;
    if (changed || tick % 30 == 0) {
        uint8_t wb[SF_NP_WALK_SZ];
        if (sf_np_enc_walk(wb, sizeof wb, &w) > 0) send_all(s, 1, SF_NI_WALK, wb, SF_NP_WALK_SZ, s->local + 0xc, 1);
        s->last_walk = w;
        s->have_walk = 1;
    }
}

void sf_nsess_send_chat(sf_nsess *s, int channel, const char *text) {
    if (s->local < 0) return;
    sf_np_chat *m = calloc(1, sizeof *m);
    if (!m) return;
    m->slot = s->local; m->channel = channel; m->map = s->pl[s->local].map;
    m->col_c = m->col_b = m->col_a = channel == 1 ? 0xc0 : 0xe0; /* 0x4522b0 */
    snprintf(m->text, sizeof m->text, "%s", text);
    uint8_t b[SF_NET_CHAT_MAX + 0x20];
    int n = sf_np_enc_chat(b, sizeof b, m);
    if (n > 0) send_all(s, 1, SF_NI_CHAT, b, (uint32_t)n, -1, 0);
    free(m);
}

/* ---- more local sends ---- */
void sf_nsess_send(sf_nsess *s, int to, int line, int info, const void *d, uint32_t n, int32_t disc, int replace) {
    if (s->mode == SF_NS_HOST) {
        if (to < 0) send_to_all_but(s, 0, line, info, d, n, disc, replace);
        else { sf_nend *e = peer_end(s, to); if (e) sf_nend_send(e, line, info, d, n, disc, replace, 0); }
    } else if (s->join_state == 5) {
        sf_nend_send(&s->client->e, line, info, d, n, disc, replace, 0);
    }
}
void sf_nsess_send_map(sf_nsess *s, int except, int map, int line, int info, const void *d, uint32_t n,
                       int32_t disc, int replace) {
    if (s->mode != SF_NS_HOST) return;
    for (int i = 1; i < SF_NET_MAX_PLAYERS; i++) {
        if (i == except || !s->pl[i].in_use || (map >= 0 && s->pl[i].map != map)) continue;
        sf_nend *e = peer_end(s, i);
        if (e) sf_nend_send(e, line, info, d, n, disc, replace, 0);
    }
}
void sf_nsess_send_action(sf_nsess *s, const sf_np_action *a, int replace) {
    if (s->local < 0) return;
    uint8_t b[SF_NP_ACTION_SZ];
    if (sf_np_enc_action(b, sizeof b, a) < 0) return;
    int code = a->d[3];
    if (code == 0x16 && s->local < 4) s->portals[s->local] = (sf_np_portal){ 1, a->d[2], a->d[0], a->d[9], a->d[10] };
    /* 0x452bc0: disc slot + 8 and the caller's replace flag for the automatic shape; explicit blocks -1 / 0 */
    sf_nsess_send(s, -1, 1, SF_NI_ACTION, b, sizeof b, replace ? s->local + 8 : -1, replace);
}
void sf_nsess_send_equip(sf_nsess *s, const sf_np_equip *e) {
    if (s->local < 0) return;
    uint8_t b[SF_NP_EQUIP_SZ];
    sf_np_equip q = *e;
    q.slot = s->local;
    if (sf_np_enc_equip(b, sizeof b, &q) < 0) return;
    memcpy(s->pl[s->local].rec.equip, b, sizeof b);
    s->pl[s->local].eq = q;
    s->pl[s->local].eq_ok = 1;
    sf_nsess_send(s, -1, 1, SF_NI_EQUIP, b, sizeof b, s->local + 4, 1);
}
void sf_nsess_send_record(sf_nsess *s, const sf_np_player *r) {
    if (s->local < 0) return;
    sf_np_player q = *r;
    q.slot = s->local;
    uint8_t *b = malloc(SF_NP_PLAYER_SZ);
    if (!b) return;
    if (sf_np_enc_player(b, SF_NP_PLAYER_SZ, &q) == SF_NP_PLAYER_SZ) {
        s->pl[s->local].rec = q;
        sf_nsess_send(s, -1, 1, SF_NI_RECORD, b, SF_NP_PLAYER_SZ, -1, 0);
    }
    free(b);
}
void sf_nsess_local_mapchange(sf_nsess *s, const sf_np_mapchg *mc, int same_map, int32_t x, int32_t y, int facing) {
    if (s->local < 0 || (s->mode == SF_NS_CLIENT && s->join_state != 5)) return;
    sf_ns_player *me = &s->pl[s->local];
    sf_np_mapchg m = *mc;
    m.slot = s->local;
    if (m.reset) me->serial++; /* 0x426200 with the reset flag */
    if (same_map) { /* the hard position, replace 0, companion 1, reset byte = the flag */
        sf_nsess_set_local(s, mc->to_map, x, y, facing);
        sf_np_pos p = { s->local, mc->to_map, me->serial, x, y, 1, 1, (uint8_t)(m.reset != 0), 0, 0, 0, (uint8_t)facing, 0, 0, 0 };
        uint8_t b[SF_NP_POS_SZ];
        if (sf_np_enc_pos(b, sizeof b, &p) > 0) sf_nsess_send(s, -1, 1, SF_NI_POS, b, sizeof b, s->local, 0);
        s->have_walk = 0;
        return;
    }
    uint8_t b[SF_NP_MAPCHG_SZ];
    if (sf_np_enc_mapchg(b, sizeof b, &m) < 0) return;
    sf_nsess_set_local(s, mc->to_map, x, y, facing);
    sf_nsess_send(s, -1, 0, SF_NI_MAPCHG, b, sizeof b, -1, 0);
    if (m.entry == -1 && m.own_portal == 1) memset(&s->portals[s->local], 0, sizeof s->portals[s->local]);
    s->have_walk = 0;
    if (s->mode == SF_NS_CLIENT) s->waiting = 1; /* wait for the host's snapshot and the three markers */
}
void sf_nsess_place_remote(sf_nsess *s, int slot, int32_t x, int32_t y, int facing) {
    if (slot < 0 || slot >= SF_NET_MAX_PLAYERS || !s->pl[slot].in_use) return;
    sf_ns_player *p = &s->pl[slot];
    p->x = p->tx = x; p->y = p->ty = y;
    p->facing = facing;
    p->move = 2;
    p->updates++;
    p->hard_updates++;
}
