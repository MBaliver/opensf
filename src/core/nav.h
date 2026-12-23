/* Walkability grid and A* pathfinding over a map's judge grid + .Obl blockers. */
#ifndef SF_NAV_H
#define SF_NAV_H

#include <stdint.h>

#include "map.h"

/* A world rectangle, edges inclusive. */
typedef struct sf_nav_rect {
    int32_t l, t, r, b;
    int passable;       /* walls: the conditional flag (mode 1 lets it through) */
} sf_nav_rect;

typedef struct {
    int w, h;           /* judge_w, judge_h */
    int x0, y0;         /* judge_x0, judge_y0 */
    int mag_x, mag_y;   /* world units per judge cell (160 x 160) */
    uint8_t *blocked;      /* w*h: 0 = walkable, 1 = blocked (static + dynamic objects) */
    uint8_t *base_blocked; /* w*h: static map + .Obl blockers before dynamic objects */
    uint8_t *proj_blocked;      /* w*h: projectile wall grid (excludes judge&2 and SF_OBJ_PASSABLE) */
    uint8_t *proj_base_blocked; /* w*h: static projectile grid before dynamic objects */
    /* What the engine's own tests read (0x4145b0, 0x414990): the judge cells' own attribute bits
     * and the wall objects as exact rectangles, not rasterised into cells. */
    uint8_t *attr;             /* w*h: the judge word's bits 0 (blocks) and 1 (conditional) */
    struct sf_nav_rect *walls; /* the map's judging objects; `passable` = the conditional flag */
    int nwalls;
    struct sf_nav_rect *dyn;   /* the solid scenery (class-0 objects with EXST on, sf_nav_block_rect) */
    int ndyn, dyn_cap;
    struct sf_nav_grid *grid;  /* the wall index (sf_nav_index_build); NULL = scan every wall */
} sf_nav;

typedef struct {
    int32_t x, y;       /* world coordinates */
} sf_wp;

/* Builds the navigation grid from map->gnd (judge & 1) and map->obl (flags & SF_OBJ_JUDGE).
 * Returns 0 on success, -1 on error (e.g. map has no ground/judge grid). */
int sf_nav_build(sf_nav *nav, const sf_map *map);
void sf_nav_free(sf_nav *nav);
void sf_nav_reset_dynamic(sf_nav *nav);
void sf_nav_block_rect(sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1);
/* The same for scenery that shots fly through (Mct +0xf8 = 1): it stops only what walks. */
void sf_nav_block_rect_shots(sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int pass_shots);

/* World <-> judge cell conversion (floor division by mag_x / mag_y). */
void sf_nav_world_to_cell(const sf_nav *nav, int32_t wx, int32_t wy, int *jx, int *jy);
void sf_nav_cell_center(const sf_nav *nav, int jx, int jy, int32_t *wx, int32_t *wy);

/* Returns 1 if judge cell (jx, jy) is in-bounds and walkable, 0 otherwise. */
int sf_nav_cell_walkable(const sf_nav *nav, int jx, int jy);
int sf_nav_world_walkable(const sf_nav *nav, int32_t wx, int32_t wy);
/* Returns 1 if every cell overlapped by world box [x0..x1, y0..y1] is clear. */
int sf_nav_box_walkable(const sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1);
/* Same box test using the flying-projectile grid (skips low/passable obstacles). */
int sf_nav_proj_box_walkable(const sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1);

/* The wall index: a grid of cell buckets over `walls`, made by sf_nav_build (call it again if the
 * walls are changed by hand). Pure speed: every query answers as the plain scan does. The _ref
 * twins always scan every wall; --test-nav-diff compares the two. */
int sf_nav_index_build(sf_nav *nav);
void sf_nav_index_free(sf_nav *nav);
int sf_nav_area_free_ref(const sf_nav *nav, const int32_t pos[2], const int32_t box[4], int walls_only,
                         const sf_nav_rect *chars, int nchars, int mode);
int sf_nav_move_slide_ref(const sf_nav *nav, const int32_t from[2], const int32_t box[4],
                          const int32_t to[2], int walls_only, const sf_nav_rect *chars, int nchars,
                          int mode, int slide, int32_t out[2]);

/* The engine's free-area test (0x4145b0): is the box `box` (l, t, r, b relative to `pos`) clear of
 * every wall object (exact rectangles), of the solid scenery (`dyn`: the class-0 objects whose EXST is
 * on, kind bit 2; tested even when `walls_only`, see docs/formats.md, round 10) and of the `nchars`
 * character rectangles given (the caller picks them with the engine's kind mask and leaves out its
 * own; skipped when `walls_only`, the engine's only_walls), and
 * of every judge cell whose attribute has bit 0 (and, in mode 1, bit 1 clear)? Edges inclusive.
 * Mode 1 also lets the walls flagged conditional through. A cell outside the judge grid is never read (GetGroundRect clamps), so it does not block. */
int sf_nav_area_free(const sf_nav *nav, const int32_t pos[2], const int32_t box[4], int walls_only,
                     const sf_nav_rect *chars, int nchars, int mode);
/* The engine's swept move (0x414990), slide hints left out: the box goes from `from` to `to` one
 * unit at a time along the longer axis (the other interpolated, truncating toward zero, clamped),
 * and `out` is the last position before the first overlap with anything the box did not already
 * overlap at `from` (the walls, the scenery, the characters unless `walls_only`, the judge cells as above).
 * Returns 1 if the move was cut short (out != to), else 0. */
int sf_nav_move_swept(const sf_nav *nav, const int32_t from[2], const int32_t box[4],
                      const int32_t to[2], int walls_only, const sf_nav_rect *chars, int nchars,
                      int mode, int32_t out[2]);

/* The same with the engine's slide hint (`slide` 1 up, 2 down, 3 left, 4 right; only for a move
 * along one axis, else ignored). The hint extends the candidate blockers one unit toward its side
 * and notes at each step whether the box shifted that way touches one; afterwards `out` is moved
 * one unit toward the hint side where the contact is lost (the first step it is clear of every
 * blocker, which also pulls `out` back to that step when the move ran on), or at once when no
 * blocker is near at all. That is how the walker follows a wall round a corner. */
int sf_nav_move_slide(const sf_nav *nav, const int32_t from[2], const int32_t box[4],
                      const int32_t to[2], int walls_only, const sf_nav_rect *chars, int nchars,
                      int mode, int slide, int32_t out[2]);

/* Finds nearest walkable cell to (jx, jy) within `max_radius` cells.
 * Returns 1 if found (writing *out_jx, *out_jy), 0 otherwise. */
int sf_nav_nearest_walkable(const sf_nav *nav, int jx, int jy, int max_radius,
                            int *out_jx, int *out_jy);

/* Line-of-sight check between two judge cells (supercover traversal). */
int sf_nav_los(const sf_nav *nav, int jx0, int jy0, int jx1, int jy1);

/* A* pathfinding from world (sx, sy) to (gx, gy).
 * Writes up to `max_out` smoothed world waypoints into `out` (excluding start,
 * ending at goal). If goal is blocked, snaps to nearest walkable cell within 10 cells.
 * Returns number of waypoints (0 if already there or unreachable). */
int sf_nav_find_path(const sf_nav *nav, int32_t sx, int32_t sy, int32_t gx, int32_t gy,
                     sf_wp *out, int max_out);

/* The same, but a waypoint is dropped only where a body with `box` (l, t, r, b around its centre)
 * can still go straight over the exact walls: for the walker (walk.h) that follows the points. */
int sf_nav_find_path_box(const sf_nav *nav, int32_t sx, int32_t sy, int32_t gx, int32_t gy,
                         sf_wp *out, int max_out, const int32_t box[4]);

#endif
