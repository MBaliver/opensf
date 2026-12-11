#ifndef SF_GEOM_H
#define SF_GEOM_H
/* The engine's angle and distance helpers (0x413e00 .. 0x414310), exactly: radians in the (cos, -sin)
 * world convention (y grows downward), every conversion to an integer cut toward zero as the x87
 * truncation (__ftol) does. */
#include <stdint.h>

/* 0x413e40: an angle wrapped into [0, 2*pi). */
double sf_geom_normalize_angle(double a);
/* 0x413fd0: facing 0..7 to radians (0 -> 315 deg, 1 -> 0, 2 -> 45, ... 7 -> 270 deg). */
double sf_geom_facing_angle(int dir);
/* 0x414080: atan2(-dy, dx) of a world delta. */
double sf_geom_angle_of_delta(int32_t dx, int32_t dy);
/* 0x4140f0: the facing octant of an angle in radians (the sectors of sf_world_dir8, in tenths of a degree). */
int sf_geom_octant_of_angle(double a);
/* 0x4140a0: out = (x + trunc(r cos a), y - trunc(r sin a)). */
void sf_geom_point_from_angle(int32_t x, int32_t y, double a, int32_t r, int32_t *ox, int32_t *oy);
/* 0x4141f0: the point `dist` from p2 on the line p2 -> p1: (p1 - p2) * dist / hypot, each
 * part truncated; a zero delta gives p2. */
void sf_geom_point_toward(int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t dist, int32_t *ox, int32_t *oy);
/* 0x414290: the point |p2 - p1| from p1 along p1 -> p2 turned by `extra` radians. */
void sf_geom_point_rotated(int32_t x1, int32_t y1, int32_t x2, int32_t y2, double extra, int32_t *ox, int32_t *oy);
/* 0x413ec0: the same for a raw world delta. */
int sf_geom_octant_of_delta(int32_t dx, int32_t dy);
/* 0x414310: int(hypot(dx, dy)). */
int32_t sf_geom_distance(int32_t x1, int32_t y1, int32_t x2, int32_t y2);

#endif
