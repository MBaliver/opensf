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
    if (!nav) return;
    block_rect_grid(nav, nav->blocked, x0, y0, x1, y1);
    block_rect_grid(nav, nav->proj_blocked, x0, y0, x1, y1);
}

void sf_nav_reset_dynamic(sf_nav *nav) {
    if (!nav || !nav->blocked || !nav->base_blocked) return;
    memcpy(nav->blocked, nav->base_blocked, (size_t)nav->w * nav->h);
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
    if (!nav->blocked || !nav->base_blocked || !nav->proj_blocked || !nav->proj_base_blocked) {
        sf_nav_free(nav);
        return -1;
    }

    for (size_t i = 0; i < n; i++) {
        nav->blocked[i] = (g->judge[i] & 1) ? 1 : 0;
        nav->proj_blocked[i] = ((g->judge[i] & 1) && !(g->judge[i] & 2)) ? 1 : 0;
    }

    if (map->has_obl) {
        for (int i = 0; i < map->obl.count; i++) {
            const sf_obj *o = &map->obl.objs[i];
            if (!(o->flags & SF_OBJ_JUDGE)) continue;
            block_rect_grid(nav, nav->blocked, o->x + o->rect[0], o->y + o->rect[1],
                            o->x + o->rect[2], o->y + o->rect[3]);
            if (!(o->flags & SF_OBJ_PASSABLE))
                block_rect_grid(nav, nav->proj_blocked, o->x + o->rect[0], o->y + o->rect[1],
                                o->x + o->rect[2], o->y + o->rect[3]);
        }
    }
    memcpy(nav->base_blocked, nav->blocked, n);
    memcpy(nav->proj_base_blocked, nav->proj_blocked, n);
    return 0;
}

void sf_nav_free(sf_nav *nav) {
    free(nav->blocked);
    free(nav->base_blocked);
    free(nav->proj_blocked);
    free(nav->proj_base_blocked);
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

int sf_nav_find_path(const sf_nav *nav, int32_t sx, int32_t sy, int32_t gx, int32_t gy,
                     sf_wp *out, int max_out) {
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
                    if (sf_nav_los(nav, ax, ay, px, py)) {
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
