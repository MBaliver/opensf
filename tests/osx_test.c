/* Unit test of the save sidecar (src/core/osx.c): round trip, the tie to the .Ssv and to items, a save
 * the original rewrote, a corrupt or missing file. Writes its files in the working directory. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "osx.h"
#include "ssv_write.h"

static int g_fail, g_run;
#define CHECK(c) do { g_run++; if (!(c)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const char *SSV = "osx_test.Ssv", *SIDE = "osx_test.osx";
static const uint32_t STCK = SF_OSX_TAG('S', 'T', 'C', 'K'), WALT = SF_OSX_TAG('W', 'A', 'L', 'T');

static void bag_add(sf_ssv *s, int cat, int id, int gx, int gy) {
    sf_ssv_list *l = &s->lists[0];
    l->items = realloc(l->items, (size_t)(l->count + 1) * sizeof *l->items);
    l->items[l->count++] = (sf_ssv_item){ cat, id, 1, gx, gy, 0, calloc(1, 1) };
}

static int exists(const char *p) {
    FILE *f = fopen(p, "rb");
    if (f) fclose(f);
    return f != NULL;
}

int main(void) {
    char path[64];
    CHECK(sf_osx_path(path, sizeof path, "Save/0000.Ssv") == 0 && !strcmp(path, "Save/0000.osx"));
    CHECK(sf_osx_path(path, sizeof path, "a.b/opensf") == 0 && !strcmp(path, "a.b/opensf.osx"));
    CHECK(sf_osx_path(path, 8, "Save/0000.Ssv") == -1);

    remove(SSV); remove(SIDE);
    sf_ssv s;
    CHECK(sf_ssv_new(&s, "Test") == 0);
    bag_add(&s, 3, 0, 0, 0);        /* an HP potion at (0,0) */
    bag_add(&s, 3, 10000000, 1, 0); /* an MP potion at (1,0) */
    CHECK(sf_ssv_save(&s, SSV) == 0);

    /* nothing to keep: nothing written */
    sf_osx o = { 0 };
    CHECK(sf_osx_save_for(&o, SSV) == 0 && !exists(SIDE));
    CHECK(sf_osx_load(&o, SIDE) == 1 && o.n == 0);

    const uint8_t five[4] = { 5, 0, 0, 0 }, gold[4] = { 0x40, 0x9c, 0, 0 };
    CHECK(sf_osx_put(&o, STCK, SF_OSX_BAG, 0, 0, 3, 0, five, 4) == 0);
    CHECK(sf_osx_put(&o, STCK, SF_OSX_BAG, 1, 0, 3, 10000000, five, 4) == 0);
    CHECK(sf_osx_put(&o, WALT, SF_OSX_FREE, 0, 0, 0, 0, gold, 4) == 0);
    CHECK(sf_osx_put(&o, SF_OSX_TAG('Z', 'Z', 'Z', 'Z'), SF_OSX_FREE, 0, 0, 0, 0, NULL, 0) == 0);
    CHECK(sf_osx_save_for(&o, SSV) == 0 && exists(SIDE));
    sf_osx_free(&o);

    /* the same save: everything back as it was */
    CHECK(sf_osx_load_for(&o, SSV, &s) == 0);
    CHECK(o.n == 4 && !o.rewritten);
    CHECK(o.n == 4 && o.e[0].tag == STCK && o.e[0].list == SF_OSX_BAG && o.e[0].cat == 3 && o.e[0].id == 0 &&
          o.e[0].len == 4 && !memcmp(o.e[0].data, five, 4));
    CHECK(o.n == 4 && o.e[2].tag == WALT && o.e[2].list == SF_OSX_FREE && !memcmp(o.e[2].data, gold, 4));
    CHECK(o.n == 4 && o.e[3].len == 0); /* an unknown tag is kept */
    sf_osx_remove_tag(&o, STCK);
    CHECK(o.n == 2 && o.e[0].tag == WALT);
    sf_osx_free(&o);

    /* the slot rewritten by another program, the items untouched: the anchors still fit, nothing dropped */
    s.stats[SF_SSV_LEVEL] += 1;
    CHECK(sf_ssv_save(&s, SSV) == 0);
    CHECK(sf_osx_load_for(&o, SSV, &s) == 0 && o.n == 4 && o.rewritten);
    sf_osx_free(&o);
    /* the original played it: the MP potion is gone, the HP potion moved to (0,1) */
    s.lists[0].items[0].gy = 1;
    s.lists[0].count = 1;
    CHECK(sf_ssv_save(&s, SSV) == 0);
    s.lists[0].count = 2;
    sf_ssv freshly;
    CHECK(sf_ssv_load(&freshly, SSV) == 0);
    CHECK(sf_osx_load_for(&o, SSV, &freshly) == 2); /* both potion entries dropped */
    CHECK(o.n == 2 && o.e[0].tag == WALT && o.e[1].len == 0);
    sf_ssv_free(&freshly);
    /* the next save ties what is left to the new file */
    CHECK(sf_osx_save_for(&o, SSV) == 0);
    sf_osx_free(&o);
    CHECK(sf_ssv_load(&freshly, SSV) == 0);
    CHECK(sf_osx_load_for(&o, SSV, &freshly) == 0 && o.n == 2);
    sf_ssv_free(&freshly);

    /* everything removed: the next save removes the file */
    sf_osx_remove_tag(&o, WALT);
    sf_osx_remove_tag(&o, SF_OSX_TAG('Z', 'Z', 'Z', 'Z'));
    CHECK(o.n == 0 && sf_osx_save_for(&o, SSV) == 0 && !exists(SIDE));

    /* corrupt files count as empty */
    CHECK(sf_osx_put(&o, WALT, SF_OSX_FREE, 0, 0, 0, 0, gold, 4) == 0);
    CHECK(sf_osx_save_for(&o, SSV) == 0);
    sf_osx_free(&o);
    long len;
    uint8_t *b = sf_read_file(SIDE, &len);
    CHECK(b && len == 52);
    for (long cut = 0; b && cut < len; cut += 7) { /* truncated */
        FILE *f = fopen(SIDE, "wb");
        fwrite(b, 1, (size_t)cut, f);
        fclose(f);
        CHECK(sf_osx_load(&o, SIDE) == -1 && o.n == 0);
    }
    for (long i = 0; b && i < len; i += 5) { /* one byte changed */
        b[i] ^= 0x20;
        FILE *f = fopen(SIDE, "wb");
        fwrite(b, 1, (size_t)len, f);
        fclose(f);
        CHECK(sf_osx_load(&o, SIDE) == -1 && o.n == 0);
        b[i] ^= 0x20;
    }
    { /* a well-formed file with a huge count: refused before any allocation */
        uint8_t big[20] = { 'O', 'S', 'X', 0x1a, 1, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0x7f };
        uint32_t h = sf_osx_hash(big, 16);
        for (int k = 0; k < 4; k++) big[16 + k] = (uint8_t)(h >> (8 * k));
        FILE *f = fopen(SIDE, "wb");
        fwrite(big, 1, sizeof big, f);
        fclose(f);
        CHECK(sf_osx_load(&o, SIDE) == -1 && o.n == 0);
    }
    CHECK(sf_osx_load_for(&o, SSV, &s) == 0 && o.n == 0);
    free(b);

    sf_ssv_free(&s);
    remove(SSV); remove(SIDE);
    printf("osx_test: %d checks, %d failed\n", g_run, g_fail);
    return g_fail != 0;
}
