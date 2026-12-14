/* <save>.osx: OpenSF's sidecar beside a save, for state the .Ssv cannot hold (OpenSF extras behind
 * switches). The original never reads it. Written only together with the .Ssv, and only when it has
 * entries. Format and rules: docs/formats.md "`<save>.osx`". */
#ifndef SF_OSX_H
#define SF_OSX_H

#include <stddef.h>
#include <stdint.h>

#include "ssv.h"

enum {
    SF_OSX_VERSION = 1,
    /* entry.list: which .Ssv list the item it belongs to is in (-1 = not tied to an item) */
    SF_OSX_FREE = -1,
    SF_OSX_EQUIP = 0,  /* gx = the worn slot */
    SF_OSX_BAG = 1,
    SF_OSX_BELT = 2,
    SF_OSX_WAREHOUSE = 3,
    SF_OSX_STORE0 = 4, /* storage tabs 0..9 */
    SF_OSX_EXTRA0 = 14, /* special lists 0..3 */
    SF_OSX_NLISTS = 18,
};

#define SF_OSX_TAG(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)

typedef struct {
    uint32_t tag;                  /* the feature's four characters */
    int32_t list, gx, gy, cat, id; /* the item it belongs to; list SF_OSX_FREE for none */
    uint32_t len;
    uint8_t *data;
} sf_osx_entry;

typedef struct {
    uint32_t ssv_hash; /* of the .Ssv the file was written with */
    int rewritten;     /* sf_osx_check: the .Ssv was written since by something else (the original) */
    int n;
    sf_osx_entry *e;
} sf_osx;

/* FNV-1a 32. */
uint32_t sf_osx_hash(const void *p, size_t n);

/* "Save/0000.Ssv" -> "Save/0000.osx" (the extension replaced, or added). Returns 0, -1 if it does not fit. */
int sf_osx_path(char *out, size_t n, const char *ssv_path);

/* Reads a sidecar into an empty `o`. 0 = read, 1 = no file, -1 = unreadable or corrupt (a warning
 * on stderr). `o` holds no entries unless 0. */
int sf_osx_load(sf_osx *o, const char *path);

/* Drops what no longer fits the save `s` just loaded from a file whose bytes hash to `ssv_hash`: when
 * the hash differs (something else wrote the slot) every entry tied to an item whose list holds no
 * record of its cat and id at its cell. Warns on stderr. Returns the number dropped. */
int sf_osx_check(sf_osx *o, const sf_ssv *s, uint32_t ssv_hash);

/* sf_osx_load + sf_osx_check for the sidecar of `ssv_path`, `s` being what was loaded from it. */
int sf_osx_load_for(sf_osx *o, const char *ssv_path, const sf_ssv *s);

/* Appends an entry (data copied). Returns 0, -1 out of memory. */
int sf_osx_put(sf_osx *o, uint32_t tag, int32_t list, int32_t gx, int32_t gy, int32_t cat, int32_t id,
               const void *data, uint32_t len);
/* Removes every entry of `tag` (a feature rewrites its own entries before a save). */
void sf_osx_remove_tag(sf_osx *o, uint32_t tag);

/* Writes `o` (through "<path>.tmp" and a rename) with o->ssv_hash. Returns 0, -1 on error. */
int sf_osx_save(const sf_osx *o, const char *path);

/* Call right after the .Ssv at `ssv_path` was written: with entries, writes the sidecar tied to that
 * file's bytes; with none, removes a sidecar left from before; with none and no file, touches nothing.
 * Returns 0, -1 on error. */
int sf_osx_save_for(const sf_osx *o, const char *ssv_path);

void sf_osx_free(sf_osx *o);

#endif
