#include "missile.h"

#include <string.h>

#include "obl.h"

uint32_t sf_isqrt64(uint64_t v) {
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return (uint32_t)r;
}

/* A world-space step for each screen facing (the inverse of sf_world_dir8). */
static const int8_t DIR_STEP[8][2] = {
    { 1, 1 }, { 1, 0 }, { 1, -1 }, { 0, -1 }, { -1, -1 }, { -1, 0 }, { -1, 1 }, { 0, 1 },
};

int sf_missile_launch(sf_missile *m, int32_t x, int32_t y, int32_t tx, int32_t ty,
                      int dir, int32_t speed, int32_t range) {
    memset(m, 0, sizeof *m);
    if (speed <= 0 || range <= 0) return -1;
    int64_t dx = (int64_t)tx - x, dy = (int64_t)ty - y;
    if (dx == 0 && dy == 0) {
        dir &= 7;
        dx = DIR_STEP[dir][0];
        dy = DIR_STEP[dir][1];
    }
    /* Keep the square inside 64 bits for any aim within the map. */
    while (dx > 1000000 || dx < -1000000 || dy > 1000000 || dy < -1000000) {
        dx /= 2;
        dy /= 2;
    }
    uint32_t len = sf_isqrt64((uint64_t)(dx * dx + dy * dy));
    if (len == 0) len = 1;
    m->active = 1;
    m->x = (int64_t)x * 1000;
    m->y = (int64_t)y * 1000;
    m->vx = dx * speed * 1000 / len;
    m->vy = dy * speed * 1000 / len;
    m->speed = speed;
    m->left = range;
    m->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
    return 0;
}

int sf_missile_step(sf_missile *m) {
    if (!m->active) return 0;
    m->x += m->vx;
    m->y += m->vy;
    m->left -= m->speed;
    if (m->left <= 0) m->active = 0;
    return m->active;
}

int sf_missile_touches(const sf_missile *m, int32_t bx, int32_t by, const int32_t rect[4]) {
    int32_t x = sf_missile_x(m), y = sf_missile_y(m);
    return x + SF_MISSILE_HALF >= bx + rect[0] && x - SF_MISSILE_HALF <= bx + rect[2] &&
           y + SF_MISSILE_HALF >= by + rect[1] && y - SF_MISSILE_HALF <= by + rect[3];
}
