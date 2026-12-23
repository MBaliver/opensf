#include "nav.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

static int floordiv32(int64_t a, int64_t b) {
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return (int)q;
}

void sf_nav_world_to_cell(const sf_nav *nav, int32_t wx, int32_t wy, int *jx, int *jy) {
    *jx = floordiv32(wx, nav->mag_x);
    *jy = floordiv32(wy, nav->mag_y);
}

void sf_nav_cell_center(const sf_nav *nav, int jx, int jy, int32_t *wx, int32_t *wy) {
    *wx = (int32_t)((int64_t)jx * nav->mag_x + nav->mag_x / 2);
    *wy = (int32_t)((int64_t)jy * nav->mag_y + nav->mag_y / 2);
}

int sf_nav_cell_walkable(const sf_nav *nav, int jx, int jy) {
    if (!nav->blocked) return 0;
    int lx = jx - nav->x0, ly = jy - nav->y0;
    if (lx < 0 || ly < 0 || lx >= nav->w || ly >= nav->h) return 0;
    return nav->blocked[(size_t)ly * nav->w + lx] == 0;
}

int sf_nav_world_walkable(const sf_nav *nav, int32_t wx, int32_t wy) {
    int jx, jy;
    sf_nav_world_to_cell(nav, wx, wy, &jx, &jy);
    return sf_nav_cell_walkable(nav, jx, jy);
}

static void cell_bounds(const sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                        int *out_cx0, int *out_cy0, int *out_cx1, int *out_cy1) {
    int cx0, cy0, cx1, cy1;
    sf_nav_world_to_cell(nav, x0, y0, &cx0, &cy0);
    sf_nav_world_to_cell(nav, x1, y1, &cx1, &cy1);
    if (cx0 > cx1) { int t = cx0; cx0 = cx1; cx1 = t; }
    if (cy0 > cy1) { int t = cy0; cy0 = cy1; cy1 = t; }
    *out_cx0 = cx0;
    *out_cy0 = cy0;
    *out_cx1 = cx1;
    *out_cy1 = cy1;
}

static void block_rect_grid(const sf_nav *nav, uint8_t *grid,
                            int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    if (!nav || !grid) return;
    int cx0, cy0, cx1, cy1;
    cell_bounds(nav, x0, y0, x1, y1, &cx0, &cy0, &cx1, &cy1);
    if (cx0 < nav->x0) cx0 = nav->x0;
    if (cy0 < nav->y0) cy0 = nav->y0;
    if (cx1 >= nav->x0 + nav->w) cx1 = nav->x0 + nav->w - 1;
    if (cy1 >= nav->y0 + nav->h) cy1 = nav->y0 + nav->h - 1;
    for (int cy = cy0; cy <= cy1; cy++)
        for (int cx = cx0; cx <= cx1; cx++)
            grid[(size_t)(cy - nav->y0) * nav->w + (cx - nav->x0)] = 1;
}

static int box_walkable(const sf_nav *nav, const uint8_t *grid,
                        int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    if (!nav || !grid) return 0;
    int cx0, cy0, cx1, cy1;
    cell_bounds(nav, x0, y0, x1, y1, &cx0, &cy0, &cx1, &cy1);
    if (cx0 < nav->x0 || cy0 < nav->y0 || cx1 >= nav->x0 + nav->w || cy1 >= nav->y0 + nav->h)
        return 0;
    for (int cy = cy0; cy <= cy1; cy++)
        for (int cx = cx0; cx <= cx1; cx++)
            if (grid[(size_t)(cy - nav->y0) * nav->w + (cx - nav->x0)] != 0)
                return 0;
    return 1;
}

int sf_nav_box_walkable(const sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    return box_walkable(nav, nav ? nav->blocked : NULL, x0, y0, x1, y1);
}

int sf_nav_proj_box_walkable(const sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    return box_walkable(nav, nav ? nav->proj_blocked : NULL, x0, y0, x1, y1);
}

void sf_nav_block_rect(sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    sf_nav_block_rect_shots(nav, x0, y0, x1, y1, 0);
}

void sf_nav_block_rect_shots(sf_nav *nav, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int pass_shots) {
    if (!nav) return;
    block_rect_grid(nav, nav->blocked, x0, y0, x1, y1);
    if (!pass_shots) block_rect_grid(nav, nav->proj_blocked, x0, y0, x1, y1);
    if (nav->ndyn == nav->dyn_cap) {
        int cap = nav->dyn_cap ? nav->dyn_cap * 2 : 64;
        sf_nav_rect *n = realloc(nav->dyn, (size_t)cap * sizeof *n);
        if (!n) return;
        nav->dyn = n;
        nav->dyn_cap = cap;
    }
    nav->dyn[nav->ndyn++] = (sf_nav_rect){ x0, y0, x1, y1, pass_shots };
}

void sf_nav_reset_dynamic(sf_nav *nav) {
    if (!nav || !nav->blocked || !nav->base_blocked) return;
    memcpy(nav->blocked, nav->base_blocked, (size_t)nav->w * nav->h);
    nav->ndyn = 0;
    if (nav->proj_blocked && nav->proj_base_blocked)
        memcpy(nav->proj_blocked, nav->proj_base_blocked, (size_t)nav->w * nav->h);
}

int sf_nav_build(sf_nav *nav, const sf_map *map) {
    memset(nav, 0, sizeof *nav);
    if (!map->has_gnd || !map->gnd.judge || map->gnd.judge_w <= 0 || map->gnd.judge_h <= 0)
        return -1;
    const sf_gnd *g = &map->gnd;
    nav->w = g->judge_w;
    nav->h = g->judge_h;
    nav->x0 = g->judge_x0;
    nav->y0 = g->judge_y0;
    nav->mag_x = g->mag_x > 0 ? g->mag_x : 160;
    nav->mag_y = g->mag_y > 0 ? g->mag_y : 160;

    size_t n = (size_t)nav->w * nav->h;
    nav->blocked = calloc(n, 1);
    nav->base_blocked = calloc(n, 1);
    nav->proj_blocked = calloc(n, 1);
    nav->proj_base_blocked = calloc(n, 1);
    nav->attr = calloc(n, 1);
    if (!nav->blocked || !nav->base_blocked || !nav->proj_blocked || !nav->proj_base_blocked || !nav->attr) {
        sf_nav_free(nav);
        return -1;
    }

    for (size_t i = 0; i < n; i++) {
        nav->attr[i] = (uint8_t)(g->judge[i] & 3);
        nav->blocked[i] = (g->judge[i] & 1) ? 1 : 0;
        nav->proj_blocked[i] = ((g->judge[i] & 1) && !(g->judge[i] & 2)) ? 1 : 0;
    }

    if (map->has_obl) {
        int nw = 0;
        for (int i = 0; i < map->obl.count; i++)
            if (map->obl.objs[i].flags & SF_OBJ_JUDGE) nw++;
        nav->walls = nw ? calloc((size_t)nw, sizeof *nav->walls) : NULL;
        if (nw && !nav->walls) {
            sf_nav_free(nav);
            return -1;
        }
        for (int i = 0; i < map->obl.count; i++) {
            const sf_obj *o = &map->obl.objs[i];
            if (!(o->flags & SF_OBJ_JUDGE)) continue;
            nav->walls[nav->nwalls++] = (sf_nav_rect){ o->x + o->rect[0], o->y + o->rect[1],
                                                       o->x + o->rect[2], o->y + o->rect[3],
                                                       (o->flags & SF_OBJ_PASSABLE) != 0 };
            block_rect_grid(nav, nav->blocked, o->x + o->rect[0], o->y + o->rect[1],
                            o->x + o->rect[2], o->y + o->rect[3]);
            if (!(o->flags & SF_OBJ_PASSABLE))
                block_rect_grid(nav, nav->proj_blocked, o->x + o->rect[0], o->y + o->rect[1],
                                o->x + o->rect[2], o->y + o->rect[3]);
        }
    }
    memcpy(nav->base_blocked, nav->blocked, n);
    memcpy(nav->proj_base_blocked, nav->proj_blocked, n);
    if (sf_nav_index_build(nav) < 0) {
        sf_nav_free(nav);
        return -1;
    }
    return 0;
}

void sf_nav_free(sf_nav *nav) {
    sf_nav_index_free(nav);
    free(nav->blocked);
    free(nav->base_blocked);
    free(nav->proj_blocked);
    free(nav->proj_base_blocked);
    free(nav->attr);
    free(nav->walls);
    free(nav->dyn);
    memset(nav, 0, sizeof *nav);
}

int sf_nav_nearest_walkable(const sf_nav *nav, int jx, int jy, int max_radius,
                            int *out_jx, int *out_jy) {
    if (sf_nav_cell_walkable(nav, jx, jy)) {
        *out_jx = jx;
        *out_jy = jy;
        return 1;
    }
    int best_d2 = INT_MAX, bx = 0, by = 0, found = 0;
    for (int r = 1; r <= max_radius; r++) {
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if (dx != -r && dx != r && dy != -r && dy != r) continue;
                int nx = jx + dx, ny = jy + dy;
                if (!sf_nav_cell_walkable(nav, nx, ny)) continue;
                int d2 = dx * dx + dy * dy;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    bx = nx;
                    by = ny;
                    found = 1;
                }
            }
        }
        if (found) {
            *out_jx = bx;
            *out_jy = by;
            return 1;
        }
    }
    return 0;
}

int sf_nav_los(const sf_nav *nav, int jx0, int jy0, int jx1, int jy1) {
    int dx = jx1 - jx0, dy = jy1 - jy0;
    int sx = dx > 0 ? 1 : -1;
    int sy = dy > 0 ? 1 : -1;
    int adx = dx < 0 ? -dx : dx;
    int ady = dy < 0 ? -dy : dy;
    int x = jx0, y = jy0;
    if (!sf_nav_cell_walkable(nav, x, y)) return 0;

    if (adx >= ady) {
        int err = adx / 2;
        for (int i = 0; i < adx; i++) {
            err += ady;
            if (err >= adx) {
                err -= adx;
                if (!sf_nav_cell_walkable(nav, x + sx, y) ||
                    !sf_nav_cell_walkable(nav, x, y + sy))
                    return 0;
                y += sy;
            }
            x += sx;
            if (!sf_nav_cell_walkable(nav, x, y)) return 0;
        }
    } else {
        int err = ady / 2;
        for (int i = 0; i < ady; i++) {
            err += adx;
            if (err >= ady) {
                err -= ady;
                if (!sf_nav_cell_walkable(nav, x + sx, y) ||
                    !sf_nav_cell_walkable(nav, x, y + sy))
                    return 0;
                x += sx;
            }
            y += sy;
            if (!sf_nav_cell_walkable(nav, x, y)) return 0;
        }
    }
    return 1;
}

typedef struct {
    int idx;
    int f;
} heap_node;

static void heap_push(heap_node *h, int *hn, int idx, int f) {
    int i = (*hn)++;
    while (i > 0) {
        int p = (i - 1) / 2;
        if (h[p].f <= f) break;
        h[i] = h[p];
        i = p;
    }
    h[i].idx = idx;
    h[i].f = f;
}

static heap_node heap_pop(heap_node *h, int *hn) {
    heap_node top = h[0];
    heap_node last = h[--(*hn)];
    int i = 0;
    while (i * 2 + 1 < *hn) {
        int c = i * 2 + 1;
        if (c + 1 < *hn && h[c + 1].f < h[c].f) c++;
        if (last.f <= h[c].f) break;
        h[i] = h[c];
        i = c;
    }
    if (*hn > 0) h[i] = last;
    return top;
}

static int octile_h(int x0, int y0, int x1, int y1) {
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int mn = dx < dy ? dx : dy;
    return 10 * (dx + dy) - 6 * mn;
}

/* Can a body with `box` go from the centre of one cell to the other in a straight line? (the
 * engine's swept move over the exact walls, not the cells a point would cross) */
static int box_line_free(const sf_nav *nav, int ax, int ay, int bx, int by, const int32_t box[4]) {
    int32_t a[2], b[2], o[2];
    sf_nav_cell_center(nav, ax, ay, &a[0], &a[1]);
    sf_nav_cell_center(nav, bx, by, &b[0], &b[1]);
    return !sf_nav_move_swept(nav, a, box, b, 1, NULL, 0, 0, o);
}

static int find_path_impl(const sf_nav *nav, int32_t sx, int32_t sy, int32_t gx, int32_t gy,
                          sf_wp *out, int max_out, const int32_t *box) {
    if (!nav->blocked || max_out <= 0) return 0;

    int sjx, sjy, gjx, gjy;
    sf_nav_world_to_cell(nav, sx, sy, &sjx, &sjy);
    sf_nav_world_to_cell(nav, gx, gy, &gjx, &gjy);

    if (!sf_nav_cell_walkable(nav, sjx, sjy)) {
        if (!sf_nav_nearest_walkable(nav, sjx, sjy, 4, &sjx, &sjy)) return 0;
    }
    int exact_goal = sf_nav_cell_walkable(nav, gjx, gjy);
    if (!exact_goal) {
        if (!sf_nav_nearest_walkable(nav, gjx, gjy, 10, &gjx, &gjy)) return 0;
    }
    if (sjx == gjx && sjy == gjy) {
        if (!exact_goal) return 0;
        out[0].x = gx;
        out[0].y = gy;
        return 1;
    }

    int W = nav->w, H = nav->h;
    int N = W * H;
    int start_idx = (sjy - nav->y0) * W + (sjx - nav->x0);
    int goal_idx = (gjy - nav->y0) * W + (gjx - nav->x0);

    int *g_score = malloc((size_t)N * sizeof *g_score);
    int *parent = malloc((size_t)N * sizeof *parent);
    uint8_t *closed = calloc((size_t)N, 1);
    int heap_cap = 16384;
    heap_node *heap = malloc((size_t)heap_cap * sizeof *heap);
    if (!g_score || !parent || !closed || !heap) {
        free(g_score); free(parent); free(closed); free(heap);
        return 0;
    }
    for (int i = 0; i < N; i++) { g_score[i] = INT_MAX; parent[i] = -1; }

    int hn = 0, expansions = 0, found = 0;
    g_score[start_idx] = 0;
    heap_push(heap, &hn, start_idx, octile_h(sjx, sjy, gjx, gjy));

    static const int ddx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    static const int ddy[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
    static const int dcost[8] = { 10, 14, 10, 14, 10, 14, 10, 14 };

    while (hn > 0 && expansions < 12000) {
        heap_node cur = heap_pop(heap, &hn);
        int ci = cur.idx;
        if (closed[ci]) continue;
        closed[ci] = 1;
        expansions++;

        if (ci == goal_idx) { found = 1; break; }

        int cx = nav->x0 + (ci % W);
        int cy = nav->y0 + (ci / W);
        int cg = g_score[ci];

        for (int k = 0; k < 8; k++) {
            int nx = cx + ddx[k], ny = cy + ddy[k];
            if (!sf_nav_cell_walkable(nav, nx, ny)) continue;
            if (ddx[k] && ddy[k]) {
                if (!sf_nav_cell_walkable(nav, cx + ddx[k], cy) ||
                    !sf_nav_cell_walkable(nav, cx, cy + ddy[k]))
                    continue;
            }
            int ni = (ny - nav->y0) * W + (nx - nav->x0);
            if (closed[ni]) continue;
            int ng = cg + dcost[k];
            if (ng < g_score[ni]) {
                g_score[ni] = ng;
                parent[ni] = ci;
                if (hn >= heap_cap) {
                    int ncap = heap_cap * 2;
                    heap_node *tmp = realloc(heap, (size_t)ncap * sizeof *heap);
                    if (!tmp) continue;
                    heap = tmp;
                    heap_cap = ncap;
                }
                heap_push(heap, &hn, ni, ng + octile_h(nx, ny, gjx, gjy));
            }
        }
    }

    int count = 0;
    if (found) {
        int path_cap = 256, plen = 0;
        int *cells = malloc((size_t)path_cap * sizeof *cells);
        if (cells) {
            for (int cur = goal_idx; cur != -1; cur = parent[cur]) {
                if (plen == path_cap) {
                    int ncap = path_cap * 2;
                    int *tmp = realloc(cells, (size_t)ncap * sizeof *cells);
                    if (!tmp) { plen = 0; break; }
                    cells = tmp;
                    path_cap = ncap;
                }
                cells[plen++] = cur;
            }
            /* Reverse cells[0..plen-1] so index 0 is start. */
            for (int i = 0; i < plen / 2; i++) {
                int t = cells[i]; cells[i] = cells[plen - 1 - i]; cells[plen - 1 - i] = t;
            }
            /* String-pulling with LOS. */
            int anchor = 0;
            while (anchor < plen - 1 && count < max_out) {
                int ax = nav->x0 + (cells[anchor] % W);
                int ay = nav->y0 + (cells[anchor] / W);
                int next = anchor + 1;
                for (int probe = plen - 1; probe > anchor + 1; probe--) {
                    int px = nav->x0 + (cells[probe] % W);
                    int py = nav->y0 + (cells[probe] / W);
                    if (box ? box_line_free(nav, ax, ay, px, py, box) : sf_nav_los(nav, ax, ay, px, py)) {
                        next = probe;
                        break;
                    }
                }
                int wx_c = nav->x0 + (cells[next] % W);
                int wy_c = nav->y0 + (cells[next] / W);
                sf_nav_cell_center(nav, wx_c, wy_c, &out[count].x, &out[count].y);
                count++;
                anchor = next;
            }
            if (count > 0 && exact_goal) {
                out[count - 1].x = gx;
                out[count - 1].y = gy;
            }
            free(cells);
        }
    }

    free(g_score);
    free(parent);
    free(closed);
    free(heap);
    return count;
}

int sf_nav_find_path(const sf_nav *nav, int32_t sx, int32_t sy, int32_t gx, int32_t gy,
                     sf_wp *out, int max_out) {
    return find_path_impl(nav, sx, sy, gx, gy, out, max_out, NULL);
}

int sf_nav_find_path_box(const sf_nav *nav, int32_t sx, int32_t sy, int32_t gx, int32_t gy,
                         sf_wp *out, int max_out, const int32_t box[4]) {
    return find_path_impl(nav, sx, sy, gx, gy, out, max_out, box);
}

/* ---- the wall index: a uniform grid of 320-unit cells over the judge area, built at map load.
 * A cell lists the walls whose rectangle touches it (a wall outside the area is clamped to the
 * edge cells, a query likewise, which keeps every real overlap). A query returns the hit
 * candidates in ascending wall order, so the sweep sees them exactly as the plain scan did. ---- */

enum { GRID_CS = 320, GRID_MAXCELLS = 256, GRID_CAP = 512 };

struct sf_nav_grid {
    int gw, gh;
    int64_t ox, oy;
    int *start;             /* gw*gh+1: CSR offsets into items */
    int *items;
    int32_t *wc;            /* nwalls*2: first cell (x, y) of each wall */
    int *odd;               /* walls with l > r or t > b: always candidates */
    int nodd;
};

static int cell_of(int64_t v, int64_t o, int n) {
    int64_t d = v - o;
    int64_t c = d >= 0 ? d / GRID_CS : -((-d + GRID_CS - 1) / GRID_CS);
    return c < 0 ? 0 : c >= n ? n - 1 : (int)c;
}

void sf_nav_index_free(sf_nav *nav) {
    if (!nav->grid) return;
    free(nav->grid->start);
    free(nav->grid->items);
    free(nav->grid->wc);
    free(nav->grid->odd);
    free(nav->grid);
    nav->grid = NULL;
}

int sf_nav_index_build(sf_nav *nav) {
    sf_nav_index_free(nav);
    if (!nav || nav->nwalls <= 0 || nav->w <= 0 || nav->h <= 0) return 0;
    struct sf_nav_grid *g = calloc(1, sizeof *g);
    if (!g) return -1;
    g->ox = (int64_t)nav->x0 * nav->mag_x;
    g->oy = (int64_t)nav->y0 * nav->mag_y;
    g->gw = (int)(((int64_t)nav->w * nav->mag_x + GRID_CS - 1) / GRID_CS);
    g->gh = (int)(((int64_t)nav->h * nav->mag_y + GRID_CS - 1) / GRID_CS);
    size_t nc = (size_t)g->gw * g->gh;
    g->start = calloc(nc + 1, sizeof *g->start);
    g->wc = malloc((size_t)nav->nwalls * 2 * sizeof *g->wc);
    g->odd = malloc((size_t)nav->nwalls * sizeof *g->odd);
    if (!g->start || !g->wc || !g->odd) goto fail;
    for (int i = 0; i < nav->nwalls; i++) {
        const sf_nav_rect *w = &nav->walls[i];
        if (w->l > w->r || w->t > w->b) {
            g->odd[g->nodd++] = i;
            continue;
        }
        int x0 = cell_of(w->l, g->ox, g->gw), x1 = cell_of(w->r, g->ox, g->gw);
        int y0 = cell_of(w->t, g->oy, g->gh), y1 = cell_of(w->b, g->oy, g->gh);
        g->wc[2 * i] = x0;
        g->wc[2 * i + 1] = y0;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) g->start[(size_t)y * g->gw + x + 1]++;
    }
    for (size_t c = 0; c < nc; c++) g->start[c + 1] += g->start[c];
    g->items = malloc((size_t)(g->start[nc] ? g->start[nc] : 1) * sizeof *g->items);
    int *fill = malloc((nc ? nc : 1) * sizeof *fill);
    if (!g->items || !fill) {
        free(fill);
        goto fail;
    }
    for (size_t c = 0; c < nc; c++) fill[c] = g->start[c];
    for (int i = 0; i < nav->nwalls; i++) {
        const sf_nav_rect *w = &nav->walls[i];
        if (w->l > w->r || w->t > w->b) continue;
        int x0 = cell_of(w->l, g->ox, g->gw), x1 = cell_of(w->r, g->ox, g->gw);
        int y0 = cell_of(w->t, g->oy, g->gh), y1 = cell_of(w->b, g->oy, g->gh);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) g->items[fill[(size_t)y * g->gw + x]++] = i;
    }
    free(fill);
    nav->grid = g;
    return 0;
fail:
    nav->grid = g;
    sf_nav_index_free(nav);
    return -1;
}

static void ins_sort(int *a, int n) {
    for (int i = 1; i < n; i++) {
        int v = a[i], j = i - 1;
        while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; }
        a[j + 1] = v;
    }
}

/* The walls that may touch l..r x t..b, ascending; -1 when the plain scan is to be used (no
 * index, an odd query, too many cells or candidates). Each wall is taken once: in the first cell
 * its own cell range shares with the query's. */
static int grid_query(const sf_nav *nav, int32_t l, int32_t t, int32_t r, int32_t b, int *buf) {
    const struct sf_nav_grid *g = nav->grid;
    if (!g || l > r || t > b) return -1;
    int qx0 = cell_of(l, g->ox, g->gw), qx1 = cell_of(r, g->ox, g->gw);
    int qy0 = cell_of(t, g->oy, g->gh), qy1 = cell_of(b, g->oy, g->gh);
    if ((qx1 - qx0 + 1) * (qy1 - qy0 + 1) > GRID_MAXCELLS) return -1;
    int n = 0;
    for (int y = qy0; y <= qy1; y++)
        for (int x = qx0; x <= qx1; x++) {
            size_t c = (size_t)y * g->gw + x;
            for (int k = g->start[c]; k < g->start[c + 1]; k++) {
                int i = g->items[k];
                int fx = g->wc[2 * i] > qx0 ? g->wc[2 * i] : qx0;
                int fy = g->wc[2 * i + 1] > qy0 ? g->wc[2 * i + 1] : qy0;
                if (fx != x || fy != y) continue;
                const sf_nav_rect *w = &nav->walls[i];
                if (w->r < l || r < w->l || w->b < t || b < w->t) continue;
                if (n == GRID_CAP) return -1;
                buf[n++] = i;
            }
        }
    for (int k = 0; k < g->nodd; k++) {
        if (n == GRID_CAP) return -1;
        buf[n++] = g->odd[k];
    }
    ins_sort(buf, n);
    return n;
}

/* ---- the engine's free-area test and swept move (0x4145b0, 0x414990) ---- */

static int rect_hits(int32_t al, int32_t at, int32_t ar, int32_t ab, const sf_nav_rect *r) {
    return !(ar < r->l || r->r < al || ab < r->t || r->b < at);
}

/* Does a judge cell block in this mode? (attribute bit 0, and in mode 1 bit 1 clear) */
static int cell_blocks(const sf_nav *nav, int cx, int cy, int mode, sf_nav_rect *out) {
    int lx = cx - nav->x0, ly = cy - nav->y0;
    /* GetGroundRect (0x100038d0, always called with the clamp on) pulls the scanned cell range into
     * the judge grid, so a cell outside it is never read: it does not block. */
    if (lx < 0 || ly < 0 || lx >= nav->w || ly >= nav->h) return 0;
    uint8_t a = nav->attr[(size_t)ly * nav->w + lx];
    if (!(a & 1) || (mode == 1 && (a & 2))) return 0;
    out->l = (int32_t)((int64_t)cx * nav->mag_x);
    out->t = (int32_t)((int64_t)cy * nav->mag_y);
    out->r = out->l + nav->mag_x - 1;
    out->b = out->t + nav->mag_y - 1;
    out->passable = 0;
    return 1;
}

static int area_free_impl(const sf_nav *nav, const int32_t pos[2], const int32_t box[4], int walls_only,
                          const sf_nav_rect *chars, int nchars, int mode, int brute) {
    if (!nav || !nav->attr) return 0;
    int32_t l = pos[0] + box[0], t = pos[1] + box[1], r = pos[0] + box[2], b = pos[1] + box[3];
    int buf[GRID_CAP];
    int nc = brute ? -1 : grid_query(nav, l, t, r, b, buf);
    int cnt = nc < 0 ? nav->nwalls : nc;
    for (int k = 0; k < cnt; k++) {
        int i = nc < 0 ? k : buf[k];
        if (!(mode == 1 && nav->walls[i].passable) && rect_hits(l, t, r, b, &nav->walls[i])) return 0;
    }
    for (int i = 0; i < nav->ndyn; i++)
        if (!(mode == 1 && nav->dyn[i].passable) && rect_hits(l, t, r, b, &nav->dyn[i])) return 0;
    if (!walls_only)
        for (int i = 0; i < nchars; i++)
            if (rect_hits(l, t, r, b, &chars[i])) return 0;
    int cx0, cy0, cx1, cy1;
    sf_nav_world_to_cell(nav, l, t, &cx0, &cy0);
    sf_nav_world_to_cell(nav, r, b, &cx1, &cy1);
    for (int cy = cy0; cy <= cy1; cy++)
        for (int cx = cx0; cx <= cx1; cx++) {
            sf_nav_rect c;
            if (cell_blocks(nav, cx, cy, mode, &c) && rect_hits(l, t, r, b, &c)) return 0;
        }
    return 1;
}

int sf_nav_area_free(const sf_nav *nav, const int32_t pos[2], const int32_t box[4], int walls_only,
                     const sf_nav_rect *chars, int nchars, int mode) {
    return area_free_impl(nav, pos, box, walls_only, chars, nchars, mode, 0);
}

int sf_nav_area_free_ref(const sf_nav *nav, const int32_t pos[2], const int32_t box[4], int walls_only,
                         const sf_nav_rect *chars, int nchars, int mode) {
    return area_free_impl(nav, pos, box, walls_only, chars, nchars, mode, 1);
}

/* One blocker against the path: the last free position before the box first meets it. With a
 * slide hint (`hint` 1 up, 2 down, 3 left, 4 right, a move along one axis only) it also notes,
 * for every step the box took clear of the blocker, whether the box shifted one unit toward the
 * hint side would touch it (2) or not (1): the walker's wall-follow reads that (0x414990). */
static void sweep_one(const int32_t from[2], const int32_t box[4], const int32_t to[2], int xdom,
                      const sf_nav_rect *R, int32_t out[2], int hint, uint8_t *marks, int skip) {
    /* a blocker the box already overlaps at the start is ignored */
    if (rect_hits(from[0] + box[0], from[1] + box[1], from[0] + box[2], from[1] + box[3], R)) return;
    int32_t px = from[0], py = from[1];
    int32_t a0 = xdom ? from[0] : from[1], a1 = xdom ? to[0] : to[1];
    int32_t b0 = xdom ? from[1] : from[0], b1 = xdom ? to[1] : to[0];
    int step = a1 < a0 ? -1 : 1;
    int sx = hint == 3 ? -1 : hint == 4 ? 1 : 0, sy = hint == 1 ? -1 : hint == 2 ? 1 : 0;
    int64_t astart = a0, aend = a1;
    if (!marks && skip) {
        /* Without the hint nothing but the position before the first overlap matters. The box
         * can only touch the blocker on the steps whose longer-axis coordinate lies in the
         * blocker's window and whose interpolated one lies in its window across (that one runs
         * monotonically, so a binary search finds it): the other steps are not walked. The
         * position one step before the first candidate is worked out as the walk would. */
        int64_t K = a1 > a0 ? (int64_t)a1 - a0 : (int64_t)a0 - a1;
        int64_t wlo = xdom ? (int64_t)R->l - box[2] : (int64_t)R->t - box[3];
        int64_t whi = xdom ? (int64_t)R->r - box[0] : (int64_t)R->b - box[1];
        int64_t ylo = xdom ? (int64_t)R->t - box[3] : (int64_t)R->l - box[2];
        int64_t yhi = xdom ? (int64_t)R->b - box[1] : (int64_t)R->r - box[0];
        int64_t k0 = step > 0 ? wlo - a0 : (int64_t)a0 - whi, k1 = step > 0 ? whi - a0 : (int64_t)a0 - wlo;
        int up = b1 >= b0;
        int64_t blo = b0 < b1 ? b0 : b1, bhi = b0 < b1 ? b1 : b0;
        int64_t lo = 0, hi = K + 1; /* first k whose coordinate is on the far side of ylo (up) / yhi (down) */
        for (int pass = 0; pass < 2; pass++) {
            int64_t l2 = 0, h2 = K + 1;
            while (l2 < h2) {
                int64_t m = l2 + (h2 - l2) / 2, aa = (int64_t)a0 + step * m;
                int64_t bb = a1 - a0 == 0 ? b0 : ((aa - a0) * (int64_t)(b1 - b0)) / (a1 - a0) + b0;
                if (bb < blo) bb = blo;
                if (bb > bhi) bb = bhi;
                int ok = pass == 0 ? (up ? bb >= ylo : bb <= yhi) : (up ? bb > yhi : bb < ylo);
                if (ok) h2 = m; else l2 = m + 1;
            }
            if (pass == 0) lo = l2; else hi = l2 - 1;
        }
        if (k0 < lo) k0 = lo;
        if (k1 > hi) k1 = hi;
        if (k0 < 0) k0 = 0;
        if (k1 > K) k1 = K;
        if (k0 > k1) return;
        astart = (int64_t)a0 + step * k0;
        aend = (int64_t)a0 + step * k1;
        if (k0 > 0) {
            int64_t a = astart - step, bb = a1 - a0 == 0 ? b0 : ((a - a0) * (int64_t)(b1 - b0)) / (a1 - a0) + b0;
            if (bb < blo) bb = blo;
            if (bb > bhi) bb = bhi;
            px = xdom ? (int32_t)a : (int32_t)bb;
            py = xdom ? (int32_t)bb : (int32_t)a;
        }
    }
    for (int64_t a = astart;; a += step) {
        int64_t bb;
        if (a == a0) bb = b0;
        else if (a == a1) bb = b1;
        else {
            bb = a1 - a0 == 0 ? b0 : ((a - a0) * (int64_t)(b1 - b0)) / (a1 - a0) + b0;
            int64_t lo = b0 < b1 ? b0 : b1, hi = b0 < b1 ? b1 : b0;
            if (bb < lo) bb = lo;
            if (bb > hi) bb = hi;
        }
        int32_t x = xdom ? (int32_t)a : (int32_t)bb, y = xdom ? (int32_t)bb : (int32_t)a;
        if (rect_hits(x + box[0], y + box[1], x + box[2], y + box[3], R)) {
            if (abs(px - from[0]) < abs(out[0] - from[0]) || abs(py - from[1]) < abs(out[1] - from[1])) {
                out[0] = px;
                out[1] = py;
            }
            return;
        }
        if (marks) {
            size_t k = (size_t)(a < a0 ? a0 - a : a - a0);
            if (rect_hits(x + sx + box[0], y + sy + box[1], x + sx + box[2], y + sy + box[3], R)) {
                if (marks[k] < 2) marks[k] = 2;
            } else if (marks[k] == 0) {
                marks[k] = 1;
            }
        }
        px = x;
        py = y;
        if (a == aend) return;
    }
}

static int move_slide_impl(const sf_nav *nav, const int32_t from[2], const int32_t box[4],
                           const int32_t to[2], int walls_only, const sf_nav_rect *chars, int nchars,
                           int mode, int slide, int32_t out[2], int brute) {
    out[0] = to[0];
    out[1] = to[1];
    if (!nav || !nav->attr) {
        out[0] = from[0];
        out[1] = from[1];
        return from[0] != to[0] || from[1] != to[1];
    }
    /* the hint only holds for a move along one axis (a hint on the side the move runs along, or
     * a move that is not along one axis, is dropped) */
    uint8_t *marks = NULL;
    size_t nmarks = 0;
    if (slide == 1 || slide == 2) {
        if (from[0] == to[0] || from[1] != to[1]) slide = 0;
        else nmarks = (size_t)abs(from[0] - to[0]) + 1;
    } else if (slide == 3 || slide == 4) {
        if (from[1] == to[1] || from[0] != to[0]) slide = 0;
        else nmarks = (size_t)abs(from[1] - to[1]) + 1;
    } else {
        slide = 0;
    }
    if (slide) {
        marks = calloc(nmarks, 1);
        if (!marks) slide = 0;
    }
    int32_t l = (from[0] < to[0] ? from[0] : to[0]) + box[0];
    int32_t r = (from[0] < to[0] ? to[0] : from[0]) + box[2];
    int32_t t = (from[1] < to[1] ? from[1] : to[1]) + box[1];
    int32_t b = (from[1] < to[1] ? to[1] : from[1]) + box[3];
    if (slide == 1) t--;
    else if (slide == 2) b++;
    else if (slide == 3) l--;
    else if (slide == 4) r++;
    int xdom = abs(to[1] - from[1]) < abs(to[0] - from[0]);
    int wbuf[GRID_CAP];
    int nc = brute ? -1 : grid_query(nav, l, t, r, b, wbuf);
    int cnt = nc < 0 ? nav->nwalls : nc;
    for (int k = 0; k < cnt; k++) {
        int i = nc < 0 ? k : wbuf[k];
        if (!(mode == 1 && nav->walls[i].passable) && rect_hits(l, t, r, b, &nav->walls[i]))
            sweep_one(from, box, to, xdom, &nav->walls[i], out, slide, marks, !brute);
    }
    for (int i = 0; i < nav->ndyn; i++)
        if (!(mode == 1 && nav->dyn[i].passable) && rect_hits(l, t, r, b, &nav->dyn[i])) sweep_one(from, box, to, xdom, &nav->dyn[i], out, slide, marks, !brute);
    if (!walls_only)
        for (int i = 0; i < nchars; i++)
            if (rect_hits(l, t, r, b, &chars[i])) sweep_one(from, box, to, xdom, &chars[i], out, slide, marks, !brute);
    int cx0, cy0, cx1, cy1;
    sf_nav_world_to_cell(nav, l, t, &cx0, &cy0);
    sf_nav_world_to_cell(nav, r, b, &cx1, &cy1);
    if (marks) {
        /* GetGroundRect (0x100038d0, called with the plain division) divides the region by the cell size
         * (C division, toward zero) and widens the cell range by one cell on every side. With a hint the
         * walk of every cell in that range is run whole, so a blocker one cell outside the swept region
         * still notes at each step whether the shifted box touches it (confirmed against the original:
         * a wall one cell away turned a clear corner into a pull back to the first step). */
        cx0 = (int)((int64_t)l / nav->mag_x) - 1;
        cy0 = (int)((int64_t)t / nav->mag_y) - 1;
        cx1 = (int)((int64_t)r / nav->mag_x) + 1;
        cy1 = (int)((int64_t)b / nav->mag_y) + 1;
    }
    for (int cy = cy0; cy <= cy1; cy++)
        for (int cx = cx0; cx <= cx1; cx++) {
            sf_nav_rect c;
            if (cell_blocks(nav, cx, cy, mode, &c) && (marks || rect_hits(l, t, r, b, &c)))
                sweep_one(from, box, to, xdom, &c, out, slide, marks, !brute);
        }
    if (slide) { /* the sideways nudge that lets the walker turn a corner */
        int any = 0;
        for (size_t k = 0; k < nmarks && !any; k++) any = marks[k] != 0;
        int sx = slide == 3 ? -1 : slide == 4 ? 1 : 0, sy = slide == 1 ? -1 : slide == 2 ? 1 : 0;
        if (!any) {
            out[0] += sx;
            out[1] += sy;
        } else {
            int dec = xdom ? to[0] < from[0] : to[1] < from[1];
            int32_t base = xdom ? from[0] : from[1];
            for (size_t k = 0; k < nmarks; k++) {
                if (marks[k] != 1) continue;
                int32_t pos = dec ? base - (int32_t)k : base + (int32_t)k;
                int32_t cur = xdom ? out[0] : out[1];
                if (dec ? cur <= pos : pos <= cur) {
                    if (xdom) out[0] = pos; else out[1] = pos;
                    out[0] += sx;
                    out[1] += sy;
                }
                break;
            }
        }
        free(marks);
    }
    return out[0] != to[0] || out[1] != to[1];
}

int sf_nav_move_slide(const sf_nav *nav, const int32_t from[2], const int32_t box[4],
                      const int32_t to[2], int walls_only, const sf_nav_rect *chars, int nchars,
                      int mode, int slide, int32_t out[2]) {
    return move_slide_impl(nav, from, box, to, walls_only, chars, nchars, mode, slide, out, 0);
}

int sf_nav_move_slide_ref(const sf_nav *nav, const int32_t from[2], const int32_t box[4],
                          const int32_t to[2], int walls_only, const sf_nav_rect *chars, int nchars,
                          int mode, int slide, int32_t out[2]) {
    return move_slide_impl(nav, from, box, to, walls_only, chars, nchars, mode, slide, out, 1);
}

int sf_nav_move_swept(const sf_nav *nav, const int32_t from[2], const int32_t box[4],
                      const int32_t to[2], int walls_only, const sf_nav_rect *chars, int nchars,
                      int mode, int32_t out[2]) {
    return sf_nav_move_slide(nav, from, box, to, walls_only, chars, nchars, mode, 0, out);
}
