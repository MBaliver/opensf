#include "geom.h"

#include <math.h>

/* The engine's own constants (the exe's data at 0x475160..0x4751c0): its "2 pi", degrees-to-radians
 * and radians-to-degrees factors are decimal literals cut short, not the exact values. They matter:
 * a facing of 90 degrees has a sine a hair under 1, so 200 * sin cuts to 199, not 200. The maths is
 * the x87's, 80-bit, and every result goes to an integer by truncation. */
#define SF_TWO_PI 6.283184
#define SF_DEG_TO_RAD 0.01745328888888889
#define SF_RAD_TO_DEG 57.29579143313326

double sf_geom_normalize_angle(double a) {
    if (a < 0.0) {
        for (;;) {
            a += SF_TWO_PI;
            if (a > SF_TWO_PI || a >= 0.0) return a;
        }
    }
    if (a < SF_TWO_PI) return a;
    for (;;) {
        if (a <= SF_TWO_PI) return a;
        a -= SF_TWO_PI;
        if (a < 0.0) return a;
    }
}

double sf_geom_facing_angle(int dir) {
    static const double deg[8] = { 315.0, 0.0, 45.0, 90.0, 135.0, 180.0, 225.0, 270.0 };
    if (dir < 0 || dir > 7) dir = 1; /* the switch's default arm: 0 degrees */
    return (double)((long double)deg[dir] * (long double)SF_DEG_TO_RAD);
}

double sf_geom_angle_of_delta(int32_t dx, int32_t dy) {
    return (double)atan2l((long double)-(int64_t)dy, (long double)dx);
}

static int octant_of_tenths(int t) {
    if (t < 0) t += 3600;
    t %= 3600;
    if (t < 226) return 1;
    if (t < 676) return 2;
    if (t < 1126) return 3;
    if (t < 1576) return 4;
    if (t < 2026) return 5;
    if (t < 2476) return 6;
    if (t < 2926) return 7;
    if (t < 3376) return 0;
    return 1;
}

int sf_geom_octant_of_angle(double a) {
    long double n = (long double)sf_geom_normalize_angle(a);
    return octant_of_tenths((int)(n * (long double)SF_RAD_TO_DEG * 10.0L));
}

int sf_geom_octant_of_delta(int32_t dx, int32_t dy) {
    return sf_geom_octant_of_angle(sf_geom_angle_of_delta(dx, dy));
}

void sf_geom_point_from_angle(int32_t x, int32_t y, double a, int32_t r, int32_t *ox, int32_t *oy) {
    long double ca = cosl((long double)a), sa = sinl((long double)a);
    *ox = x + (int32_t)(ca * (long double)r);
    *oy = y - (int32_t)(sa * (long double)r);
}

int32_t sf_geom_distance(int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    return (int32_t)hypotl((long double)((int64_t)x1 - x2), (long double)((int64_t)y1 - y2));
}

void sf_geom_point_toward(int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t dist, int32_t *ox, int32_t *oy) {
    long double d = hypotl((long double)((int64_t)x1 - x2), (long double)((int64_t)y1 - y2));
    long double k = d == 0.0L ? 1.0L : (long double)dist / d;
    *ox = x2 + (int32_t)((long double)((int64_t)x1 - x2) * k);
    *oy = y2 + (int32_t)((long double)((int64_t)y1 - y2) * k);
}

void sf_geom_point_rotated(int32_t x1, int32_t y1, int32_t x2, int32_t y2, double extra, int32_t *ox, int32_t *oy) {
    long double ang = atan2l((long double)((int64_t)y2 - y1), (long double)((int64_t)x2 - x1)) + (long double)extra;
    int32_t r = sf_geom_distance(x1, y1, x2, y2);
    *ox = (int32_t)(cosl((long double)(double)ang) * (long double)r) + x1;
    *oy = (int32_t)(sinl((long double)(double)ang) * (long double)r) + y1;
}
