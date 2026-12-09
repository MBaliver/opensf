/* RCLIB-L: the LZSS variant used by ShadowFlare's data files. */
#ifndef SF_LZ_H
#define SF_LZ_H

#include <stddef.h>
#include <stdint.h>

#define SF_LZ_HEADER_SIZE 16

/* Reads the 16-byte block header. Returns 0 if it is not an RCLIB-L block.
 * out_size: decoded size; packed_size: payload bytes that follow the header. */
int sf_lz_header(const uint8_t *src, size_t len, uint32_t *out_size, uint32_t *packed_size);

/* Decodes the payload that follows the header into dst (dst_len bytes).
 * Returns the number of bytes written, or -1 on malformed input. */
long sf_lz_decode(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len);

#endif
