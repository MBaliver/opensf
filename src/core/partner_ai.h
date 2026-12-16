/* Companion ("partner") AI state machine and movement logic.
 *
 * Implements the hardcoded companion behaviour from ShadowFlare:
 * auto-engage within 1200, combat leash at 1500, hard teleport leash at 4000,
 * follow orbit (<160 idle with 5-tick delay, <600 walk, >=600 run), fetch
 * ground drops, TAB+L leap strike, TAB+R dash charge, idle bark, hitstun,
 * KO/respawn, and passive mode regeneration.
 *
 * Pure C11 + libc/sfcore only: no SDL or platform headers. */
#ifndef SF_PARTNER_AI_H
#define SF_PARTNER_AI_H

#include <stdint.h>

#include "caf.h"
#include "combat.h"
#include "nav.h"
#include "walk.h"

/* Companion bounding box relative to its world origin (-80..79, matching player). */
extern const int32_t SF_PT_RECT[4];

enum {
    SF_PT_REACH = 150,           /* approach stop gap for enemies and drops (0x96) */
    SF_PT_ATK_REACH = 159,       /* melee hit scan and player follow stop gap (0x9f) */
    SF_PT_FOLLOW_NEAR = 160,     /* idle orbit around player; max player dist for dash (0xa0) */
    SF_PT_FOLLOW_RUN = 600,      /* walk below this gap, run at/above this gap */
    SF_PT_FOLLOW_DELAY = 5,      /* ticks to pause before walking after leaving <160 */
    SF_PT_AGGRO_RANGE = 1200,    /* auto-engage radius (both player->partner and partner->enemy) */
    SF_PT_COMBAT_LEASH = 1500,   /* break off auto-combat if partner->player gap >= 1500 */
    SF_PT_TELEPORT_DIST = 4000,  /* teleport to player if gap >= 4000 (or fetch abort) */
    SF_PT_ORDER_CD = 45,         /* cooldown ticks after Leap / Dash / Explosion (0x2d) */
    SF_PT_DASH_TICKS = 29,       /* ticks 0..28 for TAB+R dash */
    SF_PT_DASH_WINDUP = 10,      /* ticks 0..9 run-in-place windup */
    SF_PT_DASH_SPEED0 = 30,      /* initial dash step per tick (0x1e) */
    SF_PT_DASH_ACCEL = 8,        /* added to dash step each tick during charge */
    SF_PT_EXPLOSION_HALF = 320,  /* the Explosion's blast box, -320..320 (0x461c40) */
    SF_PT_DASH_STREAK = 18,      /* from this tick the dash shows the sheet's streak, layer 2 (0x460b4f) */
    SF_PT_DASH_HITSTOP = 5,      /* pause ticks after landing a dash hit */
    SF_PT_BARK_TICKS = 180,      /* idle ticks before playing idle bark anim (0xb4) */
    SF_PT_BARK_END = 210,        /* idle ticks when bark resets (0xd2) */
    SF_PT_DOWN_TICKS = 900,      /* default KO respawn timer (30 s at 30 Hz) */
    SF_PT_DOWN_FAST_TICKS = 600, /* KO respawn timer with item 98000002 (20 s) */
};

typedef enum {
    SF_PT_ORD_NONE = 0,
    SF_PT_ORD_FETCH = 1,
    SF_PT_ORD_COMBAT = 2,
    SF_PT_ORD_LEAP = 3,
    SF_PT_ORD_DASH = 5,
    SF_PT_ORD_EXPLOSION = 6,
} sf_pt_order;

typedef enum {
    SF_PT_ST_ATTACK = 1,
    SF_PT_ST_IDLE = 2,
    SF_PT_ST_WALK = 3,
    SF_PT_ST_RUN = 4,
    SF_PT_ST_HURT = 5,
    SF_PT_ST_DIE = 6,
    SF_PT_ST_LEAP = 7,
    SF_PT_ST_RESPAWN = 8,
    SF_PT_ST_DASH = 9,
    SF_PT_ST_EXPLOSION = 10,
} sf_pt_state;

enum {
    SF_PT_ANIM_IDLE = 0,
    SF_PT_ANIM_WALK = 1,
    SF_PT_ANIM_RUN = 2,
    SF_PT_ANIM_HURT = 3,
    SF_PT_ANIM_DIE = 4,
    SF_PT_ANIM_ATK = 5,
    SF_PT_ANIM_LEAP_OUT = 6,
    SF_PT_ANIM_LEAP_IN = 7,
    SF_PT_ANIM_BARK = 9,
};

typedef struct {
    int alive;
    int32_t x, y;
    int32_t rect[4];
} sf_pt_target_info;

typedef struct {
    void *user;
    const sf_nav *nav;
    const sf_caf *caf;
    int (*get_enemy)(void *user, int idx, sf_pt_target_info *out);
    int (*find_nearest_enemy)(void *user, int32_t cx, int32_t cy, int32_t max_gap);
    int (*get_drop)(void *user, int idx, sf_pt_target_info *out);
    /* The player, the enemies and the people, as the rectangles that block the companion while it
     * follows a wall (0x4145b0's mask 0xff); NULL = none. */
    int (*get_bodies)(void *user, sf_nav_rect *out, int max);
} sf_pt_host;

typedef struct {
    sf_walk walk;        /* the walker (0x454930) of the follow, fetch and attack approach */
    int32_t x, y;
    int facing;          /* 0..7 logical world facing */
    int draw_dir;        /* 0..7 or 8 (non-directional chart-8 animations) */
    int anim;            /* SF_PT_ANIM_* */
    float anim_t;

    int state;           /* SF_PT_ST_* */
    int pending_state;   /* queued state transition when !busy */
    int busy;            /* 1 during non-interruptible actions (1, 5, 6, 7, 8, 9, 10) */

    int order;           /* SF_PT_ORD_* */
    int order_cd;        /* cooldown ticks after Leap / Dash / Explosion */
    int target;          /* enemy index, or -1 */
    int fetch_idx;       /* drop index, or -1 */
    int32_t order_x, order_y;

    int state_ticks;     /* ticks elapsed in current state */
    int32_t obj_half;    /* the object box +0x20 while a leap / explosion holds it at +-half from the landing; 0 = SF_PT_RECT */
    int prev_frame;      /* last processed integer CAF frame */
    int atk_ctr;         /* the attack state's tick counter (+0x15c) */
    int atk_frame;       /* the frame it draws (+0x158) */

    int idle_ticks;      /* consecutive ticks spent in SF_PT_ST_IDLE */
    int follow_delay;    /* pause ticks before walking after leaving <160 */

    int hurt_ticks;      /* total ticks of current stagger */
    int shake;           /* +0x228: 4 when a blow lands, counts down a tick; its parity flips the draw offset */
    int32_t draw_dx, draw_dy; /* where it is drawn relative to (x, y): (-10, +10), flipped on an odd shake */
    int no_knockback;    /* 1 if stagger does not push (+0x218) */
    double knock_ang;    /* +0x220: the push's heading, 0x414080 of its spot minus the blow's point */
    int push_delay;      /* +0x250: ticks before the push starts (the attack's word 0x4c) */

    double dash_angle;   /* the dash's heading, atan2(-dy, dx) as 0x414080 (radians, y up) */
    int32_t dash_dx;     /* unit dash vector in thousandths */
    int32_t dash_dy;
    int dash_speed;      /* current dash step per tick */
    int dash_frame;      /* animation frame counter during dash */
    int hitstop;         /* remaining hitstop ticks */
    int streak;          /* 1 = layer 2 (the white speed streak) is drawn this tick; the engine hides it otherwise (0x45ff50) */

    int32_t hp_rem;      /* fractional HP regen remainder (thousandths) in passive mode */
} sf_partner_ai;

typedef struct {
    int32_t px, py;          /* player world position */
    int player_alive;        /* > 0 when player is alive */
    int passive;             /* 1 = INACTIVE mode */
    int has_voice;           /* Table 60 col 6 != 0 (0 for Hawk) */
    int32_t hp;
    int32_t hp_max;
    int32_t attack_speed;    /* Table 800 row 0 (+ Moon) */
    int32_t walk_speed;      /* Table 800 row 1 (+ Moon) */
    int32_t run_speed;       /* Table 800 row 2 (+ Moon) */
    int32_t leap_aoe;        /* Table 800 row 17: AoE box width/height */
} sf_pt_tick_in;

typedef struct {
    int32_t hp_delta;        /* passive regeneration HP gained this tick */
    int melee_hit;           /* 1 on normal attack blow frame */
    int leap_aoe;            /* 1 on Leap AoE strike frame */
    int32_t leap_half;       /* half-size of Leap AoE box */
    int explosion;           /* 1 on the Explosion's blast frame (anim 7 cell with status 0x40) */
    int32_t explosion_half;  /* half-size of the blast box */
    int dash_hit;            /* 1 on Dash hit-check tick */
    int32_t dash_box[4];     /* the Dash's hit box: the companion's own box x 19 / 10 (0x460a00) */
    int32_t dash_dx, dash_dy; /* the dash direction, a unit vector in thousandths */
    int pickup_drop;         /* >= 0 if Fetch reached this drop index, else -1 */
    int sfx_id;              /* >= 0 if a sound effect should play, else -1 */
    int sfx_positional;      /* 1 = positional at partner, 0 = non-positional */
    /* The Leap plays clip 0x2d twice on its landing tick (0x460420): once before the companion is
     * moved (at its old spot: sfx_pre_*), once after the strike block (at the new one: sfx_post_id,
     * played after sfx_id, which is the strike's 0x2e); -1 = none. */
    int sfx_pre_id, sfx_post_id;
    int32_t sfx_pre_x, sfx_pre_y;
    int ko_started;          /* 1 if companion HP <= 0 triggered KO state */
    int respawned;           /* 1 if KO timer hit 0 and companion revived */
} sf_pt_tick_out;

/* Resets AI state to idle at (x, y) with facing 0. */
void sf_partner_ai_reset(sf_partner_ai *ai, int32_t x, int32_t y);

/* Places companion at a walkable spot near (px, py) and resets transient state. */
void sf_partner_ai_place(sf_partner_ai *ai, const sf_nav *nav, int32_t px, int32_t py, int facing);

/* 1 if companion is in state 2 (idle/following, no order, no target). */
int sf_partner_ai_is_free(const sf_partner_ai *ai);

/* Order entry points (enforce original state/cooldown/distance rules). */
int sf_partner_ai_order_leap(sf_partner_ai *ai, int enemy_idx, int32_t tx, int32_t ty,
                             const sf_nav *nav);
/* The Explosion order (0x44xxxx cast frame): refused during the cooldown or in
 * state 7, 9 or 10, or when the companion's box does not fit on the target. */
int sf_partner_ai_order_explosion(sf_partner_ai *ai, int32_t tx, int32_t ty, const sf_nav *nav);
int sf_partner_ai_order_fetch(sf_partner_ai *ai, int drop_idx, int32_t dx, int32_t dy);
int sf_partner_ai_order_dash(sf_partner_ai *ai, int32_t px, int32_t py, int32_t tx, int32_t ty);
void sf_partner_ai_set_passive(sf_partner_ai *ai, int passive);

/* Notifies AI of non-lethal stagger or KO. */
void sf_partner_ai_hurt(sf_partner_ai *ai, int ticks, int knockback, int push_delay, int32_t atk_x, int32_t atk_y);
void sf_partner_ai_ko(sf_partner_ai *ai);
/* A blow landed on it (not while it leaps, lands or explodes): starts the 4-tick draw shake (+0x228) and cuts a
 * running stagger to one last push (0x45f9f0); call before the stagger roll. */
void sf_partner_ai_flinch(sf_partner_ai *ai);
void sf_partner_ai_dash_hitstop(sf_partner_ai *ai);

/* Runs one 33 ms tick of the companion AI.
 * If `*down_ticks > 0`, decrements it and revives when it reaches 0. */
void sf_partner_ai_tick(sf_partner_ai *ai, const sf_pt_host *host,
                        const sf_pt_tick_in *in, int32_t *down_ticks,
                        sf_pt_tick_out *out);

/* Companion -> enemy damage roll (engine formula 0x20001):
 *   (rand % 3 + 9) * attack * elem_mult / 100 - defense, clamped >= 1.
 * elem_mult is 10..13 if comp_elem opposes enemy_elem, 7..10 if equal, else 10. */
int sf_partner_calc_damage(sf_rng *rng, int32_t attack, int comp_elem,
                           int32_t enemy_defense, int enemy_elem);

#endif
