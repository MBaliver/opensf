#include "caf.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

int sf_caf_parse(sf_caf *c, const uint8_t *data, long len) {
    sf_rd r;
    memset(c, 0, sizeof *c);
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "CHRAnimation", 12)) return -1;
    char digits[4] = { (char)magic[12], (char)magic[13], (char)magic[14], 0 };
    c->version = atoi(digits); /* the engine reads the three digits with atoi */

    c->nanims = sf_rd_i32(&r);
    if (r.err || c->nanims < 0 || c->nanims > 100000) return -1;
    c->anims = calloc((size_t)c->nanims + 1, sizeof *c->anims);

    for (int a = 0; a < c->nanims; a++) {
        sf_caf_anim *an = &c->anims[a];
        an->status = sf_rd_i16(&r);
        for (int ch = 0; ch < SF_CAF_CHARTS; ch++) {
            sf_caf_chart *chart = &an->charts[ch];
            chart->nlayers = sf_rd_i32(&r);
            if (r.err || chart->nlayers < 0 || chart->nlayers > 4096) goto fail;
            chart->frames = sf_rd_i16(&r);
            chart->layers = calloc((size_t)chart->nlayers + 1, sizeof *chart->layers);
            for (int l = 0; l < chart->nlayers; l++) {
                sf_caf_layer *ly = &chart->layers[l];
                ly->ncells = sf_rd_i32(&r);
                if (r.err || ly->ncells < 0 || ly->ncells > 65536) goto fail;
                ly->cells = calloc((size_t)ly->ncells + 1, sizeof *ly->cells);
                for (int k = 0; k < ly->ncells; k++) {
                    sf_caf_cell *cell = &ly->cells[k];
                    cell->status = sf_rd_i16(&r);
                    cell->trans = sf_rd_i16(&r);
                    cell->object = c->version < 2 ? sf_rd_i16(&r) : sf_rd_i32(&r);
                    cell->priority = sf_rd_i16(&r);
                }
            }
            if (r.err) goto fail;
        }
    }
    if (c->version != 0) {
        c->extra[0] = sf_rd_i32(&r);
        c->extra[1] = sf_rd_i32(&r);
        if (r.err) goto fail;
    }
    return (int)r.pos;

fail:
    sf_caf_free(c);
    return -1;
}

int sf_caf_load(sf_caf *c, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_caf_parse(c, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

void sf_caf_free(sf_caf *c) {
    if (c->anims)
        for (int a = 0; a < c->nanims; a++)
            for (int ch = 0; ch < SF_CAF_CHARTS; ch++) {
                sf_caf_chart *chart = &c->anims[a].charts[ch];
                if (chart->layers)
                    for (int l = 0; l < chart->nlayers; l++) free(chart->layers[l].cells);
                free(chart->layers);
            }
    free(c->anims);
    memset(c, 0, sizeof *c);
}
