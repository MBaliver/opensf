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
    SF_AI_TICK_MS = 33,
};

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
} sf_aid;

/* 0 on success; the whole buffer has to be consumed. */
int sf_aid_parse(sf_aid *a, const uint8_t *data, long len);
int sf_aid_load(sf_aid *a, const char *path);
void sf_aid_free(sf_aid *a);
const sf_aid_list *sf_aid_find(const sf_aid *a, const char *name);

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
 *   moving      its retreat or approach walk has not stopped yet
 *   allowed     bit n set = action n can be carried out
 * Returns what it is doing now (NULL = nothing); *fresh = it just started. */
const sf_aid_entry *sf_ai_think(sf_ai *ai, const sf_aid_list *l, int hp_percent,
                                int32_t gap, int moving, unsigned allowed,
                                sf_rng *rng, int *fresh);

void sf_ai_attack_landed(sf_ai *ai);          /* the blow reached its target */
void sf_ai_attack_end(sf_ai *ai);             /* the attack animation finished */
void sf_ai_stagger_begin(sf_ai *ai);
void sf_ai_stagger_end(sf_ai *ai);

#endif
