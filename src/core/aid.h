/* Enemy behaviour: System/Game/Parameter/Control.aid and the rules that
 * pick from it.
 *
 * The file holds named behaviour lists; every enemy of a scenario names one
 * (sf_enemy_stats.ai_name). A list has 18 events, and each event offers
 * actions with a priority, a weight and optional hit-point and distance
 * conditions. See "Enemy behaviour" in docs/formats.md. */
#ifndef SF_AID_H
#define SF_AID_H

#include <stdint.h>

#include "combat.h"

enum {
    SF_AID_NEVENTS = 18,
    SF_AID_NPARAMS = 9,
    SF_AID_NCONDS = 6,
    SF_AID_NAME_LEN = 63,
    SF_TICK_MS = 33, /* the logic clock: every tick of the game (RKC_DBFCONTROL's frame tick) */
};

#define SF_TICK_S 0.033f

/* Actions. Finishing action n raises event n (n <= 10). */
enum {
    SF_AI_WAIT = 0,
    SF_AI_WANDER = 1,
    SF_AI_MELEE0 = 2, /* 2..4: melee slots 0..2 */
    SF_AI_SPELL0 = 5, /* 5..7: spell slots 0..2 */
    SF_AI_RETREAT = 9,
    SF_AI_APPROACH = 10,
};

/* Events that are not "action n finished". */
enum {
    SF_AI_EV_WHILE_WAITING = 11,
    SF_AI_EV_WHILE_WANDERING = 12,
    SF_AI_EV_WHILE_RETREATING = 14,
    SF_AI_EV_WHILE_APPROACHING = 15,
    SF_AI_EV_STAGGER_END = 16,
    SF_AI_EV_ATTACK_LANDED = 17,
    SF_AI_EV_NONE = -1, /* busy: an attack or a flinch is playing */
};

/* param[] */
enum {
    SF_AIP_PRIORITY = 0, /* only the highest priority that applies competes */
    SF_AIP_TICKS = 1,    /* how long a wait, wander, retreat or approach lasts */
    SF_AIP_WEIGHT = 2,
    SF_AIP_SPEED = 3,    /* world units per tick */
    SF_AIP_WALK = 4,     /* wander: ticks walking... */
    SF_AIP_PAUSE = 5,    /* ...then ticks standing */
    SF_AIP_RUN = 6,      /* non-zero: the walk state draws the run animation (9) (0x45b7c0) */
    SF_AIP_JITTER_EVERY = 7,  /* approach/retreat: every this many ticks (0 = 1)... */
    SF_AIP_JITTER_CHANCE = 8, /* ...with this chance in percent, aim a random +-60 degrees off */
};

typedef struct {
    int32_t action;
    int32_t param[SF_AID_NPARAMS];
    int32_t cond[SF_AID_NCONDS]; /* hp flag, min%, max%; distance flag, min, max (-1 = open) */
} sf_aid_entry;

typedef struct {
    char name[SF_AID_NAME_LEN + 1]; /* Shift-JIS, as stored */
    int32_t walk_speed;             /* units per tick on the way back home */
    int count[SF_AID_NEVENTS];
    sf_aid_entry *entries[SF_AID_NEVENTS];
} sf_aid_list;

typedef struct {
    int version;
    int nlists;
    sf_aid_list *lists;
    int truncated; /* the file ended or went wrong inside a record: the lists read before it were kept */
} sf_aid;

/* Parses a Control.aid buffer as the original's reader does: lax about counts, versions and
 * trailing bytes, keeping what a short file held (`truncated`). 0 unless there is no usable
 * header (-1). */
int sf_aid_parse(sf_aid *a, const uint8_t *data, long len);
int sf_aid_load(sf_aid *a, const char *path);
void sf_aid_free(sf_aid *a);
const sf_aid_list *sf_aid_find(const sf_aid *a, const char *name);

/* The walker's goal step for approach and retreat (modes 4 and 5 of 0x454310). `tick` is its
 * counter since the walk began (0x454210), `gx, gy` the goal it walks to now. */
typedef struct {
    int tick;
    int32_t gx, gy;
} sf_walker;

void sf_walker_start(sf_walker *w, int32_t x, int32_t y);
/* One step from (x, y) towards the target point (tx, ty): every `every` ticks (0 = 1), or once the
 * last goal is reached, it rolls rand % 100 < chance_percent and on success aims at the target
 * turned by (rand % 2001 - 1000) * 0.0010472 rad (-60..+60 degrees) about (x, y), keeping the
 * distance; between rolls it keeps its last goal. Two random numbers on a success, one on a miss. */
void sf_walker_goal(sf_walker *w, sf_rng *rng, int every, int chance_percent, int32_t x,
                    int32_t y, double tx, double ty);

/* The state of one thinking enemy. Zeroed = just spawned. */
typedef struct {
    int event;               /* what to choose from on the next tick */
    const sf_aid_entry *act; /* what it is doing, NULL = nothing yet */
    int ticks;               /* since act started */
} sf_ai;

/* Distance between two bodies, edge to edge (0 = touching). rect is
 * left, top, right, bottom around the position. */
int32_t sf_ai_gap(int32_t ax, int32_t ay, const int32_t ar[4],
                  int32_t bx, int32_t by, const int32_t br[4]);

/* One tick of an enemy that is not mid-attack or flinching.
 *   hp_percent  0..100
 *   gap         sf_ai_gap to the nearest living player, -1 = none
 *   cgap        sf_ai_gap to the companion that can be targeted, -1 = none; a "use distance"
 *               condition also passes when only the companion is inside the range (0x459500)
 *   moving      its retreat or approach walk has not stopped yet
 * Returns what it is doing now (NULL = nothing); *fresh = it just started. */
const sf_aid_entry *sf_ai_think(sf_ai *ai, const sf_aid_list *l, int hp_percent,
                                int32_t gap, int32_t cgap, int moving,
                                sf_rng *rng, int *fresh);
/* The same with every living player and every companion on the map (a network game holds up to four of each): a "use
 * distance" condition looks for any player inside its range, then for any companion. */
typedef struct {
    int n, cn;
    int32_t gap[4], cgap[4];
} sf_ai_sight;
const sf_aid_entry *sf_ai_think_sight(sf_ai *ai, const sf_aid_list *l, int hp_percent, const sf_ai_sight *s, int moving,
                                      sf_rng *rng, int *fresh);

void sf_ai_attack_landed(sf_ai *ai);          /* the blow reached its target */
void sf_ai_attack_end(sf_ai *ai);             /* the attack animation finished */
void sf_ai_stagger_begin(sf_ai *ai);
void sf_ai_stagger_end(sf_ai *ai);

#endif
