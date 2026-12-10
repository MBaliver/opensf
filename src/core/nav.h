/* Walkability grid and A* pathfinding over a map's judge grid + .Obl blockers. */
#ifndef SF_NAV_H
#define SF_NAV_H

#include <stdint.h>

#include "map.h"

typedef struct {
    int w, h;           /* judge_w, judge_h */
    int x0, y0;         /* judge_x0, judge_y0 */
    int mag_x, mag_y;   /* world units per judge cell (160 x 160) */
    uint8_t *blocked;      /* w*h: 0 = walkable, 1 = blocked (static + dynamic objects) */
    uint8_t *base_blocked; /* w*h: static map + .Obl blockers before dynamic objects */
    uint8_t *proj_blocked;      /* w*h: projectile wall grid (excludes judge&2 and SF_OBJ_PASSABLE) */
    uint8_t *proj_base_blocked; /* w*h: static projectile grid before dynamic objects */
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

#endif
