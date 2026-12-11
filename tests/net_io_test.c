/* Two network sessions over real localhost sockets in one process: join, positions, chat, leave.
 * Binds 127.0.0.1 only. Needs SDL3 (threads) but opens no window. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net_io.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static sf_np_player rec(const char *name, int map, int x, int y) {
    sf_np_player r;
    memset(&r, 0, sizeof r);
    sf_np_set_name(&r, name);
    r.scenario = map; r.x = x; r.y = y;
    sf_np_equip eq;
    sf_np_equip_empty(&eq, 0);
    sf_np_enc_equip(r.equip, sizeof r.equip, &eq);
    return r;
}

int main(int argc, char **argv) {
    int port = argc > 1 ? atoi(argv[1]) : 12648;
    char err[128] = "";
    sf_np_player hr = rec("Host", 1, 100, 200), cr = rec("Guest", 1, 300, 400);
    sf_netio *h = netio_host_start("127.0.0.1", port, &hr, err, sizeof err);
    CHECK(h);
    if (!h) { fprintf(stderr, "%s\n", err); return 1; }
    sf_netio *c = netio_join("127.0.0.1", port, &cr, err, sizeof err);
    CHECK(c);
    int hready = 0, cready = 0;
    for (unsigned t = 1; t < 400 && !(hready && cready); t++) {
        netio_tick(h);
        netio_tick(c);
        sf_nsev e;
        while (netio_event(h, &e)) if (e.kind == SF_NSE_JOINED) hready = 1;
        while (netio_event(c, &e)) if (e.kind == SF_NSE_READY) cready = 1;
        SDL_Delay(10);
    }
    CHECK(hready && cready);
    sf_ns_player pl[SF_NET_MAX_PLAYERS];
    int running;
    int slot = netio_players(c, pl, &running);
    CHECK(slot == 1 && running && pl[0].in_use && !strcmp(pl[0].name, "Host") && pl[0].x == 100);
    /* the guest walks; the host sees the target */
    int seen = 0;
    for (unsigned t = 1; t < 300 && !seen; t++) {
        netio_local_tick(c, t, 1, 300 + (int)t, 400, 3, 1, 900, 800);
        netio_local_tick(h, t, 1, 100, 200, 0, 2, 100, 200);
        netio_tick(h);
        netio_tick(c);
        netio_players(h, pl, NULL);
        if (pl[1].in_use && pl[1].move == 1 && pl[1].tx == 900) seen = 1;
        SDL_Delay(5);
    }
    CHECK(seen);
    netio_send_chat(c, 1, "[Guest] hi");
    int chat = 0;
    for (unsigned t = 0; t < 200 && !chat; t++) {
        netio_tick(h);
        sf_nsev e;
        while (netio_event(h, &e)) if (e.kind == SF_NSE_CHAT && !strcmp(e.text, "[Guest] hi")) chat = 1;
        SDL_Delay(5);
    }
    CHECK(chat);
    /* the guest quits: the host drops the player */
    netio_stop(c);
    int left = 0;
    for (unsigned t = 0; t < 200 && !left; t++) {
        netio_tick(h);
        sf_nsev e;
        while (netio_event(h, &e)) if (e.kind == SF_NSE_LEFT && e.slot == 1) left = 1;
        SDL_Delay(5);
    }
    CHECK(left);
    netio_stop(h);
    printf("net_io_test: %s\n", g_fail ? "FAILED" : "ok");
    return g_fail ? 1 : 0;
}
