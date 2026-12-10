/* SFlare.Cfg: the original game's settings, 16 little-endian i32 (64 bytes).
 * The checks follow the engine's reader: an out-of-range flag reads as 1, a
 * bad click range as 2, and a click priority that is not a permutation of
 * 0..4 (or a short file) makes the whole file rejected. */
#ifndef SF_SFCFG_H
#define SF_SFCFG_H
#include <stdint.h>

enum { SF_SFCFG_SIZE = 64 };

typedef struct {
    int32_t windowed;        /* 1 = window, 0 = full screen */
    int32_t shadow_trans;    /* shadows drawn translucent */
    int32_t fade_occluders;  /* objects in front of the player turn translucent */
    int32_t opt_unknown1;    /* an options checkbox with no other use found */
    int32_t hud_layout;      /* moves the bottom bar's hot spots by 20 px (meaning guessed) */
    int32_t click_scheme;    /* 1: L-click attacks, SHIFT+L-click casts; forced to 1 on load */
    int32_t opt_unknown2;    /* the options checkbox tied to saving on exit (guess) */
    int32_t click_range;     /* 0 MAX., 1 LARGE, 2 NORMAL, 3 SMALL, 4 MINI */
    int32_t opt_unknown3;    /* an options checkbox with no other use found */
    int32_t click_priority[5]; /* order of 0 ENEMY, 1 OBJECT, 2 ITEM, 3 PEOPLE, 4 COMPANION */
    int32_t sfx_volume;      /* DirectSound attenuation, 1/100 dB: -10000 .. 0 */
    int32_t bgm_volume;
} sf_sfcfg;

/* Returns 0 on success, -1 when the engine would reject the file. */
int sf_sfcfg_parse(sf_sfcfg *c, const uint8_t *data, long len);
int sf_sfcfg_load(sf_sfcfg *c, const char *path);
/* Attenuation (1/100 dB) to a linear gain 0..1, as DirectSound applies it. */
float sf_sfcfg_gain(int32_t hundredths_db);

#endif
