/* OpenSF extra "zoom_region": the outdoor maps of chapter 1 are pieces of one 19200 x 14400 land, cut from the same
 * ground and placed in the same coordinates, each with only its own part furnished. Zoomed out, the other pieces'
 * ground and scenery are drawn under the current map: a picture only (no people, enemies, items or collision). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "play.h"

enum { NPIECE = 6, GX = 150, GY = 150, REACH = 2 }; /* owner cells of 128 x 96 px; a piece owns REACH cells around its objects */
static const char *const PIECES[NPIECE] = { "f00_01", "f00_02", "f00_04", "f00_05", "f00_06", "f00_07" }; /* f00_03: no scenario uses it */

static struct {
    sf_map part[NPIECE];  /* kept for the program's life */
    int loaded;           /* 1 yes, -1 the pieces do not fit together */
    sf_map land;          /* what is drawn: slots of every piece in a row, pointers into part[] */
    int of;               /* the piece the land was put together for, -1 none */
} g_rg = { .of = -1 };

static int load_parts(const char *dir) {
    size_t slots = 0, objs = 0;
    for (int i = 0; i < NPIECE; i++) {
        sf_map *m = &g_rg.part[i];
        if (sf_map_load(m, dir, PIECES[i]) != 0 || !m->has_gnd || !m->has_obl) return -1;
        const sf_gnd *a = &g_rg.part[0].gnd, *b = &m->gnd;
        if (a->w != b->w || a->h != b->h || a->chip_w != b->chip_w || a->chip_h != b->chip_h) return -1;
        slots += (size_t)m->nslots;
        objs += (size_t)m->obl.count;
    }
    sf_map *l = &g_rg.land;
    l->gnd = g_rg.part[0].gnd;
    l->gnd.judge = NULL;
    l->gnd.cells = malloc((size_t)l->gnd.w * (size_t)l->gnd.h * sizeof *l->gnd.cells);
    l->slots = malloc(slots * sizeof *l->slots);
    l->obl.objs = malloc((objs ? objs : 1) * sizeof *l->obl.objs);
    if (!l->gnd.cells || !l->slots || !l->obl.objs) return -1;
    l->has_gnd = l->has_obl = 1;
    for (int i = 0; i < NPIECE; i++)
        for (int k = 0; k < g_rg.part[i].nslots; k++) l->slots[l->nslots++] = g_rg.part[i].slots[k];
    return 1;
}

static int owner_cell(const sf_obj *o, int *gx, int *gy) {
    int x, y;
    sf_obl_world_to_pixel(o->x, o->y, &x, &y);
    *gx = x / 128;
    *gy = y / 96;
    return x >= 0 && y >= 0 && *gx < GX && *gy < GY;
}

static int same_chip(const sf_map *a, const sf_gnd_cell *p, const sf_map *b, const sf_gnd_cell *q) {
    if ((int16_t)p->file < 0 || (int16_t)q->file < 0) return (int16_t)p->file < 0 && (int16_t)q->file < 0;
    if (p->pattern != q->pattern || p->file >= a->nslots || q->file >= b->nslots) return 0;
    const char *s = a->slot_names[p->file], *t = b->slot_names[q->file];
    return s && t && SDL_strcasecmp(s, t) == 0;
}

/* Whether piece `i` has this very object of piece `a` too (the pieces repeat each other's edges). */
static int has_same(int i, int a, const sf_obj *o) {
    const sf_map *m = &g_rg.part[i], *f = &g_rg.part[a];
    for (int k = 0; k < m->obl.count; k++) {
        const sf_obj *q = &m->obl.objs[k];
        if (q->x != o->x || q->y != o->y || q->pattern != o->pattern || q->slot < 0 || q->slot >= m->nslots || o->slot >= f->nslots) continue;
        const char *s = m->slot_names[q->slot], *t = f->slot_names[o->slot];
        if (s && t && SDL_strcasecmp(s, t) == 0) return 1;
    }
    return 0;
}

static void put_together(int me) {
    static int8_t own[GY][GX];
    int base[NPIECE], order[NPIECE] = { me };
    for (int i = 0, b = 0; i < NPIECE; b += g_rg.part[i++].nslots) base[i] = b;
    for (int i = 0, n = 1; i < NPIECE; i++)
        if (i != me) order[n++] = i;
    memset(own, -1, sizeof own);
    sf_map *l = &g_rg.land;
    l->obl.count = 0;
    for (int n = 0; n < NPIECE; n++) { /* the current map first, then the others take what is left */
        const int i = order[n];
        const sf_obl *ob = &g_rg.part[i].obl;
        static uint8_t mark[GY][GX];
        memset(mark, 0, sizeof mark);
        for (int k = 0; k < ob->count; k++) {
            int gx, gy;
            if (!owner_cell(&ob->objs[k], &gx, &gy)) continue;
            /* the road outside (f00_02) has the town's walls but not its houses: the town (piece 0) fills them in */
            if (own[gy][gx] >= 0 && (i != 0 || ob->objs[k].slot < 0 || has_same(me, 0, &ob->objs[k]))) continue;
            mark[gy][gx] = 1;
            if (i == me || ob->objs[k].slot < 0) continue; /* the current map draws its own */
            sf_obj *o = &l->obl.objs[l->obl.count++];
            *o = ob->objs[k];
            o->slot = (int16_t)(o->slot + base[i]);
        }
        for (int y = 0; y < GY; y++)
            for (int x = 0; x < GX; x++)
                for (int dy = -REACH; mark[y][x] && dy <= REACH; dy++)
                    for (int dx = -REACH; dx <= REACH; dx++) {
                        int tx = x + dx, ty = y + dy;
                        if (tx >= 0 && ty >= 0 && tx < GX && ty < GY && own[ty][tx] < 0) own[ty][tx] = (int8_t)i;
                    }
    }
    sf_sort_objects(l->obl.objs, l->obl.count);
    for (int y = 0; y < l->gnd.h; y++)
        for (int x = 0; x < l->gnd.w; x++) {
            const long k = (long)y * l->gnd.w + x;
            int gx = x * l->gnd.chip_w / 128, gy = y * l->gnd.chip_h / 96;
            int i = gx < GX && gy < GY ? own[gy][gx] : me;
            if (i < 0) { /* nobody's: a chip only one piece has (a road's end) wins over the common ground */
                i = me;
                for (int a = 0; a < NPIECE; a++) {
                    int alike = 0;
                    for (int b = 0; b < NPIECE; b++)
                        alike += same_chip(&g_rg.part[a], &g_rg.part[a].gnd.cells[k], &g_rg.part[b], &g_rg.part[b].gnd.cells[k]);
                    if (alike == 1) { i = a; break; }
                }
            }
            l->gnd.cells[k] = g_rg.part[i].gnd.cells[k];
            if ((int16_t)l->gnd.cells[k].file >= 0) l->gnd.cells[k].file = (uint16_t)(l->gnd.cells[k].file + base[i]);
        }
    g_rg.of = me;
}

const sf_map *region_land(const char *dir, const char *map_name) {
    int me = 0;
    while (me < NPIECE && SDL_strcasecmp(map_name, PIECES[me]) != 0) me++;
    if (me == NPIECE || !dir || !dir[0]) return NULL;
    if (!g_rg.loaded) g_rg.loaded = load_parts(dir);
    if (g_rg.loaded < 0) return NULL;
    if (g_rg.of != me) put_together(me);
    return &g_rg.land;
}
