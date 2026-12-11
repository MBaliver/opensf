#include "sfcfg.h"
#include <stdlib.h>
#include "fs.h"

static int32_t le32(const uint8_t *p) {
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
                     (uint32_t)p[3] << 24);
}

static int32_t flag(int32_t v) { return v == 0 || v == 1 ? v : 1; }

static int32_t clamp_db(int32_t v) { return v < -10000 ? -10000 : v > 0 ? 0 : v; }

int sf_sfcfg_parse(sf_sfcfg *c, const uint8_t *data, long len) {
    if (!c || !data || len < SF_SFCFG_SIZE) return -1;
    int32_t v[16];
    for (int i = 0; i < 16; i++) v[i] = le32(data + 4 * i);
    c->windowed = v[0] != 0;
    c->shadow_trans = flag(v[1]);
    c->fade_occluders = flag(v[2]);
    c->darkness = flag(v[3]);
    c->hud_layout = flag(v[4]);
    c->click_scheme = 1; /* read, then overwritten */
    c->save_image = flag(v[6]);
    c->click_range = v[7] < 0 || v[7] > 4 ? 2 : v[7];
    c->click_range_on = flag(v[8]);
    int seen[5] = { 0 };
    for (int i = 0; i < 5; i++) {
        int32_t k = v[9 + i];
        if (k < 0 || k > 4) return -1;
        seen[k] = 1;
        c->click_priority[i] = k;
    }
    for (int i = 0; i < 5; i++)
        if (!seen[i]) return -1;
    c->sfx_volume = clamp_db(v[14]);
    c->bgm_volume = clamp_db(v[15]);
    return 0;
}

int sf_sfcfg_load(sf_sfcfg *c, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_sfcfg_parse(c, data, len);
    free(data);
    return rc;
}

static void put32(uint8_t *p, int32_t v) {
    uint32_t u = (uint32_t)v;
    p[0] = (uint8_t)u;
    p[1] = (uint8_t)(u >> 8);
    p[2] = (uint8_t)(u >> 16);
    p[3] = (uint8_t)(u >> 24);
}

void sf_sfcfg_serialize(const sf_sfcfg *c, uint8_t out[SF_SFCFG_SIZE]) {
    int32_t v[16] = { c->windowed != 0, c->shadow_trans, c->fade_occluders, c->darkness, c->hud_layout,
                      c->click_scheme, c->save_image, c->click_range, c->click_range_on,
                      c->click_priority[0], c->click_priority[1], c->click_priority[2],
                      c->click_priority[3], c->click_priority[4], clamp_db(c->sfx_volume),
                      clamp_db(c->bgm_volume) };
    for (int i = 0; i < 16; i++) put32(out + 4 * i, v[i]);
}

/* 10^(h/2000) without libm: whole decades, then a series for the rest. */
float sf_sfcfg_gain(int32_t h) {
    if (h <= -10000) return 0.0f;
    if (h >= 0) return 1.0f;
    double g = 1.0;
    while (h <= -2000) { g /= 10.0; h += 2000; }
    double x = (double)h / 2000.0 * 2.302585092994046, term = 1.0, e = 1.0;
    for (int n = 1; n < 20; n++) { term *= x / n; e += term; }
    return (float)(g * e);
}
