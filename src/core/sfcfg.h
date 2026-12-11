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
    int32_t darkness;        /* "Display Darkness": kept, but this build always draws it */
    int32_t hud_layout;      /* moves the bottom bar's hot spots by 20 px (meaning guessed) */
    int32_t click_scheme;    /* 1: L-click attacks, SHIFT+L-click casts; forced to 1 on load */
    int32_t save_image;      /* "Save Image at Game End": the picture of the load screen */
    int32_t click_range;     /* 0 MINI, 1 SMALL, 2 NORMAL, 3 LARGE, 4 MAX. */
    int32_t click_range_on;  /* the ON/OFF beside "Click Range"; nothing reads it */
    int32_t click_priority[5]; /* order of 0 ENEMY, 1 OBJECT, 2 ITEM, 3 PEOPLE, 4 COMPANION */
    int32_t sfx_volume;      /* DirectSound attenuation, 1/100 dB: -10000 .. 0 */
    int32_t bgm_volume;
} sf_sfcfg;

/* Returns 0 on success, -1 when the engine would reject the file. */
int sf_sfcfg_parse(sf_sfcfg *c, const uint8_t *data, long len);
int sf_sfcfg_load(sf_sfcfg *c, const char *path);
/* The writer the engine runs at exit (0x401d10): the sixteen i32, little endian, in the reader's
 * order; the click scheme is written as it is held (always 1), the volumes clamped to -10000..0. */
void sf_sfcfg_serialize(const sf_sfcfg *c, uint8_t out[SF_SFCFG_SIZE]);
/* Attenuation (1/100 dB) to a linear gain 0..1, as DirectSound applies it. */
float sf_sfcfg_gain(int32_t hundredths_db);

#endif
