/* Another human's player on this machine (network play). The original runs every player's states on every machine (0x443490,
 * 0x443a80): the message 0x10 names the state his own machine began, and from there his blows, bolts, spells, staggers and his
 * companion play out here as they do there. Only the HP is his machine's (0x443cb0) or the attacker's (0x459690) to change.
 * Here such a player is a game of its own (sf_game.home, sf_game.actor): his sheet, worn items and companion, on the shared
 * world of the map he stands on, so the rules of play_game.c serve him as they serve this machine's player. */
#include "play_net.h"
#include "../../core/netpkt.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { ST_STAGGER = 4, ST_FALL = 5, ST_BARE = 7, ST_SPIN = 0xd, ST_BOW = 0x13, ST_BOWGUN = 0x14, ST_VOLLEY = 0x15,
       ST_CAST = 0x16, ST_SONIC = ST_CAST + SF_SPELL_SONIC_BLADE, ST_LAST = 0x2b };
enum { K_SWING, K_BARE, K_WARRIOR, K_BOLT, K_VOLLEY, K_SPIN, K_CAST };

struct net_actor {
    sf_game g;
    int hp, hp_max;
    uint8_t stat[SF_NP_STAT_SZ];
    int16_t spells[22];
    int code;                     /* the state playing, 0 = none: he stands or walks */
    int pend;                     /* a state that came while another played: it starts when that one ends (+0x4a4) */
    int32_t act[14];
    int kind, n, first, last, c1, c2, step, lunge, flag, hit, done, chained, hold;
    double ang;
    int aim;                      /* enemies[] index of the state's target, -1 none */
    int32_t cx, cy;
    int vol[100], nvol;
    int ht, htime, hpush, hdelay; /* the stagger (0x435870) */
    double hang;
    int anim, dir, frame;         /* what the state draws */
    int pt_msg;                   /* a position of his companion has come (+0x60) */
    int32_t pt_x, pt_y;
    int pt_dir;
};

sf_game *actor_game(net_actor *a) { return a ? &a->g : NULL; }

static int32_t get32(const uint8_t *p) {
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

/* What the map's game may have changed since the last tick, and the sheet when a new record came. */
static void actor_sync(net_actor *a, sf_game *home, const sf_np_player *rec) {
    sf_game *g = &a->g;
    g->home = home;
    g->w = home->w;
    g->au = home->au;
    g->w->actor[g->actor - 1] = g;
    if (!memcmp(a->stat, rec->stat, sizeof a->stat) && !memcmp(a->spells, rec->spells, sizeof a->spells)) return;
    memcpy(a->stat, rec->stat, sizeof a->stat);
    memcpy(a->spells, rec->spells, sizeof a->spells);
    const int kind = g->ps.stats[SF_PS_COMPANION], down = g->ps.stats[SF_PS_COMPANION_DOWN];
    for (int i = 0; i < SF_PSTAT_NSTATS; i++) g->ps.stats[i] = get32(rec->stat + 24 + 4 * i);
    for (int i = 0; i < SF_PSTAT_NSPELLS && i < 22; i++) {
        g->ps.spell_level[i] = rec->spells[i];
        g->ps.spell_flags[i] = 3;
    }
    g->sex = g->ps.stats[0];
    if (g->partner.present && kind == g->ps.stats[SF_PS_COMPANION]) g->ps.stats[SF_PS_COMPANION_DOWN] = down; /* counted here since */
    game_player_stats(g, NULL);
    partner_setup(g);
}

net_actor *actor_new(sf_game *home, int slot, sf_inv *inv, const sf_np_player *rec, int32_t x, int32_t y, int dir) {
    net_actor *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    sf_game *g = &a->g;
    g->actor = 1 + slot;
    g->partner.passive = 1; /* as the constructor leaves every player: INACTIVE until his SPACE */
    g->inv = inv;
    inv->sel_spell = -1;
    g->items = home->items;
    g->i18n = home->i18n;
    g->ct = home->ct;
    g->gamedir = home->gamedir;
    g->shake_t = g->vis_len = g->mask_scen = -1;
    g->px = x;
    g->py = y;
    g->pdir = dir & 7;
    a->stat[0] = (uint8_t)~rec->stat[0]; /* no record yet */
    actor_sync(a, home, rec);
    sf_partner_ai_reset(&g->partner.ai, x + 200, y + 200); /* 0x10's byte 0x15 */
    partner_sync_fields(&g->partner);
    g->eff[SF_PS_HP] = a->hp = g->eff[SF_PS_HP_MAX];
    g->eff[SF_PS_MP] = g->eff[SF_PS_MP_MAX];
    g->php = &a->hp;
    g->php_max = &a->hp_max;
    return a;
}

/* He left the map (or this machine's player did): his effects go with him, they find no owner (0x42fef0). */
void actor_free(net_actor *a) {
    if (!a) return;
    sf_world *w = a->g.w;
    const int slot = a->g.actor - 1;
    if (w->actor[slot] == &a->g) w->actor[slot] = NULL;
    for (int i = 0; i < 3; i++) {
        if (w->remote[i].slot == slot) w->remote[i].active = 0;
        if (w->rpartner[i].slot == slot) w->rpartner[i].active = 0;
    }
    if (a->g.partner.ca.loaded) free_char(&a->g.partner.ca);
    free(a);
}

/* State 1: a hard position; a fallen player who came back stands again. */
void actor_stand(net_actor *a) {
    a->code = a->pend = 0;
    a->hp = a->g.eff[SF_PS_HP_MAX];
    a->g.player_down = a->g.frozen = a->g.hurt_new = 0;
}

int actor_busy(const net_actor *a) { return a->code != 0; }
int actor_fallen(const net_actor *a) { return a->code == ST_FALL; }

void actor_order(net_actor *a, const int32_t act[14]) {
    const int code = act[3];
    if (code <= 3) return; /* standing and walking come with the walk messages */
    if (code > ST_LAST || code == ST_STAGGER || code == ST_FALL) return; /* these two are not told this way */
    if (a->chained && a->code == code && a->n < 6) return; /* his chain went on here by itself; the word came a moment late */
    memcpy(a->act, act, sizeof a->act);
    a->pend = 1;
}

void actor_fall(net_actor *a) {
    if (a->code == ST_FALL) return;
    a->code = ST_FALL;
    a->pend = 0;
    a->n = 0;
    a->hp = 0;
    a->g.eff[SF_PS_HP] = 0;
    a->g.player_down = 1;
}

void actor_companion_at(net_actor *a, int32_t x, int32_t y, int dir, int passive) {
    a->pt_msg = 1;
    a->pt_x = x;
    a->pt_y = y;
    a->pt_dir = dir & 7;
    if (passive >= 0 && a->g.partner.passive != passive) partner_toggle_passive(&a->g);
}

void actor_draw(const net_actor *a, int *anim, int *dir, int *frame) {
    *anim = a->anim;
    *dir = a->dir;
    *frame = a->frame;
}
int actor_petrified(const net_actor *a) { return a->code == ST_STAGGER && a->g.hurt_mark == SF_MARK_FREEZE; }

static void sfx(sf_game *g, int clip) {
    if (g->au && clip >= 0) audio_play_sfx(g->au, clip, 1.0f);
}

static int first_chart(const sf_caf *caf, int chart, int dir, int other) { return caf_len(caf, chart, dir) > 1 ? chart : other; }

/* The first tick of a state (the entries of 0x435e60 .. 0x43f8d0). */
static void begin(net_actor *a, const sf_caf *caf, int code) {
    sf_game *g = &a->g;
    const sf_item *wp = g->inv->eq[SF_EQUIP_WEAPON];
    const int sub = wp ? wp->subtype : -1, dir = g->pdir;
    a->code = code;
    a->n = 0;
    a->first = 1;
    a->last = -1;
    a->step = a->lunge = a->flag = a->hit = a->done = a->chained = 0;
    a->c2 = -1;
    g->blow_staff = 0;
    if (code >= ST_CAST) (void)game_cast_spend_mp(g, code - ST_CAST);
    if (code == ST_SPIN) {
        a->kind = K_SPIN;
        a->n = -1;
    } else if (code == ST_BARE) {
        a->kind = K_BARE;
        a->c1 = 5;
        g->blow_staff = sub == 8 || sub == 9;
    } else if (code == 8 || code == 9 || code == 0xa || code == ST_SONIC) {
        const int kind = code == ST_SONIC ? (sub == 3 ? 9 : sub == 1 ? 0xa : 8) : code;
        a->kind = K_SWING;
        a->c1 = first_chart(caf, kind == 9 ? 15 : kind == 0xa ? 19 : 5, dir, 5);
        if (code == ST_SONIC) game_fx_at(g, 21025, g->px, g->py);
    } else if (code <= 0x12) { /* the Warrior's three blows, for a weapon of subtype 0 and of subtype 3 */
        a->kind = K_WARRIOR;
        a->step = (code - 0xb) / 3;
        a->c1 = first_chart(caf, (const int[]){ 5, 15, 0, 7, 17, 0, 8, 18 }[code - 0xb], dir, P_ANIM_ATK);
    } else if (code <= ST_VOLLEY) {
        a->kind = K_BOLT;
        a->c1 = first_chart(caf, 10, dir, P_ANIM_ATK);
        if (code == ST_BOW) game_bow_roll(g);
        else if (code == ST_VOLLEY || game_volley_roll(g)) { /* every machine rolls the Hunter's special for itself (0x437fe0) */
            a->nvol = game_volley_collect(g, a->vol);
            if (a->nvol > 0) a->kind = K_VOLLEY;
        }
    } else {
        a->kind = K_CAST;
        a->n = -1;
        a->c1 = game_cast_chart(caf, code - ST_CAST, dir);
        a->hold = game_cast_hold(g, code - ST_CAST);
        if (code - ST_CAST == SF_SPELL_IDENTIFY) game_fx_at(g, 21028, g->px, g->py);
    }
    if (a->kind == K_SWING || a->kind == K_BARE) a->c2 = a->c1 + 1;
}

static void push(sf_game *g, double ang, int32_t dist) { /* the swept mover, every other body blocking (0x414990, mask 0xff) */
    const int32_t from[2] = { g->px, g->py };
    int32_t to[2], out[2];
    sf_nav_rect bodies[MAX_ENEMIES + MAX_NPCS + 4];
    sf_geom_point_from_angle(from[0], from[1], ang, dist, &to[0], &to[1]);
    int n = game_bodies(g, 0, 0, 0xff, bodies, (int)(sizeof bodies / sizeof *bodies));
    sf_nav_move_swept(&g->w->nav, from, PLAYER_RECT, to, 0, bodies, n, 0, out);
    g->px = out[0];
    g->py = out[1];
}

static void strike_all(net_actor *a, int mode, int chart) {
    sf_game *g = &a->g;
    int tg[MAX_ENEMIES];
    if (mode == 1 && a->step == 0 && game_blow_targets(g, g->px, g->py, g->pdir, a->aim, 0, tg, 1) == 0) return;
    int n = game_blow_targets(g, g->px, g->py, g->pdir, a->aim, mode, tg, mode ? MAX_ENEMIES : 1);
    for (int k = 0; k < n; k++) {
        enemy_t *e = &g->w->enemies[tg[k]];
        const double dx = (double)e->x - g->px, dy = (double)e->y - g->py;
        g->blow_chart = chart;
        g->strike_landed = 0;
        game_strike(g, e, dx, dy, sqrt(dx * dx + dy * dy));
        if (g->strike_landed) sfx(g, SF_SFX_BLOW_LANDS);
    }
}

static double pace(const sf_game *g, int row, int step) {
    return (double)sf_pstat_step_permille(row, g->power_ticks ? SF_POWER_STEP : step) / 1000.0;
}

static int swing_clip(const sf_game *g) {
    const sf_item *wp = g->inv->eq[SF_EQUIP_WEAPON];
    return sf_sfx_weapon_swing(wp != NULL, wp ? wp->weight : 0);
}

static void spin_tick(net_actor *a, const sf_caf *caf) { /* 0x437910: charts 21, three turns of 22, 23 */
    static const int FIRST[8] = { 8, 0, 1, 2, 3, 4, 5, 6 };
    sf_game *g = &a->g;
    const int A = caf_len(caf, 21, g->pdir), B = caf_len(caf, 22, 8), C = caf_len(caf, 23, g->pdir);
    if (B < 1) { a->code = 0; return; }
    int f = 0;
    if (a->n < 0) a->n = 0;
    else f = (int)((double)++a->n * pace(g, 1, g->atk_step));
    a->dir = g->pdir;
    if (f < A) {
        a->anim = 21;
        a->frame = f;
    } else if (f < A + 3 * B) {
        a->anim = 22;
        a->frame = (FIRST[g->pdir & 7] - A + f) % B;
        a->dir = 8;
    } else {
        if (f >= A + 3 * B + C) f = A + 3 * B + C - 1;
        a->anim = 23;
        a->frame = f - 3 * B - A;
    }
    if (f >= A && f <= A + 3 * B) {
        if (a->n % 8 == 0) sfx(g, swing_clip(g));
        push(g, a->ang, 30);
        if (a->n % 6 == 0) strike_all(a, 2, 21);
    }
    if (f >= A + 3 * B + C - 1) a->done = 1;
}

static void cast_tick(net_actor *a, const sf_caf *caf) { /* 0x439730 and its siblings */
    sf_game *g = &a->g;
    const int spell = a->code - ST_CAST, len = caf_len(caf, a->c1, g->pdir);
    const float t0 = (float)a->frame;
    int f = 0;
    if (a->n < 0) a->n = 0;
    else f = (int)((double)a->n++ * game_cast_rate(g, spell));
    if (!a->hit && caf_blow(caf, a->c1, g->pdir, a->first ? 0.0f : t0, (float)f, len / 2.0f)) {
        a->hit = 1;
        /* the portal is drawn from its message, and what Identify opens is his own window */
        if (spell != SF_SPELL_TRANSPORT && spell != SF_SPELL_IDENTIFY)
            game_player_cast_blow(g, spell, a->cx, a->cy, g->pdir, 0, &a->hp, a->hp_max);
    }
    a->first = 0;
    a->anim = a->c1;
    a->dir = g->pdir;
    a->frame = f; /* actor_tick holds the picture on the last one */
    if (f >= len - 1 + a->hold) a->done = 1;
}

static void blow_tick(net_actor *a, const sf_caf *caf) { /* 0x435e60, 0x4364e0 .. 0x4372b0, 0x437fe0, 0x439140, 0x43e5e0 */
    sf_game *g = &a->g;
    const int dir = g->pdir, warrior = a->kind == K_WARRIOR;
    const double rate = pace(g, warrior ? 3 : a->kind == K_VOLLEY ? 4 : a->kind == K_BOLT ? 5 : 1, g->atk_step);
    int f = 0, blow = 0;
    if (warrior && a->step > 0) f = (int)((double)a->n++ * rate);
    else if (a->first) a->n = 0;
    else if (a->kind == K_SWING || warrior) f = (int)((double)++a->n * rate);
    else f = (int)((double)a->n++ * rate);
    a->first = 0;
    const int len1 = caf_len(caf, a->c1, dir);
    if (f < len1 && f != a->last && a->c1 < caf->nanims && caf->anims[a->c1].charts[dir].nlayers > 0) {
        const sf_caf_chart *ch = &caf->anims[a->c1].charts[dir];
        for (int i = a->last + 1; i <= f && i < ch->layers[0].ncells; i++)
            if (i >= 0 && (ch->layers[0].cells[i].status & SF_CELL_EVENT)) blow = 1;
    }
    if (warrior) {
        if (blow) a->flag = 1;
        if (!a->flag && a->lunge <= 60) {
            push(g, a->ang, a->lunge);
            a->lunge += 10;
        }
    }
    if (blow && a->code == ST_SONIC) {
        game_player_cast_blow(g, SF_SPELL_SONIC_BLADE, a->cx, a->cy, dir, 0, &a->hp, a->hp_max);
    } else if (blow && (a->kind == K_BOLT || a->kind == K_VOLLEY)) {
        g->blow_chart = -1;
        sf_geom_point_from_angle(g->px, g->py, a->ang, 10000, &g->bolt_aim_x, &g->bolt_aim_y);
        g->bolt_aim_set = 1;
        if (a->code == ST_BOW) game_fire_bow(g);
        else if (a->kind == K_BOLT || game_fire_volley(g, dir, a->vol, a->nvol) == 0) game_fire_bolt(g, a->aim, dir);
    } else if (blow) {
        if (a->kind != K_BARE) sfx(g, sf_sfx_blow_grunt(g->sex == 1, a->step));
        strike_all(a, warrior, a->c1);
    }
    if (a->n == (a->kind == K_BARE ? 5 : 6)) sfx(g, a->kind == K_BOLT || a->kind == K_VOLLEY ? SF_SFX_SHOT : swing_clip(g));
    a->last = f;
    a->anim = a->c1;
    a->dir = dir;
    int len = len1;
    if (a->c2 >= 0 && f >= len1) {
        f -= len1;
        a->anim = a->c2;
        len = caf_len(caf, a->c2, dir);
    }
    a->frame = f < len ? f : len - 1;
    if (a->frame == len - 1 && (a->c2 < 0 || a->anim == a->c2)) a->done = 1;
}

/* One tick of a player who is not this machine's, his walk aside (play_net.c remote_walk, when no state plays). */
void actor_tick(net_actor *a, sf_game *home, const sf_np_player *rec, const sf_caf *caf) {
    sf_game *g = &a->g;
    actor_sync(a, home, rec);
    a->hp_max = g->eff[SF_PS_HP_MAX];
    game_turn(home, g->actor);
    game_power_tick(g, g->au);
    for (int k = 0; k < 2; k++)
        if (g->aura_show[3 + k]) (void)get_opt_asset(g->w, g->gamedir, 11000240 + 10 * k);
    game_tick_begin(g);
    g->pshake_draw = g->pshake;
    if (g->pshake) g->pshake--;
    if (a->done) { /* the last frame has been drawn; the Warrior's first two blows go on into the next by themselves (0x4364e0) */
        const int next = a->code >= 0xb && a->code <= 0xf && a->code != ST_SPIN ? a->code + 3 : 0;
        a->done = 0;
        a->code = 0;
        if (next && !a->pend) {
            begin(a, caf, next);
            a->chained = 1;
        }
    }
    if (g->hurt_new) { /* the stagger is rolled on every machine (0x443cb0) */
        g->hurt_new = 0;
        if (a->code != ST_FALL) {
            const int32_t hx = g->px - g->hurt_fx, hy = g->py - g->hurt_fy;
            a->code = ST_STAGGER;
            a->ht = 0;
            a->htime = g->hurt_time > 0 ? g->hurt_time : 1;
            a->hpush = g->hurt_push;
            a->hdelay = g->hurt_delay;
            a->hang = sf_geom_angle_of_delta(hx, hy);
            g->frozen = g->hurt_mark == SF_MARK_FREEZE;
            if (a->hpush && (hx || hy)) g->pdir = sf_world_dir8(-hx, -hy);
        }
    }
    if (g->hurt_zero) {
        g->hurt_zero = 0;
        if (a->code == ST_STAGGER && !g->frozen) { a->ht = 0; a->htime = 1; }
    }
    if (a->pend && !a->code) { /* 0x443490: the state told starts once he is not busy */
        a->pend = 0;
        g->pdir = a->act[5] & 7;
        g->px = a->act[11];
        g->py = a->act[12];
        a->cx = a->act[9];
        a->cy = a->act[10];
        a->aim = -1;
        for (int i = 0; a->act[8] > 0 && i < MAX_ENEMIES; i++)
            if (g->w->enemies[i].active && pnet_enemy_id(home, &g->w->enemies[i]) == a->act[8]) a->aim = i;
        uint64_t bits = (uint64_t)(uint32_t)a->act[7] << 32 | (uint32_t)a->act[6];
        memcpy(&a->ang, &bits, sizeof a->ang);
        if (a->aim >= 0) a->ang = sf_geom_angle_of_delta(g->w->enemies[a->aim].x - g->px, g->w->enemies[a->aim].y - g->py);
        else if (!(a->ang >= 0.0 && a->ang < 7.0)) a->ang = sf_geom_facing_angle(g->pdir);
        begin(a, caf, a->act[3]);
    }
    if (a->code == ST_STAGGER) { /* 0x435870 */
        if (a->hpush && a->hdelay == 0 && !g->frozen) push(g, a->hang, (a->htime - a->ht) * 120 / a->htime);
        if (a->hdelay > 0) a->hdelay--;
        a->anim = P_ANIM_HURT;
        a->dir = g->pdir;
        a->frame = g->frozen ? 0 : a->ht == a->htime - 1 ? caf_len(caf, P_ANIM_HURT, g->pdir) - 1
                   : a->ht * caf_len(caf, P_ANIM_HURT, g->pdir) / a->htime;
        if (++a->ht >= a->htime) { g->frozen = 0; a->code = 0; }
    } else if (a->code == ST_FALL) { /* 0x435b60: the item and the gold are his machine's */
        if (a->n == 0) {
            sfx(g, 0xe - (g->sex ? 1 : 0));
            game_fx_dir(g, 21010, g->px, g->py, (int)(sf_rng_next(&sf_crt) % 8u));
        }
        const int len = caf_len(caf, P_ANIM_DIE, 8);
        a->anim = P_ANIM_DIE;
        a->dir = 8;
        a->frame = a->n < len ? a->n : len - 1;
        a->n++;
    } else if (a->code) {
        if (a->kind == K_SPIN) spin_tick(a, caf);
        else if (a->kind == K_CAST) cast_tick(a, caf);
        else blow_tick(a, caf);
    }
    g->hurt_mode = a->code >= ST_CAST && a->code < ST_SONIC ? SF_FLINCH_ALWAYS
                 : a->code && a->code != ST_STAGGER && a->code != ST_FALL && a->kind == K_WARRIOR && a->step <= 1 ? SF_FLINCH_ARMOR
                 : SF_FLINCH_NORMAL;
    partner_t *pt = &g->partner;
    if (a->pt_msg && pt->active && !pt->ai.busy) { /* 0x45f670: where his machine has it, when it is 300 or more away */
        a->pt_msg = 0;
        if (sf_geom_distance(a->pt_x, a->pt_y, pt->ai.x, pt->ai.y) > 299) {
            pt->ai.x = a->pt_x;
            pt->ai.y = a->pt_y;
            pt->ai.facing = pt->ai.draw_dir = a->pt_dir;
            sf_walk_start(&pt->ai.walk, a->pt_x, a->pt_y);
            partner_sync_fields(pt);
        }
    }
    int kills = 0;
    partner_tick(g, g->px, g->py, &kills, g->au);
    game_turn(home, 0);
}
