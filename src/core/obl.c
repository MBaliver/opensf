#include "obl.h"
#include <math.h>

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

/* Engine base parameters (RKC_RPGSCRN defaults: 15, 10, 10). */
enum { SF_WORLD_BASE_X = 15, SF_WORLD_BASE_Y = 10, SF_WORLD_BASE_Z = 10 };

void sf_obl_world_to_pixel(int32_t wx, int32_t wy, int *px, int *py) {
    *px = (int)(((int64_t)wx - wy) * SF_WORLD_BASE_X / 100);
    *py = (int)(((int64_t)wx + wy) * SF_WORLD_BASE_Y / 100);
}

void sf_obl_pixel_to_world(int px, int py, int32_t *wx, int32_t *wy) {
    int64_t denom = 2LL * SF_WORLD_BASE_X * SF_WORLD_BASE_Y;
    int64_t nx = (int64_t)SF_WORLD_BASE_X * py + (int64_t)SF_WORLD_BASE_Y * px;
    int64_t ny = (int64_t)SF_WORLD_BASE_X * py - (int64_t)SF_WORLD_BASE_Y * px;
    *wx = (int32_t)(nx * 100 / denom - (nx < 0 ? 1 : 0));
    *wy = (int32_t)(ny * 100 / denom - (ny < 0 ? 1 : 0));
}

int sf_world_dir8(int32_t dx, int32_t dy) {
    /* 0x413ec0: the angle of the raw WORLD delta (y up), in tenths of a degree, cut into
     * 45-degree sectors centred on 0, 45, ... 315 degrees (the thresholds are 226, 676, 1126 ...). */
    double a = atan2((double)-dy, (double)dx);
    if (a < 0.0) a += 6.283185307179586;
    int t = (int)(a * 57.29577951308232 * 10.0);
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

int sf_obl_height_offset(int16_t height) {
    return (int)height * SF_WORLD_BASE_Z / 100;
}

int sf_obl_parse(sf_obl *o, const uint8_t *data, long len) {
    sf_rd r;
    memset(o, 0, sizeof *o);
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "RPGSCRN_OBJv", 12) != 0) return -1;
    /* ReadFile (0x100060d0): the three digits go through atol (anything else reads as 0 there);
     * a negative count fails; no other cap (each record is at least 26 bytes, so the count is
     * bounded by what the file holds). */
    char digits[4] = { (char)magic[12], (char)magic[13], (char)magic[14], 0 };
    int ver = atoi(digits);
    o->version = ver;

    int32_t count = sf_rd_i32(&r);
    if (r.err || count < 0 || (int64_t)count * 26 > len) return -1;

    o->objs = calloc((size_t)count + 1, sizeof *o->objs);
    if (!o->objs) return -1;

    for (int32_t i = 0; i < count; i++) {
        sf_obj *ob = &o->objs[i];
        ob->x = sf_rd_i32(&r);
        ob->y = sf_rd_i32(&r);
        ob->slot = sf_rd_i16(&r);
        ob->pattern = (uint16_t)sf_rd_i16(&r);
        ob->palette = sf_rd_i16(&r);
        ob->trans = sf_rd_i16(&r);
        ob->flags = (uint16_t)sf_rd_i16(&r);
        ob->height = sf_rd_i16(&r);
        if (ver > 0) {
            for (int k = 0; k < 3; k++) ob->tint[k] = sf_rd_i16(&r);
        } else {
            ob->tint[0] = ob->tint[1] = ob->tint[2] = 1000;
        }
        for (int k = 0; k < 4; k++) ob->rect[k] = sf_rd_i32(&r);
        if (r.err) {
            sf_obl_free(o);
            return -1;
        }
    }

    o->count = (int)count;
    return (int)r.pos;
}

int sf_obl_load(sf_obl *o, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_obl_parse(o, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

void sf_obl_free(sf_obl *o) {
    free(o->objs);
    memset(o, 0, sizeof *o);
}
