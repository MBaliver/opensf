#include "play_net.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

net_request g_net_req;

static void put32(uint8_t *p, int32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

void pnet_make_record(sf_np_player *rec, const sf_game *g, const char *name, const sf_ssv *save, int map,
                      int32_t x, int32_t y, int facing) {
    memset(rec, 0, sizeof *rec);
    rec->scenario = map;
    rec->entry = g->entry_spawn;
    rec->x = x;
    rec->y = y;
    rec->facing = facing;
    sf_np_set_name(rec, name);
    for (int i = 0; i < SF_PSTAT_NSTATS; i++) put32(rec->stat + 24 + 4 * i, g->ps.stats[i]);
    for (int i = 0; i < SF_PSTAT_NSPELLS && i < 22; i++) rec->spells[i] = (int16_t)g->ps.spell_level[i];
    sf_np_equip eq;
    sf_np_equip_empty(&eq, 0);
    /* worn items as the save holds them: weapon, head, body, shield, feet, four accessories (SF_EQUIP_*) */
    for (int k = 0; save && k < SF_NE_N; k++) {
        if (!save->has_equip[k]) continue;
        const sf_ssv_item *it = &save->equip[k];
        int want = sf_np_export_len(k);
        if (it->data_len != want || !it->data) continue; /* an item whose export does not fit its slot is left off */
        eq.id[k] = it->id;
        memcpy(eq.data[k], it->data, (size_t)want);
    }
    sf_np_enc_equip(rec->equip, sizeof rec->equip, &eq);
}

int pnet_start(play_net *n, const net_request *rq, const char *gamedir, const sf_np_player *rec,
               char *err, size_t errsz) {
    memset(n, 0, sizeof *n);
    snprintf(n->gamedir, sizeof n->gamedir, "%s", gamedir);
    int port = rq->port ? rq->port : SF_NET_PORT;
    n->mode = rq->mode;
    if (rq->mode == 1) n->io = netio_host_start(rq->bind[0] ? rq->bind : NULL, port, rec, err, errsz);
    else if (rq->mode == 2) n->io = netio_join(rq->ip, port, rec, err, errsz);
    if (!n->io) return -1;
    n->local_slot = rq->mode == 1 ? 0 : -1;
    n->running = rq->mode == 1;
    return 0;
}

void pnet_stop(play_net *n) {
    if (n->io) netio_stop(n->io);
    n->io = NULL;
    for (int i = 0; i < 2; i++)
        if (n->ca_loaded[i]) free_char(&n->ca[i]);
    memset(n->ca_loaded, 0, sizeof n->ca_loaded);
}

static const char_assets *ca_for(play_net *n, int sex) {
    int k = sex ? 1 : 0;
    if (!n->ca_loaded[k]) {
        char dir[1700];
        snprintf(dir, sizeof dir, "%s/Player/%s", n->gamedir, k ? "Male" : "Female");
        if (load_char(dir, "Animation00", &n->ca[k]) != 0) return NULL;
        n->ca_loaded[k] = 1;
    }
    return &n->ca[k];
}

void pnet_tick(play_net *n, sf_game *g, int map, int32_t px, int32_t py, int pdir, int move, int32_t tx, int32_t ty) {
    (void)g;
    if (!n->io) return;
    n->tick++;
    netio_tick(n->io);
    netio_local_tick(n->io, n->tick, map, px, py, pdir, move, tx, ty);
    sf_ns_player pl[SF_NET_MAX_PLAYERS];
    int running;
    n->local_slot = netio_players(n->io, pl, &running);
    sf_nsev ev;
    while (netio_event(n->io, &ev)) {
        switch (ev.kind) {
        case SF_NSE_JOINED:
            if (ev.slot >= 0 && ev.slot < SF_NET_MAX_PLAYERS)
                fprintf(stderr, "net: Player [%s] login to this world.\n", pl[ev.slot].name);
            break;
        case SF_NSE_LEFT: fprintf(stderr, "net: player %d logout from this world.\n", ev.slot); break;
        case SF_NSE_READY: fprintf(stderr, "net: joined as slot %d\n", ev.slot); break;
        case SF_NSE_FAILED: fprintf(stderr, "net: the connection failed\n"); break;
        case SF_NSE_REFUSED: fprintf(stderr, "net: a connection was refused\n"); break;
        case SF_NSE_CHAT: fprintf(stderr, "net: chat from %d: %s\n", ev.slot, ev.text); break;
        default: break;
        }
    }
    n->running = running;
    static int net_log = -1;
    if (net_log < 0) net_log = getenv("OPENSF_NET_LOG") != NULL;
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) {
        if (i == n->local_slot || !pl[i].in_use || !running || pl[i].map != map) { n->rp[i].active = 0; continue; }
        typeof(n->rp[0]) *r = &n->rp[i];
        if (!r->active || pl[i].updates != r->seen) {
            if (!r->active) { r->x = pl[i].x; r->y = pl[i].y; r->dir = pl[i].facing & 7; r->anim = 0; r->t = 0; }
            r->seen = pl[i].updates;
            r->active = 1;
            if (pl[i].move == 2) { /* a hard position: stand there */
                r->x = pl[i].x; r->y = pl[i].y;
                r->dir = pl[i].facing & 7;
            }
        }
        r->sex = pl[i].rec.stat[24] != 0; /* stats[0] is the sex */
        if (net_log && n->tick % 30 == 0)
            fprintf(stderr, "netlog: tick %u remote %d [%s] at %d,%d dir %d anim %d (target %d,%d move %d)\n", n->tick, i,
                    pl[i].name, (int)r->x, (int)r->y, r->dir, r->anim, (int)pl[i].tx, (int)pl[i].ty, (int)pl[i].move);
        /* the walker: toward the target at the walk or run step of one tick */
        if (pl[i].move != 2) {
            double dx = pl[i].tx - r->x, dy = pl[i].ty - r->y;
            double dist = sqrt(dx * dx + dy * dy);
            double step = pl[i].move == 1 ? 720.0 * SF_TICK_S : 420.0 * SF_TICK_S;
            if (dist > 3000.0) { r->x = pl[i].tx; r->y = pl[i].ty; dist = 0; }
            if (dist > step) {
                r->x += (int32_t)(dx / dist * step);
                r->y += (int32_t)(dy / dist * step);
                r->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
                int a = pl[i].move == 1 ? 2 : 1;
                if (r->anim != a) { r->anim = a; r->t = 0; }
                r->t += 1.0f;
            } else {
                r->x = pl[i].tx; r->y = pl[i].ty;
                r->anim = 0;
                r->t += 20.0f * SF_TICK_S;
            }
        } else {
            r->anim = 0;
            r->t += 20.0f * SF_TICK_S;
        }
    }
}

void pnet_apply(play_net *n, sf_world *w, int map) {
    (void)map;
    memset(w->remote, 0, sizeof w->remote);
    if (!n->io) return;
    int k = 0;
    for (int i = 0; i < SF_NET_MAX_PLAYERS && k < 3; i++) {
        if (!n->rp[i].active) continue;
        const char_assets *ca = ca_for(n, n->rp[i].sex);
        if (!ca) continue;
        int anim = n->rp[i].anim < ca->caf.nanims ? n->rp[i].anim : 0;
        int dir = n->rp[i].dir & 7;
        int len = caf_len(&ca->caf, anim, dir);
        if (len <= 0) continue;
        w->remote[k].active = 1;
        w->remote[k].x = n->rp[i].x;
        w->remote[k].y = n->rp[i].y;
        w->remote[k].dir = dir;
        w->remote[k].anim = anim;
        w->remote[k].frame = (int)n->rp[i].t % len;
        w->remote[k].ca = ca;
        k++;
    }
}
