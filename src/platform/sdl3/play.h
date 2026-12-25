#ifndef SF_PLAY_H
#define SF_PLAY_H

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blit.h"
#include "caf.h"
#include "cam.h"
#include "cfg.h"
#include "play_input.h"
#include "combat.h"
#include "econ.h"
#include "fs.h"
#include "geom.h"
#include "i18n.h"
#include "ibn.h"
#include "loot.h"
#include "map.h"
#include "mct.h"
#include "missile.h"
#include "mine.h"
#include "spell.h"
#include "partner.h"
#include "partner_ai.h"
#include "card.h"
#include "msk.h"
#include "osx.h"
#include "aid.h"
#include "nav.h"
#include "walk.h"
#include "obl.h"
#include "pstat.h"
#include "scr.h"
#include "scs.h"
#include "sfx.h"
#include "sfcfg.h"
#include "ssv.h"
#include "ssv_write.h"
#include "tbd.h"
#include "ui_layout.h"
#include "upd.h"
#include "voc.h"

/* The picture is always 480 lines tall; its width follows the chosen aspect. */
extern int SCREEN_W;

enum {
    SCREEN_H = 480,
    MAX_PATH = 128,
    MAX_ENEMIES = 640, /* the biggest scenario places 587 enemies (chapter 1: 127, in 00000001); all of them exist from the start */
    ICON_FILES = 14,
    HUD_H = 68,
    MAX_NPCS = 16,
    MAX_SOBJS = 256,
    MAX_LABELS = 16,
    MAX_SHOPS = 8,
    MAX_STOCK = SF_SHOP_MAX_ITEMS,
    MAX_DROPS = 512,     /* with 32 the 33rd item on the ground was lost without a word */
    PACK_W = 9, PACK_H = 4,          /* the backpack grid */
    BELT_W = 4, BELT_H = 2,          /* the quick-use belt */
    NSTORES = 10, STORE_W = 9, STORE_H = 10, /* the storage: ten tabs of 9 x 10 */
    STORE_LIST0 = 10,                /* sf_cell.list of storage tab 0 */
    WH_LIST = STORE_LIST0 + NSTORES, /* the warehouse the item window's transfer box fills */
    PET_LIST = WH_LIST + 1,          /* OpenSF: the companion's bag, a grid like the backpack's */
    SPEC_LIST0 = 4, NSPEC = 4,       /* sf_cell.list of the four special-item lists */
    MAX_BAG = PACK_W * PACK_H + BELT_W * BELT_H + (NSTORES + 1) * STORE_W * STORE_H + NSPEC * PACK_W * 2 +
              PACK_W * PACK_H,
    MAX_ITEM_MODELS = 12,
    MAX_CACHE = 64,      /* models of a kind in one area: the shipped maps use up to 13 kinds of scenery (00010003, 01030000), and with
                          * 12 the last one, the doors, was silently missing; there are 29 scenery models, each still or moving */
    MAX_PORTALS = 32,
    MAX_MISSILES = 128,
    MAX_OPT_CACHE = 64,
    MAX_RUNS = 16,       /* spell objects at work */
    MAX_MINE_RUNS = 16,  /* blasted mines still throwing debris */
    MAX_ORBS = 8,
    DLG_COLS = 90,       /* widest dialogue line the 5x7 font fits in the default panel */
    DLG_MAX_LINES = 64,
    DLG_LINE_H = 11,     /* 7 px glyph + room for diacritics above and a cedilla below */
};

enum {
    P_ANIM_IDLE = 0,
    P_ANIM_WALK = 1,
    P_ANIM_RUN  = 2,
    P_ANIM_HURT = 3,  /* stagger */
    P_ANIM_DIE  = 4,
    P_ANIM_ATK  = 5,
    P_ANIM_CAST = 13,
};

enum {
    E_ANIM_IDLE = 0,
    E_ANIM_WALK = 1,
    E_ANIM_HIT  = 2,
    E_ANIM_DIE  = 3,
    E_ANIM_ATK  = 4,
    E_ANIM_RUN  = 9,
};

/* The player's body box, as the engine sets it. */
static const int32_t PLAYER_RECT[4] = { -80, -80, 79, 79 };
/* The player's reach (+0x3f4): the gap to an object a click or CCHECKn still counts. */
enum { PLAYER_REACH = 159, PLAYER_CHASE_RANGE = 150 /* the walker's range of a chase (+0x3f0), 0x454310 case 1 */ };

/* A path for the player's body: the waypoints leave out a corner only where the box still gets by. */
static inline int player_path_astar(const sf_nav *nav, int32_t sx, int32_t sy, int32_t gx, int32_t gy,
                              sf_wp *out, int max_out) {
    return sf_nav_find_path_box(nav, sx, sy, gx, gy, out, max_out, PLAYER_RECT);
}

/* NPC talk reach (not compared against the original yet). */
static const double TALK_RANGE = 300.0;
static const double TALK_RANGE_BLOCKED = 520.0;

typedef enum { ST_IDLE, ST_MOVE, ST_ATK, ST_HIT, ST_DEAD } actor_state;

typedef struct {
    sf_caf caf;
    sf_upd sprites;
    sf_upd shadow;
    int loaded;
    int has_shadow;
    int32_t char_id;
    int is_partner;
} char_assets;

typedef struct {
    int active;
    actor_state state;
    int32_t x, y;
    int dir;
    int anim;
    float anim_t;
    int ctr;            /* the idle / walk frame counter (+0x1e8): one a tick, from 0 on a new state */
    int hp, max_hp;
    float cooldown;
    float state_timer;
    int32_t home_x, home_y;
    int32_t goal_x, goal_y;
    int has_goal;
    int hit_done;
    int asset_idx;
    int mct_idx;         /* index in Scenario.Mct's enemy list, -1 = not from the scenario */
    int has_es;          /* es holds its real stat block */
    int mean_off;        /* its MEAN flag is 0: the mouse does not pick it */
    int hole;            /* bodiless (Mct char -1, the "Enemy Hole"): no sprite, never moves; hit through
                          * its body box, and by clicks on the scenery that stands in for it */
    sf_enemy_stats es;
    int32_t dealt;       /* damage the player has dealt to it */
    const sf_aid_list *brain; /* Control.aid behaviour, NULL = the built-in fallback */
    sf_ai ai;
    int32_t rect[4];     /* body box around (x, y) */
    int slot;            /* melee slot of the attack playing */
    int moving;          /* its retreat or approach walk goes on */
    int missile_asset;   /* opt_cache entry of what its missile slot throws, -1 = none */
    int casting;         /* the attack playing is a spell slot's */
    double aim;          /* the angle to its target when the attack began (+0x260), radians (cos, -sin) */
    int mark;            /* SF_MARK_* of the spell that staggered it (ST_HIT) */
    /* The stagger playing (0x45bb20): its tick, its length, the push away
     * from the attacker (unit vector) and the ticks the push still waits. */
    int hit_t, hit_time, hit_push, hit_delay;
    double hit_ang;      /* the stagger's push angle, 0x414080 of (body - attacker) taken when it began (+0x330) */
    int cur_action;      /* the Control.aid action it last started (+0x1fc): a wander that follows
                          * another action is anchored where the enemy stands (0x45c3c0) */
    int32_t wander_x, wander_y; /* that anchor: the wander rect is the stat block's plus this */
    int wsteps;          /* the walker's tick counter of the wander walk (+0x44; the limit is the entry's WALK, 0x45c4fd) */
    int wcount;          /* the wander's counter (+0x278): see game's wander block */
    sf_walker walker;    /* the goal step of an approach or retreat (+0x44, +0x18, +0x1c) */
    sf_walk walk;        /* the walker's own state: wall-follow side and the start point (+0x48, +0x4c, +8) */
    int phase;           /* +0x298, rand() % 120 from the C runtime stream when the object is built (0x458de0): the tick of every
                          * 120 on which a network host tells where the enemy is (0x45cd80) */
    /* A network client: what the host told last (+0x60 pending, +0x64..), and the walk there, action 11 (0x45c900) has
     * just begun. home_x, home_y is that walk's goal (+0x33c). */
    int net_pend, net_dir, net_walk;
    int32_t net_x, net_y;
    int shake;           /* +0x338: the hit flinch counter, set to 4 when 0 at the end of a landed hit (0x459f44),
                          * one down a tick (0x459279) */
    int shake_draw;      /* the value this tick's state drew with: the body is drawn at (+10, -10) on an odd one,
                          * (-10, +10) on an even one or 0 (0x45ab82, 0x45b4c1, 0x45b70d, 0x45ba62, 0x45bd55, 0x45c206) */
    int death_t;         /* the corpse's counter (0x45bec0), -1 = tells the scenario at once */
    int fade;            /* its opacity per mille while it fades, 0 = whole */
    int asleep;          /* this tick skipped its state (no live target, 0x458f70 -> 0x45921d): not drawn, not picked */
    char name[64];
    /* network play (+0x288..+0x2a4): the damage each player did, the killer and whether a spell killed */
    int32_t net_dmg[4];
    int net_killer, net_spell, net_revive;
} enemy_t;

enum { MS_SHOT, MS_FX };
#define STRUCK_GET(b, k) (((b)->struck[(k) >> 5] >> ((k) & 31)) & 1u)
#define STRUCK_SET(b, k) ((b)->struck[(k) >> 5] |= 1u << ((k) & 31))
enum { FOLLOW_PARTNER = 2 + MAX_ENEMIES }; /* missile_t.follow of an effect riding the companion */

/* The OPTION model an enemy's missile kind 0..7 draws (0x42a300), -1 = no such kind. */
static inline int enemy_missile_folder(int32_t kind) {
    static const signed char F[8] = { 0, 1, 2, 3, 0, 0, 4, 0 };
    return kind >= 0 && kind < 8 ? F[kind] : -1;
}

/* Something in flight (MS_SHOT), or a spell effect playing on one spot
 * (MS_FX), which may hurt what stands within `half` of it once. */
typedef struct {
    int kind;
    sf_missile m;        /* MS_SHOT: its flight */
    int32_t x, y;        /* MS_FX: where it plays */
    int from_player;     /* else thrown or cast by enemies[shooter] */
    int shooter, slot;
    int asset;           /* opt_cache entry, -1 = nothing to draw */
    float anim_t;
    int life;            /* MS_FX: ticks left */
    int spell;           /* -1 = a bolt or a stone */
    int32_t attack, hit; /* a spell's power and hit rate, fixed at the cast */
    int32_t half;        /* box half side (shots) or reach (effects) */
    int strike_in;       /* MS_FX: ticks before it hurts, -1 = never */
    int impact_asset;    /* MS_SHOT: effect played where it lands, -1 = none */
    int trap;            /* a scenario trap's: `attack` against the defense, never misses */
    int trap_fixed;      /* a trap's attack record word 0x25: `attack` is the damage, no roll against the defense */
    int trap_hold;       /* its word 0x28 */
    int32_t trap_chance, trap_time; /* its words 0x29 and 0x2b: the stagger, -1 = table 25 */
    int strike_for;      /* MS_FX: ticks it keeps trying to strike after strike_in */
    int chart;           /* MS_FX: chart drawn and timed (8 = the shared one) */
    int has_box;         /* MS_FX: strikes within box (relative) instead of `half` */
    int mine;            /* 1: a mine lying (its child object), 2: its blast (never misses) */
    int mine_age;        /* mine 1: ticks since it was laid (the mine object's int 0x18) */
    int mine_gone;       /* mine 1: the child ended (touched or out of life), the blast follows */
    uint32_t born;       /* the world tick (obj_tick) it was made in: an effect's object is made by the effects pass, so its first tick is the next one */
    int drawn;           /* it ran in the last objects pass: an object is drawn by its own tick only (0x45e1e0), its last one included */
    float draw_t;        /* the frame counter it drew with: the count before that tick's step */
    uint32_t serial;     /* unique per object made, so a slot reused is not mistaken for it */
    uint32_t record;     /* the serial of the first object of the same effect record */
    int by_pass;         /* made by a record already running (the effects pass), not asked for in the tick's objects part */
    int light;           /* the object's +0xc0: Dark.njp part light + 1 lit around it, -1 = none */
    int fx_speed;        /* MS_FX: units a tick along fx_ang from (fx_x0, fx_y0), 0 = stands */
    int32_t fx_x0, fx_y0;
    int fx_n;            /* ticks it has moved */
    double fx_ang;       /* radians, (cos, -sin) */
    int32_t box[4];
    int follow;          /* MS_FX: 0 = stays, 1 = on the player, 2 + k = on enemies[k],
                          * FOLLOW_PARTNER = on the companion (of the `owner`) */
    int end_asset;       /* MS_FX: opt_cache entry + 1 played where it ends, 0 = none */
    int32_t hit_fx;      /* a spell's: effect id (20000+) played on each body it touches, 0 = none */
    int32_t hit_fx2;     /* a second effect on the body (the attack's word 0x4a), 0 = none */
    int hit_chart;       /* chart of both hit effects + 1 (words 0x23/0x4b); 0 = the shared one */
    int hit_sfx;         /* sound of a hit that lands (the object's +0x1dc), 0 = the usual */
    uint32_t sfx_tick;   /* obj_tick + 1 of the last tick it was played on */
    /* The engine's option-object rules (tick 0x45e1e0), used by spells 12, 15
     * and 21: `opt` switches them on. */
    int opt;
    int hit_all;         /* every body in the box on the tick it touches, else the nearest */
    int pierce;          /* each body once and fly on (table 21), else end on the first touch */
    uint32_t struck[(MAX_ENEMIES + 31) / 32]; /* pierce: enemies already hit, bit k = enemies[k] */
    int struck_player;   /* pierce: the player already hit */
    int struck_partner;  /* pierce: the companion already hit */
    int struck_remote;   /* pierce: bit `who` of the other humans' bodies already hit (network play) */
    int home;            /* MS_SHOT: enemies[home - 1] it turns toward; 0 = none */
    int home_deg;        /* turn rate in deg/tick (20 for spells, bolt_arg for bolts) */
    int32_t home_x0, home_y0; /* where it started (homing stops once past the target on both axes) */
    double ang;          /* MS_SHOT: heading in radians, (cos, -sin) */
    int sh_speed;        /* MS_SHOT: units a tick along `ang` (the engine's mover, 0x45e1e0: start + speed * n) */
    int32_t sh_x0, sh_y0; /* MS_SHOT: where it started */
    int sh_age;          /* MS_SHOT: ticks it has lived (n) */
    int sh_life;         /* MS_SHOT: life in ticks, -1 = until a wall or a body */
    int born_in_pass;    /* made during the object pass (the player's state, an enemy's blow: the engine builds the option object
                          * in the effects pass, 0x42fd60): the object pass does not tick it until the next tick */
    int sh_incr;         /* MS_SHOT: a homing object steps from where it stands instead of from its start */
    int home_mode;       /* MS_SHOT: the creation struct's homing flag (+0x08) is 1, with or without a target: Flame Strike and Elemental Strike balls step incrementally from tick 0 (0x45e1e0) */
    int run, orb;        /* a missile a run follows: runs[run - 1], its orb'th */
    int anim;            /* MS_FX: animation drawn (the object's +0x58) */
    int height;          /* draw height in world units (+0x54 / int 9) */
    int32_t srect[4];    /* the record's box (words 8..0xb), relative to its spot: what the picture is sorted by */
    int under;           /* the record's word 0x17: 0x80 = 2, drawn under the standing objects in that class; 0 = by its cells */
    uint32_t layer_mask; /* non-zero: bit k enables layer k (bolts 1..3) */
    int cadence_pm;      /* frame rate per mille per tick (+0x70; 0/1000 = 1 frame/tick) */
    int level;           /* a spell's cast level (its stagger, tables 70..78) */
    /* The miss text (effect 20012, 0x429ec0): `miss` = 1, drawn as pattern 0 of
     * OPTION 11000011 at `height`, which the effect moves tick by tick. */
    int miss, miss_age, miss_speed, miss_phase, miss_alpha, miss_shown;
    uint32_t eff_serial; /* the miss text is an effect: where it stands in the effect list (newest ticks first) */
    int blood;           /* MS_SHOT of the player's: the blow's absorption roll (0x44f990) was non-zero */
    int extra_spark;     /* the attack's word 0x48: 20 % of the time a second spark on the body (0x443cb0, 0x459690) */
    int mark;            /* SF_MARK_* the attack leaves on the body it staggers (an enemy missile's word 3) */
    int pool;            /* effects 21010..21012 (0x42cba0): opacity 500, falling to 0 over the last 30 of 120 ticks */
    int16_t tint[3];     /* record words 0x19..0x1b, R G B per mille (0, 0, 0 = none): the companion's Explosion, 500 500 1200 */
    int owner;           /* network play: 0 = this machine's (or an enemy's), 1 + slot = another human's (sf_world.maker as it was made) */
    int mine_serial;     /* a mine's number in the messages 0x2c / 0x2d (+0x154c of its owner) */
    int fx_free;         /* MS_FX flying: no wall stops it (the option's collision flag +0x110 is 0) */
    /* The Hunter's falling arrow (effect 9000, 0x42b9e0): the effect (a wait of rand % 15, then ten ticks that
     * bring the option down on its target) and the option itself in one record. */
    int volley;          /* 1 = one of these */
    int chill;           /* 1 = the ice effect 0x42d380 (a record with no graphic: its tick counter, its end piece) */
    int chill_time;      /* its wait, record +0x44: the end piece is made on its tick chill_time - 1 */
    int chill_t;         /* its tick counter, record +0x60 */
    int chill_asset;     /* opt_cache entry of its end piece, OPTION 11000033 */
    int vol_wait;        /* -2 not yet drawn, -1 over, else the ticks it waits */
    int vol_t;           /* the effect's own tick (+0x60) */
    int vol_go;          /* the wait is over (+0x2a0) */
    int vol_speed;       /* +0x20 (400) */
    int vol_target;      /* the enemy it falls on (index) */
    int vol_asset;       /* what the arrow is drawn with */
} missile_t;

/* A spell object (10000 + spell, 0x429ec0's handlers) at work after the
 * cast: its own clock, then what it spawns. */
typedef struct {
    int active;
    int owner;           /* as missile_t.owner */
    uint32_t eff_serial; /* its place in the effect list: newest ticks first (0x42fbb0 inserts at the head) */
    int spell;
    int age;             /* ticks since the cast (int 0x18) */
    int delay;           /* ticks it waits before acting (int 0x11) */
    int from_player, shooter, slot, level;
    int32_t attack, hit, hit_fx;
    int32_t x, y;        /* the caster's spot (it follows a caster still there) */
    int32_t ox, oy;      /* the object's own spot (ints 0x12/0x13): the caster's at the cast */
    int32_t rect[4];     /* the caster's body box (ints 0x14..0x17) */
    double aim;          /* radians, (cos, -sin) */
    int target;          /* enemies[target - 1] the orbs seek; 0 = none */
    int n;               /* blades, bolts, spears, orbs or lanes (tables 204..207) */
    int k;               /* bolts, spears or rings made so far (int 0xae) */
    int stop[MAX_ORBS];  /* a lane met a wall: nothing more along it (ints 0xa6..) */
    int end_len;         /* Ice Blast: the length of its first part's chart */
    int orb_slot[MAX_ORBS];   /* missiles[] of each orb */
    int32_t orb_x[MAX_ORBS], orb_y[MAX_ORBS]; /* where each orb is, or ended */
    int stage[MAX_ORBS];      /* 0 flying, 1..4 the next blast at its end, 5 done */
    int count[MAX_ORBS];      /* ticks since it ended */
} spellrun_t;

/* A blasted mine keeps its clock and throws debris (src/core/mine.c). */
typedef struct {
    int active;
    int owner;           /* as missile_t.owner */
    uint32_t eff_serial; /* its place in the effect list */
    int wait;            /* the blast was made in this frame's objects pass: the tail's first tick is the next frame's */
    sf_mine_tail tail;
    int slot[2 * SF_MINE_CHUNKS];       /* missiles[] of each chunk and of its companion */
    uint32_t serial[2 * SF_MINE_CHUNKS];
} minerun_t;

typedef struct {
    int active;
    int32_t x, y;
    int dir;
    int asset_idx;
    int mct_idx;         /* index in Scenario.Mct's NPC list, -1 = not from the scenario */
    int32_t mct_id;      /* Scenario.Mct NPC id: scripts target 12000000 + mct_id */
    char name[64];
    int32_t rect[4];     /* its body box around (x, y), the Scenario.Mct character's */
    int32_t box[4];      /* the tail's judgement box t5..t8, relative to (x, y) (not picked or collided with: unused) */
    int32_t balloon_y;   /* the tail's t11 (-65): the talk balloon's y offset, added to the screen y */
    int shown, mean;     /* its SHOW and MEAN flags: drawn, and picked / talked to */
    /* The state machine of the people's class (vtable 0x476dc0, tick 0x45d150): the state (+0xf0: 1 idle on
     * chart 0, 3 talk pose on chart 2, n + 4 an action on chart n + 3), the pending request (+0xf4), the busy flag
     * (+0xf8: an action runs), the frame counter (+0xec), movable (+0x100: C_STOP clears, C_MOVABLE sets) and
     * the action's loop window (+0x180 / +0x184 / +0x188). */
    int state, req, busy, movable;
    int frame;
    int act_loop;        /* it repeats: from frame act_at (-1 = the last) back to act_to (-1 = frame 0) */
    int32_t act_at, act_to;
    int draw_anim, draw_frame; /* what the state function handed to SetObject on its last tick */
    /* The wander (tick 0x45d150's walk branch, state 2 = 0x45d9f0, the walker 0x454210 in mode 3): `timer` is
     * +0xfc (the idle counter the tick compares with t3; 0 on entering state 1 / 3 / an action, -1 in state 2),
     * `wander` is +0xd0 == 1 (the tail's t10 == 0), `wspeed` / `wlimit` / `widle` the tail's t1 / t2 / t3
     * (+0xc4, +0xc8, +0xcc), `warea` the walk area x1, y1, x2, y2 in world coordinates (+0xd8..+0xe4). `walk` is
     * the embedded walker (+0x108): `wgoal` its goal (+0x10), `wtick` its counter (+0x44). */
    int timer;
    int wander;
    int32_t wspeed, wlimit, widle;
    int32_t warea[4];
    sf_walk walk;
    int32_t wgoal[2];
    int wtick;
    int net_pend, net_dir; /* a network client: 1 the host has told a spot, 2 it is walking there (+0x60, +0x64..) */
    int32_t net_x, net_y;
    int turn_to; /* +0xd4 (the tail's t9): C_SETANGLETO turns the NPC only when this is 1 (0x45d521) */
} npc_t;

/* A walk-in warp zone, resolved once per scenario load from Scenario.Scs. */
typedef struct {
    int32_t x, y;
    int32_t rect[4];
    char to_id[16];
    int32_t spawn_id;
} portal_t;

typedef struct {
    int open;
    char speaker[64];
    char text[2048];      /* Latin-1, printf directives expanded; "~item~" marks a menu choice */
    int nitems;           /* > 0: the message is a menu */
    int sel;              /* menu item chosen with the keyboard */
    int cancel_item;      /* menu item taken when backing out, -1 = none */
    int line0;            /* first wrapped line on screen */
    int anchored;         /* a speech balloon over (wx, wy) */
    int32_t wx, wy;       /* the speaker's world position */
    int lift;             /* the balloon's point this far above the speaker's feet */
    int status;           /* the companion's status balloon (0x4507a0): re-anchored each tick by 0x4575f0 */
    int thought;          /* window 1: the bubble tail (Hukidasi 5) in place of the speech tail */
} sf_dlg;

typedef struct {
    int active;
    int32_t x, y;
    int32_t rect[4];
    int rect_empty;      /* the Mct box is empty: rect is OpenSF's +-40 stand-in, the display object sorts as the point (x, y) */
    char name[64];
    int is_anim;
    int anim_or_pat;
    float anim_t;
    int asset_idx;
    int32_t mct_id;      /* scripts target 10000000 + mct_id */
    int shown;           /* the object's SHOW flag */
    int usable;          /* clicking it runs a [CHECK] block */
    int mean;            /* the object's MEAN flag: the mouse can pick it */
    int32_t link;        /* Mct +0xec: it stands in for enemy 14000000 + link (-1 = none) */
    int partner_use;     /* Mct +0xe8: TAB + click sends the companion to operate it */
    int solid;           /* the object's EXST flag: blocks walkability */
    int32_t trans;       /* SETCHARTRANS opacity, 0..1000 */
    int32_t blend;       /* Mct tail[3]: the display object's extra status bits (0x2000 = never fades as an occluder) */
    int floor;           /* floor-layer object: drawn under everything else */
    int light;           /* Dark.njp part light + 1 lit around it, -1 = none */
    int32_t height;      /* Mct tail[0]: drawn this high above its spot (flames, gate rings) */
    int dir;             /* the animation's chart (Mct raw[0]): 8, two objects of chapter 2 have 5 */
    int pass_shots;      /* solid, but missiles fly through it (+0xf8) */
    int16_t tint[3];     /* R, G, B strength per mille (+0x10c..) */
    int forced;          /* ABSOLUTEOBJECTFLAG: f_show / f_mean / f_exst replace the net flags */
    int f_show, f_mean, f_exst;
} sobj_t;

/* Floating text a script asks for with MESSAGEBOX (value = 0) or MESSAGEBOXVALUE
 * (value = 1, a number); lives one script tick. */
typedef struct {
    int32_t x, y;        /* world position of the character it hangs on */
    int ox, oy;          /* pixel offset */
    int value;           /* 1 = MESSAGEBOXVALUE: no backing box, shadow 1 px up */
    char text[256];      /* UTF-8, lines ended by '\n' as the script stores them */
    uint32_t rgb;
    int alpha;           /* 0..1000 */
} label_t;

typedef struct {
    int active;
    int32_t x, y;
    const sf_item *item;
    int32_t amount;      /* gold pieces, for the Gold item */
    sf_econ_state st;    /* this instance: rolled values, durability, identified */
    int model_idx;
    int is_anim;
    sf_drop_fall fall;   /* the drop's bounce (0x458930) */
    int halo;                /* +0xe0: the ticks of a rarity 3 item's pulsing light */
    int32_t net_id;      /* network play: the host's ground-object number, 0 = none */
    int net_pending;     /* client: a pick-up request is out for this drop */
} drop_t;

typedef struct {
    sf_ibn ibn;
    sf_tbd tbd;
    int32_t price_w[SF_ECON_NWEIGHT]; /* Table.Tbd 0x22: what each rolled value adds to the price */
    int has_price_w;
    int has_ibn;
    int has_tbd;
    sf_aid aid;                       /* enemy behaviour (Control.aid) */
    sf_upd hud;                       /* System/Game/Pattern/Bar.njp */
    sf_upd icons[ICON_FILES];         /* Item%04d.njp, indexed by sf_item.icon_file */
    int has_hud, has_icons[ICON_FILES];
    sf_upd compass;                   /* Player/Common/compasses.Njp */
    sf_caf compass_caf;               /* ... and compasses.Caf: how it unfolds */
    int has_compass;
    sf_upd cursor;                    /* System/Common/Pattern/System.njp */
    sf_upd font;                      /* System/Common/Pattern/Font01.njp: the engine's font 1 */
    int has_font;
    sf_upd font0;                     /* Font00.njp: the engine's font 0 (MS Mincho) */
    int has_font0;
    int has_cursor;
    sf_upd status;                    /* Status.njp: the item window's art */
    int has_status;
    sf_upd status_icon;               /* StatusIcon.njp: HUD status alerts (mission, durability) */
    int has_status_icon;
    sf_upd balloon;                   /* Hukidasi.njp: talk balloon corners (0..3) and tails (4, 5) */
    int has_balloon;
    sf_upd mine_pat;                  /* Character/OPTION/00001000/Pattern.Njp: the landmine (0 waiting, 1 armed) */
    int has_mine_pat;
    sf_upd miss_pat;                  /* Character/OPTION/11000011/Pattern.Njp: the miss text (effect 20012) */
    int has_miss_pat;
    sf_upd portal_pat;                /* Character/OPTION/10000020/Pattern.njp: Transport's four pieces */
    int has_portal_pat;
    sf_upd dark;                      /* Dark.njp: the darkness and its lights */
    int has_dark;
    sf_upd magic_icon, magic_bar;     /* MagicIcon.njp (26 px) and MagicBarIcon.njp (16 px) */
    int has_magic;
    char_assets powerup, unlock;      /* Player/Common: engine animations 500 and 502 */
    char gamedir[1536];
    char_assets models[MAX_ITEM_MODELS];
    int model_state[MAX_ITEM_MODELS]; /* 0=unloaded, 1=ok, -1=err */
} sf_item_bank;

/* What one shop has for sale; INITTRADE fills it, TRADE opens it. */
typedef struct {
    const sf_item *stock[MAX_STOCK];
    sf_econ_state st[MAX_STOCK];
    int cx[MAX_STOCK], cy[MAX_STOCK]; /* top-left cell on the 9 x 10 shelf */
    int n;
} sf_shop;

/* Where a carried item sits, as a save stores it. */
typedef struct {
    int list;                /* 0 = backpack, 1 = belt, SPEC_LIST0 + n = special list n,
                                STORE_LIST0 + n = storage tab n, WH_LIST = the warehouse, PET_LIST = the companion's bag */
    int gx, gy;
    int keep;                /* PET_LIST: never sold */
} sf_cell;

typedef struct {
    const sf_item *eq[SF_PSTAT_NEQUIP];      /* SF_EQUIP_* slots, the save's order */
    sf_econ_state eq_st[SF_PSTAT_NEQUIP];
    const sf_item *bag[MAX_BAG];             /* backpack and belt; gold is kept apart */
    sf_econ_state bag_st[MAX_BAG];
    sf_cell bag_at[MAX_BAG];
    int bag_count;
    int scroll;              /* first bag row shown in the panel */
    int32_t level;           /* for the equip requirement */
    int open;
    int32_t gold;        /* shown in the panel; sf_game.gold is the live value */
    int32_t atk, def;    /* shown in the panel: the effective values */
    int32_t weight;      /* total weight of worn equipment */
    sf_shop *shop;       /* the shop window on screen, NULL = none */
    const int32_t *price_w; /* price weights, NULL = not loaded */
    int shop_scroll;
    const sf_item_bank *bank; /* for the window's art; NULL = the text list */
    int sheet_open;           /* the STATUS window, left half */
    const int32_t *eff;       /* its values: the character's effective block */
    const int32_t *aff;       /* the eight affinities (elemental levels) */
    sf_pstat *ps;             /* class, sex and mines carried */
    struct sf_game *game;     /* what a drug restores besides HP: MP, the companion; NULL = HP only */
    char hero[32];
    int exp_pm;               /* experience towards the next level, per mille */
    int store_open;           /* the storage window, left half */
    int store_tab;
    const int32_t *store_ok;  /* EXSTRGn: tab n is usable when non-zero */
    int magic_open;           /* the MAGIC window: the STATUS window's other tab */
    int magic_page;           /* six spells a page, four pages */
    int magic_drag;           /* spell on the cursor, -1 = none */
    int special_open;         /* the SPECIAL ITEM window, in the item window's place */
    int sel_spell;            /* what a right click casts, -1 = the plain attack */
    int mag_none;             /* with sel_spell -1: magic mode and no spell (+0x1288 = 0), the small attack icon, the right click idle */
    int map_open;             /* the automap: a left-half window (the spell bar slides right of it, as for the status window) */
    int full_window;          /* a full-width window (Mission List, Help, the card table): view mode 0x11 hides the spell bar */
    int power_ready, power_on, power_flash; /* Increased-Power Mode, for the bar */
    int running;              /* WALK vs RUN toggle for the bar's RUN/WALK buttons */
    int run_mode;             /* the toggle alone (without the hold key): the save's run flag */
    int unlock_on;            /* SETUNLOCKSW: the lock animation plays on the player */
    int shield_on[2], shield_t[2], shield_asset[2]; /* Magic Shield (+0x1628) and Counter Burst (+0x1630) glows: option 11000240 / 11000250 (0x444a20, 0x444b00) */
    int aura_on[3], aura_t[3]; /* Power, Berserker, Energy Shield auras (0x4448b0, 0x444960, 0x444be0) and their frame counters */
    int tick;                 /* 33 ms ticks, for blinking and the two animations */
    int belt_press[BELT_W * BELT_H]; /* OpenSF: ticks left of a belt pocket's pressed look after a use */
    const sf_item *belt_press_it[BELT_W * BELT_H]; /* what it shows then (the pocket may be empty by now) */
    sf_econ_state belt_press_st[BELT_W * BELT_H];
    /* The item on the cursor: a left click lifts one and puts it down. */
    const sf_item *held;      /* NULL = the hand is empty */
    sf_econ_state held_st;
    sf_shop *held_shop;       /* lifted off this shop's shelf and not paid for yet */
    int held_keep;            /* ... and it was a kept one of the companion's bag */
    int store_wh;             /* the storage window shows: 0 the tabs, 1 the warehouse, PET_WINDOW the companion's bag */
    /* The amount box a right click on a gold pile opens (0x441ab0): where it
     * sits, the typed text, the caret, and the pile (bag entry and its list). */
    struct { int open, x, y, len, cur, idx, list; char text[8]; } gprompt;
    int tip_rest, tip_tick, tip_mx, tip_my; /* ticks the cursor has rested (+0xa978) */
    int tip_flag;        /* an item was hovered on the last tick (+0xa980) */
    uint64_t dbl_ms;          /* previous left click on an item slot for double-click */
    int dbl_x, dbl_y, dbl_src, dbl_a, dbl_b;
    int alt_set;              /* 0 = Weapon/Shield Set I, 1 = Set II (the save's weapon_set) */
    int alt_lock[4];          /* right-click shared-slot flags: W-I, W-II, S-I, S-II (set_lock) */
} sf_inv;

typedef struct {
    SDL_AudioDeviceID dev;
    SDL_AudioStream *bgm_stream;
    sf_voc bgm;
    int bgm_index;
    sf_voc sfx;
    /* One stream per copy of each clip, created on first use:
     * sfx_voice[copy * sfx.count + clip], `sfx_copies` copies (the bank's
     * extra + 1), like the DirectSound buffers RKC_DSOUND duplicates. */
    SDL_AudioStream **sfx_voice;
    int sfx_copies;
    int sfx_log;              /* print every play decision to stderr (env OPENSF_SFX_LOG) */
    const char *why;          /* what the next play is for, for that log (see audio_why) */
    int muted;
    int unfocused;            /* the window is not the foreground one (see audio_set_focus) */
    float bgm_vol;
    float sfx_vol;
    int vol_open;
    int vol_sel;
    int vol_drag;
} sf_audio;

typedef struct {
    sf_map map;
    sf_nav nav;
    sf_mct mct;
    int has_mct;
    sf_scs scs;
    int has_scs;
    portal_t portals[MAX_PORTALS];
    int nportals;
    char scenario_id[32];
    char map_name[64];
    char area_name[128];

    char_assets enemy_cache[MAX_CACHE];
    int n_enemy_cache;
    char_assets npc_cache[MAX_CACHE];
    int n_npc_cache;
    char_assets obj_cache[MAX_CACHE];
    int n_obj_cache;
    char_assets opt_cache[MAX_OPT_CACHE]; /* Character/Option: missiles and effects */
    int n_opt_cache;
    missile_t missiles[MAX_MISSILES];
    spellrun_t runs[MAX_RUNS];
    minerun_t mruns[MAX_MINE_RUNS];
    uint32_t missile_serial;
    int in_effects;      /* game_tick_effects is running */
    uint32_t obj_tick;      /* world ticks done (game_tick_effects ends one) */
    uint32_t effect_serial; /* counts the effects made, for the list's newest-first order */
    int arrow_asset;     /* opt_cache entry of the Hunter volley arrow (00000003), -1 = none */
    int bolt_asset;      /* opt_cache entry of the layered bowgun bolt (00000000), -1 = none */
    int stone_asset;     /* opt_cache entry of the sling stone (00000001), -1 = none */

    enemy_t enemies[MAX_ENEMIES];
    npc_t npcs[MAX_NPCS];
    sobj_t sobjs[MAX_SOBJS];
    drop_t drops[MAX_DROPS];
    label_t labels[MAX_LABELS];
    int nlabels;
    int portal_shown;    /* Transport's portal has an end on this map, at (portal_x, portal_y) */
    int32_t portal_x, portal_y;
    int portal_age;      /* its tportal_t age when this end was last set */
    struct { int active; int32_t x, y; int age; char name[25]; } rportal[4]; /* the other players' portals, an end on this map */
    int maker;           /* whose turn it is: what is made now belongs to 0 = this machine, 1 + slot = another human (missile_t.owner) */
    struct sf_game *actor[4]; /* network play: the other humans on this map by slot, each a game of its own (play_actor.c) */
    int player_grey;     /* the player is drawn petrified */
    int player_dx;       /* the body is drawn (dx, -dx) off its spot: -10 at rest, +-10 for 4 ticks after a hit (+0x1588) */
    /* the other human players of a network game (play_net.c fills it every frame; empty in single player) */
    struct { int active, slot; int32_t x, y; int dir, anim, frame; const char_assets *ca; const sf_inv *inv; char name[25];
             int dx, grey; int aura[5]; /* as player_dx, player_grey, sf_game.aura_show */
             int alive; /* a target for the enemies */ } remote[3];
    struct { int active, slot; int alive; } rpartner[3]; /* their companions: actor[slot]->partner */
} sf_world;

enum {
    PT_ORD_NONE = 0,
    PT_ORD_ATTACK,
    PT_ORD_MOVE,
    PT_ORD_FETCH,
    PT_ORD_DASH,
};

/* The companion at the player's side. */
typedef struct {
    int present;         /* 1 when the player owns a valid companion (even while KO'd) */
    int asleep;          /* the player has no HP: 0x45f670 skips the state (0x45f960), so it is not drawn or picked */
    int active;
    int kind;            /* row of table 60 */
    char_assets ca;      /* Character/PARTNER/<folder> */
    sf_partner_look look;
    sf_partner_stats st;  /* its table values plus the worn items' companion options */
    int32_t gear[9];      /* what the worn items' companion options (30..38) add, in the order of partner_stats */
    int32_t hp;           /* 0 = knocked out (save stat 77 holds respawn ticks) */
    int32_t hp_rem;       /* fractional HP regen remainder (thousandths) in INACTIVE mode */
    int32_t x, y;
    int dir, anim, hit_done, target;
    float anim_t;
    int passive;          /* SPACE or HUD click: Inactive, untargetable, regens HP */
    int order;            /* PT_ORD_* explicit order from TAB+click */
    int order_idx;        /* drop index for PT_ORD_FETCH */
    int32_t order_x, order_y; /* target world point for PT_ORD_MOVE / PT_ORD_DASH */
    int dash_ticks;       /* remaining ticks for PT_ORD_DASH */
    int32_t draw_dx, draw_dy; /* the drawing offset of the AI (-10, +10), mirrored while it flinches */
    int bar_show, bar_asset, bar_t; /* the HP bar object while Moon is on (0x45f550): shown, option asset, frame counter */
    sf_partner_ai ai;     /* core companion AI state machine */
} partner_t;

/* Transport's portal (0x420020): one end in the field where it was cast,
 * the other on the town's entry 100 (point 400 + player). */
typedef struct {
    int active;
    int32_t scen, x, y;  /* the field end */
    int32_t town;        /* the field's town (Scenario.Mct parent_id) */
    int inside[2];       /* standing on the field / town end since arriving */
    int wait[2];         /* ticks before each end's flare plays again */
    int frame[2];        /* the frame of each end's flare playing (+0x5c, +0x60) */
    int age;             /* ticks since it opened: the four pieces settle from 0, 7, 14, 21 */
} tportal_t;

/* What the scenario scripts see and change. */

/* One streak of SETTINGRAIN, in screen pixels. */
typedef struct {
    int age, x, speed, len, alpha;
    double ca, sa;            /* cos and sin of its angle, 3 pi / 2 - pi / (10 + rand % 10) as the engine's constants */
} rain_t;
enum { MAX_RAIN = 2048 };

typedef struct sf_game {
    sf_world *w;
    struct sf_game *home;     /* network play: this is another human's player (1 + slot = `actor`) simulated on this machine; */
    int actor;                /* `home` is the game of the map he is on. His blows stagger and spark here, but take no HP */
    int mine_serial;          /* +0x154c: the number of the next mine laid */
    sf_item_bank *items;
    sf_inv *inv;
    sf_dlg *dlg;
    const sf_i18n *i18n;
    sf_scr vm;
    int has_vm;
    sf_scr_globals globals;   /* quest/save/warp variables, kept across scenarios */
    int32_t gold, level, sex;
    int32_t entry_spawn;      /* spawn id the current scenario was entered at */
    int net_mode;             /* PLAYMODE: 0 single player, 1 host, 2 client (play_net.c); the scripts read it */
    int foreign;              /* host: the game of a map only clients stand on (play_net.c foreign_game), ticked without a player */
    sf_scr_globals *script_globals; /* what the scripts read and write: NULL = `globals`; a foreign map shares the host's */
    int net_slot;             /* this machine's player number (MYPLAYERNO); 0 off-line and on the host */
    int32_t px, py;           /* player position */
    int pdir;                 /* the player's facing (+0x31c), 0..7: the companion is made facing the same way (0x4501c0) */
    int talk_serial;          /* counts the boxes the scripts have opened */
    int warp_pending;         /* a script asked for CHANGESCENARIO */
    int32_t warp_scen, warp_spawn;
    int *enemy_phase;         /* per Scenario.Mct enemy: its +0x298, drawn as the map loads */
    int nenemy_phase;
    uint8_t *enemy_dead;      /* per Scenario.Mct enemy */
    int nenemy_dead;
    int heal_pending;         /* a script asked for HEALLIFE */
    sf_audio *au;             /* for PLAYSOUND; NULL = silent */
    sf_shop shops[MAX_SHOPS];
    sf_combat_tables ct;      /* damage and experience curves (Table.Tbd) */
    sf_pstat ps;              /* the character sheet: base values, as a save stores them */
    sf_pstat_item eq[SF_PSTAT_NEQUIP]; /* worn gear snapshot, rebuilt by game_player_stats */
    int32_t eff[SF_PSTAT_NSTATS]; /* base + worn gear; rebuilt by game_player_stats */
    int32_t aff[SF_PSTAT_NAFFINITY]; /* affinities, which are also the elemental levels by element */
    int32_t exp, kills;
    int level_up;             /* just levelled: the main loop refills HP */
    int level_up_class;       /* ... and the level-5 switch to Warrior happened (sound 0x40 before 0x3f) */
    char lvmsg[1800];         /* the level-up message (0x450fb0): its text, newline-ended lines */
    int lvmsg_ticks;          /* its counter, 900 down to 0 (+0x1560) */
    int lvmsg_x0, lvmsg_y0, lvmsg_w, lvmsg_h, lvmsg_x, lvmsg_y; /* its rect on 640 x 480, and where it is now */
    int rain_split;           /* the caller ticks the rain itself, after the HUD bars (game_rain_after) */
    int kill_by_spell;        /* the kill being counted was a spell's */
    int hit_mark;             /* SF_MARK_* of the spell hit being dealt, read once */
    int hurt_mark;            /* SF_MARK_* of the player's stagger playing */
    int frozen;               /* the player's stagger is a petrified one: no new stagger */
    int mine_cooldown;    /* ticks before another mine can be laid */
    /* Increased-Power Mode: kills charge it, P spends the charge. */
    int aura_t[5];            /* the player's aura frame counters (+0x1558, +0x15f4, +0x15f8): count only while the aura is drawn */
    int aura_show[5];         /* what the last player tick drew of them: the frame + 1, 0 = not drawn */
    int power_charge, power_ticks, power_flash;
    int bolt_aim_set;         /* +0x1268: the attack's stored aim angle toward a click point, set by the input (else the facing) */
    int32_t bolt_aim_x, bolt_aim_y;
    int identify_pick;        /* player +0x1624: the Identify spell is waiting for an item to be picked */
    int walk_step, atk_step, cast_step; /* the character's speed steps (0..9) */
    int unlock_sw;            /* SETUNLOCKSW's value, good for one script tick */
    int npcs_ticked;          /* the people already ran this tick (game_npcs_early), so the script tick skips them */
    int ptr_held;             /* the left button is down (the mouse object's +8, read by CCHECKn) */
    int32_t ptr_obj;          /* Mct id of the topmost mean scenery object under the cursor, -1 none */
    /* Spells that stay on (their cast level; 0 = off), all paid for with MP
     * and all dropped when MP reaches 0. */
    int buff_moon, buff_berserk, buff_eshield, buff_mshield, buff_counter;
    int32_t hp_regen_acc; /* fractional HP regen accumulator (-99..99 hundredths) */
    int32_t mp_drain_acc; /* fractional MP regen/drain accumulator (-99..99 hundredths) */
    int drain_tick;
    int kill_by_partner;   /* the blow being settled is the companion's */
    int partner_struck;    /* an enemy's shot or spell hurt the companion since this was last cleared */
    partner_t partner;
    /* SETTINGRAIN: a batch starts on the next tick, then falls off screen. */
    int rain_batch;
    uint8_t rain_rgb[3];
    int nrain;
    rain_t rain[MAX_RAIN];
    /* STARTVISUAL: a full-screen picture that holds the world still. */
    int vis_len;              /* ticks before input counts; -1 = none on screen */
    int vis_id, vis_tick, vis_page, vis_click, vis_loaded;
    sf_upd vis_upd;
    int endgame_pending;      /* 1 when campaign finale (epilogue + credits) triggers */
    int endgame_vis_id;       /* 0 = Waiting.njp pat 4 (Ep1), 2/4/6 = VisualNN.njp */
    /* STARTCARDGAME: blackjack against the house, holding the world too.
     * The fields follow the engine's: a 15-tick step per card. */
    int card_on, card_t, card_dealt, card_fly, card_pending, card_house_done, card_stood;
    int card_end, card_result, card_click, card_loaded;
    float card_acc;
    sf_card_table card;
    sf_upd card_upd;
    sf_upd wait_icon;         /* WaitIcon.njp: the pictures' "next" marker */
    int has_wait_icon;
    /* The automap (N): Scenario/<id>/Scenario.njp under the explored mask. */
    sf_msk mask;
    int32_t mask_scen;        /* scenario number of `mask`, -1 = none */
    int vanilla_masks;        /* started from the game's own save: its masks apply */
    int write_vanilla_masks;  /* the session's save is a game slot (Save/000N.Ssv) written back to: the masks go to
                               * the original's Save/M<id>00.msk, as at 0x4181d0; else to Save/opensfM<id>00.msk */
    sf_upd map_pic, map_icon;
    int has_map_pic, has_map_icon, map_open, map_sx, map_sy, map_tick;
    int map_flash; /* the frame's pulse counter (+0xa994): counts only the ticks the map window is drawn, 0..59 */
    int map_persist;          /* the interactive game: masks are written back */
    /* Where a map change saves (0x426200 -> 0x44b580): the session's own file, which the main
     * loop points these at: `save_out` (--save-out) else `own_save` (our file, or the Title Screen
     * slot); both empty = nowhere safe, so nothing is written. `save_base` is the save it started from. */
    const char *save_base, *save_out, *own_save;
    struct { int away, leaving, leave_len; int32_t gold; int note_t; int32_t note_gold; } pet; /* play_pet.c: ticks left in town / of
                                  setting off, the gold it brings, the note over the bar once it is back */
    sf_osx side;              /* <save>.osx: the extras' state the .Ssv cannot hold, written with it (empty: nothing) */
    int player_down;          /* the player has fallen: the world goes on without him as a target */
    int skip_autosave;        /* a debug jump between scenarios: not a map change of the game's */
    int32_t map_last_x, map_last_y;
    const char *gamedir;      /* for effects loaded on first use */
    int *php;                 /* the player's HP, which the main loop keeps; NULL = none */
    const int *php_max;       /* the player's max HP; NULL = full */
    int talk_window;          /* window of the last talk: 0 normal, 1 the partner's */
    int32_t gate_id;          /* WARPGATE's operand, for DELETEWARPGATE */
    /* DRAWQUESTNAME: a mission's name over the bar for quest_flash ticks. */
    int quest_flash;
    int32_t quest_shown;
    /* The player's stagger: the main loop sets hurt_mode (SF_FLINCH_*) each
     * frame and plays a stagger when hurt_new is raised. */
    int hurt_mode, hurt_new, hurt_time, hit_magic;
    int death_begun;    /* the fall's first state tick has run (0x435b60 at counter 0: drop, gold, sound, effect) */
    int hp_unapplied;   /* HP the hurt routine has taken this tick that the caller has not subtracted yet (0x443cb0 subtracts per hit) */
    int hp_fallen;      /* the HP the last blow left, below 0: the original keeps it, and its bar sinks past the end before it rises again */
    /* The hit counter +0x1588: 4 once a hit's tail ran (when it was 0), counting down a tick; the body
     * is drawn at (+10, -10) on an odd value, (-10, +10) on an even one, in every state. pshake_draw
     * is the value the tick's state draw read. */
    int pshake, pshake_draw;
    int hurt_push;            /* the stagger playing pushes the player (0x1578 == 0) */
    int hurt_delay;           /* ticks before that push starts (the attack's word 0x4c) */
    int blow_chart;           /* chart of the player's blow being settled, -1 = a bolt */
    int blow_staff;           /* the blow settled is the unarmed state's with a staff or rod (kind 8, 9): effect 21004 + rand % 3 */
    int strike_landed;        /* the last game_strike hit its body (a miss plays nothing) */
    int enemy_landed;         /* the last game_enemy_hits passed the hit roll (even if a shield took it) */
    tportal_t tportal;
    int warp_at;              /* the pending warp lands on (warp_x, warp_y), not an entry */
    int32_t warp_x, warp_y;
    int32_t hit_fx, hit_fy;   /* where the last blow on the player came from */
    int32_t hurt_fx, hurt_fy; /* where the blow that staggered the player came from (the push's angle) */
    int hurt_zero;            /* a hit since the stagger began zeroed its time (0x443cb0): it ends with one push of 120 */
    /* Spell / earth-blast camera shake (0x412690 / 0x412720). */
    int shake_t, shake_dur, shake_amp, shake_axis;
    int32_t shake_map;
    int shake_x, shake_y;
} sf_game;


/* range_box: SFlare.Cfg field 8, the ON/OFF on the "Click Range" row; OpenSF
 * lets it show or hide the box around the cursor (the original always draws it).
 * save_image: field 6, "Save Image at Game End": the load screen's picture is
 * taken when the game is saved and left.
 * The rest are OpenSF's own, on the "OpenSF Options" page of the ESC menu:
 * sfx_mix, off by default: each sound at its own volume instead of the
 * original's single effect volume. (A "Steady Attack" switch lived here: the original has no blow
 * shake, so it was removed; opensf-video.cfg keeps its slot, read and ignored, written as 0.) dbl_click, off by default:
 * a double left click equips, uses, moves or buys an item (the original only
 * has the right click). end_credits, off by default: the campaign's last
 * epilogue saves, rolls the credits and returns to the title (the original
 * shows the epilogue and goes back to the game). usable_hint, on by default: a
 * usable scenery object (a chest, a lever) under the cursor is tagged "Use"
 * when it has no name of its own (the original shows the pick box and draws
 * the hovered object lighter, as OpenSF always does). belt_press, on by default: a belt pocket's icon is drawn pressed (1 px down and
 * right, 35 % darker) for 150 ms when its item is used (the original shows nothing). The I / II buttons of
 * the item window are the original's (0x406aa0: a left click swaps the weapon set, a right click on the
 * active set's button locks its slot; no switch, the 19th number of the file is retired). fixed_walk, off by default: OpenSF's old fixed walk and run strides and
 * animation paces for every character instead of the engine's (trunc(W[r] * 20) units a tick from
 * the walking-speed stat, 0x450080).
 * close_btn, off by default: the window's close button quits (the original ignores it: WM_CLOSE returns 0 in 0x402b30,
 * so the game ends only through the ESC window and the title's EXIT). bg_sound, off by default: the sounds and the music keep playing while the window is not the
 * foreground one (the original's DirectSound buffers go silent then). smooth_cam, off by default: the camera follows the player smoothly and stops at the
 * map's edge (OpenSF's own); off, it is the engine's scroll: the player's pixel minus the screen point he
 * stands on, no clamp, no easing (cam.h). */
typedef struct {
    int objects, shadow, darkness, range, prio[5], range_box, save_image, sfx_mix;
    int dbl_click, end_credits, usable_hint, belt_press, smooth_cam;
    int fixed_walk;
    int bg_sound, close_btn;
    int balloon_on_screen; /* off by default: a talk balloon sits where the engine puts it (0x417300), even partly off screen */
    int latin1_accents;    /* on by default: text is Latin-1 with OpenSF's accent marks (pt_BR); off, the engine's own reading of the bytes (Shift-JIS) */
    int help_extra;        /* off by default: the Help window has OpenSF's second page of extra keys (the original has one page) */
    int path_assist;       /* off by default: a click walks over OpenSF's A* path (the original has none: its walker heads straight for the click and follows walls) */
} play_opt;
extern int g_hud_bag_full; /* inv.tick + 1 of the last pickup refused for want of room (0 = none): hud_warnings */
extern play_opt g_opt;

/* network play (play_net.c): rows of the ESC window and the spawn slot of 0x426200 (entry * 4 + slot) */
typedef struct { int n; char line[4][96]; } net_esc_rows;
extern net_esc_rows g_net_esc;
extern int g_spawn_slot;
extern int g_net_active;   /* a session runs: world_spawn_drop marks the drops for the network */
void game_net_store(void *user, int32_t id, int32_t value); /* the script stored a NET flag (host) */
void game_net_revive(sf_game *g, int32_t enemy_id, int32_t x, int32_t y, int32_t dir); /* info 0x24 */
void game_resurrect(sf_game *g, int32_t ch, int32_t x, int32_t y, int32_t dir);

/* An OSF_SOLO switch of play_opt: off in a network session. */
#define OSF_OPT(f) (g_opt.f && !g_net_active)

/* The waypoints of a click's walk. The original has no path search (its walker heads for the click and follows walls),
 * so with "Path Finding on Clicks" off the one waypoint is the goal itself. */
static inline int player_path(const sf_nav *nav, int32_t sx, int32_t sy, int32_t gx, int32_t gy,
                              sf_wp *out, int max_out) {
    if (OSF_OPT(path_assist)) return player_path_astar(nav, sx, sy, gx, gy, out, max_out);
    if (max_out < 1) return 0;
    out[0].x = gx; out[0].y = gy;
    return 1;
}
enum { PK_ENEMY, PK_OBJ, PK_ITEM, PK_PEOPLE, PK_COMPANION };

/* full: the screen mode now; start_full: "Screen Mode at Start" (the ESC window's first row, SFlare.Cfg field 0) */
typedef struct { int full, aspect, scale, start_full; } video_cfg;

static const int ASPECT_W[4] = { 640, 768, 854, 1138 };

enum { PLAYER_NLAYERS = 32 };

#define WIN_X (SCREEN_W - 320) /* the item window hugs the right edge */
enum { WIN_W = 320, WIN_H = 416, CELL = 32, GRID_X = 16, GRID_Y = 264 };

enum { CARD_HIT_X = 230, CARD_STAND_X = 336, CARD_BTN_Y = 338, CARD_BTN_W = 98, CARD_BTN_H = 32 };

enum {
    /* the original's ESC window (0x4103c0): six toggles, the click range size and priority rows,
     * the two volume sliders, five buttons; MR_OPENSF is OpenSF's one extra button */
    MR_SCREEN, MR_OBJECTS, MR_SHADOW, MR_DARK, MR_SAVE_IMAGE, MR_RANGE_BOX,
    MR_RANGE, MR_PRIO,
    MR_SFX, MR_BGM,
    MR_MISSIONS, MR_MAP, MR_HELP, MR_SAVE_TITLE, MR_SAVE_QUIT, MR_OPENSF, MR_ROWS,
    MENU_ROW = 18,
};

/* the "OpenSF Options" page: OpenSF's own switches, apart from the original's */
enum { OR_SCREEN, OR_ASPECT, OR_SIZE, OR_SFX_MIX, OR_DBL_CLICK, OR_END_CREDITS, OR_USABLE_HINT,
       OR_BELT_PRESS, OR_SMOOTH_CAM, OR_FIXED_WALK, OR_BG_SOUND, OR_CLOSE_BTN, OR_BALLOON, OR_LATIN1, OR_HELP_EXTRA, OR_PATH, OR_KEYS, OR_SAVE, OR_EXIT, OR_BACK, OR_ROWS,
       /* osf_walk's other answers: the section tabs (*value = the section), an OSF_EXTRAS switch (OR_X0 + its index) */
       OR_TAB = OR_ROWS, OR_X0 };

/* ---- OpenSF extras: quality-of-life switches (opensf-extras.cfg, key=value) ----
 * One line declares a switch: X(field, "English label", section, default, class). The field is also its key in
 * opensf-extras.cfg and, as "ui.x_<field>", its translation key. Additions are off by default (0),
 * fixes of what the user saw as faults of the original on (1); a crop run has them all off. Read them only
 * through OSF_X(field). With all of them off the game must be the same as without them (no engine rand(), no
 * change to the tick order). The class says what a switch does in a network session (docs/net-design.md 9g):
 *   OSF_SOFT  works: no message, random draw or thing another machine simulates or sees changes by it
 *   OSF_HARD  works only when "Hard Mods in Network Games" is on, and then every player must have the same ones
 *   OSF_SOLO  off: hard, but the other machines would not follow it even if they had it; the row says why
 *   OSF_PLAIN a setting, not a mod
 * Unsure means OSF_HARD. Keep each section's lines together, a new one at the end of its section. */
enum { OSF_PLAIN, OSF_SOFT, OSF_HARD, OSF_SOLO };
enum { OSF_SEC_GENERAL, OSF_SEC_INTERFACE, OSF_SEC_ITEMS, OSF_SEC_COMPANION, OSF_SEC_CAMERA, OSF_NSEC };
#define OSF_EXTRAS(X) \
    /* General */ \
    X(hard_net, "Hard Mods in Network Games", OSF_SEC_GENERAL, 0, OSF_PLAIN) \
    /* Interface */ \
    X(hud_belt_count, "Belt Counts", OSF_SEC_INTERFACE, 0, OSF_SOFT) \
    X(hud_class_progress, "Class Progress on STATUS", OSF_SEC_INTERFACE, 0, OSF_SOFT) \
    X(hud_enemy_info, "Enemy Element by Its Name", OSF_SEC_INTERFACE, 0, OSF_SOFT) \
    X(hud_quest, "Active Mission Tracker", OSF_SEC_INTERFACE, 0, OSF_SOFT) \
    X(hud_warnings, "Warnings over the Bar", OSF_SEC_INTERFACE, 0, OSF_SOFT) \
    X(fix_crowd, "Enemies in a Crowd Stay Behind Walls", OSF_SEC_INTERFACE, 1, OSF_SOFT) \
    X(fix_props, "Ground Items Behind Gate Winches", OSF_SEC_INTERFACE, 1, OSF_SOFT) \
    X(bar_flash, "STATUS, ITEM, MENU Light Up When Pressed", OSF_SEC_INTERFACE, 1, OSF_SOFT) \
    X(dark_maps, "Darkness Only on Dark Maps", OSF_SEC_INTERFACE, 1, OSF_SOFT) \
    /* Items */ \
    X(alt_tags, "Hold Alt: Names of Every Drop", OSF_SEC_ITEMS, 0, OSF_SOFT) \
    X(compare_tip, "Compare with the Equipped Item", OSF_SEC_ITEMS, 0, OSF_SOFT) \
    /* takes shared gold with pick-ups (info 0xc) nobody clicked for */ \
    X(auto_gold, "Pick Up Gold by Walking Over It", OSF_SEC_ITEMS, 0, OSF_HARD) \
    X(ctrl_move, "Ctrl+Click Moves, Sells, Buys", OSF_SEC_ITEMS, 0, OSF_SOFT) \
    X(tint_unusable, "Tint Items You Cannot Wear", OSF_SEC_ITEMS, 0, OSF_SOFT) \
    X(sort_btn, "Sort Button (Bag, Storage)", OSF_SEC_ITEMS, 0, OSF_SOFT) \
    X(belt_tip, "Tooltips of the Belt's Items", OSF_SEC_ITEMS, 0, OSF_SOFT) \
    X(stack_items, "Stack Potions and Food", OSF_SEC_ITEMS, 1, OSF_SOFT) \
    /* Companion */ \
    /* no message says that the companion left: the others would go on seeing it */ \
    X(pet_bag, "Companion's Bag, Sells in Town", OSF_SEC_COMPANION, 1, OSF_SOLO) \
    /* takes the item without a word (info 0xc) to the others: it would lie there still */ \
    X(pet_fetch, "Fetched Gear Goes to Its Bag", OSF_SEC_COMPANION, 1, OSF_SOLO) \
    /* Camera */ \
    X(zoom, "Camera Zoom (Ctrl + Wheel)", OSF_SEC_CAMERA, 0, OSF_SOFT) \
    X(zoom_region, "Zoomed Out: Chapter 1 Around the Map", OSF_SEC_CAMERA, 1, OSF_SOFT)
typedef struct {
#define OSF_X_FIELD(f, label, sec, on, cls) int f;
    OSF_EXTRAS(OSF_X_FIELD)
#undef OSF_X_FIELD
    int none_; /* keeps the struct non-empty */
} osf_extras;
enum {
#define OSF_X_CLS(f, label, sec, on, cls) OSF_CLS_##f = cls,
    OSF_EXTRAS(OSF_X_CLS)
#undef OSF_X_CLS
};
extern osf_extras g_x;
extern osf_extras g_x_net; /* the hard switches the network session runs with, fixed when it starts */
extern int g_osf_tab; /* the OpenSF Options page's section shown */
#define OSF_X(f) (g_net_active && (int)OSF_CLS_##f >= OSF_HARD ? g_x_net.f : g_x.f)
void extras_load(void);  /* opensf-extras.cfg of the working folder; unknown keys are ignored */
void extras_store(void); /* only after extras_load (crop runs never write it) */
uint32_t extras_net_start(char *list, size_t sz); /* fixes g_x_net; the keys that are on, and their sf_net_mods_hash */
int osf_x_count(void);
int extras_selftest(void); /* --test-extras: 0 = passed */
int osf_x_find(const char *key); /* the switch's index, -1 = none (for --crop-x) */
/* Items extras (play_ui.c): the Alt tags of every drop, drawn by render_frame while g_alt_tags is set
 * (OSF_X(alt_tags) and the "show drops" key held); alt_tag_at: the drop whose tag is at (mx, my), -1 = none */
extern int g_alt_tags;
int alt_tag_at(int mx, int my);
int g_atag_count(void); /* the tags the last frame drew */
/* Ctrl(+Shift)+click on a grid with the storage or a shop open: bag <-> storage, sell, buy. 1 = taken. */
int ui_quick_move(sf_game *g, sf_inv *inv, sf_audio *au, const sf_ui_layout *ui, int mx, int my, int all);
/* Sorts a grid list (0 = backpack, STORE_LIST0 + n, WH_LIST) by category, then size; 0 = it did not fit, unchanged */
int inv_sort_list(sf_inv *inv, int list);
void osf_x_set(int i, int on);

/* The window's title, the one string the engine gives it (0x402520, for every state). */
#define SF_WINDOW_TITLE "ShadowFlare for Window98/Me/2000"

/* the spell bar at its widest: two 4 px gaps, seven 16 px slots, the chosen
 * one at 26, then the attack icon 4 + 26 */
enum { MAGIC_BAR_W = 176 };

enum {
    CONFIRM_NONE = 0,
    CONFIRM_SAVING = 1,
    CONFIRM_RETURN_TITLE = 2,
    CONFIRM_SAVE_QUIT = 3,
    CONFIRM_EXIT_NOSAVE = 4,
};

typedef struct {
    int t;          /* the clock, -1 = not shown */
    int shown;      /* its value on show: the engine draws, then counts */
    int menu;       /* the MENU is open */
    char name[128]; /* what SETCOMPASSES named; "" = the map's own area name */
} compass_state;
extern compass_state g_compass;

enum {
    MIS_PER_PAGE = 24, MIS_PER_COL = 12, MIS_COL_W = 294, MIS_ROW_H = 27, MIS_X = 52, MIS_Y = 48,
    MIS_ROW_W = 294, WIN_BOTTOM = 412, HELP_PAGES = 2,
    STAFF_MAX = 40, STAFF_LEN = 64, STAFF_HOLD = 800, STAFF_FADE = 30, STAFF_END = 1400,
};

typedef struct {
    int missions, mis_page, mis_sel; /* mis_sel: the mission whose text is up, -1 = the list */
    int help, help_page, tick;
    int warp_press, warp_px, warp_py; /* a left press on the warp list, for win_draw_tick */
    int warp, warp_page, mdown; /* the warp list (0x40c950) and its page (+0xa934, kept between openings); the left button is held */
    /* The dye window (CHANGECOLOR): tab 0 weapon, 1 shield, 2 body armor,
     * -1 none; the preview's facing; the colours to put back on Cancel. */
    int dye, dye_tab, dye_dir, dye_save[3];
    int mx, my;                      /* the cursor, for the windows' highlights */
    /* The item window's own clocks (0x407170): the carry gauge's shown cell count (+0xa030, -1 =
     * snap to the target on the next draw), its settled flag (+0xa034) and the drop-zone glow
     * (+0xa03c, 0..10). They move once per tick while the window is open. */
    int wg_shown, wg_settled, hl_fade;
    int staff_t;                     /* the credits' clock, -1 = not rolling */
    int staff_new;                   /* started since the last tick: that tick draws t = 0 */
    int staff_loaded, staff_n;
    char staff[STAFF_MAX][STAFF_LEN]; /* style digit + text; "" = a gap */
} win_state;
extern win_state g_win;

/* The scenarios PageUp / PageDown step through: every Scenario/<8 hex digits>
 * folder of the game with a Scenario.Mct, in order (scenario_list_scan). */
enum { MAX_SCENARIOS = 512 }; /* 36 in chapter 1, 209 with all four */
extern const char *SCENARIO_LIST[MAX_SCENARIOS];
extern int NUM_SCENARIOS;
void scenario_list_scan(const char *gamedir);

/* ---- Shared globals ---- */
extern const sf_game * g_hud;
extern const sf_upd * g_frame_art;
extern const sf_upd *g_balloon_art; /* Hukidasi.njp, NULL = drawn without corners and tail */
extern int g_cam_x, g_cam_y;
extern int g_game_ui;

/* ---- OpenSF extra: camera zoom ("Camera Zoom" switch, Ctrl + wheel; play_ui.c) ----
 * The world is drawn into a vw x vh view and scaled (nearest) onto the screen, the HUD 1:1 over it. The
 * player's screen point is the pivot. render_frame sets g_zv for the frame; mouse picking between frames
 * uses it. Off (the switch, or level 0): vw x vh is the screen, dx = dy = 0, every helper is the identity. */
typedef struct { int sw, sh, vw, vh, dx, dy; } zoom_view; /* view camera = screen camera + (dx, dy) */
extern zoom_view g_zv;
extern int g_zoom;                       /* -3 = 0.125x, -2 = 0.25x, -1 = 0.5x, 0 none, 1 = 1.5x, 2 = 2x */
enum { ZOOM_MIN = -3 };
void zoom_step(int step);                /* +1 in, -1 out, kept in ZOOM_MIN..2 */
void zoom_size(int sw, int sh, int *vw, int *vh);
void par_rows(int h, void (*job)(void *arg, int y0, int y1), void *arg); /* play_par.c: an sf_par_fn */
void par_tiles(int n, void (*job)(void *arg, int i0, int i1), void *arg); /* the same for items that cost more than a row */
/* play_region.c: the land around `map_name` without the map's own objects, NULL if it has none. Loaded on first use. */
const sf_map *region_land(const char *dir, const char *map_name);
extern char g_game_dir[1024]; /* the game's folder, set by game_load_world */
/* (cam, mouse) in screen terms -> the view's, so cam + mouse stays the world pixel under the cursor */
void zoom_mouse(int *cam_x, int *cam_y, int *mx, int *my);
/* a pixel of the view (world pixel - view camera) -> the screen */
static inline int zoom_sx(int vx) { return g_zv.vw == g_zv.sw ? vx : vx * g_zv.sw / g_zv.vw; }
static inline int zoom_sy(int vy) { return g_zv.vh == g_zv.sh ? vy : vy * g_zv.sh / g_zv.vh; }


/* ---- Cross-module functions ---- */
void audio_load_bgm(sf_audio *au, const char *gamedir, int idx);
void audio_init(sf_audio *au, float bgm_vol, float sfx_vol);
void audio_open(sf_audio *au, const char *gamedir, int bgm_idx);
void audio_set_bgm_vol(sf_audio *au, float v);
void audio_set_sfx_vol(sf_audio *au, float v);
void audio_update_bgm(sf_audio *au);
void audio_music_start(sf_audio *au);
/* Both return the copy that plays, or -1 when the sound is dropped. */
extern long audio_log_tick;
int audio_play_sfx(sf_audio *au, int id, float gain);
/* Names the next sound for OPENSF_SFX_LOG (a string that outlives the call). */
void audio_why(sf_audio *au, const char *why);
/* A sound placed in the world at (x, y), heard by a listener (the player)
 * at (lx, ly): dropped beyond SF_SFX_RANGE units unless `global`. */
void audio_ear(int on, int32_t lx, int32_t ly, int32_t x, int32_t y);
int audio_play_sfx_at(sf_audio *au, int id, float gain, int32_t lx, int32_t ly,
                      int32_t x, int32_t y, int global);
/* F11: the next BGMnn.Voc (00..10) that exists. */
void audio_next_bgm(sf_audio *au, const char *gamedir);
/* sfplay --audio-test: scripted checks of the SFX rules on the dummy
 * audio driver only, logged to stdout. Returns 0 when all pass. */
int audio_selftest(const char *gamedir);
/* sfplay --test-script: headless checks of the script and AI rules on the shipped files; 0 when all pass. */
int script_selftest(const char *gamedir);
void audio_toggle_mute(sf_audio *au);
void audio_set_focus(sf_audio *au, int focused);
void window_close_setup(void);
void audio_free(sf_audio *au);
int load_char(const char *dir, const char *base, char_assets *out);
void free_char(char_assets *a);
int get_enemy_asset(sf_world *w, const char *gamedir, int32_t char_id);
/* The bodies that block a mover (0x4145b0's kind mask: 1 the player, 4 people, 8 enemies, 0x40 the
 * companion; scenery is in the nav's solid rectangles). `self_kind` 0 the player, 1 enemies[self],
 * 2 the companion, 4 the network player of slot `self`, is left out. Returns how many were written. */
int game_bodies(const sf_game *g, int self_kind, int self, int mask, sf_nav_rect *out, int max);
/* One step of the player's walk to (gx, gy) with the engine's walker (0x454930, mode 0, mask 0xff):
 * the box over the exact walls and the other bodies, wall-follow state in `w`. `x, y` is the
 * player's position and is moved. Returns 1 at the goal, -1 when it did not move, else 0; `dir`
 * gets the facing. */
void player_step_free(const sf_game *g, double *x, double *y, double tx, double ty, double dist, int *dir);
/* The same for the body `self_kind`, `self` of game_bodies: another player of a network game (4, its slot). */
int body_walk_step(const sf_game *g, int self_kind, int self, sf_walk *w, double *x, double *y, int32_t gx, int32_t gy,
                   double speed, int *dir);
int player_walk_step(const sf_game *g, sf_walk *w, double *x, double *y, int32_t gx, int32_t gy,
                     double speed, int *dir);
/* Places the bodiless enemy `mi` (Mct index) in enemies[slot]. */
int world_enemy_slot(const sf_world *w, int32_t id);
void world_place_hole(sf_world *w, int slot, int mi);
int get_opt_asset(sf_world *w, const char *gamedir, int32_t id);
/* Plays effect id (20000+, the engine's numbering) once at (x, y). */
void game_fx_at(sf_game *g, int32_t id, int32_t x, int32_t y);
void game_fx_dir(sf_game *g, int32_t id, int32_t x, int32_t y, int dir);
/* The miss text (effect 20012) over a body at (x, y). */
void game_miss_fx(sf_game *g, int32_t x, int32_t y, const int32_t rc[4]);
/* The blood burst (effect 20013 x5, clip 0x3d) of a blow that hit enemy `e` (0x459690). */
void game_enemy_blood(sf_game *g, enemy_t *e);
/* The absorption roll of a player's blow or bolt (0x44f990): non-zero = it bleeds. */
int32_t game_blow_absorb(sf_game *g);
/* --test-shield: the player's hurt routine against each damage kind with the shields on. */
void game_shield_test(sf_game *g);
/* --test-click: right-click spell refusals and aiming. */
void game_click_rules_test(sf_game *g);
/* Animation frames per 30 Hz tick: a swing at the attack speed step (the top
 * step in Increased-Power Mode), a cast of `spell` at the cast speed step. */
float game_swing_rate(const sf_game *g);
int game_attack_spin(const sf_game *g, const sf_caf *caf, int dir);
double game_cast_rate(const sf_game *g, int spell);
/* Transport's portal: walk-in checks and the flares, once a tick. */
void game_portal_tick(sf_game *g, sf_audio *au);
int game_transport_open(sf_game *g, int32_t tx, int32_t ty, sf_audio *au);
void item_bank_init(sf_item_bank *b, const char *gamedir);
void item_bank_free(sf_item_bank *b);
const sf_item *pick_random_loot(const sf_item_bank *b);
int step_toward(const sf_nav *nav, double *x, double *y,
                       double tx, double ty, double dist, int *out_dir);
int caf_len(const sf_caf *caf, int anim, int dir);
int caf_blow(const sf_caf *caf, int anim, int dir, float t0, float t1, float fallback);
int caf_cell_bits(const sf_caf *caf, int anim, int dir, float t0, float t1);
void spawn_random_bat(const sf_nav *nav, enemy_t *e, int32_t px, int32_t py);
void world_free(sf_world *w);
int game_load_foreign(sf_game *g, const char *gamedir, const char *target); /* host: a map only clients stand on; 0 or -1 */
void game_foreign_tick(sf_game *g);                /* and its world tick */
void game_foreign_keep(sf_game *g);                /* its last player left: kept as it is, like a map the host left */
int world_spawn_drop(sf_world *w, sf_item_bank *ib, const sf_item *it,
                            int32_t x, int32_t y);
int game_save(sf_game *g, const char *base, const char *out);
void game_map_leave(sf_game *g);
int game_autosave(sf_game *g);
void game_map_reveal(sf_game *g, int32_t px, int32_t py);
void draw_automap(sf_surface *s, sf_game *g, int32_t px, int32_t py);
void game_stash_clear(void); /* forgets the maps visited: the session ends */
int game_load_world(sf_game *g, const char *gamedir, const char *target, int32_t spawn_id,
                           int32_t *px, int32_t *py, int *pdir, int *bgm);
void item_roll(sf_item_bank *b, const sf_item *it, sf_econ_state *st);
int32_t item_buy_price(const sf_item *it, const sf_econ_state *st, const int32_t *w);
int32_t item_sell_price(const sf_item *it, const sf_econ_state *st, const int32_t *w);
int32_t item_tip_sell_price(const sf_item *it, const sf_econ_state *st, const int32_t *w);
const char *item_label(const sf_item *it, const sf_econ_state *st);
int item_w(const sf_item *it);
int item_h(const sf_item *it);
void grid_dims(int list, int *w, int *h);
void inv_occupancy(const sf_inv *inv, int list, uint8_t used[STORE_H][PACK_W]);
int grid_find(const sf_inv *inv, int list, int w, int h, int *gx, int *gy);
int pack_find(const sf_inv *inv, int w, int h, int keep, int *gx, int *gy);
int32_t inv_gold_total(const sf_inv *inv);
int inv_add_gold(sf_inv *inv, int32_t *gold, int32_t delta);
int inv_spend_gold(sf_inv *inv, int32_t *gold, int32_t cost);
int inv_put(sf_inv *inv, const sf_item *it, const sf_econ_state *st, sf_cell at);
/* play_stack.c: stacks of consumables ("stack_items") */
int inv_stack(sf_inv *inv, int list, const sf_item *it, const sf_econ_state *st); /* onto the stacks of `list`: all of it (1) or nothing (0) */
int inv_stack_pour(sf_inv *inv, int i, const sf_item *it, sf_econ_state *st); /* what fits onto entry i; st->extra < 0 when all of it did. Returns how many */
void inv_stack_list(sf_inv *inv, int list);   /* joins the list's loose ones */
int inv_load_put(sf_inv *inv, const sf_item *it, const sf_econ_state *st, sf_cell at); /* inv_put of a saved record: one on its twin's cell is a stack */
void inv_spend(sf_inv *inv, int i);           /* one of entry i is used up */
int stack_test(sf_game *g, const char *base, const char *tmp);
int inv_add(sf_inv *inv, const sf_item *it, const sf_econ_state *st);
void inv_remove(sf_inv *inv, int idx);
int equip_slot_of(const sf_inv *inv, const sf_item *it);
int slot_locked(const sf_inv *inv, int slot);
int inv_equip(sf_inv *inv, int i);
int inv_unequip(sf_inv *inv, int slot);
void state_plain(const sf_item *it, sf_econ_state *st);
void inv_init(sf_inv *inv, const sf_item_bank *b);
const sf_item *save_item(const sf_item_bank *b, const sf_ssv_item *e);
void inv_from_save(sf_inv *inv, const sf_item_bank *b, const sf_ssv *sv);
uint32_t player_layers(const sf_inv *inv, int panim, uint32_t fallback_wep,
                              int16_t layer_tint[PLAYER_NLAYERS][3]);
void trim_name(char *dst, size_t dst_sz, const char *src);
void scs_text_to_ascii(char *dst, size_t sz, const char *src);
int dlg_walk(sf_surface *s, const sf_dlg *d, const sf_ui_layout *ui, const sf_i18n *i18n,
                    int mx, int my, int hot);
void draw_dialogue_ui(sf_surface *s, const sf_dlg *d, const sf_ui_layout *ui,
                             const sf_i18n *i18n, int mx, int my);
int32_t game_query(void *user, sf_scr_query q, int32_t a, int32_t b);
void game_talk(void *user, const sf_scr_talk *t);
void npc_pose(const npc_t *n, const sf_caf *caf, int *anim, int *frame);
void game_command(void *user, int32_t opcode, const int32_t *args, int nargs);
/* GETRANDAM's draw: the engine's C runtime generator (sf_loot_rand), shared with the loot rolls. */
int game_script_rand(void *user);
void dlg_finish(sf_game *g, int32_t choice);
void dlg_back_out(sf_game *g);
void dlg_advance(sf_game *g, const sf_ui_layout *ui, int item);
int game_pickup(sf_game *g, drop_t *d, sf_audio *au);
int game_auto_gold(sf_game *g, int32_t px, int32_t py, sf_audio *au); /* OSF_X(auto_gold) */
int game_check_npc(sf_game *g, int npc_idx);
/* [ONJUDGE] (0x4305d0, 0x414350): the 160 x 160 box of the player at (x, y) overlaps the object's rect (closed intervals). */
int zone_contains(const sf_mct_obj *o, int32_t x, int32_t y);
int game_check_obj(sf_game *g, int obj_idx);
void game_sync_objects(sf_game *g);
double obj_rect_dist2(double px, double py, const sobj_t *so);
/* The click's reach test (0x441580 against +0x3f4 = 159): the gap between the player's box and the object's box. */
static const int32_t DROP_RECT[4] = { -20, -20, 19, 19 }; /* the ground item's judgement box */
static inline int click_in_reach(double px, double py, int32_t x, int32_t y, const int32_t r[4]) {
    return sf_ai_gap(x, y, r, (int32_t)px, (int32_t)py, PLAYER_RECT) <= PLAYER_REACH;
}
void game_player_stats(sf_game *g, int32_t out[4]);
int game_elem_vs(const sf_game *g, const enemy_t *e, int resist);
int game_hit_enemy(sf_game *g, enemy_t *e);
int enemy_flag(const sf_game *g, const enemy_t *e, int index);
int game_enemy_hits(sf_game *g, enemy_t *e, int slot);
int game_player_damage(sf_game *g, int *php, int pmax_hp, int hurt, sf_audio *au);
void game_death_begin(sf_game *g, sf_audio *au);
int world_spawn_drop_st(sf_world *w, sf_item_bank *ib, const sf_item *it, int32_t x, int32_t y, const sf_econ_state *st);
int enemy_tick(sf_game *g, enemy_t *e, const sf_caf *caf, int32_t px, int32_t py,
                      sf_audio *au);
/* 0x459500: the nearest living player in the gap window [lo, hi] (-1 = open), else the companion
 * that can be targeted; 0 nobody, 1 player, 2 companion, spot in *tx, *ty. */
extern void (*g_partner_sfx_trace)(int id, int32_t x, int32_t y); /* test hook: each companion clip asked for */
int enemy_pick(const sf_game *g, const enemy_t *e, int32_t px, int32_t py, int32_t lo, int32_t hi,
               int32_t *tx, int32_t *ty);
/* --test-foes: the enemy missile kinds, the target search ...; returns the number of wrong results. */
int game_foes_test(sf_game *g, enemy_t *e, int32_t px, int32_t py);
int game_foes_chase_test(sf_game *g, int32_t px, int32_t py);
void game_enemy_killed(sf_game *g, const enemy_t *e);
void game_enemy_spoils(sf_game *g, const enemy_t *e);
int game_exp_pm(const sf_game *g);
/* Test hook for the bottom bar's animation: runs `ticks` ticks towards the given HP (the bars start
 * full), then, if pop_at >= 0, puts the level digits at tick pop_at of their 8-tick pop. */
void hud_bar_advance(const sf_inv *inv, int php, int pmax_hp);
void game_rain_after(sf_game *g, int ticks);
void hud_bar_simulate(const sf_inv *inv, int php, int pmax_hp, int ticks, int pop_at);
void game_enemy_state(sf_game *g, const enemy_t *e, int dead);
/* A kill: state, spoils, and the corpse's clock (or the scenario told at once). */
void game_enemy_dies(sf_game *g, enemy_t *e);
/* The enemy the companion's melee blow reaches now (0x453fa0 kind 2), -1 = none. */
int partner_blow_target(const sf_game *g);
int game_blow_targets(const sf_game *g, int32_t px, int32_t py, int facing, int locked, int mode,
                      int *out, int max);
/* The extra spark of a blow (attack word 0x48): 20 % of the time (0x459690). */
void game_extra_spark(sf_game *g, enemy_t *e);
/* 1 player, 2 companion, 0 nobody: who an enemy's melee blow reaches now (0x45a2f0). */
int sf_enemy_blow_target(const sf_game *g, const enemy_t *e, int32_t range, int32_t px, int32_t py);
/* One engine tick of a corpse (state 11). Returns 1 once the scenario has been told. */
int game_corpse_tick(sf_game *g, enemy_t *e, const sf_caf *caf);
int game_strike(sf_game *g, enemy_t *e, double dx, double dy, double d);
int game_has_bowgun(const sf_game *g);
int game_wield_bowgun(const sf_game *g);
int game_attack_chart(const sf_game *g, int step);
int game_attack_lunges(const sf_game *g);
int game_volley_roll(sf_game *g);
int game_volley_collect(const sf_game *g, int *ids);
/* every enemy slot in the engine's object order (Scenario.Mct file order, then the enemies from no file by slot) */
void world_enemy_order(const sf_world *w, int ord[MAX_ENEMIES]);
int game_fire_volley(sf_game *g, int dir, const int *ids, int n);
int is_attack_chart(int chart);
int missile_live(const missile_t *b);
void game_fire_bow(sf_game *g);
void game_bow_roll(sf_game *g);
void game_fire_bolt(sf_game *g, int aim, int dir);
int game_missiles_tick(sf_game *g, int32_t px, int32_t py, int *kills, sf_audio *au);
/* The same tick in the engine's three parts (0x4274f0): the player's own upkeep, then the objects
 * (options, missiles; the enemies and the companion are ticked by the caller before them), then
 * the effects, newest first. game_missiles_tick is the three at once. */
void game_tick_begin(sf_game *g);
int game_tick_objects(sf_game *g, int32_t px, int32_t py, int *kills, sf_audio *au);
void game_tick_effects(sf_game *g);
extern void (*g_effect_trace)(uint32_t serial);
void game_order_test(sf_game *g); /* --test-order */
int game_nav_diff_test(const char *gamedir); /* --test-nav-diff: wall index vs plain scan; returns the differences */
int game_reach_test(sf_game *g, int32_t sx, int32_t sy); /* --test-reach: places reached the old way and with the walker */
int game_nav_test(void);          /* --test-nav: 0x4145b0 / 0x414990 on a made-up grid, returns the wrong answers */
int game_lay_mine(sf_game *g);
sf_game *game_turn(sf_game *g, int owner);
void game_actor_mine(sf_game *a, int serial, int32_t x, int32_t y, int age);
void game_actor_mine_blast(sf_game *a, int serial);
void partner_net_order(sf_game *g, int code, int target, int32_t x, int32_t y);
void partner_knock_out(sf_game *g);
void partner_setup(sf_game *g);
void partner_sync_fields(partner_t *pt);
void load_state(sf_econ_state *st, const sf_item *it, const sf_econ_kind *k, const sf_ssv_item *e);
/* The companion's bag (play_pet.c). */
enum { PET_WINDOW = 2, PET_TRIP_TICKS = 60 * 30 /* a minute */ };
enum { PET_READY, PET_AWAY, PET_NONE, PET_DOWN, PET_NO_GOODS, PET_BUSY }; /* pet_state: whether it can go, or why not */
sf_econ_kind item_kind(const sf_item *it);
int pet_takes(const sf_item *it);
int32_t pet_sale(const sf_inv *inv, int *count);
int pet_state(const sf_game *g);
int pet_send(sf_game *g, sf_audio *au);
void pet_recall(sf_game *g);
int pet_tick(sf_game *g, sf_audio *au);
int pet_fetch(sf_game *g, drop_t *d, sf_audio *au);
void pet_window(sf_game *g);
int pet_store(sf_game *g);
void pet_load(sf_game *g);
void pet_fill(sf_game *g);                         /* tests: what fits of the backpack, the first saleable thing kept */
int pet_test(sf_game *g, const char *base, const char *tmp); /* --test-pet: 0 = passed */
void partner_place(sf_game *g, int32_t px, int32_t py);
void partner_place_facing(sf_game *g, int32_t px, int32_t py, int dir);
void partner_place_on_player(sf_game *g, int32_t px, int32_t py, int dir);
void partner_tick(sf_game *g, int32_t px, int32_t py, int *kills, sf_audio *au);
void partner_toggle_passive(sf_game *g);
void partner_order_attack(sf_game *g, int enemy_idx);
int partner_free(const sf_game *g);
int partner_show_status(sf_game *g);
int partner_under(const sf_game *g, int cam_x, int cam_y, int mx, int my);
void partner_order_move(sf_game *g, int32_t gx, int32_t gy);
void partner_order_fetch(sf_game *g, int drop_idx);
void partner_order_dash(sf_game *g, int32_t gx, int32_t gy);
int game_spell_ok(const sf_game *g, int spell);
int game_first_spell(const sf_game *g);
int game_spell_cost(const sf_game *g, int spell, int *level);
int game_mp_adjust(const sf_game *g, int raw); /* 0x44f610: a cost less the worn items' MP reduction, at least 1 */
/* Test hook: enemies[k] casts `spell` at `level` from its slot 0 at the player. */
void game_enemy_cast_test(sf_game *g, int k, int spell, int level);
/* Test hook: melee, bolt, spell:N or trap hits on the companion, `trials` times. */
void game_levelup_msg(sf_game *g, const sf_pstat *old); /* 0x450fb0: after a level-up; old = the base block before */
void game_lvmsg_tick(sf_game *g);                      /* 0x451a40, once a 33 ms tick */
int game_lvmsg_click(sf_game *g, int mx, int my);      /* 0x451cb0: 1 if the click closed it */
void draw_levelup_msg(sf_surface *s, const sf_game *g);
void game_partner_hit_test(sf_game *g, const char *what, int trials, sf_audio *au);
void game_partner_ability_test(sf_game *g, const char *what); /* --test-partner explosion|dash */
/* Cast preconditions, click-time MP deduction, blow-frame execution, and combined helper. */
int game_spell_aims_at_enemy(int spell);
int game_can_cast_ex(const sf_game *g, int spell, int hp, int max_hp, int shift);
int game_can_cast(const sf_game *g, int spell, int hp, int max_hp);
/* Identify (spell 17): the blow frame opens the item window and waits for a click on an unidentified
 * backpack item (`+0x1624`); a right click, closing the window or leaving the map cancels. */
void game_identify_begin(sf_game *g);
int game_identify_click(sf_game *g, sf_inv *inv, int gx, int gy);
int game_cast_spend_mp(sf_game *g, int spell);
int game_player_cast_blow(sf_game *g, int spell, int32_t tx, int32_t ty, int dir, int wait,
                          int *hp, int max_hp);
/* Combined check + blow + MP spend for headless / immediate casts. Returns 1 if cast. */
int game_player_cast(sf_game *g, int spell, int32_t tx, int32_t ty, int dir, int wait,
                     int *hp, int max_hp);
/* The player's cast of `spell` facing `dir`: the chart it plays (11 or 13,
 * then 12 or 14 held), the frame its blow marks, and the ticks the spell
 * object waits for it (frame / pace, as 0x43c490 counts them). */
int game_cast_chart(const sf_caf *caf, int spell, int dir);
int game_cast_wait(const sf_game *g, const sf_caf *caf, int spell, int dir);
/* Frames chart 14 (or 12) is held after the cast chart: 10 / pace. */
int game_cast_hold(const sf_game *g, int spell);
void draw_rain(sf_surface *s, const sf_game *g);
void game_visual_tick(sf_game *g);
void draw_visual(sf_surface *s, const sf_game *g);
void game_trigger_endgame(sf_game *g, int vis_id);
void game_card_tick(sf_game *g);
void win_draw_tick(sf_game *g);
void draw_card_game(sf_surface *s, sf_game *g, const char_assets *pl, uint32_t weapon_layer);
void draw_card_figures(sf_surface *s, const sf_game *g, const char_assets *pl, uint32_t weapon_layer, int ox, int oy);
void game_script_tick(sf_game *g);
/* The people's tick (0x45d150) in the engine's object order, before the companion's: their walker draws come first in a tick. */
void game_npcs_early(sf_game *g);
int game_npc_selftest(sf_game *g);
void game_update_scripts(sf_game *g, int ticks);
void game_script_stop(sf_game *g);
unsigned char next_latin1(const char **p);
int sjis_lead(unsigned char c); /* RK_CheckSJIS */
void draw_glyph(sf_surface *s, int x, int y, unsigned char code, uint32_t col);
/* The engine's font (Font01.njp pattern 0), once loaded; NULL = OpenSF's own. */
extern const sf_upd *g_font;
/* Font00.njp (MS Mincho), NULL until loaded; text_face(0) draws with it, text_face(1) with Font01
 * (the default). Returns the previous face. The engine uses Font00 for the character name box and
 * the save cards of the title, the mission list and one top line. */
extern const sf_upd *g_font0;
int text_face(int face);
int text_px_width(const char *txt);
/* Writes a PNG of text and frame samples (a test hook of sfplay). */
int play_text_demo(const char *out_png);
void draw_text(sf_surface *s, int x, int y, const char *txt, uint32_t col);
/* The same drawn at `alpha` per mille over what is there. */
void draw_text_alpha(sf_surface *s, int x, int y, const char *txt, uint32_t col, int alpha);
int ci_eq(const char *a, const char *b);
int ci_starts_with(const char *s, const char *prefix);
void fill_rect(sf_surface *s, int x, int y, int w, int h, uint32_t col);
void stroke_rect(sf_surface *s, int x, int y, int w, int h, uint32_t col);
int pt_in(int x, int y, int rx, int ry, int rw, int rh);
void vol_panel_geom(const sf_ui_rect *pan, int *sld_x, int *sld_w,
                           int *bgm_y, int *sfx_y, int *mute_y);
int handle_volume_click(sf_audio *au, const sf_ui_layout *ui, const sf_i18n *i18n,
                               int mx, int my);
const char *localized_area(const sf_world *w, const sf_i18n *i18n);
void shop_scroll_by(sf_inv *inv, const sf_ui_layout *ui, int delta);
int shop_buy(sf_inv *inv, const sf_ui_layout *ui, int32_t *gold, int row);
void inv_scroll_by(sf_inv *inv, const sf_ui_layout *ui, int delta);
void hud_pattern(sf_surface *s, const sf_upd *u, int index, int x, int y);
/* The same with the engine's "no colour key" flag: palette index 0 is painted. */
void hud_pattern_nokey(sf_surface *s, const sf_upd *u, int index, int x, int y);
int item_move_sfx(const sf_item *it, int mode);
void shop_return_held(sf_inv *inv);
int inv_use(sf_inv *inv, sf_audio *au, int *php, int pmax_hp, int i);
/* The gold amount box: open it on bag entry i, feed it text and keys, draw it. */
int gold_prompt_open(sf_inv *inv, int i, int mx, int my);
void gold_prompt_text(sf_inv *inv, const char *txt);
void gold_prompt_key(sf_inv *inv, sf_audio *au, SDL_Keycode key);
int inv_swap_weapon_set(sf_inv *inv, sf_audio *au, int target_set);
int opt_prio_ok(const int *p);
void opt_prio_click(play_opt *o, int pos);
/* A function render_frame runs just before the bar is drawn (the original draws the bar over the map and the
 * full-screen windows as well); NULL for none. */
void render_set_prehud(void (*fn)(sf_surface *, void *), void *arg);
extern int g_tip_defer;            /* set: render_frame leaves the item / STATUS tooltip to ui_draw_tooltip */
void ui_draw_tooltip(sf_surface *s); /* the tooltip render_frame last asked for (over the game's arrow) */
extern int g_shake_x, g_shake_y;
void draw_target_box(sf_surface *s, int mx, int my, int hover_kind);

/* Screen shots (0x423xxx in the frame routine). PrintScreen: the whole
 * picture to ScreenShot/%08d.Bmp in the game's folder. Pause: the world
 * alone (the layers under the HUD, darkness included), 391x114 around the
 * player, as the save's picture beside it (NNNN.Bmp). */
enum { SAVE_SHOT_W = 391, SAVE_SHOT_H = 114 };
extern int g_world_shot_want, g_world_shot_ok;
extern uint32_t g_world_shot[SAVE_SHOT_W * SAVE_SHOT_H];
int write_bmp24(const char *path, const uint32_t *px, int w, int h, int pitch);
int screenshot_write(const char *dir, const sf_surface *s, char *out, size_t outsz);
int save_shot_write(const char *save_name);
void find_hover(const sf_world *w, const sf_item_bank *ib, int cam_x, int cam_y, int mx, int my,
                int *out_kind, int *out_idx);
void hover_tick(const sf_world *w, const sf_item_bank *ib, int cam_x, int cam_y, int mx, int my);
void hover_tick_clear(void);
extern int g_box_any, g_box_now; /* play_ui.c: is anything in the pick box (the tick's, the frame's) */
void hover_tick_top(const sf_world *w, int *out_kind, int *out_idx);
/* The whole hover list (the engine's RKC_RPGSCRN_OBJECTDISP of 0x4165d0): everything the pick box
 * touches, the one find_hover returns LAST. Returns the count (at most `max`). */
int find_hover_list(const sf_world *w, const sf_item_bank *ib, int cam_x, int cam_y, int mx, int my,
                    in_hover *out, int max);
int pick_half(void); /* the Click Range's half-size: the pick box is (2h+1)^2 around the cursor */
/* The sprites a pick tests (the same as drawn); 0 = nothing to draw */
int pick_actor_npc(const sf_world *w, const npc_t *n, sf_actor *out);
int pick_actor_enemy(const sf_world *w, const enemy_t *e, sf_actor *out);
int pick_actor_partner(const partner_t *pt, sf_actor *out);
int pick_actor_sobj(const sf_world *w, const sobj_t *so, sf_actor *out);
int pick_actor_drop(const sf_item_bank *ib, const drop_t *d, sf_actor *out);
int belt_item(const sf_inv *inv, int slot);
void magic_icon(sf_surface *s, const sf_item_bank *b, int pat, int x, int y, int alpha);
void magic_assign(sf_pstat *ps, int q, int sp);
void magic_drop(sf_inv *inv, sf_pstat *ps, sf_audio *au, int mx, int my);
int game_use_drug(sf_game *g, int i);
int magic_bar_walk(sf_surface *s, const sf_inv *inv, int mx, int my);
int game_power_ready(const sf_game *g);
int game_power_on(sf_game *g);
void game_power_tick(sf_game *g, sf_audio *au);
void game_show(sf_game *g, int sel_spell, int idle);
int belt_use(sf_inv *inv, sf_audio *au, int *php, int pmax_hp, int slot);
void belt_press_tick(sf_inv *inv); /* once per 33 ms tick */
void compass_show(const char *name);
void compass_tick(const sf_item_bank *ib);
void draw_compass(sf_surface *s, const sf_item_bank *ib, const char *area);
void draw_map_title(sf_surface *s, const char *area);
void inv_window_tick(const sf_inv *inv);
const sf_item *ui_hovered_item(int sw, int sh, const sf_inv *inv, const sf_ui_layout *ui,
                                      int mx, int my, const sf_econ_state **out_st, int *out_shop);
void render_frame(sf_surface *s, const sf_world *w, const sf_item_bank *ib,
                         const char_assets *pl, const sf_inv *inv,
                         int32_t px, int32_t py, int pdir, int panim, int pframe,
                         uint32_t weapon_layer, int php, int pmax_hp,
                         const sf_wp *path, int path_n, int path_i,
                         int cam_x, int cam_y, int show_objs, int show_judge,
                         float pulse, const sf_audio *au, const sf_ui_layout *ui,
                         const sf_i18n *i18n, const sf_dlg *dlg,
                         int hover_kind, int hover_idx, int mx, int my, const partner_t *pt);
void win_text(sf_surface *s, int x, int y, const char *txt, uint32_t col);
/* OpenSF's own pages wear the game's full window (Status.njp 10, the Mission List's, 640 x 412 above the bar): draws
 * it with `title` as a heading when `s` is given; returns its left edge. Text goes from x + PAGE_L to x + PAGE_R. */
enum { PAGE_L = 48, PAGE_R = 592, PAGE_TITLE_Y = 42, PAGE_TOP = 64, PAGE_FOOT = 350 };
#define UI_WHITE 0xFFFFFFFFu  /* the ESC window's colours */
#define UI_LABEL 0xFFE0E0E0u
#define UI_GREY  0xFF808080u
#define UI_HOVER 0xFF4040E0u
#define UI_HEAD  0xFFE0C000u  /* the Mission List's heading */
int ui_page(sf_surface *s, const char *title);
enum { BAR_BTN_MENU, BAR_BTN_STATUS, BAR_BTN_ITEM, BAR_FLASH_TICKS = 8 };
extern int g_bar_flash[3]; /* ticks left of a pressed plate's light (bar_flash) */
void ui_plate(sf_surface *s, int x, int y, int w, int h); /* a small plate in the ESC window's look */
void missions_open(sf_game *g);
void help_open(sf_game *g);
void win_yield(sf_game *g, int dead);
void ui_close_all(sf_game *g);
int mission_state(const sf_game *g, int n);
void dye_open(sf_game *g);
void dye_cancel(sf_game *g);
const int16_t *equip_dye(int i);
void draw_windows(sf_surface *s, const sf_game *g, const char_assets *pl, uint32_t weapon_layer);
int win_click(sf_game *g, int mx, int my, int left);
void win_key(sf_game *g, SDL_Keycode key, int help, int missions);
void warp_open(sf_game *g);
void staff_start(const char *gamedir);
void win_tick(void);
void bar_tab_tick(sf_game *g, int esc_open); /* esc_open: the ESC window counts as a window */
int ui_tab_click(sf_audio *au, int bx, int by); /* 0x445b50: the CLOSE tab above the bar */
void draw_staff(sf_surface *s, int bar_h);
void video_load(video_cfg *v, float *sfx, float *bgm);
void video_store(const video_cfg *v, float sfx, float bgm);
/* SFlare.Cfg, as the engine keeps it: the file read at start is remembered, the ESC window's choices are
 * written back on exit (0x401d10); the first time the old file is copied to SFlare.Cfg.opensf-bak.
 * Returns 0 when written, 1 when the old file was copied too, -1 on failure. */
void sfcfg_loaded(const sf_sfcfg *c);
int sfcfg_save(const char *dir, const video_cfg *v, float sfx, float bgm);
/* Set by an exit the player chose from a menu ("Save and Exit", "Exit without Saving", the Title Screen's Exit);
 * never by the window's close button or a signal (SDL_EVENT_QUIT, which the original ignores), nor by a test run:
 * only these exits write SFlare.Cfg. */
extern int g_exit_cfg;
extern int g_quit_event;
int menu_walk(sf_surface *s, const sf_i18n *i18n, const video_cfg *v,
                     float sfx, float bgm, int mx, int my, int *value);
int confirm_walk(sf_surface *s, const sf_i18n *i18n, int mode, int mx, int my);
int osf_walk(sf_surface *s, const sf_i18n *i18n, const video_cfg *v, int mx, int my, int *value);
/* The ESC window keeps its toggles in local copies and commits them when it closes (0x4103c0). */
void esc_toggle(const video_cfg *v, int row, int val);       /* row MR_SCREEN..MR_RANGE_BOX, val 0 = first cell */
int esc_commit(video_cfg *v);                                  /* applies and forgets them; 1 = the screen mode changed */
void esc_set_full(int full);                                   /* the OpenSF page changed the screen mode at once */
/* The volume sliders: 0..200 px, -3000..0 hundredths of a dB (0 px = silence) as the original maps them. */
float esc_pos_gain(int pos);
int esc_gain_pos(float gain);
int ui_esc_tab_click(sf_game *g, sf_audio *au, int bx, int by, int *menu); /* 0x445bd0's ESC tab */
int ui_bar_click(sf_game *g, sf_audio *au, int bx, int by, int menu_open, int *run); /* 0x445bd0's bar buttons */
int ui_mouse_click(sf_game *g, sf_inv *inv, sf_audio *au, const sf_ui_layout *ui,
                          const sf_i18n *i18n, const sf_surface *screen, int has_hud,
                          int *php, int pmax_hp, int mx, int my, int button, uint64_t now_ms);

void pstat_item(sf_pstat_item *e, const sf_item *it, const sf_econ_state *st);
#endif
