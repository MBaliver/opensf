#include "blit.h"

#include <stdlib.h>
#include <string.h>

static int apply_tint(int c, int s) {
    int d = s - 1000;
    /* RKC_UPDIB's Render (0x10003550) adds bytes: past 2000 the sum wraps round, it does not stop at 255 (a Wisp, blue 2000,
     * is orange under the cursor, whose + 300 makes it 2300) */
    return (uint8_t)(d <= 0 ? c + c * d / 1000 : c + (255 - c) * d / 1000);
}

static uint32_t mix(uint32_t dst, uint32_t src, int alpha) {
    if (alpha >= 1000) return src;
    uint32_t out = 0xFF000000u;
    for (int s = 0; s < 24; s += 8) {
        int d = (dst >> s) & 0xFF, c = (src >> s) & 0xFF;
        out |= (uint32_t)sf_blend_ch(d, c, alpha) << s;
    }
    return out;
}

static int g_shadow_trans = 1, g_fade_occluders = 1;

void sf_blit_options(int shadow_trans, int fade_occluders) {
    g_shadow_trans = shadow_trans != 0;
    g_fade_occluders = fade_occluders != 0;
}

/* The engine's add transfer: each channel gains the source's, scaled by `alpha`, and saturates.
 * Black adds nothing, which is how glows are keyed. Above 1000 the source is pushed towards white:
 * `d + s + (255 - s) * (alpha - 1000) / 1000` (RKC_DIB 7.2, up to 2000). */
static uint32_t add_px(uint32_t dst, uint32_t src, int alpha) {
    uint32_t out = 0xFF000000u;
    for (int s = 0; s < 24; s += 8) {
        int c = (int)((src >> s) & 0xFF);
        int v = (int)((dst >> s) & 0xFF) +
                (alpha <= 1000 ? c * alpha / 1000 : c + (255 - c) * (alpha - 1000) / 1000);
        out |= (uint32_t)(v > 255 ? 255 : v) << s;
    }
    return out;
}

enum { MODE_ADD = 1, MODE_GREY = 2, MODE_NOKEY = 4 };

/* One source pixel of an entry (palette index `v`, already unpacked) onto `px`. */
static void put_px(uint32_t *px, const sf_upd *u, const sf_part *p, int pal, int v, int off,
                   int alpha, const int16_t tint[3], int tinted, int mode) {
    if (p->bpp == 1) {
        /* A shadow pixel is palette entry 1 of the carrier (black unless the tint is not neutral)
         * at the engine's shadow level: 500 with the translucent-shadow option, else 1000 (what
         * RKC_RPGSCRN's OBJECT::SetPacket passes, whatever the object's own opacity). */
        int cr = 0, cg = 0, cb = 0;
        if (tinted) { /* RKC_UPDIB 4.4: G and B are computed from the R tint (a bug of the engine) */
            int q = (tint[0] - 1000) * 255 / 1000;
            cr = tint[0] < 1000 ? 0 : (uint8_t)q;
            cg = tint[1] < 1000 ? 0 : (uint8_t)q;
            cb = tint[2] < 1000 ? 0 : (uint8_t)q;
        }
        int level = (g_shadow_trans ? 500 : 1000) * alpha / 1000;
        uint32_t d = *px;
        *px = 0xFF000000u | (uint32_t)sf_blend_ch((int)((d >> 16) & 255), cr, level) << 16 |
              (uint32_t)sf_blend_ch((int)((d >> 8) & 255), cg, level) << 8 |
              (uint32_t)sf_blend_ch((int)(d & 255), cb, level);
    } else if (u->npalettes) {
        /* the palette offset shifts the index (mod 256); 4-bit parts ignore it */
        const uint8_t *c = u->palettes[pal][p->bpp == 4 ? v : (v + off) & 0xFF];
        int r = c[0], g = c[1], b = c[2];
        if (tinted) {
            r = apply_tint(r, tint[0]);
            g = apply_tint(g, tint[1]);
            b = apply_tint(b, tint[2]);
        }
        if (mode & MODE_GREY) { /* the engine's 0x2000: every channel the brightest */
            int m = r > g ? r : g;
            r = g = b = m > b ? m : b;
        }
        uint32_t src = 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
        *px = (mode & MODE_ADD) ? add_px(*px, src, alpha) : mix(*px, src, alpha);
    }
}

/* The engine's pattern draw (RKC_UPDIB_VSPACKET::Render, section 4.3 of dll-updib-dib.md): the
 * entry's own scale and the packet's (psx, psy, per mille) place each part's rectangle; a part
 * whose destination size equals its own is copied 1:1, any other is sampled nearest-neighbour,
 * src = (dx - left) * w / dw, and only 8-bit parts are (1-bit and 4-bit scaled draw nothing). */
static void draw_pattern_mode(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                              int palette, int alpha, const int16_t tint[3], int mode,
                              int psx, int psy) {
    if (index < 0 || index >= u->npatterns || alpha <= 0) return;
    /* the transfer refuses a level above 1000 (above 2000 when added): nothing is drawn */
    if (alpha > ((mode & MODE_ADD) ? 2000 : 1000)) return;
    const sf_pattern *pt = &u->patterns[index];
    int pal = palette >= 0 ? palette : pt->palette;
    /* GetPalette is null outside 0..npalettes-1: the packet draws nothing (VSPACKET::Render 0x10003550) */
    if (pal < 0 || pal >= u->npalettes) return;
    /* a build rect with w or h of 0 draws nothing */
    if (pt->rect[2] == 0 || pt->rect[3] == 0) return;
    int tinted = tint && (tint[0] != 1000 || tint[1] != 1000 || tint[2] != 1000);

    for (int e = 0; e < pt->nentries; e++) {
        const sf_entry *en = &pt->entries[e];
        if (en->part < 0) return; /* a null part aborts the rest of the pattern */
        const sf_part *p = &u->parts[en->part];
        int wsc = (int)((int64_t)en->c * p->w / 1000), hsc = (int)((int64_t)en->d * p->h / 1000);
        int left = (int)((int64_t)psx * en->x / 1000) + ax;
        int top = (int)((int64_t)psy * en->y / 1000) + ay;
        int dw = (int)((int64_t)(wsc + en->x) * psx / 1000) - 1 + ax - left + 1;
        int dh = (int)((int64_t)(hsc + en->y) * psy / 1000) - 1 + ay - top + 1;
        if (dw <= 0 || dh <= 0) continue;
        /* entry flag bits 30 / 31 mirror the part in x / y (the packet's own bits are 0 here): the
         * engine copies the part flipped into its scratch DIB and draws from that. Only 8-bit parts
         * flip; a 1-bit or 4-bit part with a mirror bit draws nothing (TransferToDIBEx returns
         * before copying, 4.3 / 7.5). */
        int flipx = (en->a & 0x40000000) != 0, flipy = (en->a & (int32_t)0x80000000) != 0;
        if ((flipx || flipy) && p->bpp != 8) continue;
        int nokey = mode & MODE_NOKEY;
        if (dw == p->w && dh == p->h) {
            const int x0 = left < 0 ? -left : 0, x1 = p->w < dst->w - left ? p->w : dst->w - left;
            const int y0 = top < 0 ? -top : 0, y1 = p->h < dst->h - top ? p->h : dst->h - top;
            for (int y = y0; y < y1; y++) {
                uint32_t *row = dst->px + (long)(top + y) * dst->pitch;
                for (int x = x0; x < x1; x++) {
                    int dx = left + x;
                    int v = sf_part_pixel(p, flipx ? p->w - 1 - x : x, flipy ? p->h - 1 - y : y);
                    if (!v && (!nokey || p->bpp == 1)) continue;
                    put_px(&row[dx], u, p, pal, v, en->b, alpha, tint, tinted, mode);
                }
            }
        } else if (p->bpp == 8) {
            for (int y = 0; y < dh; y++) {
                int dy = top + y;
                if (dy < 0 || dy >= dst->h) continue;
                uint32_t *row = dst->px + (long)dy * dst->pitch;
                int sy = (int)((int64_t)y * p->h / dh);
                if (flipy) sy = p->h - 1 - sy;
                for (int x = 0; x < dw; x++) {
                    int dx = left + x;
                    if (dx < 0 || dx >= dst->w) continue;
                    int sx = (int)((int64_t)x * p->w / dw);
                    int v = sf_part_pixel(p, flipx ? p->w - 1 - sx : sx, sy);
                    if (!v && !nokey) continue;
                    put_px(&row[dx], u, p, pal, v, en->b, alpha, tint, tinted, mode);
                }
            }
        }
    }
}

void sf_draw_pattern_ex(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                        int palette, int alpha, const int16_t tint[3], int flags,
                        int scale_x, int scale_y) {
    draw_pattern_mode(dst, u, index, ax, ay, palette, alpha, tint,
                      (flags & SF_PAT_ADD ? MODE_ADD : 0) | (flags & SF_PAT_NOKEY ? MODE_NOKEY : 0) |
                      (flags & SF_PAT_GREY ? MODE_GREY : 0), scale_x, scale_y);
}

void sf_draw_pattern_tinted(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                            int palette, int alpha, const int16_t tint[3]) {
    draw_pattern_mode(dst, u, index, ax, ay, palette, alpha, tint, 0, 1000, 1000);
}

void sf_draw_pattern_nokey(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                           int palette, int alpha, const int16_t tint[3]) {
    draw_pattern_mode(dst, u, index, ax, ay, palette, alpha, tint, MODE_NOKEY, 1000, 1000);
}

void sf_draw_pattern_add(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                         int palette, int alpha, const int16_t tint[3]) {
    draw_pattern_mode(dst, u, index, ax, ay, palette, alpha, tint, MODE_ADD, 1000, 1000);
}

void sf_draw_pattern_alpha(sf_surface *dst, const sf_upd *u, int index, int ax, int ay,
                           int palette, int alpha) {
    sf_draw_pattern_tinted(dst, u, index, ax, ay, palette, alpha, NULL);
}

void sf_draw_pattern(sf_surface *dst, const sf_upd *u, int index, int ax, int ay, int palette) {
    sf_draw_pattern_alpha(dst, u, index, ax, ay, palette, 1000);
}

int sf_caf_wrap_frame(const sf_caf *caf, int anim, int dir, int frame) {
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS || frame < 0)
        return frame;
    const sf_caf_anim *a = &caf->anims[anim];
    int m = a->charts[dir].frames;
    return (a->status & 1) && m > 0 ? frame % m : frame;
}

int sf_caf_chart_length(const sf_caf_chart *chart) {
    int n = 0;
    for (int l = 0; l < chart->nlayers; l++)
        if (chart->layers[l].ncells > n) n = chart->layers[l].ncells;
    return n;
}

void sf_draw_caf_frame_masked(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                              const sf_upd *shadow, int anim, int dir, int frame,
                              int ax, int ay, uint32_t layer_mask, int shadow_pass) {
    sf_draw_caf_frame_tinted(dst, caf, sprites, shadow, anim, dir, frame, ax, ay, layer_mask,
                             shadow_pass, NULL);
}

void sf_draw_caf_frame_tinted(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                              const sf_upd *shadow, int anim, int dir, int frame,
                              int ax, int ay, uint32_t layer_mask, int shadow_pass,
                              const int16_t tint[3]) {
    sf_draw_caf_frame_layers(dst, caf, sprites, shadow, anim, dir, frame, ax, ay, layer_mask,
                             shadow_pass, tint, NULL, 0);
}

void sf_draw_caf_frame_layers(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                              const sf_upd *shadow, int anim, int dir, int frame,
                              int ax, int ay, uint32_t layer_mask, int shadow_pass,
                              const int16_t tint[3], const int16_t (*layer_tint)[3],
                              int nlayer_tint) {
    sf_draw_caf_frame_fx(dst, caf, sprites, shadow, anim, dir, frame, ax, ay, layer_mask,
                         shadow_pass, tint, layer_tint, nlayer_tint, 0, 1000);
}

int sf_cell_class(int status) {
    return status & 0x20 ? 3 : status & 0x80 ? 2 : status & 0x100 ? 1 : 0;
}

/* `cell` is the display cell's own opacity (OBJECTDISPCELL +4, 1000 unless the occluder fade set 500):
 * OBJECT::SetPacket (0x10004e40) draws a layer at trunc(object opacity * cell / 1000), where the object's
 * opacity is trunc(cell.trans * alpha / 1000) (CHARANIMBLOCK::SetObject). */
static void draw_caf_frame_cell(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                                const sf_upd *shadow, int anim, int dir, int frame,
                                int ax, int ay, uint32_t layer_mask, int shadow_pass,
                                const int16_t tint[3], const int16_t (*layer_tint)[3],
                                int nlayer_tint, int flags, int alpha, int cell) {
    int only_class = (flags >> SF_DRAW_CLASS_SHIFT) & 3, normal_only = flags & SF_DRAW_NORMAL_ONLY;
    int grey = flags & SF_DRAW_GREY ? MODE_GREY : 0;
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS) return;
    const sf_caf_chart *chart = &caf->anims[anim].charts[dir];
    frame = sf_caf_wrap_frame(caf, anim, dir, frame);

    /* SetObject / SetPacket (0x10001e50, 0x10002260): each layer's cell goes into the bucket of its
     * priority, in a table of one entry per layer; a second layer with the same priority replaces the
     * first and a priority outside 0..layers-1 lands where nothing is drawn. Buckets are visited from
     * the last down to 0, so a higher priority number is drawn first (behind). */
    int bucket[64], nb = chart->nlayers < 64 ? chart->nlayers : 64;
    for (int b = 0; b < nb; b++) bucket[b] = -1;
    for (int l = 0; l < chart->nlayers && l < 64; l++) {
        if (layer_mask && (l >= 32 || !((layer_mask >> l) & 1u))) continue;
        const sf_caf_layer *ly = &chart->layers[l];
        if (frame < 0 || frame >= ly->ncells) continue;
        int pr = ly->cells[frame].priority;
        if (pr >= 0 && pr < nb) bucket[pr] = l;
    }
    int order[64], n = 0;
    for (int b = nb - 1; b >= 0; b--) {
        int l = bucket[b];
        if (l < 0) continue;
        int cc = sf_cell_class(chart->layers[l].cells[frame].status);
        if (normal_only && cc) continue;
        if (only_class && cc != only_class) continue;
        order[n++] = l;
    }

    if (shadow_pass != 0 && shadow) {
        for (int i = 0; i < n; i++) {
            const sf_caf_cell *c = &chart->layers[order[i]].cells[frame];
            if (!(c->status & SF_CELL_SHADOW)) continue;
            sf_draw_pattern_alpha(dst, shadow, c->object, ax, ay, -1, 1000); /* the cell's own opacity is not passed on */
        }
    }
    if (shadow_pass == 1 || !sprites) return;

    /* The other layers, in the same bucket order. */
    int spr[64], ns = 0;
    for (int i = 0; i < n; i++) {
        const sf_caf_cell *c = &chart->layers[order[i]].cells[frame];
        if (!(c->status & SF_CELL_SHADOW)) spr[ns++] = order[i];
    }
    for (int i = 0; i < ns; i++) {
        const sf_caf_cell *c = &chart->layers[spr[i]].cells[frame];
        /* A layer's own tint times the whole character's. */
        int16_t mixed[3];
        const int16_t *t = tint;
        if (layer_tint && spr[i] < nlayer_tint) {
            for (int k = 0; k < 3; k++)
                mixed[k] = (int16_t)((int32_t)layer_tint[spr[i]][k] * (tint ? tint[k] : 1000) / 1000);
            t = mixed;
        }
        /* CHARANIMBLOCK::SetObject: when the file's first trailer int is non-zero every layer object takes
         * the palette `trailer2 * animation + bucket` (the bucket is the cell's priority); out of range
         * the engine draws nothing. Else -1: the pattern's own. */
        int pal = -1;
        if (caf->extra[0] != 0) {
            pal = caf->extra[1] * anim + c->priority;
            if (pal < 0 || pal >= sprites->npalettes) continue;
        }
        draw_pattern_mode(dst, sprites, c->object, ax, ay, pal, (c->trans * alpha / 1000) * cell / 1000, t,
                          ((c->status & SF_CELL_ADD) || (flags & SF_DRAW_ADD) ? MODE_ADD : 0) | grey, 1000, 1000);
    }
}

void sf_draw_caf_frame_fx(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                          const sf_upd *shadow, int anim, int dir, int frame,
                          int ax, int ay, uint32_t layer_mask, int shadow_pass,
                          const int16_t tint[3], const int16_t (*layer_tint)[3],
                          int nlayer_tint, int flags, int alpha) {
    draw_caf_frame_cell(dst, caf, sprites, shadow, anim, dir, frame, ax, ay, layer_mask, shadow_pass,
                        tint, layer_tint, nlayer_tint, flags, alpha, 1000);
}

void sf_draw_caf_frame(sf_surface *dst, const sf_caf *caf, const sf_upd *sprites,
                       const sf_upd *shadow, int anim, int dir, int frame, int ax, int ay) {
    sf_draw_caf_frame_masked(dst, caf, sprites, shadow, anim, dir, frame, ax, ay, 0, -1);
}

/* Rows b0..b1-1 of dst as a surface of their own (the camera moves down with it). */
static sf_surface band_of(const sf_surface *dst, int b0, int b1) {
    return (sf_surface){ dst->px + (long)b0 * dst->pitch, dst->w, b1 - b0, dst->pitch };
}

static void draw_ground_band(sf_surface *dst, const sf_map *map, int cam_x, int cam_y, int b0, int b1) {
    if (!map->has_gnd) return;
    const sf_gnd *g = &map->gnd;
    /* GroundBlock::SetPacket (0x100035c0): the view rect (scroll .. scroll + size - 1) gives the chip
     * columns and rows, a negative bound counts as 0 (division of a negative number is not done), the
     * far bounds clamp to the grid, an empty range draws nothing. A chip outside the range is not
     * drawn even when its pattern's build rect (up to 72 wide on a 64 chip in some maps) spills in. */
    int x0 = cam_x < 0 ? 0 : cam_x / g->chip_w, y0 = cam_y < 0 ? 0 : cam_y / g->chip_h;
    int rx = cam_x + dst->w - 1, ry = cam_y + dst->h - 1;
    int x1 = rx < 0 ? 0 : rx / g->chip_w, y1 = ry < 0 ? 0 : ry / g->chip_h;
    if (x0 > g->w - 1) x0 = g->w - 1;
    if (y0 > g->h - 1) y0 = g->h - 1;
    if (x1 > g->w - 1) x1 = g->w - 1;
    if (y1 > g->h - 1) y1 = g->h - 1;
    if (x0 < 0 || y0 < 0 || x1 < 0 || y1 < 0) return;
    enum { SPILL = 256 }; /* more than any chip pattern reaches past its cell */
    sf_surface band = band_of(dst, b0, b1);
    for (int y = y0; y <= y1; y++) {
        int top = y * g->chip_h - cam_y;
        if ((b0 > 0 && top + SPILL <= b0) || (b1 < dst->h && top - SPILL >= b1)) continue;
        for (int x = x0; x <= x1; x++) {
            const sf_gnd_cell *c = sf_gnd_at(g, x, y);
            if (!c || (int16_t)c->file < 0) continue;
            const sf_upd *u = sf_map_slot(map, c->file);
            if (!u) continue;
            /* GROUNDBLOCK::SetPacket 0x100035c0 passes flags 1 (no key): index 0 is drawn too */
            sf_draw_pattern_nokey(&band, u, c->pattern, x * g->chip_w - cam_x, top - b0, -1, 1000, NULL);
        }
    }
}

void sf_draw_ground(sf_surface *dst, const sf_map *map, int cam_x, int cam_y) {
    draw_ground_band(dst, map, cam_x, cam_y, 0, dst->h);
}

static int obj_layer(uint16_t flags) {
    int layer = 0;
    if (flags & SF_OBJ_LAYER1) layer = 1;
    if (flags & SF_OBJ_LAYER2) layer = 2;
    if (flags & SF_OBJ_LAYER3) layer = 3;
    return layer;
}

/* A list entry: >= 0 a map object, -(k+1) the standing cells of actor k, and below ACT_UNDER the
 * cells of underlay class c (1..3) of actor k, -(ACT_UNDER + c * ACT_CLS + k + 1): the engine queues
 * one screen object per cell, each in its own class. */
#define ACT_UNDER 0x10000000
#define ACT_CLS 0x01000000
static int entry_actor(int id, int *cls) {
    if (id > -ACT_UNDER) { *cls = 0; return -id - 1; }
    int v = -id - ACT_UNDER;
    *cls = v / ACT_CLS;
    return v % ACT_CLS - 1;
}

/* Which underlay classes the current frame's cells of an actor have: bit c for class c; sprite
 * cells or (shadow != 0) shadow cells. */
static unsigned actor_classes(const sf_actor *a, int shadow) {
    unsigned m = 0;
    if (!a->caf || a->anim < 0 || a->anim >= a->caf->nanims || a->dir < 0 || a->dir >= SF_CAF_CHARTS) return 0;
    const sf_caf_chart *ch = &a->caf->anims[a->anim].charts[a->dir];
    int frame = sf_caf_wrap_frame(a->caf, a->anim, a->dir, a->frame);
    for (int l = 0; l < ch->nlayers; l++) {
        if (a->layer_mask && (l >= 32 || !((a->layer_mask >> l) & 1u))) continue;
        if (frame < 0 || frame >= ch->layers[l].ncells) continue;
        int st = ch->layers[l].cells[frame].status;
        if (((st & SF_CELL_SHADOW) != 0) != (shadow != 0)) continue;
        m |= 1u << sf_cell_class(st);
    }
    return m;
}

/* Non-zero if the entry is drawn in the underlay pass: a floor object, or an underlay class. */
static int a_floor_or_cls(const sf_actor *actors, int id, int *cls) {
    int k = entry_actor(id, cls);
    return actors[k].floor != 0 || *cls != 0;
}

static void scene_item_geom(const sf_obj *objs, const sf_actor *actors, int id,
                            int32_t *x, int32_t *y, const int32_t **rect, int *layer) {
    if (id >= 0) {
        const sf_obj *o = &objs[id];
        *x = o->x;
        *y = o->y;
        *rect = o->rect;
        *layer = obj_layer(o->flags);
    } else {
        int cls;
        const sf_actor *a = &actors[entry_actor(id, &cls)];
        *x = a->x + a->dx; /* the screen object's only position is where it is drawn */
        *y = a->y + a->dy;
        *rect = a->rect;
        *layer = a->floor ? a->floor : cls;
    }
}

/* InsertSort (0x10006a40), literally, over the entries in the order the frame queues them. The class it compares is the
 * list cell's own word, which nothing ever fills: every cell already in the list counts as class 0. So an entry of an
 * underlay class (a floor piece, a corpse) never meets its equal and goes to the END of the list, in queue order; an
 * entry of class 0 goes before the first cell, of any class, whose key is greater. Only the standing things are ordered
 * by key here. */
static void insert_sort(const sf_obj *objs, const sf_actor *actors, int *idx, int *key, int n) {
    for (int i = 0; i < n; i++) {
        int32_t x, y;
        const int32_t *r;
        int layer, at = i;
        const int id = idx[i];
        scene_item_geom(objs, actors, id, &x, &y, &r, &layer);
        const int k = (int)(((int64_t)(x + r[0]) + (y + r[1])) * 10 / 100);
        if (layer == 0) for (at = 0; at < i && key[at] <= k; at++) {}
        memmove(&idx[at + 1], &idx[at], (size_t)(i - at) * sizeof *idx);
        memmove(&key[at + 1], &key[at], (size_t)(i - at) * sizeof *key);
        idx[at] = id;
        key[at] = k;
    }
}

/* SortDisplayObject (0x10006d00), literally: the list arrives in InsertSort's pre-order. For each position i, the first candidate c
 * from i on that no other cell d of list[i..] blocks is moved to i. d blocks c when it is of a
 * higher class, or of the same class and d.l < c.r, d.t < c.b and (d.r < c.r or d.b < c.b). When
 * every candidate is blocked (a cycle) nothing moves and i advances, leaving at i whatever the
 * earlier steps left there (a low-class cell in front of the cycle's higher classes). */
typedef struct {
    int id, cls;
    int64_t l, t, r, b;
} sort_cell;

/* OpenSF ("Enemies Behind Walls in a Crowd"; 0 = the engine's order). Two bodies whose boxes overlap corner to corner
 * block each other above; then nothing can move, a wall that must come after them keeps its early place in the
 * pre-order, and the crowd is drawn over the wall's end. With this on, a stuck step takes the first actor that only
 * other actors with an overlapping box block: no body goes before something it stands in front of. */
int g_sort_crowd;

static int sort_free_actor(const sort_cell *c, int i, int n) {
    for (int j = i; j < n; j++) {
        if (c[j].id >= 0 || c[j].cls != c[i].cls) continue;
        int blocked = 0;
        for (int d = i; d < n && !blocked; d++) {
            if (d == j || c[d].cls != c[j].cls) continue;
            if (!(c[d].l < c[j].r && c[d].t < c[j].b && (c[d].r < c[j].r || c[d].b < c[j].b))) continue;
            blocked = c[d].id >= 0 || c[d].r <= c[j].l || c[d].b <= c[j].t; /* scenery, or a body wholly behind it */
        }
        if (!blocked) return j;
    }
    return -1;
}

/* idx: the entries in queue order (map objects in map order, then the frame's own, the newest first). */
static void sort_obj_list(const sf_obj *objs, const sf_actor *actors, int *idx, int n) {
    if (n <= 1) return;
    sort_cell *c = malloc((size_t)n * sizeof *c);
    if (!c) return; /* keep the queue order */
    insert_sort(objs, actors, idx, (int *)c, n);

    int remain[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < n; i++) {
        int32_t x, y;
        const int32_t *r;
        int layer;
        scene_item_geom(objs, actors, idx[i], &x, &y, &r, &layer);
        c[i] = (sort_cell){ idx[i], layer, (int64_t)x + r[0], (int64_t)y + r[1],
                            (int64_t)x + r[2], (int64_t)y + r[3] };
        remain[layer]++;
    }

    for (int i = 0; i < n; i++) {
        int took = -1;
        for (int j = i; j < n; j++) {
            int k = c[j].cls, blocked = 0;
            for (int h = k + 1; h < 4 && !blocked; h++) blocked = remain[h] > 0;
            for (int d = i; d < n && !blocked; d++) {
                if (d == j || c[d].cls != k) continue;
                blocked = c[d].l < c[j].r && c[d].t < c[j].b && (c[d].r < c[j].r || c[d].b < c[j].b);
            }
            if (blocked) continue;
            took = j;
            break;
        }
        if (took < 0 && g_sort_crowd) took = sort_free_actor(c, i, n);
        if (took > i) {
            sort_cell picked = c[took];
            memmove(&c[i + 1], &c[i], (size_t)(took - i) * sizeof *c);
            c[i] = picked;
        }
        remain[c[i].cls]--;
    }
    for (int i = 0; i < n; i++) idx[i] = c[i].id;
    free(c);
}

void sf_actor_order(const sf_actor *actors, int n, int *order) {
    for (int i = 0; i < n; i++) order[i] = -(n - i);
    sort_obj_list(NULL, actors, order, n);
    for (int i = 0; i < n; i++) {
        int cls;
        order[i] = entry_actor(order[i], &cls);
    }
}

static int push_idx(int **arr, int *n, int *cap, int val) {
    if (*n == *cap) {
        int ncap = *cap ? *cap * 2 : 128;
        int *tmp = realloc(*arr, (size_t)ncap * sizeof(int));
        if (!tmp) return -1;
        *arr = tmp;
        *cap = ncap;
    }
    (*arr)[(*n)++] = val;
    return 0;
}

/* The screen rectangle an actor's current frame covers (the display object's rect 0x4032c0 meets
 * the player's box with): the pattern's, or the union of its layers' cells' patterns. Returns 0
 * if it has none. Offsets are relative to the pixel position (px, py). */
static int actor_frame_rect(const sf_actor *a, int px, int py, int *l, int *t, int *r, int *b) {
    const sf_upd *u = a->sprites;
    if (!u) return 0;
    int have = 0;
    int32_t rr[4];
    if (!a->caf) {
        if (a->frame < 0 || a->frame >= u->npatterns) return 0;
        memcpy(rr, u->patterns[a->frame].rect, sizeof rr);
        *l = px + rr[0];
        *t = py + rr[1];
        *r = *l + rr[2] - 1;
        *b = *t + rr[3] - 1;
        return rr[2] > 0 && rr[3] > 0;
    }
    if (a->anim < 0 || a->anim >= a->caf->nanims || a->dir < 0 || a->dir >= SF_CAF_CHARTS) return 0;
    const sf_caf_chart *ch = &a->caf->anims[a->anim].charts[a->dir];
    int frame = sf_caf_wrap_frame(a->caf, a->anim, a->dir, a->frame);
    for (int k = 0; k < ch->nlayers; k++) {
        const sf_caf_layer *ly = &ch->layers[k];
        if (frame < 0 || frame >= ly->ncells) continue;
        int32_t o = ly->cells[frame].object;
        if (o < 0 || o >= u->npatterns || u->patterns[o].rect[2] <= 0 || u->patterns[o].rect[3] <= 0) continue;
        int pl = px + u->patterns[o].rect[0], pt = py + u->patterns[o].rect[1];
        int pr = pl + u->patterns[o].rect[2] - 1, pb = pt + u->patterns[o].rect[3] - 1;
        if (!have) { *l = pl; *t = pt; *r = pr; *b = pb; have = 1; }
        else {
            if (pl < *l) *l = pl;
            if (pt < *t) *t = pt;
            if (pr > *r) *r = pr;
            if (pb > *b) *b = pb;
        }
    }
    return have;
}

/* Does a pattern's build rect, placed at (px, py), overlap the view? The frame's view rect is
 * scroll .. scroll + size - 1 (inclusive); CheckClip (0x100055e0) lets the rect's own edge pixel in,
 * but every queued object then goes through SetDisplayObject / SetShadowObject (0x10005a00,
 * 0x10005b60) whose test is strict on the right and bottom (`left + px < rect.right`), so a pattern
 * whose left (top) edge is the view's last column (row) is dropped. A pattern without area draws
 * nothing. */
static int pattern_in_view(const sf_upd *u, int index, int px, int py, int cam_x, int cam_y,
                           int vw, int vh) {
    if (!u || index < 0 || index >= u->npatterns) return 0;
    const int32_t *r = u->patterns[index].rect;
    if (r[2] <= 0 || r[3] <= 0) return 0;
    int left = px + r[0], top = py + r[1];
    return left < cam_x + vw - 1 && left + r[2] > cam_x && top < cam_y + vh - 1 && top + r[3] > cam_y;
}

/* Which of an actor's two draws reach the view, as the engine decides when it queues the object
 * (RKC_RPGSCRN `SetObject`: every layer is queued only if its cell's pattern rect, lifted by the
 * height, overlaps the view; the shadow rect is not lifted): `body` for any sprite layer, `shade`
 * for the shadow. */
static void actor_in_view(const sf_actor *a, int px, int py, int cam_x, int cam_y, int vw, int vh,
                          int *body, int *shade) {
    int lift = sf_obl_height_offset((int16_t)a->height);
    *body = *shade = 0;
    if (!a->caf) {
        *body = pattern_in_view(a->sprites, a->frame, px, py - lift, cam_x, cam_y, vw, vh);
        *shade = a->shadow && pattern_in_view(a->shadow, a->frame, px, py, cam_x, cam_y, vw, vh);
        return;
    }
    if (a->anim < 0 || a->anim >= a->caf->nanims || a->dir < 0 || a->dir >= SF_CAF_CHARTS) return;
    const sf_caf_chart *ch = &a->caf->anims[a->anim].charts[a->dir];
    int frame = sf_caf_wrap_frame(a->caf, a->anim, a->dir, a->frame);
    for (int l = 0; l < ch->nlayers; l++) {
        if (a->layer_mask && (l >= 32 || !((a->layer_mask >> l) & 1u))) continue;
        if (frame < 0 || frame >= ch->layers[l].ncells) continue;
        const sf_caf_cell *c = &ch->layers[l].cells[frame];
        if (c->status & SF_CELL_SHADOW) {
            if (a->shadow && pattern_in_view(a->shadow, c->object, px, py, cam_x, cam_y, vw, vh)) *shade = 1;
        } else if (pattern_in_view(a->sprites, c->object, px, py - lift, cam_x, cam_y, vw, vh)) {
            *body = 1;
        }
    }
}

/* Any non-transparent pixel of pattern `index`, drawn with its anchor at (ax, ay), in the box. */
static int pattern_pick(const sf_upd *u, int index, int ax, int ay, int x0, int y0, int x1, int y1) {
    if (!u || index < 0 || index >= u->npatterns) return 0;
    const sf_pattern *pt = &u->patterns[index];
    if (pt->rect[2] == 0 || pt->rect[3] == 0) return 0;
    for (int e = 0; e < pt->nentries; e++) {
        const sf_entry *en = &pt->entries[e];
        if (en->part < 0 || en->part >= u->nparts) continue;
        const sf_part *p = &u->parts[en->part];
        if (!p->pixels) continue;
        int left = ax + en->x, top = ay + en->y;
        int xa = x0 > left ? x0 : left, xb = x1 < left + p->w - 1 ? x1 : left + p->w - 1;
        int ya = y0 > top ? y0 : top, yb = y1 < top + p->h - 1 ? y1 : top + p->h - 1;
        for (int y = ya; y <= yb; y++)
            for (int x = xa; x <= xb; x++)
                if (sf_part_pixel(p, x - left, y - top)) return 1;
    }
    return 0;
}

/* The pattern that stands for the actor in the engine's pick list: SetDisplayObject (0x10006350) keeps one screen object an
 * id, the first of the block with a pixel in the box, and CHARANIMBLOCK::SetObject puts the layers at the head in the order
 * of their priority: so the hindmost layer that touches the box. -1 = none does. */
static int pick_pattern(const sf_actor *a, int ax, int ay, int x0, int y0, int x1, int y1) {
    if (!a->caf) return pattern_pick(a->sprites, a->frame, ax, ay, x0, y0, x1, y1) ? a->frame : -1;
    if (a->anim < 0 || a->anim >= a->caf->nanims || a->dir < 0 || a->dir >= SF_CAF_CHARTS) return -1;
    const sf_caf_chart *ch = &a->caf->anims[a->anim].charts[a->dir];
    int frame = sf_caf_wrap_frame(a->caf, a->anim, a->dir, a->frame), best = -1, prio = 0;
    for (int l = 0; l < ch->nlayers; l++) {
        if (a->layer_mask && (l >= 32 || !((a->layer_mask >> l) & 1u))) continue;
        if (frame < 0 || frame >= ch->layers[l].ncells) continue;
        const sf_caf_cell *c = &ch->layers[l].cells[frame];
        if ((c->status & SF_CELL_SHADOW) || (best >= 0 && c->priority <= prio)) continue;
        if (!pattern_pick(a->sprites, c->object, ax, ay, x0, y0, x1, y1)) continue;
        best = c->object;
        prio = c->priority;
    }
    return best;
}

int sf_actor_pick_at(const sf_actor *a, int cam_x, int cam_y, int x0, int y0, int x1, int y1, int mx, int my) {
    if (!a->sprites) return 0;
    int px, py;
    sf_obl_world_to_pixel(a->x + a->dx, a->y + a->dy, &px, &py);
    int ax = px - cam_x, ay = py - sf_obl_height_offset((int16_t)a->height) - cam_y;
    int pat = pick_pattern(a, ax, ay, x0, y0, x1, y1);
    if (pat < 0) return 0;
    return pattern_pick(a->sprites, pat, ax, ay, mx, my, mx, my) ? 2 : 1; /* CheckDisplayObject (0x100050f0): that one object */
}

int sf_actor_pick(const sf_actor *a, int cam_x, int cam_y, int x0, int y0, int x1, int y1) {
    return sf_actor_pick_at(a, cam_x, cam_y, x0, y0, x1, y1, x0, y0) != 0;
}

/* OpenSF ("Ground Items Behind Gate Winches"; 0 = the engine's order). A town gate's picture holds its winch, a long
 * way in front of the tower its sort box covers, so whatever lies behind the winch is drawn over it. The winch does
 * have a box of its own: a placed object with no picture, there to block the way. An item lying behind such a box goes
 * before the picture that is drawn on it. */
int g_sort_props;

static int box_before(const int32_t *a, const int32_t *b) { /* sort_obj_list's "a blocks b" */
    return a[0] < b[2] && a[1] < b[3] && (a[2] < b[2] || a[3] < b[3]);
}

static void sort_ground_items(const sf_map *map, const sf_actor *actors, int *idx, int n) {
    enum { NEAR = 1500 };
    const sf_obl *obl = &map->obl;
    for (int i = 1; i < n; i++) {
        int cls;
        if (idx[i] >= 0) continue;
        const sf_actor *a = &actors[entry_actor(idx[i], &cls)];
        if (!a->ground_item || cls) continue;
        const int32_t it[4] = { a->x + a->rect[0], a->y + a->rect[1], a->x + a->rect[2], a->y + a->rect[3] };
        int ix, iy, to = i;
        sf_obl_world_to_pixel(a->x, a->y, &ix, &iy);
        for (int k = 0; k < obl->count; k++) {
            const sf_obj *o = &obl->objs[k];
            if (o->slot >= 0) continue;
            const int32_t bx[4] = { o->x + o->rect[0], o->y + o->rect[1], o->x + o->rect[2], o->y + o->rect[3] };
            if (bx[0] > it[2] + NEAR || it[0] > bx[2] + NEAR || bx[1] > it[3] + NEAR || it[1] > bx[3] + NEAR) continue;
            if (!box_before(it, bx) || box_before(bx, it)) continue;
            int cx, cy; /* the middle of the box on the ground */
            sf_obl_world_to_pixel((bx[0] + bx[2]) / 2, (bx[1] + bx[3]) / 2, &cx, &cy);
            for (int j = 0; j < to; j++) {
                if (idx[j] < 0) continue;
                const sf_obj *p = &obl->objs[idx[j]];
                const sf_upd *u = sf_map_slot(map, p->slot);
                if (!u || obj_layer(p->flags) || p->pattern < 0 || p->pattern >= u->npatterns) continue;
                int px, py;
                sf_obl_world_to_pixel(p->x, p->y, &px, &py);
                py -= sf_obl_height_offset(p->height);
                const int32_t *r = u->patterns[p->pattern].rect;
                const int l = px + r[0], t = py + r[1];
                if (ix + 40 < l || ix - 40 >= l + r[2] || iy + 40 < t || iy - 40 >= t + r[3]) continue; /* nowhere near the item */
                const int32_t pb[4] = { p->x + p->rect[0], p->y + p->rect[1], p->x + p->rect[2], p->y + p->rect[3] };
                if (pb[0] < bx[2] && pb[2] > bx[0] && pb[1] < bx[3] && pb[3] > bx[1]) continue; /* its own box reaches there */
                if (pattern_pick(u, p->pattern, px, py, cx - 4, cy - 4, cx + 4, cy + 4)) { to = j; break; }
            }
        }
        if (to < i) {
            const int id = idx[i];
            memmove(&idx[to + 1], &idx[to], (size_t)(i - to) * sizeof *idx);
            idx[to] = id;
        }
    }
}

/* The frame's sorted lists, and what drawing them needs besides. */
typedef struct {
    sf_surface *dst;
    const sf_map *map;
    const sf_actor *actors;
    int cam_x, cam_y, ground; /* ground: the bands are cleared and get the ground first */
    int *objs_idx, *shd_idx;
    int nobjs, nshd, player_pos, ppx, ppy;
} scene_lists;

static void paint_scene_band(void *arg, int b0, int b1) {
    const scene_lists *sc = arg;
    const sf_map *map = sc->map;
    const sf_obl *obl = map->has_obl ? &map->obl : NULL;
    const sf_actor *actors = sc->actors;
    const int *objs_idx = sc->objs_idx, *shd_idx = sc->shd_idx;
    const int nobjs = sc->nobjs, nshd = sc->nshd, player_pos = sc->player_pos, ppx = sc->ppx, ppy = sc->ppy;
    const int cam_x = sc->cam_x, cam_y = sc->cam_y + b0;
    sf_surface band = band_of(sc->dst, b0, b1), *dst = &band;
    if (sc->ground) draw_ground_band(sc->dst, map, sc->cam_x, sc->cam_y, b0, b1);

    /* Four passes: underlay shadows, underlay objects, normal shadows, normal objects. */
    for (int underlay = 1; underlay >= 0; underlay--) {
        for (int i = 0; i < nshd; i++) {
            int id = shd_idx[i], cls = 0;
            if (id >= 0) {
                const sf_obj *o = &obl->objs[id];
                if ((obj_layer(o->flags) > 0) != underlay) continue;
                int px, py;
                sf_obl_world_to_pixel(o->x, o->y, &px, &py);
                sf_draw_pattern(dst, sf_map_slot(map, o->slot + 1), o->pattern,
                                px - cam_x, py - cam_y, -1); /* the pattern's own palette: Sstone.sdw has none, so no shadow */
            } else if ((a_floor_or_cls(actors, id, &cls) != 0) == underlay) {
                const sf_actor *a = &actors[entry_actor(id, &cls)];
                int px, py;
                sf_obl_world_to_pixel(a->x + a->dx, a->y + a->dy, &px, &py);
                if (a->caf) {
                    int fl = a->floor ? 0 : cls ? cls << SF_DRAW_CLASS_SHIFT : SF_DRAW_NORMAL_ONLY;
                    sf_draw_caf_frame_fx(dst, a->caf, a->sprites, a->shadow, a->anim, a->dir, a->frame,
                                         px - cam_x, py - cam_y, a->layer_mask, 1, NULL, NULL, 0, fl, 1000);
                } else if (a->shadow) {
                    sf_draw_pattern(dst, a->shadow, a->frame, px - cam_x, py - cam_y, -1);
                }
            }
        }
        for (int i = 0; i < nobjs; i++) {
            int id = objs_idx[i], cls = 0;
            if (id >= 0) {
                const sf_obj *o = &obl->objs[id];
                if ((obj_layer(o->flags) > 0) != underlay) continue;
                int px, py;
                sf_obl_world_to_pixel(o->x, o->y, &px, &py);
                int dy_h = sf_obl_height_offset(o->height);
                int alpha = o->trans;
                int fade = 1000; /* the display cell's own opacity */
                if (g_fade_occluders && !underlay && i > player_pos && !(o->flags & SF_OBJ_NOFADE)) {
                    const sf_upd *u = sf_map_slot(map, o->slot);
                    if (u && o->pattern >= 0 && o->pattern < u->npatterns) {
                        const sf_pattern *pt = &u->patterns[o->pattern];
                        int ol = px + pt->rect[0], orr = ol + pt->rect[2] - 1;
                        int ot = py - dy_h + pt->rect[1], ob = ot + pt->rect[3] - 1;
                        if (ol < ppx + 25 && orr >= ppx - 25 && ot < ppy && ob >= ppy - 60) /* 0x10005a00: the far edges are out */
                            fade = 500; /* 0x4032c0 sets the display CELL's opacity to 500; OBJECT::SetPacket draws trunc(trans * 500 / 1000) */
                    }
                }
                sf_draw_pattern_tinted(dst, sf_map_slot(map, o->slot), o->pattern,
                                       px - cam_x, py - dy_h - cam_y,
                                       o->palette, alpha * fade / 1000, o->tint);
            } else if ((a_floor_or_cls(actors, id, &cls) != 0) == underlay) {
                const sf_actor *a = &actors[entry_actor(id, &cls)];
                int px, py;
                sf_obl_world_to_pixel(a->x + a->dx, a->y + a->dy, &px, &py);
                int aalpha = a->alpha > 0 ? a->alpha : 1000;
                int fade = 1000; /* the display cell's own opacity (0x4032c0) */
                if (g_fade_occluders && !underlay && i > player_pos && a->fadeable) {
                    /* 0x4032c0 again, for a scenario object of class 0 (+0xe0 != 1, status bit
                     * 0x2000 clear) drawn after the player: its translucency is set to 500 */
                    int ol, ot, orr, ob;
                    if (actor_frame_rect(a, px, py - sf_obl_height_offset((int16_t)a->height), &ol, &ot, &orr, &ob) &&
                        ol < ppx + 25 && orr >= ppx - 25 && ot < ppy && ob >= ppy - 60)
                        fade = 500;
                }
                if (a->caf) {
                    draw_caf_frame_cell(dst, a->caf, a->sprites, a->shadow,
                                        a->anim, a->dir, a->frame,
                                        px - cam_x,
                                        py - sf_obl_height_offset((int16_t)a->height) - cam_y,
                                        a->layer_mask, 0, a->tint,
                                        a->layer_tint, a->nlayer_tint,
                                        (a->grey ? SF_DRAW_GREY : 0) |
                                            (a->add ? SF_DRAW_ADD : 0) |
                                            (a->floor ? 0 : cls ? cls << SF_DRAW_CLASS_SHIFT : SF_DRAW_NORMAL_ONLY),
                                        aalpha, fade);
                } else if (a->add) {
                    sf_draw_pattern_add(dst, a->sprites, a->frame, px - cam_x,
                                        py - sf_obl_height_offset((int16_t)a->height) - cam_y,
                                        -1, aalpha * fade / 1000, a->tint);
                } else {
                    sf_draw_pattern_tinted(dst, a->sprites, a->frame, px - cam_x,
                                           py - sf_obl_height_offset((int16_t)a->height) - cam_y,
                                           -1, aalpha * fade / 1000, a->tint);
                }
            }
        }
    }
}

/* What of the map and the actors is in the view dst at (cam_x, cam_y), in drawing order. 0, or -1 without memory;
 * the two lists are the caller's to free either way. */
static int scene_collect(scene_lists *out, sf_surface *dst, const sf_map *map, const sf_actor *actors,
                         int nactors, int cam_x, int cam_y, int ground, int sorted) {
    int rc = -1;
    const sf_obl *obl = map->has_obl ? &map->obl : NULL;
    int obl_count = obl ? obl->count : 0;

    int *objs_idx = NULL, nobjs = 0, cap_objs = 0;
    int *shd_idx = NULL, nshd = 0, cap_shd = 0;
    int player_pos = 0, ppx = 0, ppy = 0;

    for (int i = 0; i < obl_count; i++) {
        const sf_obj *o = &obl->objs[i];
        if (o->slot < 0) continue;
        int px, py;
        sf_obl_world_to_pixel(o->x, o->y, &px, &py);

        const sf_upd *u = sf_map_slot(map, o->slot);
        if (u && o->pattern >= 0 && o->pattern < u->npatterns) {
            const sf_pattern *pt = &u->patterns[o->pattern];
            if (pt->rect[2] > 0 && pt->rect[3] > 0) {
                int dy_h = sf_obl_height_offset(o->height);
                int left = px + pt->rect[0], right = left + pt->rect[2];
                int top = py - dy_h + pt->rect[1], bottom = top + pt->rect[3];
                if (left < cam_x + dst->w - 1 && right > cam_x &&
                    top < cam_y + dst->h - 1 && bottom > cam_y) {
                    if (push_idx(&objs_idx, &nobjs, &cap_objs, i) < 0) goto cleanup;
                }
            }
        }

        if (o->flags & SF_OBJ_SHADOW) {
            const sf_upd *su = sf_map_slot(map, o->slot + 1);
            if (su && su->kind == SF_UPD_SHADOW && o->pattern >= 0 && o->pattern < su->npatterns) {
                const sf_pattern *pt = &su->patterns[o->pattern];
                if (pt->rect[2] > 0 && pt->rect[3] > 0) {
                    int left = px + pt->rect[0], right = left + pt->rect[2];
                    int top = py + pt->rect[1], bottom = top + pt->rect[3];
                    if (left < cam_x + dst->w - 1 && right > cam_x &&
                        top < cam_y + dst->h - 1 && bottom > cam_y) {
                        if (push_idx(&shd_idx, &nshd, &cap_shd, i) < 0) goto cleanup;
                    }
                }
            }
        }
    }

    for (int k = nactors - 1; k >= 0; k--) { /* the frame's block takes each new object at its head */
        const sf_actor *a = &actors[k];
        if (!a->sprites) continue;
        int px, py;
        sf_obl_world_to_pixel(a->x + a->dx, a->y + a->dy, &px, &py);
        int body = 0, shade = 0;
        actor_in_view(a, px, py, cam_x, cam_y, dst->w, dst->h, &body, &shade);
        int id = -(k + 1);
        unsigned bc = actor_classes(a, 0), sc = actor_classes(a, 1);
        /* one screen object per cell (SetObject 0x10001e50): no standing cell, no class-0 entry (a fallen
         * player's last frame is wholly underlay, so everything after it is "after the player", 0x4032c0) */
        int standing = !a->caf || a->floor || (bc & 1u);
        if (body && standing && push_idx(&objs_idx, &nobjs, &cap_objs, id) < 0) goto cleanup;
        if (shade && push_idx(&shd_idx, &nshd, &cap_shd, id) < 0) goto cleanup;
        if (a->floor) continue; /* a floor object is wholly underlay, in its own class */
        for (int c = 1; c <= 3; c++) {
            int uid = -(ACT_UNDER + c * ACT_CLS + k + 1);
            if (body && (bc >> c & 1) && push_idx(&objs_idx, &nobjs, &cap_objs, uid) < 0) goto cleanup;
            if (shade && (sc >> c & 1) && push_idx(&shd_idx, &nshd, &cap_shd, uid) < 0) goto cleanup;
        }
    }

    const sf_obj *obl_objs = obl ? obl->objs : NULL;
    if (!sorted) {
        sort_obj_list(obl_objs, actors, shd_idx, nshd);
        sort_obj_list(obl_objs, actors, objs_idx, nobjs);
        if (g_sort_props && obl) sort_ground_items(map, actors, objs_idx, nobjs);
    }

    /* 0x4032c0 walks the whole list and keeps the LAST cell of the local player, of any class */
    int local = 0;
    player_pos = nobjs;
    while (local < nactors && !actors[local].is_player) local++; /* the local player is the first one */
    for (int i = 0; i < nobjs; i++) {
        if (objs_idx[i] < 0) {
            int pc;
            const sf_actor *a = &actors[entry_actor(objs_idx[i], &pc)];
            if (a == &actors[local] || a->is_player == 2) {
                player_pos = i;
                sf_obl_world_to_pixel(a->x + a->dx, a->y + a->dy, &ppx, &ppy);
            }
        }
    }

    rc = 0;
cleanup:
    *out = (scene_lists){ dst, map, actors, cam_x, cam_y, ground, objs_idx, shd_idx, nobjs, nshd, player_pos, ppx, ppy };
    return rc;
}

static void draw_scene_objects(sf_surface *dst, const sf_map *map, const sf_actor *actors,
                               int nactors, int cam_x, int cam_y, int ground, int sorted, sf_par_fn par) {
    scene_lists sc;
    if (scene_collect(&sc, dst, map, actors, nactors, cam_x, cam_y, ground, sorted) == 0) {
        if (par) par(dst->h, paint_scene_band, &sc);
        else paint_scene_band(&sc, 0, dst->h);
    }
    free(sc.objs_idx);
    free(sc.shd_idx);
}

void sf_draw_objects(sf_surface *dst, const sf_map *map, int cam_x, int cam_y) {
    draw_scene_objects(dst, map, NULL, 0, cam_x, cam_y, 0, 0, NULL);
}

void sf_sort_objects(sf_obj *objs, int n) {
    int *idx = malloc((size_t)(n > 0 ? n : 1) * sizeof *idx);
    sf_obj *was = malloc((size_t)(n > 0 ? n : 1) * sizeof *was);
    if (idx && was && n > 0) {
        for (int i = 0; i < n; i++) idx[i] = i;
        memcpy(was, objs, (size_t)n * sizeof *was);
        sort_obj_list(was, NULL, idx, n);
        for (int i = 0; i < n; i++) objs[i] = was[idx[i]];
    }
    free(idx);
    free(was);
}

void sf_draw_backdrop(sf_surface *dst, const sf_map *land, int cam_x, int cam_y, sf_par_fn par) {
    draw_scene_objects(dst, land, NULL, 0, cam_x, cam_y, 1, 1, par);
}

void sf_draw_scene(sf_surface *dst, const sf_map *map, const sf_actor *actors, int nactors,
                   int cam_x, int cam_y, int ground, sf_par_fn par) {
    draw_scene_objects(dst, map, actors, nactors, cam_x, cam_y, ground, 0, par);
}

/* ---- OpenSF: the world reduced n times, kept in tiles ----
 * Far out the view is up to 64 times the screen's pixels, nearly all the same as a frame ago. The screen is made of
 * tiles of TILE x TILE world pixels, each drawn at full size, averaged and kept with a hash of what moves on it
 * (the actors that touch it, as they are drawn; the player's place where he may fade the scenery); only a tile
 * whose hash changed is drawn again. The grid wraps around, so a moving camera costs the tiles that come into view. */
enum { TILE = 128 };
typedef struct { int l, t, r, b; } pxbox; /* r and b are one past the edge */
typedef struct { int tx, ty; uint64_t key; } ztile; /* key 0: not drawn yet */

static struct {
    const sf_map *map, *land;
    int n, gw, gh, trans, fade;
    uint32_t *px;                 /* gw * gh tiles of (TILE / n)^2 pixels */
    ztile *tile;
    uint64_t *want;
    int *todo;
    pxbox *land_box, *land_shade; /* per object of the land */
} g_zt;

typedef struct {
    const scene_lists *sc;
    const pxbox *obox, *sbox;     /* per entry of the two lists */
    const sf_actor *actors;
    int nactors, tx0, ty0;
} zt_job;

static void box_join(pxbox *a, pxbox b) {
    if (b.l >= b.r || b.t >= b.b) return;
    if (a->l >= a->r || a->t >= a->b) { *a = b; return; }
    if (b.l < a->l) a->l = b.l;
    if (b.t < a->t) a->t = b.t;
    if (b.r > a->r) a->r = b.r;
    if (b.b > a->b) a->b = b.b;
}

static int box_meets(const pxbox *a, int l, int t, int size) {
    return a->l < l + size && a->r > l && a->t < t + size && a->b > t;
}

/* Every pixel the pattern can paint with its anchor at (ax, ay). */
static pxbox pattern_box(const sf_upd *u, int index, int ax, int ay) {
    pxbox b = { 0, 0, 0, 0 };
    if (!u || index < 0 || index >= u->npatterns) return b;
    const sf_pattern *pt = &u->patterns[index];
    for (int e = 0; e < pt->nentries; e++) {
        const sf_entry *en = &pt->entries[e];
        if (en->part < 0) break;
        const sf_part *p = &u->parts[en->part];
        int w = (int)((int64_t)en->c * p->w / 1000), h = (int)((int64_t)en->d * p->h / 1000);
        box_join(&b, (pxbox){ ax + en->x, ay + en->y, ax + en->x + w, ay + en->y + h });
    }
    return b;
}

static pxbox object_box(const sf_map *map, const sf_obj *o, int shade) {
    int px, py;
    sf_obl_world_to_pixel(o->x, o->y, &px, &py);
    return pattern_box(sf_map_slot(map, o->slot + (shade ? 1 : 0)), o->pattern, px, py - (shade ? 0 : sf_obl_height_offset(o->height)));
}

static pxbox actor_box(const sf_actor *a) {
    pxbox b = { 0, 0, 0, 0 };
    int px, py, lift = sf_obl_height_offset((int16_t)a->height);
    sf_obl_world_to_pixel(a->x + a->dx, a->y + a->dy, &px, &py);
    if (!a->caf) {
        b = pattern_box(a->sprites, a->frame, px, py - lift);
        box_join(&b, pattern_box(a->shadow, a->frame, px, py));
        return b;
    }
    if (a->anim < 0 || a->anim >= a->caf->nanims || a->dir < 0 || a->dir >= SF_CAF_CHARTS) return b;
    const sf_caf_chart *ch = &a->caf->anims[a->anim].charts[a->dir];
    int frame = sf_caf_wrap_frame(a->caf, a->anim, a->dir, a->frame);
    for (int l = 0; l < ch->nlayers; l++) {
        if (frame < 0 || frame >= ch->layers[l].ncells) continue;
        const sf_caf_cell *c = &ch->layers[l].cells[frame];
        int shade = (c->status & SF_CELL_SHADOW) != 0;
        box_join(&b, pattern_box(shade ? a->shadow : a->sprites, c->object, px, py - (shade ? 0 : lift)));
    }
    return b;
}

static uint64_t hash_in(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    while (n--) h = (h ^ *b++) * 0x100000001B3u;
    return h;
}
static uint64_t hash_int(uint64_t h, int64_t v) { return hash_in(h, &v, sizeof v); }

/* Everything the painting of an actor reads. */
static uint64_t actor_hash(const sf_actor *a) {
    uint64_t h = 0xCBF29CE484222325u;
    const int64_t v[] = { a->x, a->y, a->dx, a->dy, a->rect[0], a->rect[1], a->rect[2], a->rect[3], (intptr_t)a->caf,
                          (intptr_t)a->sprites, (intptr_t)a->shadow, a->anim, a->dir, a->frame, a->layer_mask, a->is_player,
                          a->fadeable, a->floor, a->ground_item, a->add, a->height, a->grey, a->alpha, a->nlayer_tint };
    h = hash_in(h, v, sizeof v);
    if (a->tint) h = hash_in(h, a->tint, 3 * sizeof *a->tint);
    if (a->layer_tint && a->nlayer_tint > 0) h = hash_in(h, a->layer_tint, (size_t)a->nlayer_tint * sizeof *a->layer_tint);
    return h;
}

static int div_floor(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int wrap(int a, int n) { return a - div_floor(a, n) * n; }

/* Mixes v into the wanted hash of each tile of the view the box touches. */
static void zt_mark(const pxbox *b, uint64_t v, int tx0, int ty0) {
    if (b->l >= b->r || b->t >= b->b) return;
    int x0 = div_floor(b->l, TILE), x1 = div_floor(b->r - 1, TILE), y0 = div_floor(b->t, TILE), y1 = div_floor(b->b - 1, TILE);
    if (x0 < tx0) x0 = tx0;
    if (y0 < ty0) y0 = ty0;
    if (x1 >= tx0 + g_zt.gw) x1 = tx0 + g_zt.gw - 1;
    if (y1 >= ty0 + g_zt.gh) y1 = ty0 + g_zt.gh - 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            uint64_t *w = &g_zt.want[(y - ty0) * g_zt.gw + x - tx0];
            *w = hash_int(*w, (int64_t)v);
        }
}

/* The ground of one tile. The chips around it count too: a chip's picture may be larger than its cell. */
static void zt_ground(sf_surface *dst, const sf_map *map, int cam_x, int cam_y) {
    if (!map->has_gnd) return;
    const sf_gnd *g = &map->gnd;
    for (int y = div_floor(cam_y, g->chip_h) - 2; y <= div_floor(cam_y + TILE, g->chip_h) + 1; y++)
        for (int x = div_floor(cam_x, g->chip_w) - 2; x <= div_floor(cam_x + TILE, g->chip_w) + 1; x++) {
            if (x < 0 || y < 0 || x >= g->w || y >= g->h) continue;
            const sf_gnd_cell *c = sf_gnd_at(g, x, y);
            const sf_upd *u = c && (int16_t)c->file >= 0 ? sf_map_slot(map, c->file) : NULL;
            if (u) sf_draw_pattern_nokey(dst, u, c->pattern, x * g->chip_w - cam_x, y * g->chip_h - cam_y, -1, 1000, NULL);
        }
}

/* The entries of a list that touch the tile, in order. */
static int zt_pick(int *out, const int *list, const pxbox *box, int n, int l, int t) {
    int k = 0;
    for (int i = 0; i < n; i++)
        if (box_meets(&box[i], l, t, TILE)) out[k++] = list ? list[i] : i;
    return k;
}

static void zt_draw(void *arg, int i0, int i1) {
    const zt_job *j = arg;
    const scene_lists *sc = j->sc;
    const int n = g_zt.n, s = TILE / n, nland = g_zt.land && g_zt.land->has_obl ? g_zt.land->obl.count : 0;
    int cap = sc->nobjs > sc->nshd ? sc->nobjs : sc->nshd;
    if (cap < nland) cap = nland;
    int *idx = malloc((size_t)(cap + 1) * 2 * sizeof *idx);
    if (!idx) return; /* the tiles keep their old hash and are tried again */
    for (int i = i0; i < i1; i++) {
        uint32_t buf[TILE * TILE];
        sf_surface t = { buf, TILE, TILE, TILE };
        const int at = g_zt.todo[i], tx = j->tx0 + at % g_zt.gw, ty = j->ty0 + at / g_zt.gw, cx = tx * TILE, cy = ty * TILE;
        for (int k = 0; k < TILE * TILE; k++) buf[k] = 0xFF000000u;
        scene_lists one = *sc;
        one.dst = &t;
        one.cam_x = cx;
        one.cam_y = cy;
        one.ground = 0;
        one.objs_idx = idx;
        one.shd_idx = idx + cap + 1;
        zt_ground(&t, g_zt.land ? g_zt.land : sc->map, cx, cy);
        if (nland) {
            scene_lists b = one;
            b.map = g_zt.land;
            b.nobjs = zt_pick(b.objs_idx, NULL, g_zt.land_box, nland, cx, cy);
            b.nshd = zt_pick(b.shd_idx, NULL, g_zt.land_shade, nland, cx, cy);
            b.player_pos = b.nobjs;
            paint_scene_band(&b, 0, TILE);
        }
        /* "after the player" in the whole list, counted in this tile's; the full pick then starts with the same entries */
        one.player_pos = zt_pick(one.objs_idx, sc->objs_idx, j->obox,
                                 sc->player_pos < sc->nobjs ? sc->player_pos + 1 : sc->nobjs, cx, cy) - 1;
        one.nobjs = zt_pick(one.objs_idx, sc->objs_idx, j->obox, sc->nobjs, cx, cy);
        one.nshd = zt_pick(one.shd_idx, sc->shd_idx, j->sbox, sc->nshd, cx, cy);
        paint_scene_band(&one, 0, TILE);
        const int slot = wrap(ty, g_zt.gh) * g_zt.gw + wrap(tx, g_zt.gw), sh = n == 2 ? 2 : n == 4 ? 4 : 6; /* log2(n * n) */
        uint32_t *out = g_zt.px + (long)slot * s * s;
        for (int y = 0; y < s; y++)
            for (int x = 0; x < s; x++) {
                uint32_t rb = 0, g = 0; /* 64 values of 8 bits fit the 16 bits each channel has */
                for (int k = 0; k < n; k++) {
                    const uint32_t *p = buf + (y * n + k) * TILE + x * n;
                    for (int q = 0; q < n; q++) { rb += p[q] & 0xFF00FFu; g += p[q] >> 8 & 0xFFu; }
                }
                *out++ = 0xFF000000u | (rb >> sh & 0xFF00FFu) | (g >> sh) << 8;
            }
        g_zt.tile[slot] = (ztile){ tx, ty, g_zt.want[at] };
    }
    free(idx);
}

void sf_zoomed_reset(void) {
    free(g_zt.px);
    free(g_zt.tile);
    free(g_zt.want);
    free(g_zt.todo);
    free(g_zt.land_box);
    free(g_zt.land_shade);
    memset(&g_zt, 0, sizeof g_zt);
}

static int zt_setup(int n, int gw, int gh, const sf_map *map, const sf_map *land) {
    if (g_zt.n == n && g_zt.gw == gw && g_zt.gh == gh && g_zt.map == map && g_zt.land == land &&
        g_zt.trans == g_shadow_trans && g_zt.fade == g_fade_occluders) return 0;
    sf_zoomed_reset();
    const int nland = land && land->has_obl ? land->obl.count : 0;
    const size_t tiles = (size_t)gw * (size_t)gh, s = (size_t)(TILE / n);
    g_zt.px = malloc(tiles * s * s * sizeof *g_zt.px);
    g_zt.tile = calloc(tiles, sizeof *g_zt.tile);
    g_zt.want = malloc(tiles * sizeof *g_zt.want);
    g_zt.todo = malloc(tiles * sizeof *g_zt.todo);
    g_zt.land_box = malloc((size_t)(nland + 1) * sizeof *g_zt.land_box);
    g_zt.land_shade = calloc((size_t)(nland + 1), sizeof *g_zt.land_shade);
    if (!g_zt.px || !g_zt.tile || !g_zt.want || !g_zt.todo || !g_zt.land_box || !g_zt.land_shade) { sf_zoomed_reset(); return -1; }
    for (int i = 0; i < nland; i++) {
        const sf_obj *o = &land->obl.objs[i];
        g_zt.land_box[i] = object_box(land, o, 0);
        const sf_upd *su = sf_map_slot(land, o->slot + 1);
        if ((o->flags & SF_OBJ_SHADOW) && su && su->kind == SF_UPD_SHADOW) g_zt.land_shade[i] = object_box(land, o, 1);
    }
    g_zt.n = n;
    g_zt.gw = gw;
    g_zt.gh = gh;
    g_zt.map = map;
    g_zt.land = land;
    g_zt.trans = g_shadow_trans;
    g_zt.fade = g_fade_occluders;
    return 0;
}

int sf_draw_zoomed(sf_surface *dst, int n, const sf_map *map, const sf_map *land, const sf_actor *actors, int nactors,
                   int cam_x, int cam_y, sf_par_fn par) {
    const int s = TILE / n;
    if (zt_setup(n, (dst->w + s - 1) / s + 1, (dst->h + s - 1) / s + 1, map, land) != 0) return -1;
    const int gw = g_zt.gw, gh = g_zt.gh, tx0 = div_floor(cam_x, TILE), ty0 = div_floor(cam_y, TILE);

    for (int i = 0; i < gw * gh; i++) g_zt.want[i] = 1;
    const sf_actor *me = NULL;
    for (int k = 0; k < nactors; k++) {
        if (!actors[k].sprites) continue;
        if (!me && actors[k].is_player) me = &actors[k];
        pxbox b = actor_box(&actors[k]);
        zt_mark(&b, actor_hash(&actors[k]), tx0, ty0);
    }
    if (me && g_fade_occluders) { /* what may fade in front of the player depends on where he stands */
        int px, py;
        sf_obl_world_to_pixel(me->x, me->y, &px, &py);
        const uint64_t at = hash_int(hash_int(0xCBF29CE484222325u, me->x), me->y);
        const int no = map->has_obl ? map->obl.count : 0;
        for (int i = 0; i < no + nactors; i++) {
            if (i < no ? (map->obl.objs[i].flags & SF_OBJ_NOFADE) != 0 : !actors[i - no].fadeable) continue;
            pxbox b = i < no ? object_box(map, &map->obl.objs[i], 0) : actor_box(&actors[i - no]);
            if (b.l <= px + 25 && b.r > px - 25 && b.t <= py && b.b > py - 60) zt_mark(&b, at, tx0, ty0);
        }
    }

    int ntodo = 0;
    for (int i = 0; i < gw * gh; i++) {
        const int tx = tx0 + i % gw, ty = ty0 + i / gw;
        const ztile *z = &g_zt.tile[wrap(ty, gh) * gw + wrap(tx, gw)];
        if (z->key != g_zt.want[i] || z->tx != tx || z->ty != ty) g_zt.todo[ntodo++] = i;
    }
    if (ntodo) {
        sf_surface view = { NULL, gw * TILE, gh * TILE, gw * TILE };
        scene_lists sc;
        int ok = scene_collect(&sc, &view, map, actors, nactors, tx0 * TILE, ty0 * TILE, 0, 0) == 0;
        pxbox *box = ok ? malloc((size_t)(sc.nobjs + sc.nshd + 1) * sizeof *box) : NULL;
        for (int i = 0; box && i < sc.nobjs + sc.nshd; i++) {
            const int shade = i >= sc.nobjs, id = shade ? sc.shd_idx[i - sc.nobjs] : sc.objs_idx[i];
            int cls;
            box[i] = id >= 0 ? object_box(map, &map->obl.objs[id], shade) : actor_box(&actors[entry_actor(id, &cls)]);
        }
        if (box) {
            zt_job job = { &sc, box, box + sc.nobjs, actors, nactors, tx0, ty0 };
            if (par) par(ntodo, zt_draw, &job);
            else zt_draw(&job, 0, ntodo);
        }
        free(box);
        free(sc.objs_idx);
        free(sc.shd_idx);
    }

    const int ox = (cam_x - tx0 * TILE) / n, oy = (cam_y - ty0 * TILE) / n; /* the camera is a multiple of n */
    for (int y = 0; y < dst->h; y++)
        for (int x = 0; x < dst->w;) {
            const int vx = x + ox, vy = y + oy, in = vx % s, w = s - in < dst->w - x ? s - in : dst->w - x;
            const int slot = wrap(ty0 + vy / s, gh) * gw + wrap(tx0 + vx / s, gw);
            memcpy(dst->px + (long)y * dst->pitch + x, g_zt.px + (long)slot * s * s + (vy % s) * s + in, (size_t)w * sizeof *dst->px);
            x += w;
        }
    return 0;
}
