#include "gnd.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "lz.h"
#include "rd.h"

/* A data block: one flag byte, then either `size` raw bytes or an RCLIB-L
 * block that decodes to them. Returns a malloc'd buffer of `size` bytes. */
static uint8_t *read_block(sf_rd *r, long size) {
    const uint8_t *flag = sf_rd_take(r, 1);
    if (!flag || size < 0) return NULL;
    uint8_t *out = calloc(1, (size_t)size + 1);
    if (!out) return NULL;
    if (!*flag) {
        if (sf_rd_bytes(r, out, size)) return out;
    } else {
        const uint8_t *hdr = sf_rd_take(r, SF_LZ_HEADER_SIZE);
        uint32_t dec, packed;
        if (hdr && sf_lz_header(hdr, SF_LZ_HEADER_SIZE, &dec, &packed)) {
            const uint8_t *src = sf_rd_take(r, (long)packed);
            if (src && sf_lz_decode(src, packed, out, (size_t)size) >= 0) return out;
        }
    }
    free(out);
    return NULL;
}

/* Engine-wide base of the judge diamond, scaled by the map's mag_x/mag_y
 * percent. Not stored in the data: (15, 10) is the only value that matches
 * the judge grid size of every shipped map (with mag 160: 24 x 16). */
enum { SF_JUDGE_BASE_X = 15, SF_JUDGE_BASE_Y = 10 };

static int floordiv(long a, long b) {
    long q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return (int)q;
}

void sf_gnd_judge_base(const sf_gnd *g, int *bx, int *by) {
    *bx = SF_JUDGE_BASE_X * g->mag_x / 100;
    *by = SF_JUDGE_BASE_Y * g->mag_y / 100;
}

void sf_gnd_pixel_to_judge(const sf_gnd *g, int px, int py, int *jx, int *jy) {
    int bx, by;
    sf_gnd_judge_base(g, &bx, &by);
    long d = 2L * bx * by;
    *jx = floordiv((long)bx * py + (long)by * px, d);
    *jy = floordiv((long)bx * py - (long)by * px, d);
}

static void judge_size(sf_gnd *g, int *jw, int *jh) {
    int x0, y0, x1, y1, x2, y2, x3, y3;
    int W = g->chip_w * g->w, H = g->chip_h * g->h;
    sf_gnd_pixel_to_judge(g, 0, 0, &x0, &y0);
    sf_gnd_pixel_to_judge(g, W, 0, &x1, &y1);
    sf_gnd_pixel_to_judge(g, 0, H, &x2, &y2);
    sf_gnd_pixel_to_judge(g, W, H, &x3, &y3);
    *jw = x3 - x0 + 2;
    *jh = y2 - y1 + 2;
    g->judge_x0 = x0 - 1;
    g->judge_y0 = y1 - 1;
}

int sf_gnd_parse(sf_gnd *g, const uint8_t *data, long len) {
    sf_rd r;
    memset(g, 0, sizeof *g);
    sf_rd_init(&r, data, len);
    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "RPGSCRN_GNDv000", 15)) return -1;

    g->w = sf_rd_i32(&r);
    g->h = sf_rd_i32(&r);
    g->chip_w = sf_rd_i32(&r);
    g->chip_h = sf_rd_i32(&r);
    g->mag_x = sf_rd_i32(&r);
    g->mag_y = sf_rd_i32(&r);
    if (r.err || g->w <= 0 || g->h <= 0 || g->w > 4096 || g->h > 4096) return -1;

    long n = (long)g->w * g->h;
    uint8_t *planes = read_block(&r, n * 6);
    if (!planes) return -1;
    g->cells = calloc((size_t)n, sizeof *g->cells);
    for (long i = 0; i < n; i++) {
        const uint8_t *p0 = planes + i * 2, *p1 = planes + (n + i) * 2, *p2 = planes + (2 * n + i) * 2;
        g->cells[i].a = (uint16_t)(p0[0] | p0[1] << 8);
        g->cells[i].file = (uint16_t)(p1[0] | p1[1] << 8);
        g->cells[i].pattern = (uint16_t)(p2[0] | p2[1] << 8);
    }
    free(planes);

    judge_size(g, &g->judge_w, &g->judge_h);
    if (r.pos < r.len) {
        uint8_t *j = read_block(&r, (long)g->judge_w * g->judge_h * 2);
        if (j) {
            g->judge = malloc(sizeof(uint16_t) * (size_t)g->judge_w * g->judge_h);
            for (long i = 0; i < (long)g->judge_w * g->judge_h; i++)
                g->judge[i] = (uint16_t)(j[i * 2] | j[i * 2 + 1] << 8);
            free(j);
        }
    }
    return (int)r.pos;
}

int sf_gnd_load(sf_gnd *g, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_gnd_parse(g, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

void sf_gnd_free(sf_gnd *g) {
    free(g->cells);
    free(g->judge);
    memset(g, 0, sizeof *g);
}
