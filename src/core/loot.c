#include "loot.h"

#include <stddef.h>
#include <string.h>

/* ---- RNG ---------------------------------------------------------------- */

void sf_loot_seed(sf_loot_rng *rng, uint32_t seed) { sf_rng_seed(rng, seed); }

int sf_loot_rand(sf_loot_rng *rng) { return sf_rng_next(rng); }

int32_t sf_loot_rand9(sf_loot_rng *rng) {
    int32_t v = 0;
    for (int i = 0; i < 9; i++) v = v * 10 + sf_loot_rand(rng) % 10;
    return v;
}

/* ---- weighted pick ------------------------------------------------------ */

/* Index of the first item of a category inside ibn->items (items are stored
 * section after section, in file order). */
static int cat_first(const sf_ibn *ibn, int cat) {
    int first = 0;
    for (int c = 0; c < cat; c++) first += ibn->cat_count[c];
    return first;
}

static int is_candidate(const sf_loot_ctx *ctx, const sf_loot_filter *f, int idx) {
    const sf_item *it = &ctx->ibn->items[idx];
    if (it->rarity < 0 || it->rarity > 3 || !f->allow[it->rarity]) return 0;
    uint32_t m = ctx->item_mask ? ctx->item_mask[idx] : (uint32_t)it->class_mask; /* item +0x88, 0x4664a0 */
    if ((m & f->mask) == 0) return 0;
    if (f->max_level != -1 && it->level > f->max_level) return 0;
    if (f->min_level != -1 && it->level < f->min_level) return 0;
    return 1;
}

static int filter_usable(const sf_loot_ctx *ctx, const sf_loot_filter *f) {
    return ctx && ctx->ibn && f && (int)f->cat >= SF_ITEM_WEAPON &&
           (int)f->cat <= SF_ITEM_CONSUMABLE;
}

int32_t sf_loot_weight(const sf_loot_ctx *ctx, const sf_loot_filter *f) {
    if (!filter_usable(ctx, f)) return 0;
    int first = cat_first(ctx->ibn, (int)f->cat);
    int n = ctx->ibn->cat_count[f->cat];
    int32_t sum = 0;
    for (int i = first; i < first + n && i < ctx->ibn->count; i++) {
        if (is_candidate(ctx, f, i)) sum += ctx->ibn->items[i].drop_weight;
    }
    return sum;
}

const sf_item *sf_loot_pick(const sf_loot_ctx *ctx, const sf_loot_filter *f, int32_t target) {
    if (!filter_usable(ctx, f)) return NULL;
    int first = cat_first(ctx->ibn, (int)f->cat);
    int n = ctx->ibn->cat_count[f->cat];
    int32_t sum = 0;
    for (int i = first; i < first + n && i < ctx->ibn->count; i++) {
        if (!is_candidate(ctx, f, i)) continue;
        sum += ctx->ibn->items[i].drop_weight;
        if (target < sum) return &ctx->ibn->items[i];
    }
    return NULL;
}

/* Random pick shared by shops and drops. `cat` -1 spreads the pick over
 * weapons, armor and accessories; otherwise only that category is searched.
 * Returns NULL (without touching the RNG) when there is no candidate. */
static const sf_item *pick_random(const sf_loot_ctx *ctx, int32_t cat, sf_loot_filter *f,
                                  sf_loot_rng *rng) {
    if (cat == -1) {
        int32_t w[3];
        int32_t total = 0;
        for (int c = 0; c < 3; c++) {
            f->cat = (sf_item_cat)c;
            w[c] = sf_loot_weight(ctx, f);
            total += w[c];
        }
        if (total <= 0) return NULL;
        int32_t target = sf_loot_rand9(rng) % total;
        for (int c = 0; c < 3; c++) {
            if (w[c] == 0) continue;
            f->cat = (sf_item_cat)c;
            const sf_item *it = sf_loot_pick(ctx, f, target);
            if (it) return it;
            target -= w[c];
        }
        return NULL;
    }
    if (cat < SF_ITEM_WEAPON || cat > SF_ITEM_CONSUMABLE) return NULL;
    f->cat = (sf_item_cat)cat;
    int32_t total = sf_loot_weight(ctx, f);
    if (total <= 0) return NULL;
    return sf_loot_pick(ctx, f, sf_loot_rand9(rng) % total);
}

static const sf_item *find_fixed(const sf_loot_ctx *ctx, int32_t cat, int32_t id) {
    if (cat < SF_ITEM_WEAPON || cat > SF_ITEM_MISC) return NULL;
    return sf_ibn_find(ctx->ibn, (sf_item_cat)cat, id);
}

/* ---- shops -------------------------------------------------------------- */

static int grid_free(const uint8_t *grid, int x, int y, int w, int h) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (grid[j * SF_SHOP_GRID_W + i]) return 0;
    return 1;
}

/* First free spot scanning rows top to bottom, columns left to right, both
 * starting at the line's hint. */
static int grid_place(uint8_t *grid, int w, int h, int sx, int sy, int *ox, int *oy) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (sx < 0) sx = 0;
    if (sy < 0) sy = 0;
    for (int y = sy; y <= SF_SHOP_GRID_H - h; y++) {
        for (int x = sx; x <= SF_SHOP_GRID_W - w; x++) {
            if (!grid_free(grid, x, y, w, h)) continue;
            for (int j = y; j < y + h; j++)
                memset(grid + j * SF_SHOP_GRID_W + x, 1, (size_t)w);
            *ox = x;
            *oy = y;
            return 1;
        }
    }
    return 0;
}

int sf_loot_shop(const sf_loot_ctx *ctx, int row, sf_loot_rng *rng,
                 sf_shop_slot *out, int max) {
    if (!ctx || !ctx->tbd || !ctx->ibn || !rng || !out || max <= 0) return 0;
    const sf_tbd_table *lists = sf_tbd_find(ctx->tbd, SF_LOOT_TBD_SHOP_LIST);
    const sf_tbd_table *lines = sf_tbd_find(ctx->tbd, SF_LOOT_TBD_SHOP_LINE);
    if (!lists || !lines || row < 0 || row >= lists->rows) return 0;

    uint8_t grid[SF_SHOP_GRID_W * SF_SHOP_GRID_H] = {0};
    int n = 0, made = 0;

    for (int col = 0; col < lists->cols; col++) {
        int32_t line = sf_tbd_get_int(lists, row, col, -1);
        if (line < 0 || line >= lines->rows) continue;

        int32_t cat = sf_tbd_get_int(lines, line, 0, -1);
        int32_t fixed = sf_tbd_get_int(lines, line, 3, -1);
        int32_t count = sf_tbd_get_int(lines, line, 4, 0);
        int32_t hint_x = sf_tbd_get_int(lines, line, 5, -1);
        int32_t hint_y = sf_tbd_get_int(lines, line, 6, -1);

        sf_loot_filter f;
        memset(&f, 0, sizeof f);
        f.max_level = sf_tbd_get_int(lines, line, 1, -1);
        f.min_level = sf_tbd_get_int(lines, line, 2, -1);
        for (int r = 0; r < 3; r++) f.allow[r] = sf_tbd_get_int(lines, line, 7 + r, 0) == 1;
        f.allow[3] = 1;
        f.mask = 0xFFFFFFFFu;

        if (count == -1) count = sf_loot_rand(rng) % 30;

        for (int32_t k = 0; k < count; k++) {
            const sf_item *it = fixed != -1 ? find_fixed(ctx, cat, fixed)
                                            : pick_random(ctx, cat, &f, rng);
            if (!it) continue;
            if (ctx->hook) ctx->hook(ctx->hook_user, it, rng);
            int seq = made++;
            int x, y;
            if (!grid_place(grid, it->inv_w, it->inv_h, hint_x, hint_y, &x, &y)) continue;
            if (n < max) {
                out[n].item = it;
                out[n].x = x;
                out[n].y = y;
                out[n].seq = seq;
                n++;
            }
        }
    }
    return n;
}

/* ---- drop tables -------------------------------------------------------- */

int sf_loot_drop_rolls(const sf_loot_ctx *ctx, int table, int party_count) {
    if (!ctx || !ctx->tbd) return 0;
    const sf_tbd_table *tables = sf_tbd_find(ctx->tbd, SF_LOOT_TBD_DROP_TABLE);
    if (!tables || table < 0 || table >= tables->rows) return 0;
    int32_t rolls = sf_tbd_get_int(tables, table, 0, 0);
    if (rolls == 0) rolls = party_count;
    return rolls > 0 ? (int)rolls : 0;
}

int sf_loot_drop_table(const sf_loot_ctx *ctx, int table, int party_count,
                       sf_loot_rng *rng, sf_loot_drop *out, int max) {
    if (!ctx || !ctx->ibn || !rng) return 0;
    int rolls = sf_loot_drop_rolls(ctx, table, party_count);
    if (rolls <= 0) return 0;
    const sf_tbd_table *tables = sf_tbd_find(ctx->tbd, SF_LOOT_TBD_DROP_TABLE);
    const sf_tbd_table *pools = sf_tbd_find(ctx->tbd, SF_LOOT_TBD_DROP_POOL);
    int32_t chance = sf_tbd_get_int(tables, table, 1, -1);

    /* The engine keeps the rarity switches and the last result for the whole
     * call: a switch turned on by one roll stays on for the following rolls,
     * and a roll that finds no candidate reuses the previous roll's item id
     * (with the previous category for an any-category pool, with the pool's
     * own category otherwise). */
    sf_loot_filter f;
    memset(&f, 0, sizeof f);
    f.allow[3] = 1;
    int32_t res_cat = -1;
    int32_t res_id = -1;

    int n = 0;
    for (int roll = 0; roll < rolls; roll++) {
        if (sf_loot_rand(rng) % 100 > chance) continue;
        if (!pools) continue;

        int slot = sf_loot_rand(rng) % 10;
        int32_t pool = sf_tbd_get_int(tables, table, 2 + slot * 2, -1);
        if (pool == -1) continue;
        int32_t gates = sf_tbd_get_int(tables, table, 3 + slot * 2, 0);

        int32_t cat = sf_tbd_get_int(pools, pool, 0, -1);
        int32_t fixed = sf_tbd_get_int(pools, pool, 3, -1);
        f.max_level = sf_tbd_get_int(pools, pool, 1, -1);
        f.min_level = sf_tbd_get_int(pools, pool, 2, -1);
        f.mask = (uint32_t)sf_tbd_get_int(pools, pool, 4, 0);
        if (gates % 10 != 0) f.allow[0] = 1;
        if (gates % 100 / 10 != 0) f.allow[1] = 1;
        if (gates % 1000 / 100 != 0) f.allow[2] = 1;

        if (fixed != -1) {
            res_cat = cat;
            res_id = fixed;
        } else {
            const sf_item *it = pick_random(ctx, cat, &f, rng);
            if (cat != -1) res_cat = cat;
            if (it) {
                res_cat = (int32_t)it->cat;
                res_id = it->id;
            }
        }
        if (res_id == -1) continue;
        const sf_item *result = find_fixed(ctx, res_cat, res_id);
        if (!result) continue;

        if (ctx->hook) ctx->hook(ctx->hook_user, result, rng);
        if (out && n < max) {
            out[n].item = result;
            out[n].ring_index = n;
            out[n].ring_count = rolls;
        }
        n++;
    }
    return (out && n > max) ? (max > 0 ? max : 0) : n;
}

/* ---- instance attributes ------------------------------------------------ */

void sf_loot_roll_attrs(sf_item_cat cat, const int32_t *triples, int32_t *out,
                        sf_loot_rng *rng) {
    if (!triples || !out || !rng) return;
    if (cat != SF_ITEM_WEAPON && cat != SF_ITEM_ARMOR && cat != SF_ITEM_ACCESSORY) {
        memset(out, 0, SF_LOOT_ATTR_COUNT * sizeof *out);
        return;
    }
    for (int i = 0; i < SF_LOOT_ATTR_COUNT; i++) {
        int32_t lo = triples[i * 3];
        int32_t hi = triples[i * 3 + 1];
        int32_t chance = triples[i * 3 + 2];
        if (sf_loot_rand(rng) % 100 >= chance) {
            out[i] = 0;
            continue;
        }
        /* Weapons skip the second draw for a fixed value; armor and
         * accessories always make it. */
        if (cat == SF_ITEM_WEAPON && hi == lo) {
            out[i] = lo;
            continue;
        }
        int32_t r = sf_loot_rand(rng);
        int64_t span = (int64_t)hi - (int64_t)lo + 1;
        out[i] = span != 0 ? (int32_t)(lo + r % span) : lo;
    }
}

void sf_drop_fall_init(sf_drop_fall *f) {
    f->height = 0;
    f->speed = 1600;
    f->phase = 0;
    f->shown = 0;
}

int sf_drop_fall_step(sf_drop_fall *f) {
    f->shown = f->height;
    if (f->phase >= 2) {
        f->height = 0;
        f->speed = 0;
        return 0;
    }
    f->height += f->speed / 10;
    f->speed -= 280;
    if (f->height > 0) return 0;
    f->height = 0;
    if (f->phase == 0) {
        f->speed = 700;
        f->phase = 1;
        return 1;
    }
    f->phase = 2;
    return 0;
}

int sf_drop_land_clip(sf_item_cat cat, int32_t id) {
    if (cat == SF_ITEM_ACCESSORY) return 0x5d;
    if (cat == SF_ITEM_MISC && id == 0) return 0x55;
    return 0x0f;
}
