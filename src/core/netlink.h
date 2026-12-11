/* The original's transport (RKC_NETWORK.dll, docs/re/dll-network-protocol.md) as a sans-IO state
 * machine: no sockets, no threads, no clock. A platform layer moves bytes between real sockets and
 * `sf_nsock` (sf_nsock_feed in, sf_nsock_out_* out) and serialises every call (one lock).
 *
 * Wire: a client opens 6 TCP connections (3 lines, 2 sockets each; even index = host to client, odd =
 * client to host) in index order. Every value is moved with an acknowledged transfer (the receiver
 * answers FF FF FF FF). Data frames are `u32 length` then records {u32 id, u32 size, u32 info, payload}. */
#ifndef SF_NETLINK_H
#define SF_NETLINK_H

#include <stddef.h>
#include <stdint.h>
#include "netpkt.h"

enum {
    SF_NL_SLOTS = 3,                 /* client connections a host takes (Initialize(3, 3, ...)) */
    SF_NL_MAX_FRAME = 1 << 20,       /* OpenSF's bound; the original has none */
    SF_NL_MAX_QUEUE = 4096,          /* packets queued per direction before a peer is judged dead */
};

/* ---- packets and queues ---- */
typedef struct sf_npkt {
    struct sf_npkt *next;
    int line;
    uint32_t id;       /* the sender's serial, as received */
    uint32_t info;
    int32_t disc;      /* the replace key (local, never sent); -1 on received packets */
    uint32_t size;
    uint8_t *data;
} sf_npkt;

typedef struct { sf_npkt *head, *tail; int count; } sf_npq;

void sf_npq_clear(sf_npq *q);
/* The original's SetSendPacket: `replace` drops queued packets with the same line and disc (the new one
 * takes the first one's place); `front` queues at the head. Returns the new packet. */
sf_npkt *sf_npq_push(sf_npq *q, int line, uint32_t id, uint32_t info, const void *data, uint32_t size,
                     int32_t disc, int replace, int front);
sf_npkt *sf_npq_find(const sf_npq *q, int line, int info); /* info -1 = any; not removed */
void sf_npq_remove(sf_npq *q, sf_npkt *p);

/* One direction pair of a peer. `serial` is the counter that stamps outgoing packets. */
typedef struct { sf_npq sendq, recvq; uint32_t *serial; } sf_nend;
uint32_t sf_nend_send(sf_nend *e, int line, int info, const void *data, uint32_t size, int32_t disc,
                      int replace, int front);

/* ---- one TCP socket ---- */
typedef struct sf_nsock sf_nsock;
typedef struct sf_nhost sf_nhost;
typedef struct sf_nclient sf_nclient;

struct sf_nsock {
    int index;              /* 0..5; -1 on the host until the peer says */
    int state;              /* SF_NS_* */
    int dead;               /* set on any failure: the platform closes the descriptor and frees this */
    int established;
    sf_nhost *host;         /* set on the host side */
    sf_nclient *client;     /* set on the client side */
    struct sf_nconn *conn;  /* host side, once assigned to a slot */
    uint8_t ip[4];
    uint8_t *in; size_t in_len, in_cap;
    uint8_t *out; size_t out_len, out_off, out_cap;
    int32_t tmp_idx, tmp_cid;
    uint32_t frame_len;
    uint8_t *frame;         /* a frame body waiting for the length's ack */
    int32_t user;           /* free for the platform (its descriptor) */
};

void sf_nsock_init(sf_nsock *s);
void sf_nsock_destroy(sf_nsock *s);
/* Bytes that arrived. Runs the state machine; may produce output or kill the socket. */
void sf_nsock_feed(sf_nsock *s, const void *data, size_t n);
/* Output waiting to be sent: the platform sends `*n` bytes at `*p` and tells how many went. */
void sf_nsock_out(sf_nsock *s, const uint8_t **p, size_t *n);
void sf_nsock_out_done(sf_nsock *s, size_t sent);
/* Poll (send role, idle): start the next frame when its line has packets. Cheap. */
void sf_nsock_pump(sf_nsock *s);
/* The descriptor failed or closed. Tears down the whole connection like the original. */
void sf_nsock_fail(sf_nsock *s);

/* ---- host ---- */
typedef struct sf_nconn {
    sf_nend e;
    int status;             /* 0 free, 1 joining, 2 active */
    int32_t id;
    uint8_t ip[4];
    sf_nsock *sock[SF_NET_SOCKS];
    sf_nhost *host;
} sf_nconn;

struct sf_nhost {
    sf_nconn conn[SF_NL_SLOTS];
    int32_t next_id;        /* connection ids: a counter from 0, never reused */
    uint32_t serial;        /* one send serial for every connection */
};
void sf_nhost_init(sf_nhost *h);
void sf_nhost_destroy(sf_nhost *h);
/* A TCP connection was accepted: `s` is a fresh sf_nsock (sf_nsock_init) the platform owns. */
void sf_nhost_accept(sf_nhost *h, sf_nsock *s, const uint8_t ip[4]);
sf_nconn *sf_nhost_conn(sf_nhost *h, int i);
sf_nconn *sf_nhost_find(sf_nhost *h, int32_t id);  /* an active connection by id */
void sf_nconn_release(sf_nconn *c);                /* the kick: status 0, sockets die, queues empty */

/* ---- client ---- */
struct sf_nclient {
    sf_nend e;
    uint32_t serial;
    int32_t cid;            /* -1 until the host assigns one */
    sf_nsock *sock[SF_NET_SOCKS];
    int established;        /* sockets whose handshake finished */
    int state;              /* 0 idle, 1 connecting, 2 connected, 3 failed */
};
void sf_nclient_init(sf_nclient *c);
void sf_nclient_destroy(sf_nclient *c);
void sf_nclient_start(sf_nclient *c);
/* The next socket the platform should open and connect (it opens them one at a time), or -1 when
 * none is wanted now. */
int sf_nclient_want(const sf_nclient *c);
/* The platform connected socket `idx`: `s` (sf_nsock_init) is its state. Queues the handshake bytes. */
void sf_nclient_attach(sf_nclient *c, int idx, sf_nsock *s);
void sf_nclient_release(sf_nclient *c);

#endif
