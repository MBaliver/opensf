/* The engine's walker (0x454930): one step of a body towards a goal, as a box over the exact
 * wall rectangles, with the wall-follow that carries it round an obstacle. The goal controller
 * (0x454310: which point to head for, jitter, range) is the caller's; see aid.h's sf_walker. */
#ifndef SF_WALK_H
#define SF_WALK_H

#include <stdint.h>

#include "nav.h"

typedef struct {
    int slide;        /* +0x48: 0 straight, else the wall-follow's direction (1 up, 2 down, 3 left, 4 right) */
    int back;         /* +0x4c: the side the wall is on (the hint of the swept move) */
    int32_t start[2]; /* +8, +0xc: where the walk began */
    /* OpenSF's own, for a mover whose speed is not a whole number a tick (the player's, which
     * steps with the frame): the part of a step the engine's truncation (ftol) would drop is
     * carried to the next call. Off (0) the step is the engine's, truncated every call. */
    int smooth;
    double carry[2];
    int ended;        /* the last sf_walk_move returned 0: the engine's player then drops the walk and does not take the step */
} sf_walk;

/* 0x454210: a new walk from (x, y). */
void sf_walk_start(sf_walk *w, int32_t x, int32_t y);

/* What a mover is blocked by: the wall rectangles are the map's (in `nav`); `first` are the
 * bodies the caller's kind mask lets block the first, straight try and the probes (the companion's
 * mask 2 leaves them out), `all` the bodies of mask 0xff, which block while following a wall. */
typedef struct {
    const sf_nav *nav;
    const sf_nav_rect *first;
    int nfirst;
    const sf_nav_rect *all;
    int nall;
    int walls_only;   /* 0x454930's param_2 */
    int mode;         /* its param_4 */
} sf_walk_env;

/* 0x454930 after the goal step said "go on": `cur` is the body's position, `goal` (+0x10) the
 * point it is walking to, `aim` (+0x18) the point it heads for now (the jittered one), `box` its
 * box, `speed` the units per tick, `stop_at_pass` is the walker's flag +0x6c itself (0x455579: the pass test runs only when it is 0). Writes the new
 * position to `out` (== cur when it does not move) and returns 1 while it can go on, 0 when it
 * has arrived, passed its goal or cannot progress. */
int sf_walk_move(sf_walk *w, const sf_walk_env *env, const int32_t cur[2], const int32_t goal[2],
                 const int32_t aim[2], const int32_t box[4], double speed, int stop_at_pass,
                 int32_t out[2]);

#endif
