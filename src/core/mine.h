/* The landmine's own clock (ShadowFlare.exe 0x42bd40, object kind 1000).
 *
 * The planted mine is a pair of objects: the mine itself, which only keeps a
 * clock, and a child (an option object, OPTION 00001000) that stands on the
 * ground as a static pattern of its Pattern.Njp, holds the trigger box and
 * waits for a body to touch it. This module holds the rules of both clocks.
 * What a blast hurts and how effects are drawn stay with the caller.
 *
 * Pure C11. Ages count the mine's own ticks (33 ms), 0 on the tick it is
 * laid. */
#ifndef SF_MINE_H
#define SF_MINE_H

#include <stdint.h>

enum {
    SF_MINE_LIFE = 300,         /* the child's life; the mine blows when it ends */
    SF_MINE_ARM_AGE = 40,       /* second pattern (the legs out) and first beep */
    SF_MINE_BEEP_EVERY = 20,    /* clip 0x36 again every 20 ticks after that */
    SF_MINE_STRIKE_AGE = 45,    /* the trigger box starts working: the child's +0x8c */
    SF_MINE_TRIGGER = 150,      /* trigger box -150..150 around the mine */
    SF_MINE_BLAST = 600,        /* blast box -600..600 (OPTION 00001001) */
    SF_MINE_TAIL_END = 80,      /* after the blast the object lives to its tick 80 */
    SF_MINE_CHUNKS = 4,
    SF_MINE_MAX_SPAWN = 16,
};

/* Pattern of Pattern.Njp the child shows: 0 until it arms, then 1. */
int sf_mine_pattern(int age);
/* 1 on the ticks the armed mine beeps (clip 0x36): ages 40, 60, 80... */
int sf_mine_beeps(int age);
/* The option tick tests touches only while the object's age is in [start, end] (0x45e1e0,
 * fields +0x15c, +0x160): start -1 = never, end -1 = open. The mine's creator (0x42bd40) gives
 * the local player's mine [45, open) and a mine laid by another player [-1, -1]. */
int sf_mine_window(int age, int start, int end);
/* 1 once a body in the trigger box sets it off (the local player's mine). */
int sf_mine_can_strike(int age);

/* What the mine does after its blast: it keeps counting and throws debris.
 *
 * Every 2 ticks from tick 12 to 40 an effect 1002 and an effect 1003 land at
 * a random angle, 50 further out each time (50, 100 ... 750). On tick 12 four
 * chunks (effects 1005..1008, each with a companion 1004) are also thrown at
 * random angles, 20 units a tick for 60 ticks; their heights rise and fall
 * with one shared velocity (starts at 1500, loses 100 a tick, a tenth of it
 * added to each height; when a chunk dips under 0 the velocity goes back to
 * 400, so they keep hopping), the companion copying the chunk's height of the
 * tick before. */
typedef struct {
    int32_t x, y;           /* where the mine lay */
    int s;                  /* the tick counter, 1 right after the blast */
    int32_t dist;           /* debris distance, +50 a throw */
    int32_t vel;            /* shared height velocity (a tenth of it is added each tick) */
    int32_t height[SF_MINE_CHUNKS];  /* chunk heights */
    int32_t trail[SF_MINE_CHUNKS];   /* companion heights (the chunk's, a tick late) */
} sf_mine_tail;

typedef struct {
    int32_t effect;         /* OPTION folder number, 1002..1008 */
    int32_t x, y;           /* where it starts */
    int32_t speed;          /* units a tick along `heading`, 0 = stands */
    double heading;         /* radians, (cos, -sin) */
    int32_t life;           /* ticks, 0 = the length of its chart */
    int chunk;              /* 0..3 chunk, 4..7 its companion, -1 = not a chunk */
} sf_mine_spawn;

void sf_mine_tail_init(sf_mine_tail *t, int32_t x, int32_t y);
/* One tick of the tail. `rnd` gives a non-negative random number. Fills
 * out[0..*n) with what to throw. Returns 0 when the object ends. */
int sf_mine_tail_tick(sf_mine_tail *t, int (*rnd)(void *), void *ctx, sf_mine_spawn out[SF_MINE_MAX_SPAWN],
                      int *n);

#endif
