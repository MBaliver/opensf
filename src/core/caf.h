/* Character animation tables (.Caf, "CHRAnimation").
 *
 * A file holds a list of animations (walk, attack, ...). Each animation has
 * SF_CAF_CHARTS charts (one per facing, plus one), and a chart has one or more
 * layers ("cell blocks"), each a sequence of cells that point at frames in
 * the matching pattern file. */
#ifndef SF_CAF_H
#define SF_CAF_H

#include <stdint.h>

#define SF_CAF_CHARTS 9

typedef struct {
    int16_t status;    /* unknown */
    int16_t trans;     /* opacity per mille (how much is added, for SF_CELL_ADD cells) */
    int32_t object;    /* pattern index in the .Njp/.Sdw */
    int16_t priority;  /* draw order among layers */
} sf_caf_cell;

typedef struct {
    int ncells;
    sf_caf_cell *cells;
} sf_caf_layer;

typedef struct {
    int nlayers;
    int16_t frames;    /* "max frame count" */
    sf_caf_layer *layers;
} sf_caf_chart;

typedef struct {
    int16_t status;
    sf_caf_chart charts[SF_CAF_CHARTS];
} sf_caf_anim;

typedef struct {
    int version;
    int nanims;
    sf_caf_anim *anims;
    int32_t extra[2];  /* trailer (version > 0), meaning unknown */
} sf_caf;

/* Returns the number of bytes consumed, or -1 on error. */
int sf_caf_parse(sf_caf *c, const uint8_t *data, long len);
/* Returns 0 on success, -1 on error. */
int sf_caf_load(sf_caf *c, const char *path);
void sf_caf_free(sf_caf *c);

#endif
