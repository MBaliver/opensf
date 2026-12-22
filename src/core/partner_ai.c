#include "partner_ai.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "aid.h"
#include "blit.h"
#include "crt_rand.h"
#include "geom.h"
#include "missile.h"
#include "obl.h"

const int32_t SF_PT_RECT[4] = { -80, -80, 79, 79 };

static int caf_chart_len(const sf_caf *caf, int anim, int dir) {
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS) return 1;
    int n = sf_caf_chart_length(&caf->anims[anim].charts[dir]);
    return n > 0 ? n : 1;
}

static int caf_has_chart(const sf_caf *caf, int anim, int dir) {
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS) return 0;
    return sf_caf_chart_length(&caf->anims[anim].charts[dir]) > 0;
}

/* Scans layer 0 cells in (from_frame .. to_frame] for status mask bits. */
static int caf_scan_flags(const sf_caf *caf, int anim, int dir, int from_frame, int to_frame) {
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS) return 0;
    const sf_caf_chart *ch = &caf->anims[anim].charts[dir];
    if (ch->nlayers <= 0) return 0;
    const sf_caf_layer *l = &ch->layers[0];
    int flags = 0;
    for (int i = from_frame + 1; i <= to_frame && i < l->ncells; i++) {
        if (i >= 0) flags |= l->cells[i].status;
    }
    return flags;
}

static int caf_chart_has_event(const sf_caf *caf, int anim, int dir) {
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS) return 0;
    const sf_caf_chart *ch = &caf->anims[anim].charts[dir];
    if (ch->nlayers <= 0) return 0;
    const sf_caf_layer *l = &ch->layers[0];
    for (int i = 0; i < l->ncells; i++) {
        if (l->cells[i].status & SF_CELL_EVENT) return 1;
    }
    return 0;
}

void sf_partner_ai_reset(sf_partner_ai *ai, int32_t x, int32_t y) {
    memset(ai, 0, sizeof *ai);
    ai->x = x;
    ai->y = y;
    ai->draw_dx = -10;
    ai->draw_dy = 10;
    ai->state = SF_PT_ST_IDLE;
    ai->anim = SF_PT_ANIM_IDLE;
    ai->target = -1;
    ai->fetch_idx = -1;
    ai->prev_frame = -1;
}

/* 0x4501c0 (the companion's creation, also from CHANGEPARTNER 0x450500): the object is made at the owner's
 * exact position (+0x2e0 / +0x2e4 copied to +0x18 / +0x1c), not beside it; the follow logic moves it off. */
void sf_partner_ai_place(sf_partner_ai *ai, const sf_nav *nav, int32_t px, int32_t py, int facing) {
    (void)nav;
    int32_t hp_rem = ai->hp_rem;
    sf_partner_ai_reset(ai, px, py);
    ai->hp_rem = hp_rem;
    if (facing >= 0 && facing < 8) ai->facing = ai->draw_dir = facing; /* owner +0x31c copied to object +0x10 */
}

int sf_partner_ai_is_free(const sf_partner_ai *ai) {
    return ai->state == SF_PT_ST_IDLE && ai->order == SF_PT_ORD_NONE && ai->target < 0;
}

int sf_partner_ai_order_leap(sf_partner_ai *ai, int enemy_idx, int32_t tx, int32_t ty,
                             const sf_nav *nav) {
    if (ai->order_cd > 0) return 0;
    if (ai->state == SF_PT_ST_LEAP || ai->state == SF_PT_ST_DASH ||
        ai->state == SF_PT_ST_EXPLOSION || ai->state == SF_PT_ST_DIE)
        return 0;
    if (nav && !sf_nav_world_walkable(nav, tx, ty)) return 0;
    ai->order = SF_PT_ORD_LEAP;
    ai->target = enemy_idx;
    ai->fetch_idx = -1;
    ai->order_x = tx;
    ai->order_y = ty;
    return 1;
}

int sf_partner_ai_order_explosion(sf_partner_ai *ai, int32_t tx, int32_t ty, const sf_nav *nav) {
    if (ai->order_cd > 0) return 0;
    if (ai->state == SF_PT_ST_LEAP || ai->state == SF_PT_ST_DASH ||
        ai->state == SF_PT_ST_EXPLOSION)
        return 0;
    const int32_t at[2] = { tx, ty };
    if (nav && !sf_nav_area_free(nav, at, SF_PT_RECT, 0, NULL, 0, 0)) return 0; /* 0x4145b0, mask 2 */
    ai->order = SF_PT_ORD_EXPLOSION;
    ai->target = -1;
    ai->fetch_idx = -1;
    ai->order_x = tx;
    ai->order_y = ty;
    return 1;
}

int sf_partner_ai_order_fetch(sf_partner_ai *ai, int drop_idx, int32_t dx, int32_t dy) {
    if (drop_idx < 0) return 0;
    if (ai->state == SF_PT_ST_DIE) return 0;
    ai->order = SF_PT_ORD_FETCH;
    ai->fetch_idx = drop_idx;
    ai->target = -1;
    ai->order_x = dx;
    ai->order_y = dy;
    return 1;
}

int sf_partner_ai_order_dash(sf_partner_ai *ai, int32_t px, int32_t py, int32_t tx, int32_t ty) {
    if (ai->order_cd > 0 || ai->state == SF_PT_ST_DASH || ai->state == SF_PT_ST_DIE) return 0;
    int32_t gap = sf_ai_gap(ai->x, ai->y, SF_PT_RECT, px, py, SF_PT_RECT);
    if (gap >= SF_PT_FOLLOW_NEAR) return 0;
    ai->order = SF_PT_ORD_DASH;
    ai->target = -1;
    ai->fetch_idx = -1;
    ai->order_x = tx;
    ai->order_y = ty;
    return 1;
}

void sf_partner_ai_set_passive(sf_partner_ai *ai, int passive) {
    if (passive) {
        ai->order = SF_PT_ORD_NONE;
        ai->target = -1;
        ai->fetch_idx = -1;
        if (!ai->busy) ai->pending_state = SF_PT_ST_IDLE;
    }
}

void sf_partner_ai_hurt(sf_partner_ai *ai, int ticks, int knockback, int push_delay, int32_t atk_x, int32_t atk_y) {
    if (ai->state == SF_PT_ST_DIE || ai->state == SF_PT_ST_LEAP ||
        ai->state == SF_PT_ST_DASH || ai->state == SF_PT_ST_EXPLOSION ||
        ai->state == SF_PT_ST_RESPAWN)
        return;
    ai->state = SF_PT_ST_HURT;
    ai->pending_state = 0;
    ai->busy = 1;
    ai->state_ticks = 0;
    ai->prev_frame = -1;
    ai->hurt_ticks = ticks > 0 ? ticks : 1;
    ai->no_knockback = !knockback;
    ai->push_delay = push_delay;
    ai->knock_ang = sf_geom_angle_of_delta(ai->x - atk_x, ai->y - atk_y);
    /* 0x45f9f0: a pushing stagger (no hold) turns it to face the attacker, so it
     * is pushed away backwards; a held one keeps its facing. */
    if (knockback) ai->facing = sf_world_dir8(atk_x - ai->x, atk_y - ai->y);
    ai->anim = SF_PT_ANIM_HURT;
    ai->draw_dir = ai->facing;
    ai->anim_t = 0.0f;
}

void sf_partner_ai_flinch(sf_partner_ai *ai) {
    /* 0x45f9f0 zeroes the stagger time (+0x16c) before its own stagger roll: a running stagger ends with one more
     * full push (0x4616d0 turns time 0 into counter 0 of 1) unless this blow staggers it anew */
    if (ai->state == SF_PT_ST_HURT) {
        ai->hurt_ticks = 1;
        ai->state_ticks = 0;
    }
    if (ai->shake == 0) ai->shake = 4; /* 0x45f9f0, the last thing a landed blow does */
}

void sf_partner_ai_ko(sf_partner_ai *ai) {
    ai->state = SF_PT_ST_DIE;
    ai->pending_state = 0;
    ai->busy = 1;
    ai->order = SF_PT_ORD_NONE;
    ai->target = -1;
    ai->fetch_idx = -1;
    ai->state_ticks = 0;
    ai->prev_frame = -1;
    ai->anim = SF_PT_ANIM_DIE;
    ai->draw_dir = SF_CAF_CHARTS - 1;
    ai->anim_t = 0.0f;
}

void sf_partner_ai_dash_hitstop(sf_partner_ai *ai) {
    if (ai->state == SF_PT_ST_DASH) ai->hitstop = SF_PT_DASH_HITSTOP;
}

/* ---- Order handlers (run when busy == 0) ---- */

static void order_idle_follow(sf_partner_ai *ai, const sf_pt_host *host,
                              const sf_pt_tick_in *in, int32_t player_gap) {
    if (!in->passive && player_gap < SF_PT_AGGRO_RANGE && host->find_nearest_enemy) {
        int e = host->find_nearest_enemy(host->user, ai->x, ai->y, SF_PT_AGGRO_RANGE);
        if (e >= 0) {
            ai->order = SF_PT_ORD_COMBAT;
            ai->target = e;
            ai->pending_state = SF_PT_ST_IDLE;
            return;
        }
    }

    if (player_gap >= SF_PT_TELEPORT_DIST) {
        /* 0x4622b0: the spot goes to the player's spot + (200, 200) as it is, with no check for a
         * wall and no change of state */
        ai->x = in->px + 200;
        ai->y = in->py + 200;
        return;
    }

    if (player_gap < SF_PT_FOLLOW_RUN) {
        if (player_gap < SF_PT_FOLLOW_NEAR) {
            if (ai->state != SF_PT_ST_IDLE) ai->pending_state = SF_PT_ST_IDLE;
            ai->follow_delay = SF_PT_FOLLOW_DELAY;
            return;
        }
        if (ai->follow_delay > 0) {
            ai->follow_delay--;
            return;
        }
        if (ai->state != SF_PT_ST_WALK && ai->state != SF_PT_ST_RUN) {
            ai->pending_state = SF_PT_ST_WALK;
        }
    } else if (ai->state != SF_PT_ST_RUN) {
        ai->pending_state = SF_PT_ST_RUN;
    }
}

static void order_fetch(sf_partner_ai *ai, const sf_pt_host *host,
                        int32_t player_gap, sf_pt_tick_out *out) {
    sf_pt_target_info drop;
    if (player_gap >= SF_PT_TELEPORT_DIST || ai->fetch_idx < 0 || !host->get_drop ||
        !host->get_drop(host->user, ai->fetch_idx, &drop) || !drop.alive) {
        ai->order = SF_PT_ORD_NONE;
        ai->fetch_idx = -1;
        ai->pending_state = SF_PT_ST_IDLE;
        return;
    }
    int32_t gap = sf_ai_gap(ai->x, ai->y, SF_PT_RECT, drop.x, drop.y, drop.rect);
    if (gap > SF_PT_REACH) {
        ai->order_x = drop.x;
        ai->order_y = drop.y;
        if (ai->state != SF_PT_ST_RUN) ai->pending_state = SF_PT_ST_RUN;
        return;
    }
    out->pickup_drop = ai->fetch_idx;
    ai->order = SF_PT_ORD_NONE;
    ai->fetch_idx = -1;
    ai->pending_state = SF_PT_ST_IDLE;
}

static void order_combat(sf_partner_ai *ai, const sf_pt_host *host,
                         const sf_pt_tick_in *in, int32_t player_gap) {
    if (in->passive || player_gap >= SF_PT_COMBAT_LEASH) {
        ai->order = SF_PT_ORD_NONE;
        ai->target = -1;
        ai->pending_state = SF_PT_ST_IDLE;
        return;
    }
    int e = host->find_nearest_enemy
            ? host->find_nearest_enemy(host->user, ai->x, ai->y, SF_PT_AGGRO_RANGE)
            : -1;
    ai->target = e;
    if (e < 0) {
        ai->order = SF_PT_ORD_NONE;
        ai->pending_state = SF_PT_ST_IDLE;
        return;
    }
    sf_pt_target_info tg;
    if (!host->get_enemy || !host->get_enemy(host->user, e, &tg) || !tg.alive) {
        ai->order = SF_PT_ORD_NONE;
        ai->target = -1;
        ai->pending_state = SF_PT_ST_IDLE;
        return;
    }
    int32_t gap = sf_ai_gap(ai->x, ai->y, SF_PT_RECT, tg.x, tg.y, tg.rect);
    if (gap <= SF_PT_REACH) {
        ai->facing = sf_world_dir8(tg.x - ai->x, tg.y - ai->y);
        ai->pending_state = SF_PT_ST_ATTACK;
        return;
    }
    ai->order_x = tg.x;
    ai->order_y = tg.y;
    if (gap > SF_PT_REACH - 50 && ai->state != SF_PT_ST_RUN) {
        ai->pending_state = SF_PT_ST_RUN;
    }
}

/* ---- State execution ---- */

static void exec_attack(sf_partner_ai *ai, const sf_pt_host *host,
                        const sf_pt_tick_in *in, sf_pt_tick_out *out) {
    if (ai->state != SF_PT_ST_ATTACK) {
        ai->state = SF_PT_ST_ATTACK;
        ai->busy = 1;
        ai->state_ticks = 0;
        ai->prev_frame = -1;
        ai->atk_ctr = 0;
        ai->atk_frame = 0;
    } else {
        /* 0x45fff0: the frame is ftol(counter * table[speed / 32]) with the counter before this tick's increment
         * (so the second tick still draws frame 0) and the table of doubles 0.2, 0.3, .. 1.1 indexed by the
         * companion's attack speed (+0xe4, table row 0) divided by 32, cut toward zero */
        static const double speed[10] = { 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 1.1 };
        int idx = (in->attack_speed + ((in->attack_speed >> 31) & 31)) >> 5;
        if (idx < 0) idx = 0;
        if (idx > 9) idx = 9;
        ai->atk_frame = (int)((double)ai->atk_ctr * speed[idx]);
        ai->atk_ctr++;
        ai->state_ticks++;
    }
    if (ai->state_ticks == 0) ai->atk_frame = 0;

    int len = caf_chart_len(host->caf, SF_PT_ANIM_ATK, ai->facing);
    int cur = ai->atk_frame;
    if (cur < len && cur != ai->prev_frame) {
        int flags = caf_scan_flags(host->caf, SF_PT_ANIM_ATK, ai->facing, ai->prev_frame, cur);
        if ((flags & 0x400) && in->has_voice) {
            out->sfx_id = 0x5f;
            out->sfx_positional = 1;
        }
        int blow = (flags & SF_CELL_EVENT) != 0;
        if (!blow && !caf_chart_has_event(host->caf, SF_PT_ANIM_ATK, ai->facing) &&
            ai->prev_frame < len / 2 && cur >= len / 2)
            blow = 1;
        if (blow) {
            out->melee_hit = 1; /* clip 0x2c is the host's: it plays on a hit only (0x45fff0) */
        }
    }

    ai->anim = SF_PT_ANIM_ATK;
    ai->draw_dir = ai->facing;
    ai->anim_t = (float)(cur >= len ? len - 1 : cur);
    ai->prev_frame = cur;

    if (cur >= len - 1) {
        ai->busy = 0;
        ai->state = SF_PT_ST_IDLE;
    }
}

static void exec_idle(sf_partner_ai *ai, const sf_pt_host *host,
                      const sf_pt_tick_in *in, sf_pt_tick_out *out) {
    if (ai->state != SF_PT_ST_IDLE) {
        ai->state = SF_PT_ST_IDLE;
        ai->state_ticks = 0;
        ai->anim_t = 0.0f;
    }
    int anim = SF_PT_ANIM_IDLE;
    if (ai->idle_ticks >= SF_PT_BARK_TICKS) {
        if (!in->has_voice || !caf_has_chart(host->caf, SF_PT_ANIM_BARK, ai->facing)) {
            ai->idle_ticks = 0;
        } else {
            if (ai->idle_ticks == SF_PT_BARK_TICKS) {
                out->sfx_id = 0x58;
                out->sfx_positional = 1;
            }
            anim = SF_PT_ANIM_BARK;
            if (ai->idle_ticks >= SF_PT_BARK_END) ai->idle_ticks = 0;
        }
    }
    ai->anim = anim;
    ai->draw_dir = ai->facing;
    ai->anim_t = (float)ai->state_ticks;
    ai->state_ticks++;
}

static void exec_move(sf_partner_ai *ai, const sf_pt_host *host,
                      const sf_pt_tick_in *in, int target_state) {
    if (ai->state != target_state) {
        /* 0x4622b0: a follower that walks and has to run only gets the new speed: the walk goes on, with the wall
         * it was following. Every other start sets the walker up anew (0x454210, mode 1 / 4). */
        const int goes_on = ai->state == SF_PT_ST_WALK && target_state == SF_PT_ST_RUN &&
                            ai->order == SF_PT_ORD_NONE;
        ai->state = target_state;
        ai->state_ticks = 0;
        ai->anim_t = 0.0f;
        if (!goes_on) sf_walk_start(&ai->walk, ai->x, ai->y);
    }

    int32_t tx = in->px, ty = in->py;
    int32_t stop_gap = SF_PT_ATK_REACH;
    int32_t trg_rect[4] = { SF_PT_RECT[0], SF_PT_RECT[1], SF_PT_RECT[2], SF_PT_RECT[3] };
    int valid = 1;

    if (ai->order == SF_PT_ORD_COMBAT) {
        sf_pt_target_info tg;
        if (ai->target >= 0 && host->get_enemy && host->get_enemy(host->user, ai->target, &tg) && tg.alive) {
            tx = tg.x;
            ty = tg.y;
            memcpy(trg_rect, tg.rect, sizeof trg_rect);
            stop_gap = SF_PT_REACH;
        } else {
            valid = 0;
        }
    } else if (ai->order == SF_PT_ORD_FETCH) {
        sf_pt_target_info drop;
        if (ai->fetch_idx >= 0 && host->get_drop && host->get_drop(host->user, ai->fetch_idx, &drop) && drop.alive) {
            tx = drop.x;
            ty = drop.y;
            memcpy(trg_rect, drop.rect, sizeof trg_rect);
            stop_gap = SF_PT_REACH;
        } else {
            valid = 0;
        }
    }

    int32_t raw_spd = target_state == SF_PT_ST_RUN ? in->run_speed : in->walk_speed;
    int32_t spd = raw_spd > 0 ? raw_spd / 5 : (target_state == SF_PT_ST_RUN ? 45 : 25);
    if (spd < 1) spd = 1;

    int keep = 0;
    if (valid) {
        int32_t gap = sf_ai_gap(ai->x, ai->y, SF_PT_RECT, tx, ty, trg_rect);
        if (gap > stop_gap) {
            /* 0x454930 with the companion's arguments: mask 2 (only scenery blocks the straight
             * try), every body while it follows a wall, the flag 1 (no stop on passing) */
            sf_nav_rect bodies[256];
            int nb = host->get_bodies ? host->get_bodies(host->user, bodies, 256) : 0;
            const sf_walk_env env = { host->nav, NULL, 0, bodies, nb, 0, 0 };
            const int32_t cur[2] = { ai->x, ai->y }, goal[2] = { tx, ty };
            /* The goal step 0x454310 (mode 4 follow, mode 1 combat / fetch; jitter interval 0 = every tick, chance 0) rolls
             * rand() % 100 against the chance 0 each tick the gap is above its range: one draw, never a jitter (confirmed
             * against the original's draw trace, 0x4546e8 from the frame the companion starts to follow). */
            (void)sf_rng_next(&sf_crt);
            int32_t out[2];
            keep = host->nav ? sf_walk_move(&ai->walk, &env, cur, goal, goal, SF_PT_RECT, (double)spd, 1, out)
                             : 0;
            if (host->nav) {
                /* the facing: the wall-follow's side (1 -> 3, 2 -> 7, 3 -> 5, 4 -> 1), else the goal */
                static const int slide_dir[5] = { -1, 3, 7, 5, 1 };
                if (ai->walk.slide >= 1 && ai->walk.slide <= 4) ai->facing = slide_dir[ai->walk.slide];
                else if (keep) ai->facing = sf_world_dir8(tx - out[0], ty - out[1]);
                ai->x = out[0];
                ai->y = out[1];
            }
        }
    }

    ai->anim = target_state == SF_PT_ST_RUN ? SF_PT_ANIM_RUN : SF_PT_ANIM_WALK;
    ai->draw_dir = ai->facing;
    ai->anim_t = (float)ai->state_ticks;
    ai->state_ticks++;

    if (!keep) ai->state = SF_PT_ST_IDLE;
}

static void exec_hurt(sf_partner_ai *ai, const sf_pt_host *host) {
    int len = caf_chart_len(host->caf, SF_PT_ANIM_HURT, ai->facing);
    int dur = ai->hurt_ticks > 0 ? ai->hurt_ticks : 1;
    int frame = (ai->state_ticks * len) / dur;
    if (ai->state_ticks == dur - 1) frame = len - 1;

    /* 0x4616d0: r = (time - t) * 120 / time in integers, the point 0x4140a0 on the heading taken at the hit, then the
     * swept mover with its box and every body blocking (mask 0xff), as the player's stagger push */
    int32_t push = ((dur - ai->state_ticks) * 120) / dur;
    if (!ai->no_knockback && push != 0 && ai->push_delay == 0 && host->nav) {
        sf_nav_rect bodies[256];
        int nb = host->get_bodies ? host->get_bodies(host->user, bodies, 256) : 0;
        const int32_t from[2] = { ai->x, ai->y };
        int32_t to[2], o[2];
        sf_geom_point_from_angle(ai->x, ai->y, ai->knock_ang, push, &to[0], &to[1]);
        sf_nav_move_swept(host->nav, from, SF_PT_RECT, to, 0, bodies, nb, 0, o);
        ai->x = o[0];
        ai->y = o[1];
    }
    if (ai->push_delay > 0) ai->push_delay--;

    ai->anim = SF_PT_ANIM_HURT;
    ai->draw_dir = ai->facing;
    ai->anim_t = (float)frame;

    if (ai->state_ticks >= dur - 1) {
        ai->busy = 0;
        ai->state = SF_PT_ST_IDLE;
    }
    ai->state_ticks++;
    if (ai->hitstop > 0) ai->hitstop--;
}

static void exec_leap(sf_partner_ai *ai, const sf_pt_host *host,
                      const sf_pt_tick_in *in, int target_state, sf_pt_tick_out *out) {
    if (ai->state != target_state) {
        ai->state = target_state;
        ai->busy = 1;
        ai->state_ticks = 0;
        ai->prev_frame = -1;
    }

    int out_len = caf_chart_len(host->caf, SF_PT_ANIM_LEAP_OUT, 8);
    int in_len = caf_chart_len(host->caf, SF_PT_ANIM_LEAP_IN, 8);

    if (ai->state_ticks == out_len) {
        /* clip 0x2d twice on this tick, in both leaps (0x460420, 0x461c40): before the move and after the block */
        out->sfx_pre_id = 0x2d;
        out->sfx_pre_x = ai->x;
        out->sfx_pre_y = ai->y;
        out->sfx_post_id = 0x2d;
        int32_t lx = ai->order_x, ly = ai->order_y;
        sf_pt_target_info tg;
        if (ai->target >= 0 && host->get_enemy && host->get_enemy(host->user, ai->target, &tg) &&
            tg.alive && (!host->nav || sf_nav_world_walkable(host->nav, tg.x, tg.y))) {
            lx = tg.x;
            ly = tg.y;
        }
        if (!host->nav || sf_nav_world_walkable(host->nav, lx, ly)) {
            ai->x = lx;
            ai->y = ly;
        }
        /* the landing sets the object box to the blow's: enemies measure their gaps to it until the
         * tick after the state ends (0x460420; the original's box log, partner_fight 305..342) */
        ai->obj_half = target_state == SF_PT_ST_LEAP ? (in->leap_aoe > 0 ? in->leap_aoe : 600) / 2 : SF_PT_EXPLOSION_HALF;
    }

    if (ai->state_ticks < out_len) {
        ai->anim = SF_PT_ANIM_LEAP_OUT;
        ai->anim_t = (float)ai->state_ticks;
    } else {
        int f = ai->state_ticks - out_len;
        ai->anim = SF_PT_ANIM_LEAP_IN;
        ai->anim_t = (float)(f < in_len ? f : in_len - 1);
        int flags = caf_scan_flags(host->caf, SF_PT_ANIM_LEAP_IN, 8, f - 1, f);
        int blow = (flags & SF_CELL_EVENT) != 0;
        if (!blow && !caf_chart_has_event(host->caf, SF_PT_ANIM_LEAP_IN, 8) && f == in_len / 2)
            blow = 1;
        if (blow) {
            if (target_state == SF_PT_ST_LEAP) {
                int32_t box = in->leap_aoe > 0 ? in->leap_aoe : 600;
                out->leap_aoe = 1;
                out->leap_half = box / 2;
            } else {
                out->explosion = 1;
                out->explosion_half = SF_PT_EXPLOSION_HALF;
            }
            out->sfx_id = 0x2e;
            out->sfx_positional = 1;
        }
    }
    if (out->sfx_post_id >= 0) out->sfx_positional = 1;
    ai->draw_dir = SF_CAF_CHARTS - 1;

    if (ai->state_ticks >= out_len + in_len - 1) {
        ai->busy = 0;
        ai->state = SF_PT_ST_IDLE;
    }
    ai->state_ticks++;
}

static void exec_respawn(sf_partner_ai *ai, const sf_pt_host *host) {
    if (ai->state != SF_PT_ST_RESPAWN) {
        ai->state = SF_PT_ST_RESPAWN;
        ai->busy = 1;
        ai->state_ticks = 0;
    }
    int len = caf_chart_len(host->caf, SF_PT_ANIM_LEAP_IN, 8);
    ai->anim = SF_PT_ANIM_LEAP_IN;
    ai->draw_dir = SF_CAF_CHARTS - 1;
    ai->anim_t = (float)(ai->state_ticks < len ? ai->state_ticks : len - 1);

    if (ai->state_ticks >= len - 1) {
        ai->busy = 0;
        ai->state = SF_PT_ST_IDLE;
        ai->order = SF_PT_ORD_NONE;
    }
    ai->state_ticks++;
}

static void exec_dash(sf_partner_ai *ai, const sf_pt_host *host,
                      const sf_pt_tick_in *in, sf_pt_tick_out *out) {
    if (ai->state != SF_PT_ST_DASH) {
        ai->state = SF_PT_ST_DASH;
        ai->busy = 1;
        ai->state_ticks = 0;
        ai->dash_speed = SF_PT_DASH_SPEED0;
        ai->dash_frame = 0;
        ai->hitstop = 0;
        ai->facing = sf_world_dir8(ai->order_x - ai->x, ai->order_y - ai->y);
        ai->dash_angle = atan2(-(double)(ai->order_y - ai->y), (double)(ai->order_x - ai->x));
        ai->dash_dx = (int32_t)(cos(ai->dash_angle) * 1000.0);
        ai->dash_dy = (int32_t)(-sin(ai->dash_angle) * 1000.0);
        if (in->has_voice && ai->state_ticks == 0) {
            out->sfx_id = 0x5f;
            out->sfx_positional = 1;
        }
    }

    int frame_step = 0;
    if (ai->hitstop == 0) {
        if (ai->state_ticks < SF_PT_DASH_WINDUP) {
            frame_step = ai->state_ticks / 3 + 1;
        } else {
            /* 0x4140a0 then the swept mover 0x414990 with the companion's box: the point is
             * pos + (int)(step * cos a), pos - (int)(step * sin a); the move stops before the
             * first wall, solid object (mask 2) or judge cell it was not already inside */
            int32_t to[2] = { ai->x + (int32_t)((double)ai->dash_speed * cos(ai->dash_angle)),
                              ai->y - (int32_t)((double)ai->dash_speed * sin(ai->dash_angle)) };
            int32_t from[2] = { ai->x, ai->y }, res[2];
            if (host->nav) {
                sf_nav_move_swept(host->nav, from, SF_PT_RECT, to, 0, NULL, 0, 0, res);
                ai->x = res[0];
                ai->y = res[1];
            } else {
                ai->x = to[0];
                ai->y = to[1];
            }
            ai->dash_speed += SF_PT_DASH_ACCEL;
            ai->streak = ai->state_ticks >= SF_PT_DASH_STREAK; /* not in a hit's pause: the engine skips this part then */
            frame_step = 5;

            if ((ai->state_ticks & 3) == 0) {
                out->dash_hit = 1;
                for (int i = 0; i < 4; i++) out->dash_box[i] = SF_PT_RECT[i] * 19 / 10;
                out->dash_dx = ai->dash_dx;
                out->dash_dy = ai->dash_dy;
            }
        }
    }

    ai->anim = SF_PT_ANIM_RUN;
    ai->draw_dir = ai->facing;
    ai->anim_t = (float)ai->dash_frame;

    if (ai->state_ticks >= SF_PT_DASH_TICKS - 1) {
        ai->busy = 0;
        ai->state = SF_PT_ST_IDLE;
    }
    if (ai->hitstop > 0) {
        ai->hitstop--;
    } else {
        ai->state_ticks++;
        ai->dash_frame += frame_step;
    }
}

static void exec_die(sf_partner_ai *ai, const sf_pt_host *host) {
    if (ai->state != SF_PT_ST_DIE) {
        ai->state = SF_PT_ST_DIE;
        ai->busy = 1;
        ai->state_ticks = 0;
        ai->hitstop = 0;
    }
    int len = caf_chart_len(host->caf, SF_PT_ANIM_DIE, 8);
    ai->anim = SF_PT_ANIM_DIE;
    ai->draw_dir = SF_CAF_CHARTS - 1;
    ai->anim_t = (float)(ai->state_ticks < len - 1 ? ai->state_ticks : len - 1);
    ai->state_ticks++;
}

static void dispatch_state(sf_partner_ai *ai, const sf_pt_host *host,
                           const sf_pt_tick_in *in, int st, sf_pt_tick_out *out) {
    switch (st) {
    case SF_PT_ST_ATTACK:    exec_attack(ai, host, in, out); break;
    case SF_PT_ST_IDLE:      exec_idle(ai, host, in, out); break;
    case SF_PT_ST_WALK:      exec_move(ai, host, in, SF_PT_ST_WALK); break;
    case SF_PT_ST_RUN:       exec_move(ai, host, in, SF_PT_ST_RUN); break;
    case SF_PT_ST_HURT:      exec_hurt(ai, host); break;
    case SF_PT_ST_DIE:       exec_die(ai, host); break;
    case SF_PT_ST_LEAP:      exec_leap(ai, host, in, SF_PT_ST_LEAP, out); break;
    case SF_PT_ST_RESPAWN:   exec_respawn(ai, host); break;
    case SF_PT_ST_DASH:      exec_dash(ai, host, in, out); break;
    case SF_PT_ST_EXPLOSION: exec_leap(ai, host, in, SF_PT_ST_EXPLOSION, out); break;
    default:                 exec_idle(ai, host, in, out); break;
    }
}

void sf_partner_ai_tick(sf_partner_ai *ai, const sf_pt_host *host,
                        const sf_pt_tick_in *in, int32_t *down_ticks,
                        sf_pt_tick_out *out) {
    /* 0x45f670 copies the stat block's box back every tick: the blow's box outlives its state by one tick */
    if (ai->state != SF_PT_ST_LEAP && ai->state != SF_PT_ST_EXPLOSION) ai->obj_half = 0;
    ai->streak = 0;
    memset(out, 0, sizeof *out);
    out->pickup_drop = -1;
    out->sfx_id = -1;
    out->sfx_pre_id = -1;
    out->sfx_post_id = -1;

    if (!in->player_alive) {
        if (ai->order_cd > 0) ai->order_cd--;
        return;
    }

    if (down_ticks && *down_ticks > 0) {
        (*down_ticks)--;
        if (*down_ticks == 0) {
            ai->x = in->px;
            ai->y = in->py;
            ai->order = SF_PT_ORD_COMBAT;
            ai->target = -1;
            ai->fetch_idx = -1;
            ai->state = SF_PT_ST_RESPAWN;
            ai->pending_state = 0;
            ai->busy = 1;
            ai->state_ticks = 0;
            ai->anim = SF_PT_ANIM_LEAP_IN;
            ai->draw_dir = SF_CAF_CHARTS - 1;
            ai->anim_t = 0.0f;
            out->respawned = 1;
        }
        if (ai->order_cd > 0) ai->order_cd--;
        return;
    }

    if (in->hp <= 0) {
        if (ai->state != SF_PT_ST_DIE) {
            sf_partner_ai_ko(ai);
            out->ko_started = 1;
        }
    } else if (!ai->busy) {
        if (in->passive && in->hp < in->hp_max) {
            int32_t hmax = in->hp_max;
            int32_t gain = hmax / 1000;
            ai->hp_rem += hmax % 1000;
            if (ai->hp_rem >= 1000) {
                gain += 1;
                ai->hp_rem -= 1000;
            }
            if (in->hp + gain >= hmax) {
                gain = hmax - in->hp;
                ai->hp_rem = 0;
            }
            out->hp_delta = gain;
        }

        int32_t player_gap = sf_ai_gap(ai->x, ai->y, SF_PT_RECT, in->px, in->py, SF_PT_RECT);
        switch (ai->order) {
        case SF_PT_ORD_NONE:
            order_idle_follow(ai, host, in, player_gap);
            break;
        case SF_PT_ORD_FETCH:
            order_fetch(ai, host, player_gap, out);
            break;
        case SF_PT_ORD_COMBAT:
            order_combat(ai, host, in, player_gap);
            break;
        case SF_PT_ORD_LEAP:
            ai->pending_state = SF_PT_ST_LEAP;
            ai->order = SF_PT_ORD_NONE;
            ai->order_cd = SF_PT_ORDER_CD;
            break;
        case SF_PT_ORD_DASH:
            ai->pending_state = SF_PT_ST_DASH;
            ai->order = SF_PT_ORD_NONE;
            ai->order_cd = SF_PT_ORDER_CD;
            break;
        case SF_PT_ORD_EXPLOSION:
            ai->pending_state = SF_PT_ST_EXPLOSION;
            ai->order = SF_PT_ORD_NONE;
            ai->order_cd = SF_PT_ORDER_CD;
            break;
        default:
            ai->order = SF_PT_ORD_NONE;
            break;
        }
    }

    if (ai->state == SF_PT_ST_IDLE) ai->idle_ticks++;
    else ai->idle_ticks = 0;

    int run_st = ai->state;
    if (!ai->busy && ai->pending_state != 0) {
        run_st = ai->pending_state;
        ai->pending_state = 0;
        if (!(ai->order == SF_PT_ORD_NONE && ai->state == SF_PT_ST_WALK && run_st == SF_PT_ST_RUN)) ai->state = 0; /* exec_move */
    }
    /* every state draws the body (-10, +10) off its spot, mirrored on an odd shake counter (the
     * state functions' SetObject calls); the counter runs down at the end of the tick (0x45f670) */
    ai->draw_dx = (ai->shake & 1) ? 10 : -10;
    ai->draw_dy = -ai->draw_dx;
    dispatch_state(ai, host, in, run_st, out);
    if (ai->shake > 0) ai->shake--;

    if (ai->order_cd > 0) ai->order_cd--;
}

int sf_partner_calc_damage(sf_rng *rng, int32_t attack, int comp_elem,
                           int32_t enemy_defense, int enemy_elem) {
    int mult = 10;
    if (comp_elem >= 0 && comp_elem <= 5 && enemy_elem >= 0 && enemy_elem <= 5) {
        if (comp_elem == sf_combat_opposing(enemy_elem)) mult = 10 + sf_rng_next(rng) % 4;
        else if (comp_elem == enemy_elem) mult = 7 + sf_rng_next(rng) % 4;
    }
    int roll = 9 + sf_rng_next(rng) % 3;
    int dmg = (int)((int64_t)attack * roll * mult / 100 - enemy_defense);
    return dmg < 1 ? 1 : dmg;
}
