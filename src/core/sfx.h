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


/* ---- Which clip of Voice00.Voc a fight plays (ShadowFlare.exe, confirmed) ---- */

enum {
    SF_SFX_BLOW_LANDS = 6,   /* a blow that lands: the player's on a body, an enemy's on the player */
    SF_SFX_SHOT = 3,         /* the bowgun and the Hunter's volley, 6 ticks into the shot */
    SF_SFX_SWING_LIGHT = 1,  /* the weapon's swing: 1 under SF_SFX_HEAVY_WEIGHT, else 2 */
    SF_SFX_SWING_HEAVY = 2,
    SF_SFX_HEAVY_WEIGHT = 60,
    SF_SFX_ENEMY_CHARS = 25, /* rows of the enemy sound tables (Character/ENEMY/0000000n) */
    SF_SFX_CELL_BITS = 3,    /* cell status 0x400, 0x800, 0x1000 */
};

/* Clip of the grunt the player lets out on the frame of a weapon blow: the
 * three blows of the Warrior's chain (`step` 0..2) and a single blow (0)
 * have their own: 0x60, 0x61, 0x62 for a man, 0x63, 0x64, 0x65 for a woman. */
int sf_sfx_blow_grunt(int male, int step);

/* Clip of the weapon's swing, played 6 ticks into a blow (5 bare-handed,
 * every 8 ticks while the Warrior's spin goes on): 2 for a weapon of weight
 * 60 or more, else 1 (also with no weapon). */
int sf_sfx_weapon_swing(int has_weapon, int weight);

/* Clip an enemy of Character/ENEMY/<char_id> plays when its animation `anim`
 * (0 idle, 1 walk, 2 hurt, 3 dying, 4..6 melee, 7..9 spell) plays a frame whose
 * layer-0 cell carries status bit 0x400 (`bit` 0), 0x800 (1) or 0x1000 (2):
 * the enemy's own table, else a table every enemy shares that has only
 * clip 86 for the dying animation. -1 = silence. */
int sf_sfx_enemy_cell(int char_id, int anim, int bit);

/* Clip of an enemy's death cry, played as its dying animation starts;
 * -1 = none. */
int sf_sfx_enemy_death(int char_id);

#endif
