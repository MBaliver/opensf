#include "netlink.h"
#include <stdlib.h>
#include <string.h>

enum {
    NS_C_ACK_IDX, NS_C_ACK_CID, NS_C_ID,            /* client handshake */
    NS_H_IDX, NS_H_CID, NS_H_ID_ACK,                /* host handshake */
    NS_RLEN, NS_RBODY,                              /* receive role */
    NS_S_IDLE, NS_S_ACK_LEN, NS_S_ACK_BODY,         /* send role */
    NS_DEAD
};

/* ---- queues ---- */
static void pkt_free(sf_npkt *p) {
    free(p->data);
    free(p);
}
void sf_npq_clear(sf_npq *q) {
    for (sf_npkt *p = q->head; p;) {
        sf_npkt *n = p->next;
        pkt_free(p);
        p = n;
    }
    q->head = q->tail = NULL;
    q->count = 0;
}
void sf_npq_remove(sf_npq *q, sf_npkt *p) {
    sf_npkt *prev = NULL;
    for (sf_npkt *c = q->head; c; prev = c, c = c->next) {
        if (c != p) continue;
        if (prev) prev->next = c->next; else q->head = c->next;
        if (q->tail == c) q->tail = prev;
        q->count--;
        pkt_free(c);
        return;
    }
}
sf_npkt *sf_npq_push(sf_npq *q, int line, uint32_t id, uint32_t info, const void *data, uint32_t size,
                     int32_t disc, int replace, int front) {
    sf_npkt *n = calloc(1, sizeof *n);
    if (!n) return NULL;
    n->data = malloc(size ? size : 1);
    if (!n->data) { free(n); return NULL; }
    if (size) memcpy(n->data, data, size);
    n->line = line; n->id = id; n->info = info; n->disc = disc; n->size = size;
    sf_npkt *after = NULL; /* the node the new one follows; NULL = the head */
    int placed = 0;
    if (replace == 1) {
        sf_npkt *prev = NULL;
        for (sf_npkt *c = q->head; c;) {
            sf_npkt *nx = c->next;
            if (c->line == line && c->disc == disc) {
                if (!placed) { after = prev; placed = 1; }
                if (prev) prev->next = nx; else q->head = nx;
                if (q->tail == c) q->tail = prev;
                q->count--;
                pkt_free(c);
            } else {
                prev = c;
            }
            c = nx;
        }
    }
    if (!placed) {
        if (front) after = NULL;
        else after = q->tail;
    }
    if (after) { n->next = after->next; after->next = n; } else { n->next = q->head; q->head = n; }
    if (!n->next) q->tail = n;
    q->count++;
    return n;
}
sf_npkt *sf_npq_find(const sf_npq *q, int line, int info) {
    for (sf_npkt *p = q->head; p; p = p->next)
        if (p->line == line && (info == -1 || (int)p->info == info)) return p;
    return NULL;
}

uint32_t sf_nend_send(sf_nend *e, int line, int info, const void *data, uint32_t size, int32_t disc,
                      int replace, int front) {
    uint32_t id = (*e->serial)++;
    if (e->sendq.count >= SF_NL_MAX_QUEUE) return id; /* a stuck peer: drop instead of growing without end */
    sf_npq_push(&e->sendq, line, id, (uint32_t)info, data, size, disc, replace, front);
    return id;
}

/* ---- byte buffers ---- */
static int buf_grow(uint8_t **b, size_t *cap, size_t need) {
    if (need <= *cap) return 0;
    size_t nc = *cap ? *cap : 256;
    while (nc < need) nc *= 2;
    uint8_t *nb = realloc(*b, nc);
    if (!nb) return -1;
    *b = nb;
    *cap = nc;
    return 0;
}
static void out_put(sf_nsock *s, const void *d, size_t n) {
    if (s->out_off == s->out_len) s->out_off = s->out_len = 0;
    if (buf_grow(&s->out, &s->out_cap, s->out_len + n) != 0) { s->dead = 1; return; }
    memcpy(s->out + s->out_len, d, n);
    s->out_len += n;
}
static void out_u32(sf_nsock *s, uint32_t v) {
    uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    out_put(s, b, 4);
}
static const uint8_t ACK[4] = { 0xff, 0xff, 0xff, 0xff };

static uint32_t get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void in_eat(sf_nsock *s, size_t n) {
    memmove(s->in, s->in + n, s->in_len - n);
    s->in_len -= n;
}

void sf_nsock_init(sf_nsock *s) {
    memset(s, 0, sizeof *s);
    s->index = -1;
    s->tmp_idx = s->tmp_cid = -1;
}
void sf_nsock_destroy(sf_nsock *s) {
    free(s->in); free(s->out); free(s->frame);
    memset(s, 0, sizeof *s);
}

static sf_nend *sock_end(sf_nsock *s) {
    if (s->conn) return &s->conn->e;
    if (s->client) return &s->client->e;
    return NULL;
}
static int sock_sends(const sf_nsock *s) { /* even index: host to client */
    return s->host ? (s->index % 2) == 0 : (s->index % 2) == 1;
}

static void kill_conn(sf_nconn *c) {
    for (int i = 0; i < SF_NET_SOCKS; i++) {
        if (c->sock[i]) { c->sock[i]->dead = 1; c->sock[i]->conn = NULL; c->sock[i] = NULL; }
    }
    sf_npq_clear(&c->e.sendq);
    sf_npq_clear(&c->e.recvq);
    c->status = 0;
    c->id = -1;
}
void sf_nconn_release(sf_nconn *c) { kill_conn(c); }

void sf_nclient_release(sf_nclient *c) {
    for (int i = 0; i < SF_NET_SOCKS; i++) {
        if (c->sock[i]) { c->sock[i]->dead = 1; c->sock[i]->client = NULL; c->sock[i] = NULL; }
    }
    sf_npq_clear(&c->e.sendq);
    sf_npq_clear(&c->e.recvq);
    c->established = 0;
    c->cid = -1;
    c->state = 0;
}

void sf_nsock_fail(sf_nsock *s) {
    s->dead = 1;
    s->state = NS_DEAD;
    if (s->conn) kill_conn(s->conn);
    else if (s->client) {
        sf_nclient *c = s->client;
        sf_nclient_release(c);
        c->state = 3;
    }
}

static void become_established(sf_nsock *s) {
    s->established = 1;
    s->state = sock_sends(s) ? NS_S_IDLE : NS_RLEN;
    if (s->client) {
        sf_nclient *c = s->client;
        if (++c->established == SF_NET_SOCKS) c->state = 2;
    }
}

static void host_attach(sf_nsock *s, sf_nconn *c, int idx) {
    c->sock[idx] = s;
    s->conn = c;
    s->index = idx;
    int all = 1;
    for (int i = 0; i < SF_NET_SOCKS; i++) if (!c->sock[i]) all = 0;
    if (all) c->status = 2;
}

static void host_decide(sf_nsock *s) {
    sf_nhost *h = s->host;
    int idx = s->tmp_idx;
    int32_t cid = s->tmp_cid;
    if (idx < 0 || idx >= SF_NET_SOCKS) { sf_nsock_fail(s); return; }
    if (cid != -1) {
        sf_nconn *c = NULL;
        for (int i = 0; i < SF_NL_SLOTS; i++)
            if (h->conn[i].status != 0 && h->conn[i].id == cid) c = &h->conn[i];
        /* found: it must be joining and the index free (a stale id, which the original turns into a
         * hidden new slot, is refused here) */
        if (!c || c->status != 1 || c->sock[idx]) { s->dead = 1; s->state = NS_DEAD; return; }
        host_attach(s, c, idx);
        become_established(s);
        return;
    }
    if (idx != 0) { s->dead = 1; s->state = NS_DEAD; return; } /* only socket 0 may ask for an id */
    sf_nconn *c = NULL;
    for (int i = 0; i < SF_NL_SLOTS && !c; i++)
        if (h->conn[i].status == 0) c = &h->conn[i];
    if (!c) { s->dead = 1; s->state = NS_DEAD; return; } /* no seat: closed during the handshake */
    c->status = 1;
    c->id = h->next_id++;
    memcpy(c->ip, s->ip, 4);
    host_attach(s, c, 0);
    out_u32(s, (uint32_t)c->id);
    s->state = NS_H_ID_ACK;
}

static void parse_frame(sf_nsock *s, const uint8_t *b, size_t n) {
    sf_nend *e = sock_end(s);
    if (!e) return;
    size_t pos = 0;
    while (pos < n) {
        if (n - pos < 12) { sf_nsock_fail(s); return; }
        uint32_t id = get_u32(b + pos), size = get_u32(b + pos + 4), info = get_u32(b + pos + 8);
        pos += 12;
        if (size > n - pos) { sf_nsock_fail(s); return; }
        if (e->recvq.count >= SF_NL_MAX_QUEUE) { sf_nsock_fail(s); return; } /* nobody reads */
        sf_npq_push(&e->recvq, s->index / 2, id, info, b + pos, size, -1, 0, 0);
        pos += size;
    }
}

/* Runs until the input cannot move the state on. */
static void process(sf_nsock *s) {
    for (;;) {
        if (s->dead) return;
        switch (s->state) {
        case NS_C_ACK_IDX: case NS_C_ACK_CID: case NS_S_ACK_LEN: case NS_S_ACK_BODY: case NS_H_ID_ACK:
            if (s->in_len < 4) return;
            if (memcmp(s->in, ACK, 4) != 0) { sf_nsock_fail(s); return; }
            in_eat(s, 4);
            if (s->state == NS_C_ACK_IDX) {
                out_u32(s, (uint32_t)s->client->cid);
                s->state = NS_C_ACK_CID;
            } else if (s->state == NS_C_ACK_CID) {
                if (s->index == 0) s->state = NS_C_ID;
                else become_established(s);
            } else if (s->state == NS_H_ID_ACK) {
                become_established(s);
            } else if (s->state == NS_S_ACK_LEN) {
                out_put(s, s->frame, s->frame_len);
                free(s->frame);
                s->frame = NULL;
                s->state = NS_S_ACK_BODY;
            } else {
                s->state = NS_S_IDLE;
            }
            break;
        case NS_C_ID:
            if (s->in_len < 4) return;
            s->client->cid = (int32_t)get_u32(s->in);
            in_eat(s, 4);
            out_put(s, ACK, 4);
            become_established(s);
            break;
        case NS_H_IDX:
            if (s->in_len < 4) return;
            s->tmp_idx = (int32_t)get_u32(s->in);
            in_eat(s, 4);
            out_put(s, ACK, 4);
            s->state = NS_H_CID;
            break;
        case NS_H_CID:
            if (s->in_len < 4) return;
            s->tmp_cid = (int32_t)get_u32(s->in);
            in_eat(s, 4);
            out_put(s, ACK, 4);
            host_decide(s);
            break;
        case NS_RLEN:
            if (s->in_len < 4) return;
            s->frame_len = get_u32(s->in);
            in_eat(s, 4);
            if (s->frame_len > SF_NL_MAX_FRAME) { sf_nsock_fail(s); return; }
            out_put(s, ACK, 4);
            if (s->frame_len) s->state = NS_RBODY;
            break;
        case NS_RBODY:
            if (s->in_len < s->frame_len) return;
            parse_frame(s, s->in, s->frame_len);
            if (s->dead) return;
            in_eat(s, s->frame_len);
            out_put(s, ACK, 4);
            s->state = NS_RLEN;
            break;
        case NS_S_IDLE:
            if (s->in_len) { sf_nsock_fail(s); return; } /* only acks flow toward a sender */
            return;
        default:
            return;
        }
    }
}

void sf_nsock_feed(sf_nsock *s, const void *data, size_t n) {
    if (s->dead || !n) return;
    if (buf_grow(&s->in, &s->in_cap, s->in_len + n) != 0) { sf_nsock_fail(s); return; }
    memcpy(s->in + s->in_len, data, n);
    s->in_len += n;
    process(s);
}

void sf_nsock_out(sf_nsock *s, const uint8_t **p, size_t *n) {
    *p = s->out ? s->out + s->out_off : NULL;
    *n = s->out_len - s->out_off;
}
void sf_nsock_out_done(sf_nsock *s, size_t sent) {
    s->out_off += sent;
    if (s->out_off >= s->out_len) s->out_off = s->out_len = 0;
}

void sf_nsock_pump(sf_nsock *s) {
    if (s->dead || s->state != NS_S_IDLE) return;
    sf_nend *e = sock_end(s);
    if (!e) return;
    int line = s->index / 2;
    size_t total = 0;
    for (sf_npkt *p = e->sendq.head; p; p = p->next)
        if (p->line == line) total += 12 + (size_t)p->size;
    if (!total) return;
    if (total > SF_NL_MAX_FRAME) total = SF_NL_MAX_FRAME; /* the rest goes in the next frame */
    uint8_t *body = malloc(total);
    if (!body) return;
    size_t pos = 0;
    for (sf_npkt *p = e->sendq.head; p;) {
        sf_npkt *nx = p->next;
        if (p->line == line && pos + 12 + p->size <= total) {
            uint8_t hdr[12];
            for (int k = 0; k < 4; k++) {
                hdr[k] = (uint8_t)(p->id >> (8 * k));
                hdr[4 + k] = (uint8_t)(p->size >> (8 * k));
                hdr[8 + k] = (uint8_t)(p->info >> (8 * k));
            }
            memcpy(body + pos, hdr, 12);
            if (p->size) memcpy(body + pos + 12, p->data, p->size);
            pos += 12 + p->size;
            sf_npq_remove(&e->sendq, p);
        }
        p = nx;
    }
    if (!pos) { free(body); return; }
    s->frame = body;
    s->frame_len = (uint32_t)pos;
    out_u32(s, (uint32_t)pos);
    s->state = NS_S_ACK_LEN;
}

/* ---- host ---- */
void sf_nhost_init(sf_nhost *h) {
    memset(h, 0, sizeof *h);
    for (int i = 0; i < SF_NL_SLOTS; i++) {
        h->conn[i].id = -1;
        h->conn[i].host = h;
        h->conn[i].e.serial = &h->serial;
    }
}
void sf_nhost_destroy(sf_nhost *h) {
    for (int i = 0; i < SF_NL_SLOTS; i++) kill_conn(&h->conn[i]);
}
void sf_nhost_accept(sf_nhost *h, sf_nsock *s, const uint8_t ip[4]) {
    s->host = h;
    s->state = NS_H_IDX;
    if (ip) memcpy(s->ip, ip, 4);
}
sf_nconn *sf_nhost_conn(sf_nhost *h, int i) { return i >= 0 && i < SF_NL_SLOTS ? &h->conn[i] : NULL; }
sf_nconn *sf_nhost_find(sf_nhost *h, int32_t id) {
    for (int i = 0; i < SF_NL_SLOTS; i++)
        if (h->conn[i].status == 2 && h->conn[i].id == id) return &h->conn[i];
    return NULL;
}

/* ---- client ---- */
void sf_nclient_init(sf_nclient *c) {
    memset(c, 0, sizeof *c);
    c->cid = -1;
    c->e.serial = &c->serial;
}
void sf_nclient_destroy(sf_nclient *c) { sf_nclient_release(c); }
void sf_nclient_start(sf_nclient *c) {
    sf_nclient_release(c);
    c->state = 1;
}
int sf_nclient_want(const sf_nclient *c) {
    if (c->state != 1) return -1;
    for (int i = 0; i < SF_NET_SOCKS; i++) {
        if (!c->sock[i]) return i;
        if (!c->sock[i]->established) return -1; /* the previous one is still in its handshake */
    }
    return -1;
}
void sf_nclient_attach(sf_nclient *c, int idx, sf_nsock *s) {
    c->sock[idx] = s;
    s->client = c;
    s->index = idx;
    s->state = NS_C_ACK_IDX;
    out_u32(s, (uint32_t)idx);
}
