/* sfinfo: print what a ShadowFlare pattern file holds.
 * Usage: sfinfo [-v] file...   (-v also lists every pattern's entries) */
#include <stdio.h>
#include <string.h>

#include "upd.h"

int main(int argc, char **argv) {
    int verbose = 0, bad = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) { verbose = 1; continue; }
        sf_upd u;
        if (sf_upd_load(&u, argv[i])) {
            printf("FAIL %s\n", argv[i]);
            bad++;
            continue;
        }
        int b1 = 0, b4 = 0, b8 = 0;
        for (int k = 0; k < u.nparts; k++) {
            if (u.parts[k].bpp == 1) b1++;
            else if (u.parts[k].bpp == 4) b4++;
            else b8++;
        }
        printf("ok   %s kind=%d v%d parts=%d (1bpp %d, 4bpp %d, 8bpp %d) patterns=%d palettes=%d\n",
               argv[i], u.kind, u.version, u.nparts, b1, b4, b8, u.npatterns, u.npalettes);
        if (verbose) {
            for (int k = 0; k < u.npatterns; k++) {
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
        }
        sf_upd_free(&u);
    }
    return bad ? 1 : 0;
}
