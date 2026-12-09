/* sfinfo: print what a ShadowFlare data file holds.
 * Usage: sfinfo [-v] file...   (-v lists every frame / animation in detail)
 * Understands pattern files (.Njp, .Sdw) and animation tables (.Caf). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "caf.h"
#include "fs.h"
#include "upd.h"

static int info_upd(const char *path, const uint8_t *data, long len, int verbose) {
    sf_upd u;
    if (sf_upd_parse(&u, data, len)) return -1;
    int b1 = 0, b4 = 0, b8 = 0;
    for (int k = 0; k < u.nparts; k++) {
        if (u.parts[k].bpp == 1) b1++;
        else if (u.parts[k].bpp == 4) b4++;
        else b8++;
    }
    printf("ok   %s pattern kind=%d v%d parts=%d (1bpp %d, 4bpp %d, 8bpp %d) patterns=%d palettes=%d\n",
           path, u.kind, u.version, u.nparts, b1, b4, b8, u.npatterns, u.npalettes);
    for (int k = 0; verbose && k < u.npatterns; k++) {
        sf_pattern *p = &u.patterns[k];
        printf("  pat %d \"%s\" rect=(%d,%d,%d,%d) pal=%d n=%d\n", k, p->name ? p->name : "",
               p->rect[0], p->rect[1], p->rect[2], p->rect[3], p->palette, p->nentries);
        for (int e = 0; e < p->nentries; e++) {
            sf_entry *en = &p->entries[e];
            int part = en->part;
            printf("    a=%d part=%d (%dx%d %dbpp) at %d,%d  b=%d c=%d d=%d\n", en->a, part,
                   part >= 0 ? u.parts[part].w : 0, part >= 0 ? u.parts[part].h : 0,
                   part >= 0 ? u.parts[part].bpp : 0, en->x, en->y, en->b, en->c, en->d);
        }
    }
    sf_upd_free(&u);
    return 0;
}

static int info_caf(const char *path, const uint8_t *data, long len, int verbose) {
    sf_caf c;
    int used = sf_caf_parse(&c, data, len);
    if (used < 0) return -1;
    printf("ok   %s caf v%d anims=%d extra=(%d,%d)%s\n", path, c.version, c.nanims, c.extra[0],
           c.extra[1], used != len ? "  TRAILING BYTES" : "");
    for (int a = 0; verbose && a < c.nanims; a++) {
        printf("  anim %d status=%d\n", a, c.anims[a].status);
        for (int ch = 0; ch < SF_CAF_CHARTS; ch++) {
            sf_caf_chart *chart = &c.anims[a].charts[ch];
            printf("    chart %d frames=%d layers=%d\n", ch, chart->frames, chart->nlayers);
            for (int l = 0; l < chart->nlayers; l++) {
                sf_caf_layer *ly = &chart->layers[l];
                printf("      layer %d:", l);
                for (int k = 0; k < ly->ncells; k++) {
                    sf_caf_cell *cl = &ly->cells[k];
                    printf(" [s%d t%d o%d p%d]", cl->status, cl->trans, cl->object, cl->priority);
                }
                printf("\n");
            }
        }
    }
    sf_caf_free(&c);
    return 0;
}

int main(int argc, char **argv) {
    int verbose = 0, bad = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) { verbose = 1; continue; }
        long len;
        uint8_t *data = sf_read_file(argv[i], &len);
        int rc = -1;
        if (data && len >= 16) {
            if (!memcmp(data, "CHRAnimation", 12)) rc = info_caf(argv[i], data, len, verbose);
            else rc = info_upd(argv[i], data, len, verbose);
        }
        if (rc) { printf("FAIL %s\n", argv[i]); bad++; }
        free(data);
    }
    return bad ? 1 : 0;
}
