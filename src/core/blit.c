#include "blit.h"

static uint32_t rgb(const uint8_t c[4]) {
    return 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
}

void sf_draw_pattern(sf_surface *dst, const sf_upd *u, int index, int ax, int ay, int palette) {
    if (index < 0 || index >= u->npatterns) return;
    const sf_pattern *pt = &u->patterns[index];
    int pal = palette >= 0 ? palette : pt->palette;
    if (pal < 0 || pal >= u->npalettes) pal = 0;

    for (int e = 0; e < pt->nentries; e++) {
        const sf_entry *en = &pt->entries[e];
        if (en->part < 0) continue;
        const sf_part *p = &u->parts[en->part];
        for (int y = 0; y < p->h; y++) {
            int dy = ay + en->y + y;
            if (dy < 0 || dy >= dst->h) continue;
            uint32_t *row = dst->px + (long)dy * dst->pitch;
            for (int x = 0; x < p->w; x++) {
                int dx = ax + en->x + x;
                if (dx < 0 || dx >= dst->w) continue;
                int v = sf_part_pixel(p, x, y);
                if (!v) continue;
                if (p->bpp == 1) {
                    uint32_t c = row[dx];
                    row[dx] = (c & 0xFF000000u) | ((c >> 1) & 0x7F7F7F);
                } else if (u->npalettes) {
                    row[dx] = rgb(u->palettes[pal][v]);
                }
            }
        }
    }
}
