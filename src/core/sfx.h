/* When and on which copy a sound effect plays, as the original engine
 * decides it (ShadowFlare.exe's sound helper over RKC_DSOUND.dll).
 *
 * The original has no distance attenuation and no stereo pan: every effect
 * plays centred at the one effect volume. A sound tied to a place in the
 * world is either heard in full or not at all: it is dropped when its source
 * is more than SF_SFX_RANGE world units from the player (straight-line
 * distance, truncated to an integer) unless the caller marks it global.
 * A .Voc bank holds `extra + 1` copies of every clip; a new play takes the
 * first copy that is idle and is dropped when all of them are busy. */
#ifndef SF_SFX_H
#define SF_SFX_H

#include <stdint.h>

enum { SF_SFX_RANGE = 3000 };

/* Squared distance between (ax, ay) and (bx, by), without overflow. */
int64_t sf_sfx_dist2(int32_t ax, int32_t ay, int32_t bx, int32_t by);

/* 1 when a sound at (x, y) is heard by a listener at (lx, ly): the
 * truncated distance is at most SF_SFX_RANGE, or `global` is non-zero. */
int sf_sfx_audible(int32_t lx, int32_t ly, int32_t x, int32_t y, int global);

/* Copies of each clip a bank with header word `extra` holds (extra + 1;
 * 1 for a negative or zero value). */
int sf_sfx_copies(int32_t extra);

/* The copy a new play takes: the first of `n` whose busy[i] is 0, or -1
 * when every copy is playing (the play is dropped). */
int sf_sfx_pick_copy(const int *busy, int n);

#endif
