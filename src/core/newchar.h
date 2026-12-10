/* New character initialization and Save/NNNN.Ssv creation.
 *
 * Clean-room portable C11 + libc implementation matching the original engine's
 * level-1 Novice setup: base statistics from Table.Tbd tables 900/901,
 * starter Leather Cloth and potions, WARP0 = 1, EXSTRG0/1 = 1, 5 mines,
 * companion 0 at level 1, and scenario 00000000 spawn 0. */
#ifndef SF_NEWCHAR_H
#define SF_NEWCHAR_H

#include <stddef.h>

#include "ibn.h"
#include "ssv.h"
#include "tbd.h"

enum {
    SF_NEWCHAR_MAX_NAME = 19, /* UI input box limit: (130 - 8) / 6 - 1 */
    SF_NEWCHAR_NSLOTS = 6,    /* Save/0000.Ssv .. Save/0005.Ssv */
};

/* Populates `out` as a brand-new level-1 Novice character of `sex` (1 male,
 * 0 female) named `name`. `tbd` is required for the starting stats (tables
 * 900/901); `ibn` supplies the starter Leather Cloth metadata (may be NULL for
 * default durability/price). Caller releases `out` via sf_ssv_free().
 * Returns 0 on success, -1 on invalid input, missing table, or OOM. */
int sf_newchar_build(sf_ssv *out, const char *name, int sex,
                     const sf_tbd *tbd, const sf_ibn *ibn);

/* Returns the lowest slot index 0..5 where <save_dir>/%04d.Ssv does not yet
 * exist, or -1 if all 6 slots are occupied (or save_dir is NULL). */
int sf_newchar_find_free_slot(const char *save_dir);

/* Builds a new character and writes it to `ssv_path`. Returns 0 on success,
 * -1 on error. */
int sf_newchar_write_file(const char *ssv_path, const char *name, int sex,
                          const sf_tbd *tbd, const sf_ibn *ibn);

#endif
