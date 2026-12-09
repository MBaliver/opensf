#include "lz.h"

#include <string.h>

/* Block layout:
 *   0  char[7] "RCLIB-L" (byte 7 is ignored)
 *   8  u32     decoded size
 *  12  u32     packed payload size
 *  16  payload: groups of 8 tokens behind a flag byte, MSB first.
 *      flag bit 1 -> 2-byte back reference into a 4 KiB ring
 *                    (offset = b0 | (b1 & 0xF0) << 4, length = (b1 & 0x0F) + 3)
 *      flag bit 0 -> 1 literal byte
 *      The ring starts zeroed, write position 0xFEE. */

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int sf_lz_header(const uint8_t *src, size_t len, uint32_t *out_size, uint32_t *packed_size) {
    if (len < SF_LZ_HEADER_SIZE || memcmp(src, "RCLIB-L", 7) != 0)
        return 0;
    if (out_size) *out_size = rd32(src + 8);
    if (packed_size) *packed_size = rd32(src + 12);
    return 1;
}

long sf_lz_decode(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len) {
    uint8_t ring[4096];
    unsigned r = 0xFEE;
    size_t in = 0, out = 0;

    memset(ring, 0, sizeof ring);
    while (in < src_len) {
        unsigned flags = src[in++];
        for (unsigned bit = 0x80; bit; bit >>= 1) {
            if (!(flags & bit)) {
                if (in >= src_len) return (long)out;
                uint8_t c = src[in++];
                if (out >= dst_len) return -1;
                dst[out++] = c;
                ring[r] = c;
                r = (r + 1) & 0xFFF;
            } else {
                if (in + 2 > src_len) return (long)out;
                unsigned b0 = src[in], b1 = src[in + 1];
                in += 2;
                unsigned pos = b0 | (b1 & 0xF0) << 4;
                unsigned n = (b1 & 0x0F) + 3;
                for (unsigned k = 0; k < n; k++) {
                    uint8_t c = ring[(pos + k) & 0xFFF];
                    if (out >= dst_len) return -1;
                    dst[out++] = c;
                    ring[r] = c;
                    r = (r + 1) & 0xFFF;
                }
            }
        }
    }
    return (long)out;
}
