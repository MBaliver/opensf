/* Ground layer of a map (.Gnd, "RPGSCRN_GNDv000").
 *
 * A rectangular grid of chips (64x48 px in every shipped map). Each cell names
 * a pattern in one of the map's pattern files (see .Lst). After it comes a
 * second grid, the walkability ("area judge") map, which lives in a rotated,
 * diamond-shaped coordinate space. */
#ifndef SF_GND_H
#define SF_GND_H

#include <stdint.h>

typedef struct {
    uint16_t a;        /* unknown, mostly 0 */
    uint16_t file;     /* slot in the map's .Lst, 0xFFFF = empty */
    uint16_t pattern;  /* pattern index inside the file */
} sf_gnd_cell;

typedef struct {
    int w, h;              /* grid size in chips */
    int chip_w, chip_h;    /* chip size in pixels */
    int mag_x, mag_y;      /* "base magnification", percent */
    sf_gnd_cell *cells;    /* w*h, row-major */
    int judge_w, judge_h;  /* size of the walkability grid */
    int judge_x0, judge_y0; /* judge coords of judge[0] */
    uint16_t *judge;       /* judge_w*judge_h, NULL if absent */
} sf_gnd;

int sf_gnd_parse(sf_gnd *g, const uint8_t *data, long len);
int sf_gnd_load(sf_gnd *g, const char *path);
void sf_gnd_free(sf_gnd *g);

/* Judge diamond half-extents in pixels (24 x 16 in shipped maps). */
void sf_gnd_judge_base(const sf_gnd *g, int *bx, int *by);
/* Map pixel -> judge grid coordinates (not offset by judge_x0/y0). */
void sf_gnd_pixel_to_judge(const sf_gnd *g, int px, int py, int *jx, int *jy);

static inline const sf_gnd_cell *sf_gnd_at(const sf_gnd *g, int x, int y) {
    return (x < 0 || y < 0 || x >= g->w || y >= g->h) ? 0 : &g->cells[y * g->w + x];
}

#endif
