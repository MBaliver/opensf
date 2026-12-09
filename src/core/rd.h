/* Bounds-checked little-endian reader over a memory buffer. */
#ifndef SF_RD_H
#define SF_RD_H

#include <stdint.h>
#include <string.h>

typedef struct {
    const uint8_t *p;
    long len, pos;
    int err;
} sf_rd;

static inline void sf_rd_init(sf_rd *r, const uint8_t *p, long len) {
    r->p = p; r->len = len; r->pos = 0; r->err = 0;
}

static inline const uint8_t *sf_rd_take(sf_rd *r, long n) {
    if (r->err || n < 0 || r->pos + n > r->len) { r->err = 1; return NULL; }
    const uint8_t *q = r->p + r->pos;
    r->pos += n;
    return q;
}

static inline int32_t sf_rd_i32(sf_rd *r) {
    const uint8_t *q = sf_rd_take(r, 4);
    if (!q) return 0;
    return (int32_t)((uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24);
}

static inline int16_t sf_rd_i16(sf_rd *r) {
    const uint8_t *q = sf_rd_take(r, 2);
    if (!q) return 0;
    return (int16_t)(q[0] | q[1] << 8);
}

static inline int sf_rd_bytes(sf_rd *r, void *dst, long n) {
    const uint8_t *q = sf_rd_take(r, n);
    if (!q) return 0;
    memcpy(dst, q, (size_t)n);
    return 1;
}

#endif
