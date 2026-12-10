/* Writing saved games (Save/NNNN.Ssv, "ShadowFlare0005"); the counterpart of
 * ssv.h. Produces the same bytes the engine's own writer does for the same
 * character state and key. */
#ifndef SF_SSV_WRITE_H
#define SF_SSV_WRITE_H

#include <stdint.h>

#include "ssv.h"

enum {
    SF_SSV_KEY_RANDOM = -1,   /* pick the key with rand(), as the engine does */
    SF_SSV_WRITE_NSPELLS = 22, /* counts the engine writes as constants; its   */
    SF_SSV_WRITE_NSTORES = 10, /* loader misreads a body holding anything else */
};

/* An empty save with every array the writer needs, for a character that was
 * not loaded from one: no items, flags clear, the caller fills in the sheet.
 * Release with sf_ssv_free. Returns 0, or -1 out of memory. */
int sf_ssv_new(sf_ssv *s, const char *name);

/* Builds the plain (not yet obfuscated) body. Returns 0 and a malloc'd buffer
 * (caller frees), or -1 if the save cannot be represented: negative counts,
 * missing arrays, nspells != 22 or nstores != 10.
 *
 * Like the engine, the current profession's level and experience
 * (stats[75], stats[76]) are written into that profession's slot of the
 * per-profession arrays; `s` itself is left untouched. */
int sf_ssv_body(const sf_ssv *s, uint8_t **out, long *out_len);

/* Builds a complete .Ssv file image. `key` is 0..255, or SF_SSV_KEY_RANDOM.
 * Returns 0 and a malloc'd buffer (caller frees), or -1. */
int sf_ssv_serialize_key(const sf_ssv *s, int key, uint8_t **out, long *out_len);
/* Same, with a random key. */
int sf_ssv_serialize(const sf_ssv *s, uint8_t **out, long *out_len);

/* Serializes with a random key and writes the file (through "<path>.tmp" and
 * a rename, so a failed write leaves an existing save alone).
 * Returns 0 on success, -1 on error. */
int sf_ssv_save(const sf_ssv *s, const char *path);

/* Undoes the container only: checks the signature, lengths and checksum of a
 * .Ssv image and returns its plain body (malloc'd, caller frees) and key
 * (either pointer may be NULL). Returns 0 on success, -1 on error. */
int sf_ssv_decode_body(const uint8_t *data, long len, uint8_t **body, long *body_len, int *key);

#endif
