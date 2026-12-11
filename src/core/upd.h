/* Sprite pattern files: UnitePatData, NJudgeUniPat (.Njp/.njp), ShadowLowPat (.Sdw/.sdw).
 *
 * A file holds a pool of "parts" (small paletted bitmaps) and a list of
 * "patterns" (frames). A pattern is a list of entries, each placing one part
 * at an offset. Palettes are shared by the whole file. */
#ifndef SF_UPD_H
#define SF_UPD_H

#include <stdint.h>

enum sf_upd_kind { SF_UPD_UNITE = 1, SF_UPD_JUDGE = 2, SF_UPD_SHADOW = 4 };

typedef struct {
    int bpp;          /* 1 (shadow mask), 4 or 8 */
    int w, h;
    int stride;       /* bytes per row, 4-byte aligned */
    uint8_t *pixels;  /* stride * h bytes, NULL if empty */
} sf_part;

typedef struct {
    int32_t a;        /* flags: bit 30 / 31 mirror the part in x / y (8-bit parts; 0 in every shipped file) */
    int32_t part;     /* index into parts, -1 if none */
    int32_t x, y;
    int32_t b;        /* palette offset (added to the index, mod 256) */
    int32_t c, d;     /* x and y scale per mille (1000 = none) */
} sf_entry;

typedef struct {
    int nentries;
    sf_entry *entries;
    int32_t rect[4];  /* build rect */
    int32_t palette;  /* default palette (version > 0) */
    uint8_t *unite;   /* 0xA8 extra bytes, UnitePatData only */
    char *name;       /* version > 1, may be NULL */
} sf_pattern;

typedef struct {
    int kind;
    int version;
    int nparts;
    sf_part *parts;
    int npatterns;
    sf_pattern *patterns;
    int npalettes;
    uint8_t (*palettes)[256][4]; /* RGBA, A = 255 */
} sf_upd;

/* Parses a whole file held in memory. Returns 0 on success, -1 on error. */
int sf_upd_parse(sf_upd *u, const uint8_t *data, long len);
int sf_upd_load(sf_upd *u, const char *path);
void sf_upd_free(sf_upd *u);

/* Pixel value of a part, already unpacked (palette index, or 0/1 for masks). */
int sf_part_pixel(const sf_part *p, int x, int y);

#endif
