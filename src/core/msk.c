#include "msk.h"
#include <stdlib.h>
#include <string.h>
#include "fs.h"

static uint32_t u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static int stride(int w) { return ((w + 31) / 32) * 4; }

/* Sum of every pixel byte but the first, as a byte; 0 becomes 1. */
static uint8_t checksum(const uint8_t *bits, long n) {
    uint8_t s = 0;
    for (long i = 1; i < n; i++) s = (uint8_t)(s + bits[i]);
    return s ? s : 1;
}

int sf_msk_init(sf_msk *m, int map_w, int map_h) {
    memset(m, 0, sizeof *m);
    if (map_w < 10 || map_h < 10) return -1;
    m->w = map_w / 10;
    m->h = map_h / 10;
    m->seen = calloc((size_t)m->w * (size_t)m->h, 1);
    return m->seen ? 0 : -1;
}

int sf_msk_parse(sf_msk *m, const uint8_t *data, long len) {
    /* RKC_DIB::ReadFile reads 14 + 40 header bytes and 2 palette entries without testing "BM", the
     * header size or the compression; a negative height (a failed allocation there) is refused. */
    if (!m->seen || len < 62) return -1;
    uint32_t off = u32(data + 10);
    if (off > (uint32_t)len) return -1;
    int32_t w = (int32_t)u32(data + 18), h = (int32_t)u32(data + 22);
    int bpp = data[28] | data[29] << 8;
    const int top_down = 0;
    if (bpp != 1 || w != m->w || h != m->h) return -1;
    long st = stride(w), n = st * h;
    if ((long)off + n > len) return -1;
    const uint8_t *bits = data + off;
    if (checksum(bits, n) != bits[0]) return -1;
    for (int y = 0; y < h; y++) {
        const uint8_t *row = bits + (long)(top_down ? y : h - 1 - y) * st;
        for (int x = 0; x < w; x++) {
            int idx = row[x >> 3] >> (7 - (x & 7)) & 1;
            /* the stored first byte is the checksum, not pixels: the
             * engine reads it as 0xFF, i.e. hidden */
            if (y == (top_down ? 0 : h - 1) && x < 8) idx = 1;
            m->seen[(long)y * w + x] = idx == 0;
        }
    }
    return 0;
}

int sf_msk_load(sf_msk *m, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_msk_parse(m, data, len);
    free(data);
    return rc;
}

uint8_t *sf_msk_write(const sf_msk *m, long *len) {
    long st = stride(m->w), n = st * m->h, total = 62 + n;
    uint8_t *f = calloc((size_t)total, 1);
    if (!f) return NULL;
    f[0] = 'B'; f[1] = 'M';
    put32(f + 2, (uint32_t)total);
    put32(f + 10, 62);
    put32(f + 14, 40);
    put32(f + 18, (uint32_t)m->w);
    put32(f + 22, (uint32_t)m->h);
    put16(f + 26, 1);
    put16(f + 28, 1);
    put32(f + 34, (uint32_t)n);
    /* the engine leaves the colour count and both palette entries at 0 */
    uint8_t *bits = f + 62;
    for (int y = 0; y < m->h; y++) {
        uint8_t *row = bits + (long)(m->h - 1 - y) * st;
        for (int x = 0; x < m->w; x++)
            if (!m->seen[(long)y * m->w + x]) row[x >> 3] |= (uint8_t)(0x80 >> (x & 7));
    }
    bits[0] = checksum(bits, n);
    *len = total;
    return f;
}

void sf_msk_reveal(sf_msk *m, int x, int y, int w, int h) {
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < m->h; yy++)
        for (int xx = x < 0 ? 0 : x; xx < x + w && xx < m->w; xx++)
            m->seen[(long)yy * m->w + xx] = 1;
}

void sf_msk_free(sf_msk *m) {
    free(m->seen);
    memset(m, 0, sizeof *m);
}
