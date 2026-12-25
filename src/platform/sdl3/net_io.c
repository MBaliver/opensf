#include "net_io.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define SOCK_BAD INVALID_SOCKET
#define sock_close closesocket
#define sock_poll WSAPoll
static void sock_nonblock(sock_t s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define SOCK_BAD (-1)
#define sock_close close
#define sock_poll poll
static void sock_nonblock(sock_t s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#endif

#define MAX_IO_SOCKS 32
#define CONNECT_TIMEOUT_MS 120000 /* the original's Connect(120000) */

typedef struct { sock_t fd; sf_nsock *s; } io_sock;

struct sf_netio {
    SDL_Mutex *mu;
    SDL_Thread *th;
    int quit;
    int mode;
    sock_t listen_fd;
    sf_nhost host;
    sf_nclient client;
    sf_nsess sess;
    io_sock socks[MAX_IO_SOCKS];
    int nsocks;
    /* client connect */
    struct sockaddr_in addr;
    uint8_t my_ip[4];       /* the host's bind address or first interface; the client's own end, once connected */
    sock_t cfd;             /* a socket still connecting */
    int cidx;
    Uint64 cstart;
    Uint64 deadline;
};

static void drop_sock(sf_netio *io, int i) {
    sock_close(io->socks[i].fd);
    sf_nsock_destroy(io->socks[i].s);
    free(io->socks[i].s);
    io->socks[i] = io->socks[--io->nsocks];
}

static void accept_all(sf_netio *io) {
    for (;;) {
        struct sockaddr_in sa;
        socklen_t len = sizeof sa;
        sock_t fd = accept(io->listen_fd, (struct sockaddr *)&sa, &len);
        if (fd == SOCK_BAD) return;
        if (io->nsocks >= MAX_IO_SOCKS) { sock_close(fd); continue; }
        sock_nonblock(fd);
        sf_nsock *s = malloc(sizeof *s);
        if (!s) { sock_close(fd); continue; }
        sf_nsock_init(s);
        uint8_t ip[4];
        memcpy(ip, &sa.sin_addr, 4);
        sf_nhost_accept(&io->host, s, ip);
        io->socks[io->nsocks++] = (io_sock){ fd, s };
    }
}

/* The client opens its sockets one at a time (non-blocking connect, polled here). */
static void client_connect_step(sf_netio *io) {
    sf_nclient *c = &io->client;
    if (io->cfd != SOCK_BAD) {
        struct pollfd p = { io->cfd, POLLOUT, 0 };
        int r = sock_poll(&p, 1, 0);
        if (r > 0) {
            int err = 0;
            socklen_t el = sizeof err;
            getsockopt(io->cfd, SOL_SOCKET, SO_ERROR, (char *)&err, &el);
            if (err || (p.revents & (POLLERR | POLLHUP))) {
                sock_close(io->cfd);
                io->cfd = SOCK_BAD;
                sf_nclient_release(c);
                c->state = 3;
                return;
            }
            sf_nsock *s = malloc(sizeof *s);
            if (!s || io->nsocks >= MAX_IO_SOCKS) { free(s); sock_close(io->cfd); io->cfd = SOCK_BAD; sf_nclient_release(c); c->state = 3; return; }
            sf_nsock_init(s);
            sf_nclient_attach(c, io->cidx, s);
            {
                struct sockaddr_in me;
                socklen_t ml = sizeof me;
                if (getsockname(io->cfd, (struct sockaddr *)&me, &ml) == 0 && me.sin_family == AF_INET)
                    memcpy(io->my_ip, &me.sin_addr, 4);
            }
            io->socks[io->nsocks++] = (io_sock){ io->cfd, s };
            io->cfd = SOCK_BAD;
        } else if (SDL_GetTicks() > io->deadline) {
            sock_close(io->cfd);
            io->cfd = SOCK_BAD;
            sf_nclient_release(c);
            c->state = 3;
        }
        return;
    }
    int want = sf_nclient_want(c);
    if (want < 0) return;
    sock_t fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == SOCK_BAD) { c->state = 3; return; }
    sock_nonblock(fd);
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
    int r = connect(fd, (struct sockaddr *)&io->addr, sizeof io->addr);
#ifdef _WIN32
    int inprog = r != 0 && WSAGetLastError() == WSAEWOULDBLOCK;
#else
    int inprog = r != 0 && errno == EINPROGRESS;
#endif
    if (r != 0 && !inprog) { sock_close(fd); sf_nclient_release(c); c->state = 3; return; }
    io->cfd = fd;
    io->cidx = want;
}

static void io_loop(sf_netio *io) {
    struct pollfd pf[MAX_IO_SOCKS + 2];
    for (;;) {
        SDL_LockMutex(io->mu);
        if (io->quit) { SDL_UnlockMutex(io->mu); return; }
        if (io->mode == SF_NS_HOST) accept_all(io);
        else client_connect_step(io);
        int n = 0;
        for (int i = 0; i < io->nsocks; i++) {
            sf_nsock *s = io->socks[i].s;
            sf_nsock_pump(s);
            const uint8_t *p;
            size_t len;
            sf_nsock_out(s, &p, &len);
            pf[n].fd = io->socks[i].fd;
            pf[n].events = (short)(POLLIN | (len ? POLLOUT : 0));
            pf[n].revents = 0;
            n++;
        }
        int nsock = n;
        if (io->mode == SF_NS_HOST) { pf[n].fd = io->listen_fd; pf[n].events = POLLIN; pf[n].revents = 0; n++; }
        SDL_UnlockMutex(io->mu);
        if (n) sock_poll(pf, (unsigned)n, 1);
        else SDL_Delay(1); /* WSAPoll does not wait on an empty list */
        SDL_LockMutex(io->mu);
        if (io->quit) { SDL_UnlockMutex(io->mu); return; }
        /* socket slots may have been compacted by nothing else: only this thread edits the array */
        for (int i = 0; i < nsock; i++) {
            sf_nsock *s = io->socks[i].s;
            if (pf[i].revents & POLLIN) {
                uint8_t buf[4096];
                int r = (int)recv(io->socks[i].fd, (char *)buf, sizeof buf, 0);
                if (r > 0) sf_nsock_feed(s, buf, (size_t)r);
                else if (r == 0) sf_nsock_fail(s);
#ifndef _WIN32
                else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) sf_nsock_fail(s);
#else
                else if (WSAGetLastError() != WSAEWOULDBLOCK) sf_nsock_fail(s);
#endif
            } else if (pf[i].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                sf_nsock_fail(s);
            }
            if (!s->dead && (pf[i].revents & POLLOUT)) {
                const uint8_t *p;
                size_t len;
                sf_nsock_out(s, &p, &len);
                if (len) {
                    int w = (int)send(io->socks[i].fd, (const char *)p, len, 0);
                    if (w > 0) sf_nsock_out_done(s, (size_t)w);
#ifndef _WIN32
                    else if (w < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) sf_nsock_fail(s);
#else
                    else if (w < 0 && WSAGetLastError() != WSAEWOULDBLOCK) sf_nsock_fail(s);
#endif
                }
            }
        }
        for (int i = io->nsocks - 1; i >= 0; i--)
            if (io->socks[i].s->dead) drop_sock(io, i);
        SDL_UnlockMutex(io->mu);
    }
}

static int io_thread(void *arg) {
    io_loop((sf_netio *)arg);
    return 0;
}

static sf_netio *io_new(int mode) {
    static int net_ready;
    if (!net_ready) {
#ifdef _WIN32
        WSADATA wd;
        WSAStartup(MAKEWORD(2, 2), &wd);
#endif
        net_ready = 1;
    }
    sf_netio *io = calloc(1, sizeof *io);
    if (!io) return NULL;
    io->mu = SDL_CreateMutex();
    io->mode = mode;
    io->listen_fd = io->cfd = SOCK_BAD;
    sf_nhost_init(&io->host);
    sf_nclient_init(&io->client);
    return io;
}

sf_netio *netio_host_start(const char *bind_ip, int port, const sf_np_player *local, char *err, size_t errsz) {
    sf_netio *io = io_new(SF_NS_HOST);
    if (!io) return NULL;
    io->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind_ip && inet_pton(AF_INET, bind_ip, &sa.sin_addr) != 1) {
        snprintf(err, errsz, "bad bind address %s", bind_ip);
        goto fail;
    }
#ifndef _WIN32 /* there it would let two hosts share the port, and a restart needs no help */
    int one = 1;
    /* the original sets no SO_REUSEADDR (and fails to restart right after a crash); a reused port is a kinder host */
    setsockopt(io->listen_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
#endif
    if (io->listen_fd == SOCK_BAD || bind(io->listen_fd, (struct sockaddr *)&sa, sizeof sa) != 0 ||
        listen(io->listen_fd, 8) != 0) {
        snprintf(err, errsz, "cannot listen on port %d", port);
        goto fail;
    }
    sock_nonblock(io->listen_fd);
    memcpy(io->my_ip, &sa.sin_addr, 4);
#ifndef _WIN32
    if (!sa.sin_addr.s_addr) { /* every interface: show the first one that is not the loopback (RKC_NETWORK_SERVER::GetIP) */
        struct ifaddrs *ifa = NULL;
        if (getifaddrs(&ifa) == 0) {
            for (struct ifaddrs *a = ifa; a; a = a->ifa_next)
                if (a->ifa_addr && a->ifa_addr->sa_family == AF_INET && !(a->ifa_flags & IFF_LOOPBACK)) {
                    memcpy(io->my_ip, &((struct sockaddr_in *)a->ifa_addr)->sin_addr, 4);
                    break;
                }
            freeifaddrs(ifa);
        }
    }
#else
    if (!sa.sin_addr.s_addr) {
        char name[256];
        struct addrinfo want = { .ai_family = AF_INET }, *ai = NULL;
        if (gethostname(name, sizeof name) == 0 && getaddrinfo(name, NULL, &want, &ai) == 0) {
            memcpy(io->my_ip, &((struct sockaddr_in *)ai->ai_addr)->sin_addr, 4);
            freeaddrinfo(ai);
        }
    }
#endif
    sf_nsess_host_init(&io->sess, &io->host, local);
    io->th = SDL_CreateThread(io_thread, "net", io);
    if (!io->th) { snprintf(err, errsz, "cannot start the network thread"); goto fail; }
    return io;
fail:
    if (io->listen_fd != SOCK_BAD) sock_close(io->listen_fd);
    SDL_DestroyMutex(io->mu);
    free(io);
    return NULL;
}

sf_netio *netio_join(const char *ip, int port, const sf_np_player *local, char *err, size_t errsz) {
    sf_netio *io = io_new(SF_NS_CLIENT);
    if (!io) return NULL;
    memset(&io->addr, 0, sizeof io->addr);
    io->addr.sin_family = AF_INET;
    io->addr.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, ip, &io->addr.sin_addr) != 1) {
        snprintf(err, errsz, "bad address %s", ip);
        SDL_DestroyMutex(io->mu);
        free(io);
        return NULL;
    }
    io->deadline = SDL_GetTicks() + CONNECT_TIMEOUT_MS;
    sf_nsess_client_init(&io->sess, &io->client, local);
    sf_nclient_start(&io->client);
    io->th = SDL_CreateThread(io_thread, "net", io);
    if (!io->th) {
        snprintf(err, errsz, "cannot start the network thread");
        SDL_DestroyMutex(io->mu);
        free(io);
        return NULL;
    }
    return io;
}

void netio_stop(sf_netio *io) {
    if (!io) return;
    SDL_LockMutex(io->mu);
    io->quit = 1;
    SDL_UnlockMutex(io->mu);
    SDL_WaitThread(io->th, NULL);
    /* the core lets go of the sockets first (it writes into them), then the platform frees them */
    sf_nsess_free(&io->sess);
    sf_nhost_destroy(&io->host);
    sf_nclient_destroy(&io->client);
    while (io->nsocks > 0) drop_sock(io, io->nsocks - 1);
    if (io->listen_fd != SOCK_BAD) sock_close(io->listen_fd);
    if (io->cfd != SOCK_BAD) sock_close(io->cfd);
    SDL_DestroyMutex(io->mu);
    free(io);
}

int netio_mode(const sf_netio *io) { return io->mode; }

void netio_tick(sf_netio *io) {
    SDL_LockMutex(io->mu);
    sf_nsess_tick(&io->sess);
    SDL_UnlockMutex(io->mu);
}
int netio_event(sf_netio *io, sf_nsev *ev) {
    SDL_LockMutex(io->mu);
    int r = sf_nsess_event(&io->sess, ev);
    SDL_UnlockMutex(io->mu);
    return r;
}
void netio_local_tick(sf_netio *io, unsigned tick, int32_t map, int32_t x, int32_t y, int facing, int move,
                      int32_t tx, int32_t ty) {
    SDL_LockMutex(io->mu);
    sf_nsess_local_tick(&io->sess, tick, map, x, y, facing, move, tx, ty);
    SDL_UnlockMutex(io->mu);
}
void netio_send_chat(sf_netio *io, int channel, const char *text) {
    SDL_LockMutex(io->mu);
    sf_nsess_send_chat(&io->sess, channel, text);
    SDL_UnlockMutex(io->mu);
}
void netio_my_ip(sf_netio *io, uint8_t ip[4]) {
    SDL_LockMutex(io->mu);
    memcpy(ip, io->my_ip, 4);
    SDL_UnlockMutex(io->mu);
}
sf_nsess *netio_lock(sf_netio *io) {
    SDL_LockMutex(io->mu);
    return &io->sess;
}
void netio_unlock(sf_netio *io) { SDL_UnlockMutex(io->mu); }
int netio_players(sf_netio *io, sf_ns_player out[SF_NET_MAX_PLAYERS], int *running) {
    SDL_LockMutex(io->mu);
    memcpy(out, io->sess.pl, sizeof io->sess.pl);
    if (running) *running = io->sess.mode == SF_NS_HOST || (io->sess.join_state == 5 && !io->sess.failed);
    int local = io->sess.local;
    SDL_UnlockMutex(io->mu);
    return local;
}
