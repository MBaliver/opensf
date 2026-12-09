/* Software compositing of patterns into a 32-bit framebuffer. */
#ifndef SF_BLIT_H
#define SF_BLIT_H

#include <stdint.h>

#include "upd.h"

typedef struct {
    uint32_t *px;  /* 0xAARRGGBB */
    int w, h;
    int pitch;     /* in pixels */
} sf_surface;

/* Draws pattern `index` with its anchor at (ax, ay). palette < 0 uses the
 * pattern's own default. Index 0 is transparent. Shadow (1bpp) patterns are
 * drawn as a 50% darkening. */
void sf_draw_pattern(sf_surface *dst, const sf_upd *u, int index, int ax, int ay, int palette);

#endif
