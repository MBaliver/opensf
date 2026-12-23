/* Software compositing of patterns into a 32-bit framebuffer. */
#ifndef SF_BLIT_H
#define SF_BLIT_H

#include <stdint.h>

#include "caf.h"
#include "map.h"
#include "upd.h"

/* The engine's translucent blend of one channel, `L` per mille of the source: two truncating
 * divisions added (RKC_DIB 7.2). Not `d + (s - d) * L / 1000`, which differs by one in 1/3 of cases. */
static inline int sf_blend_ch(int d, int s, int L) {
    return d * (1000 - L) / 1000 + s * L / 1000;
}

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

/* The engine's "no colour key" draw (packet flag 1, 59 of the exe's calls use it with flag 4
 * clear): palette index 0 is a colour like any other and is painted, tinted and blended like
 * the rest. Window and HUD plates are drawn this way. */
void sf_draw_pattern_nokey(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                           int palette, int alpha, const int16_t tint[3]);

/* The engine's general pattern draw: any combination of the packet flags below, and the packet's
 * scale per mille on each axis (1000 = none; entry scales in the file apply too). Scaled parts are
 * sampled nearest-neighbour from the top-left, `src = (dx - x) * sw / w`, and only 8-bit parts can
 * be scaled (1-bit and 4-bit parts draw nothing, as in the original). */
enum {
    SF_PAT_NOKEY = 1, /* packet flag 1: palette index 0 is painted */
    SF_PAT_ADD = 2,   /* flag 2: added to the screen */
    SF_PAT_GREY = 4,  /* flag 0x2000 */
};
void sf_draw_pattern_ex(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                        int palette, int alpha, const int16_t tint[3], int flags,
                        int scale_x, int scale_y);

/* Same, with per-channel RGB strength `tint` per mille (NULL or
 * {1000,1000,1000} = unchanged). */
void sf_draw_pattern_tinted(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                            int palette, int alpha, const int16_t tint[3]);

/* The original's two drawing options, both on by default. Shadows: black at level 500 when
 * translucent, 1000 otherwise (the screen's shadow flag; a shadow cell's own opacity and the tint
 * of the sprite are not passed on, RKC_RPGSCRN OBJECT::SetPacket). Occluders: map objects in
 * front of the player fade to 50%. */
void sf_blit_options(int shadow_trans, int fade_occluders);

/* Same, added to what is there instead of blended (the engine's transfer for
 * status bit 16); `alpha` scales what is added. */
void sf_draw_pattern_add(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                         int palette, int alpha, const int16_t tint[3]);

/* Cell status bits seen in .Caf files. A cell's `trans` is its opacity per
 * mille whatever the bits. */
enum {
    SF_CELL_SHADOW = 8,   /* object indexes the shadow file */
    SF_CELL_ADD = 16,     /* added to the screen (glows, fire, magic); black adds nothing */
    SF_CELL_EVENT = 64,   /* layer 0: the blow lands on this frame */
};

/* The frame the engine really draws (RKC_RPGSCRN `SetObject` / `SetPacket`): when the animation's
 * status bit 0 is set and the facing's frame count is not 0, `frame % count`; otherwise `frame` as
 * it is (a frame past a layer's cells draws that layer as nothing, no clamp). Every sf_draw_caf_*
 * call applies it, so callers may pass a free-running counter for a looping animation. */
int sf_caf_wrap_frame(const sf_caf *caf, int anim, int dir, int frame);

/* Number of frames of one chart (its longest layer). */
int sf_caf_chart_length(const sf_caf_chart *chart);

/* Draws frame `frame` of animation `anim`, facing chart `dir`, anchored at
 * (ax, ay). `shadow` may be NULL. Shadow layers go first, then the others in
 * descending priority. */
void sf_draw_caf_frame(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                       const sf_upd *shadow, int anim, int dir, int frame, int ax, int ay);

/* Same, with layer bitmask (`layer_mask == 0` draws all layers; bit `l` enables
 * layer `l`) and pass selection (`shadow_pass`: 1 = shadows only, 0 = sprites
 * only, -1 = both). */
void sf_draw_caf_frame_masked(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                              const sf_upd *shadow, int anim, int dir, int frame,
                              int ax, int ay, uint32_t layer_mask, int shadow_pass);
/* Same, with the sprite layers tinted (tint as in sf_draw_pattern_tinted). */
void sf_draw_caf_frame_tinted(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                              const sf_upd *shadow, int anim, int dir, int frame,
                              int ax, int ay, uint32_t layer_mask, int shadow_pass,
                              const int16_t tint[3]);
/* Same, with a tint of its own for each of the first `nlayer_tint` layers
 * (NULL = none), multiplied by `tint`: the engine's per-layer strength lists. */
void sf_draw_caf_frame_layers(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                              const sf_upd *shadow, int anim, int dir, int frame,
                              int ax, int ay, uint32_t layer_mask, int shadow_pass,
                              const int16_t tint[3], const int16_t (*layer_tint)[3],
                              int nlayer_tint);
/* Same, with drawing flags. */
enum {
    SF_DRAW_GREY = 1, /* every colour turned to its brightest channel: the engine's
                         status 0x4000 (transfer 0x2000), a petrified body */
    SF_DRAW_ADD = 8,  /* every layer added to the screen: the object's status bit 0x10 */
    SF_DRAW_NORMAL_ONLY = 2, /* only cells without an underlay bit (status & 0x1a0 == 0) */
    SF_DRAW_CLASS_SHIFT = 4, /* (class << 4) | flags: only the cells of underlay class 1..3 */
};

/* Underlay bits of a cell's status (RKC_RPGSCRN layer class, `dll-rpgscrn-function.md` section 6):
 * class 3 if 0x20, else 2 if 0x80, else 1 if 0x100, else 0. Classes 1..3 are drawn in the pass
 * below the standing objects, class 3 first. */
int sf_cell_class(int status);
void sf_draw_caf_frame_fx(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                          const sf_upd *shadow, int anim, int dir, int frame,
                          int ax, int ay, uint32_t layer_mask, int shadow_pass,
                          const int16_t tint[3], const int16_t (*layer_tint)[3],
                          int nlayer_tint, int flags, int alpha);

typedef struct {
    int32_t x, y;          /* world position */
    int32_t dx, dy;        /* where it is drawn relative to (x, y): (-+10, +-10) for a body, whose screen object has that one
                            * position: the sort, the view test and the see-through box use it too */
    int32_t rect[4];       /* world sort rect relative to (x, y) */
    const sf_caf *caf;     /* NULL = draw static pattern `frame` from sprites/shadow */
    const sf_upd *sprites;
    const sf_upd *shadow;
    int anim, dir, frame;
    uint32_t layer_mask;   /* 0 = all layers */
    int is_player;         /* 1: a player, the first one is the local one (what occludes it fades to 50%); 2: an aura with the local player's number */
    int fadeable;          /* a class-0 scenario object, or an option object in its last tick (0x4032c0): fades to 50 % in front of the player */
    int ground_item;       /* an item lying on the ground (g_sort_props) */
    int floor;             /* if non-zero, wholly drawn under the standing objects, in this underlay class (1..3) */
    int nopick;            /* not in the mouse's pick list (scenery whose MEAN flag is 0, missiles and effects) */
    const int16_t *tint;   /* per-channel RGB strength per mille, NULL = unchanged */
    const int16_t (*layer_tint)[3]; /* the same per layer, NULL = none */
    int nlayer_tint;
    int add;               /* static pattern only: added to the screen (status bit 16) */
    int height;            /* drawn height * 10 / 100 px higher (sprites only; shadows stay on ground) */
    int grey;              /* animated only: drawn petrified (SF_DRAW_GREY) */
    int alpha;             /* opacity per mille, 0 = 1000 (a fading corpse; the miss text's fade) */
} sf_actor;

/* The engine's mouse pick on one object (RKC_RPGSCRN `SetDisplayObject` pick form 0x10006350,
 * `CheckDisplayObject` 0x100050f0): does any body part of `a` (not its shadow) have a non-transparent
 * pixel (bitmap index 0 is transparent; the palette is not looked at) inside the screen box
 * [x0..x1] x [y0..y1], both edges included? The map pixel (cam_x, cam_y) is at the screen's
 * top-left. An object whose pattern has no build rect is never picked. */
int sf_actor_pick(const sf_actor *a, int cam_x, int cam_y, int x0, int y0, int x1, int y1);
/* 0 = no pixel in the box, 1 = one, 2 = and the layer the engine keeps for it also has one at (mx, my). */
int sf_actor_pick_at(const sf_actor *a, int cam_x, int cam_y, int x0, int y0, int x1, int y1, int mx, int my);

/* The draw order of n actors by themselves (SortDisplayObject over a list that holds only them):
 * order[] gets their indices, the one behind first. */
void sf_actor_order(const sf_actor *actors, int n, int *order);

/* Draws the ground chips of `map` with map pixel (cam_x, cam_y) at the
 * surface's top-left. */
void sf_draw_ground(sf_surface *dst, const sf_map *map, int cam_x, int cam_y);

/* Draws the map's placed objects (.Obl) and their shadows into `dst` with
 * map pixel (cam_x, cam_y) at the surface's top-left. */
void sf_draw_objects(sf_surface *dst, const sf_map *map, int cam_x, int cam_y);

/* OpenSF: 1 = bodies crowded into each other still sort behind the walls they are behind (blit.c); 0 = the engine's order. */
extern int g_sort_crowd;

/* OpenSF: 1 = an item behind a gate's winch is drawn behind it (blit.c); 0 = the engine's order. */
extern int g_sort_props;

/* Runs job(arg, y0, y1) over rows 0..h-1 in pieces, on several threads if it likes; returns when all are done. */
typedef void (*sf_par_fn)(int h, void (*job)(void *arg, int y0, int y1), void *arg);

/* Draws ground, map objects (.Obl), and dynamic actors depth-sorted together. ground: 0 leaves what dst
 * holds under them. par: NULL draws it in one go. */
void sf_draw_scene(sf_surface *dst, const sf_map *map, const sf_actor *actors, int nactors,
                   int cam_x, int cam_y, int ground, sf_par_fn par);

/* OpenSF: puts placed objects in drawing order once (sf_draw_scene does it every frame), and draws a map's ground
 * and its objects so ordered: the land around the current map in a zoomed-out view. */
void sf_sort_objects(sf_obj *objs, int n);
void sf_draw_backdrop(sf_surface *dst, const sf_map *land, int cam_x, int cam_y, sf_par_fn par);

/* OpenSF: the land (or NULL), the map and the actors reduced n = 4 or 8 times (each pixel the mean of its block) onto
 * dst; cam_x and cam_y are multiples of n. What did not change since the last call is kept: sf_zoomed_reset must
 * be called when a map is loaded or freed. par runs over tiles here, not rows. Returns -1 without memory. */
int sf_draw_zoomed(sf_surface *dst, int n, const sf_map *map, const sf_map *land, const sf_actor *actors, int nactors,
                   int cam_x, int cam_y, sf_par_fn par);
void sf_zoomed_reset(void);

#endif
