#include "sfx.h"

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
