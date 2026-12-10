/* Projectiles: arrows, thrown stones and, later, spell bolts.
 *
 * The engine keeps every flying thing as its own object that moves a fixed
 * distance per 33 ms tick along the line it was launched on and is drawn
 * with a character from Character/Option/<id>. This module holds the
 * integer motion and the collision box; who fires and what a hit does stay
 * with the caller.
 *
 * Pure C11: positions are world units, velocities thousandths of a unit per
 * tick, so a shot keeps its exact line however long it flies. */
#ifndef SF_MISSILE_H
#define SF_MISSILE_H

#include <stdint.h>

enum {
    SF_MISSILE_HALF = 30,       /* the engine's box around a missile: -30..30 */
    SF_MISSILE_PLAYER_SPEED = 100, /* fallback speed if Item.Ibn bolt speed (60..120) is 0 */
    SF_MISSILE_RANGE = 1800,    /* click-cast reach / enemy default range when unspecified */
    SF_MISSILE_BOLT_RANGE = (1 << 24), /* bolts fly until hit or wall (life = -1) */
    SF_MISSILE_OPT_STONE = 1,   /* Character/Option/00000001: sling stone (bolt_kind 0) */
    SF_MISSILE_OPT_BOLT = 0,    /* Character/Option/00000000: layered arrow/flame/ice bolts (1..3) */
    SF_MISSILE_OPT_ARROW = 3,   /* Character/Option/00000003: Hunter volley arrow */
    SF_MISSILE_BOLT_HEIGHT = 350,
    SF_MISSILE_VOLLEY_HEIGHT = 400,
    SF_MISSILE_SPELL_HEIGHT = 200,
    SF_MISSILE_ENEMY_HEIGHT = 250,
};

typedef struct {
    int active;
    int64_t x, y;     /* thousandths of a world unit */
    int64_t vx, vy;   /* thousandths per tick */
    int32_t speed;    /* units per tick */
    int32_t left;     /* units it may still travel */
    int dir;          /* facing 0..7 (sf_world_dir8), for the drawing */
} sf_missile;

/* Integer square root, floor. */
uint32_t sf_isqrt64(uint64_t v);

/* Starts a shot at (x, y) towards (tx, ty). A zero-length aim falls back to
 * facing `dir` (0..7). Returns 0, or -1 if speed or range is not positive. */
int sf_missile_launch(sf_missile *m, int32_t x, int32_t y, int32_t tx, int32_t ty,
                      int dir, int32_t speed, int32_t range);

/* One tick of flight. Returns 1 while it still flies, 0 once it has spent
 * its range (it is then inactive). */
int sf_missile_step(sf_missile *m);

static inline int32_t sf_missile_x(const sf_missile *m) { return (int32_t)(m->x / 1000); }
static inline int32_t sf_missile_y(const sf_missile *m) { return (int32_t)(m->y / 1000); }

/* Does its box overlap a body box rect[4] = left, top, right, bottom around
 * (bx, by)? */
int sf_missile_touches(const sf_missile *m, int32_t bx, int32_t by, const int32_t rect[4]);

#endif
