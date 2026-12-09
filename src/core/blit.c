#include "blit.h"

static uint32_t mix(uint32_t dst, uint32_t src, int alpha) {
    if (alpha >= 1000) return src;
    uint32_t out = 0xFF000000u;
    for (int s = 0; s < 24; s += 8) {
        int d = (dst >> s) & 0xFF, c = (src >> s) & 0xFF;
        out |= (uint32_t)(d + (c - d) * alpha / 1000) << s;
    }
    return out;
}

void sf_draw_pattern_alpha(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                           int palette, int alpha) {
    if (index < 0 || index >= u->npatterns || alpha <= 0) return;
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
                    row[dx] = mix(c, (c & 0xFF000000u) | ((c >> 1) & 0x7F7F7F), alpha);
                } else if (u->npalettes) {
                    const uint8_t *c = u->palettes[pal][v];
                    uint32_t src = 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
                    row[dx] = mix(row[dx], src, alpha);
                }
            }
        }
    }
}

void sf_draw_pattern(sf_surface *dst, const sf_upd *u, int index, int ax, int ay, int palette) {
    sf_draw_pattern_alpha(dst, u, index, ax, ay, palette, 1000);
}

int sf_caf_chart_length(const sf_caf_chart *chart) {
    int n = 0;
    for (int l = 0; l < chart->nlayers; l++)
        if (chart->layers[l].ncells > n) n = chart->layers[l].ncells;
    return n;
}

void sf_draw_caf_frame(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                       const sf_upd *shadow, int anim, int dir, int frame, int ax, int ay) {
    if (anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS) return;
    const sf_caf_chart *chart = &caf->anims[anim].charts[dir];

    /* Shadows first, then the other layers by ascending priority (stable). */
    int order[64], n = 0;
    for (int l = 0; l < chart->nlayers && n < 64; l++) {
        const sf_caf_layer *ly = &chart->layers[l];
        if (frame < ly->ncells) order[n++] = l;
    }
    for (int i = 1; i < n; i++) {
        int l = order[i], j = i;
        const sf_caf_cell *c = &chart->layers[l].cells[frame];
        int key = (c->status & SF_CELL_SHADOW) ? -100000 : c->priority;
        while (j > 0) {
            const sf_caf_cell *o = &chart->layers[order[j - 1]].cells[frame];
            int okey = (o->status & SF_CELL_SHADOW) ? -100000 : o->priority;
            if (okey <= key) break;
            order[j] = order[j - 1];
            j--;
        }
        order[j] = l;
    }
    for (int i = 0; i < n; i++) {
        const sf_caf_cell *c = &chart->layers[order[i]].cells[frame];
        int alpha = (c->status & SF_CELL_BLEND) ? c->trans : 1000;
        if (c->status & SF_CELL_SHADOW) {
            if (shadow) sf_draw_pattern_alpha(dst, shadow, c->object, ax, ay, 0, alpha);
        } else {
            sf_draw_pattern_alpha(dst, sprites, c->object, ax, ay, -1, alpha);
        }
    }
}

void sf_draw_ground(sf_surface *dst, const sf_map *map, int cam_x, int cam_y) {
    if (!map->has_gnd) return;
    const sf_gnd *g = &map->gnd;
    int x0 = cam_x / g->chip_w - 1, y0 = cam_y / g->chip_h - 1;
    int x1 = (cam_x + dst->w) / g->chip_w + 1, y1 = (cam_y + dst->h) / g->chip_h + 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const sf_gnd_cell *c = sf_gnd_at(g, x, y);
            if (!c) continue;
            const sf_upd *u = sf_map_slot(map, c->file);
            if (!u) continue;
            sf_draw_pattern(dst, u, c->pattern, x * g->chip_w - cam_x, y * g->chip_h - cam_y, -1);
        }
}
