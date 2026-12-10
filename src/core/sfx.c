#include "sfx.h"

#include <stddef.h>

int64_t sf_sfx_dist2(int32_t ax, int32_t ay, int32_t bx, int32_t by) {
    int64_t dx = (int64_t)ax - bx, dy = (int64_t)ay - by;
    return dx * dx + dy * dy;
}

int sf_sfx_audible(int32_t lx, int32_t ly, int32_t x, int32_t y, int global) {
    if (global) return 1;
    /* trunc(sqrt(d2)) <= R  <=>  d2 < (R + 1)^2 */
    const int64_t lim = (int64_t)(SF_SFX_RANGE + 1) * (SF_SFX_RANGE + 1);
    return sf_sfx_dist2(lx, ly, x, y) < lim;
}

int sf_sfx_copies(int32_t extra) {
    return extra > 0 ? (int)extra + 1 : 1;
}

int sf_sfx_pick_copy(const int *busy, int n) {
    for (int i = 0; i < n; i++)
        if (!busy[i]) return i;
    return -1;
}

int sf_sfx_blow_grunt(int male, int step) {
    if (step < 0) step = 0;
    if (step > 2) step = 2;
    return (male ? 0x60 : 0x63) + step;
}

int sf_sfx_weapon_swing(int has_weapon, int weight) {
    return has_weapon && weight >= SF_SFX_HEAVY_WEIGHT ? SF_SFX_SWING_HEAVY : SF_SFX_SWING_LIGHT;
}

/* The engine's tables, entry by entry (ShadowFlare.exe .data 0x4809a8 and
 * 0x480a20): {char, bit, anim, clip}. Only the entries that are not -1. */
static const struct { int8_t ch, bit, anim; uint8_t clip; } ENEMY_CELL_SFX[] = {
    { 3, 0, 7, 91 }, { 3, 0, 8, 91 },
    { 3, 1, 0, 90 }, { 3, 1, 1, 90 }, { 3, 1, 2, 90 }, { 3, 1, 3, 90 }, { 3, 1, 4, 90 },
    { 3, 1, 5, 90 }, { 3, 1, 6, 90 }, { 3, 1, 7, 90 }, { 3, 1, 8, 90 },
    { 4, 0, 1, 92 }, { 4, 0, 3, 87 },
    { 4, 1, 0, 89 }, { 4, 1, 1, 89 }, { 4, 1, 2, 89 }, { 4, 1, 3, 89 }, { 4, 1, 4, 89 },
    { 4, 1, 5, 89 }, { 4, 1, 6, 89 }, { 4, 1, 7, 89 }, { 4, 1, 8, 89 },
    { 7, 0, 1, 108 },
    { 8, 0, 4, 113 }, { 8, 0, 5, 112 }, { 8, 0, 7, 112 }, { 8, 0, 9, 110 },
    { 9, 0, 9, 110 },
    { 12, 0, 4, 116 }, { 12, 0, 7, 115 }, { 12, 0, 8, 115 },
    { 13, 0, 4, 113 }, { 13, 0, 5, 112 },
    { 14, 0, 4, 131 },
    { 15, 0, 4, 129 }, { 15, 0, 7, 129 },
    { 16, 0, 4, 146 }, { 16, 0, 5, 146 }, { 16, 1, 5, 147 },
    { 17, 0, 4, 123 }, { 17, 0, 7, 124 }, { 17, 0, 8, 124 },
    { 18, 0, 4, 140 }, { 18, 0, 7, 141 },
    { 19, 0, 4, 3 }, { 19, 0, 5, 3 },
    { 20, 0, 1, 108 }, { 20, 0, 4, 3 }, { 20, 0, 5, 3 },
    { 21, 0, 4, 155 }, { 21, 0, 7, 155 },
    { 22, 0, 9, 110 },
    { 23, 0, 4, 147 }, { 23, 0, 7, 106 },
    { 24, 0, 0, 90 }, { 24, 0, 1, 90 }, { 24, 0, 4, 134 }, { 24, 0, 7, 134 }, { 24, 0, 8, 135 },
};

int sf_sfx_enemy_cell(int char_id, int anim, int bit) {
    if (bit < 0 || bit >= SF_SFX_CELL_BITS || anim < 0 || anim > 9) return -1;
    for (size_t i = 0; i < sizeof ENEMY_CELL_SFX / sizeof ENEMY_CELL_SFX[0]; i++)
        if (ENEMY_CELL_SFX[i].ch == char_id && ENEMY_CELL_SFX[i].bit == bit &&
            ENEMY_CELL_SFX[i].anim == anim)
            return ENEMY_CELL_SFX[i].clip;
    return anim == 3 ? 86 : -1;
}

int sf_sfx_enemy_death(int char_id) {
    /* ShadowFlare.exe .data 0x4815d8; 255 = none */
    static const uint8_t clip[SF_SFX_ENEMY_CHARS] = {
        255, 105, 104, 107, 106, 104, 255, 255, 114, 111, 118, 118, 117,
        114, 133, 130, 148, 148, 142, 255, 255, 151, 111, 114, 136,
    };
    if (char_id < 0 || char_id >= SF_SFX_ENEMY_CHARS) return -1;
    return clip[char_id] == 255 ? -1 : clip[char_id];
}
