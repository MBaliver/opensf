/* Software compositing of patterns into a 32-bit framebuffer. */
#ifndef SF_BLIT_H
#define SF_BLIT_H

#include <stdint.h>

#include "caf.h"
#include "map.h"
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

/* Same, blended at `alpha` per mille (1000 = opaque). */
void sf_draw_pattern_alpha(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                           int palette, int alpha);

/* Cell status bits seen in .Caf files. */
enum {
    SF_CELL_SHADOW = 8,   /* object indexes the shadow file */
    SF_CELL_BLEND = 16,   /* drawn translucent, `trans` = opacity per mille */
    SF_CELL_EVENT = 64,   /* marks a frame (guess: hit / sound cue) */
};

/* Number of frames of one chart (its longest layer). */
int sf_caf_chart_length(const sf_caf_chart *chart);

/* Draws frame `frame` of animation `anim`, facing chart `dir`, anchored at
 * (ax, ay). `shadow` may be NULL. Shadow layers go first, then the others in
 * ascending priority. */
void sf_draw_caf_frame(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                       const sf_upd *shadow, int anim, int dir, int frame, int ax, int ay);

/* Draws the ground chips of `map` with map pixel (cam_x, cam_y) at the
 * surface's top-left. */
void sf_draw_ground(sf_surface *dst, const sf_map *map, int cam_x, int cam_y);

#endif
