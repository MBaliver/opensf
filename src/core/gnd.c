#include "gnd.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "lz.h"
#include "rd.h"

/* A data block, as GROUNDBLOCK::ReadFile (0x10004270) reads it: one flag byte, then either `size` raw
 * bytes or an RCLIB-L block. The original hands the block to the decoder, which allocates the
 * header's decoded size and never compares it with the size the reader expects: the reader then
 * copies the first `size` decoded bytes (a short stream leaves heap garbage, here zeros; a stream
 * longer than its header says overruns, here a failure). Returns a malloc'd buffer of `size` bytes. */
static uint8_t *read_block(sf_rd *r, long size) {
    const uint8_t *flag = sf_rd_take(r, 1);
    if (!flag || size < 0) return NULL;
    uint8_t *out = calloc(1, (size_t)size + 1);
    if (!out) return NULL;
    if (!*flag) {
        if (size == 0 || sf_rd_bytes(r, out, size)) return out;
    } else {
        const uint8_t *hdr = sf_rd_take(r, SF_LZ_HEADER_SIZE);
        uint32_t dec, packed;
        if (hdr && sf_lz_header(hdr, SF_LZ_HEADER_SIZE, &dec, &packed) && packed >= 1 && dec <= 0x7fffffffu) {
            const uint8_t *src = sf_rd_take(r, (long)packed);
            uint8_t *tmp = src ? calloc(1, (size_t)dec + 1) : NULL;
            if (tmp && sf_lz_decode(src, packed, tmp, dec) >= 0) {
                memcpy(out, tmp, (size_t)(dec < (uint32_t)size ? dec : (uint32_t)size));
                free(tmp);
                return out;
            }
            free(tmp);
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

/* GROUNDBLOCK::ReadFile (0x10004270), confirmed: the 16-byte signature is compared as a C string with
 * byte 15 forced to 0; the six i32 (w, h, chip w, chip h, mag x, mag y) each fail when negative and
 * are otherwise taken as they are (0 is fine: SetAreaSize with a 0 side leaves an empty grid and the
 * judge grid is then 0 x 0 too, so both blocks are read with size 0); no upper limit. The chip block
 * (w*h*6 bytes) and the judge block (judge_w*judge_h*2) must both be present: a missing or broken
 * judge block fails the whole load. Anything after the judge block is ignored. */
int sf_gnd_parse(sf_gnd *g, const uint8_t *data, long len) {
    sf_rd r;
    memset(g, 0, sizeof *g);
    sf_rd_init(&r, data, len);
    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "RPGSCRN_GNDv000", 15)) return -1;

    int32_t w = sf_rd_i32(&r), h = sf_rd_i32(&r);
    int32_t cw = sf_rd_i32(&r), ch = sf_rd_i32(&r);
    int32_t mx = sf_rd_i32(&r), my = sf_rd_i32(&r);
    if (r.err || w < 0 || h < 0 || cw < 0 || ch < 0 || mx < 0 || my < 0) return -1;
    g->chip_w = cw;
    g->chip_h = ch;
    g->mag_x = mx;
    g->mag_y = my;
    int bx, by;
    sf_gnd_judge_base(g, &bx, &by);
    if (!bx || !by) return -1; /* the engine divides by 2*bx*by: a fault */
    if (!w || !h) w = h = 0;
    if ((int64_t)w * h * 6 > 0x7fffffff) return -1; /* the engine's int arithmetic wraps */
    g->w = w;
    g->h = h;

    long n = (long)w * h;
    uint8_t *planes = read_block(&r, n * 6);
    if (!planes) return -1;
    if (n) g->cells = calloc((size_t)n, sizeof *g->cells);
    if (n && !g->cells) { free(planes); return -1; }
    for (long i = 0; i < n; i++) {
        const uint8_t *p0 = planes + i * 2, *p1 = planes + (n + i) * 2, *p2 = planes + (2 * n + i) * 2;
        g->cells[i].a = (uint16_t)(p0[0] | p0[1] << 8);
        g->cells[i].file = (uint16_t)(p1[0] | p1[1] << 8);
        g->cells[i].pattern = (uint16_t)(p2[0] | p2[1] << 8);
    }
    free(planes);

    if (n) judge_size(g, &g->judge_w, &g->judge_h);
    long jn = 0;
    if (g->judge_w > 0 && g->judge_h > 0) jn = (long)g->judge_w * g->judge_h;
    else g->judge_w = g->judge_h = 0;
    if (jn * 2 > 0x7fffffffL) { sf_gnd_free(g); return -1; }
    uint8_t *j = read_block(&r, jn * 2);
    if (!j) { sf_gnd_free(g); return -1; }
    if (jn) {
        g->judge = malloc(sizeof(uint16_t) * (size_t)jn);
        if (!g->judge) { free(j); sf_gnd_free(g); return -1; }
        for (long i = 0; i < jn; i++) g->judge[i] = (uint16_t)(j[i * 2] | j[i * 2 + 1] << 8);
    }
    free(j);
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
