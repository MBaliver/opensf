/* Placed object layer of a map (.Obl, "RPGSCRN_OBJv000" / "RPGSCRN_OBJv001").
 *
 * Holds static map objects (trees, rocks, buildings, invisible blockers) with
 * world-space coordinates, .Lst pattern slot/index, flags, RGB tinting, and a
 * world-space bounding rect used for depth sorting and collision judgement. */
#ifndef SF_OBL_H
#define SF_OBL_H

#include <stdint.h>

enum {
    SF_OBJ_JUDGE    = 0x0001, /* participates in object collision/judgement */
    SF_OBJ_PASSABLE = 0x0002, /* conditional judgement flag */
    SF_OBJ_SHADOW   = 0x0008, /* draw matching pattern from slot + 1 (.Sdw) */
    SF_OBJ_LAYER3   = 0x0020, /* bottom-most underlay layer */
    SF_OBJ_LAYER2   = 0x0080, /* underlay layer 2 */
    SF_OBJ_LAYER1   = 0x0100, /* underlay layer 1 */
    SF_OBJ_NOFADE   = 0x2000, /* do not fade when occluding player */
};

typedef struct {
    int32_t x, y;      /* position in world units */
    int16_t slot;      /* .Lst slot (-1 = none / invisible judgement box) */
    int32_t pattern;   /* pattern index in slots[slot]: 16 bits, unsigned (0xFFFF = a missing pattern, nothing drawn) */
    int16_t palette;   /* palette override (-1 = pattern default) */
    int16_t trans;     /* opacity per mille (1000 = opaque) */
    uint16_t flags;    /* SF_OBJ_* status bits */
    int16_t height;    /* elevation in world units */
    int16_t tint[3];   /* R, G, B strength per mille (1000 = normal) */
    int32_t rect[4];   /* world-space sort/judgement rect relative to (x, y): l, t, r, b */
} sf_obj;

typedef struct {
    int version;
    int count;
    sf_obj *objs;
} sf_obl;

/* Parses a whole .Obl buffer. Returns bytes consumed, or -1 on error. */
int sf_obl_parse(sf_obl *o, const uint8_t *data, long len);
/* Loads and parses a .Obl file. Returns 0 on success, -1 on error. */
int sf_obl_load(sf_obl *o, const char *path);
void sf_obl_free(sf_obl *o);

/* Converts world coordinates to map pixel coordinates. */
void sf_obl_world_to_pixel(int32_t wx, int32_t wy, int *px, int *py);
/* Converts map pixel coordinates to world coordinates. */
void sf_obl_pixel_to_world(int px, int py, int32_t *wx, int32_t *wy);
/* The facing octant of a raw WORLD delta (0x413ec0): atan2(-dy, dx) in tenths of a degree, 45-degree
 * sectors centred on 0, 45, ... 315 degrees give 1, 2, 3, 4, 5, 6, 7, 0 (world +x = 1, +x -y = 2,
 * -y = 3, -x -y = 4, -x = 5, -x +y = 6, +y = 7, +x +y = 0; on screen 1 = SE, 3 = NE, 5 = NW, 7 = SW).
 * A zero delta gives 1. */
int sf_world_dir8(int32_t dx, int32_t dy);
/* Converts world elevation (height) to vertical pixel offset. */
int sf_obl_height_offset(int16_t height);

#endif
