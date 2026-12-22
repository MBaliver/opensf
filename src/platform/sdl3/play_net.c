#include "play_net.h"
#include <math.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

net_request g_net_req;
play_net *g_pnet;
int g_net_error, g_net_error_ticks;
net_esc_rows g_net_esc;
int g_spawn_slot;
int g_net_active;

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


/* ---------------------------------------------------------------------------------------------------
 * The message logs (0x453280 .. 0x453810): a line lives 400 ticks, fades over the last `fade`, the newest
 * is index 0, a full log drops its oldest. The top-left log is the local player's (+0x4e4, 29 lines, fade
 * 100), each player has a say log over the head (+0x4e0, 4 lines, fade 50).
 * ------------------------------------------------------------------------------------------------- */
enum { LOG_LIFE = 400 };

static void nlog_init(nlog *l, int max, int fade) {
    memset(l, 0, sizeof *l);
    l->max = max;
    l->fade = fade;
}
static void nlog_add(nlog *l, const char *text, int a, int b, int c) {
    if (l->n >= l->max) l->n = l->max - 1;
    memmove(&l->l[1], &l->l[0], sizeof l->l[0] * (size_t)l->n);
    l->n++;
    memset(&l->l[0], 0, sizeof l->l[0]);
    snprintf(l->l[0].text, sizeof l->l[0].text, "%.199s", text);
    l->l[0].col[0] = (uint8_t)a; l->l[0].col[1] = (uint8_t)b; l->l[0].col[2] = (uint8_t)c;
}
static void nlog_tick(nlog *l) { /* 0x4534d0 */
    int k = 0;
    for (int i = 0; i < l->n; i++) {
        l->l[i].age++;
        if (l->l[i].age == LOG_LIFE) continue; /* it is removed when the age reaches the life */
        l->l[k++] = l->l[i];
    }
    l->n = k;
}
static int nlog_alpha(const nlog *l, int i) { /* the opacity per mille of 0x453810 */
    int age = l->l[i].age;
    return age < LOG_LIFE - l->fade ? 1000 : (LOG_LIFE - age) * 1000 / l->fade;
}

/* "Log\YYYYMMDD.log", appended: kind 1 "name:text", kind 2 "text" (0x453700) */
static void log_file(const play_net *n, int kind, const char *name, const char *text) {
    time_t t = time(NULL);
    struct tm tm;
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char path[1700];
    snprintf(path, sizeof path, "%s/Log/%04d%02d%02d.log", n->gamedir, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    FILE *f = fopen(path, "a+b");
    if (!f) return;
    if (kind == 1) fprintf(f, "%s:%s\n", name, text);
    else fprintf(f, "%s\n", text);
    fclose(f);
}

static void say_add(play_net *n, int slot, const char *text, int a, int b, int c) {
    if (slot < 0 || slot >= SF_NET_MAX_PLAYERS) return;
    nlog_add(&n->say[slot], text, a, b, c);
    log_file(n, 1, n->names[slot], text);
}
static void top_add(play_net *n, const char *text, int a, int b, int c) {
    nlog_add(&n->top, text, a, b, c);
    log_file(n, 2, "", text);
}

/* ---------------------------------------------------------------------------------------------------
 * Start and stop
 * ------------------------------------------------------------------------------------------------- */
static int snap_cb(void *user, int slot, int map, int info, uint8_t *buf, size_t cap);

int pnet_start(play_net *n, const net_request *rq, const char *gamedir, const sf_np_player *rec,
               const sf_item_bank *items, sf_game *g, char *err, size_t errsz) {
    memset(n, 0, sizeof *n);
    snprintf(n->gamedir, sizeof n->gamedir, "%s", gamedir);
    n->items = items;
    n->g = g;
    int port = rq->port ? rq->port : SF_NET_PORT;
    n->mode = rq->mode;
    if (rq->mode == 1) n->io = netio_host_start(rq->bind[0] ? rq->bind : NULL, port, rec, err, errsz);
    else if (rq->mode == 2) n->io = netio_join(rq->ip, port, rec, err, errsz);
    if (!n->io) return -1;
    n->local_slot = rq->mode == 1 ? 0 : -1;
    n->running = rq->mode == 1;
    n->lmap = rec->scenario;
    nlog_init(&n->top, 29, 100);
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) nlog_init(&n->say[i], 4, 50);
    sf_np_player_name(rec, n->names[rq->mode == 1 ? 0 : 1]);
    g->net_mode = rq->mode;
    g->net_slot = 0;
    g_net_active = 1;
    g_pnet = n;
    if (rq->mode == 1) {
        sf_nsess *s = netio_lock(n->io);
        s->snap_cb = snap_cb;
        s->snap_user = n;
        netio_unlock(n->io);
        uint8_t ip[4];
        netio_my_ip(n->io, ip);
        n->banner = 300;
        snprintf(n->banner_text, sizeof n->banner_text, "HOST IP Address : %03d.%03d.%03d.%03d", ip[0], ip[1], ip[2], ip[3]);
    }
    return 0;
}

static void foreign_drop(play_net *n, int i, int keep);
static sf_game *game_of_map(play_net *n, int map);
void pnet_stop(play_net *n) {
    if (n->io) netio_stop(n->io);
    n->io = NULL;
    for (int i = 0; i < 2; i++)
        if (n->ca_loaded[i]) free_char(&n->ca[i]);
    memset(n->ca_loaded, 0, sizeof n->ca_loaded);
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) { free(n->rp[i].inv); n->rp[i].inv = NULL; }
    while (n->nfg > 0) foreign_drop(n, n->nfg - 1, 0);
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) if (n->rca[i].loaded) free_char(&n->rca[i]);
    if (n->g) n->g->net_mode = 0;
    g_net_active = 0;
    g_spawn_slot = 0;
    g_net_esc.n = 0;
    if (g_pnet == n) g_pnet = NULL;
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

/* ---------------------------------------------------------------------------------------------------
 * The worn items of a remote player (0x445430: only a remote one is rebuilt from the record)
 * ------------------------------------------------------------------------------------------------- */
static sf_econ_kind kind_of(const sf_item *it) {
    return (sf_econ_kind){ (int32_t)it->cat, it->id, it->rarity, it->price, it->price_fixed, it->durability };
}

static int32_t stat_i32(const sf_np_player *rec, int idx) {
    const uint8_t *p = rec->stat + 24 + 4 * idx;
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

static void rebuild_inv(play_net *n, int i, const sf_np_equip *eq) {
    if (!n->rp[i].inv) n->rp[i].inv = calloc(1, sizeof(sf_inv));
    sf_inv *inv = n->rp[i].inv;
    if (!inv) return;
    memset(inv->eq, 0, sizeof inv->eq);
    memset(inv->eq_st, 0, sizeof inv->eq_st);
    n->rp[i].two_hand = 0;
    if (!n->items || !n->items->has_ibn) return;
    for (int k = 0; k < SF_NE_N; k++) { /* weapon, helmet, body armour, shield, boots, accessories: category 0, 1, 2 */
        if (eq->id[k] < 0) continue;
        const sf_item *it = sf_ibn_find(&n->items->ibn, k == 0 ? SF_ITEM_WEAPON : k < SF_NE_ACC0 ? SF_ITEM_ARMOR : SF_ITEM_ACCESSORY, eq->id[k]);
        if (!it) continue;
        sf_econ_kind kd = kind_of(it);
        sf_econ_state st;
        sf_econ_state_init(&st, &kd);
        if (sf_econ_state_decode(&st, &kd, 1, eq->data[k], sf_np_export_len(k)) == 0) sf_econ_state_clamp(&st, &kd, it->attr, it->elem);
        inv->eq[k] = it;
        inv->eq_st[k] = st;
    }
    const sf_item *w = inv->eq[SF_EQUIP_WEAPON];
    n->rp[i].two_hand = w && w->subtype == 1 ? 1 : w && w->subtype == 3 ? 2 : 0;
}

/* The other players' walk (0x443490). Their steps come from their own statistics and worn items (+0x300, +0x304). */
static int remote_stats(play_net *n, int i, const sf_np_player *rec) {
    const sf_inv *inv = n->rp[i].inv;
    int32_t base[SF_PSTAT_NSTATS], eff[SF_PSTAT_NSTATS];
    sf_pstat_item eq[SF_PSTAT_NEQUIP];
    memset(eff, 0, sizeof eff);
    memset(eq, 0, sizeof eq);
    for (int k = 0; k < SF_PSTAT_NSTATS; k++) base[k] = stat_i32(rec, k);
    for (int k = 0; inv && k < SF_NE_N; k++)
        if (inv->eq[k]) pstat_item(&eq[k], inv->eq[k], &inv->eq_st[k]);
    sf_pstat_derive(eff, base, eq, NULL, n->g->items->has_tbd ? &n->g->items->tbd : NULL);
    n->rp[i].evade = eff[SF_PS_EVASION];
    n->rp[i].m_evade = eff[SF_PS_M_EVASION];
    sf_partner_stats ps; /* its companion's: table 800 at its level, plus the worn items' options */
    int32_t gear[9];
    n->rc[i].evade = n->rc[i].m_evade = 1;
    if (n->g->items->has_tbd && base[74] >= 0 &&
        sf_partner_stats_get(&n->g->items->tbd, base[74], base[SF_PS_COMPANION_LEVEL], &ps) == 0) {
        sf_pstat_companion_gear(gear, eq);
        n->rc[i].evade = ps.evasion + gear[4] > 1 ? ps.evasion + gear[4] : 1;
        n->rc[i].m_evade = ps.m_evasion + gear[8] > 1 ? ps.m_evasion + gear[8] : 1;
    }
    return sf_pstat_walk_step(eff, eq);
}
static void remote_place(play_net *n, int i, int32_t x, int32_t y, int dir) { /* stand there, a new trail, no walk */
    typeof(n->rp[0]) *r = &n->rp[i];
    r->x = x; r->y = y;
    r->dir = dir & 7;
    r->walking = 0;
    r->trail_n = 0;
    for (int k = 0; k < 180; k++) { r->trail[k][0] = x; r->trail[k][1] = y; }
}
static int remote_on_trail(const play_net *n, int i, int32_t x, int32_t y) { /* 0x44e9e0 with 1500 by 1500 */
    for (int k = 0; k < 180; k++) {
        const int32_t *t = n->rp[i].trail[k];
        if (x >= t[0] - 750 && x <= t[0] + 1500 && y >= t[1] - 750 && y <= t[1] + 1500) return 1;
    }
    return 0;
}
static void remote_walk(play_net *n, const sf_game *g, int i, const sf_ns_player *p) {
    typeof(n->rp[0]) *r = &n->rp[i];
    if (r->soft_seen != p->soft_updates) { /* a position the player has not been near in the last 180 ticks: stand there */
        r->soft_seen = p->soft_updates;
        if (!remote_on_trail(n, i, p->sx, p->sy)) remote_place(n, i, p->sx, p->sy, p->sfacing);
    }
    if (r->walk_seen != p->walk_updates && !r->act) { /* the walk message waits while a blow or a cast plays */
        r->walk_seen = p->walk_updates;
        if (p->tx == r->x && p->ty == r->y) {
            r->walking = 0;
            if (p->move == 2) r->dir = p->facing & 7;
        } else {
            double dx = (double)p->tx - r->x, dy = (double)p->ty - r->y;
            int st = p->move == 0 ? 1 : p->move == 1 ? 2 : sqrt(dx * dx + dy * dy) < 1000.0 ? 1 : 2;
            if (!r->walking) sf_walk_start(&r->walk, r->x, r->y);
            r->walking = st;
            r->gx = p->tx; r->gy = p->ty;
        }
    }
    if (r->act) {
        r->walking = 0;
        r->t += 1.0f; /* the state plays out in pnet_apply */
    } else if (r->walking) {
        int run = r->walking == 2, dir = r->dir, a = run ? 2 : 1;
        double x = r->x, y = r->y;
        body_walk_step(g, 4, i, &r->walk, &x, &y, r->gx, r->gy, (double)sf_pstat_walk_units(r->step, run, 0), &dir);
        if (!r->walk.ended || run) { r->x = (int32_t)x; r->y = (int32_t)y; } /* as the local walk's end */
        if (!r->walk.ended) r->dir = dir & 7;
        if (r->walk.ended) r->walking = 0;
        if (r->anim != a) { r->anim = a; r->walk_k = 0; }
        else r->walk_k++;
        r->t = (float)sf_pstat_walk_frame(r->step, r->walk_k);
    } else {
        if (r->anim != 0) { r->anim = 0; r->t = 0; }
        r->t += 1.0f;
    }
    r->trail[r->trail_n % 180][0] = r->x;
    r->trail[r->trail_n % 180][1] = r->y;
    r->trail_n++;
}

/* The local equipment as the wire holds it (info 0xd). */
static int local_equip(const pnet_in *in, sf_np_equip *eq, int slot) {
    sf_np_equip_empty(eq, slot);
    if (!in->inv) return 0;
    for (int k = 0; k < SF_NE_N; k++) {
        const sf_item *it = in->inv->eq[k];
        if (!it) continue;
        int want = sf_np_export_len(k);
        uint8_t tmp[SF_NP_EXPORT_MAX];
        memset(tmp, 0, sizeof tmp);
        if (sf_econ_state_encode(&in->inv->eq_st[k], (int32_t)it->cat, tmp, want) != want) continue;
        eq->id[k] = it->id;
        memcpy(eq->data[k], tmp, (size_t)want);
    }
    return 1;
}

/* ---------------------------------------------------------------------------------------------------
 * The animations a remote player plays for an info 0x10 state code (0x443a80's table, docs/re/r1-player-items.md)
 * ------------------------------------------------------------------------------------------------- */
static int anim_of_state(int code, const char_assets *ca, int *dir8) {
    int a = -1;
    *dir8 = 0;
    if (code == 4) a = P_ANIM_HURT;
    else if (code == 5) { a = P_ANIM_DIE; *dir8 = 1; }
    else if (code == 7 || code == 8 || code == 0xb || code == 0xc || code == 0xd || code == 0xe || code == 0xf ||
             code == 0x11 || code == 0x12 || code == 0x13 || code == 0x14 || code == 0x15 || code == 0x25)
        a = P_ANIM_ATK;
    else if (code == 9) a = 15;
    else if (code == 10) a = 19;
    else if (code >= 0x16 && code <= 0x2b) a = P_ANIM_CAST;
    if (a >= ca->caf.nanims) a = a == P_ANIM_CAST ? (P_ANIM_ATK < ca->caf.nanims ? P_ANIM_ATK : -1) : -1;
    return a;
}

/* The place 0x426200 puts a player entering `to_map` at entry `entry`: the spawn of id base + 4 * entry. */
static int spawn_pos(const sf_world *w, int slot, int entry, int base, int32_t *x, int32_t *y, int *dir) {
    if (!w->has_mct) return 0;
    int32_t id = (base >= 0 ? base : slot) + 4 * entry;
    for (int i = 0; i < w->mct.nspawns; i++)
        if (w->mct.spawns[i].id == id) {
            *x = w->mct.spawns[i].x; *y = w->mct.spawns[i].y; *dir = w->mct.spawns[i].dir & 7;
            return 1;
        }
    return 0;
}

/* ---------------------------------------------------------------------------------------------------
 * Helpers for the host's authority: ground items, enemies
 * ------------------------------------------------------------------------------------------------- */
static void send_to(play_net *n, int to, int line, int info, const void *d, uint32_t len, int32_t disc, int replace) {
    sf_nsess *s = netio_lock(n->io);
    sf_nsess_send(s, to, line, info, d, len, disc, replace);
    netio_unlock(n->io);
}
static void send_map(play_net *n, int except, int map, int line, int info, const void *d, uint32_t len) {
    sf_nsess *s = netio_lock(n->io);
    sf_nsess_send_map(s, except, map, line, info, d, len, -1, 0);
    netio_unlock(n->io);
}

static enemy_t *find_enemy_w(sf_world *w, int32_t id) {
    if (!w->has_mct) return NULL;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &w->enemies[i];
        if (!e->active || !e->has_es || e->mct_idx < 0 || e->mct_idx >= w->mct.nenemies) continue;
        if (14000000 + w->mct.enemies[e->mct_idx].id == id) return e;
    }
    return NULL;
}
static int enemy_wire_id(const sf_world *w, const enemy_t *e) {
    if (!e->has_es || e->mct_idx < 0 || !w->has_mct || e->mct_idx >= w->mct.nenemies) return 0;
    return 14000000 + w->mct.enemies[e->mct_idx].id;
}
enemy_t *pnet_find_enemy(sf_game *g, int32_t id) { return find_enemy_w(g->w, id); }
int pnet_enemy_id(const sf_game *g, const enemy_t *e) { return enemy_wire_id(g->w, e); }

/* ---------------------------------------------------------------------------------------------------
 * The maps only clients stand on. The original's host keeps every map loaded and ticks each one with a player on it
 * (0x4274f0, the count +0x18); a map nobody is on stands still. Here each such map is a game of its own without a
 * player: the same world, script and enemy tables as the host's, the host's quest and save variables, no sound.
 * ------------------------------------------------------------------------------------------------- */
static sf_game *foreign_game(play_net *n, int map) {
    for (int i = 0; i < n->nfg; i++)
        if (n->fg[i].map == map) return n->fg[i].g;
    if (n->nfg == (int)(sizeof n->fg / sizeof n->fg[0])) return NULL;
    sf_game *f = calloc(1, sizeof *f), *h = n->g;
    if (!f) return NULL;
    f->w = calloc(1, sizeof *f->w);
    f->inv = calloc(1, sizeof *f->inv);
    f->dlg = calloc(1, sizeof *f->dlg);
    f->foreign = f->player_down = f->skip_autosave = f->rain_split = 1;
    f->script_globals = &h->globals;
    f->net_mode = 1;
    f->net_slot = h->net_slot;
    f->items = h->items;
    f->i18n = h->i18n;
    f->ct = h->ct;
    f->gamedir = h->gamedir;
    f->shake_t = f->vis_len = f->mask_scen = -1;
    f->px = f->py = -1000000; /* nobody: out of every script's and enemy's reach */
    char target[16];
    snprintf(target, sizeof target, "%08d", map);
    if (!f->w || !f->inv || !f->dlg || game_load_foreign(f, n->gamedir, target) != 0) {
        if (f->w) { game_script_stop(f); world_free(f->w); }
        free(f->w); free(f->inv); free(f->dlg); free(f);
        return NULL;
    }
    n->fg[n->nfg].map = map;
    n->fg[n->nfg++].g = f;
    return f;
}
/* keep: the map stays in memory as it is, for the next player who comes to it. */
static void foreign_drop(play_net *n, int i, int keep) {
    sf_game *f = n->fg[i].g;
    if (keep) game_foreign_keep(f);
    game_script_stop(f);
    world_free(f->w);
    free(f->w); free(f->inv); free(f->dlg); free(f);
    n->fg[i] = n->fg[--n->nfg];
}
static sf_game *game_of_map(play_net *n, int map) { return map == n->lmap ? n->g : foreign_game(n, map); }
static sf_world *world_of_map(play_net *n, int map) {
    sf_game *g = game_of_map(n, map);
    return g ? g->w : NULL;
}
/* The map number of a game: the host's own, or that of a foreign one. */
static int map_of_game(const play_net *n, const sf_game *g) {
    for (int i = 0; i < n->nfg; i++)
        if (n->fg[i].g == g) return n->fg[i].map;
    return n->lmap;
}
void pnet_release_map(const char *target) {
    play_net *n = g_pnet;
    int map = (int)strtol(target, NULL, 10);
    for (int i = 0; n && i < n->nfg; i++)
        if (n->fg[i].map == map) { foreign_drop(n, i, 1); return; }
}

static drop_t *find_drop(sf_world *w, int32_t id) {
    for (int i = 0; i < MAX_DROPS; i++)
        if (w->drops[i].active && w->drops[i].item && w->drops[i].net_id == id) return &w->drops[i];
    return NULL;
}

/* A ground item as info 0xb / the snapshot parts hold it. */
static int drop_to_msg(const drop_t *d, int map, sf_np_drop *m) {
    const sf_item *it = d->item;
    if (!it || (int)it->cat < 0 || (int)it->cat > 4) return -1;
    memset(m, 0, sizeof *m);
    m->map = map; m->drop = d->net_id; m->x = d->x; m->y = d->y;
    m->category = (int)it->cat; m->item = it->id; m->identified = d->st.identified;
    m->export_len = sf_np_export_len_cat(m->category);
    if (m->export_len > 0) {
        sf_econ_state st = d->st;
        if (it->cat == SF_ITEM_MISC && it->id == 0) st.amount = d->amount;
        if (sf_econ_state_encode(&st, (int32_t)it->cat, m->exp, m->export_len) != m->export_len) return -1;
    }
    return 0;
}
/* The ground object of a message: the item, its instance and the spot. -1 when the bank does not know it. */
static int drop_from_parts(play_net *n, sf_world *w, int cat, int id, int identified, const uint8_t *exp, int explen, int32_t x, int32_t y,
                           int32_t net_id) {
    if (!n->items || !n->items->has_ibn || cat < 0 || cat > 4) return -1;
    const sf_item *it = sf_ibn_find(&n->items->ibn, (sf_item_cat)cat, id);
    if (!it) return -1;
    n->creating = 1;
    int slot = world_spawn_drop(w, (sf_item_bank *)n->items, it, x, y);
    n->creating = 0;
    if (slot < 0) return -1;
    drop_t *d = &w->drops[slot];
    sf_econ_kind kd = kind_of(it);
    sf_econ_state st;
    sf_econ_state_init(&st, &kd);
    if (explen >= 0 && sf_econ_state_decode(&st, &kd, identified, exp, explen) == 0 && cat <= SF_ITEM_ACCESSORY)
        sf_econ_state_clamp(&st, &kd, it->attr, it->elem);
    st.identified = identified;
    d->st = st;
    if (cat == SF_ITEM_MISC && id == 0) d->amount = st.amount;
    d->net_id = net_id;
    return slot;
}

/* The ground-object numbers: each scenario counts from 40000000 (0x427970 uses the scenario's own counter, +0x14,
 * set by its constructor; a captured echo of the original host reads 40000101), so a map keeps its own run. */
static int32_t next_drop_id(play_net *n, int map) {
    for (int i = 0; i < n->ndrop_ctr; i++)
        if (n->drop_ctr[i].map == map) return (int32_t)(n->drop_ctr[i].next++);
    if (n->ndrop_ctr == (int)(sizeof n->drop_ctr / sizeof n->drop_ctr[0])) n->ndrop_ctr = 0; /* far more maps than players: reuse */
    n->drop_ctr[n->ndrop_ctr].map = map;
    n->drop_ctr[n->ndrop_ctr].next = 40000000u;
    return (int32_t)(n->drop_ctr[n->ndrop_ctr++].next++);
}

/* 0xb sent for a drop the local game made: the host numbers it and tells everyone, a client asks the host and
 * does not keep it (it appears with the echo). */
static void drop_send(play_net *n, int map, drop_t *d) {
    sf_np_drop m;
    uint8_t buf[SF_NP_DROP_HDR + 4 + SF_NP_EXPORT_MAX];
    if (n->mode == 1) d->net_id = next_drop_id(n, map);
    if (drop_to_msg(d, map, &m) < 0) { if (n->mode == 2) d->active = 0; return; }
    if (n->mode == 2) m.drop = -1;
    int len = sf_np_enc_drop(buf, sizeof buf, &m);
    if (len > 0) send_to(n, -1, 0, SF_NI_ITEM_DROP, buf, (uint32_t)len, -1, 0);
    if (n->mode == 2) d->active = 0;
}

void pnet_drop_created(sf_world *w, int slot) { (void)w; (void)slot; } /* flushed once per tick (flush_drops) */

static void flush_drops(play_net *n, int map, sf_world *w) {
    for (int i = 0; i < MAX_DROPS; i++) {
        drop_t *d = &w->drops[i];
        if (d->active && d->item && d->net_id == -1) drop_send(n, map, d);
    }
}

int pnet_pickup_request(sf_game *g, drop_t *d) {
    play_net *n = g_pnet;
    if (!n || n->mode != 2 || !d->net_id || n->granting) return 0;
    if (n->pend_drop) return 1; /* a request is already out: nothing happens (+0x41c) */
    sf_np_pickup m = { n->lmap, d->net_id, n->local_slot };
    uint8_t b[SF_NP_PICKUP_SZ];
    sf_np_enc_pickup(b, sizeof b, &m);
    send_to(n, -1, 0, SF_NI_ITEM_PICKUP, b, sizeof b, -1, 0);
    n->pend_drop = d->net_id;
    d->net_pending = 1;
    (void)g;
    return 1;
}
void pnet_picked_up(sf_game *g, drop_t *d) { /* the host took it itself: everyone drops it from the map */
    play_net *n = g_pnet;
    if (!n || n->mode != 1 || !d->net_id) return;
    sf_np_pickup m = { n->lmap, d->net_id, 0 };
    uint8_t b[SF_NP_PICKUP_SZ];
    sf_np_enc_pickup(b, sizeof b, &m);
    send_to(n, -1, 0, SF_NI_ITEM_PICKUP, b, sizeof b, -1, 0);
    (void)g;
}

void pnet_script_request(int kind, int id) {
    play_net *n = g_pnet;
    if (!n || n->mode != 2 || !n->io) return;
    sf_np_scriptreq m = { n->lmap, n->local_slot, kind, id };
    uint8_t b[SF_NP_SCRIPTREQ_SZ];
    sf_np_enc_scriptreq(b, sizeof b, &m);
    send_to(n, -1, 0, SF_NI_SCRIPT_REQ, b, sizeof b, -1, 0);
}
void pnet_net_flag(sf_game *g, int32_t id, int32_t value) { /* host: the script stored a NET flag (0x434920) */
    play_net *n = g_pnet;
    if (!n || n->mode != 1 || !n->io) return;
    int map = map_of_game(n, g);
    int quest = id < 0; /* SETQUESTFLAG: { map -1, who -1, quest } to every human */
    sf_np_netflag m = quest ? (sf_np_netflag){ -1, -1, value } : (sf_np_netflag){ map, id, value };
    uint8_t b[SF_NP_NETFLAG_SZ];
    sf_np_enc_netflag(b, sizeof b, &m);
    send_map(n, -1, quest ? -1 : map, 0, SF_NI_NETFLAG, b, sizeof b);
}

/* A hit of the local player (or its companion) landed on a scenario enemy (0x459690). */
void pnet_enemy_hurt(sf_game *g, enemy_t *e, int dmg, int spell, int by_partner) {
    play_net *n = g_pnet;
    if (!n || !n->io || dmg <= 0) return;
    int id = pnet_enemy_id(g, e);
    if (!id) return;
    int slot = n->local_slot < 0 ? 0 : n->local_slot;
    sf_np_hurt m = { n->lmap, by_partner ? 16000000 + slot : slot, id, spell ? 1 : 0, dmg, by_partner ? 1 : 0, e->x, e->y };
    uint8_t b[SF_NP_HURT_SZ];
    if (sf_np_enc_hurt(b, sizeof b, &m) < 0) return;
    if (n->mode == 2) {
        send_to(n, -1, 0, SF_NI_HURT, b, sizeof b, -1, 0);
    } else {
        int before = e->hp + dmg; /* the host's own copy was lowered already */
        e->net_dmg[slot & 3] += dmg < before ? dmg : before;
        send_map(n, -1, n->lmap, 0, SF_NI_HURT, b, sizeof b);
    }
}

/* Host: a scenario enemy dies (0x45bec0): the damage table and the killer go to every human (info 0x13). */
void pnet_enemy_died(sf_game *g, enemy_t *e) {
    play_net *n = g_pnet;
    if (!n || n->mode != 1 || !n->io) return;
    int id = pnet_enemy_id(g, e);
    if (!id) return;
    sf_np_death m;
    memset(&m, 0, sizeof m);
    m.d[0] = map_of_game(n, g); m.d[1] = 1; m.d[2] = id; m.d[4] = e->net_killer & 3;
    for (int k = 0; k < 4; k++) m.d[5 + k] = e->net_dmg[k];
    m.d[9] = e->net_spell; m.d[10] = e->x; m.d[11] = e->y;
    uint8_t b[SF_NP_DEATH_SZ];
    if (sf_np_enc_death(b, sizeof b, &m) < 0) return;
    send_to(n, -1, 0, SF_NI_DEATH, b, sizeof b, -1, 0);
}
void pnet_enemy_revived(sf_game *g, enemy_t *e, int32_t x, int32_t y, int32_t dir) { /* host: RESSURECT (0x45ce90) */
    play_net *n = g_pnet;
    if (!n || n->mode != 1 || !n->io) return;
    int id = pnet_enemy_id(g, e);
    if (!id) return;
    sf_np_revive m = { map_of_game(n, g), id, ++e->net_revive, dir, x, y };
    uint8_t b[SF_NP_REVIVE_SZ];
    if (sf_np_enc_revive(b, sizeof b, &m) < 0) return;
    send_map(n, -1, m.map, 0, SF_NI_REVIVE, b, sizeof b);
}

/* What the host's death routine does with a kill reported by the network: the state, the cry, the loot. */
static void enemy_net_kill(sf_game *g, enemy_t *e, int32_t x, int32_t y) {
    e->hp = 0;
    e->x = x; e->y = y;
    e->state = ST_DEAD;
    e->anim = E_ANIM_DIE;
    e->anim_t = 0.0f;
    e->state_timer = 5.0f;
    game_enemy_dies(g, e);
}

/* ---------------------------------------------------------------------------------------------------
 * The host's snapshot (0x41afc0) of the map the host is on, and the client's reading of it (0x4190b0)
 * ------------------------------------------------------------------------------------------------- */
static int cmp_rec_id(const void *a, const void *b) {
    int32_t x = ((const sf_np_snaprec *)a)->a, y = ((const sf_np_snaprec *)b)->a;
    return x < y ? -1 : x > y;
}

/* The NET flag table of a map's script runner (the declared flags, then SHOW/MEAN/EXST of every object, NPC and enemy). */
static int net_table_of(const sf_game *g, sf_np_snaprec **out) {
    if (!g->has_vm) return 0;
    const sf_scr *vm = &g->vm;
    int cnt = vm->nnet < SF_NP_SNAP_MAX ? vm->nnet : SF_NP_SNAP_MAX;
    sf_np_snaprec *r = calloc((size_t)(cnt ? cnt : 1), sizeof *r);
    if (r) for (int i = 0; i < cnt; i++) r[i] = (sf_np_snaprec){ vm->net[i].id, vm->net[i].init_val, 0, 0, 0 };
    *out = r;
    return r ? cnt : 0;
}

static int snap_cb(void *user, int slot, int map, int info, uint8_t *buf, size_t cap) {
    play_net *n = user;
    (void)slot;
    if (!n->g) return 0;
    sf_game *g = game_of_map(n, map);
    if (!g || !g->w->has_mct) return 0;
    sf_world *w = g->w;
    const sf_mct *mc = &w->mct;
    if (info >= SF_NI_SNAP_ITEM0 && info <= SF_NI_SNAP_ITEM4) {
        int cat = info - SF_NI_SNAP_ITEM0;
        sf_np_snapitem *it = calloc(MAX_DROPS, sizeof *it);
        if (!it) return 0;
        int cnt = 0;
        for (int i = 0; i < MAX_DROPS; i++) {
            const drop_t *d = &w->drops[i];
            sf_np_drop m;
            if (!d->active || !d->item || (int)d->item->cat != cat || d->net_id <= 0 || drop_to_msg(d, map, &m) < 0) continue;
            sf_np_snapitem *s = &it[cnt++];
            s->id = d->net_id; s->item = m.item; s->x = d->x; s->y = d->y;
            s->identified = cat == 4 ? (d->item->id == 0 ? d->amount : d->st.amount) : m.identified;
            s->export_len = m.export_len;
            memcpy(s->exp, m.exp, sizeof s->exp);
        }
        int r = cnt ? sf_np_enc_snapitems(buf, cap, info, it, cnt) : 0;
        free(it);
        return r > 0 ? r : 0;
    }
    if (info == SF_NI_SNAP_OBJ0 || info == SF_NI_SNAP_OBJ1) { /* {id, x, y} of the class 0 objects / the people, by id */
        int people = info == SF_NI_SNAP_OBJ1;
        int total = people ? mc->nnpcs : mc->nobjs;
        sf_np_snaprec *r = calloc((size_t)(total ? total : 1), sizeof *r);
        if (!r) return 0;
        int cnt = 0;
        for (int i = 0; i < total && cnt < SF_NP_SNAP_MAX; i++) {
            int32_t id, x, y;
            if (people) {
                id = mc->npcs[i].id; x = mc->npcs[i].x; y = mc->npcs[i].y;
                for (int k = 0; k < MAX_NPCS; k++) /* where the person is now */
                    if (w->npcs[k].active && w->npcs[k].mct_id == id) { x = w->npcs[k].x; y = w->npcs[k].y; }
                id += 12000000;
            } else {
                id = 10000000 + mc->objs[i].id; x = mc->objs[i].x; y = mc->objs[i].y;
            }
            r[cnt++] = (sf_np_snaprec){ id, x, y, 0, 0 };
        }
        qsort(r, (size_t)cnt, sizeof *r, cmp_rec_id);
        int len = cnt ? sf_np_enc_snaplist(buf, cap, info, r, cnt) : 0;
        free(r);
        return len > 0 ? len : 0;
    }
    if (info == SF_NI_SNAP_ENEMIES) {
        sf_np_snaprec r[MAX_ENEMIES];
        int cnt = 0;
        for (int i = 0; i < MAX_ENEMIES && cnt < SF_NP_SNAP_MAX; i++) {
            const enemy_t *e = &w->enemies[i];
            int id = e->active ? enemy_wire_id(w, e) : 0;
            if (!id) continue;
            r[cnt++] = (sf_np_snaprec){ id, e->net_revive, e->x, e->y, e->hp };
        }
        qsort(r, (size_t)cnt, sizeof *r, cmp_rec_id); /* the original's list is ordered by object id */
        int len = cnt ? sf_np_enc_snaplist(buf, cap, info, r, cnt) : 0;
        return len > 0 ? len : 0;
    }
    if (info == SF_NI_SNAP_COMPANIONS) { /* the host's own companion (id 16000000 + slot) of its own map */
        if (g != n->g || !g->partner.active) return 0;
        sf_np_snaprec r = { 16000000 + 0, g->partner.x, g->partner.y, 0, 0 };
        int len = sf_np_enc_snaplist(buf, cap, info, &r, 1);
        return len > 0 ? len : 0;
    }
    if (info == SF_NI_SNAP_NETFLAGS) {
        sf_np_snaprec *r = NULL;
        int cnt = net_table_of(g, &r);
        int len = cnt ? sf_np_enc_snaplist(buf, cap, info, r, cnt) : 0;
        free(r);
        return len > 0 ? len : 0;
    }
    if (info == SF_NI_SNAP_ELIV && mc->nenemies > 0) {
        int cnt = mc->nenemies < SF_NP_SNAP_MAX ? mc->nenemies : SF_NP_SNAP_MAX;
        sf_np_snaprec *r = calloc((size_t)cnt, sizeof *r);
        if (!r) return 0;
        for (int i = 0; i < cnt; i++) {
            int alive;
            if (g->enemy_dead) alive = !g->enemy_dead[i];
            else { /* a map without a script: alive while its enemy has hit points */
                alive = 1;
                for (int k = 0; k < MAX_ENEMIES; k++)
                    if (w->enemies[k].active && w->enemies[k].mct_idx == i && w->enemies[k].hp <= 0) alive = 0;
            }
            r[i] = (sf_np_snaprec){ 14000000 + mc->enemies[i].id, alive, 0, 0, 0 };
        }
        qsort(r, (size_t)cnt, sizeof *r, cmp_rec_id);
        int len = sf_np_enc_snaplist(buf, cap, info, r, cnt);
        free(r);
        return len > 0 ? len : 0;
    }
    return 0;
}

static void apply_snapshot(play_net *n, int info, const uint8_t *d, uint32_t len) {
    sf_game *g = n->g;
    if (!len) return;
    if (info >= SF_NI_SNAP_ITEM0 && info <= SF_NI_SNAP_ITEM4) {
        sf_np_snapitem *it = calloc(MAX_DROPS, sizeof *it);
        if (!it) return;
        int cnt = sf_np_dec_snapitems(d, len, info, it, MAX_DROPS);
        int cat = info - SF_NI_SNAP_ITEM0;
        for (int i = 0; i < cnt; i++) {
            if (find_drop(g->w, it[i].id)) continue;
            int id = it[i].item, ident = it[i].identified;
            uint8_t amt[4];
            const uint8_t *exp = it[i].exp;
            int explen = it[i].export_len;
            if (cat == 4) { /* kind 4 keeps the count where the identified flag is */
                memcpy(amt, &ident, 4);
                exp = amt; explen = 4; ident = 1;
            } else if (cat == 3) { explen = 0; ident = 1; }
            drop_from_parts(n, g->w, cat, id, ident, exp, explen, it[i].x, it[i].y, it[i].id);
        }
        free(it);
    } else if (info == SF_NI_SNAP_OBJ1) { /* 0x45d5d0: a person stands where the host has it */
        sf_np_snaprec *r = calloc(SF_NP_SNAP_MAX, sizeof *r);
        if (!r) return;
        int cnt = sf_np_dec_snaplist(d, len, info, r, SF_NP_SNAP_MAX);
        for (int i = 0; i < cnt; i++)
            for (int k = 0; k < MAX_NPCS; k++)
                if (g->w->npcs[k].active && 12000000 + g->w->npcs[k].mct_id == r[i].a) { g->w->npcs[k].x = r[i].b; g->w->npcs[k].y = r[i].c; }
        free(r);
    } else if (info == SF_NI_SNAP_COMPANIONS) { /* 0x1d: the other players' companions: where they stand */
        sf_np_snaprec *r = calloc(SF_NP_SNAP_MAX, sizeof *r);
        if (!r) return;
        int cnt = sf_np_dec_snaplist(d, len, info, r, SF_NP_SNAP_MAX);
        for (int i = 0; i < cnt; i++) {
            int owner = r[i].a % 10;
            if (r[i].a >= 16000000 && owner >= 0 && owner < SF_NET_MAX_PLAYERS && owner != n->local_slot) {
                n->rc[owner].known = 1; n->rc[owner].x = r[i].b; n->rc[owner].y = r[i].c;
            }
        }
        free(r);
    } else if (info == SF_NI_SNAP_ENEMIES) {
        sf_np_snaprec *r = calloc(SF_NP_SNAP_MAX, sizeof *r);
        if (!r) return;
        int cnt = sf_np_dec_snaplist(d, len, info, r, SF_NP_SNAP_MAX);
        for (int i = 0; i < cnt; i++) {
            enemy_t *e = pnet_find_enemy(g, r[i].a);
            if (!e) continue;
            e->x = r[i].c; e->y = r[i].d; e->net_revive = r[i].b;
            if (r[i].e <= 0) { /* a corpse long gone on the host */
                e->active = 0;
                if (e->mct_idx >= 0 && e->mct_idx < g->nenemy_dead && g->enemy_dead) g->enemy_dead[e->mct_idx] = 1;
            } else {
                e->hp = r[i].e;
            }
        }
        free(r);
    } else if (info == SF_NI_SNAP_NETFLAGS && g->has_vm) {
        sf_np_snaprec *r = calloc(SF_NP_SNAP_MAX, sizeof *r);
        if (!r) return;
        int cnt = sf_np_dec_snaplist(d, len, info, r, SF_NP_SNAP_MAX);
        for (int i = 0; i < cnt; i++) sf_scr_set_net_flag(&g->vm, r[i].a, r[i].b);
        free(r);
        game_sync_objects(g);
    } else if (info == SF_NI_SNAP_ELIV && g->enemy_dead && g->w->has_mct) {
        sf_np_snaprec *r = calloc(SF_NP_SNAP_MAX, sizeof *r);
        if (!r) return;
        int cnt = sf_np_dec_snaplist(d, len, info, r, SF_NP_SNAP_MAX);
        for (int i = 0; i < cnt; i++)
            for (int k = 0; k < g->nenemy_dead && k < g->w->mct.nenemies; k++)
                if (14000000 + g->w->mct.enemies[k].id == r[i].a) g->enemy_dead[k] = !r[i].b;
        free(r);
    }
}

/* ---------------------------------------------------------------------------------------------------
 * Messages for the game (SF_NSE_MSG events)
 * ------------------------------------------------------------------------------------------------- */
/* Info 0xa on the receiver's map (0x462810 copies the eight dwords into the object): a person (12000000 + id) stands
 * where the sender's machine has it; a companion (16000000 + slot) is another player's, drawn there. */
static void apply_companion_pos(play_net *n, const sf_np_companion *m) {
    sf_game *g = n->g;
    if (m->id >= 12000000 && m->id < 14000000) {
        for (int k = 0; k < MAX_NPCS; k++) {
            npc_t *p = &g->w->npcs[k];
            if (p->active && 12000000 + p->mct_id == m->id) { p->x = m->x; p->y = m->y; p->dir = m->facing & 7; }
        }
    } else if (m->id >= 16000000 && m->id < 17000000) {
        int owner = m->id % 10;
        if (owner >= 0 && owner < SF_NET_MAX_PLAYERS && owner != n->local_slot) {
            n->rc[owner].known = 1;
            n->rc[owner].x = m->x; n->rc[owner].y = m->y;
            n->rc[owner].dir = m->facing & 7;
            n->rc[owner].passive = m->toggle != 0;
        }
    }
}

static int nlog_on(void) {
    static int on = -1;
    if (on < 0) on = getenv("OPENSF_NET_LOG") != NULL;
    return on;
}
#define NETLOG(...) do { if (nlog_on()) { fprintf(stderr, "netlog: " __VA_ARGS__); fputc('\n', stderr); } } while (0)

static void handle_msg(play_net *n, const sf_nsev *ev, const sf_ns_player *pl) {
    sf_game *g = n->g;
    int host = n->mode == 1, from = ev->slot;
    if (ev->info != SF_NI_POS && ev->info != SF_NI_WALK) NETLOG("tick %u msg info 0x%x slot %d len %u", n->tick, ev->info, ev->slot, ev->len);
    switch (ev->info) {
    case SF_NI_MAPCHG: { /* another player moved: the spawn is looked up on every machine that has the map */
        sf_np_mapchg m;
        if (sf_np_dec_mapchg(ev->data, ev->len, &m) != 0) break;
        if (m.to_map != n->lmap) break;
        int32_t x = m.x, y = m.y;
        int dir = 0;
        if (m.entry != -1 && !spawn_pos(g->w, m.slot, m.entry, m.base, &x, &y, &dir)) {
            x = pl[m.slot].x; y = pl[m.slot].y;
        } else if (m.entry == -1) {
            dir = pl[m.slot].facing & 7;
        }
        sf_nsess *s = netio_lock(n->io);
        sf_nsess_place_remote(s, m.slot, x, y, dir);
        netio_unlock(n->io);
        break;
    }
    case SF_NI_ITEM_DROP: {
        sf_np_drop m;
        if (sf_np_dec_drop(ev->data, ev->len, &m) != 0) break;
        if (host) { /* 0x41aa80: the host numbers it and tells everyone, the dropper included */
            m.drop = next_drop_id(n, m.map);
            NETLOG("drop from slot %d map %d (local %d) cat %d item %d at %d,%d", from, m.map, n->lmap, m.category, m.item, m.x, m.y);
            sf_world *dw = world_of_map(n, m.map); /* a map of a client: its own world holds the item */
            if (dw) {
                int explen = m.export_len;
                int slot = drop_from_parts(n, dw, m.category, m.item, m.identified, m.exp, explen, m.x, m.y, m.drop);
                if (slot < 0) { NETLOG("drop: item %d/%d unknown to the bank", m.category, m.item); break; }
            }
            uint8_t buf[SF_NP_DROP_HDR + 4 + SF_NP_EXPORT_MAX];
            int len = sf_np_enc_drop(buf, sizeof buf, &m);
            if (len > 0) send_to(n, -1, 0, SF_NI_ITEM_DROP, buf, (uint32_t)len, -1, 0);
        } else if (m.map == n->lmap && m.drop > 0 && !find_drop(g->w, m.drop)) { /* 0x418a80 */
            drop_from_parts(n, g->w, m.category, m.item, m.identified, m.exp, m.export_len, m.x, m.y, m.drop);
        }
        break;
    }
    case SF_NI_ITEM_PICKUP: {
        sf_np_pickup m;
        if (sf_np_dec_pickup(ev->data, ev->len, &m) != 0) break;
        if (host) { /* 0x41ab20: the host arbitrates by deleting the object */
            if (m.picker != from) break; /* OpenSF: a client picks for itself */
            sf_world *pw = world_of_map(n, m.map);
            drop_t *d = pw ? find_drop(pw, m.drop) : NULL;
            uint8_t b[SF_NP_PICKUP_SZ];
            if (d) {
                d->active = 0;
                sf_np_enc_pickup(b, sizeof b, &m);
                send_to(n, -1, 0, SF_NI_ITEM_PICKUP, b, sizeof b, -1, 0);
            } else {
                m.drop = -1; /* a refusal, to the picker only */
                sf_np_enc_pickup(b, sizeof b, &m);
                send_to(n, from, 0, SF_NI_ITEM_PICKUP, b, sizeof b, -1, 0);
            }
        } else if (m.picker == n->local_slot) { /* 0x418b00 */
            int32_t want = n->pend_drop;
            n->pend_drop = 0;
            drop_t *d = m.drop > 0 && m.map == n->lmap ? find_drop(g->w, m.drop) : NULL;
            if (want && d && m.drop == want) {
                n->granting = 1;
                int took = game_pickup(g, d, g->au);
                n->granting = 0;
                if (!took) d->net_id = -1; /* the pack could not take it: dropped again (info 0xb) */
                else d->net_id = 0;
            } else if (d) {
                d->net_pending = 0;
            }
        } else { /* somebody else has it: ours is gone and so is a pending request for it */
            if (n->pend_drop == m.drop) n->pend_drop = 0;
            drop_t *d = m.map == n->lmap ? find_drop(g->w, m.drop) : NULL;
            if (d) d->active = 0;
        }
        break;
    }
    case SF_NI_HURT: {
        sf_np_hurt m;
        if (sf_np_dec_hurt(ev->data, ev->len, &m) != 0) break;
        sf_game *hg = host ? game_of_map(n, m.map) : (m.map == n->lmap ? g : NULL);
        if (!hg) break;
        enemy_t *e = find_enemy_w(hg->w, m.enemy);
        if (!e || e->hp <= 0) { NETLOG("hurt: enemy %d not found or dead (map %d, local %d)", m.enemy, m.map, n->lmap); break; }
        if (host) { /* 0x41bfa0 */
            if (m.attacker % 10 != from || m.damage <= 0) break; /* OpenSF: a client hits as itself */
            int ix = m.attacker & 3;
            NETLOG("hurt: enemy %d hp %d damage %d attacker %d", m.enemy, e->hp, m.damage, m.attacker);
            e->net_dmg[ix] += m.damage < e->hp ? m.damage : e->hp;
            e->hp -= m.damage;
            if (e->hp <= 0) {
                e->net_killer = m.attacker % 10;
                e->net_spell = m.spell;
                e->dealt = e->net_dmg[n->local_slot & 3]; /* the host's own share of the experience */
                enemy_net_kill(hg, e, m.x, m.y);
            } else if (!m.companion) {
                double dx = (double)m.x - e->x, dy = (double)m.y - e->y;
                if (dx * dx + dy * dy >= 300.0 * 300.0) { e->x = m.x; e->y = m.y; } /* the leash */
            }
            uint8_t b[SF_NP_HURT_SZ];
            sf_np_enc_hurt(b, sizeof b, &m);
            sf_nsess *s = netio_lock(n->io);
            for (int i = 1; i < SF_NET_MAX_PLAYERS; i++) /* every human whose slot is not [1] and on the map */
                if (i != m.attacker && pl[i].in_use && pl[i].map == m.map)
                    sf_nsess_send(s, i, 0, SF_NI_HURT, b, sizeof b, -1, 0);
            netio_unlock(n->io);
        } else { /* 0x419ad0 */
            e->hp -= m.damage;
            if (e->hp < 1) e->hp = 1;
            e->x = m.x; e->y = m.y;
        }
        break;
    }
    case SF_NI_DEATH: {
        sf_np_death m;
        if (sf_np_dec_death(ev->data, ev->len, &m) != 0) break;
        if (host) { /* 0x41c300: relayed (an enemy or companion to everyone, a player's fall to the others) */
            if (m.d[1] == 0 && m.d[2] != from) break; /* OpenSF: a client falls as itself */
            uint8_t b[SF_NP_DEATH_SZ];
            sf_np_enc_death(b, sizeof b, &m);
            sf_nsess *s = netio_lock(n->io);
            for (int i = 1; i < SF_NET_MAX_PLAYERS; i++)
                if (pl[i].in_use && !(m.d[1] == 0 && i == m.d[2]))
                    sf_nsess_send(s, i, 0, SF_NI_DEATH, b, sizeof b, -1, 0);
            netio_unlock(n->io);
        } else if (m.d[0] == n->lmap && m.d[1] == 1) { /* 0x419bb0 */
            enemy_t *e = pnet_find_enemy(g, m.d[2]);
            if (!e || e->hp <= 0) NETLOG("death: enemy %d not found or dead", m.d[2]);
            if (e && e->hp > 0) {
                for (int k = 0; k < 4; k++) e->net_dmg[k] = m.d[5 + k];
                e->net_killer = m.d[4] & 3;
                e->net_spell = m.d[9];
                e->dealt = e->net_dmg[n->local_slot & 3]; /* each machine pays out its own share */
                enemy_net_kill(g, e, m.d[10], m.d[11]);
            }
        }
        break;
    }
    case SF_NI_REVIVE: { /* 0x418880 */
        sf_np_revive m;
        if (sf_np_dec_revive(ev->data, ev->len, &m) != 0 || m.map != n->lmap) break;
        game_net_revive(g, m.enemy, m.x, m.y, m.facing);
        enemy_t *e = pnet_find_enemy(g, m.enemy);
        if (e) e->net_revive = m.counter;
        break;
    }
    case SF_NI_NETFLAG: { /* 0x418fb0 */
        sf_np_netflag m;
        if (sf_np_dec_netflag(ev->data, ev->len, &m) != 0 || host) break;
        if (m.who < 0) { /* the quest-completed jingle: marker 1 becomes 2 and message clip 0x42 plays */
            if (m.value >= 0 && m.value < SF_SCR_NQUEST && g->globals.quest[m.value] == 1) {
                g->globals.quest[m.value] = 2;
                if (g->au) audio_play_sfx_at(g->au, 0x42, 0.7f, g->px, g->py, -1, -1, 1); /* 0x417260(0, 0x42): the global clip */
            }
            break;
        }
        if (!g->has_vm) break;
        if (m.who >= 0 && m.map == n->lmap) {
            sf_scr_recv_netflag(&g->vm, m.who, m.value);
            game_sync_objects(g);
        }
        break;
    }
    case SF_NI_SCRIPT_REQ: { /* 0x41bf00: the host runs the block for the sender */
        sf_np_scriptreq m;
        if (sf_np_dec_scriptreq(ev->data, ev->len, &m) != 0 || !host) break;
        if (m.slot != from || !pl[from].in_use || pl[from].map != m.map) break;
        sf_game *sg = game_of_map(n, m.map);
        if (!sg || !sg->has_vm) break;
        if (m.kind == 0) sf_scr_run(&sg->vm, SF_SCS_ST_CHECK, m.id);
        else if (m.kind == 6) sf_scr_run(&sg->vm, SF_SCS_ST_ROUTIN, m.id);
        break;
    }
    case SF_NI_ACTION: { /* 0x41cbe0's explicit blocks: another player's mine (0x2c lay, 0x2d detonate); the portal is read from the session */
        sf_np_action a;
        if (sf_np_dec_action(ev->data, ev->len, &a) != 0) break;
        int owner = a.d[2], code = a.d[3];
        if (owner < 0 || owner >= SF_NET_MAX_PLAYERS || owner == n->local_slot) break;
        if (code == 0x2c) {
            for (int k = 0; k < 16; k++) /* "unless a mine with that owner and serial exists" */
                if (n->rm[k].on && n->rm[k].owner == owner && n->rm[k].serial == a.d[8]) goto have;
            for (int k = 0; k < 16; k++)
                if (!n->rm[k].on) { n->rm[k].on = 1; n->rm[k].owner = owner; n->rm[k].serial = a.d[8]; n->rm[k].map = a.d[0];
                                    n->rm[k].x = a.d[9]; n->rm[k].y = a.d[10]; n->rm[k].age = 0; break; }
        have:;
        } else if (code == 0x2d) {
            for (int k = 0; k < 16; k++)
                if (n->rm[k].on && n->rm[k].owner == owner && n->rm[k].serial == a.d[8]) n->rm[k].on = 0;
        }
        break;
    }
    case SF_NI_COMPANION: { /* 0x41c6b0 (host: relays) / 0x418940 (client): a companion or a person moved */
        sf_np_companion m;
        if (sf_np_dec_companion(ev->data, ev->len, &m) != 0) break;
        if (host && m.id % 10 != from) break; /* OpenSF: a client streams its own companion only */
        if (m.map == n->lmap || (host && m.id >= 16000000)) apply_companion_pos(n, &m);
        if (!host) break;
        sf_nsess *s = netio_lock(n->io);
        for (int i = 1; i < SF_NET_MAX_PLAYERS; i++)
            if (i != m.id % 10) sf_nsess_send(s, i, 2, SF_NI_COMPANION, ev->data, ev->len, m.id, 1);
        netio_unlock(n->io);
        break;
    }
    default:
        if (!host && sf_np_snap_bit(ev->info)) apply_snapshot(n, ev->info, ev->data, ev->len);
        break;
    }
}

/* ---------------------------------------------------------------------------------------------------
 * The tick
 * ------------------------------------------------------------------------------------------------- */
static void players_text(play_net *n, const sf_ns_player *pl, sf_game *g, int map) {
    /* the ESC window's rows (0x4103c0): "%s[%-*s Lv.%3d] %s", the label, the name padded to the longest, the level,
     * the map; the local player is "PLAYER  :", the others HOST / CLIENT 1..3 */
    static const char *const label[4] = { "HOST    :", "CLIENT 1:", "CLIENT 2:", "CLIENT 3:" };
    int w = 0;
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++)
        if (pl[i].in_use && (int)strlen(pl[i].name) > w) w = (int)strlen(pl[i].name);
    g_net_esc.n = 0;
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) {
        if (!pl[i].in_use) continue;
        int lv = i == n->local_slot ? g->level : (int)(pl[i].rec.stat[24 + 4 * SF_SSV_LEVEL] | pl[i].rec.stat[25 + 4 * SF_SSV_LEVEL] << 8);
        char mapname[64];
        if (pl[i].map == map && g->w->map_name[0]) snprintf(mapname, sizeof mapname, "%s", g->w->map_name);
        else snprintf(mapname, sizeof mapname, "%08d", pl[i].map);
        snprintf(g_net_esc.line[g_net_esc.n], sizeof g_net_esc.line[0], "%s[%-*s Lv.%3d] %.40s",
                 i == n->local_slot ? "PLAYER  :" : label[i], w, pl[i].name, lv, mapname);
        g_net_esc.n++;
    }
}

/* ---------------------------------------------------------------------------------------------------
 * Companions and people on the wire (info 0xa, line 2)
 * ------------------------------------------------------------------------------------------------- */

/* The town a map belongs to (its Mct's parent), cached: the other end of a Transport portal stands in it. */
static int map_parent(play_net *n, int map) {
    for (int i = 0; i < n->nparent; i++)
        if (n->parent[i][0] == map) return n->parent[i][1];
    char sdir[1600], path[2048];
    snprintf(sdir, sizeof sdir, "%.1536s/Scenario/%08d", n->gamedir, map);
    sf_mct m;
    int town = -1;
    if (sf_path_ci(path, sizeof path, sdir, "Scenario.Mct") && sf_mct_load(&m, path) == 0) { town = m.parent_id; sf_mct_free(&m); }
    if (n->nparent < 8) { n->parent[n->nparent][0] = map; n->parent[n->nparent][1] = town; n->nparent++; }
    return town;
}

/* The other players' portals and mines for this tick: ends on this map, and their ages. */
static void portals_update(play_net *n, const sf_ns_player *pl) {
    sf_np_portal po[4];
    sf_nsess *s = netio_lock(n->io);
    memcpy(po, s->portals, sizeof po);
    netio_unlock(n->io);
    for (int k = 0; k < 4; k++) {
        if (!po[k].active || k == n->local_slot) { n->rpo[k].on = 0; continue; }
        if (!n->rpo[k].on || n->rpo[k].map != po[k].map || n->rpo[k].x != po[k].x || n->rpo[k].y != po[k].y) {
            n->rpo[k].on = 1; n->rpo[k].map = po[k].map; n->rpo[k].x = po[k].x; n->rpo[k].y = po[k].y; n->rpo[k].age = 0;
            n->rpo[k].town = map_parent(n, po[k].map);
        }
        n->rpo[k].age++;
    }
    for (int k = 0; k < 16; k++) { /* a mine goes with its owner leaving the map (0x42fef0) */
        if (!n->rm[k].on) continue;
        if (!pl[n->rm[k].owner].in_use || pl[n->rm[k].owner].map != n->rm[k].map || (n->mode != 1 && n->rm[k].map != n->lmap)) n->rm[k].on = 0;
        else n->rm[k].age++;
    }
}

/* What the local machine sends: a client its own companion whenever it moved (0x462980, `disc` = the companion id, replace),
 * the host the people that wander, every 150 ticks (what the original host sends, captured). */
static void companion_send(play_net *n, int running) {
    sf_game *g = n->g;
    if (!running || n->waiting || n->local_slot < 0) return;
    if (n->mode == 2) {
        const partner_t *pt = &g->partner;
        if (!pt->active) { n->cs_have = 0; return; }
        if (n->cs_have && n->cs_x == pt->x && n->cs_y == pt->y && n->cs_dir == pt->dir && n->cs_map == n->lmap) return;
        n->cs_have = 1; n->cs_x = pt->x; n->cs_y = pt->y; n->cs_dir = pt->dir; n->cs_map = n->lmap;
        sf_np_companion m = { n->lmap, 16000000 + n->local_slot, 0, pt->x, pt->y, pt->dir & 7, 0, pt->passive };
        uint8_t b[SF_NP_COMPANION_SZ];
        if (sf_np_enc_companion(b, sizeof b, &m) < 0) return;
        send_to(n, -1, 2, SF_NI_COMPANION, b, sizeof b, m.id, 1);
    } else if (n->mode == 1 && n->tick % 150 == 5) {
        for (int k = 0; k < MAX_NPCS; k++) {
            const npc_t *p = &g->w->npcs[k];
            if (!p->active || !p->wander) continue;
            sf_np_companion m = { n->lmap, 12000000 + p->mct_id, 100000000, p->x, p->y, p->dir & 7, 0, 0 };
            uint8_t b[SF_NP_COMPANION_SZ];
            if (sf_np_enc_companion(b, sizeof b, &m) < 0) continue;
            send_map(n, -1, n->lmap, 2, SF_NI_COMPANION, b, sizeof b);
        }
    }
}

/* The other players' companions on this machine: from the record (kind, knocked out), a position from info 0xa or the
 * snapshot, else it follows its owner like the original's own does (the host does not stream its companion). */
static void rcomp_tick(play_net *n, int i, const sf_ns_player *v) {
    sf_game *g = n->g;
    typeof(n->rc[0]) *r = &n->rc[i];
    int kind = stat_i32(&v->rec, 74), down = stat_i32(&v->rec, 77);
    if (n->tick % 90 == 0) NETLOG("companion of %d: kind %d down %d tbd %d known %d at %d,%d", i, kind, down, g->items->has_tbd, n->rc[i].known, (int)n->rc[i].x, (int)n->rc[i].y);
    sf_partner_look look;
    if (!g->items->has_tbd || kind < 0 || kind >= SF_PARTNER_COUNT || down > 0 || sf_partner_look_get(&g->items->tbd, kind, &look) != 0) {
        r->present = 0;
        return;
    }
    if (!n->rca[i].loaded || n->rca_kind[i] != look.folder) {
        char dir[1600];
        if (n->rca[i].loaded) free_char(&n->rca[i]);
        snprintf(dir, sizeof dir, "%.1536s/Character/PARTNER/%08d", n->gamedir, (int)look.folder);
        if (load_char(dir, "Animation", &n->rca[i]) != 0) { r->present = 0; return; }
        n->rca_kind[i] = look.folder;
    }
    r->look = look;
    if (!r->present) NETLOG("companion of %d appears (folder %d)", i, look.folder);
    if (!r->present) { /* first seen: beside the owner (0x10's byte 0x15: the companion goes to x + 200, y + 200) */
        r->present = 1;
        r->cx = r->known ? r->x : v->x + 200;
        r->cy = r->known ? r->y : v->y + 200;
    }
    int32_t tx = r->x, ty = r->y;
    if (!r->known) { /* nothing was said: it stays within reach of the owner */
        double dx = v->x - r->cx, dy = v->y - r->cy;
        double d = sqrt(dx * dx + dy * dy);
        if (d > 350.0) { tx = v->x - (int32_t)(dx / d * 150.0); ty = v->y - (int32_t)(dy / d * 150.0); }
        else { tx = r->cx; ty = r->cy; }
    }
    double dx = tx - r->cx, dy = ty - r->cy, d = sqrt(dx * dx + dy * dy);
    double step = 600.0 * SF_TICK_S;
    if (d > 4000.0) { r->cx = tx; r->cy = ty; d = 0; }
    if (d > step) {
        r->cx += (int32_t)(dx / d * step);
        r->cy += (int32_t)(dy / d * step);
        r->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
        r->anim = SF_PT_ANIM_RUN;
        r->t += 1.0f;
    } else {
        r->cx = tx; r->cy = ty;
        r->anim = SF_PT_ANIM_IDLE;
        r->t += 0.5f;
    }
}

/* The maps with clients but not the host, after the host's own (which ones have a player is read from the session). */
static void foreign_tick(play_net *n, const sf_ns_player *pl) {
    for (int k = n->nfg - 1; k >= 0; k--) {
        int here = 0;
        for (int i = 1; i < SF_NET_MAX_PLAYERS; i++) here |= pl[i].in_use && pl[i].map == n->fg[k].map;
        if (!here) { foreign_drop(n, k, 1); continue; }
        sf_game *f = n->fg[k].g;
        pnet_apply(n, f->w, n->fg[k].map);
        game_foreign_tick(f);
        flush_drops(n, n->fg[k].map, f->w);
        if (nlog_on() && n->tick % 30 == 0) {
            char t[400];
            int at = 0, drops = 0;
            for (int i = 0; i < MAX_DROPS; i++) drops += f->w->drops[i].active != 0;
            for (int i = 0; i < MAX_ENEMIES && at < 360; i++) {
                const enemy_t *e = &f->w->enemies[i];
                if (e->active) at += snprintf(t + at, sizeof t - (size_t)at, " %d,%d:%d", (int)e->x, (int)e->y, (int)e->hp);
            }
            NETLOG("map %d without the host: drops %d, enemies%.*s", n->fg[k].map, drops, at, t);
        }
    }
}

int pnet_tick(play_net *n, const pnet_in *in) {
    if (!n->io) return 0;
    sf_game *g = in->g;
    n->g = g;
    n->tick++;
    n->lmap = in->map;
    n->lx = in->px; n->ly = in->py;
    netio_tick(n->io);
    /* what we send: the walk and position streams (not while a map change waits), the equipment, the action */
    if (!n->waiting) netio_local_tick(n->io, n->tick, in->map, in->px, in->py, in->pdir, in->move, in->tx, in->ty);
    sf_ns_player pl[SF_NET_MAX_PLAYERS];
    int running;
    n->local_slot = netio_players(n->io, pl, &running);
    if (n->local_slot >= 0) { g->net_slot = n->local_slot; g_spawn_slot = n->local_slot; }
    if (n->local_slot >= 0 && running && n->tick % 15 == 1) { /* 0x452910 after anything that changes what is worn */
        sf_np_equip eq;
        uint8_t eb[SF_NP_EQUIP_SZ];
        local_equip(in, &eq, n->local_slot);
        sf_np_enc_equip(eb, sizeof eb, &eq);
        /* what changes the worn set is another item, not a durability that wears down: compare the ids only */
        if (n->have_eq && memcmp(eq.id, n->eq_sent_id, sizeof eq.id)) {
            sf_nsess *s = netio_lock(n->io);
            sf_nsess_send_equip(s, &eq);
            netio_unlock(n->io);
        }
        memcpy(n->eq_sent_id, eq.id, sizeof eq.id);
        n->have_eq = 1;
    }
    if (n->local_slot >= 0 && running && in->panim != n->last_panim && !n->waiting) {
        int code = 0;
        if (in->panim == P_ANIM_ATK) code = in->inv && in->inv->eq[SF_EQUIP_WEAPON] ? 8 : 7;
        else if (in->panim == P_ANIM_HURT) code = 4;
        else if (in->panim == P_ANIM_DIE) code = 5;
        else if (in->panim == P_ANIM_CAST && in->spell >= 0) { /* the state code is 0x16 + the spell's index, Transport is 0x16 */
            code = 0x16 + in->spell;
            if (in->spell == 0) { n->xport_wait = 4; code = 0; } /* its portal opens on the state's first tick: sent with the spot */
        }
        if (code) { /* 0x452bc0, the automatic shape: map, serial, slot, state, facing, the spot */
            sf_np_action a;
            memset(&a, 0, sizeof a);
            a.d[0] = in->map; a.d[1] = pl[n->local_slot].serial; a.d[2] = n->local_slot; a.d[3] = code;
            a.d[5] = in->pdir; a.d[8] = -1; a.d[11] = in->px; a.d[12] = in->py;
            if (in->panim == P_ANIM_CAST) { a.d[9] = in->cast_x; a.d[10] = in->cast_y; } /* the cast states' target point */
            sf_nsess *s = netio_lock(n->io);
            sf_nsess_send_action(s, &a, 1);
            netio_unlock(n->io);
        }
        if (in->panim == P_ANIM_DIE) { /* 0x13 kind 0: the fall, sent by the dying player's machine */
            sf_np_death d;
            memset(&d, 0, sizeof d);
            d.d[0] = in->map; d.d[1] = 0; d.d[2] = n->local_slot;
            uint8_t db[SF_NP_DEATH_SZ];
            sf_np_enc_death(db, sizeof db, &d);
            send_to(n, -1, 0, SF_NI_DEATH, db, sizeof db, -1, 0);
        }
    }
    if (n->xport_wait > 0 && n->local_slot >= 0 && running) { /* Transport: the portal's spot is in the cast's dwords 9 and 10 */
        n->xport_wait--;
        if (g->tportal.active && g->tportal.scen == in->map) {
            sf_np_action a;
            memset(&a, 0, sizeof a);
            a.d[0] = in->map; a.d[1] = pl[n->local_slot].serial; a.d[2] = n->local_slot; a.d[3] = 0x16;
            a.d[5] = in->pdir; a.d[8] = -1; a.d[9] = g->tportal.x; a.d[10] = g->tportal.y; a.d[11] = in->px; a.d[12] = in->py;
            sf_nsess *s = netio_lock(n->io);
            sf_nsess_send_action(s, &a, 1);
            netio_unlock(n->io);
            n->xport_wait = 0;
        }
    }
    n->last_panim = in->panim;
    flush_drops(n, n->lmap, g->w);
    companion_send(n, running);

    /* events */
    sf_nsev ev;
    int err = 0;
    while (netio_event(n->io, &ev)) {
        switch (ev.kind) {
        case SF_NSE_JOINED:
            if (ev.slot >= 0 && ev.slot < SF_NET_MAX_PLAYERS) {
                snprintf(n->names[ev.slot], sizeof n->names[0], "%s", pl[ev.slot].name);
                if (n->mode == 1 || n->ready) { /* 0x419f60 / 0x418640: the login line, in the top-left log */
                    char t[96];
                    snprintf(t, sizeof t, "Player [%s] login to this world.", pl[ev.slot].name);
                    top_add(n, t, 0xe0, 0xe0, 0x40);
                }
            }
            break;
        case SF_NSE_LEFT:
            if (ev.slot >= 0 && ev.slot < SF_NET_MAX_PLAYERS) {
                char t[96];
                snprintf(t, sizeof t, "Player [%s] logout from this world.", n->names[ev.slot]);
                top_add(n, t, 0xe0, 0xe0, 0x40);
                n->rp[ev.slot].active = 0;
                memset(&n->say[ev.slot], 0, sizeof n->say[0]);
                nlog_init(&n->say[ev.slot], 4, 50);
            }
            break;
        case SF_NSE_READY: {
            n->ready = 1;
            g->net_slot = ev.slot;
            g_spawn_slot = ev.slot;
            uint8_t ip[4];
            netio_my_ip(n->io, ip);
            n->banner = 300;
            snprintf(n->banner_text, sizeof n->banner_text, "CLIENT IP Address : %03d.%03d.%03d.%03d", ip[0], ip[1], ip[2], ip[3]);
            /* the join put us on the spawn of slot 0 (the slot was unknown while the map loaded): stand on our own */
            int32_t x, y;
            int dir;
            if (g->entry_spawn >= 0 && spawn_pos(g->w, ev.slot, g->entry_spawn, -1, &x, &y, &dir)) {
                n->tp_set = 1; n->tp_x = x; n->tp_y = y; n->tp_dir = dir;
            }
            break;
        }
        case SF_NSE_FAILED:
            err = n->ready ? 2 : 1; /* a lost link is error 2 (0x41c7b0), a failed join error 1 (0x41d970) */
            break;
        case SF_NSE_CHAT: {
            if (ev.channel == 0) say_add(n, ev.slot, ev.text, ev.col[0], ev.col[1], ev.col[2]);
            else top_add(n, ev.text, ev.col[0], ev.col[1], ev.col[2]);
            break;
        }
        case SF_NSE_SYNCED:
            n->waiting = 0;
            if (n->entry_pending) { /* the map's entry scripts run now (0x418ea0 -> 0x4304b0) */
                n->entry_pending = 0;
                if (g->has_vm) sf_scr_run(&g->vm, SF_SCS_ST_ENTRYSCENARIO, -1);
            }
            break;
        case SF_NSE_MSG:
            handle_msg(n, &ev, pl);
            break;
        default: break;
        }
        sf_nsev_free(&ev);
    }
    if (n->mode == 2 && n->ready && !running) err = 2;
    n->running = running;
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++)
        if (pl[i].in_use) snprintf(n->names[i], sizeof n->names[0], "%s", pl[i].name);
    players_text(n, pl, g, in->map);
    if (n->local_slot >= 0 && running) portals_update(n, pl);
    nlog_tick(&n->top);
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) nlog_tick(&n->say[i]);
    if (n->banner > 0) n->banner--;

    static int net_log = -1;
    if (net_log < 0) { /* 1: every 30 ticks, 2: every tick */
        const char *nl = getenv("OPENSF_NET_LOG");
        net_log = !nl ? 0 : atoi(nl) > 1 ? 1 : 30;
    }
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) {
        sf_game *rg = pl[i].in_use && running && i != n->local_slot ? pl[i].map == in->map ? g : n->mode == 1 ? foreign_game(n, pl[i].map) : NULL : NULL;
        if (rg && n->rp[i].active && n->rp[i].map != pl[i].map) { n->rp[i].active = 0; n->rc[i].present = 0; n->rc[i].known = 0; }
        if (!rg) { n->rp[i].active = 0; n->rc[i].present = 0; n->rc[i].known = 0; continue; }
        typeof(n->rp[0]) *r = &n->rp[i];
        if (!r->active || pl[i].hard_updates != r->hard_seen) { /* a hard position: stand there */
            if (!r->active) { r->anim = 0; r->t = 0; r->act = 0; r->soft_seen = pl[i].soft_updates; }
            r->active = 1;
            r->map = pl[i].map;
            r->act = 0; r->anim = 0; /* state 1: a fallen player who came back stands again */
            r->hard_seen = pl[i].hard_updates;
            remote_place(n, i, pl[i].x, pl[i].y, pl[i].facing);
        }
        r->sex = pl[i].rec.stat[24] != 0; /* stats[0] is the sex */
        rcomp_tick(n, i, &pl[i]);
        if (r->eq_seen != pl[i].eq_updates || !r->inv) {
            r->eq_seen = pl[i].eq_updates;
            rebuild_inv(n, i, &pl[i].eq);
        }
        r->step = remote_stats(n, i, &pl[i].rec);
        if (r->act_seen != pl[i].act_updates) { /* 0x41cbe0: a state code below 0x2c: play it, standing on the spot */
            r->act_seen = pl[i].act_updates;
            int code = pl[i].act[3];
            const char_assets *ca = ca_for(n, r->sex);
            int d8;
            int a = ca ? anim_of_state(code, ca, &d8) : -1;
            if (a >= 0) {
                r->act = 1; r->act_code = code; r->anim = a; r->t = 0;
                r->dir = d8 ? 8 : (pl[i].act[5] & 7);
            } else if (code == 1 || code == 2 || code == 3) {
                r->act = 0;
            }
            r->x = pl[i].act[11]; r->y = pl[i].act[12]; /* the packet snaps the body to its spot */
            r->walking = 0;
        }
        if (net_log && n->tick % (unsigned)net_log == 0)
            fprintf(stderr, "netlog: tick %u remote %d [%s] at %d,%d dir %d anim %d act %d (target %d,%d move %d)\n", n->tick, i,
                    pl[i].name, (int)r->x, (int)r->y, r->dir, r->anim, r->act, (int)pl[i].tx, (int)pl[i].ty, (int)pl[i].move);
        remote_walk(n, rg, i, &pl[i]);
    }
    if (n->mode == 1 && running) foreign_tick(n, pl);
    return err;
}

int pnet_waiting(const play_net *n) { return n->waiting; }

void pnet_map_changed(play_net *n, int from_map, int to_map, int entry, int reset, int spot, int32_t sx, int32_t sy,
                      int own_portal, int base, int32_t px, int32_t py, int pdir) {
    if (!n->io) return;
    sf_np_mapchg m = { 0, from_map, to_map, spot ? -1 : entry, reset, sx, sy, own_portal, base };
    sf_nsess *s = netio_lock(n->io);
    sf_nsess_local_mapchange(s, &m, from_map == to_map, px, py, pdir);
    n->waiting = n->mode == 2 && from_map != to_map && sf_nsess_waiting(s);
    netio_unlock(n->io);
    n->lmap = to_map;
    if (n->waiting) n->entry_pending = 1;
    else if (n->mode == 2 && n->g->has_vm) sf_scr_run(&n->g->vm, SF_SCS_ST_ENTRYSCENARIO, -1); /* the load held them back */
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) n->rp[i].active = 0;
}

void pnet_apply(play_net *n, sf_world *w, int map) {
    memset(w->remote, 0, sizeof w->remote);
    memset(w->rpartner, 0, sizeof w->rpartner);
    memset(w->rportal, 0, sizeof w->rportal);
    memset(w->rmine, 0, sizeof w->rmine);
    if (!n->io) return;
    for (int k = 0; k < 4; k++) { /* an end of another player's portal on this map: the field spot, or the town's entry 100 */
        if (!n->rpo[k].on) continue;
        int32_t x, y;
        int here = 0;
        if (n->rpo[k].map == map) { x = n->rpo[k].x; y = n->rpo[k].y; here = 1; }
        else if (n->rpo[k].town == map && w->has_mct) {
            for (int i = 0; i < w->mct.nspawns; i++)
                if (w->mct.spawns[i].id == 400 + k) { x = w->mct.spawns[i].x; y = w->mct.spawns[i].y; here = 1; break; }
        }
        if (!here) continue;
        w->rportal[k].active = 1; w->rportal[k].x = x; w->rportal[k].y = y; w->rportal[k].age = n->rpo[k].age;
        snprintf(w->rportal[k].name, sizeof w->rportal[k].name, "%s", n->names[k]);
    }
    for (int k = 0; k < 16; k++)
        if (n->rm[k].on && n->rm[k].map == map) { w->rmine[k].active = 1; w->rmine[k].x = n->rm[k].x; w->rmine[k].y = n->rm[k].y; w->rmine[k].age = n->rm[k].age; }
    for (int i = 0, q = 0; i < SF_NET_MAX_PLAYERS && q < 3; i++) { /* the companions of the other players */
        if (!n->rp[i].active || n->rp[i].map != map || !n->rc[i].present || !n->rca[i].loaded || n->rca[i].caf.nanims <= 0) continue;
        int anim = n->rc[i].anim < n->rca[i].caf.nanims ? n->rc[i].anim : 0;
        int len = caf_len(&n->rca[i].caf, anim, n->rc[i].dir);
        w->rpartner[q].active = 1;
        w->rpartner[q].x = n->rc[i].cx; w->rpartner[q].y = n->rc[i].cy;
        w->rpartner[q].dir = n->rc[i].dir; w->rpartner[q].anim = anim;
        w->rpartner[q].frame = len > 0 ? (int)n->rc[i].t % len : 0;
        w->rpartner[q].ca = &n->rca[i];
        w->rpartner[q].alive = !n->rc[i].passive; /* a knocked-out one is not present */
        w->rpartner[q].evade = n->rc[i].evade; w->rpartner[q].m_evade = n->rc[i].m_evade;
        memcpy(w->rpartner[q].tint, n->rc[i].look.tint, sizeof w->rpartner[q].tint);
        q++;
    }
    int k = 0;
    for (int i = 0; i < SF_NET_MAX_PLAYERS && k < 3; i++) {
        if (!n->rp[i].active || n->rp[i].map != map) continue;
        const char_assets *ca = ca_for(n, n->rp[i].sex);
        if (!ca) continue;
        int anim = n->rp[i].anim < ca->caf.nanims ? n->rp[i].anim : 0;
        int dir = n->rp[i].dir;
        int len = caf_len(&ca->caf, anim, dir);
        if (len <= 0) { n->rp[i].act = 0; continue; }
        int frame;
        if (n->rp[i].act) {
            frame = (int)n->rp[i].t;
            if (frame >= len) { /* the state is over: the fall holds its last frame, the rest go back to the walker */
                if (n->rp[i].act_code == 5) frame = len - 1;
                else { n->rp[i].act = 0; n->rp[i].anim = 0; n->rp[i].t = 0; anim = 0; dir = n->rp[i].dir & 7; len = caf_len(&ca->caf, 0, dir); frame = 0; }
            }
        } else {
            frame = (int)n->rp[i].t % (len > 0 ? len : 1);
            /* the two-handed and bow stance charts (0x434ef0, 0x4351f0, 0x435530) */
            int th = n->rp[i].two_hand;
            if (th) {
                int c = anim == 0 ? 23 + th : anim == 1 ? 26 : anim == 2 ? 26 + th : -1;
                if (c >= 0 && c < ca->caf.nanims && caf_len(&ca->caf, c, dir) > 0) { anim = c; len = caf_len(&ca->caf, c, dir); frame %= len; }
            }
        }
        w->remote[k].active = 1;
        w->remote[k].slot = i;
        w->remote[k].alive = !(n->rp[i].act && n->rp[i].act_code == 5);
        w->remote[k].evade = n->rp[i].evade; w->remote[k].m_evade = n->rp[i].m_evade;
        w->remote[k].x = n->rp[i].x;
        w->remote[k].y = n->rp[i].y;
        w->remote[k].dir = dir;
        w->remote[k].anim = anim;
        w->remote[k].frame = frame;
        w->remote[k].ca = ca;
        w->remote[k].inv = n->rp[i].inv;
        snprintf(w->remote[k].name, sizeof w->remote[k].name, "%s", n->names[i]);
        k++;
    }
}

/* ---------------------------------------------------------------------------------------------------
 * The overlay: logs, say lines, the IP line, the chat box
 * ------------------------------------------------------------------------------------------------- */
static uint32_t fade_col(const uint8_t c[3], int alpha) { /* no alpha text here: the colour goes towards black */
    int r = c[0] * alpha / 1000, g = c[1] * alpha / 1000, b = c[2] * alpha / 1000;
    return 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

static void fill_box(sf_surface *s, int x, int y, int w, int h, uint32_t col, int alpha) {
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < s->h; yy++)
        for (int xx = x < 0 ? 0 : x; xx < x + w && xx < s->w; xx++) {
            uint32_t *d = &s->px[(long)yy * s->pitch + xx], o = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8)
                o |= (uint32_t)sf_blend_ch((int)((*d >> sh) & 255u), (int)((col >> sh) & 255u), alpha) << sh;
            *d = o;
        }
}

void pnet_draw(play_net *n, sf_surface *s, int cam_x, int cam_y) {
    int ox = (s->w - 640) / 2;
    if (n->chat_open) { /* the edit box (0x441970 -> the text box 0x456550, drawn by 0x456bb0): (120, 372), 400 x 20 */
        int x = ox + 120, y = SCREEN_H - 480 + 372, w = 400, h = 20;
        /* channel 0: black box, text (0xe0, 0xe0, 0xe0), caret 0x80; SHIFT: (0x60, 0x20, 0x20), caret (0x40, 0x40, 0x90) */
        uint32_t bg = n->chat_channel ? 0xFF602020u : 0xFF000000u, caret = n->chat_channel ? 0xFF404090u : 0xFF808080u;
        fill_box(s, x, y, w, h, bg, 800); /* no frame; the box at opacity 800 */
        int skip = 0;
        while (text_px_width(n->chat_text + skip) > w - 14) skip++; /* the box scrolls: the end of the line stays in view */
        fill_box(s, x + 4 + text_px_width(n->chat_text + skip), y + 4, 6, 12, caret, 500); /* the caret cell, no blink */
        win_text(s, x + 4, y + 4, n->chat_text + skip, 0xFFE0E0E0u);
    }
    if (!n->io) return;
    /* the say lines over the heads (0x453530): centred on the body, 0x50 above it, newest lowest */
    for (int i = 0; i < SF_NET_MAX_PLAYERS; i++) {
        const nlog *l = &n->say[i];
        if (!l->n) continue;
        int32_t wx, wy;
        if (i == n->local_slot) { wx = n->lx; wy = n->ly; }
        else if (n->rp[i].active) { wx = n->rp[i].x; wy = n->rp[i].y; }
        else continue;
        int sx, sy;
        sf_obl_world_to_pixel(wx, wy, &sx, &sy);
        int vcx = cam_x, vcy = cam_y, u = 0, v = 0;
        zoom_mouse(&vcx, &vcy, &u, &v); /* the view's camera */
        sx = zoom_sx(sx - vcx);
        sy = zoom_sy(sy - vcy);
        for (int k = l->n - 1; k >= 0; k--) {
            int tw = text_px_width(l->l[k].text);
            int y = sy - 0x50 - k * 12;
            win_text(s, sx - tw / 2, y, l->l[k].text, fade_col(l->l[k].col, nlog_alpha(l, k)));
        }
    }
    /* the top-left log (0x453810): the oldest first, 14 px a line from y 4 */
    {
        int row = 0;
        for (int k = n->top.n - 1; k >= 0; k--, row++)
            win_text(s, ox + 4, 4 + 14 * row, n->top.l[k].text, fade_col(n->top.l[k].col, nlog_alpha(&n->top, k)));
    }
    if (n->banner > 0) { /* HOST / CLIENT IP Address, top right: 300 ticks, (0xe0, 0xe0, 0) over black */
        int tw = text_px_width(n->banner_text);
        draw_text(s, ox + 636 - tw, 5, n->banner_text, 0xFF000000u);
        draw_text(s, ox + 635 - tw, 4, n->banner_text, 0xFFE0E000u);
    }
}

int pnet_event(play_net *n, const SDL_Event *ev, SDL_Window *win, int can_open) {
    if (!n->chat_open) { /* single player too: RETURN opens the box (0x443418, no network test) */
        if (ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat && (ev->key.key == SDLK_RETURN || ev->key.key == SDLK_KP_ENTER) &&
            can_open && (!n->io || n->running)) {
            n->chat_open = 1;
            n->chat_channel = (ev->key.mod & SDL_KMOD_SHIFT) ? 1 : 0; /* SHIFT held: the line goes to every top-left log */
            n->chat_len = 0;
            n->chat_text[0] = '\0';
            if (win) SDL_StartTextInput(win);
            return 1;
        }
        return 0;
    }
    if (ev->type == SDL_EVENT_TEXT_INPUT) {
        for (const char *c = ev->text.text; *c; c++)
            if ((unsigned char)*c >= 0x20 && (unsigned char)*c < 0x7f && n->chat_len < SF_NET_CHAT_MAX) {
                n->chat_text[n->chat_len++] = *c;
                n->chat_text[n->chat_len] = '\0';
            }
        return 1;
    }
    if (ev->type != SDL_EVENT_KEY_DOWN) return ev->type == SDL_EVENT_KEY_UP;
    SDL_Keycode k = ev->key.key;
    if (k == SDLK_BACKSPACE) {
        if (n->chat_len > 0) n->chat_text[--n->chat_len] = '\0';
    } else if (k == SDLK_ESCAPE || ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && n->chat_len > 0)) {
        /* the text box answers ENTER only with some text: on an empty one it stays open (talk t04..t07) */
        /* shortcut: single player drops the line; the original shows it over the player's head (0x453700) */
        if (k != SDLK_ESCAPE && n->io) pnet_chat_send(n, n->chat_text, n->chat_channel);
        n->chat_open = 0;
        if (win) SDL_StopTextInput(win);
    }
    return 1;
}

/* The local player says something (0x4522b0 and the player's own copy printed first). */
void pnet_chat_send(play_net *n, const char *text, int channel) {
    int slot = n->local_slot < 0 ? 0 : n->local_slot;
    char line[SF_NET_CHAT_MAX + 64];
    if (channel == 0) {
        say_add(n, slot, text, 0xe0, 0xe0, 0xe0);
        sf_nsess *s = netio_lock(n->io);
        sf_nsess_send_chat(s, 0, text);
        netio_unlock(n->io);
    } else {
        snprintf(line, sizeof line, "[%s] %s", n->names[slot], text);
        top_add(n, line, 0xc0, 0xc0, 0xc0);
        sf_nsess *s = netio_lock(n->io);
        sf_nsess_send_chat(s, 1, line);
        netio_unlock(n->io);
    }
}
