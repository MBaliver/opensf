#include "play.h"
#include "play_net.h"

#include <dirent.h>
#include <time.h>

/* ---- Item instances (src/core/econ.c does the arithmetic) ---- */

sf_econ_kind item_kind(const sf_item *it) {
    return (sf_econ_kind){ (int32_t)it->cat, it->id, it->rarity, it->price, it->price_fixed,
                           it->durability };
}

static int roll_rand(void *user) { return sf_loot_rand(user); }

/* A new instance of `it`, rolled the way the engine creates one. */
void item_roll(sf_item_bank *b, const sf_item *it, sf_econ_state *st) {
    sf_econ_kind k = item_kind(it);
    if (it->cat <= SF_ITEM_ACCESSORY) sf_econ_state_roll(st, &k, it->attr, it->elem, roll_rand, &sf_crt);
    else sf_econ_state_init(st, &k);
}

int32_t item_buy_price(const sf_item *it, const sf_econ_state *st, const int32_t *w) {
    sf_econ_kind k = item_kind(it);
    return sf_econ_buy_price(&k, st, w); /* 0x4661c0 with k = 0, no floor: the engine just compares it with the gold */
}

int32_t item_sell_price(const sf_item *it, const sf_econ_state *st, const int32_t *w) {
    sf_econ_kind k = item_kind(it);
    return sf_econ_can_sell(&k, st, w) ? sf_econ_sell_price(&k, st, w) * (1 + st->extra) : 0;
}

/* What the tooltip's "Sale Price" shows for an item in the pack: 0x4661c0 with k = 1, whatever the store would pay. */
int32_t item_tip_sell_price(const sf_item *it, const sf_econ_state *st, const int32_t *w) {
    sf_econ_kind k = item_kind(it);
    return sf_econ_sell_price(&k, st, w) * (1 + st->extra);
}

/* The name the player sees: an unidentified item goes by its base name. */
const char *item_label(const sf_item *it, const sf_econ_state *st) {
    if (!it) return "-";
    if (st && !st->identified && it->base_name && it->base_name[0]) return it->base_name;
    return it->name ? it->name : "?";
}

/* ---- The backpack and belt grids ---- */

int item_w(const sf_item *it) { return it->inv_w > 0 ? it->inv_w : 1; }
int item_h(const sf_item *it) { return it->inv_h > 0 ? it->inv_h : 1; }

/* Size of a list's grid. */
void grid_dims(int list, int *w, int *h) {
    if (list == PET_LIST) { *w = PACK_W; *h = PACK_H; }
    else if (list >= STORE_LIST0) { *w = STORE_W; *h = STORE_H; }
    else if (list >= SPEC_LIST0) { *w = PACK_W; *h = list == SPEC_LIST0 || list == SPEC_LIST0 + 3 ? 2 : 1; }
    else if (list == 1) { *w = BELT_W; *h = BELT_H; }
    else { *w = PACK_W; *h = PACK_H; }
}

/* used[] is sized for the largest grid; only the list's own cells are set. */
void inv_occupancy(const sf_inv *inv, int list, uint8_t used[STORE_H][PACK_W]) {
    int gw, gh;
    grid_dims(list, &gw, &gh);
    memset(used, 0, STORE_H * PACK_W);
    for (int i = 0; i < inv->bag_count; i++) {
        if (inv->bag_at[i].list != list) continue;
        for (int y = inv->bag_at[i].gy; y < inv->bag_at[i].gy + item_h(inv->bag[i]); y++)
            for (int x = inv->bag_at[i].gx; x < inv->bag_at[i].gx + item_w(inv->bag[i]); x++)
                if (x >= 0 && x < gw && y >= 0 && y < gh) used[y][x] = 1;
    }
}

/* First free w x h spot in a list's grid. Returns 1 and the spot. */
int grid_find(const sf_inv *inv, int list, int w, int h, int *gx, int *gy) {
    uint8_t used[STORE_H][PACK_W];
    int gw, gh;
    grid_dims(list, &gw, &gh);
    inv_occupancy(inv, list, used);
    for (int y = 0; y + h <= gh; y++)
        for (int x = 0; x + w <= gw; x++) {
            int hit = 0;
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++) hit |= used[y + j][x + i];
            if (!hit) { *gx = x; *gy = y; return 1; }
        }
    return 0;
}

/* First free w x h spot in the backpack that still leaves `keep` free cells
 * for the gold. Returns 1 and the spot. */
int pack_find(const sf_inv *inv, int w, int h, int keep, int *gx, int *gy) {
    uint8_t used[STORE_H][PACK_W];
    inv_occupancy(inv, 0, used);
    int nfree = 0;
    for (int y = 0; y < PACK_H; y++)
        for (int x = 0; x < PACK_W; x++) nfree += !used[y][x];
    if (nfree < w * h + keep) return 0;
    for (int x = 0; x + w <= PACK_W; x++) /* the engine fills the backpack column by column */
        for (int y = 0; y + h <= PACK_H; y++) {
            int hit = 0;
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++) hit |= used[y + j][x + i];
            if (!hit) { *gx = x; *gy = y; return 1; }
        }
    return 0;
}

/* OpenSF "Sort Button": the list's items by category, then the bigger first, then the item; packed on a scratch grid
 * the way the list fills (the backpack column by column, the others row by row). Only the cells change, never the
 * entries' order. Returns 0, nothing changed, when they would not all fit. */
static const sf_inv *g_sort_inv;
static int sort_cmp(const void *pa, const void *pb) {
    int a = *(const int *)pa, b = *(const int *)pb;
    const sf_item *x = g_sort_inv->bag[a], *y = g_sort_inv->bag[b];
    if (x->cat != y->cat) return x->cat < y->cat ? -1 : 1;
    int sx = item_w(x) * item_h(x), sy = item_w(y) * item_h(y);
    if (sx != sy) return sx > sy ? -1 : 1;
    if (item_h(x) != item_h(y)) return item_h(x) > item_h(y) ? -1 : 1;
    if (x->id != y->id) return x->id < y->id ? -1 : 1;
    return a < b ? -1 : a > b;
}

int inv_sort_list(sf_inv *inv, int list) {
    inv_stack_list(inv, list);
    static int idx[MAX_BAG];
    static sf_cell at[MAX_BAG];
    int n = 0, gw, gh;
    grid_dims(list, &gw, &gh);
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == list) idx[n++] = i;
    g_sort_inv = inv;
    qsort(idx, (size_t)n, sizeof idx[0], sort_cmp);
    uint8_t used[STORE_H][PACK_W];
    memset(used, 0, sizeof used);
    for (int k = 0; k < n; k++) {
        int w = item_w(inv->bag[idx[k]]), h = item_h(inv->bag[idx[k]]), found = 0;
        for (int a = 0; !found && a < (list == 0 ? gw : gh); a++)
            for (int b = 0; !found && b < (list == 0 ? gh : gw); b++) {
                int x = list == 0 ? a : b, y = list == 0 ? b : a, hit = x + w > gw || y + h > gh;
                for (int j = 0; !hit && j < h; j++)
                    for (int i = 0; i < w; i++) hit |= used[y + j][x + i];
                if (hit) continue;
                for (int j = 0; j < h; j++) memset(&used[y + j][x], 1, (size_t)w);
                at[k] = (sf_cell){ list, x, y, inv->bag_at[idx[k]].keep };
                found = 1;
            }
        if (!found) return 0;
    }
    for (int k = 0; k < n; k++) inv->bag_at[idx[k]] = at[k];
    return 1;
}

static int inv_is_gold(const sf_item *it) {
    return it && it->cat == SF_ITEM_MISC && it->id == 0;
}

int32_t inv_gold_total(const sf_inv *inv) {
    int32_t sum = 0;
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == 0 && inv_is_gold(inv->bag[i]))
            sum += inv->bag_st[i].amount;
    if (inv->held && !inv->held_shop && inv_is_gold(inv->held))
        sum += inv->held_st.amount;
    return sum;
}

/* Whether the backpack can hold `delta` additional gold (topping up existing
 * piles up to SF_ECON_GOLD_PILE and placing new 1x1 piles in free cells). */
static int inv_can_add_gold(const sf_inv *inv, int32_t delta) {
    if (delta <= 0) return 1;
    int64_t room = 0;
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == 0 && inv_is_gold(inv->bag[i]) &&
            inv->bag_st[i].amount < SF_ECON_GOLD_PILE)
            room += SF_ECON_GOLD_PILE - inv->bag_st[i].amount;
    uint8_t used[STORE_H][PACK_W];
    inv_occupancy(inv, 0, used);
    int nfree = 0;
    for (int y = 0; y < PACK_H; y++)
        for (int x = 0; x < PACK_W; x++) nfree += !used[y][x];
    room += (int64_t)nfree * SF_ECON_GOLD_PILE;
    return room >= delta;
}


/* Adds `delta` gold into physical backpack piles; returns 1 on success. */
int inv_add_gold(sf_inv *inv, int32_t *gold, int32_t delta) {
    if (delta <= 0) {
        inv->gold = inv_gold_total(inv);
        if (gold) *gold = inv->gold;
        return 1;
    }
    if (!inv_can_add_gold(inv, delta)) return 0;
    int32_t left = delta;
    for (int i = 0; i < inv->bag_count && left > 0; i++) {
        if (inv->bag_at[i].list != 0 || !inv_is_gold(inv->bag[i])) continue;
        if (inv->bag_st[i].amount >= SF_ECON_GOLD_PILE) continue;
        int32_t add = SF_ECON_GOLD_PILE - inv->bag_st[i].amount;
        if (left < add) add = left;
        inv->bag_st[i].amount += add;
        left -= add;
    }
    const sf_item *git = (inv->bank && inv->bank->has_ibn)
        ? sf_ibn_find(&inv->bank->ibn, SF_ITEM_MISC, 0) : NULL;
    while (left > 0 && git) {
        /* 0x466e10 places each new pile in the first free cell scanning row by row (y outer,
         * x inner), unlike items, which fill the backpack column by column */
        uint8_t used[STORE_H][PACK_W];
        inv_occupancy(inv, 0, used);
        int gx = -1, gy = -1;
        for (int y = 0; y < PACK_H && gx < 0; y++)
            for (int x = 0; x < PACK_W; x++)
                if (!used[y][x]) { gx = x; gy = y; break; }
        if (gx < 0) break;
        sf_econ_state st;
        memset(&st, 0, sizeof st);
        st.identified = 1;
        st.amount = left > SF_ECON_GOLD_PILE ? SF_ECON_GOLD_PILE : left;
        inv_put(inv, git, &st, (sf_cell){ 0, gx, gy, 0 });
        left -= st.amount;
    }
    inv->gold = inv_gold_total(inv);
    if (gold) *gold = inv->gold;
    return left == 0;
}

/* Deducts `cost` gold from the backpack's piles the way 0x466da0 does: the emptiest pile first (the
 * first of equal ones in the list), a pile that the rest covers is removed whole, the last one is
 * lowered. */
int inv_spend_gold(sf_inv *inv, int32_t *gold, int32_t cost) {
    if (cost <= 0) return 1;
    if (inv_gold_total(inv) < cost) return 0;
    int32_t left = cost;
    while (left > 0) {
        int low = -1;
        for (int i = 0; i < inv->bag_count; i++) {
            if (inv->bag_at[i].list != 0 || !inv_is_gold(inv->bag[i])) continue;
            if (low < 0 || inv->bag_st[i].amount < inv->bag_st[low].amount) low = i;
        }
        if (low < 0) break;
        if (inv->bag_st[low].amount <= left) {
            left -= inv->bag_st[low].amount;
            inv_remove(inv, low);
        } else {
            inv->bag_st[low].amount -= left;
            left = 0;
        }
    }
    if (left > 0 && inv->held && !inv->held_shop && inv_is_gold(inv->held)) {
        if (inv->held_st.amount <= left) {
            left -= inv->held_st.amount;
            inv->held = NULL;
        } else {
            inv->held_st.amount -= left;
            left = 0;
        }
    }
    inv->gold = inv_gold_total(inv);
    if (gold) *gold = inv->gold;
    return 1;
}

/* Pushes at the head of the list, as 0x466bc0 does: the array is the engine's list in order, head
 * first. So an item added last is first in every walk (the first pile topped up, the first match of
 * a find), and a loaded save, whose records are pushed one by one, comes out reversed. */
int inv_put(sf_inv *inv, const sf_item *it, const sf_econ_state *st, sf_cell at) {
    if (!it || inv->bag_count >= MAX_BAG) return 0;
    for (int i = inv->bag_count; i > 0; i--) {
        inv->bag[i] = inv->bag[i - 1];
        inv->bag_st[i] = inv->bag_st[i - 1];
        inv->bag_at[i] = inv->bag_at[i - 1];
    }
    inv->bag[0] = it;
    inv->bag_st[0] = *st;
    inv->bag_at[0] = at;
    inv->bag_count++;
    return 1;
}

/* Puts an item in the first backpack spot it fits. A special item (Item.Ibn
 * names its list and cell) goes there instead; a second one of a kind is
 * taken and not kept (the engine's SETITEMDIRECT). */
int inv_add(sf_inv *inv, const sf_item *it, const sf_econ_state *st) {
    sf_cell at = { 0, 0, 0, 0 };
    if (it && it->key_slot >= 0 && it->key_slot < NSPEC) {
        at = (sf_cell){ SPEC_LIST0 + it->key_slot, it->key_x, it->key_y, 0 };
        for (int i = 0; i < inv->bag_count; i++)
            if (inv->bag[i] == it && inv->bag_at[i].list == at.list) return 1;
        return inv_put(inv, it, st, at);
    }
    if (it && inv_stack(inv, 0, it, st)) return 1;
    if (!it || !pack_find(inv, item_w(it), item_h(it), 0, &at.gx, &at.gy))
        return 0;
    return inv_put(inv, it, st, at);
}

void inv_remove(sf_inv *inv, int idx) {
    if (idx < 0 || idx >= inv->bag_count) return;
    for (int i = idx; i + 1 < inv->bag_count; i++) {
        inv->bag[i] = inv->bag[i + 1];
        inv->bag_st[i] = inv->bag_st[i + 1];
        inv->bag_at[i] = inv->bag_at[i + 1];
    }
    inv->bag_count--;
}

/* The equipment slot an item goes to, or -1 if it is not worn. */
int equip_slot_of(const sf_inv *inv, const sf_item *it) {
    if (it->cat == SF_ITEM_WEAPON) return SF_EQUIP_WEAPON;
    if (it->cat == SF_ITEM_ARMOR) {
        static const int by_subtype[4] = { SF_EQUIP_HEAD, SF_EQUIP_BODY, SF_EQUIP_SHIELD,
                                           SF_EQUIP_FEET };
        return it->subtype >= 0 && it->subtype < 4 ? by_subtype[it->subtype] : -1;
    }
    if (it->cat == SF_ITEM_ACCESSORY) {
        for (int i = SF_EQUIP_ACCESSORY; i < SF_EQUIP_ACCESSORY + 4; i++)
            if (!inv->eq[i]) return i;
        return SF_EQUIP_ACCESSORY;
    }
    return -1;
}

/* Wears bag entry i; what was in the slot goes back to the backpack. Returns 0
 * if it cannot be worn (unidentified, level too low, no room for the old one). */
int inv_equip(sf_inv *inv, int i) {
    const sf_item *it = inv->bag[i];
    int slot = equip_slot_of(inv, it);
    if (slot < 0 || slot_locked(inv, slot) || !inv->bag_st[i].identified || it->req_level > inv->level) return 0;
    sf_econ_state st = inv->bag_st[i], old_st = inv->eq_st[slot];
    sf_cell at = inv->bag_at[i];
    const sf_item *old = inv->eq[slot];
    inv_remove(inv, i);
    if (old && !inv_add(inv, old, &old_st)) {
        inv_put(inv, it, &st, at);
        return 0;
    }
    inv->eq[slot] = it;
    inv->eq_st[slot] = st;
    return 1;
}

int inv_unequip(sf_inv *inv, int slot) {
    if (!inv->eq[slot] || slot_locked(inv, slot) || !inv_add(inv, inv->eq[slot], &inv->eq_st[slot])) return 0;
    inv->eq[slot] = NULL;
    return 1;
}

/* A new, identified instance of a plain item. */
void state_plain(const sf_item *it, sf_econ_state *st) {
    sf_econ_kind k = item_kind(it);
    sf_econ_state_init(st, &k);
    st->identified = 1;
}

void inv_init(sf_inv *inv, const sf_item_bank *b) {
    /* What the engine hands a new character: a Leather Cloth worn, and four
     * each of the two basic potions in the backpack and again in the belt. */
    memset(inv, 0, sizeof *inv);
    inv->magic_drag = inv->sel_spell = -1;
    inv->price_w = b->has_price_w ? b->price_w : NULL;
    inv->level = 1;
    if (!b->has_ibn) return;
    inv->eq[SF_EQUIP_BODY] = sf_ibn_find(&b->ibn, SF_ITEM_ARMOR, 0);
    if (inv->eq[SF_EQUIP_BODY]) state_plain(inv->eq[SF_EQUIP_BODY], &inv->eq_st[SF_EQUIP_BODY]);
    static const int32_t potion[2] = { 0, 10000000 };
    for (int list = 0; list < 2; list++)
        for (int p = 0; p < 2; p++)
            for (int i = 0; i < 4; i++) {
                const sf_item *it = sf_ibn_find(&b->ibn, SF_ITEM_CONSUMABLE, potion[p]);
                if (!it) continue;
                sf_econ_state st;
                state_plain(it, &st);
                inv_put(inv, it, &st, list == 0 ? (sf_cell){ 0, p, i, 0 } : (sf_cell){ 1, i, p, 0 });
            }
}

/* The item bank entry of a save record, or NULL for one OpenSF keeps as is. */
const sf_item *save_item(const sf_item_bank *b, const sf_ssv_item *e) {
    if (e->cat < SF_ITEM_WEAPON || e->cat > SF_ITEM_MISC) return NULL;
    return sf_ibn_find(&b->ibn, (sf_item_cat)e->cat, e->id);
}

static int is_gold(const sf_ssv_item *e) { return e->cat == SF_ITEM_MISC && e->id == 0; }

/* A saved record into a new instance (0x465f80 into 0x467310 / 0x466570 / 0x465730): the values are
 * kept, but cut to the ranges of the item's Item.Ibn entry, the flag-attribute taken from it, and
 * the durability cut to the full one. */
void load_state(sf_econ_state *st, const sf_item *it, const sf_econ_kind *k, const sf_ssv_item *e) {
    int rc = sf_econ_state_decode(st, k, e->identified, e->data, e->data_len);
    if (rc == 0 && it->cat <= SF_ITEM_ACCESSORY) sf_econ_state_clamp(st, k, it->attr, it->elem);
}

/* The engine builds every item of a save as a NEW item first (0x462d30 with no data: weapons, armor and
 * accessories roll all 47 attribute slots, `rand() % 100` against the chance, and a second `rand()` for
 * the value) and only then lays the saved record over it (0x465f80). The values are thrown away, the draws
 * stay: a 3-weapon-2-armor kit is 238 draws before the first tick. The order is the file's: the worn
 * slots, the three lists, the ten storage tabs, the special-item lists (0x44cac0). */
static void burn_load_roll(const sf_item_bank *b, const sf_ssv_item *e) {
    const sf_item *it = save_item(b, e);
    if (!it || it->cat > SF_ITEM_ACCESSORY) return;
    sf_econ_state scratch;
    item_roll((sf_item_bank *)b, it, &scratch);
}

static void burn_load_rolls(const sf_item_bank *b, const sf_ssv *sv) {
    for (int i = 0; i < SF_SSV_NEQUIP; i++)
        if (sv->has_equip[i]) burn_load_roll(b, &sv->equip[i]);
    for (int l = 0; l < 3; l++)
        for (int i = 0; i < sv->lists[l].count; i++) burn_load_roll(b, &sv->lists[l].items[i]);
    for (int t = 0; t < sv->nstores && sv->stores; t++)
        for (int i = 0; i < sv->stores[t].count; i++) burn_load_roll(b, &sv->stores[t].items[i]);
    for (int l = 0; l < SF_SSV_NSTORE_EXTRA; l++)
        for (int i = 0; i < sv->extra[l].count; i++) burn_load_roll(b, &sv->extra[l].items[i]);
}

/* Replaces the starter kit with everything an original save carries. */
void inv_from_save(sf_inv *inv, const sf_item_bank *b, const sf_ssv *sv) {
    int open = inv->open;
    struct sf_game *game = inv->game; /* what a drug restores besides HP (MP, the companion) must survive the reset */
    memset(inv, 0, sizeof *inv);
    inv->open = open;
    inv->game = game;
    inv->magic_drag = inv->sel_spell = -1;
    inv->price_w = b->has_price_w ? b->price_w : NULL;
    inv->level = sv->stats[SF_SSV_LEVEL];
    inv->gold = sf_ssv_gold(sv);
    /* The engine tests these against 1 (and indexes the locks by the set). */
    inv->run_mode = sv->run == 1;
    inv->alt_set = sv->weapon_set == 1;
    for (int i = 0; i < 4 && i < SF_SSV_NSET_LOCK; i++) inv->alt_lock[i] = sv->set_lock[i];
    if (!b->has_ibn) return;
    burn_load_rolls(b, sv);
    for (int i = 0; i < SF_SSV_NEQUIP && i < SF_PSTAT_NEQUIP; i++) {
        const sf_ssv_item *e = &sv->equip[i];
        const sf_item *it = sv->has_equip[i] ? save_item(b, e) : NULL;
        if (!it) continue;
        sf_econ_kind k = item_kind(it);
        load_state(&inv->eq_st[i], it, &k, e);
        inv->eq[i] = it;
    }
    for (int l = 0; l < 3; l++)
        for (int i = 0; i < sv->lists[l].count; i++) {
            const sf_ssv_item *e = &sv->lists[l].items[i];
            const sf_item *it = (l == 1 && is_gold(e)) ? NULL : save_item(b, e);
            if (!it) continue;
            sf_econ_kind k = item_kind(it);
            sf_econ_state st;
            load_state(&st, it, &k, e);
            inv_load_put(inv, it, &st, (sf_cell){ l == 2 ? WH_LIST : l, e->gx, e->gy, 0 });
        }
    for (int l = 0; l < NSPEC && l < SF_SSV_NSTORE_EXTRA; l++) /* the special-item lists */
        for (int i = 0; i < sv->extra[l].count; i++) {
            const sf_ssv_item *e = &sv->extra[l].items[i];
            const sf_item *it = is_gold(e) ? NULL : save_item(b, e);
            if (!it) continue;
            sf_econ_kind k = item_kind(it);
            sf_econ_state st;
            load_state(&st, it, &k, e);
            inv_put(inv, it, &st, (sf_cell){ SPEC_LIST0 + l, e->gx, e->gy, 0 });
        }
    /* The storage tabs (including gold piles). */
    for (int t = 0; t < sv->nstores && t < NSTORES && sv->stores; t++)
        for (int i = 0; i < sv->stores[t].count; i++) {
            const sf_ssv_item *e = &sv->stores[t].items[i];
            const sf_item *it = save_item(b, e);
            if (!it) continue;
            sf_econ_kind k = item_kind(it);
            sf_econ_state st;
            load_state(&st, it, &k, e);
            inv_load_put(inv, it, &st, (sf_cell){ STORE_LIST0 + t, e->gx, e->gy, 0 });
        }
    inv->gold = inv_gold_total(inv);
}



/* 16-entry dye palette from the original's appearance-color table. */
static const int16_t EQUIP_DYE[16][3] = {
    {  800,  250,  250 }, {  950,  850,    0 }, {  550,  850,  250 }, { 1000, 1000, 1000 },
    { 1050,  600,  300 }, { 1050,  750,    0 }, {  400,  600,  400 }, {  750,  750,  750 },
    {  550, 1000,  900 }, {  250,  500,  850 }, {  850,  650, 1000 }, {  500,  500,  500 },
    {  250,  750,  650 }, {  400,  400,  600 }, { 1000,  400,  600 }, {  300,  300,  300 },
};

const int16_t *equip_dye(int i) { return i >= 0 && i < 16 ? EQUIP_DYE[i] : NULL; }

static void set_equip_layer_tint(int16_t dst[3], const sf_item *it, const sf_econ_state *st) {
    if (st && st->tag >= 0 && st->tag < 16) {
        for (int k = 0; k < 3; k++) dst[k] = EQUIP_DYE[st->tag][k];
    } else {
        for (int k = 0; k < 3; k++) dst[k] = (int16_t)it->equip_tint[k];
    }
}

uint32_t player_layers(const sf_inv *inv, int panim, uint32_t fallback_wep,
                              int16_t layer_tint[PLAYER_NLAYERS][3]) {
    if (layer_tint) {
        for (int l = 0; l < PLAYER_NLAYERS; l++)
            layer_tint[l][0] = layer_tint[l][1] = layer_tint[l][2] = 1000;
    }
    uint32_t m = (1u << 0) | (1u << 1);
    const sf_item *arm = inv ? inv->eq[SF_EQUIP_BODY] : NULL;
    const sf_item *shd = inv ? inv->eq[SF_EQUIP_SHIELD] : NULL;
    const sf_item *wep = inv ? inv->eq[SF_EQUIP_WEAPON] : NULL;

    /* 0x444ca0 sets them in this order, a later item winning a layer it shares: the weapon, its second
     * layer, the trail's tint (layer 2), the body armor, then the shield unless the weapon is two-handed. */
    if (wep) {
        if (wep->equip_layer >= 0 && wep->equip_layer < PLAYER_NLAYERS) {
            m |= 1u << wep->equip_layer;
            if (layer_tint)
                set_equip_layer_tint(layer_tint[wep->equip_layer], wep, &inv->eq_st[SF_EQUIP_WEAPON]);
        }
        if (wep->equip_layer2 >= 0 && wep->equip_layer2 < PLAYER_NLAYERS) {
            m |= 1u << wep->equip_layer2;
            if (layer_tint) {
                for (int k = 0; k < 3; k++)
                    layer_tint[wep->equip_layer2][k] = (int16_t)wep->equip_tint2[k];
            }
        }
    } else if (fallback_wep > 0 && fallback_wep < PLAYER_NLAYERS) {
        m |= 1u << fallback_wep;
    }
    if (layer_tint && wep) {
        for (int k = 0; k < 3; k++) layer_tint[2][k] = (int16_t)wep->trail_tint[k];
    }
    if (arm && arm->equip_layer >= 0 && arm->equip_layer < PLAYER_NLAYERS) {
        m |= 1u << arm->equip_layer;
        if (layer_tint)
            set_equip_layer_tint(layer_tint[arm->equip_layer], arm, &inv->eq_st[SF_EQUIP_BODY]);
    }
    int two_handed = wep && (wep->subtype == 1 || wep->subtype == 3 || wep->two_handed != 0);
    if (!two_handed && shd && shd->equip_layer >= 0 && shd->equip_layer < PLAYER_NLAYERS) {
        m |= 1u << shd->equip_layer;
        if (layer_tint)
            set_equip_layer_tint(layer_tint[shd->equip_layer], shd, &inv->eq_st[SF_EQUIP_SHIELD]);
    }
    if (is_attack_chart(panim)) m |= 1u << 2; /* states 8..0x12: the weapon trail's layer */
    return m;
}

void trim_name(char *dst, size_t dst_sz, const char *src) {
    while (*src == ' ') src++;
    size_t n = strlen(src);
    while (n && src[n - 1] == ' ') n--;
    if (n >= dst_sz) n = dst_sz - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}


/* ---- Scenario scripts: dialogue box and host callbacks ---- */

/* Script text is CP932 with hard line breaks. A double-byte character is two 6 px cells wide, as in the engine;
 * with the engine's font (Latin-1 Accents off) it stays as is and draw_text shows the font's 12 x 12 glyph
 * (the talk menus' bullet 0x8145), otherwise the ASCII stand-in. The fullwidth space is two spaces either way
 * (a blank line stays blank). */
void scs_text_to_ascii(char *dst, size_t sz, const char *src) {
    size_t o = 0;
    const unsigned char *p = (const unsigned char *)src;
    const int raw = g_font && !g_opt.latin1_accents;
    while (*p && o + 1 < sz) {
        unsigned char c = *p;
        if ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) {
            if (!p[1] || o + 2 >= sz) break;
            if (c == 0x81 && p[1] == 0x40) { dst[o++] = ' '; dst[o++] = ' '; }
            else if (raw && p[1] != '~') { dst[o++] = (char)c; dst[o++] = (char)p[1]; } /* '~' marks menu items */
            else { dst[o++] = c == 0x81 && p[1] == 0x45 ? '-' : '?'; dst[o++] = ' '; }
            p += 2;
        } else if (c == '\r') {
            p++;
        } else {
            dst[o++] = c < 0x80 ? (char)c : '?';
            p++;
        }
    }
    dst[o] = 0;
}

/* Translations are UTF-8 on one line; "\n" in them is a line break. */
static void tr_text_to_latin1(char *dst, size_t sz, const char *src) {
    size_t o = 0;
    const char *p = src;
    while (*p && o + 1 < sz) {
        if (p[0] == '\\' && p[1] == 'n') { dst[o++] = '\n'; p += 2; continue; }
        dst[o++] = (char)next_latin1(&p);
    }
    dst[o] = 0;
}

static int line_is_blank(const char *l) {
    while (*l == ' ') l++;
    return *l == 0;
}

static int dlg_wrap_ex(const char *txt, int cols, char lines[][DLG_COLS + 1], int max_lines, int trim) {
    int n = 0;
    const char *p = txt;
    if (cols > DLG_COLS) cols = DLG_COLS;
    if (cols < 8) cols = 8;
    while (*p && n < max_lines) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        do {
            size_t take = len;
            if (take > (size_t)cols) {
                take = (size_t)cols;
                while (take > 0 && p[take] != ' ') take--;
                if (take == 0) take = (size_t)cols;
            }
            memcpy(lines[n], p, take);
            lines[n][take] = 0;
            n++;
            p += take;
            len -= take;
            while (len > 0 && *p == ' ') { p++; len--; }
        } while (len > 0 && n < max_lines);
        p = eol ? eol + 1 : p + len;
    }
    while (trim && n > 0 && line_is_blank(lines[n - 1])) n--;
    return n;
}

static int dlg_wrap(const char *txt, int cols, char lines[][DLG_COLS + 1], int max_lines) {
    return dlg_wrap_ex(txt, cols, lines, max_lines, 1);
}

/* Wraps the message and places the panel. A menu drops its blank lines and
 * grows the panel upwards so that every choice is on screen at once. */
/* The game's framed window (Status.njp pattern 10, 640x415), NULL = flat box.
 * A box of any smaller size takes one corner of the art in each quadrant, so
 * the border stays whole however much text it has to hold. */
const sf_upd *g_frame_art;
enum { FRAME_PAT = 10, FRAME_X = 24, FRAME_Y = 32 };

static void draw_frame(sf_surface *s, const sf_upd *u, int x, int y, int w, int h) {
    if (x < 0 || y < 0 || x + w > s->w || y + h > s->h || FRAME_PAT >= u->npatterns) return;
    const int32_t *r = u->patterns[FRAME_PAT].rect;
    for (int q = 0; q < 4; q++) {
        int right = q & 1, low = q >> 1;
        int x0 = x + (right ? w / 2 : 0), y0 = y + (low ? h / 2 : 0);
        sf_surface part = { s->px + y0 * s->pitch + x0, right ? w - w / 2 : w / 2,
                            low ? h - h / 2 : h / 2, s->pitch };
        int ax = (right ? x + w - r[2] : x) - x0, ay = (low ? y + h - r[3] : y) - y0;
        sf_draw_pattern(&part, u, FRAME_PAT, ax - r[0], ay - r[1], -1);
    }
}

/* Camera of the frame being shown, for balloons that follow their speaker. */
int g_cam_x, g_cam_y;

enum { BALLOON_COLS = DLG_COLS < 66 ? DLG_COLS : 66, BALLOON_ROWS = 28, BALLOON_LINE_H = 12 };

const sf_upd *g_balloon_art;

/* The speaker's feet on screen. */
static void balloon_anchor(const sf_dlg *d, int *x, int *y) {
    int sx, sy;
    sf_obl_world_to_pixel(d->wx, d->wy, &sx, &sy);
    *x = zoom_sx(sx - g_cam_x);
    *y = zoom_sy(sy - g_cam_y);
}

/* The engine's talk balloon (0x456bb0, flags 0x101 / 0x201): a box sized to
 * the text, 6 px a column and 12 a line plus 4 px of margin on each side,
 * with its point (x, y) 12 px right of its centre and 16 px under its foot. */
static int balloon_layout(const sf_dlg *d, char lines[][DLG_COLS + 1],
                          sf_ui_rect *pan, int *rows) {
    /* The engine's text box (0x456550) keeps every line, blank ones too, menus
     * included: the height counts a line per line break. */
    int n = dlg_wrap_ex(d->text, BALLOON_COLS, lines, DLG_MAX_LINES, 0), widest = 1, x, y;
    for (int i = 0; i < n; i++) {
        int len = 0;
        for (const char *c = lines[i]; *c; c++) len += *c != '~';
        if (len > widest) widest = len;
    }
    *rows = n < 1 ? 1 : n < BALLOON_ROWS ? n : BALLOON_ROWS;
    pan->w = widest * 6 + 8;
    pan->h = *rows * BALLOON_LINE_H + 8;
    balloon_anchor(d, &x, &y);
    if (d->status) {
        /* the companion's status balloon: its first tick (0x4506b0) re-anchors it
         * through 0x4575f0 at (x + 20 - w / 2 - 12, y - 80 - h + 16) */
        pan->x = x + 20 - pan->w / 2 - 12;
        pan->y = y - 80 - pan->h + 16;
    } else {
        y -= d->lift;
        pan->x = x + 12 - pan->w / 2;
        pan->y = y - 16 - pan->h;
    }
    /* "Keep Balloons On Screen" (off: the engine's place, whatever the screen shows) */
    if (g_opt.balloon_on_screen) {
        if (pan->x > SCREEN_W - pan->w - 9) pan->x = SCREEN_W - pan->w - 9;
        if (pan->x < 9) pan->x = 9;
        if (pan->y < 9) pan->y = 9;
    }
    return n;
}

/* White, widened 8 px on every side; a rim of four lines (two black, then
 * grey 0xA0 and 0xE0 going in) 9 px out; Hukidasi.njp corners 0..3 (9x9)
 * over the rim's ends, and the tail under the middle: 4 (speech) at y + h + 5
 * or 5 (bubbles) at y + h + 10. */
static void draw_balloon(sf_surface *s, const sf_dlg *d, const sf_ui_rect *p) {
    static const uint32_t rim[4] = { 0xFF000000u, 0xFF000000u, 0xFFA0A0A0u, 0xFFE0E0E0u };
    const uint32_t white = 0xFFFFFFFFu;
    int x = p->x, y = p->y, w = p->w, h = p->h;
    fill_rect(s, x, y - 8, w, h + 16, white);
    fill_rect(s, x - 8, y, 9, h, white);
    fill_rect(s, x + w - 1, y, 9, h, white);
    for (int i = 0; i < 4; i++) {
        fill_rect(s, x, y - 9 + i, w, 1, rim[i]);
        fill_rect(s, x, y + h + 8 - i, w, 1, rim[i]);
        fill_rect(s, x - 9 + i, y, 1, h, rim[i]);
        fill_rect(s, x + w + 8 - i, y, 1, h, rim[i]);
    }
    if (!g_balloon_art) return;
    sf_draw_pattern(s, g_balloon_art, 0, x - 9, y - 9, -1);
    sf_draw_pattern(s, g_balloon_art, 2, x + w, y - 9, -1);
    sf_draw_pattern(s, g_balloon_art, 1, x - 9, y + h, -1);
    sf_draw_pattern(s, g_balloon_art, 3, x + w, y + h, -1);
    if (d->thought) sf_draw_pattern(s, g_balloon_art, 5, x + w / 2 - 5, y + h + 10, -1);
    else sf_draw_pattern(s, g_balloon_art, 4, x + w / 2 - 5, y + h + 5, -1);
}

static int dlg_layout(const sf_dlg *d, const sf_ui_layout *ui, char lines[][DLG_COLS + 1],
                      sf_ui_rect *pan, int *rows) {
    if (d->anchored) return balloon_layout(d, lines, pan, rows);
    *pan = sf_ui_resolve(ui, "dlg_panel", SCREEN_W, SCREEN_H, 560, 96);
    int n = dlg_wrap(d->text, (pan->w - 16) / 6, lines, DLG_MAX_LINES);
    *rows = (pan->h - 38) / DLG_LINE_H;
    if (*rows < 1) *rows = 1;
    if (d->nitems > 0) {
        int k = 0;
        for (int i = 0; i < n; i++)
            if (!line_is_blank(lines[i])) {
                if (k != i) memcpy(lines[k], lines[i], sizeof lines[k]);
                k++;
            }
        n = k;
        int max_rows = (SCREEN_H - 8 - 38) / DLG_LINE_H;
        int want = n < max_rows ? n : max_rows;
        if (want > *rows) {
            int bottom = pan->y + pan->h;
            *rows = want;
            pan->h = 38 + want * DLG_LINE_H;
            pan->y = bottom - pan->h;
        }
    }
    /* Room for the frame around the text. */
    if (g_frame_art && pan->y + pan->h + FRAME_Y > SCREEN_H) pan->y = SCREEN_H - FRAME_Y - pan->h;
    return n;
}

/* Draws the box when `s` is given. Returns the menu item under (mx, my), or -1. */
int dlg_walk(sf_surface *s, const sf_dlg *d, const sf_ui_layout *ui, const sf_i18n *i18n,
                    int mx, int my, int hot) {
    static char lines[DLG_MAX_LINES][DLG_COLS + 1];
    sf_ui_rect pan;
    int rows, hit = -1;
    if (!d->open) return -1;
    int n = dlg_layout(d, ui, lines, &pan, &rows);

    if (s && d->anchored) {
        draw_balloon(s, d, &pan);
    } else if (s) {
        if (g_frame_art) {
            draw_frame(s, g_frame_art, pan.x - FRAME_X, pan.y - FRAME_Y,
                       pan.w + 2 * FRAME_X, pan.h + 2 * FRAME_Y);
        } else {
            fill_rect(s, pan.x, pan.y, pan.w, pan.h, 0xEC161A22u);
            stroke_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFFF0D060u);
        }
        if (d->speaker[0]) {
            char key[96];
            snprintf(key, sizeof key, "npc.%s", d->speaker);
            draw_text(s, pan.x + 8, pan.y + 5, sf_tr(i18n, key, d->speaker), 0xFFF0D880u);
        }
        fill_rect(s, pan.x + 6, pan.y + 17, pan.w - 12, 1, 0xFF485266u);
    }

    int item = 0;
    for (int r = 0; r < rows && d->line0 + r < n; r++) {
        /* the balloon's text cells start 4 px in: capitals 6 px down */
        int pitch = d->anchored ? BALLOON_LINE_H : DLG_LINE_H;
        int x = pan.x + (d->anchored ? 4 : 8), in_item = 0;
        int y = pan.y + (d->anchored ? 6 : 24) + r * pitch;
        for (const unsigned char *c = (const unsigned char *)lines[d->line0 + r]; *c; c++) {
            if (*c == '~') {
                if (in_item) item++;
                in_item = !in_item;
                continue;
            }
            int wide = g_font && !g_opt.latin1_accents && sjis_lead(*c) && c[1] >= 0x40; /* a pair kept by scs_text_to_ascii */
            int cw = wide ? 12 : 6;
            if (in_item && mx >= x && mx < x + cw && my >= y - 2 && my < y + pitch - 2)
                hit = item;
            if (s) {
                uint32_t col = 0xFFE8EEF6u;
                if (in_item) col = item == hot ? 0xFFFFE070u : 0xFF98D8FFu;
                if (d->anchored)
                    col = !in_item ? 0xFF000000u : item == hot ? 0xFFFF0000u : 0xFF606060u;
                if (wide) {
                    char pair[3] = { (char)c[0], (char)c[1], 0 };
                    draw_text(s, x, y - 2, pair, col);
                } else {
                    draw_glyph(s, x, y - 2, *c, col);
                }
            }
            if (wide) c++;
            x += cw;
        }
        if (in_item) item++;
    }

    if (s && d->nitems == 0 && !d->anchored) {
        const char *hint = sf_tr(i18n, "ui.dlg_next", "NEXT");
        draw_text(s, pan.x + pan.w - text_px_width(hint) - 8, pan.y + pan.h - 14, hint,
                  0xFF98E0A0u);
    }
    return hit;
}

void draw_dialogue_ui(sf_surface *s, const sf_dlg *d, const sf_ui_layout *ui,
                             const sf_i18n *i18n, int mx, int my) {
    if (!d->open) return;
    int hover = dlg_walk(NULL, d, ui, i18n, mx, my, -1);
    dlg_walk(s, d, ui, i18n, mx, my, hover >= 0 ? hover : d->sel);
}

/* Character numbers: 0 = the player, 10000000 + object, 12000000 + NPC,
 * 14000000 + enemy (ids from Scenario.Mct). */
static int game_char_box(const sf_game *g, int32_t ch, int32_t *x, int32_t *y, const int32_t **rect) {
    static const int32_t none[4];
    const sf_world *w = g->w;
    *rect = none;
    if (ch == 0) { *x = g->px; *y = g->py; *rect = PLAYER_RECT; return 1; }
    if (!w->has_mct) return 0;
    if (ch >= 14000000 && ch < 16000000) {
        for (int i = 0; i < w->mct.nenemies; i++)
            if (w->mct.enemies[i].id == ch - 14000000) {
                *x = w->mct.enemies[i].x; *y = w->mct.enemies[i].y; *rect = w->mct.enemies[i].rect;
                for (int k = 0; k < MAX_ENEMIES; k++) { /* the object itself (0x4299e0), where it walked to */
                    const enemy_t *e = &w->enemies[k];
                    if (e->active && e->has_es && e->mct_idx == i) { *x = e->x; *y = e->y; *rect = e->rect; }
                }
                return 1;
            }
    } else if (ch >= 12000000) {
        for (int i = 0; i < w->mct.nnpcs; i++)
            if (w->mct.npcs[i].id == ch - 12000000) {
                *x = w->mct.npcs[i].x; *y = w->mct.npcs[i].y; *rect = w->mct.npcs[i].rect;
                for (int k = 0; k < MAX_NPCS; k++) /* a wandering NPC is where it walked to */
                    if (w->npcs[k].active && w->npcs[k].mct_idx == i) { *x = w->npcs[k].x; *y = w->npcs[k].y; }
                return 1;
            }
    } else if (ch >= 10000000) {
        for (int i = 0; i < w->mct.nobjs; i++)
            if (w->mct.objs[i].id == ch - 10000000) {
                *x = w->mct.objs[i].x; *y = w->mct.objs[i].y; *rect = w->mct.objs[i].rect; return 1;
            }
    }
    return 0;
}

static int game_char_pos(const sf_game *g, int32_t ch, int32_t *x, int32_t *y) {
    const int32_t *r;
    return game_char_box(g, ch, x, y, &r);
}

/* How high over its feet a character's balloon points: TALK's y operand when
 * given (it is added to the screen y), else the engine's per-character value
 * (+0xe8). For a scenario NPC that is the tail's last word t11 (-65 in all 25, the
 * same as TALKPARTNERSTATUS's operand), added to the screen y: 65 up. For anything else the engine
 * reads that object's own +0xe8 (an enemy's stat word, the player's experience); no shipped script talks
 * as anything but an NPC (all 211 TALKs), so the values below for enemies and objects never occur. */
static int game_talk_lift(const sf_game *g, const sf_scr_talk *t) {
    if (t->y_offset != -1) return -t->y_offset;
    const sf_world *w = g->w;
    int32_t ch = t->speaker;
    if (w->has_mct && ch >= 14000000 && ch < 16000000) {
        for (int i = 0; i < w->mct.nenemies; i++)
            if (w->mct.enemies[i].id == ch - 14000000) return w->mct.enemies[i].label_y;
    } else if (w->has_mct && ch >= 12000000 && ch < 14000000) {
        for (int i = 0; i < w->mct.nnpcs; i++)
            if (w->mct.npcs[i].id == ch - 12000000) {
                sf_mct_npc_tail tl;
                if (sf_mct_npc_tail_get(&w->mct, i, &tl)) return -tl.balloon_y;
                return w->mct.npcs[i].label_y;
            }
    }
    return 80; /* the player and objects: never reached by the shipped scripts */
}

static npc_t *game_npc(sf_game *g, int32_t ch) {
    for (int i = 0; i < MAX_NPCS; i++)
        if (g->w->npcs[i].active && g->w->npcs[i].mct_id == ch - 12000000) return &g->w->npcs[i];
    return NULL;
}

/* The items of one list (0 = backpack, WH_LIST = warehouse) as the service
 * commands want them. Returns the count. */
static int game_econ_list(sf_game *g, int list, sf_econ_kind *kinds, sf_econ_item *out) {
    sf_inv *inv = g->inv;
    int n = 0;
    for (int i = 0; i < inv->bag_count; i++) {
        if (inv->bag_at[i].list != list) continue;
        kinds[n] = item_kind(inv->bag[i]);
        out[n] = (sf_econ_item){ &kinds[n], &inv->bag_st[i] };
        n++;
    }
    return n;
}

/* The player's gear as the service commands want it: the eleven slots in
 * save order and the backpack (not the belt). Returns the backpack count. */
static int game_econ_items(sf_game *g, sf_econ_kind *kinds, sf_econ_item *eq, sf_econ_item *bag) {
    sf_inv *inv = g->inv;
    for (int i = 0; i < SF_ECON_NEQUIP; i++) {
        eq[i] = (sf_econ_item){ NULL, NULL };
        if (!inv->eq[i]) continue;
        kinds[i] = item_kind(inv->eq[i]);
        eq[i] = (sf_econ_item){ &kinds[i], &inv->eq_st[i] };
    }
    return game_econ_list(g, 0, kinds + SF_ECON_NEQUIP, bag);
}

static void game_effect(sf_game *g, int32_t id, int32_t x, int32_t y, int dir);
static void game_effect_h(sf_game *g, int32_t id, int32_t x, int32_t y, int dir, int32_t height);
static void game_effect_ex(sf_game *g, int32_t id, int32_t x, int32_t y, int dir, int32_t height,
                           const int32_t *corner);
static void game_fx_sort_body(const sf_game *g, missile_t *f, int follow, int32_t x, int32_t y);
static void game_blast_fx(sf_game *g, int32_t x, int32_t y);
static void game_explosion_blast(sf_game *g, int32_t half, int *kills, sf_audio *au);
static void game_trap(sf_game *g, const int32_t *a, int n);
static void game_mine_blast(sf_game *g, int32_t x, int32_t y, int32_t attack, sf_audio *au);
static sobj_t *game_sobj(sf_game *g, int32_t ch);
/* Where CHECKITEMEXIST and DELETEITEM look (0x430f80 ops 58, 59), in the engine's
 * order: the four special lists, the backpack, then the nine worn slots (weapon,
 * body, shield, helmet, boots, accessories 1..4). Not the alternate weapon and
 * shield, the belt, the warehouse or the storage tabs. Returns 1 and the bag
 * entry (or -1 and the worn slot) of the first match. */
static int game_script_find_item(const sf_game *g, int32_t cat, int32_t id, int *bag, int *slot) {
    const sf_inv *inv = g->inv;
    *bag = *slot = -1;
    for (int l = SPEC_LIST0; l < SPEC_LIST0 + NSPEC; l++)
        for (int i = 0; i < inv->bag_count; i++)
            if (inv->bag_at[i].list == l && (int32_t)inv->bag[i]->cat == cat && inv->bag[i]->id == id) {
                *bag = i;
                return 1;
            }
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == 0 && (int32_t)inv->bag[i]->cat == cat && inv->bag[i]->id == id) {
            *bag = i;
            return 1;
        }
    static const int order[9] = { SF_EQUIP_WEAPON, SF_EQUIP_BODY, SF_EQUIP_SHIELD, SF_EQUIP_HEAD,
                                  SF_EQUIP_FEET, SF_EQUIP_ACCESSORY, SF_EQUIP_ACCESSORY + 1,
                                  SF_EQUIP_ACCESSORY + 2, SF_EQUIP_ACCESSORY + 3 };
    for (int k = 0; k < 9; k++) {
        const sf_item *it = inv->eq[order[k]];
        if (it && (int32_t)it->cat == cat && it->id == id) {
            *slot = order[k];
            return 1;
        }
    }
    return 0;
}

void game_net_revive(sf_game *g, int32_t enemy_id, int32_t x, int32_t y, int32_t dir) {
    game_resurrect(g, enemy_id, x, y, dir);
}

void game_net_store(void *user, int32_t id, int32_t value) { pnet_net_flag(user, id, value); }

int32_t game_query(void *user, sf_scr_query q, int32_t a, int32_t b) {
    sf_game *g = user;
    int32_t x = 0, y = 0;
    switch (q) {
    case SF_SCR_Q_PLAYER_LEVEL: return g->level;
    case SF_SCR_Q_PLAYER_SEX:   return g->sex;
    case SF_SCR_Q_GOLD:         return g->gold;
    case SF_SCR_Q_PARTNER_KIND: return g->ps.stats[SF_PS_COMPANION];
    case SF_SCR_Q_CARD_RESULT: return g->card_result;
    case SF_SCR_Q_PARTNER_LIFE:
        if (!g->partner.present) return SF_SCR_NO_VALUE;
        if (!g->partner.active || g->partner.hp < 1) return -1;
        return a ? g->partner.st.hp_max : g->partner.hp;
    case SF_SCR_Q_ENTRY_POINT:  return g->entry_spawn;
    case SF_SCR_Q_ITEM_EXISTS: {
        int bag, slot;
        return game_script_find_item(g, a, b, &bag, &slot);
    }
    case SF_SCR_Q_CHAR_X: return game_char_pos(g, a, &x, &y) ? x : SF_SCR_NO_VALUE;
    case SF_SCR_Q_CHAR_Y: return game_char_pos(g, a, &x, &y) ? y : SF_SCR_NO_VALUE;
    case SF_SCR_Q_ENEMY_ALIVE:
        for (int i = 0; g->w->has_mct && i < g->w->mct.nenemies; i++)
            if (g->w->mct.enemies[i].id == a)
                return !(g->enemy_dead && i < g->nenemy_dead && g->enemy_dead[i]);
        return -1;
    case SF_SCR_Q_REPAIR_PRICE:
    case SF_SCR_Q_UNIDENTIFIED: {
        sf_econ_kind kinds[SF_ECON_NEQUIP + MAX_BAG];
        sf_econ_item eq[SF_ECON_NEQUIP], bag[MAX_BAG];
        int nbag = game_econ_items(g, kinds, eq, bag);
        if (q == SF_SCR_Q_UNIDENTIFIED) { /* the warehouse counts too (0x51c) */
            sf_econ_kind wk[MAX_BAG];
            sf_econ_item wh[MAX_BAG];
            int nwh = game_econ_list(g, WH_LIST, wk, wh);
            return sf_econ_cmd_has_unidentified(eq, bag, nbag, wh, nwh);
        }
        return sf_econ_cmd_repair_price(a, eq, bag, nbag, g->inv->price_w);
    }
    case SF_SCR_Q_PLAYER_LIFE: /* without a main loop (headless) the player is at full health */
        if (a) return g->php_max ? *g->php_max : g->eff[SF_PS_HP_MAX];
        return g->php ? *g->php : g->eff[SF_PS_HP_MAX] > 0 ? g->eff[SF_PS_HP_MAX] : 1;
    case SF_SCR_Q_PLAYER_MENTAL: return g->eff[a ? SF_PS_MP_MAX : SF_PS_MP];
    case SF_SCR_Q_ANGLE: /* whole degrees, 0 = east, 90 = north, truncated towards zero */
        return (int32_t)(atan2(-(double)b, (double)a) * 57.29579143313326);
    case SF_SCR_Q_CHAR_TRANS: {
        const sobj_t *so = game_sobj(g, a);
        return so ? so->trans : -1;
    }
    case SF_SCR_Q_SPELL_KNOWN:
        return a >= 0 && a < SF_PSTAT_NSPELLS && g->ps.spell_flags[a] == 3;
    case SF_SCR_Q_CLASS: /* of the class the status window offers (save stat 2) */
        switch (g->ps.stats[SF_PS_CLASS_OFFER]) {
        case SF_CLASS_NOVICE:  return 0;
        case SF_CLASS_WARRIOR: return 1;
        case SF_CLASS_HUNTER:  return 2;
        case SF_CLASS_WIZARD:  return 3;
        default:               return -1;
        }
    case SF_SCR_Q_PLAYER_DIST: { /* 0x4143c0: the gap between the two boxes, whatever kind of character it is */
        const int32_t *r;
        return game_char_box(g, a, &x, &y, &r) ? sf_ai_gap((int32_t)g->px, (int32_t)g->py, PLAYER_RECT, x, y, r) : -1;
    }
    case SF_SCR_Q_CHAR_CHECK: { /* CCHECKn (0x4346b0 case 9): button held on object n, within reach */
        if (!g->ptr_held || g->ptr_obj < 0 || a != 10000000 + g->ptr_obj) return 0;
        for (int i = 0; i < MAX_SOBJS; i++) {
            const sobj_t *so = &g->w->sobjs[i];
            if (!so->active || so->mct_id != g->ptr_obj) continue;
            return sf_ai_gap(so->x, so->y, so->rect, g->px, g->py, PLAYER_RECT) <= PLAYER_REACH;
        }
        return 0;
    }
    case SF_SCR_Q_PLAY_MODE: return g->net_mode;  /* 0x4346b0: 0 single player, 1 host, 2 client */
    case SF_SCR_Q_MY_PLAYER_NO: return g->net_slot;
    default: return 0; /* single player, player number 0 */
    }
}

static int game_char_pos(const sf_game *g, int32_t ch, int32_t *x, int32_t *y);

/* TALKPARTNERSTATUS: the sheet of companion `kind`, laid out as the engine
 * prints it. The numbers are its table values at the level it has reached
 * (no gear); level and experience are the active companion's, whoever is
 * asked about. The engine prints the defense once more under "M Evasion
 * Rate"; so does this. Returns 0 if there is no such companion. */
static int game_partner_sheet(sf_game *g, int kind, char *dst, size_t sz) {
    static const char *const elem[8] = { "Fire", "Water", "Earth", "Thunder",
                                         "Holy", "Dark", "Gel", "Metal" };
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    sf_partner_look look;
    sf_partner_stats st;
    if (kind < 0 || kind >= SF_PARTNER_COUNT || sf_partner_look_get(tbd, kind, &look) != 0) return 0;
    const int32_t *ps = g->ps.stats;
    int level = kind == ps[SF_PS_COMPANION] ? ps[SF_PS_COMPANION_LEVEL] : g->ps.comp_level[kind];
    sf_partner_stats_get(tbd, kind, level, &st);
    char name[64], key[32], exp[64];
    scs_text_to_ascii(name, sizeof name, look.name ? look.name : "");
    int cap = sf_pstat_companion_cap(ps[SF_PS_LEVEL]);
    if (ps[SF_PS_COMPANION_LEVEL] != cap)
        snprintf(exp, sizeof exp, "%-14s %5d", sf_tr(g->i18n, "ui.ps_exp", "Experience"),
                 (int)ps[SF_PS_COMPANION_EXP]);
    else if (cap == SF_PSTAT_COMPANION_LEVEL_MAX)
        snprintf(exp, sizeof exp, "%s", sf_tr(g->i18n, "ui.ps_exp_max", "Experience   Max"));
    else
        snprintf(exp, sizeof exp, "%s", sf_tr(g->i18n, "ui.ps_exp_limit", "Experience Limit"));
    int e = st.raw[13];
    snprintf(key, sizeof key, "ui.elem%d", e);
    char utf[1024];
    snprintf(utf, sizeof utf,
             "%s\n\n%-14s %5d\n%-14s %5d\n%-14s %5s\n"
             "%-14s %5d  %-14s %5d\n%-14s %5d  %-14s %5d\n"
             "%-14s %5d  %-14s %5d\n%-14s %5d  %-14s %5d\n%s",
             name,
             sf_tr(g->i18n, "ui.ps_level", "Level"), (int)ps[SF_PS_COMPANION_LEVEL],
             sf_tr(g->i18n, "ui.ps_hp", "HP"), (int)st.raw[3],
             sf_tr(g->i18n, "ui.ps_attribute", "Attribute"),
             e >= 0 && e < 8 ? sf_tr(g->i18n, key, elem[e]) : "?",
             sf_tr(g->i18n, "ui.ps_attack", "Attack"), (int)st.raw[5],
             sf_tr(g->i18n, "ui.ps_defense", "Defense"), (int)st.raw[7],
             sf_tr(g->i18n, "ui.ps_hit", "Hit Rate"), (int)st.raw[6],
             sf_tr(g->i18n, "ui.ps_evasion", "Evasion Rate"), (int)st.raw[8],
             sf_tr(g->i18n, "ui.ps_m_defense", "M Defense"), (int)st.raw[10],
             sf_tr(g->i18n, "ui.ps_m_evasion", "M Evasion Rate"), (int)st.raw[7],
             sf_tr(g->i18n, "ui.ps_attack_speed", "Attack Speed"), (int)st.raw[0],
             sf_tr(g->i18n, "ui.ps_walk_speed", "Walking Speed"), (int)st.raw[1], exp);
    tr_text_to_latin1(dst, sz, utf);
    return 1;
}

/* 0x4507a0, the sheet TAB + click on the companion opens: unlike TALKPARTNERSTATUS it prints the
 * companion object's own numbers (gear and Moon included, the HP it has now over its maximum) under
 * the name in brackets, and still repeats the defense under "M Evasion Rate". */
static int game_partner_live_sheet(sf_game *g, char *dst, size_t sz) {
    static const char *const elem[8] = { "Fire", "Water", "Earth", "Thunder",
                                         "Holy", "Dark", "Gel", "Metal" };
    const partner_t *pt = &g->partner;
    const int32_t *ps = g->ps.stats;
    char name[64], key[32], exp[64];
    scs_text_to_ascii(name, sizeof name, pt->look.name ? pt->look.name : "");
    int cap = sf_pstat_companion_cap(ps[SF_PS_LEVEL]);
    if (ps[SF_PS_COMPANION_LEVEL] != cap)
        snprintf(exp, sizeof exp, "%-14s %5d", sf_tr(g->i18n, "ui.ps_exp", "Experience"),
                 (int)ps[SF_PS_COMPANION_EXP]);
    else if (cap == SF_PSTAT_COMPANION_LEVEL_MAX)
        snprintf(exp, sizeof exp, "%s", sf_tr(g->i18n, "ui.ps_exp_max", "Experience   Max"));
    else
        snprintf(exp, sizeof exp, "%s", sf_tr(g->i18n, "ui.ps_exp_limit", "Experience Limit"));
    int e = pt->st.element;
    snprintf(key, sizeof key, "ui.elem%d", e);
    char utf[1024];
    snprintf(utf, sizeof utf,
             "[%s]\n\n%-14s %5d\n%-10s %4d/%4d\n%-14s %5s\n"
             "%-14s %5d  %-14s %5d\n%-14s %5d  %-14s %5d\n"
             "%-14s %5d  %-14s %5d\n%-14s %5d  %-14s %5d\n%s",
             name,
             sf_tr(g->i18n, "ui.ps_level", "Level"), (int)ps[SF_PS_COMPANION_LEVEL],
             sf_tr(g->i18n, "ui.ps_hp", "HP"), (int)pt->hp, (int)pt->st.hp_max,
             sf_tr(g->i18n, "ui.ps_attribute", "Attribute"),
             e >= 0 && e < 8 ? sf_tr(g->i18n, key, elem[e]) : "?",
             sf_tr(g->i18n, "ui.ps_attack", "Attack"), (int)pt->st.attack,
             sf_tr(g->i18n, "ui.ps_defense", "Defense"), (int)pt->st.defense,
             sf_tr(g->i18n, "ui.ps_hit", "Hit Rate"), (int)pt->st.hit,
             sf_tr(g->i18n, "ui.ps_evasion", "Evasion Rate"), (int)pt->st.evasion,
             sf_tr(g->i18n, "ui.ps_m_defense", "M Defense"), (int)pt->st.m_defense,
             sf_tr(g->i18n, "ui.ps_m_evasion", "M Evasion Rate"), (int)pt->st.defense,
             sf_tr(g->i18n, "ui.ps_attack_speed", "Attack Speed"), (int)pt->st.attack_speed,
             sf_tr(g->i18n, "ui.ps_walk_speed", "Walking Speed"), (int)pt->st.walk_speed, exp);
    tr_text_to_latin1(dst, sz, utf);
    return 1;
}

void game_talk(void *user, const sf_scr_talk *t) {
    sf_game *g = user;
    sf_dlg *d = g->dlg;
    /* 0x4530c0 (the start of a talk balloon, TALK and TALKPARTNERSTATUS alike): an open text box, the gold
     * amount box, is closed first; then nothing is made while another balloon is up. */
    if (t->status_of >= 0 || sf_scs_string(&g->w->scs, t->msg_id)) g->inv->gprompt.open = 0;
    if (t->status_of >= 0) { /* the partner window, no menu */
        g->talk_window = 1;
        if (d->open) return;
        memset(d, 0, sizeof *d);
        if (!game_partner_sheet(g, t->status_of, d->text, sizeof d->text)) return;
        d->cancel_item = -1;
        const npc_t *n = game_npc(g, t->speaker);
        if (n) snprintf(d->speaker, sizeof d->speaker, "%s", n->name);
        d->anchored = game_char_pos(g, t->speaker, &d->wx, &d->wy);
        d->lift = game_talk_lift(g, t);
        d->thought = t->window != 0;
        ui_close_all(g); /* 0x430f80: a TALK shuts every window */
        d->open = 1;
        g->talk_serial++;
        return;
    }
    const char *raw = sf_scs_string(&g->w->scs, t->msg_id);
    if (raw) g->talk_window = t->window; /* decides the pose of stopped NPCs */
    if (!raw || d->open) return; /* like the engine, a TALK is dropped while a box is up */
    char key[64], fmt[2048];
    snprintf(key, sizeof key, "dlg.%s.%d", g->w->scenario_id, (int)t->msg_id);
    const char *tr = sf_tr(g->i18n, key, raw);
    sf_scr_format(&g->vm, tr, fmt, sizeof fmt);

    memset(d, 0, sizeof *d);
    if (tr == raw) scs_text_to_ascii(d->text, sizeof d->text, fmt);
    else tr_text_to_latin1(d->text, sizeof d->text, fmt);
    int marks = 0;
    for (const char *c = d->text; *c; c++) marks += *c == '~';
    d->nitems = marks / 2;
    d->cancel_item = t->cancel_item;
    const npc_t *n = game_npc(g, t->speaker);
    if (n) snprintf(d->speaker, sizeof d->speaker, "%s", n->name);
    d->anchored = game_char_pos(g, t->speaker, &d->wx, &d->wy);
    d->lift = game_talk_lift(g, t);
    d->thought = t->window != 0;
    ui_close_all(g); /* 0x430f80, 0x426200: a TALK shuts every window */
    d->open = 1;
    g->talk_serial++;
}

int game_script_rand(void *user) { return sf_crt_rand_cb(user); }

static int game_loot_ctx(sf_game *g, sf_loot_ctx *ctx) {
    if (!g->items->has_ibn || !g->items->has_tbd) return 0;
    memset(ctx, 0, sizeof *ctx);
    ctx->tbd = &g->items->tbd;
    ctx->ibn = &g->items->ibn;
    return 1;
}

/* INITTRADE: stocks a shop from a row of the stock table (Table.Tbd 0x20). The engine instantiates each picked item
 * (its state rolls draw from rand()) before it looks for room in the grid, so an item that does not fit has
 * still used its draws (confirmed against the original's draw count in the Tower of Ordeal town). */
typedef struct { sf_item_bank *ib; sf_econ_state st[SF_SHOP_MAX_ITEMS * 4]; int n; } shop_roll_t;
static void shop_roll_hook(void *user, const sf_item *it, sf_loot_rng *rng) {
    (void)rng;
    shop_roll_t *r = user;
    if (r->n < (int)(sizeof r->st / sizeof *r->st)) item_roll(r->ib, it, &r->st[r->n]);
    r->n++;
}

static void shop_fill(sf_game *g, int32_t shop, int32_t row) {
    sf_shop *sh = &g->shops[shop];
    sf_loot_ctx ctx;
    static sf_shop_slot slots[SF_SHOP_MAX_ITEMS];
    static shop_roll_t rolled;
    sh->n = 0;
    if (!game_loot_ctx(g, &ctx)) return;
    rolled.ib = g->items;
    rolled.n = 0;
    ctx.hook = shop_roll_hook;
    ctx.hook_user = &rolled;
    int n = sf_loot_shop(&ctx, row, &sf_crt, slots, SF_SHOP_MAX_ITEMS);
    for (int i = 0; i < n && sh->n < MAX_STOCK; i++)
        if (slots[i].item && slots[i].seq < (int)(sizeof rolled.st / sizeof *rolled.st)) {
            sh->st[sh->n] = rolled.st[slots[i].seq];
            sh->cx[sh->n] = slots[i].x;
            sh->cy[sh->n] = slots[i].y;
            sh->stock[sh->n++] = slots[i].item;
        }
}

/* CREATEITEMTABLE: the drop table's items, spread on a ring like the engine does. */
typedef struct { sf_game *g; int32_t x, y; int k, rolls; } drop_ring;

/* 0x417550 makes each item (and rolls its attributes) right after the roll that picked it, before the next roll */
static void drop_ring_put(void *user, const sf_item *it, sf_loot_rng *rng) {
    (void)rng;
    drop_ring *r = user;
    /* the ring's step is the engine's own "2 pi" at 0x4751c8 (6.29184, not 6.2831853),
     * the point 0x4140a0 (both offsets cut toward zero) */
    double a = r->rolls > 0 ? (double)r->k++ * 6.29184 / (double)r->rolls : 0.0;
    int32_t dx, dy;
    sf_geom_point_from_angle(r->x, r->y, a, SF_LOOT_DROP_RING_RADIUS, &dx, &dy);
    world_spawn_drop(r->g->w, r->g->items, it, dx, dy);
}

static void game_drop_table(sf_game *g, int32_t table, int32_t x, int32_t y) {
    sf_loot_ctx ctx;
    if (!game_loot_ctx(g, &ctx)) return;
    drop_ring r = { g, x, y, 0, sf_loot_drop_rolls(&ctx, table, 1) };
    ctx.hook = drop_ring_put;
    ctx.hook_user = &r;
    sf_loot_drop_table(&ctx, table, 1, &sf_crt, NULL, 0);
}

static sobj_t *game_sobj(sf_game *g, int32_t ch) {
    for (int i = 0; i < MAX_SOBJS; i++)
        if (g->w->sobjs[i].active && g->w->sobjs[i].mct_id == ch - 10000000) return &g->w->sobjs[i];
    return NULL;
}

/* MESSAGEBOX / MESSAGEBOXVALUE: text hanging on a character for this tick. */
static void game_label(sf_game *g, int32_t ch, int32_t ox, int32_t oy, const char *text,
                       int32_t r, int32_t gr, int32_t b, int32_t alpha, int value) {
    sf_world *w = g->w;
    int32_t x, y;
    if (w->nlabels >= MAX_LABELS || alpha <= 0 || !game_char_pos(g, ch, &x, &y)) return;
    label_t *l = &w->labels[w->nlabels++];
    l->x = x; l->y = y;
    l->ox = ox < -4000 ? -4000 : ox > 4000 ? 4000 : ox;
    l->oy = oy < -4000 ? -4000 : oy > 4000 ? 4000 : oy;
    l->value = value;
    snprintf(l->text, sizeof l->text, "%.*s", (int)sizeof l->text - 1, text);
    l->rgb = ((uint32_t)(r & 255) << 16) | ((uint32_t)(gr & 255) << 8) | (uint32_t)(b & 255);
    l->alpha = alpha > 1000 ? 1000 : alpha;
}

/* RESSURECT: a dead scenario enemy stands again at (x, y) with all its HP,
 * as it was placed. Nothing happens to one that is alive. */
void game_resurrect(sf_game *g, int32_t ch, int32_t x, int32_t y, int32_t dir) {
    sf_world *w = g->w;
    int mi = -1, slot = -1;
    for (int i = 0; w->has_mct && i < w->mct.nenemies; i++)
        if (w->mct.enemies[i].id == ch - 14000000) { mi = i; break; }
    if (mi < 0) return;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &w->enemies[i];
        if (e->has_es && e->mct_idx == mi && (e->active || slot < 0)) slot = i;
    }
    if (slot >= 0 && w->enemies[slot].active && w->enemies[slot].state != ST_DEAD) return;
    if (slot < 0 && !(g->enemy_dead && mi < g->nenemy_dead && g->enemy_dead[mi])) return;
    const int revived = slot >= 0 ? w->enemies[slot].net_revive : 0; /* +0x1e4 counts on */
    for (int i = 0; slot < 0 && i < MAX_ENEMIES; i++)
        if (!w->enemies[i].active) slot = i;
    if (slot < 0) return; /* OpenSF keeps MAX_ENEMIES at once */
    const sf_mct_char *src = &w->mct.enemies[mi];
    if (sf_mct_char_bodiless(src)) {
        world_place_hole(w, slot, mi);
        w->enemies[slot].net_revive = revived;
        w->enemies[slot].x = w->enemies[slot].home_x = x;
        w->enemies[slot].y = w->enemies[slot].home_y = y;
        if (g->enemy_phase && mi < g->nenemy_phase) w->enemies[slot].phase = g->enemy_phase[mi];
        if (g->enemy_dead && mi < g->nenemy_dead) g->enemy_dead[mi] = 0;
        return;
    }
    int ai = get_enemy_asset(w, g->gamedir, src->char_id);
    if (ai < 0) return;
    enemy_t *e = &w->enemies[slot];
    *e = (enemy_t){
        .active = 1, .state = ST_IDLE, .x = x, .y = y, .dir = dir & 7, .anim = E_ANIM_IDLE,
        .hp = 35, .max_hp = 35, .home_x = x, .home_y = y, .asset_idx = ai, .mct_idx = mi,
        .has_es = 1, .net_revive = revived,
    };
    sf_enemy_decode(&e->es, w->mct.enemy_tails[mi]);
    memcpy(e->rect, src->rect, sizeof src->rect);
    e->brain = sf_aid_find(&g->items->aid, e->es.ai_name);
    if (e->es.hp_max > 0) e->hp = e->max_hp = e->es.hp_max;
    snprintf(e->name, sizeof e->name, "%s", src->name);
    e->missile_asset = e->es.missile_id >= 0 ? get_opt_asset(w, g->gamedir, enemy_missile_folder(e->es.missile_id)) : -1;
    if (g->enemy_phase && mi < g->nenemy_phase) e->phase = g->enemy_phase[mi]; /* the object is the map's */
    if (g->enemy_dead && mi < g->nenemy_dead) g->enemy_dead[mi] = 0; /* ELIVn is 1 again */
}

/* One walking step of a wandering NPC (the walker 0x454930 as 0x45d9f0 calls it, mode 3 of its goal step 0x454310):
 * the counter is checked against the walk's tick limit (t2) first, the goal is drawn on its first call (x then y, two
 * rand() calls through the shared stream, `rand() % (width + 1) + left` in the original's signed arithmetic), the
 * counter runs on, then the walker steps with the box of the NPC's judgement rectangle against the bodies of the kind
 * mask 0xff (everyone but the NPC itself). Returns 1 while it goes on, 0 when the walk is over; `out` is the new
 * place. */
static int npc_walk_step(const sf_game *g, npc_t *n, int32_t out[2]) {
    out[0] = n->x;
    out[1] = n->y;
    const int told = g->net_mode == 2; /* a network client's people only go where the host says: the walker's mode 0 */
    if (!told && n->wtick == n->wlimit) return 0;
    if (!told && n->wtick == 0) {
        int32_t w = n->warea[2] - n->warea[0] + 1, h = n->warea[3] - n->warea[1] + 1;
        int rx = sf_rng_next(&sf_crt);
        n->wgoal[0] = (w ? rx % w : 0) + n->warea[0];
        int ry = sf_rng_next(&sf_crt);
        n->wgoal[1] = (h ? ry % h : 0) + n->warea[1];
    }
    n->wtick++;
    sf_nav_rect bodies[MAX_ENEMIES + MAX_NPCS + 4];
    int nb = game_bodies(g, 3, (int)(n - g->w->npcs), 0xff, bodies, (int)(sizeof bodies / sizeof *bodies));
    const sf_walk_env env = { &g->w->nav, bodies, nb, bodies, nb, 0, 0 };
    const int32_t cur[2] = { n->x, n->y };
    /* 0x45d9f0's call is 0x454930(walker, out, 0, 0xff, 0); the setup passed the flag +0x6c = 1 (a pass of the
     * goal does not end the walk), jitter chance and interval 0 */
    return sf_walk_move(&n->walk, &env, cur, n->wgoal, n->wgoal, n->rect, (double)n->wspeed, 1, out);
}

/* One state function of the people's class (0x45d3d0 picks it: 1 -> 0x45d620, 2 -> 0x45d9f0, 3 -> 0x45d710, 4..19 ->
 * 0x45d850). Entering a state zeroes the frame counter and the idle timer (+0xfc; the walk sets it to -1), staying in
 * it adds one to both (the walk to the counter only); the call then hands the chart and frame to the screen
 * (draw_anim / draw_frame) and, for an action, decides how it ends. */
static void npc_run_state(const sf_game *g, npc_t *n, int s) {
    const sf_caf *caf = &g->w->npc_cache[n->asset_idx].caf;
    if (s == 1 || s == 3) {
        if (n->state == s) { n->frame++; n->timer++; }
        else { n->state = s; n->frame = 0; n->timer = 0; }
        int anim = s == 1 ? 0 : 2;
        if (s == 3 && n->shown && anim < caf->nanims) {
            /* a chart that does not loop (status bit 0) holds its last frame; the counter itself is held */
            int len = caf_len(caf, anim, n->dir);
            if (!(caf->anims[anim].status & 1) && len <= n->frame) n->frame = len - 1;
        }
        n->draw_anim = anim;
        n->draw_frame = n->frame;
    } else if (s == 2) {
        if (n->state == 2) n->frame++;
        else { n->state = 2; n->frame = 0; n->timer = -1; }
        int32_t out[2];
        if (npc_walk_step(g, n, out)) {
            /* the facing: the wall-follow's direction (slide 1 -> 3, 2 -> 7, 3 -> 5, 4 -> 1), else the octant
             * from where the NPC stood to the goal */
            static const int slide_dir[5] = { -1, 3, 7, 5, 1 };
            if (n->walk.slide >= 1 && n->walk.slide <= 4) n->dir = slide_dir[n->walk.slide];
            else n->dir = sf_world_dir8(n->wgoal[0] - n->x, n->wgoal[1] - n->y);
        } else {
            n->req = 1; /* arrived or stuck: the idle pose next tick (the state is 0 meanwhile) */
            n->state = 0;
        }
        n->x = out[0];
        n->y = out[1];
        n->draw_anim = 1;
        n->draw_frame = n->frame;
    } else if (s >= 4 && s <= 19) {
        int chart = s - 1;
        if (chart >= caf->nanims) return; /* the engine would read a missing chart: not run */
        if (n->state == s) { n->frame++; n->timer++; }
        else { n->state = s; n->frame = 0; n->timer = 0; n->busy = 1; }
        int len = caf_len(caf, chart, n->dir);
        n->draw_anim = chart;
        n->draw_frame = n->frame;
        if (!n->act_loop) {
            if (n->frame == len - 1) { n->busy = 0; n->req = 1; } /* done: back to the idle pose next tick */
        } else if (n->frame == (n->act_at == -1 ? len - 1 : n->act_at)) {
            n->frame = n->act_to == -1 ? -1 : n->act_to - 1; /* the next tick's +1 lands on act_to (or 0) */
        }
    }
}

/* The people, one tick (0x45d150). A free one (movable) that wanders (the tail's t10 = 0) leaves the state alone and,
 * once its idle timer reaches t3 and its walk area is not a point, sets the walker up (0x454210: mode 3, the area,
 * speed t1, tick limit t2, a flag of 1, no jitter) and asks for the walk state, whose timer is -1; any other free one
 * asks for the idle state. A stopped one (C_STOP) asks for the talk pose unless the last talk was in the partner's
 * window, and an action in progress (busy) is left alone; then the pending request is consumed (or the current state
 * runs again). */
static void game_npcs_tick(sf_game *g) {
    for (int i = 0; i < MAX_NPCS; i++) {
        npc_t *n = &g->w->npcs[i];
        if (!n->active) continue;
        if (!n->busy) {
            if (n->movable && n->wander && g->net_mode == 2) { /* 0x45d27f: no wander of its own, it walks to where the host has it */
                if (n->net_pend == 1) {
                    if (n->net_x == n->x && n->net_y == n->y) {
                        n->dir = n->net_dir;
                        n->net_pend = 0;
                    } else {
                        if (n->state != 2) sf_walk_start(&n->walk, n->x, n->y);
                        n->wgoal[0] = n->net_x;
                        n->wgoal[1] = n->net_y;
                        n->req = 2;
                        n->net_pend = 2;
                    }
                }
                if (n->net_pend == 2 && n->net_x == n->x && n->net_y == n->y) {
                    n->dir = n->net_dir;
                    n->net_pend = 0;
                }
            } else if (n->movable && n->wander) {
                if (n->timer == n->widle && (n->warea[0] != n->warea[2] || n->warea[1] != n->warea[3])) {
                    sf_walk_start(&n->walk, n->x, n->y);
                    n->wtick = 0;
                    n->req = 2;
                    n->timer = -1;
                }
            } else if (n->movable) {
                if (n->state != 1) n->req = 1;
            } else if (n->state != 3 && n->req < 4) {
                int want = g->talk_window == 0 ? 3 : 1;
                if (n->state != want) n->req = want;
            }
        }
        int run = n->state;
        if (!n->busy && n->req) { run = n->req; n->req = 0; }
        npc_run_state(g, n, run);
    }
}

/* What an NPC shows now: the chart and frame its state function drew on its last tick. */
void npc_pose(const npc_t *n, const sf_caf *caf, int *anim, int *frame) {
    int a = n->draw_anim;
    int f = n->draw_frame;
    if (a < 0 || a >= caf->nanims || caf->anims[a].charts[n->dir].frames <= 0) { a = 0; f = 0; }
    if (f < 0) f = 0;
    *anim = a;
    /* the draw wraps a looping chart; a state-1 chart is the idle loop */
    *frame = (a == 0 || (caf->anims[a].status & 1)) ? f % caf_len(caf, a, n->dir) : f;
}


/* --test-npc: the people's state machine (0x45d150 and the states 0x45d620 / 0x45d710 / 0x45d850) on the first NPC
 * whose model has the charts it needs, driven with the script commands the engine takes. Returns 0 when all hold. */
static int npc_t_fail;
static void npc_t_check(const char *what, long got, long want) {
    if (got != want) { fprintf(stderr, "npc FAIL %s: got %ld want %ld\n", what, got, want); npc_t_fail = 1; }
}
int game_npc_selftest(sf_game *g) {
    npc_t *n = NULL;
    int len = 0;
    int saved_wander[MAX_NPCS];
    for (int i = 0; i < MAX_NPCS; i++) {
        saved_wander[i] = g->w->npcs[i].wander;
        if (g->w->npcs[i].active && g->w->npcs[i].wander)
            fprintf(stderr, "npc: %s at %d,%d wanders: speed %d, %d ticks, idle %d, area %d,%d..%d,%d\n", g->w->npcs[i].name, (int)g->w->npcs[i].x, (int)g->w->npcs[i].y,
                    (int)g->w->npcs[i].wspeed, (int)g->w->npcs[i].wlimit, (int)g->w->npcs[i].widle,
                    (int)g->w->npcs[i].warea[0], (int)g->w->npcs[i].warea[1], (int)g->w->npcs[i].warea[2],
                    (int)g->w->npcs[i].warea[3]);
        g->w->npcs[i].wander = 0;
    }
    for (int i = 0; i < MAX_NPCS && !n; i++) {
        npc_t *c = &g->w->npcs[i];
        if (!c->active) continue;
        const sf_caf *caf = &g->w->npc_cache[c->asset_idx].caf;
        if (caf->nanims > 3 && caf_len(caf, 3, c->dir) >= 4 && caf_len(caf, 3, c->dir) <= 60) { n = c; len = caf_len(caf, 3, c->dir); }
    }
    if (!n) { fprintf(stderr, "npc: no NPC with a chart 3 of four frames, nothing to test\n"); return 0; }
    int32_t id = n->mct_id + 12000000;
    int32_t a[5];
    int an, fr, w0 = g->talk_window;
    const sf_caf *caf = &g->w->npc_cache[n->asset_idx].caf;
    g->talk_window = 0;
    n->state = 1; n->req = 0; n->busy = 0; n->movable = 1; n->frame = 0;
    for (int t = 0; t < 5; t++) game_npcs_tick(g);
    npc_pose(n, caf, &an, &fr);
    npc_t_check("idle counter after five ticks", n->frame, 5);
    npc_t_check("idle chart", an, 0);
    /* C_STOP: the talk pose from the next tick, its counter from 0 */
    a[0] = id;
    game_command(g, SF_SCS_OP_C_STOP, a, 1);
    game_npcs_tick(g);
    npc_t_check("stopped goes to state 3", n->state, 3);
    npc_t_check("talk counter restarts", n->frame, 0);
    npc_pose(n, caf, &an, &fr);
    npc_t_check("talk chart", an, 2);
    /* the partner's window keeps a stopped NPC idle */
    n->state = 1; n->frame = 0;
    g->talk_window = 1;
    game_npcs_tick(g);
    npc_t_check("partner window: stays idle", n->state, 1);
    g->talk_window = 0;
    /* C_MOVABLE: idle at once, the counter untouched */
    n->state = 3; n->frame = 7;
    game_command(g, SF_SCS_OP_C_MOVABLE, a, 1);
    npc_t_check("movable state", n->state, 1);
    npc_t_check("movable keeps the counter", n->frame, 7);
    /* an action once (repeat -1): chart 3 from frame 0 to the last, then idle again */
    a[0] = id; a[1] = 4; a[2] = -1; a[3] = -1; a[4] = -1;
    game_command(g, SF_SCS_OP_C_ACTIONREQ, a, 5);
    int seen[64] = {0}, ticks = 0;
    for (; ticks < 60 && (ticks == 0 || n->busy); ticks++) {
        game_npcs_tick(g);
        npc_pose(n, caf, &an, &fr);
        npc_t_check("action chart", an, 3);
        if (ticks < 64) seen[ticks] = fr;
    }
    npc_t_check("action plays every frame once", ticks, len);
    for (int k = 0; k < ticks && k < 64; k++) npc_t_check("action frame", seen[k], k);
    game_npcs_tick(g);
    npc_t_check("action ends in idle", n->state, 1);
    /* a loop (repeat 0): frames 0..at, then to..at for ever */
    a[1] = 4; a[2] = 0; a[3] = 1; a[4] = 2;
    game_command(g, SF_SCS_OP_C_ACTIONREQ, a, 5);
    static const int want[] = { 0, 1, 2, 1, 2, 1, 2 };
    for (int k = 0; k < 7; k++) {
        game_npcs_tick(g);
        npc_pose(n, caf, &an, &fr);
        npc_t_check("loop frame", fr, want[k]);
        npc_t_check("loop chart", an, 3);
    }
    npc_t_check("a loop stays busy", n->busy, 1);
    /* back to the start (to = -1) restarts at frame 0 */
    a[1] = 4; a[2] = 0; a[3] = -1; a[4] = 1;
    game_command(g, SF_SCS_OP_C_ACTIONREQ, a, 5);
    static const int want2[] = { 0, 1, 0, 1, 0 };
    n->state = 1;
    for (int k = 0; k < 5; k++) {
        game_npcs_tick(g);
        npc_pose(n, caf, &an, &fr);
        npc_t_check("loop-to-start frame", fr, want2[k]);
    }
    /* C_STOP interrupts the action: the talk pose next tick */
    a[0] = id;
    game_command(g, SF_SCS_OP_C_STOP, a, 1);
    game_npcs_tick(g);
    npc_t_check("stop ends the action", n->state, 3);
    npc_t_check("stop clears busy", n->busy, 0);
    game_command(g, SF_SCS_OP_C_MOVABLE, a, 1);
    g->talk_window = w0;

    /* The wander (0x45d150's walk branch, 0x45d9f0, the walker in mode 3) on this NPC with made-up numbers: speed 10,
     * 30 ticks, idle 5, an area 400 x 200 round where it stands. */
    n->wander = 1;
    n->wspeed = 10; n->wlimit = 30; n->widle = 5;
    n->warea[0] = n->x - 200; n->warea[1] = n->y - 100; n->warea[2] = n->x + 200; n->warea[3] = n->y + 100;
    n->state = 1; n->req = 0; n->busy = 0; n->movable = 1; n->frame = 0; n->timer = 0;
    int32_t home_x = n->x, home_y = n->y;
    uint64_t d0 = sf_crt.draws;
    for (int t = 1; t <= 5; t++) {            /* the timer is checked before the state runs: 0..4 -> no walk yet */
        game_npcs_tick(g);
        npc_t_check("wander idles first: state", n->state, 1);
    }
    npc_t_check("no rand() while idle", (long)(sf_crt.draws - d0), 0);
    npc_t_check("idle timer", n->timer, 5);
    sf_rng ref = sf_crt;                       /* what the walk's goal must be: x then y */
    int rx = sf_rng_next(&ref), ry = sf_rng_next(&ref);
    int32_t wx = rx % (n->warea[2] - n->warea[0] + 1) + n->warea[0], wy = ry % (n->warea[3] - n->warea[1] + 1) + n->warea[1];
    game_npcs_tick(g);
    npc_t_check("walk starts when the timer reaches t3: state", n->state, 2);
    npc_t_check("walk timer", n->timer, -1);
    npc_t_check("walk starts with two rand() calls", (long)(sf_crt.draws - d0), 2);
    npc_t_check("walk goal x", n->wgoal[0], wx);
    npc_t_check("walk goal y", n->wgoal[1], wy);
    npc_pose(n, caf, &an, &fr);
    npc_t_check("walk chart", an, 1);
    npc_t_check("walk first frame", fr, 0);
    {
        int ticks = 1, far = 0, last_x = n->x, last_y = n->y;
        int moved = (n->x != home_x || n->y != home_y);
        npc_t_check("first tick takes a step (or the walk is blocked at once)", moved || n->state == 0, 1);
        while (n->state == 2 && ticks < 100) {
            game_npcs_tick(g);
            ticks++;
            if (n->state == 2) {
                npc_pose(n, caf, &an, &fr);
                npc_t_check("walk frame counts a tick", n->frame, ticks - 1);
            }
            int dx = n->x - last_x, dy = n->y - last_y;
            if (dx < 0) dx = -dx;
            if (dy < 0) dy = -dy;
            if (dx > 11 || dy > 11) far = 1;
            last_x = n->x; last_y = n->y;
        }
        npc_t_check("no step is longer than the speed", far, 0);
        npc_t_check("the walk ends within t2 ticks", ticks <= 31, 1);
        npc_t_check("walk end: state 0 and the request for idle", n->state == 0 && n->req == 1, 1);
        npc_t_check("no further rand() during the walk", (long)(sf_crt.draws - d0), 2);
        npc_t_check("walk timer stays -1", n->timer, -1);
        game_npcs_tick(g);
        npc_t_check("then the idle pose again: state", n->state, 1);
        npc_t_check("idle timer restarts", n->timer, 0);
        npc_t_check("idle frame restarts", n->frame, 0);
    }
    /* C_STOP while walking: the talk pose next tick, the place stays; C_MOVABLE: idle at once, the timer 0 */
    n->timer = 5;
    game_npcs_tick(g);
    npc_t_check("second walk", n->state, 2);
    game_command(g, SF_SCS_OP_C_STOP, a, 1);
    game_npcs_tick(g);
    int sx = n->x, sy = n->y;
    npc_t_check("stopped on the way: talk pose", n->state, 3);
    for (int t = 0; t < 40; t++) game_npcs_tick(g);
    npc_t_check("stopped NPC stays", n->x == sx && n->y == sy, 1);
    game_command(g, SF_SCS_OP_C_MOVABLE, a, 1);
    npc_t_check("movable again: idle", n->state, 1);
    npc_t_check("movable again: timer", n->timer, 0);
    /* an action blocks the walk, the timer is the action's (0 on entering) */
    a[0] = id; a[1] = 4; a[2] = -1; a[3] = -1; a[4] = -1;
    n->timer = 5;
    game_command(g, SF_SCS_OP_C_ACTIONREQ, a, 5);
    npc_t_check("an action request zeroes the timer", n->timer, 0);
    uint64_t d2 = sf_crt.draws;
    for (int t = 0; t < len - 1; t++) {
        game_npcs_tick(g);
        n->timer = n->widle; /* even with the timer at t3 a busy NPC does not walk */
        npc_t_check("action keeps the walk away", n->state, 4);
    }
    npc_t_check("action draws nothing", (long)(sf_crt.draws - d2), 0);
    /* a point as the area never walks */
    n->state = 1; n->req = 0; n->busy = 0; n->timer = 5;
    n->warea[2] = n->warea[0]; n->warea[3] = n->warea[1];
    uint64_t d1 = sf_crt.draws;
    for (int t = 0; t < 10; t++) game_npcs_tick(g);
    npc_t_check("a point area stays put", n->state, 1);
    npc_t_check("a point area draws nothing", (long)(sf_crt.draws - d1), 0);
    n->x = home_x; n->y = home_y;
    for (int i = 0; i < MAX_NPCS; i++) g->w->npcs[i].wander = saved_wander[i];
    fprintf(stderr, "npc: %s\n", npc_t_fail ? "FAIL" : "ALL PASS");
    return npc_t_fail;
}

void game_command(void *user, int32_t opcode, const int32_t *args, int nargs) {
    sf_game *g = user;
    switch (opcode) {
    case SF_SCS_OP_HEALMENTAL:
        g->eff[SF_PS_MP] = g->eff[SF_PS_MP_MAX];
        break;
    case SF_SCS_OP_C_STOP: { /* NPC: stands for a talk (0x45d480 case 0x12) */
        npc_t *n = nargs >= 1 ? game_npc(g, args[0]) : NULL;
        if (n) { n->movable = 0; n->busy = 0; }
        break;
    }
    case SF_SCS_OP_C_MOVABLE: { /* NPC: free again, the idle state at once (case 0x13; the frame counter keeps running) */
        npc_t *n = nargs >= 1 ? game_npc(g, args[0]) : NULL;
        if (n) { n->movable = 1; n->state = 1; n->timer = 0; n->busy = 0; }
        break;
    }
    case SF_SCS_OP_C_ACTIONREQ: { /* NPC, state, repeat (-1 = once), back to frame, at frame (case 0x14) */
        npc_t *n = nargs >= 5 ? game_npc(g, args[0]) : NULL;
        if (!n) break;
        /* States 1 (idle), 2 (walk, not modelled) and 3 (talk pose) are the engine's own; from 4 on the
         * state plays chart state - 1. Anything but -1 as the repeat loops. */
        n->busy = 0;
        n->req = args[1];
        n->act_loop = args[2] != -1;
        n->act_to = args[3];
        n->act_at = args[4];
        n->timer = 0;
        break;
    }
    case SF_SCS_OP_ROUTINNET: /* only reached in PLAYMODE 2 (scr.c): the host runs the block (info 0x22, kind 6) */
        if (nargs >= 1) pnet_script_request(6, args[0]);
        break;
    case SF_SCS_OP_RESSURECT: /* enemy, x, y, facing */
        if (nargs >= 4) {
            game_resurrect(g, args[0], args[1], args[2], args[3]);
            if (g->net_mode == 1) { /* 0x45ce90: the clients stand it up too (info 0x24) */
                enemy_t *e = pnet_find_enemy(g, args[0]);
                if (e) pnet_enemy_revived(g, e, args[1], args[2], args[3]);
            }
        }
        break;
    case SF_SCS_OP_DELETEWARPGATE: /* closes the list WARPGATE opened with the same number */
        if (nargs >= 1 && g_win.warp && g->gate_id == args[0]) g_win.warp = 0; /* 0x26: the window is the list's own */
        break;
    case SF_SCS_OP_DRAWQUESTNAME: /* quest: its name (Table.Tbd 41) for 600 ticks */
        if (nargs >= 1) { g->quest_shown = args[0]; g->quest_flash = 600; }
        break;
    case SF_SCS_OP_SETCOMPASSES: { /* message: the area's name beside the compass */
        const char *raw = nargs >= 1 ? sf_scs_string(&g->w->scs, args[0]) : NULL;
        if (!raw) break;
        char key[64], text[128];
        snprintf(key, sizeof key, "dlg.%s.%d", g->w->scenario_id, (int)args[0]);
        const char *tr = sf_tr(g->i18n, key, raw), *area = localized_area(g->w, g->i18n);
        if (tr != raw) snprintf(text, sizeof text, "%s", tr);
        else if (area != g->w->area_name) snprintf(text, sizeof text, "%s", area);
        else scs_text_to_ascii(text, sizeof text, raw);
        if (!g->foreign) compass_show(text);
        break;
    }
    case SF_SCS_OP_MEMORIZEMAGIC: /* spell: learned (flag 3), at the level it already has */
        if (nargs >= 1 && args[0] >= 0 && args[0] < SF_PSTAT_NSPELLS) {
            g->ps.spell_flags[args[0]] = 3;
            if (g->ps.spell_level[args[0]] < 1) g->ps.spell_level[args[0]] = 1; /* OpenSF's guard */
        }
        break;
    case SF_SCS_OP_GETEXPERIENCE: { /* percent of what this level asks for; at most one level */
        const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
        int lv = g->ps.stats[SF_PS_LEVEL];
        if (nargs < 1 || !tbd || lv < 1 || lv >= SF_PSTAT_LEVEL_MAX) break;
        int64_t gain = (int64_t)sf_pstat_exp_needed(tbd, lv) * args[0] / 100;
        sf_pstat_levelup lu;
        sf_pstat before = g->ps;
        if (gain > INT32_MAX) gain = INT32_MAX;
        if (gain < INT32_MIN) gain = INT32_MIN;
        if (sf_pstat_add_exp(&g->ps, tbd, (int32_t)gain, &lu) && lu.leveled) {
            g->level_up = 1;
            if (lu.class_changed) g->level_up_class = 1;
            game_levelup_msg(g, &before);
            game_player_stats(g, NULL);
        }
        g->level = g->ps.stats[SF_PS_LEVEL];
        g->exp = g->ps.stats[SF_PS_EXP];
        g->eff[SF_PS_EXP] = g->exp;
        break;
    }
    case SF_SCS_OP_ENABLECLASSCHANGE: { /* 1 warrior, 2 hunter, 3 wizard: the class offered */
        static const int32_t cls[4] = { 0, SF_CLASS_WARRIOR, SF_CLASS_HUNTER, SF_CLASS_WIZARD };
        if (nargs >= 1 && args[0] >= 1 && args[0] <= 3) g->ps.stats[SF_PS_CLASS_OFFER] = cls[args[0]];
        break;
    }
    case SF_SCS_OP_CHANGECOLOR: /* the dye window (0x40f9e0) */
        dye_open(g);
        break;
    case SF_SCS_OP_MESSAGEBOX: { /* character, x, y, message, r, g, b, opacity */
        if (nargs < 8) break;
        const char *raw = sf_scs_string(&g->w->scs, args[3]);
        if (!raw) break;
        /* the text as stored: no SETMSGDEFINE substitution (0x430f80 op 27) */
        char key[64], txt[512];
        snprintf(key, sizeof key, "dlg.%s.%d", g->w->scenario_id, (int)args[3]);
        const char *tr = sf_tr(g->i18n, key, raw);
        if (tr == raw) scs_text_to_ascii(txt, sizeof txt, raw);
        else snprintf(txt, sizeof txt, "%s", tr);
        game_label(g, args[0], args[1], args[2], txt, args[4], args[5], args[6], args[7], 0);
        break;
    }
    case SF_SCS_OP_MESSAGEBOXVALUE: { /* character, x, y, number, r, g, b */
        if (nargs < 7) break;
        char txt[16];
        snprintf(txt, sizeof txt, "%d", (int)args[3]);
        game_label(g, args[0], args[1], args[2], txt, args[4], args[5], args[6], 1000, 1);
        break;
    }
    case SF_SCS_OP_REPAIR:
    case SF_SCS_OP_IDENTIFY: {
        sf_econ_kind kinds[SF_ECON_NEQUIP + MAX_BAG];
        sf_econ_item eq[SF_ECON_NEQUIP], bag[MAX_BAG];
        int nbag = game_econ_items(g, kinds, eq, bag);
        if (opcode == SF_SCS_OP_IDENTIFY) { /* worn, backpack and warehouse */
            sf_econ_kind wk[MAX_BAG];
            sf_econ_item wh[MAX_BAG];
            int nwh = game_econ_list(g, WH_LIST, wk, wh);
            sf_econ_cmd_identify(eq, bag, nbag, wh, nwh);
        } else if (nargs >= 1) {
            sf_econ_cmd_repair(args[0], eq, bag, nbag);
        }
        break;
    }
    case SF_SCS_OP_INITTRADE: /* shop, row of the stock table */
        if (nargs >= 2 && args[0] >= 0 && args[0] < MAX_SHOPS) shop_fill(g, args[0], args[1]);
        break;
    case SF_SCS_OP_TRADE: /* shop */
        if (nargs >= 1 && args[0] >= 0 && args[0] < MAX_SHOPS) {
            ui_close_all(g); /* 0x430f80 TRADE: every other window first */
            g->inv->shop = &g->shops[args[0]];
            g->inv->shop_scroll = 0;
            g->inv->open = 1;
        }
        break;
    case SF_SCS_OP_CREATEEFFECT: /* effect x y height dir a b */
        if (nargs >= 5) {
            const int32_t corner[2] = { nargs >= 7 ? args[5] : 0, nargs >= 7 ? args[6] : 0 };
            game_effect_ex(g, args[0], args[1], args[2], args[4], args[3], nargs >= 7 ? corner : NULL);
        }
        break;
    case SF_SCS_OP_CREATEEFFECTCHAR: { /* effect character */
        int32_t x = 0, y = 0;
        if (nargs >= 2 && game_char_pos(g, args[1], &x, &y)) game_effect(g, args[0], x, y, -1);
        break;
    }
    case SF_SCS_OP_CREATEOPTIONANGLE:
        game_trap(g, args, nargs);
        break;
    case SF_SCS_OP_CHANGEPARTNER: /* the new companion picks up its own parked progress */
        if (nargs >= 1 && args[0] >= 0 && args[0] < SF_PSTAT_NCOMPANIONS) {
            pet_recall(g);
            sf_pstat_set_companion(&g->ps, args[0]);
            partner_setup(g);
            if (g->partner.active) {
                /* 0x450500: whoever it is, the companion comes back at full HP (+0xfc = +0xf8, +0x120 = 0) */
                partner_t *pt = &g->partner;
                pt->hp = pt->st.hp_max;
                pt->hp_rem = 0;
                pt->ai.hp_rem = 0;
                partner_place(g, g->px, g->py);
            }
        }
        break;
    case SF_SCS_OP_STORAGE: /* 0 toggles the warehouse, else the 10-tab storage */
        if (nargs >= 1) {
            int wh = args[0] == 0;
            if (g->inv->store_open && g->inv->store_wh == wh) {
                g->inv->store_open = 0;
            } else {
                g->inv->store_wh = wh;
                g->inv->store_open = 1; /* 0x430f80 op 0x29 sets 0x48ce48 / 0x48ce4c only: the ITEM window (0x48ce3c) is the player's to open */
                g->inv->sheet_open = 0;
                g->inv->magic_open = 0;
                g->inv->special_open = 0;
            }
        }
        break;
    case SF_SCS_OP_HEALLIFE: /* the player's HP to max; the companion's only if it is up (0x430f80, op 7) */
        g->heal_pending = 1;
        if (g->partner.active && g->partner.hp > 0) g->partner.hp = g->partner.st.hp_max;
        break;
    case SF_SCS_OP_ABSOLUTEOBJECTFLAG: { /* character, show, mean, exst: a local override */
        sobj_t *so = nargs >= 4 ? game_sobj(g, args[0]) : NULL;
        if (so) {
            so->forced = 1;
            so->f_show = args[1] != 0;
            so->f_mean = args[2] != 0;
            so->f_exst = args[3] != 0;
        }
        break;
    }
    case SF_SCS_OP_PLAYSOUND: { /* clip of Voice00.Voc, global, x, y */
        if (nargs < 4 || !g->au) break;
        audio_play_sfx_at(g->au, args[0], 0.7f, g->px, g->py, args[2], args[3],
                          args[1] != 0 || args[2] == -1);
        break;
    }
    case SF_SCS_OP_WARPGATE: { /* gate number, which only DELETEWARPGATE reads */
        int was = g_win.warp;
        warp_open(g); /* 0x25: closes every window and opens the list; the script goes on */
        if (!was && g_win.warp && nargs >= 1) g->gate_id = args[0];
        break;
    }
    case SF_SCS_OP_SETCHARTRANS: { /* character, opacity */
        sobj_t *so = nargs >= 2 ? game_sobj(g, args[0]) : NULL;
        if (so) so->trans = args[1]; /* stored raw, unclamped (0x430f80 case 0x2e: +0xf4); the draw clamps */
        break;
    }
    case SF_SCS_OP_CREATEITEMTABLE: /* table, x, y */
        if (nargs >= 3) game_drop_table(g, args[0], args[1], args[2]);
        break;
    case SF_SCS_OP_CHANGESCENARIO:
        if (nargs >= 2) {
            g->warp_pending = 1;
            g->warp_scen = args[0];
            g->warp_spawn = args[1];
        }
        break;
    case SF_SCS_OP_CREATEITEM: { /* category, id, x, y, then the gold range (0x430f80 op 10) */
        if (nargs < 6 || !g->items->has_ibn) break;
        if (args[0] < SF_ITEM_WEAPON || args[0] > SF_ITEM_MISC) break;
        const sf_item *it = sf_ibn_find(&g->items->ibn, (sf_item_cat)args[0], args[1]);
        if (args[0] == SF_ITEM_MISC && args[1] == 0) {
            /* gold: lo + rand() % (hi - lo + 1), in piles of at most 10000; pile k
             * lies at angle k * 0.3141592 and radius 200 from the point (the first
             * one too), y upward on screen */
                    int32_t lo = args[4], hi = args[5];
            int32_t span = hi - lo + 1;
            int32_t amount = lo + (span > 0 ? (int32_t)(sf_crt_rand() % span) : 0);
            double angle = 0.0;
            for (int piles = (amount + 9999) / 10000; piles > 0; piles--) {
                int32_t x, y;
                sf_geom_point_from_angle(args[2], args[3], angle, SF_LOOT_DROP_RING_RADIUS, &x, &y);
                int slot = world_spawn_drop(g->w, g->items, it, x, y);
                if (slot < 0) continue;
                g->w->drops[slot].amount = amount < 10001 ? amount : 10000;
                amount -= 10000;
                angle += 0.3141592;
            }
        } else {
            world_spawn_drop(g->w, g->items, it, args[2], args[3]);
        }
        break;
    }
    case SF_SCS_OP_PAYGOLD:
        if (nargs >= 1) {
            int32_t pay = g->gold > args[0] ? args[0] : g->gold;
            inv_spend_gold(g->inv, &g->gold, pay);
        }
        break;
    case SF_SCS_OP_SETITEMDIRECT: { /* category, id: a special item, straight to its list */
        if (nargs < 2 || !g->items->has_ibn || args[0] < SF_ITEM_WEAPON || args[0] > SF_ITEM_MISC) break;
        const sf_item *it = sf_ibn_find(&g->items->ibn, (sf_item_cat)args[0], args[1]);
        sf_econ_state st;
        if (!it || it->key_slot < 0 || it->key_slot >= NSPEC) break;
        state_plain(it, &st);
        inv_add(g->inv, it, &st);
        break;
    }
    case SF_SCS_OP_SETUNLOCKSW: /* shown until the next script tick */
        if (nargs >= 1) g->unlock_sw = args[0];
        break;
    case SF_SCS_OP_DELETEITEM: { /* the first match of game_script_find_item goes (0x430f80 op 59) */
        int bag, slot;
        if (nargs < 2 || !game_script_find_item(g, args[0], args[1], &bag, &slot)) break;
        if (bag >= 0) inv_spend(g->inv, bag);
        else g->inv->eq[slot] = NULL;
        game_player_stats(g, NULL);
        break;
    }
    case SF_SCS_OP_SETTINGRAIN: /* r, g, b, drops */
        if (nargs < 4) break;
        for (int i = 0; i < 3; i++)
            g->rain_rgb[i] = (uint8_t)(args[i] < 0 ? 0 : args[i] > 255 ? 255 : args[i]);
        g->rain_batch = args[3] > 0 ? args[3] : 0; /* 0x41fe20 makes n list nodes, no cap; MAX_RAIN is only the storage */
        break;
    case SF_SCS_OP_STARTVISUAL: /* picture; 0 = Waiting.njp, n = VisualNN.njp page by page */
        if (nargs < 1) break;
        if (g->vis_loaded) sf_upd_free(&g->vis_upd);
        g->vis_loaded = 0;
        g->vis_id = args[0];
        g->vis_len = 300;
        g->vis_tick = 0;
        g->vis_page = 0;
        g->vis_click = 0;
        /* Campaign finale: Ep1 epilogue (STARTVISUAL 0 after Quest 10 / Save 11 clear)
         * or Ep4 epilogue (STARTVISUAL 6). */
        /* OpenSF's "Credits after the Last Epilogue" (off by default): the original
         * just shows the picture and the game goes on */
        if (OSF_OPT(end_credits) &&
            ((args[0] == 0 && (g->globals.quest[10] == 2 || g->globals.save[11] == 2)) ||
             args[0] == 6))
            game_trigger_endgame(g, args[0]);
        break;
    case SF_SCS_OP_STARTCARDGAME: /* a second call while it runs only clears the flag */
        if (g->inv->shop) break; /* 0x430f80: nothing while the trade window (0x48ce44) is up */
        if (g->card_on) { g->card_on = 0; break; }
        ui_close_all(g); /* 0x430f80 STARTCARDGAME */
        memset(&g->card, 0, sizeof g->card);
        g->card_on = 1;
        g->card_t = g->card_dealt = g->card_pending = 0;
        g->card_fly = 1; /* 0x403560 sets the hand flag (0x48d888) to 1: the first card flies towards the house's row */
        g->card_house_done = g->card_stood = g->card_end = g->card_click = 0;
        g->card_acc = 0.0f;
        break;
    case SF_SCS_OP_C_SETANGLETO: { /* character, character to face */
        int32_t x, y;
        npc_t *n = nargs >= 2 ? game_npc(g, args[0]) : NULL;
        if (n && n->turn_to && game_char_pos(g, args[1], &x, &y) && (x != n->x || y != n->y))
            n->dir = sf_world_dir8(x - n->x, y - n->y);
        break;
    }
    default:
        break; /* shops, effects, sounds, partners...: not simulated yet */
    }
}

/* Ends the talk on screen and lets the script react; it may open the next one. */
void dlg_finish(sf_game *g, int32_t choice) {
    g->dlg->open = 0;
    if (g->has_vm) sf_scr_talk_end(&g->vm, choice);
}

void dlg_back_out(sf_game *g) {
    const sf_dlg *d = g->dlg;
    dlg_finish(g, d->nitems > 0 ? (d->cancel_item >= 0 ? d->cancel_item : d->nitems - 1) : -1);
}

/* Click, Space or Enter: `item` is the menu entry under the cursor, or -1. */
void dlg_advance(sf_game *g, const sf_ui_layout *ui, int item) {
    sf_dlg *d = g->dlg;
    if (!d->open) return;
    if (d->nitems > 0) {
        if (item >= 0) dlg_finish(g, item);
        return;
    }
    static char lines[DLG_MAX_LINES][DLG_COLS + 1];
    sf_ui_rect pan;
    int rows;
    int n = dlg_layout(d, ui, lines, &pan, &rows);
    int next = d->line0 + rows;
    while (next < n && line_is_blank(lines[next])) next++;
    if (next < n) d->line0 = next;
    else dlg_finish(g, -1);
}

/* The clip an item's pickup plays (0x466110 with k = 0): gold 0x55, an accessory 0x5d,
 * else 0x30 for a light item and 0x2f from weight 60 on. */
static int item_pickup_clip(const sf_item *it) {
    if (it->cat == SF_ITEM_ACCESSORY) return 0x5d;
    if (it->cat == SF_ITEM_MISC && it->id == 0) return 0x55;
    return it->weight < 60 ? 0x30 : 0x2f;
}

/* Puts as much of a gold drop as fits into the backpack's piles the way 0x449ef0
 * does: the fullest pile below 10000 is topped up first, one pile at a time; what
 * is left goes in a new pile at the first free spot. Returns the amount left. */
static int32_t pickup_gold(sf_game *g, const sf_item *git, int32_t amount, int *new_pile) {
    sf_inv *inv = g->inv;
    while (amount > 0) {
        int best = -1;
        for (int i = 0; i < inv->bag_count; i++)
            if (inv->bag_at[i].list == 0 && inv->bag[i]->cat == SF_ITEM_MISC && inv->bag[i]->id == 0 &&
                inv->bag_st[i].amount != SF_ECON_GOLD_PILE &&
                (best < 0 || inv->bag_st[i].amount > inv->bag_st[best].amount))
                best = i;
        if (best < 0) break;
        if (amount < SF_ECON_GOLD_PILE - inv->bag_st[best].amount) {
            inv->bag_st[best].amount += amount;
            amount = 0;
            break;
        }
        amount = inv->bag_st[best].amount - SF_ECON_GOLD_PILE + amount;
        inv->bag_st[best].amount = SF_ECON_GOLD_PILE;
    }
    int gx, gy;
    if (amount > 0 && pack_find(inv, item_w(git), item_h(git), 0, &gx, &gy)) {
        sf_econ_state st;
        memset(&st, 0, sizeof st);
        st.identified = 1;
        st.amount = amount;
        inv_put(inv, git, &st, (sf_cell){ 0, gx, gy, 0 });
        *new_pile = 1;
        amount = 0;
    }
    inv->gold = g->gold = inv_gold_total(inv);
    return amount;
}

/* The player takes a drop (0x449ef0), by kind:
 *  - a special item goes to its fixed cell, a second of a kind is refused;
 *  - with the item window open it goes to the hand (refused if the hand is full);
 *  - gold tops up the backpack's piles, what is left a new pile;
 *  - a mine raises the carried count while it is below the maximum;
 *  - a consumable made for the belt goes to the belt first;
 *  - the rest goes to the first free backpack spot.
 * Returns 1 if the drop is gone. The clip: 0x30 for a belt or backpack spot, the
 * item's own for the hand and special lists, none for gold topped up or a mine. */
int game_pickup(sf_game *g, drop_t *d, sf_audio *au) {
    if (!d->active || !d->item) return 0;
    if (g->net_mode == 2 && pnet_pickup_request(g, d)) return 0; /* the host decides who gets it (info 0xc) */
    sf_inv *inv = g->inv;
    const sf_item *it = d->item;
    int clip = -1, gone = 0;
    int is_gold = it->cat == SF_ITEM_MISC && it->id == 0;
    sf_econ_state st = d->st;
    if (is_gold) st.amount = d->amount;
    if (it->key_slot >= 0 && it->key_slot < NSPEC) {
        for (int i = 0; i < inv->bag_count; i++)
            if (inv->bag_at[i].list == SPEC_LIST0 + it->key_slot && inv->bag[i]->cat == it->cat &&
                inv->bag[i]->id == it->id)
                return 0;
        inv_put(inv, it, &st, (sf_cell){ SPEC_LIST0 + it->key_slot, it->key_x, it->key_y, 0 });
        clip = item_pickup_clip(it);
        gone = 1;
    } else if (inv->open) {
        if (inv->held) return 0;
        inv->held = it;
        inv->held_st = st;
        inv->held_shop = NULL;
        clip = item_pickup_clip(it);
        gone = 1;
    } else {
        int gx, gy;
        if (is_gold) {
            int piles = 0;
            d->amount = pickup_gold(g, it, d->amount, &piles);
            if (d->amount > 0) { /* what did not fit stays, lighter */
                if (OSF_X(hud_warnings)) g_hud_bag_full = inv->tick + 1;
                return 0;
            }
            clip = piles ? 0x30 : -1;
            gone = 1;
        } else if (it->cat == SF_ITEM_MISC && it->id == 1) {
            if (g->ps.mines >= g->eff[SF_PS_MINE_MAX]) return 0;
            g->ps.mines++;
            gone = 1;
        } else {
            if (inv_stack(inv, 0, it, &st) || inv_stack(inv, 1, it, &st)) {
                clip = 0x30;
                gone = 1;
            } else if (it->cat == SF_ITEM_CONSUMABLE && it->drug[0] != 0 &&
                grid_find(inv, 1, item_w(it), item_h(it), &gx, &gy) && inv_put(inv, it, &st, (sf_cell){ 1, gx, gy, 0 })) {
                clip = 0x30;
                gone = 1;
            } else if (pack_find(inv, item_w(it), item_h(it), 0, &gx, &gy) &&
                       inv_put(inv, it, &st, (sf_cell){ 0, gx, gy, 0 })) {
                clip = 0x30;
                gone = 1;
            } else if (OSF_X(hud_warnings)) {
                g_hud_bag_full = inv->tick + 1;
            }
        }
    }
    if (!gone) return 0;
    if (g->net_mode == 1) pnet_picked_up(g, d); /* everyone drops it from the map */
    d->active = 0;
    if (clip >= 0 && au) audio_play_sfx(au, clip, 0.7f);
    return 1;
}

static int gold_room(const sf_inv *inv, const sf_item *git) { /* could pickup_gold take any of it? */
    int gx, gy;
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == 0 && inv->bag[i]->cat == SF_ITEM_MISC && inv->bag[i]->id == 0 && inv->bag_st[i].amount < SF_ECON_GOLD_PILE)
            return 1;
    return pack_find(inv, item_w(git), item_h(git), 0, &gx, &gy);
}

/* OpenSF "Pick Up Gold by Walking Over It": every settled gold drop whose box the player's box at (px, py) touches is
 * taken as a click would take it (game_pickup); not with the item window open (gold would go to the hand). Returns
 * how many were taken. */
int game_auto_gold(sf_game *g, int32_t px, int32_t py, sf_audio *au) {
    int n = 0;
    if (g->inv->open) return 0;
    for (int i = 0; i < MAX_DROPS; i++) {
        drop_t *d = &g->w->drops[i];
        if (d->active && d->item && d->item->cat == SF_ITEM_MISC && d->item->id == 0 && d->fall.phase == 2 &&
            sf_ai_gap(d->x, d->y, DROP_RECT, px, py, PLAYER_RECT) <= 0 &&
            (g->net_mode != 2 || gold_room(g->inv, d->item))) /* else the host's grant puts it down again, every tick */
            n += game_pickup(g, d, au);
    }
    return n;
}

/* A [CHECKNET] block (param 1) is not run by a client: 0x4308c0 sends the request (info 0x22, kind 0) to the host. */
static int check_net(sf_game *g, int32_t target) {
    if (g->net_mode != 2 || sf_scr_block_param(&g->vm, SF_SCS_ST_CHECK, target) != 1) return 0;
    pnet_script_request(0, target);
    return 1;
}

/* The player addresses an NPC: runs its [CHECK] block. Returns 1 if it talks. */
int game_check_npc(sf_game *g, int npc_idx) {
    if (!g->has_vm || npc_idx < 0 || npc_idx >= MAX_NPCS || !g->w->npcs[npc_idx].active ||
        !g->w->npcs[npc_idx].mean)
        return 0;
    g->dlg->open = 0;
    if (check_net(g, 12000000 + g->w->npcs[npc_idx].mct_id)) return 0;
    sf_scr_run(&g->vm, SF_SCS_ST_CHECK, 12000000 + g->w->npcs[npc_idx].mct_id);
    return g->dlg->open;
}

int zone_contains(const sf_mct_obj *o, int32_t x, int32_t y) {
    return o->x + o->rect[0] <= x + PLAYER_RECT[2] && x + PLAYER_RECT[0] <= o->x + o->rect[2] &&
           o->y + o->rect[1] <= y + PLAYER_RECT[3] && y + PLAYER_RECT[1] <= o->y + o->rect[3];
}

/* sf_scr_run_onjudge's test: does character `ch` exist as an Scenario.Mct object whose rect
 * the player's box overlaps. */
static int judge_hit(void *user, int32_t ch) {
    const sf_game *g = user;
    if (!g->w->has_mct || ch < 10000000 || ch >= 12000000) return 0;
    for (int i = 0; i < g->w->mct.nobjs; i++)
        if (g->w->mct.objs[i].id == ch - 10000000) return zone_contains(&g->w->mct.objs[i], g->px, g->py);
    return 0;
}

/* The player uses a scenario object (a chest, a lever): runs its [CHECK] block. */
int game_check_obj(sf_game *g, int obj_idx) {
    if (!g->has_vm || obj_idx < 0 || obj_idx >= MAX_SOBJS) return 0;
    const sobj_t *so = &g->w->sobjs[obj_idx];
    if (!so->active || !so->usable) return 0;
    g->dlg->open = 0;
    if (check_net(g, 10000000 + so->mct_id)) return 1;
    return sf_scr_run(&g->vm, SF_SCS_ST_CHECK, 10000000 + so->mct_id) > 0;
}

/* Copies the objects' state flags out of the interpreter: SHOW draws the
 * object, MEAN lets the mouse pick it. */
void game_sync_objects(sf_game *g) {
    if (!g->has_vm) return;
    sf_nav_reset_dynamic(&g->w->nav);
    for (int i = 0; i < MAX_SOBJS; i++) {
        sobj_t *so = &g->w->sobjs[i];
        if (!so->active) continue;
        int32_t ch = 10000000 + so->mct_id;
        int mean = sf_scr_net_flag(&g->vm, sf_scr_mean_flag(ch), 0) != 0;
        so->shown = sf_scr_net_flag(&g->vm, sf_scr_show_flag(ch), so->shown) != 0;
        so->solid = sf_scr_net_flag(&g->vm, sf_scr_exst_flag(ch), so->solid) != 0;
        if (so->forced) {
            so->shown = so->f_show;
            mean = so->f_mean;
            so->solid = so->f_exst;
        }
        so->mean = mean;
        so->usable = mean && sf_scr_has_block(&g->vm, SF_SCS_ST_CHECK, ch);
        if (so->solid && so->rect[2] > so->rect[0] && so->rect[3] > so->rect[1])
            sf_nav_block_rect_shots(&g->w->nav, so->x + so->rect[0], so->y + so->rect[1],
                                    so->x + so->rect[2], so->y + so->rect[3], so->pass_shots);
    }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &g->w->enemies[i];
        if (e->active) e->mean_off = enemy_flag(g, e, 1) == 0;
    }
    for (int i = 0; i < MAX_NPCS; i++) { /* SETACTIVE / SETINACTIVE on people */
        npc_t *n = &g->w->npcs[i];
        if (!n->active) continue;
        int32_t ch = 12000000 + n->mct_id;
        n->shown = sf_scr_net_flag(&g->vm, sf_scr_show_flag(ch), n->shown) != 0;
        n->mean = sf_scr_net_flag(&g->vm, sf_scr_mean_flag(ch), n->mean) != 0;
    }
}

double obj_rect_dist2(double px, double py, const sobj_t *so) {
    double x0 = (double)so->x + so->rect[0], x1 = (double)so->x + so->rect[2];
    double y0 = (double)so->y + so->rect[1], y1 = (double)so->y + so->rect[3];
    double cx = px < x0 ? x0 : px > x1 ? x1 : px;
    double cy = py < y0 ? y0 : py > y1 ? y1 : py;
    return (px - cx) * (px - cx) + (py - cy) * (py - cy);
}

/* One carried item as the character sheet wants it. */
void pstat_item(sf_pstat_item *e, const sf_item *it, const sf_econ_state *st) {
    memset(e, 0, sizeof *e);
    e->present = 1;
    e->cat = (int32_t)it->cat;
    e->subtype = it->subtype;
    e->weight = it->weight;
    e->inv_w = it->inv_w;
    e->two_handed = it->cat == SF_ITEM_WEAPON ? it->two_handed : 0;
    e->identified = st->identified;
    e->durability = st->durability;
    e->durability_max = it->durability;
    for (int k = 0; k < SF_PSTAT_NBASE; k++) e->base[k] = it->base[k];
    for (int k = 0; k < SF_PSTAT_NOPTS; k++) e->opt[k] = st->attr[k];
    for (int k = 0; k < SF_PSTAT_NAFFINITY; k++) {
        e->affinity_base[k] = it->elem_base[k];
        e->affinity[k] = st->elem[k];
    }
}

/* Rebuilds the effective sheet (g->eff) from the character's own values and
 * the worn gear, the way the engine does, and returns the four melee values
 * in out: attack, defense, hit, evasion. */
static int game_find_special(const sf_game *g, int32_t id) {
    const sf_inv *inv = g->inv;
    for (int i = 0; i < inv->bag_count; i++) {
        if (inv->bag_at[i].list == SPEC_LIST0 + 2 && inv->bag[i]->cat == SF_ITEM_MISC &&
            inv->bag[i]->id == id)
            return i;
    }
    return -1;
}

static void partner_stats(sf_game *g);
void game_player_stats(sf_game *g, int32_t out[4]) {
    const sf_inv *inv = g->inv;
    memset(g->eq, 0, sizeof g->eq);
    for (int i = 0; i < SF_PSTAT_NEQUIP; i++)
        if (inv->eq[i]) pstat_item(&g->eq[i], inv->eq[i], &inv->eq_st[i]);
    sf_pstat_mods mods;
    memset(&mods, 0, sizeof mods);
    for (int i = 0; i < inv->bag_count; i++) { /* charms in the backpack */
        if (inv->bag_at[i].list != 0 || inv->bag[i]->cat != SF_ITEM_ACCESSORY) continue;
        sf_pstat_item it;
        pstat_item(&it, inv->bag[i], &inv->bag_st[i]);
        sf_pstat_bag_affinity(mods.bag_affinity, &it);
    }
    g->inv->level = g->ps.stats[SF_PS_LEVEL];
    mods.berserk_level = g->buff_berserk;
    sf_pstat_derive(g->eff, g->ps.stats, g->eq, &mods, g->items->has_tbd ? &g->items->tbd : NULL);
    sf_pstat_affinity(g->aff, g->ps.stats, g->eq, &mods);
    g->walk_step = sf_pstat_walk_step(g->eff, g->eq);
    g->atk_step = sf_pstat_attack_step(g->eff, g->eq, g->items->has_tbd ? &g->items->tbd : NULL);
    g->cast_step = sf_pstat_cast_step(g->eff, g->eq, g->items->has_tbd ? &g->items->tbd : NULL);
    { /* the companion's gear: the worn items' "Companion ..." options (0x4138b0), not the player's bonuses */
        sf_pstat_companion_gear(g->partner.gear, g->eq);
        if (g->partner.active) partner_stats(g);
    }
    if (out)
        for (int i = 0; i < 4; i++) out[i] = g->eff[SF_PS_ATTACK + i];
    g->inv->atk = g->eff[SF_PS_ATTACK];
    g->inv->def = g->eff[SF_PS_DEFENSE];
    g->inv->weight = sf_pstat_equip_weight(g->eq);
}

/* The player's elemental level against an enemy: the level in the element
 * opposing the enemy's (attacking) or in its own (resisting). */
int game_elem_vs(const sf_game *g, const enemy_t *e, int resist) {
    if (!e->has_es || e->es.element < 0 || e->es.element > 5) return 0;
    return g->aff[resist ? e->es.element : sf_combat_opposing(e->es.element)];
}

/* Stagger parameters of the player's current weapon blow (0x435e60..0x437fe0).
 * Warrior chain steps 0 and 1 (charts 5, 15, 7, 17) hold the target so the
 * next swing connects; Warrior subtype 1 (chart 21) always adds +100% chance
 * and +10 ticks without holding. */
static void player_blow_stagger(const sf_game *g, sf_stagger_attack *a) {
    sf_stagger_attack_plain(a);
    if (g->blow_chart == 21) {
        a->chance_bonus = 100;
        a->time_bonus = (int)sf_pstat_stagger(g->eq, 1, 1) + 10;
        return;
    }
    a->chance_bonus = (int)sf_pstat_stagger(g->eq, 1, 0);
    a->time_bonus = (int)sf_pstat_stagger(g->eq, 1, 1);
    if (g->ps.stats[SF_PS_CLASS] == SF_CLASS_WARRIOR &&
        (g->blow_chart == 5 || g->blow_chart == 15 ||
         g->blow_chart == 7 || g->blow_chart == 17)) {
        a->hold = 1;
    } else {
        a->hold = sf_pstat_stagger(g->eq, 1, 2) != 0;
    }
}


/* The player swings at an enemy. Returns the damage, 0 on a miss. */
/* The player's blow on an enemy in the engine's order (0x435e60): the hit roll, the spark's
 * rand() & 3 (the caller draws it), the damage (the target's take-hit), then the weapon's wear:
 * with a weapon in hand rand() % 100 < 30 is drawn whether it has durability left or not, and
 * only then a point is taken (0x467720, 0x467550). `ps` are the player's stats. */
static int game_hit_roll(sf_game *g, enemy_t *e, const int32_t ps[4]) {
    if (!e->has_es) return 1;
    if (sf_combat_roll_hit(&sf_crt, ps[2], e->es.evasion)) return 1;
    game_miss_fx(g, e->x, e->y, e->rect);
    return 0;
}

static int game_hit_damage(sf_game *g, enemy_t *e, const int32_t ps[4]) {
    if (!e->has_es) return ps[0] > 0 ? ps[0] : 1;
    int strong = g->blow_chart == 8 || g->blow_chart == 18;
    return sf_combat_player_hits_enemy(&g->ct, &sf_crt, ps[0], game_elem_vs(g, e, 0), e->es.defense, strong);
}

static void game_weapon_wear(sf_game *g) {
    if (!g->inv->eq[SF_EQUIP_WEAPON]) return;
    if (sf_rng_next(&sf_crt) % 100 < 30 && g->inv->eq_st[SF_EQUIP_WEAPON].durability != 0)
        sf_econ_lose_durability(&g->inv->eq_st[SF_EQUIP_WEAPON], 1);
}

static void game_blow_stats(sf_game *g, int32_t ps[4]) {
    game_player_stats(g, ps);
    if (game_has_bowgun(g)) {
        ps[0] = (int32_t)((int64_t)ps[0] * sf_pstat_bowgun_pct(g->eff) / 100);
        if (ps[0] < 1) ps[0] = 1;
    }
}

static int game_hit_enemy_ex(sf_game *g, enemy_t *e, int wear) {
    int32_t ps[4];
    game_blow_stats(g, ps);
    if (!e->has_es) return ps[0] > 0 ? ps[0] : 1;
    if (!game_hit_roll(g, e, ps)) return 0;
    int dmg = game_hit_damage(g, e, ps);
    if (wear) game_weapon_wear(g);
    return dmg;
}

int game_hit_enemy(sf_game *g, enemy_t *e) {
    return game_hit_enemy_ex(g, e, 1);
}

/* A blow that landed on the player wears the armor: head and feet on 20 %
 * of the hits, body and shield (unless the weapon takes both hands) on
 * 30 %, one point each. Returns dmg. */
static int game_strike_dmg(sf_game *g, enemy_t *e, int dmg, double dx, double dy, double d);
static int game_strike_dmg_ex(sf_game *g, enemy_t *e, int dmg, double dx, double dy, double d,
                              const sf_stagger_attack *a, int elem_level);
static void game_chill(sf_game *g, int follow, int32_t x, int32_t y, int time);
static void shot_fly(missile_t *b, int32_t sx, int32_t sy, double ang, int32_t speed, int life);
static void game_body_fx(sf_game *g, int32_t id, int chart, int follow, int32_t x, int32_t y);
static void game_player_sparks(sf_game *g, int32_t fx, int32_t fx2, int chart, int extra);
static int game_shot_on_player(sf_game *g, const missile_t *b);
static void game_weapon_fx_id(sf_game *g, enemy_t *e, int32_t id);
static int32_t effect_folder(int32_t id);
static int32_t spell_tbl(const sf_game *g, int table, int spell, int lv) {
    const sf_tbd_table *t = g->items->has_tbd ? sf_tbd_find(&g->items->tbd, table) : NULL;
    return t && lv >= 1 ? sf_tbd_get_int(t, spell, lv - 1, 0) : 0;
}

float game_swing_rate(const sf_game *g) {
    return (float)sf_pstat_step_permille(1, g->power_ticks ? SF_POWER_STEP : g->atk_step) / 1000.0f;
}

/* The cast states' pace (0x439730 and its siblings): table 20's value for the spell times the
 * step table 0.6, 0.7, 0.8, 1, 1.15 .. 1.9, times 0.001 (0x475218), in doubles. Increased-Power
 * Mode forces step 9 here too (+0x1554 checked before 0x450cd0's step). */
double game_cast_rate(const sf_game *g, int spell) {
    const sf_tbd_table *t = g->items->has_tbd ? sf_tbd_find(&g->items->tbd, 20) : NULL;
    int32_t base = t && spell >= 0 ? sf_tbd_get_int(t, spell, 0, 1000) : 1000;
    if (base <= 0) base = 1000;
    double mult = (double)sf_pstat_step_permille(2, g->power_ticks ? SF_POWER_STEP : g->cast_step) / 1000.0;
    return (double)base * mult * 0.001;
}

int game_cast_chart(const sf_caf *caf, int spell, int dir) {
    int chart = sf_spell_cast_chart(spell);
    return caf_len(caf, chart, dir) > 1 ? chart : P_ANIM_CAST;
}

/* Ticks until the spell object appears: the first cell marked 0x40 over the pace, truncated. */
int game_cast_wait(const sf_game *g, const sf_caf *caf, int spell, int dir) {
    int chart = game_cast_chart(caf, spell, dir), blow = -1;
    if (caf && chart < caf->nanims && dir >= 0 && dir < SF_CAF_CHARTS && caf->anims[chart].charts[dir].nlayers > 0) {
        const sf_caf_layer *l = &caf->anims[chart].charts[dir].layers[0];
        for (int i = 0; i < l->ncells && blow < 0; i++)
            if (l->cells[i].status & SF_CELL_EVENT) blow = i;
    }
    if (blow < 0) blow = caf_len(caf, chart, dir) / 2; /* OpenSF's: no blow frame marked */
    double pace = game_cast_rate(g, spell);
    return pace > 0.0 ? (int)((double)blow / pace) : blow;
}

/* Frames held on the last chart before the state ends: a per-state constant over the pace,
 * truncated, at least 1 (10.0 at 0x475170 for Hell Fire, Ice Blast, Lightning Storm, Flame Strike
 * and Dread Deathscythe; 7.0 at 0x475210 for Fire Ball, Ice Bolt, Medusa and Mud Javelin; 2.0 for
 * Transport; 6.0 at 0x475228 for the rest). */
int game_cast_hold(const sf_game *g, int spell) {
    double pace = game_cast_rate(g, spell), c;
    switch (spell) {
    case SF_SPELL_HELL_FIRE: case SF_SPELL_ICE_BLAST: case SF_SPELL_LIGHTNING_STORM:
    case SF_SPELL_FLAME_STRIKE: case SF_SPELL_DREAD_DEATHSCYTHE: c = 10.0; break;
    case SF_SPELL_FIRE_BALL: case SF_SPELL_ICE_BOLT: case SF_SPELL_MEDUSA:
    case SF_SPELL_MUD_JAVELIN: c = 7.0; break;
    case SF_SPELL_TRANSPORT: c = 2.0; break;
    default: c = 6.0; break;
    }
    int hold = pace > 0.0 ? (int)(c / pace) : 10;
    return hold > 0 ? hold : 1;
}

/* MP spent by a shield at work (0x443cb0): the shield that ran dry goes off, and only it. */
static void game_shield_cost(sf_game *g, int *buff) {
    /* the engine reads the price of the spell chosen for the right button (+0x127c), at the shield's level (0x443cb0,
     * difftest mage_cast4: 36 a blow while Counter Burst is chosen, 30 once Explosion is); none chosen = the least, 1 */
    int32_t cost = sf_pstat_mp_cost(g->eq, g->inv->sel_spell >= 0 ? spell_tbl(g, 16, g->inv->sel_spell, *buff) : 0);
    g->eff[SF_PS_MP] -= cost;
    if (g->eff[SF_PS_MP] < 1) {
        g->eff[SF_PS_MP] = 0;
        *buff = 0;
    }
}

/* A lasting spell works at the level it has now (0x451e60), not the one it was cast at. */
static void game_shield_level(const sf_game *g, int spell, int *buff) {
    if (*buff && g->ps.spell_level[spell] > 0)
        *buff = sf_pstat_spell_cast_level(g->eff, g->ps.spell_level[spell], g->power_ticks > 0);
}

/* Nothing stays on without MP: at MP 0 the player's own tick switches off Berserker, Moon and
 * the Energy Shield, and (0x443xxx) the Magic Shield and Counter Burst. */
static void game_buffs_dry(sf_game *g) {
    g->eff[SF_PS_MP] = 0;
    g->buff_moon = g->buff_berserk = g->buff_eshield = g->buff_mshield = g->buff_counter = 0;
}

/* A clip played at the player. */
static void game_player_sfx(sf_game *g, int clip) {
    if (g->au) audio_play_sfx_at(g->au, clip, 0.7f, g->px, g->py, g->px, g->py, 0);
}

/* The player's physical defense against any non-spell hit (blow, arrow, trap jet): Energy Shield scales it by
 * its T17 percentage (the engine's own rule). */
static int32_t game_blow_def(sf_game *g, int32_t def) {
    game_shield_level(g, SF_SPELL_ENERGY_SHIELD, &g->buff_eshield);
    if (g->power_ticks) def = def * 12 / 10; /* Increased-Power Mode */
    return g->buff_eshield ? def * spell_tbl(g, 17, 9, g->buff_eshield) / 100 : def;
}

/* What lands on the player after the shields. melee: an enemy's blow (from
 * e), else an OPTION object's (missile, spell, trap). */
/* Rolls the player's stagger for a hit that took HP. */
static void game_player_flinch(sf_game *g, int dmg, const sf_stagger_attack *a, int elem_level) {
    int mark = g->hit_mark;
    g->hit_mark = 0;
    int hp_max = g->eff[SF_PS_HP_MAX] > 0 ? g->eff[SF_PS_HP_MAX] : 1;
    sf_stagger_resist res = {
        .chance = sf_pstat_stagger(g->eq, 0, 0),
        .time = sf_pstat_stagger(g->eq, 0, 1),
        .push_immune = sf_pstat_stagger(g->eq, 0, 2) != 0,
    };
    sf_stagger st = sf_combat_stagger_player(&g->ct, &sf_crt, hp_max, dmg, a, elem_level,
                                             &res, g->hurt_mode, g->hit_magic);
    if (!st.staggered || g->frozen) return; /* a petrified stagger runs its course, the roll made all the same (0x443cb0) */
    g->hurt_new = 1;
    g->hurt_zero = 0;     /* this stagger's own time stands */
    g->hurt_fx = g->hit_fx; /* the push runs away from this blow's point (+0x1580), not a later hit's */
    g->hurt_fy = g->hit_fy;
    g->hurt_time = st.time;
    g->hurt_push = st.push;
    g->hurt_delay = st.push_delay;
    g->hurt_mark = mark;
    if (mark == SF_MARK_CHILL) game_chill(g, 1, g->px, g->py, st.time);
}

/* The player is hurt (0x443cb0), in the engine's order: the Magic Shield (damage kind 3 only),
 * the Energy Shield (every other kind: blows, arrows, trap jets; the whole hit comes off MP and
 * none off HP), the wear rolls, Counter Burst and the equipment reflect (only if HP is still
 * above 0 afterwards), then the stagger roll with the damage as it was before the Energy
 * Shield. `melee`: the attack's word 0x26, an enemy's blow, the only one Counter Burst answers.
 * Returns the HP the hit takes. */
static int game_player_struck(sf_game *g, int dmg, int melee, enemy_t *e,
                              const sf_stagger_attack *a, int elem_level) {
    if (dmg <= 0) return dmg;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    int magic = g->hit_magic; /* the attack's kind (word 1) is 3 */
    game_shield_level(g, SF_SPELL_MAGIC_SHIELD, &g->buff_mshield);
    game_shield_level(g, SF_SPELL_COUNTER_BURST, &g->buff_counter);
    if (magic && g->buff_mshield) { /* Magic Shield: spells only */
        dmg = dmg * (100 - spell_tbl(g, 17, 18, g->buff_mshield)) / 100;
        if (dmg < 1) dmg = 1;
        else if (dmg > 19 && tbd) sf_pstat_spell_use(&g->ps, tbd, SF_SPELL_MAGIC_SHIELD);
        game_fx_at(g, 21029, g->px, g->py);
        game_player_sfx(g, 0x3c);
        game_shield_cost(g, &g->buff_mshield);
    }
    int hp_dmg = dmg;
    if (g->buff_eshield && !magic && g->eff[SF_PS_MP] > 0) { /* Energy Shield: MP instead of HP */
        g->eff[SF_PS_MP] -= dmg;
        if (g->eff[SF_PS_MP] < 0) g->eff[SF_PS_MP] = 0;
        hp_dmg = 0;
    }
    static const struct { int slot, chance; } WEAR[] = {
        { SF_EQUIP_HEAD, 20 }, { SF_EQUIP_BODY, 30 }, { SF_EQUIP_SHIELD, 30 }, { SF_EQUIP_FEET, 20 },
    };
    sf_inv *inv = g->inv;
    int two_hands = 0;
    if (inv->eq[SF_EQUIP_WEAPON]) {
        sf_pstat_item w;
        pstat_item(&w, inv->eq[SF_EQUIP_WEAPON], &inv->eq_st[SF_EQUIP_WEAPON]);
        two_hands = sf_pstat_two_handed(&w);
    }
    for (size_t i = 0; i < sizeof WEAR / sizeof WEAR[0]; i++) {
        int s = WEAR[i].slot;
        if (!inv->eq[s] || sf_rng_next(&sf_crt) % 100 >= WEAR[i].chance) continue;
        if (s == SF_EQUIP_SHIELD && two_hands) continue;
        sf_econ_lose_durability(&inv->eq_st[s], 1); /* no test for 0 first: 0x467550 takes it to 0 again */
    }
    /* 0x443cb0 zeroes the stagger time (+0x324) here, before the HP test, unless petrified; a stagger the roll
     * below does not restart then runs one tick of time 1 (0x435870): a full push, and it ends */
    if (!g->frozen) g->hurt_zero = 1;
    /* Counter Burst & SF_OPT_REFLECT: after the damage, while the player is alive (a death
     * save item counts: the engine has used it by then). 0x443cb0 takes the HP off per hit
     * (+0x1a4 -= D at the Energy Shield step, then tests `HP < 1` before this branch), so the
     * HP it tests is the HP after the earlier hits of the tick too: hp_unapplied holds what the
     * hurt routine took that the caller has not subtracted yet. */
    int alive = !g->php || *g->php - g->hp_unapplied - hp_dmg > 0 || game_find_special(g, SF_REVIVE_ITEM_ID) >= 0;
    g->hp_unapplied += hp_dmg;
    if (alive && melee) {
        int32_t r_chance = 0, r_pct = 0;
        sf_pstat_reflect(g->eq, &r_chance, &r_pct);
        int32_t ref_roll = (int32_t)(sf_rng_next(&sf_crt) % 100); /* 0x44f7a0 draws once whatever the chance */
        int32_t ref_pct = ref_roll < r_chance ? r_pct : 0;
        if (ref_pct != 0 || g->buff_counter) {
            if (g->buff_counter) ref_pct += spell_tbl(g, 17, 19, g->buff_counter);
            if (e && e->has_es) { /* the attacker is an enemy */
                if (e->state != ST_DEAD) { /* ... with HP: the reflected blow */
                    int back = (int)((int64_t)dmg * ref_pct / 100);
                    if (e->es.rank == 100) back /= 2;
                    if (back < 1) back = 1;
                    double dx = (double)e->x - g->px, dy = (double)e->y - g->py;
                    sf_stagger_attack ref;
                    sf_stagger_attack_plain(&ref);
                    ref.chance = 0;
                    ref.time = 0;
                    game_weapon_fx_id(g, e, 20015 + (int32_t)(sf_rng_next(&sf_crt) % 3u)); /* word 0x22 */
                    game_strike_dmg_ex(g, e, back, dx, dy, sqrt(dx * dx + dy * dy), &ref, 0);
                    game_extra_spark(g, e); /* the record's word 0x48 is 1 (0x443cb0) */
                }
                game_player_sfx(g, 0x3c);
                if (!g->buff_counter) { /* the equipment's: a spray toward the attacker */
                    game_effect(g, 20014, g->px, g->py,
                                sf_world_dir8((int32_t)(e->x - g->px), (int32_t)(e->y - g->py)));
                } else {
                    if (dmg > 19 && tbd) sf_pstat_spell_use(&g->ps, tbd, SF_SPELL_COUNTER_BURST);
                    game_fx_at(g, 21030, g->px, g->py);
                    game_shield_cost(g, &g->buff_counter);
                }
            }
        }
    }
    /* `cmp [HP], 0; jle 0x44469f` (0x4440a5) jumps over the reflect, the Counter Burst and the stagger roll when the hit took the
     * last HP: the original's trace of a killing blow has no stagger draw */
    if (alive) game_player_flinch(g, dmg, a, elem_level);
    else g->hit_mark = 0;
    return hp_dmg;
}

/* An enemy strikes the player. Returns the damage, 0 on a miss. */
int game_enemy_hits(sf_game *g, enemy_t *e, int slot) {
    int32_t ps[4];
    game_player_stats(g, ps);
    if (!e->has_es) return ps[1] < 36 ? 10 - ps[1] / 4 : 1;
    g->enemy_landed = 0;
    int32_t spark = 21000 + (int32_t)(sf_rng_next(&sf_crt) % 4u); /* the blow object's word 0x22, rolled as it is made */
    if (!sf_combat_roll_hit(&sf_crt, e->es.hit[slot], ps[3])) {
        game_miss_fx(g, g->px, g->py, PLAYER_RECT);
        return 0;
    }
    g->enemy_landed = 1;
    g->hit_fx = e->x;
    g->hit_fy = e->y;
    g->hit_magic = 0;
    sf_stagger_attack a;
    sf_stagger_attack_plain(&a);
    if (slot >= 0 && slot < SF_ENEMY_NATTACKS) {
        a.chance = e->es.stagger_chance[slot];
        a.time = e->es.stagger_time[slot];
        a.hold = e->es.hold[slot] != 0;
    }
    int hp = game_player_struck(g, sf_combat_enemy_hits_player(&g->ct, &sf_crt, e->es.attack[slot],
                                                               game_blow_def(g, ps[1]), game_elem_vs(g, e, 1)),
                                1, e, &a, game_elem_vs(g, e, 1));
    /* 0x443cb0 ends with the tail (the attack's words 0x22 and 0x4a, the word-0x48 extra spark, the shake):
     * its draws come after the wear, the reflect and the stagger rolls (confirmed against the original's trace) */
    game_player_sparks(g, spark, -1, -1, 1);
    return hp;
}

/* 0x451d60: when the player falls, one of the nine worn items, picked by a draw among them in the
 * order helmet, body, boots, weapon, shield, accessories 1..4, is thrown 200 units to the east and
 * lies there as a drop with the state it had. The spare weapon set is not worn and stays. */
static void game_death_drop(sf_game *g) {
    static const int ORDER[9] = { SF_EQUIP_HEAD, SF_EQUIP_BODY, SF_EQUIP_FEET, SF_EQUIP_WEAPON,
                                  SF_EQUIP_SHIELD, SF_EQUIP_ACCESSORY, SF_EQUIP_ACCESSORY + 1,
                                  SF_EQUIP_ACCESSORY + 2, SF_EQUIP_ACCESSORY + 3 };
    sf_inv *inv = g->inv;
    int worn = 0;
    for (int i = 0; i < 9; i++) worn += inv->eq[ORDER[i]] != NULL;
    if (!worn) return;
    int pick = sf_rng_next(&sf_crt) % worn;
    for (int i = 0, seen = 0; i < 9; i++) {
        int s = ORDER[i];
        if (!inv->eq[s] || seen++ != pick) continue;
        world_spawn_drop_st(g->w, g->items, inv->eq[s], (int32_t)llround(g->px) + 200,
                            (int32_t)llround(g->py), &inv->eq_st[s]);
        inv->eq[s] = NULL;
        game_player_stats(g, NULL);
        return;
    }
}

/* Applies damage to the player's HP: checks special item 98000000 auto-revive
 * before triggering death parity (halve gold, clear held item, death voice).
 * Returns 1 if the player is now dead, 0 if still alive. */
int game_player_damage(sf_game *g, int *php, int pmax_hp, int hurt, sf_audio *au) {
    g->hp_unapplied = 0; /* the caller subtracts what the hurt routine took */
    if (hurt <= 0) return *php <= 0;
    *php -= hurt;
    if (*php > 0) return 0;
    int rev = game_find_special(g, SF_REVIVE_ITEM_ID);
    if (rev >= 0) {
        inv_remove(g->inv, rev);
        *php = pmax_hp;
        g->eff[SF_PS_HP] = pmax_hp;
        g->eff[SF_PS_MP] = g->eff[SF_PS_MP_MAX];
        game_fx_at(g, 21020, g->px, g->py);
        if (au) audio_play_sfx(au, 0x11, 0.8f);
        return 0;
    }
    g->hp_fallen = *php;
    *php = 0;
    g->eff[SF_PS_HP] = 0;
    return 1; /* the hurt routine set state 5; what the fall does runs on the next tick (game_death_begin) */
}

/* The fall's first state tick (0x435b60 at counter 0, the tick after the blow): one worn item is thrown, the
 * clip 0xe (0xd for a woman), half the gold goes, the held item is put away, then the effect 21010 on a
 * random facing. */
void game_death_begin(sf_game *g, sf_audio *au) {
    g->death_begun = 1;
    game_death_drop(g);
    if (au) audio_play_sfx(au, 0xe - (g->sex ? 1 : 0), 0.8f);
    if (g->gold / 2 > 0) inv_spend_gold(g->inv, &g->gold, g->gold / 2);
    if (g->inv->held) {
        if (g->inv->held_shop) shop_return_held(g->inv);
        else { g->inv->held = NULL; g->inv->held_shop = NULL; }
    }
    game_fx_dir(g, 21010, (int32_t)llround(g->px), (int32_t)llround(g->py), (int)(sf_rng_next(&sf_crt) % 8u));
}

/* ---- enemy behaviour ---- */

/* The death cry (table at 0x4815d8). */
static void enemy_cry(sf_game *g, const enemy_t *e) {
    if (!g->au || e->asset_idx < 0) return;
    int clip = sf_sfx_enemy_death(g->w->enemy_cache[e->asset_idx].char_id);
    audio_why(g->au, "enemy death cry");
    if (clip >= 0) audio_play_sfx_at(g->au, clip, 1.0f, g->px, g->py, e->x, e->y, 0);
}

static void game_enemy_throw(sf_game *g, enemy_t *e, int32_t px, int32_t py);
static void game_enemy_cast(sf_game *g, enemy_t *e, int32_t px, int32_t py);

static void enemy_cell_sounds(sf_game *g, const enemy_t *e, const sf_caf *caf, float t0, float t1,
                              sf_audio *au);
static void enemy_anim(enemy_t *e, actor_state state, int anim) {
    if (e->state != state || e->anim != anim) {
        if (e->state != state) e->ctr = 0; /* the walk keeps its counter across walk <-> run */
        e->state = state;
        e->anim = anim;
        e->anim_t = 0.0f;
    }
}

/* One tick of the idle (0x45b600) or walk (0x45b7c0) state. The counter +0x1e8 goes up by one a tick;
 * the sound cells fire from the chart cell `counter % frames` (not from the drawn frame), and the
 * drawn frame is the counter itself when idle, `ftol(counter * speed)` when walking, where the
 * walk's own speed table starts at 0.2 (the attack table at 0.3). */
static void enemy_cycle(sf_game *g, enemy_t *e, const sf_caf *caf, sf_audio *au, int walking, int speed_idx) {
    static const double walk_speed[10] = { 0.2, 0.4, 0.6, 0.8, 1.0, 1.5, 2.0, 2.5, 3.0, 4.0 };
    int len = caf_len(caf, e->anim, e->dir);
    int f = e->ctr % len;
    enemy_cell_sounds(g, e, caf, (float)(f - 1), (float)f, au);
    if (walking) {
        int i = speed_idx >= 0 && speed_idx < 10 ? speed_idx : 4;
        e->anim_t = (float)(int)((double)e->ctr * walk_speed[i]);
    } else {
        e->anim_t = (float)e->ctr;
    }
    e->ctr++;
}

/* The bodies that block a mover (0x4145b0's character block): every other object whose class the
 * kind mask lets through blocks with its box at its spot. 0x4145b0 reads only the screen object's
 * status bit and its judgement box (SetJudgementObject, RKC_RPGSCRN.dll 0x10005cb0) and the
 * object's class: no HP test. The enemy slot (0x459f60) sets the judgement from +0x20 every tick, with status 0 once
 * the dying state has set +0x258, so a corpse stops blocking after its first dying tick.
 * The bodiless "hole" never blocks (its EXST entry is 0). */
int game_bodies(const sf_game *g, int self_kind, int self, int mask, sf_nav_rect *out, int max) {
    int n = 0;
    if (g->home) { /* another human's: the bodies of the map he is on, without his own */
        if (self_kind == 0) { self_kind = 4; self = g->actor - 1; }
        g = g->home;
    }
#define PUT(X, Y, R) do { if (n < max) { out[n].l = (X) + (R)[0]; out[n].t = (Y) + (R)[1]; \
                                            out[n].r = (X) + (R)[2]; out[n].b = (Y) + (R)[3]; \
                                            out[n].passable = 0; n++; } } while (0)
    if ((mask & 1) && self_kind != 0) PUT(g->px, g->py, PLAYER_RECT);
    if (mask & 1) /* every player's object, numbers 0 to 3, blocks the others */
        for (int i = 0; i < (int)(sizeof g->w->remote / sizeof g->w->remote[0]); i++)
            if (g->w->remote[i].active && !(self_kind == 4 && self == g->w->remote[i].slot))
                PUT(g->w->remote[i].x, g->w->remote[i].y, PLAYER_RECT);
    if (mask & 8)
        for (int i = 0; i < MAX_ENEMIES; i++) {
            const enemy_t *e = &g->w->enemies[i];
            if (!e->active || (self_kind == 1 && self == i)) continue;
            /* a killed enemy blocks until its own first dying tick has run: 0x45bec0 sets +0x258 = 1 there and the slot
             * update after the state (0x459f60, vtable +0xc, 0x45924a) turns the judgement off (boss_gargoyles frame 228) */
            if ((e->state == ST_DEAD || e->hp <= 0) && e->death_t != 0) continue;
            /* 0x459f60: the judgement object is on (status 1) while the EXST entry is not 0; the shipped
             * bodiless enemies have EXST 0 */
            if (e->mct_idx >= 0 && g->has_vm ? enemy_flag(g, e, 2) == 0 : e->hole) continue;
            PUT(e->x, e->y, e->rect);
        }
    if (mask & 4)
        for (int i = 0; i < MAX_NPCS; i++) {
            const npc_t *c = &g->w->npcs[i];
            if (!c->active || !c->shown || (self_kind == 3 && self == i)) continue;
            PUT(c->x, c->y, c->rect);
        }
    /* the companion (0x40) never blocks: neither a walker (the walk round a wall passes through the box where it
     * stands) nor a push with the full mask (0x435994; mage_cast9: the player is pushed right through it) */
#undef PUT
    return n;
}

int player_walk_step(const sf_game *g, sf_walk *w, double *x, double *y, int32_t gx, int32_t gy,
                     double speed, int *dir) {
    return body_walk_step(g, 0, 0, w, x, y, gx, gy, speed, dir);
}

int body_walk_step(const sf_game *g, int self_kind, int self, sf_walk *w, double *x, double *y, int32_t gx, int32_t gy,
                   double speed, int *dir) {
    sf_nav_rect bodies[MAX_ENEMIES + MAX_NPCS + 4];
    int nb = game_bodies(g, self_kind, self, 0xff, bodies, (int)(sizeof bodies / sizeof *bodies));
    const sf_walk_env env = { &g->w->nav, bodies, nb, bodies, nb, 0, 0 };
    const int32_t cur[2] = { (int32_t)llround(*x), (int32_t)llround(*y) }, goal[2] = { gx, gy };
    int32_t out[2];
    sf_walk_move(w, &env, cur, goal, goal, PLAYER_RECT, speed, 0, out);
    static const int slide_dir[5] = { -1, 3, 7, 5, 1 };
    int moved = out[0] != cur[0] || out[1] != cur[1];
    if (dir) {
        if (w->slide >= 1 && w->slide <= 4) *dir = slide_dir[w->slide];
        else if (gx != out[0] || gy != out[1]) *dir = sf_world_dir8(gx - out[0], gy - out[1]);
    }
    *x = out[0];
    *y = out[1];
    if (out[0] == gx && out[1] == gy) return 1;
    return moved ? 0 : -1;
}

/* The keyboard walk (an OpenSF extra, the engine has none): the swept move with the player's box
 * toward (tx, ty), sliding along an axis when the straight line is cut short. */
void player_step_free(const sf_game *g, double *x, double *y, double tx, double ty, double dist, int *dir) {
    double dx = tx - *x, dy = ty - *y, d = sqrt(dx * dx + dy * dy);
    if (d < 1.0) return;
    if (dir) *dir = sf_world_dir8((int32_t)llround(dx), (int32_t)llround(dy));
    double step = dist < d ? dist : d;
    const int32_t from[2] = { (int32_t)llround(*x), (int32_t)llround(*y) };
    const int32_t to[3][2] = { { (int32_t)llround(*x + dx / d * step), (int32_t)llround(*y + dy / d * step) },
                               { (int32_t)llround(*x + dx / d * step), from[1] },
                               { from[0], (int32_t)llround(*y + dy / d * step) } };
    sf_nav_rect bodies[MAX_ENEMIES + MAX_NPCS + 4];
    int nb = game_bodies(g, 0, 0, 0xff, bodies, (int)(sizeof bodies / sizeof *bodies));
    int32_t best[2] = { from[0], from[1] };
    int64_t best_d = 0;
    for (int k = 0; k < 3; k++) {
        int32_t out[2];
        sf_nav_move_swept(&g->w->nav, from, PLAYER_RECT, to[k], 0, bodies, nb, 0, out);
        int64_t mx = out[0] - from[0], my = out[1] - from[1], md = mx * mx + my * my;
        if (md > best_d) {
            best_d = md;
            best[0] = out[0];
            best[1] = out[1];
        }
        if (k == 0 && out[0] == to[0][0] && out[1] == to[0][1]) break;
    }
    *x = best[0];
    *y = best[1];
}

/* One tick of an enemy's walk (the walker 0x454930): `gx, gy` is its goal (+0x10), `ax, ay` the
 * point it heads for now (+0x18, the goal or its jittered turn). Returns 0 when it cannot go on
 * or has arrived (the walk state then ends). */
static int enemy_step(sf_game *g, enemy_t *e, int32_t gx, int32_t gy, int32_t ax, int32_t ay,
                      int speed, int stop_at_pass /* the walker's flag +0x6c: 0 = a pass of the goal ends the walk */) {
    sf_nav_rect bodies[MAX_ENEMIES + MAX_NPCS + 4];
    int nb = game_bodies(g, 1, (int)(e - g->w->enemies), 0xff, bodies, (int)(sizeof bodies / sizeof *bodies));
    const sf_walk_env env = { &g->w->nav, bodies, nb, bodies, nb, 0, 0 };
    const int32_t cur[2] = { e->x, e->y }, goal[2] = { gx, gy }, aim[2] = { ax, ay };
    int32_t out[2];
    int rc = sf_walk_move(&e->walk, &env, cur, goal, aim, e->rect, (double)speed, stop_at_pass, out);
    /* the facing: the wall-follow's direction (slide 1 -> 3, 2 -> 7, 3 -> 5, 4 -> 1), else the
     * octant toward the goal (0x45b7c0) */
    static const int slide_dir[5] = { -1, 3, 7, 5, 1 };
    if (e->walk.slide >= 1 && e->walk.slide <= 4) e->dir = slide_dir[e->walk.slide];
    else if (rc) e->dir = sf_world_dir8(ax - out[0], ay - out[1]);
    e->x = out[0];
    e->y = out[1];
    return rc;
}

/* One 33 ms engine tick of an enemy that follows a Control.aid list.
 * Returns the damage it deals to the player on this tick. */
/* The sounds the enemy's own animation asks for: layer-0 cells with status
 * bit 0x400, 0x800 or 0x1000 play the clip its character's table names for
 * (animation, bit) (0x45a2a0). Looping charts pass their cells once a turn. */
static void enemy_cell_sounds(sf_game *g, const enemy_t *e, const sf_caf *caf, float t0, float t1,
                              sf_audio *au) {
    if (!au || e->asset_idx < 0) return;
    int bits = caf_cell_bits(caf, e->anim, e->dir, t0, t1);
    if (!bits) return;
    int ch = g->w->enemy_cache[e->asset_idx].char_id;
    for (int b = 0; b < 3; b++) {
        if (!(bits & (0x400 << b))) continue;
        int clip = sf_sfx_enemy_cell(ch, e->anim, b);
        if (clip < 0) continue;
        audio_why(au, "enemy animation cell");
        audio_play_sfx_at(au, clip, 1.0f, g->px, g->py, e->x, e->y, 0);
    }
}

static int game_enemy_hits_partner(sf_game *g, enemy_t *e, int slot, sf_audio *au);
static int partner_targetable(const sf_game *g);
static int partner_findable(const sf_game *g);
/* A fallen player is no target: a body counts only with HP above 0 (the target mask of 0x45a2f0). */
/* A player with no HP left is nobody's target (0x459500 looks for a LIVING player): an earlier blow of the same tick that took the
 * last HP counts at once (hp_unapplied: the hurt routine subtracts per hit; the original's trace: the second enemy of the tick does
 * not swing at all, no draw), unless a death-save item will revive him. */
static int player_targetable(const sf_game *g) {
    if (g->player_down) return 0;
    return !(g->php && *g->php - g->hp_unapplied <= 0 && game_find_special(g, SF_REVIVE_ITEM_ID) < 0);
}
static int game_shot_on_partner(sf_game *g, const missile_t *b, sf_audio *au);

/* The goal of an approach or retreat: sf_walker_goal (src/core/aid.c), restarted by a new action. */
static void enemy_walk_goal(sf_game *g, enemy_t *e, const sf_aid_entry *a, int fresh, double tx,
                            double ty, int32_t *gx, int32_t *gy) {
    if (fresh) {
        sf_walker_start(&e->walker, e->x, e->y);
        sf_walk_start(&e->walk, e->x, e->y);
    }
    sf_walker_goal(&e->walker, &sf_crt, a->param[SF_AIP_JITTER_EVERY], a->param[SF_AIP_JITTER_CHANCE],
                   e->x, e->y, tx, ty);
    *gx = e->walker.gx;
    *gy = e->walker.gy;
}

/* Who an enemy's melee blow reaches at the strike frame (0x45a2f0): the nearest player within
 * `range` whose octant from the enemy is its facing or one off it (0x453d50), else the companion
 * within `range` in exactly the facing octant (0x453fa0, not an INACTIVE one). The facing was set
 * when the attack began and does not follow the target. Returns 1 player, 2 companion, 0 nobody. */
/* The companion's object box: its own, or a leap's / explosion's blow box (sf_partner_ai.obj_half). */
static const int32_t *partner_rect(const sf_game *g, int32_t buf[4]) {
    int32_t h = g->partner.ai.obj_half;
    if (!h) return SF_PT_RECT;
    buf[0] = buf[1] = -h;
    buf[2] = buf[3] = h;
    return buf;
}

/* The bodies of the other humans of a network game on this map, as an enemy sees them: `who` is 3 + i for the player
 * remote[i], 6 + i for the companion rpartner[i]. The blow on one is rolled and shown here; its damage is taken on
 * its own machine only (0x443cb0). */
enum { WHO_NONE, WHO_PLAYER, WHO_PARTNER, WHO_REMOTE = 3, WHO_RPARTNER = 6, WHO_END = 9 };
static int remote_body(const sf_game *g, int who, int32_t *x, int32_t *y, const int32_t **rect) {
    const sf_world *w = g->w;
    if (who >= WHO_REMOTE && who < WHO_RPARTNER) {
        int i = who - WHO_REMOTE;
        *x = w->remote[i].x; *y = w->remote[i].y; *rect = PLAYER_RECT;
        return w->remote[i].active && w->remote[i].alive;
    }
    if (who >= WHO_RPARTNER && who < WHO_END) {
        int i = who - WHO_RPARTNER;
        const sf_game *a = w->rpartner[i].active ? w->actor[w->rpartner[i].slot] : NULL;
        if (!a) return 0;
        *x = a->partner.x; *y = a->partner.y; *rect = SF_PT_RECT;
        return w->rpartner[i].alive;
    }
    return 0;
}
/* An enemy's blow on one of them, or its shot, spell or a trap's strike: what the hurt routine does on every machine
 * (0x443cb0, 0x45f9f0), run by his own game. */
static void game_effect_hit_sound(sf_game *g, const missile_t *cb, sf_audio *au);
static int game_shot_on_player(sf_game *g, const missile_t *b);
static int remote_slot(const sf_game *g, int who) {
    return who < WHO_RPARTNER ? g->w->remote[who - WHO_REMOTE].slot : g->w->rpartner[who - WHO_RPARTNER].slot;
}
static int remote_struck(sf_game *g, int who, enemy_t *e, sf_audio *au) {
    sf_game *a = game_turn(g, 1 + remote_slot(g, who));
    int landed = 0;
    if (a) {
        a->enemy_landed = 0;
        if (who < WHO_RPARTNER) {
            game_enemy_hits(a, e, e->slot);
            if (au && a->enemy_landed) audio_play_sfx_at(au, SF_SFX_BLOW_LANDS, 0.7f, g->px, g->py, e->x, e->y, 0);
        } else {
            game_enemy_hits_partner(a, e, e->slot, au);
        }
        landed = a->enemy_landed;
    }
    game_turn(g, 0);
    return landed;
}
static void remote_shot(sf_game *g, const missile_t *b, int who, sf_audio *au) {
    sf_game *a = game_turn(g, 1 + remote_slot(g, who));
    if (a) {
        if (who < WHO_RPARTNER) {
            if (game_shot_on_player(a, b)) game_effect_hit_sound(a, b, au);
        } else {
            game_shot_on_partner(a, b, au);
        }
    }
    game_turn(g, 0);
}
/* The nearest of them that the box (l, t, r, b) in world units overlaps, 0 for none. */
static int remote_in_box(const sf_game *g, int32_t l, int32_t t, int32_t r, int32_t b, int32_t cx, int32_t cy, int64_t *dist) {
    int best = 0;
    if (!g->net_mode) return 0;
    for (int who = WHO_REMOTE; who < WHO_END; who++) {
        int32_t x, y;
        const int32_t *rc;
        if (!remote_body(g, who, &x, &y, &rc) || r < x + rc[0] || l > x + rc[2] || b < y + rc[1] || t > y + rc[3]) continue;
        int64_t d = (int64_t)sqrt((double)(((int64_t)x - cx) * ((int64_t)x - cx) + ((int64_t)y - cy) * ((int64_t)y - cy)));
        if (!best || d < *dist) { best = who; *dist = d; }
    }
    return best;
}

int sf_enemy_blow_target(const sf_game *g, const enemy_t *e, int32_t range, int32_t px, int32_t py) {
    if (g->net_mode) { /* the nearest living player of the map in the facing octant or one off it, else a companion */
        int best = 0;
        int32_t bg = 0;
        for (int pass = 0; pass < 2 && !best; pass++)
            for (int k = 0; k < 4; k++) {
                int who = pass == 0 ? (k == 0 ? WHO_PLAYER : WHO_REMOTE + k - 1) : (k == 0 ? WHO_PARTNER : WHO_RPARTNER + k - 1);
                int32_t x = px, y = py, pb[4];
                const int32_t *rc = PLAYER_RECT;
                if (who == WHO_PLAYER) { if (!player_targetable(g)) continue; }
                else if (who == WHO_PARTNER) {
                    if (!partner_findable(g) || g->partner.passive) continue;
                    x = g->partner.x; y = g->partner.y; rc = partner_rect(g, pb);
                } else if (!remote_body(g, who, &x, &y, &rc)) continue;
                int32_t gap = sf_ai_gap(e->x, e->y, e->rect, x, y, rc);
                if (gap > range || !sf_blow_sector(e->dir, sf_world_dir8(x - e->x, y - e->y), pass == 0)) continue;
                if (!best || gap < bg) { best = who; bg = gap; }
            }
        return best;
    }
    int32_t gap = sf_ai_gap(e->x, e->y, e->rect, px, py, PLAYER_RECT);
    if (player_targetable(g) && gap <= range) {
        if (sf_blow_sector(e->dir, sf_world_dir8(px - e->x, py - e->y), 1)) return 1;
    }
    if (partner_findable(g) && !g->partner.passive) {
        int32_t pb[4];
        int32_t pg = sf_ai_gap(e->x, e->y, e->rect, g->partner.x, g->partner.y, partner_rect(g, pb));
        if (pg <= range &&
            sf_blow_sector(e->dir, sf_world_dir8(g->partner.x - e->x, g->partner.y - e->y), 0))
            return 2;
    }
    return 0;
}

/* The engine's target search (0x459500 with the living-only flag): the nearest living player whose
 * edge-to-edge gap (0x4143c0) is inside [lo, hi] (-1 = open), else, only when no player qualifies,
 * the nearest companion that can be targeted (the nearest of one, in this single-player game).
 * Returns 0 for nobody, 1 for the player, 2 for the companion, and its spot in *tx, *ty. */
int enemy_pick(const sf_game *g, const enemy_t *e, int32_t px, int32_t py, int32_t lo, int32_t hi,
               int32_t *tx, int32_t *ty) {
    if (g->net_mode) { /* every living player on the map, the nearest first; then every companion */
        int best = 0;
        int32_t bg = 0;
        for (int pass = 0; pass < 2 && !best; pass++)
            for (int k = 0; k < 4; k++) {
                int who = pass == 0 ? (k == 0 ? WHO_PLAYER : WHO_REMOTE + k - 1) : (k == 0 ? WHO_PARTNER : WHO_RPARTNER + k - 1);
                int32_t x = px, y = py, pb[4];
                const int32_t *rc = PLAYER_RECT;
                if (who == WHO_PLAYER) { if (!player_targetable(g)) continue; }
                else if (who == WHO_PARTNER) {
                    if (!partner_findable(g)) continue;
                    x = g->partner.x; y = g->partner.y; rc = partner_rect(g, pb);
                } else if (!remote_body(g, who, &x, &y, &rc)) continue;
                int32_t gap = sf_ai_gap(e->x, e->y, e->rect, x, y, rc);
                if ((lo != -1 && gap < lo) || (hi != -1 && gap > hi)) continue;
                if (!best || gap < bg) { best = who; bg = gap; *tx = x; *ty = y; }
            }
        return best;
    }
    if (player_targetable(g)) {
        int32_t gap = sf_ai_gap(e->x, e->y, e->rect, px, py, PLAYER_RECT);
        if ((lo == -1 || lo <= gap) && (hi == -1 || gap <= hi)) {
            *tx = px;
            *ty = py;
            return 1;
        }
    }
    if (partner_findable(g)) {
        int32_t pb[4];
        int32_t gap = sf_ai_gap(e->x, e->y, e->rect, g->partner.x, g->partner.y, partner_rect(g, pb));
        if ((lo == -1 || lo <= gap) && (hi == -1 || gap <= hi)) {
            *tx = g->partner.x;
            *ty = g->partner.y;
            return 2;
        }
    }
    return 0;
}

/* The angle of a facing octant (0x413fd0), radians in the (cos, -sin) convention. */
static double octant_angle(int dir) {
    return sf_geom_facing_angle(dir);
}

static int enemy_shown_or_mean(const sf_game *g, const enemy_t *e);

/* A network client puts an enemy where the host has it (0x45907b): nearer than 300 it lets it be, nearer than 1800 the enemy
 * drops what it does and walks there (action 11), further off it is put there. */
enum { ACT_HOME = 11, HOME_TICKS = 90 };
static void enemy_net_place(enemy_t *e) {
    if (!e->net_pend) return;
    e->net_pend = 0;
    const int d = sf_geom_distance(e->net_x, e->net_y, e->x, e->y), home = e->cur_action == ACT_HOME;
    if (d >= 1800) {
        e->x = e->net_x;
        e->y = e->net_y;
        e->dir = e->net_dir;
        e->moving = e->has_goal = 0;
        if (home && e->state == ST_MOVE) e->state = ST_IDLE;
        return;
    }
    if ((d < 300) != home) { /* a walk home that is over, or one that begins */
        if (home) {
            e->cur_action = 0;
            e->ai.event = SF_AI_WAIT;
        } else {
            e->cur_action = ACT_HOME;
            e->ai.event = SF_AI_EV_NONE;
            e->ai.ticks = 0;
            e->net_walk = 1;
        }
        e->state = ST_IDLE;
        e->moving = e->has_goal = 0;
    }
    if (d >= 300) {
        e->home_x = e->net_x;
        e->home_y = e->net_y;
        sf_walk_start(&e->walk, e->x, e->y);
    }
}

int enemy_tick(sf_game *g, enemy_t *e, const sf_caf *caf, int32_t px, int32_t py,
                      sf_audio *au) {
    /* Every "who is my target" search takes the nearest living player at any distance and looks
     * at the companion only when no player qualifies (0x4593f0, 0x459500): so while the player
     * lies fallen (px, py is then nobody) the companion is the one the enemy approaches, flees,
     * faces and casts at, and with neither there is nobody to see. (qx, qy) is that target. */
    int32_t qx = px, qy = py;
    const int32_t *qrect = PLAYER_RECT;
    int who0 = enemy_pick(g, e, px, py, -1, -1, &qx, &qy);
    int32_t pb[4];
    if (who0 == 2) qrect = partner_rect(g, pb);
    else if (who0 >= WHO_RPARTNER) qrect = SF_PT_RECT;
    else if (!who0) qx = px + 1000000; /* nobody: out of everyone's reach */
    double dx = (double)qx - e->x, dy = (double)qy - e->y;
    double far = sqrt(dx * dx + dy * dy);
    int32_t gap = who0 ? sf_ai_gap(e->x, e->y, e->rect, qx, qy, qrect) : 1 << 30;
    sf_ai_sight sight = { 0, 0, { 0 }, { 0 } };
    if (player_targetable(g)) sight.gap[sight.n++] = sf_ai_gap(e->x, e->y, e->rect, px, py, PLAYER_RECT);

    /* This gate comes before the flinch and the blow: in 0x458f70 the idle default (mode 7, nothing chosen, busy cleared) skips the
     * state functions altogether, so an enemy in the middle of a blow or a flinch drops it the tick its last target goes (the player
     * died: the original's four goblins all went idle on the same frame, mid-swing; confirmed by the difftest, en_melee).
     * 0x458f70 asks 0x459500 for the nearest live player (the companion when none) within 5000 of the
     * RECTANGLE gap (0x4143c0), not of the centres (the search is 0x459500 with the range 0..5000: a living player
     * inside it, else a companion that is out, alive and not INACTIVE inside it; confirmed with a companion that walked
     * into the range of an enemy 5300 from the player): an enemy whose centre is 5137 away but whose box is
     * 4932 away still thinks (and draws its rand()s). It thinks only when its SHOW or MEAN entry is not 0
     * too. Otherwise (single player; the walk-home branch before 459031 is for DAT_00482db0 == 2, a network
     * client) the state is the idle default: mode 7 idle, current action 0, event 0, and nothing is chosen
     * until a player is near again (confirmed against the original's memory: enemy 26 stops where it is
     * and idles with cur 0, event 0; the timer +0x208 and the wander counter +0x278 still go up). */
    int32_t wx, wy;
    e->asleep = !enemy_pick(g, e, px, py, 0, SF_ENEMY_WAKE_DISTANCE, &wx, &wy) || !enemy_shown_or_mean(g, e);
    if (g->net_mode == 2) { /* 0x459008: on a client a word of the host, and the walk it asked for, go on with nobody near */
        if (e->net_pend || e->cur_action == ACT_HOME) e->asleep = 0;
        enemy_net_place(e);
    }
    if (e->asleep) {
        e->ai.event = 0;
        e->ai.ticks++;
        e->cur_action = 0;
        e->wcount++;
        e->has_goal = 0;
        e->moving = 0;
        enemy_anim(e, ST_IDLE, E_ANIM_IDLE);
        e->ctr = 0; /* the state's own function (the draw, the counter, the sounds) does not run; it starts at 0 on waking (+0x1f8 = 7) */
        return 0;
    }

    if (e->state == ST_HIT) { /* flinching (0x45bb20); petrified, it holds the first frame */
        if (e->hit_time <= 0) {
            e->hit_t = 0;
            e->hit_time = 1;
        }
        if (e->hit_push && e->hit_t >= e->hit_delay && e->mark != SF_MARK_FREEZE) {
            /* 0x45bb20: r = (total - t) * 120 / total in integers, the point 0x4140a0 (cos and sin cut toward zero) on the angle
             * taken when the stagger began, then the swept mover with the body's box, every other body blocking (mask 0xff) */
            int32_t pd = (e->hit_time - e->hit_t) * 120 / e->hit_time;
            if (pd != 0) {
                const int32_t from[2] = { e->x, e->y };
                int32_t to[2], out[2];
                sf_nav_rect hb[MAX_ENEMIES + MAX_NPCS + 4];
                int hn = game_bodies(g, 1, (int)(e - g->w->enemies), 0xff, hb, (int)(sizeof hb / sizeof *hb));
                sf_geom_point_from_angle(e->x, e->y, e->hit_ang, pd, &to[0], &to[1]);
                sf_nav_move_swept(&g->w->nav, from, e->rect, to, 0, hb, hn, 0, out);
                e->x = out[0];
                e->y = out[1];
            }
        }
        int hlen = caf_len(caf, e->anim, e->dir);
        e->anim_t = e->mark == SF_MARK_FREEZE ? 0.0f
                  : (e->hit_t >= e->hit_time - 1 ? (float)(hlen - 1)
                                                 : (float)(e->hit_t * hlen) / (float)e->hit_time);
        e->hit_t++;
        e->ai.ticks++; /* the action's timer (+0x208) counts in every state (0x459254) */
        e->state_timer = (float)(e->hit_time - e->hit_t);
        if (e->hit_t >= e->hit_time) {
            /* mode 7 from the next tick; this one still draws the stagger, and the counter goes on from here (0x45bb20) */
            if (e->mark != SF_MARK_FREEZE) e->mark = SF_MARK_NONE;
            e->state = ST_IDLE;
            e->ctr = e->hit_t;
            e->moving = e->has_goal = 0; /* state 7: a walk the stagger cut is over (0x45bb20) */
            sf_ai_stagger_end(&e->ai);
        }
        return 0;
    }

    if (e->state == ST_ATK) {
        int len = caf_len(caf, e->anim, e->dir), dmg = 0;
        int sp = e->casting ? e->es.spell_speed[e->slot] : e->es.attack_speed[e->slot];
        float t0 = e->ctr == 0 ? -1.0f : e->anim_t; /* the entry tick's cell 0 is scanned with the first step */
        /* 0x45a2f0 / 0x45ac90: the frame is ftol(ticks * speed) with the speed a double of the
         * table (no running float sum). Cells are scanned only while the frame is inside the
         * chart; the frame is then held at the last one, and reaching it ends the state. */
        e->ctr++;
        int frame = (int)((double)e->ctr * ((double)sf_anim_speed_permille[sp >= 0 && sp < 10 ? sp : 4] / 1000.0));
        int scan = frame < len && frame != (int)t0; /* a frame is scanned once */
        e->anim_t = (float)(frame < len ? frame : len - 1); /* a speed below 1 shows a frame twice */
        if (scan) enemy_cell_sounds(g, e, caf, t0, e->anim_t, au);
        if (scan && caf_blow(caf, e->anim, e->dir, t0, e->anim_t, len / 2.0f)) {
            e->hit_done = 1;
            if (e->casting) {
                game_enemy_cast(g, e, qx, qy); /* no event 17: only the end raises slot + 5 */
            } else if (e->has_es && e->es.missile_id >= 0 && e->es.missile_slot == e->slot &&
                e->missile_asset >= 0) {
                game_enemy_throw(g, e, px, py); /* the blow is the throw; the missile branch of 0x45a2f0 jumps past the event 17 (0x45ab24),
                                                 * only a melee blow that reached its target raises it (confirmed against the original's AI log) */
            } else if (sf_enemy_blow_target(g, e, e->es.range[e->slot], px, py) == 1) {
                g->enemy_landed = 0;
                dmg = game_enemy_hits(g, e, e->slot);
                if (au && g->enemy_landed) { /* clip 6 when the blow lands (0x45a2f0) */
                    audio_why(au, "enemy blow lands");
                    audio_play_sfx_at(au, SF_SFX_BLOW_LANDS, 0.7f, g->px, g->py, e->x, e->y, 0);
                }
                /* event 17 is raised at 0x45ab24, after the hurt call: a blow that missed (the roll failed, 0x45aaad / 0x45ab30)
                 * jumps past it (confirmed by the original's AI log) */
                if (g->enemy_landed) sf_ai_attack_landed(&e->ai);
            } else if (sf_enemy_blow_target(g, e, e->es.range[e->slot], px, py) == 2) {
                g->enemy_landed = 0;
                game_enemy_hits_partner(g, e, e->slot, au);
                if (g->enemy_landed) sf_ai_attack_landed(&e->ai);
            } else if (sf_enemy_blow_target(g, e, e->es.range[e->slot], px, py) >= WHO_REMOTE) { /* another human's */
                if (remote_struck(g, sf_enemy_blow_target(g, e, e->es.range[e->slot], px, py), e, au))
                    sf_ai_attack_landed(&e->ai);
            } else {
                /* nobody in reach: 0x45ac90 has rolled the blow object's spark (rand() & 3, 0x45a9a1) before it looks
                 * for a target, so a swing at the air draws it too (confirmed against the original's trace;
                 * with no living player at all the original's enemy has dropped the attack: no draw, difftest 00010005) */
                if (player_targetable(g)) (void)sf_rng_next(&sf_crt);
            }
        }
        if ((int)e->anim_t >= len - 1) { /* the frame reached the last one (clamped) */
            /* mode 7 from the next tick: this one draws the last frame, and an idle that follows counts on from it (0x45a2f0) */
            e->state = ST_IDLE;
            e->ctr = len - 1;
            sf_ai_attack_end(&e->ai);
        }
        return dmg;
    }

    /* the companion is a target for the distance conditions when no player is in range */
    if (partner_findable(g))
        sight.cgap[sight.cn++] = sf_ai_gap(e->x, e->y, e->rect, g->partner.x, g->partner.y, partner_rect(g, pb));
    for (int who = WHO_REMOTE; g->net_mode && who < WHO_END; who++) {
        int32_t rx, ry;
        const int32_t *rc;
        if (!remote_body(g, who, &rx, &ry, &rc)) continue;
        int32_t rg = sf_ai_gap(e->x, e->y, e->rect, rx, ry, rc);
        if (who < WHO_RPARTNER) sight.gap[sight.n++] = rg;
        else sight.cgap[sight.cn++] = rg;
    }
    int fresh = 0, home = e->cur_action == ACT_HOME; /* the walk to the host's spot (a network client only) */
    int hp = e->max_hp > 0 ? (int)((int64_t)e->hp * 100 / e->max_hp) : 100;
    const sf_aid_entry *a = e->ai.act;
    if (!home || e->ai.event != SF_AI_EV_NONE) {
        int32_t ticks0 = e->ai.ticks;
        a = sf_ai_think_sight(&e->ai, e->brain, hp, &sight, e->moving, &sf_crt, &fresh);
        if (home && !fresh) e->ai.ticks = ticks0;
        else home = 0;
    }
    int speed = a ? (int)((int64_t)a->param[SF_AIP_SPEED] * e->es.move_speed / 1000) : 0;
    int walking = 0, walk_state = 0; /* walk_state: the walk state ran, also on the tick that ends the walk (0x45b7c0) */
    int prev_action = e->cur_action;
    if (a && fresh) e->cur_action = a->action;

    if (home) { /* 0x45c900: the list's own walking speed; after 90 ticks, or when the walk is over, it thinks again */
        walk_state = e->net_walk || e->state == ST_MOVE;
        e->ai.event = walk_state && e->ai.ticks <= HOME_TICKS ? SF_AI_EV_NONE : SF_AI_WAIT;
        e->ai.ticks++;
        e->net_walk = 0;
        speed = (int)((int64_t)e->brain->walk_speed * e->es.move_speed / 1000);
        if (walk_state) walking = enemy_step(g, e, e->home_x, e->home_y, e->home_x, e->home_y, speed, 0);
    } else if (a && a->action >= SF_AI_SPELL0 && a->action < SF_AI_SPELL0 + SF_ENEMY_NATTACKS) {
        if (fresh) {
            e->slot = a->action - SF_AI_SPELL0;
            /* 0x45ac90 on entry: the nearest living target (0x4593f0) sets the facing and the
             * angle +0x260; with nobody the facing stays and the angle is the facing's. */
            if (who0) {
                e->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
                e->aim = sf_geom_angle_of_delta((int32_t)dx, (int32_t)dy);
            } else {
                e->aim = octant_angle(e->dir);
            }
            int anim = 7 + e->es.spell_anim[e->slot];
            if (anim < 0 || anim >= caf->nanims || caf_len(caf, anim, e->dir) <= 1) anim = E_ANIM_ATK;
            e->state = ST_ATK;
            e->ctr = 0;
            e->casting = 1;
            e->anim = anim;
            e->anim_t = 0.0f;
            e->hit_done = 0;
            return 0;
        }
    } else if (a && a->action >= SF_AI_MELEE0 && a->action < SF_AI_MELEE0 + SF_ENEMY_NATTACKS) {
        if (fresh) {
            e->casting = 0;
            e->slot = a->action - SF_AI_MELEE0;
            /* The first tick of the attack (0x45a2f0): the nearest living target within
             * [0, range] (players first, the companion when none qualifies) sets the facing; a
             * missile slot also keeps the angle to it. With nobody in range the facing stays and
             * a missile's angle is the facing's own (0x413fd0). */
            int32_t tx, ty;
            int who = enemy_pick(g, e, px, py, 0, e->has_es ? e->es.range[e->slot] : -1, &tx, &ty);
            int missile_slot = e->has_es && e->es.missile_id >= 0 && e->es.missile_slot == e->slot;
            if (who) {
                e->dir = sf_world_dir8(tx - e->x, ty - e->y);
                if (missile_slot) e->aim = sf_geom_angle_of_delta(tx - e->x, ty - e->y);
            } else if (missile_slot) {
                e->aim = octant_angle(e->dir);
            }
            int anim = E_ANIM_ATK + e->es.attack_anim[e->slot];
            if (anim < 0 || anim >= caf->nanims) anim = E_ANIM_ATK;
            e->state = ST_ATK;
            e->ctr = 0;
            e->anim = anim;
            e->anim_t = 0.0f;
            e->hit_done = 0;
            return 0;
        }
    } else if (a && a->action == SF_AI_APPROACH) {
        if (fresh) e->moving = 1;
        walk_state = e->moving;
        if (e->moving && gap > 0) {
            int32_t gx, gy;
            enemy_walk_goal(g, e, a, fresh, qx, qy, &gx, &gy);
            walking = enemy_step(g, e, qx, qy, gx, gy, speed, 1); /* 0x45c892: the walker's flag +0x6c is 1 */
        }
        e->moving = walking;
    } else if (a && a->action == SF_AI_RETREAT) {
        if (fresh) e->moving = 1;
        walk_state = e->moving;
        if (e->moving && far > 1.0) { /* the goal is 10001 away from the target (range 10000 + 1) */
            int32_t gx, gy;
            enemy_walk_goal(g, e, a, fresh, qx - dx / far * 10001.0, qy - dy / far * 10001.0, &gx, &gy);
            walking = enemy_step(g, e, (int32_t)(qx - dx / far * 10001.0), (int32_t)(qy - dy / far * 10001.0),
                                 gx, gy, speed, 1); /* 0x45c715: flag +0x6c 1 */
        }
        e->moving = walking;
    } else if (a && a->action == SF_AI_WANDER) {
        /* 0x45c3c0 and the counter +0x278 (confirmed against the original's memory, difftest): the first tick of a wander sets
         * the counter to WALK + PAUSE, which starts a walk at once; while the enemy is not walking a counter below WALK is
         * raised to WALK; a counter equal to WALK + PAUSE (checked every tick, walking or not) picks a goal in the roam rect
         * (x, then y), restarts the walker and zeroes the counter; the counter goes up by one at the end of every tick. So the
         * walk lasts until the goal is reached (or the counter wraps round to WALK + PAUSE) and the pause that follows is
         * PAUSE ticks (or less when the walk itself took longer than WALK). */
        int walk = a->param[SF_AIP_WALK], pause = a->param[SF_AIP_PAUSE];
        if (fresh && prev_action != SF_AI_WANDER) { /* the rect is anchored where the wander begins */
            e->wander_x = e->x;
            e->wander_y = e->y;
            e->wcount = pause + walk;
        } else if (!e->has_goal && e->wcount < walk) {
            e->wcount = walk;
        }
        if (e->wcount == pause + walk) {
            const int32_t *r = e->es.roam;
            int32_t w = r[2] - r[0] + 1, h = r[3] - r[1] + 1;
            if (walk != 0) { /* 0x454310: a limit of 0 ticks ends the walk before the goal is picked */
                e->goal_x = e->wander_x + r[0] + (w > 0 ? sf_rng_next(&sf_crt) % w : 0);
                e->goal_y = e->wander_y + r[1] + (h > 0 ? sf_rng_next(&sf_crt) % h : 0);
            }
            e->has_goal = 1;
            e->wsteps = 0;
            sf_walk_start(&e->walk, e->x, e->y); /* the walk is started again (0x45c3c0) */
            e->wcount = 0;
        }
        walk_state = e->has_goal;
        if (e->has_goal) {
            /* the walker's mode 3 (0x454310) is set up with the tick limit WALK (0x45c4fd): its counter equal to the limit
             * ends the walk before any step (read from the original: four enemies stopped after exactly WALK = 120 steps) */
            walking = e->wsteps == walk ? 0 : enemy_step(g, e, e->goal_x, e->goal_y, e->goal_x, e->goal_y, speed, 1);
            if (walking) e->wsteps++;
            if (!walking) e->has_goal = 0;
        }
        e->wcount++;
    }

    if (walk_state) {
        /* the walk state draws the run animation when the entry's param 6 is set (0x45b7c0) */
        enemy_anim(e, ST_MOVE, a && a->param[SF_AIP_RUN] && caf->nanims > E_ANIM_RUN ? E_ANIM_RUN : E_ANIM_WALK);
        enemy_cycle(g, e, caf, au, 1, e->es.walk_anim_speed);
        if (!walking) e->state = ST_IDLE; /* there, or stuck: mode 7 from the next tick, the counter going on */
    } else {
        enemy_anim(e, ST_IDLE, E_ANIM_IDLE);
        enemy_cycle(g, e, caf, au, 0, 0);
    }
    return 0;
}

static void game_drop_table(sf_game *g, int32_t table, int32_t x, int32_t y);

/* Option 26 ("Amount of Gold") summed over the worn items (0x44f8b0). */
static int game_gold_bonus(const sf_game *g, const enemy_t *e) {
    const sf_inv *inv = g->foreign ? NULL : g->inv;
    int sum = 0;
    if (g->net_mode == 1 && e->net_killer != g->net_slot) { /* 0x45a030: the killer's, whoever he is */
        inv = NULL;
        for (int i = 0; i < 3; i++)
            if (g->w->remote[i].active && g->w->remote[i].slot == e->net_killer) inv = g->w->remote[i].inv;
    }
    for (int k = 0; inv && k < SF_PSTAT_NEQUIP; k++)
        if (inv->eq[k]) sum += inv->eq_st[k].attr[26];
    return sum;
}

/* Spoils of a kill: experience by the share of damage dealt, the enemy's
 * drop table and its gold. */
void game_enemy_spoils(sf_game *g, const enemy_t *e);
static void game_enemy_killed_ex(sf_game *g, const enemy_t *e, int spoils) {
    if (g->foreign) { /* nobody of this machine is there to earn anything */
        if (spoils) game_enemy_spoils(g, e);
        return;
    }
    g->kills++;
    if (!g->kill_by_partner) g->power_charge++; /* towards Increased-Power Mode */
    if (!g->kill_by_partner && g->items->has_tbd) { /* 0x44f6f0(7 / 8 / 9, 1): a kill while a buff is on */
        if (g->buff_moon) sf_pstat_spell_use_kind(&g->ps, &g->items->tbd, SF_SPELL_MOON, 1);
        if (g->buff_berserk) sf_pstat_spell_use_kind(&g->ps, &g->items->tbd, SF_SPELL_BERSERKER, 1);
        if (g->buff_eshield) sf_pstat_spell_use_kind(&g->ps, &g->items->tbd, SF_SPELL_ENERGY_SHIELD, 1);
    }
    if (!e->has_es) {
        world_spawn_drop(g->w, g->items, pick_random_loot(g->items), e->x, e->y);
        return;
    }
    /* Experience, the kill counters that pick the class, and the level-up:
     * growth by class, maybe a spell, HP and MP refilled. */
    sf_pstat_levelup lu;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    if (!g->kill_by_partner)
        /* 0x4134a0: an unarmed kill touches the total only, no weapon-subtype counter (-1) */
        sf_pstat_count_kill(&g->ps, g->inv->eq[SF_EQUIP_WEAPON] ? g->inv->eq[SF_EQUIP_WEAPON]->subtype : -1,
                            g->kill_by_spell);
    /* The killer here is always this player or his companion (kills by the player's own mines and
     * spells count as his); the companion trains only while it is alive (its HP above 0). */
    if (tbd && g->partner.active && g->partner.hp > 0 && sf_pstat_companion_kill(&g->ps, tbd) > 0) partner_stats(g);
    sf_pstat before = g->ps;
    if (tbd && sf_pstat_add_exp(&g->ps, tbd, sf_combat_exp_gain(&g->ct, &e->es, e->dealt), &lu) &&
        lu.leveled) {
        g->level_up = 1;
        if (lu.class_changed) g->level_up_class = 1;
        game_levelup_msg(g, &before);
    }
    g->level = g->ps.stats[SF_PS_LEVEL];
    g->exp = g->ps.stats[SF_PS_EXP];
    g->eff[SF_PS_EXP] = g->exp; /* the STATUS window reads the effective block */
    if (spoils) game_enemy_spoils(g, e);
}

void game_enemy_killed(sf_game *g, const enemy_t *e) {
    game_enemy_killed_ex(g, e, 1);
}

/* The loot of a kill is rolled by the dying routine (0x45bec0), which the enemy's own tick runs on the
 * first tick of its dying state (so after the blow's draws and the companion's tick of the same frame,
 * confirmed against the draw trace): the drop table (0x45a000 -> 0x417550), then the gold (0x45a030). */
void game_enemy_spoils(sf_game *g, const enemy_t *e) {
    if (!e->has_es) return;
    if (g->net_mode == 2) return; /* 0x45bec0: only a machine that is not a client rolls the loot; the items come as info 0xb */
    if (e->es.drop_table >= 0) game_drop_table(g, e->es.drop_table, e->x, e->y); /* 0x417550 returns only for < 0 */
    /* 0x45a030: the killer's gold bonus (option 26 summed over the worn items) on top of 100 %,
     * the coin at the corpse's box corner (x + box right, y + box bottom + 100). */
    int gold = sf_combat_gold_drop(&sf_crt, &e->es, game_gold_bonus(g, e));
    if (gold > 0 && g->items->has_ibn) {
        int slot = world_spawn_drop(g->w, g->items, sf_ibn_find(&g->items->ibn, SF_ITEM_MISC, 0),
                                    e->x + e->rect[2], e->y + e->rect[3] + 100);
        if (slot >= 0) g->w->drops[slot].amount = gold;
    }
}

/* Where the bar's EXP gauge stands. */
int game_exp_pm(const sf_game *g) {
    if (g->level < 1 || g->level >= SF_LEVEL_MAX) return 0;
    int32_t need = g->ct.next_level[g->level - 1];
    return need > 0 && g->exp > 0 ? (int)((int64_t)g->exp * 1000 / need) : 0;
}

/* A scenario enemy died (or came back): ELIVn follows, and [ENEMYDEAD] runs. */
void game_enemy_state(sf_game *g, const enemy_t *e, int dead) {
    if (e->mct_idx < 0 || e->mct_idx >= g->nenemy_dead || !g->enemy_dead) return;
    g->enemy_dead[e->mct_idx] = (uint8_t)dead;
    if (dead && g->has_vm)
        sf_scr_run(&g->vm, SF_SCS_ST_ENEMYDEAD, 14000000 + g->w->mct.enemies[e->mct_idx].id);
}

/* The kill itself: the experience comes with the hit, the loot on the dying state's first tick and the
 * scenario is told when the corpse has played out (game_corpse_tick). A body with no character to play
 * (a hole) does all of it on that first tick; a fallback stray enemy is told at once. */
void game_enemy_dies(sf_game *g, enemy_t *e) {
    if (g->net_mode == 1) pnet_enemy_died(g, e); /* 0x45bec0: the host tells everyone, with the damage table */
    e->death_t = e->has_es && (e->hole || e->asset_idx >= 0) ? 0 : -1;
    game_enemy_killed_ex(g, e, e->death_t < 0); /* with a corpse the loot waits for its first tick */
    e->fade = 0;
    if (e->death_t < 0) game_enemy_state(g, e, 1);
}

/* State 11 (0x45bec0): the death animation plays one frame a tick, the body fades over the
 * next 120, and at anim length + 119 the scenario is told of the death. */
int game_corpse_tick(sf_game *g, enemy_t *e, const sf_caf *caf) {
    if (e->death_t < 0) return 0;
    if (e->death_t == 0) {
        e->state = ST_DEAD;
        e->anim = E_ANIM_DIE;
        game_enemy_spoils(g, e);
        if (!e->hole) game_effect(g, 21010, e->x, e->y, (int)(sf_rng_next(&sf_crt) % 8u)); /* 0x45bf9b: only with a character (+0x14) */
    }
    if (e->hole) { /* 0x45c297: no character (+0x14 0): the scenario is told on the same tick */
        e->death_t = -1;
        game_enemy_state(g, e, 1);
        return 1;
    }
    /* A chart 8 of the death animation, when there is one, is what plays. */
    if (caf && caf->nanims > E_ANIM_DIE && sf_caf_chart_length(&caf->anims[E_ANIM_DIE].charts[8]) > 0)
        e->dir = 8;
    if (e->death_t == 1) enemy_cry(g, e); /* on the state's second tick (+0x1e8 == 1) */
    int len = caf_len(caf, E_ANIM_DIE, e->dir);
    e->anim_t = (float)sf_corpse_frame(e->death_t, len);
    e->fade = sf_corpse_opacity(e->death_t, len);
    if (sf_corpse_over(e->death_t, len)) {
        e->death_t = -1;
        e->dir = 0;
        game_enemy_state(g, e, 1);
        return 1;
    }
    /* 0x45bec0 / 0x45c0a7: each tick of the dying state the layer-0 cell at the counter asks for its
     * sounds as any other animation does (0x45a2a0 with animation 3); every shipped dying chart
     * carries bit 0x400 cells, so the fallback clip 86 plays. */
    if (e->death_t < len) enemy_cell_sounds(g, e, caf, (float)e->death_t - 0.5f, (float)e->death_t, g->au);
    e->death_t++;
    return 0;
}

/* ---- strikes and missiles ---- */

/* A hit lands on an enemy (dx, dy from the attacker, d long): damage,
 * stagger, then death and spoils. Returns 1 if it died. */
static int game_strike_dmg_ex(sf_game *g, enemy_t *e, int dmg, double dx, double dy, double d,
                              const sf_stagger_attack *a, int elem_level) {
    int mark = g->hit_mark, full = dmg;
    g->hit_mark = 0;
    if (e->shake == 0) e->shake = 4; /* the tail of 0x459690 (0x459f44), also on a killing blow */
    /* A petrified enemy takes the damage but its stagger runs on (0x459690). */
    int frozen = e->state == ST_HIT && e->mark == SF_MARK_FREEZE;
    /* 0x459766: every hit zeroes the stagger time (+0x27c) unless a petrifying stagger runs; the state (0x45bb20) then
     * plays tick 0 of 1: one full push and the stagger ends, unless this hit's own roll staggers it anew */
    if (e->state == ST_HIT && !frozen) {
        e->hit_t = 0;
        e->hit_time = 1;
    }
    if (g->home) dmg = 0; /* another human's blow: its HP comes in his machine's message (0x459690) */
    if (e->has_es && !g->kill_by_partner) /* the player earns by its own share only */
        e->dealt += dmg < e->hp ? dmg : e->hp;
    e->hp -= dmg;
    if (g->net_mode && e->has_es && dmg > 0) { /* network play: the hit goes to the host; a client's copy never drops below 1 (0x459690) */
        if (g->net_mode == 2 && e->hp < 1) e->hp = 1;
        pnet_enemy_hurt(g, e, dmg, 0, g->kill_by_partner);
    }
    /* Scenario enemies flinch only when the stagger roll says so; the stray
     * bats always do. */
    sf_stagger st = { 0, 0, 0, 0 };
    if (!e->hole && (e->hp > 0 || !g->home)) { /* a bodiless enemy has no stagger to play */
        /* rolled for a blow of no damage too (the Leap), and on a petrified body, where nothing comes of it (0x459690) */
        if (e->brain) st = sf_combat_stagger_enemy(&g->ct, &sf_crt, &e->es, full, a, elem_level);
        else st = (sf_stagger){ 1, 1, 1, 0 };
        if (frozen) st = (sf_stagger){ 0, 0, 0, 0 };
    }
    if (e->hp <= 0 && !g->home) {
        e->hp = 0;
        e->state = ST_DEAD;
        e->anim = E_ANIM_DIE;
        e->anim_t = 0.0f;
        e->state_timer = 5.0f;
        /* 0x459690: the ice on the body (the stagger's effect draw) does not wait for the HP check */
        if (st.staggered && e->brain && st.time > 0 && mark == SF_MARK_CHILL)
            game_chill(g, 2 + (int)(e - g->w->enemies), e->x, e->y, st.time);
        if (!e->has_es) enemy_cry(g, e); /* a stray bat has no dying state (game_corpse_tick) */
        game_enemy_dies(g, e);
        return 1;
    }
    if (st.staggered) {
        e->state = ST_HIT;
        e->anim = E_ANIM_HIT;
        e->anim_t = 0.0f;
        e->hit_done = 0;
        e->mark = SF_MARK_NONE;
        e->hit_t = 0;
        e->hit_time = st.time > 0 ? st.time : 1;
        e->hit_push = st.push;
        e->hit_delay = st.push_delay;
        e->hit_ang = sf_geom_angle_of_delta((int32_t)llround(dx), (int32_t)llround(dy)); /* 0x459690 -> +0x330 */
        if (st.push && d > 1.0)
            e->dir = sf_world_dir8((int32_t)llround(-dx), (int32_t)llround(-dy));
        if (e->brain) {
            e->state_timer = (float)e->hit_time;
            sf_ai_stagger_begin(&e->ai);
            if (st.time > 0) e->mark = mark;
            if (st.time > 0 && mark == SF_MARK_CHILL)
                game_chill(g, 2 + (int)(e - g->w->enemies), e->x, e->y, st.time);
        }
    }
    return 0;
}

static int game_strike_dmg(sf_game *g, enemy_t *e, int dmg, double dx, double dy, double d) {
    return game_strike_dmg_ex(g, e, dmg, dx, dy, d, NULL, 0);
}

/* The two effects a blow that lands leaves on the body (the attack's words
 * 0x22 and 0x4a): the hit sparks, and the weapon's own (Item.Ibn tail[13]). */
static void game_weapon_fx(sf_game *g, enemy_t *e, int32_t spark, int32_t weapon_fx) {
    int follow = 2 + (int)(e - g->w->enemies);
    if (spark > 0) game_body_fx(g, spark, -1, follow, e->x, e->y);
    if (weapon_fx > 0) game_body_fx(g, weapon_fx, -1, follow, e->x, e->y);
}

static void game_weapon_fx_id(sf_game *g, enemy_t *e, int32_t id) {
    game_weapon_fx(g, e, id, -1);
}

/* A blow whose attack has word 0x48 set (the player's weapon blows and bolts, the companion's blow
 * and dash, enemy melee blows on the player): 20 % of the time an extra spark, 21011 or 21012
 * (0x5213 + rand % 2), on the body (0x459690). */
void game_extra_spark(sf_game *g, enemy_t *e) {
    if (!e->has_es || e->hole || (int)(sf_rng_next(&sf_crt) % 100u) >= 20) return;
    int ch = (int)(sf_rng_next(&sf_crt) % 8u); /* the chart (direction), drawn before the id (0x459690) */
    int32_t id = 21011 + (int32_t)(sf_rng_next(&sf_crt) % 2u);
    game_body_fx(g, id, ch, 2 + (int)(e - g->w->enemies), e->x, e->y);
}

/* The slot of the live enemy whose Scenario.Mct id is `id`, -1 if none (dead, or not placed). */
int world_enemy_slot(const sf_world *w, int32_t id) {
    if (!w->has_mct) return -1;
    int mi = sf_mct_enemy_find(&w->mct, id);
    for (int i = 0; mi >= 0 && i < MAX_ENEMIES; i++) {
        const enemy_t *e = &w->enemies[i];
        if (e->active && e->state != ST_DEAD && e->has_es && e->mct_idx == mi) return i;
    }
    return -1;
}

/* A melee blow: sparks 21000..21003 (0x435e60). */
int game_strike(sf_game *g, enemy_t *e, double dx, double dy, double d) {
    int32_t blood = 0;
    int32_t ps[4];
    game_blow_stats(g, ps);
    int dmg = 0, wear = 0;
    if (!e->has_es) {
        blood = game_blow_absorb(g);
        dmg = ps[0] > 0 ? ps[0] : 1;
    } else if (game_hit_roll(g, e, ps)) {
        wear = 1;
        /* the record is built after the hit roll passed (0x435e60): the effect, then the absorption
         * roll (0x44f990, always drawn), then in the unarmed blow a staff's own effect */
        int32_t spark = 21000 + (int32_t)(sf_rng_next(&sf_crt) % 4);
        blood = game_blow_absorb(g);
        if (g->blow_staff) spark = 21004 + (int32_t)(sf_rng_next(&sf_crt) % 3); /* 0x439140: weapon kind 8, 9 */
        dmg = game_hit_damage(g, e, ps);
        const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
        if (dmg > 0) game_weapon_fx(g, e, spark, w ? w->hit_fx : -1);
    }
    g->strike_landed = dmg > 0;
    if (dmg <= 0) return 0; /* a miss never reaches the hurt routine (0x459690): no stagger roll, no shake */
    sf_stagger_attack a;
    player_blow_stagger(g, &a);
    int died = game_strike_dmg_ex(g, e, dmg, dx, dy, d, &a, game_elem_vs(g, e, 0));
    if (blood) game_enemy_blood(g, e);
    game_extra_spark(g, e); /* before the death check in 0x459690: a killing blow rolls too */
    /* the weapon's wear roll (30 %) comes after the target's hurt method returned (0x436a3d in 0x4364e0, the
     * same in its siblings), so after the stagger and the spark rolls (confirmed against the draw trace) */
    if (wear) game_weapon_wear(g);
    return died;
}

/* The state 0x450630 picks for a bowgun is by the subtype alone (0x14); the bolt itself needs durability. */
int game_wield_bowgun(const sf_game *g) {
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    return w && w->subtype == 5;
}

int game_has_bowgun(const sf_game *g) {
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    return w && w->subtype == 5 && g->inv->eq_st[SF_EQUIP_WEAPON].durability > 0;
}

/* The engine picks the attack by the weapon's subtype (0x450630): 0 swings
 * chart 5, 3 chart 15, 1 chart 19, and the bowgun (5) aims chart 10
 * (0x437fe0). A Warrior (class 6) chains three blows with subtypes 0 and 3
 * (0x4364e0, 0x436c20, 0x4372b0: charts 5, 7, 8 or 15, 17, 18) and has a
 * blow of its own with subtype 1 (0x437910, chart 21).
 * Returns the chart of blow `step`, or -1 when there is none. */
int game_attack_chart(const sf_game *g, int step) {
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    int sub = w ? w->subtype : -1, warrior = g->ps.stats[SF_PS_CLASS] == 6;
    if (step == 0) {
        if (sub == 3) return 15;
        if (sub == 1) return warrior ? 21 : 19;
        if (sub == 5) return 10; /* the bowgun (0x437fe0), and the Hunter's special */
        return P_ANIM_ATK; /* subtype 0; the unarmed and subtype 4 blows are not studied */
    }
    if (!warrior || step > 2 || (sub != 0 && sub != 3)) return -1;
    if (step == 1) return sub == 0 ? 7 : 17;
    return sub == 0 ? 8 : 18;
}

/* The Warrior with a subtype-1 weapon spins (0x437910) when the three charts are there. */
int game_attack_spin(const sf_game *g, const sf_caf *caf, int dir) {
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    return g->ps.stats[SF_PS_CLASS] == 6 && w && w->subtype == 1 && caf_len(caf, 21, dir) > 1 &&
           caf_len(caf, 22, 8) > 1 && caf_len(caf, 23, dir) > 1;
}

/* The Warrior's blows that step forward and shake (all but the bowgun's). */
int game_attack_lunges(const sf_game *g) {
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    return g->ps.stats[SF_PS_CLASS] == 6 && w && (w->subtype == 0 || w->subtype == 3);
}

int is_attack_chart(int chart) {
    return chart == 22 || chart == 23 || chart == 5 || chart == 6 || chart == 7 || chart == 8 || chart == 15 || chart == 16 ||
           chart == 17 || chart == 18 || chart == 19 || chart == 20 || chart == 21 || chart == 10;
}

int missile_live(const missile_t *b) {
    return b->kind == MS_FX ? b->life > 0 : b->m.active;
}

/* The box an option's picture is sorted by (the record's words 8..0xb). */
static void fx_box(missile_t *f, int32_t l, int32_t t, int32_t r, int32_t b) {
    if (!f) return;
    f->srect[0] = l;
    f->srect[1] = t;
    f->srect[2] = r;
    f->srect[3] = b;
}

static void fx_half(missile_t *f, int32_t h) { fx_box(f, -h, -h, h, h); }

/* The point past a body box's lower right corner: right in front of that body. */
static void fx_corner(missile_t *f, const int32_t rc[4]) { fx_box(f, rc[2] + 1, rc[3] + 1, rc[2] + 1, rc[3] + 1); }

/* The turn of another human's things (missile_t.owner) in a pass of `g`'s map: his game does what they do, what they make is
 * his, and the sounds are heard from where this machine's player stands. NULL when he has left the map. */
sf_game *game_turn(sf_game *g, int owner) {
    g->w->maker = owner;
    if (!owner) { audio_ear(0, 0, 0, 0, 0); return g; }
    sf_game *a = g->w->actor[owner - 1];
    if (a) audio_ear(1, g->px, g->py, a->px, a->py);
    return a;
}

static missile_t *world_new_missile(sf_world *w) {
    for (int i = 0; i < 2 * MAX_MISSILES; i++) /* first the slots with nothing left on the screen */
        if (!missile_live(&w->missiles[i % MAX_MISSILES]) && (i >= MAX_MISSILES || !w->missiles[i].drawn)) {
            i %= MAX_MISSILES;
            memset(&w->missiles[i], 0, sizeof w->missiles[i]);
            w->missiles[i].cadence_pm = 1000;
            w->missiles[i].light = -1;
            w->missiles[i].serial = w->missiles[i].record = ++w->missile_serial;
            w->missiles[i].by_pass = w->in_effects;
            w->missiles[i].born = w->obj_tick;
            w->missiles[i].owner = w->maker;
            fx_half(&w->missiles[i], SF_MISSILE_HALF);
            return &w->missiles[i];
        }
    return NULL;
}

static void game_shake(sf_game *g, int axis, int dur, int amp, int32_t x, int32_t y) {
    if (g->home) g = g->home; /* the screen that shakes is this machine's player's */
    /* 0x412690: nothing starts when the source is farther than 4000 (the truncated hypot, 0x414310) */
    if (sf_geom_distance(g->px, g->py, x, y) > 4000) return;
    g->shake_t = 0;
    g->shake_dur = dur;
    g->shake_amp = amp;
    g->shake_axis = axis;
    g->shake_map = g->w->has_mct ? (int32_t)strtol(g->w->scenario_id, NULL, 10) : 0;
}

/* The spell handlers ask for the shake only when the source is within 3000 of the local player
 * (every handler tests `< 0xbb9` before 0x412690, which itself allows 4000). */
static void game_spell_shake(sf_game *g, int32_t x, int32_t y) {
    if (g->home) g = g->home;
    if (sf_geom_distance(g->px, g->py, x, y) < 3001) game_shake(g, 0, 8, 6, x, y);
}

/* The sound of an effect's blow that lands (its record word 0x77): 0x45e1e0 plays it once a tick, at the effect,
 * however many bodies it struck on that tick. */
static void game_effect_hit_sound(sf_game *g, const missile_t *cb, sf_audio *au) {
    missile_t *b = (missile_t *)cb;
    if (!au || !b->hit_sfx || b->sfx_tick == g->w->obj_tick + 1) return;
    b->sfx_tick = g->w->obj_tick + 1;
    audio_play_sfx_at(au, b->hit_sfx, 0.7f, g->px, g->py, b->kind == MS_SHOT ? sf_missile_x(&b->m) : b->x,
                      b->kind == MS_SHOT ? sf_missile_y(&b->m) : b->y, 0);
}

/* Both hit effects of a spell's missile on a body (follow as in missile_t). */
static void game_hit_fx(sf_game *g, const missile_t *b, int follow, int32_t x, int32_t y) {
    if (b->hit_fx) game_body_fx(g, b->hit_fx, b->hit_chart - 1, follow, x, y);
    if (b->hit_fx2) game_body_fx(g, b->hit_fx2, b->hit_chart - 1, follow, x, y);
}

/* A spell effect on one spot; it hurts once after `strike_in` ticks if
 * strike_in >= 0. Returns it, or NULL. */
static missile_t *world_new_fx(sf_world *w, int asset, int32_t x, int32_t y) {
    missile_t *f = world_new_missile(w);
    if (!f) return NULL;
    f->kind = MS_FX;
    f->x = x;
    f->y = y;
    f->asset = asset;
    f->chart = 8;
    f->life = asset >= 0 && asset < w->n_opt_cache ? caf_len(&w->opt_cache[asset].caf, 0, 8) : 8;
    f->strike_in = -1;
    f->spell = -1;
    f->shooter = -1;
    f->impact_asset = -1;
    return f;
}

/* The miss text (effect 20012, queued by 0x417a60 at every failed hit roll): a pattern of
 * OPTION 11000011 at height 400 over the target's spot, 35 ticks of life. Its effect
 * moves it from the tick after: +speed / 10 a tick starting at 500, speed -100 a
 * tick; each time it falls back under 400 it is set to 400 and the speed restarts at
 * 300, 200, then none (three small bounces); then the opacity falls 100 a tick from
 * 1000 and the text goes when it reaches 0. `rc` is the target's box. */
void game_miss_fx(sf_game *g, int32_t x, int32_t y, const int32_t rc[4]) {
    if (!g->items || !g->items->has_miss_pat) return;
    missile_t *f = world_new_fx(g->w, -1, x, y);
    if (!f) return;
    f->miss = 1;
    /* its option box is the point past the target box's lower right corner (0x42c80a: right + 1, bottom + 1) */
    fx_corner(f, rc);
    f->eff_serial = ++g->w->effect_serial;
    f->life = 35;
    f->height = 400;
    f->miss_speed = 500;
    f->miss_alpha = 1000;
    f->miss_shown = 1000;
}

static void game_miss_tick(missile_t *b) {
    b->life--;
    if (b->miss_age++ == 0) return; /* the tick the effect spawns the text */
    b->height += b->miss_speed / 10;
    if (b->height < 400) {
        b->height = 400;
        if (b->miss_phase == 0) b->miss_speed = 300;
        if (b->miss_phase == 1) b->miss_speed = 200;
        if (b->miss_phase != 3) b->miss_phase++;
    }
    b->miss_speed -= 100;
    if (b->miss_phase == 3) {
        b->miss_shown = b->miss_alpha < 0 ? 0 : b->miss_alpha; /* the opacity the next draw shows */
        b->miss_alpha -= 100;
        if (b->miss_alpha == 0) b->life = 0;
    }
}

/* The absorption roll of a blow's attack record (0x44f990): the options 24 and 25 of the worn gear,
 * `rand() % 100` always drawn; the value when it falls under the chance, else 0. Only the
 * enemy's hurt routine reads it, and only to bleed. */
int32_t game_blow_absorb(sf_game *g) {
    int32_t chance = 0, value = 0;
    sf_pstat_absorb(g->eq, &chance, &value);
    return chance > (int32_t)(sf_rng_next(&sf_crt) % 100u) ? value : 0;
}

/* The blood of a blow that hit an enemy (0x459690, attack word 0x27 set and the attacker the
 * player): five effects 20013 (OPTION 11000012), each starting 250 units behind the enemy, on
 * the line away from the attacker with a +-1.5 rad jitter (rand % 3000 - 1500, thousandths),
 * flying 100 units a tick for 60 ticks, drawn at height 250 on the shared chart, no wall
 * stops them; then clip 0x3d at the enemy. */
void game_enemy_blood(sf_game *g, enemy_t *e) {
    int asset = get_opt_asset(g->w, g->gamedir, 11000012);
    double base = atan2(-(double)(g->py - e->y), (double)(g->px - e->x)) + 3.14159265;
    for (int k = 0; k < 5; k++) {
        double a = (double)((int)(sf_rng_next(&sf_crt) % 3000u) - 1500) * 0.001 + base;
        missile_t *f = asset >= 0 ? world_new_fx(g->w, asset, e->x, e->y) : NULL;
        if (!f) continue;
        f->life = 60;
        f->height = 250;
        f->fx_free = 1;
        f->fx_speed = 100;
        f->fx_ang = a;
        f->fx_x0 = f->x = e->x + (int32_t)(cos(a) * 250.0);
        f->fx_y0 = f->y = e->y - (int32_t)(sin(a) * 250.0);
    }
    if (g->au) audio_play_sfx_at(g->au, 0x3d, 0.7f, g->px, g->py, e->x, e->y, 0);
}

/* The ice on a body a chilling spell staggered (effects 21015..21018, 0x42d380): OPTION 11000028 once,
 * one of 11000029..11000032 for the stagger's time, then 11000033; all of them on the body. Sound 0x77.
 * The effect record itself is the controller `chill`: it counts its own ticks in the effect phase and
 * makes the end piece on its tick `time - 1` (one tick before the ice piece's life ends), then ends. */
static void game_fx_sort_body(const sf_game *g, missile_t *f, int follow, int32_t x, int32_t y);
static void game_chill(sf_game *g, int follow, int32_t x, int32_t y, int time) {
    int a = get_opt_asset(g->w, g->gamedir, 11000028);
    missile_t *f = a >= 0 ? world_new_fx(g->w, a, x, y) : NULL;
    const uint32_t record = f ? f->serial : 0;
    if (f) {
        f->follow = follow;
        game_fx_sort_body(g, f, follow, x, y);
    }
    a = get_opt_asset(g->w, g->gamedir, 11000029 + (int32_t)(sf_rng_next(&sf_crt) % 4));
    int end = get_opt_asset(g->w, g->gamedir, 11000033);
    if (time > 0) {
        f = a >= 0 ? world_new_fx(g->w, a, x, y) : NULL;
        if (f) {
            f->follow = follow;
            f->life = time;
            if (record) f->record = record;
            game_fx_sort_body(g, f, follow, x, y);
        }
    }
    /* the record: with a wait of 0 or less its first tick is the last (the end piece at once) */
    missile_t *c = end >= 0 ? world_new_fx(g->w, end, x, y) : NULL;
    if (c) {
        c->chill = 1;
        c->chill_time = time;
        c->follow = follow;
        c->chill_asset = end;
        c->eff_serial = ++g->w->effect_serial;
        c->asset = -1; /* nothing to draw: the end piece is made on its last tick */
        c->life = 1000;
    }
    if (g->au) audio_play_sfx_at(g->au, 0x77, 0.7f, g->px, g->py, x, y, 0);
}

/* One tick of the ice record (0x42d380, after its first tick's pieces): the end piece on tick time - 1
 * (the tick it stands at when the wait is 0 or less), at the body's spot of that moment. */
static void game_chill_tick(sf_game *g, missile_t *b) {
    int end_t = b->chill_time - 1;
    if (end_t < 0) end_t = b->chill_t;
    if (b->chill_t != end_t) {
        b->chill_t++;
        return;
    }
    missile_t *e = b->chill_asset >= 0 ? world_new_fx(g->w, b->chill_asset, b->x, b->y) : NULL;
    if (e) {
        e->follow = b->follow;
        game_fx_sort_body(g, e, b->follow, b->x, b->y);
    }
    b->life = 0;
}

/* What of folder 0's arrow (layers: shadow, arrow, flame, ice) a missile kind shows: 0x42a300 writes the flags of layers 2 and 3 in
 * the object's +0x3c list, both off for kinds 0 and 7, the flame for 4, the ice for 5. 0 = all there is (the other folders). */
static uint32_t arrow_layers(int kind) {
    return kind == 0 || kind == 7 ? 0x3u : kind == 4 ? 0x7u : kind == 5 ? 0xBu : 0u;
}

/* Launches one player bowgun bolt from (sx, sy) along angle `ang` (y down).
 * `w` gives its sparks, the weapon's hit effect and piercing (Item.Ibn tail
 * [13], [21], [25]); `home` = enemies[home - 1] it turns toward, 0 = none. */
static missile_t *spawn_player_bolt(sf_game *g, int32_t sx, int32_t sy, double ang, int dir,
                                    const sf_item *w, int home, int32_t blood, int32_t fx) {
    int kind = w ? w->bolt_kind : 1;
    int asset = kind == 0 ? g->w->stone_asset : g->w->bolt_asset;
    uint32_t mask = kind == 1 ? 0x3u : kind == 2 ? 0x7u : kind == 3 ? 0xBu : 0u;
    if (asset < 0) {
        asset = g->w->arrow_asset;
        mask = 0;
    }
    missile_t *b = asset >= 0 ? world_new_missile(g->w) : NULL;
    if (!b) return NULL;
    int32_t speed = (w && w->bolt_range > 0) ? w->bolt_range : SF_MISSILE_PLAYER_SPEED;
    int32_t tx = sx + (int32_t)llround(cos(ang) * 1000.0);
    int32_t ty = sy + (int32_t)llround(sin(ang) * 1000.0);
    if (sf_missile_launch(&b->m, sx, sy, tx, ty, dir, speed, SF_MISSILE_BOLT_RANGE) != 0)
        return NULL;
    b->kind = MS_SHOT;
    b->born_in_pass = 1; /* made in the player's tick, inside the object pass: first ticked next tick (0x4274f0) */
    shot_fly(b, sx, sy, -ang, speed, -1); /* the bolt's angle is (cos, sin) in the world; the engine's is (cos, -sin) */
    b->from_player = 1;
    b->shooter = -1;
    b->slot = 0;
    b->asset = asset;
    b->blood = blood != 0; /* one absorption roll for the whole volley (the record is built once) */
    b->layer_mask = mask;
    b->height = SF_MISSILE_BOLT_HEIGHT;
    b->anim_t = 0.0f;
    b->spell = -1;
    b->half = SF_MISSILE_HALF;
    b->impact_asset = -1;
    b->hit_fx = fx;
    b->hit_fx2 = w && w->hit_fx > 0 ? w->hit_fx : 0;
    b->hit_sfx = 7; /* 0x42a300's clip 7 */
    b->pierce = w && w->bolt_pierce == 1;
    if (home > 0) {
        b->home = home;
        b->home_deg = w ? w->bolt_arg : 0;
        b->ang = -ang; /* game_shot_home's headings are (cos, -sin) */
        b->home_x0 = sx;
        b->home_y0 = sy;
    }
    return b;
}

/* The bowgun's bolt(s) (state 0x14, 0x437fe0). The angle is the engine's (cos, -sin): toward the enemy
 * aimed at (recomputed from the player's spot at the blow), else the angle stored when the attack began
 * (+0x1268: toward the click, `bolt_aim_*` when the input sets it), else the facing. The offsets of the
 * patterns are the tables at 0x437fe0 in the engine's order, added to that angle: pattern 3/4 three
 * bolts 0, -15, +15 degrees, 5/6 five (0, -+10, -+20), 7/8 seven (0, -+8, -+16, -+24); pattern 1 two
 * bolts that stand 200 off at -8 and +8 degrees but fly the base angle; each bolt starts 200 ahead of the
 * player (0x4140a0, cut toward zero) and its chart is the facing of its angle (odd patterns: of the base
 * angle). */
void game_fire_bolt(sf_game *g, int aim, int dir) {
    static const double R = 3.14159265358979323846 / 180.0;
    static const double SPREAD3[3] = { 0.0, -15.0, 15.0 };
    static const double SPREAD5[5] = { 0.0, -10.0, 10.0, -20.0, 20.0 };
    static const double SPREAD7[7] = { 0.0, -8.0, 8.0, -16.0, 16.0, -24.0, 24.0 };
    /* The record is built once per shot (0x437fe0): the absorption roll, then the spark by the bolt's
     * kind (0: 21000 + rand % 4, 1..3: 21007 + rand % 3, others none, no draw); every bolt shares them. */
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    int bkind = w ? w->bolt_kind : 1;
    int32_t blood = game_blow_absorb(g);
    int32_t fx = bkind == 0 ? 21000 + (int32_t)(sf_rng_next(&sf_crt) % 4)
               : bkind >= 1 && bkind <= 3 ? 21007 + (int32_t)(sf_rng_next(&sf_crt) % 3) : 0;
    if (!game_has_bowgun(g)) return; /* a bowgun with no durability looses nothing */
    if (g->w->bolt_asset < 0 && g->w->stone_asset < 0 && g->w->arrow_asset < 0) return;

    double base = sf_geom_facing_angle(dir & 7);
    if (aim >= 0 && aim < MAX_ENEMIES && g->w->enemies[aim].active &&
        g->w->enemies[aim].state != ST_DEAD) {
        int32_t ex = g->w->enemies[aim].x - g->px, ey = g->w->enemies[aim].y - g->py;
        if (ex != 0 || ey != 0) base = sf_geom_angle_of_delta(ex, ey);
    } else if (g->bolt_aim_set && (g->bolt_aim_x != g->px || g->bolt_aim_y != g->py)) {
        base = sf_geom_angle_of_delta(g->bolt_aim_x - g->px, g->bolt_aim_y - g->py);
    }
    int pat = w ? w->bolt_pattern : 0;
    /* Even patterns above 0 set a homing target with turn rate bolt_arg (deg/tick). */
    int home = pat > 0 && !(pat & 1) && aim >= 0 && aim < MAX_ENEMIES && g->w->enemies[aim].active &&
               g->w->enemies[aim].state != ST_DEAD ? aim + 1 : 0;

    /* 0x437fe0 spends one point of the weapon's durability on the shot, after its bolts are made (no roll) */
    sf_econ_lose_durability(&g->inv->eq_st[SF_EQUIP_WEAPON], 1);
    if (pat == 1) { /* 2 bolts standing 200 off at -8 and +8 degrees, flying the base angle */
        static const double OFF2[2] = { -8.0, 8.0 };
        int d = sf_geom_octant_of_angle(base);
        for (int i = 0; i < 2; i++) {
            int32_t sx, sy;
            sf_geom_point_from_angle(g->px, g->py, base + OFF2[i] * R, 200, &sx, &sy);
            missile_t *m = spawn_player_bolt(g, sx, sy, -base, d, w, 0, blood, fx);
            if (m) m->m.dir = d;
        }
        return;
    }
    const double *angs = SPREAD3;
    int n = 1;
    if (pat == 3 || pat == 4) { angs = SPREAD3; n = 3; }
    else if (pat == 5 || pat == 6) { angs = SPREAD5; n = 5; }
    else if (pat == 7 || pat == 8) { angs = SPREAD7; n = 7; }
    for (int i = 0; i < n; i++) {
        double a = base + angs[i] * R;
        int32_t sx, sy;
        sf_geom_point_from_angle(g->px, g->py, a, 200, &sx, &sy);
        int d = pat > 0 && (pat & 1) ? sf_geom_octant_of_angle(base) : sf_geom_octant_of_angle(a);
        missile_t *m = spawn_player_bolt(g, sx, sy, -a, d, w, home, blood, fx);
        if (m) m->m.dir = d;
    }
}

/* The bow (state 0x13, weapon subtype 4): the same function as the bowgun's with param 0x13. It plays chart
 * 10 and clip 3 and draws the absorption roll, but the record's kind there is the weapon object's own
 * address (the decompiler's `local_268`, set to 1/0/4/5 only for param 0x14), which no handler of 0x429ec0
 * knows, so nothing flies and no spark is rolled. (No shipped weapon has subtype 4.) */
void game_fire_bow(sf_game *g) {
    (void)game_blow_absorb(g);
}

/* The state's entry draws the Hunter's roll whenever the player is a Hunter in Increased-Power Mode, for the
 * bow too (the `param_1 == 0x14` test comes after the draw); only the bowgun uses the result. */
void game_bow_roll(sf_game *g) {
    if (g->power_ticks && g->ps.stats[SF_PS_CLASS] == 5) (void)sf_rng_next(&sf_crt);
}

/* The Hunter's special shot (0x438a90): in Increased-Power Mode a hunter's
 * bowgun shot is, one time in three (rand % 100 < 33), a bolt at every live
 * enemy within 2000 units (at most 100) instead. */
int game_volley_roll(sf_game *g) {
    if (!game_wield_bowgun(g) || !g->power_ticks || g->ps.stats[SF_PS_CLASS] != 5) return 0;
    return (int)(sf_rng_next(&sf_crt) % 100u) < 33;
}

/* The enemies in the order of the map's judgement block as the box query answers it
 * (RKC_RPGSCRN_OBJECTBLOCK::SetJudgementObject, RKC_RPGSCRN 0x10005cb0: oldest object first): the
 * Scenario.Mct file order (14000000 + n; an object is never rebuilt), then the enemies from no file
 * (mct_idx -1: random bats, made later) in their slot order. The objects pass (0x429ce0) runs them in
 * the same order (their numbers). */
void world_enemy_order(const sf_world *w, int ord[MAX_ENEMIES]) {
    /* by character number 14000000 + the record's id (walker10: the map loader 0x4299e0 walks the characters sorted by
     * number, 01000002 lists its nests' ids 30000.. first); enemies with no record (-1) last, in slot order,
     * with the empty slots (nobody reads those; sorting them first cost a shift of the whole list each) */
#define EKEY(I) (w->enemies[I].active && w->enemies[I].mct_idx >= 0 && w->enemies[I].mct_idx < w->mct.nenemies ? (int64_t)w->mct.enemies[w->enemies[I].mct_idx].id : INT64_MAX)
    for (int i = 0; i < MAX_ENEMIES; i++) {
        int64_t key = EKEY(i);
        int j = i;
        while (j > 0 && EKEY(ord[j - 1]) > key) { ord[j] = ord[j - 1]; j--; }
        ord[j] = i;
    }
#undef EKEY
}

/* The Hunter's special shot gathers its targets when the state begins (0x438a90): every living
 * enemy whose body box meets the 4000 x 4000 box around the player, up to 100, as enemy slots.
 * The engine's box query (RKC_RPGSCRN_OBJECTBLOCK::SetJudgementObject, RKC_RPGSCRN 0x10005cb0) walks
 * the map's judgement list from its head and puts each hit at the head of its answer, so the answer
 * runs oldest object first. The map loader builds every Scenario.Mct enemy in file order (character
 * 14000000 + n) and an object is never rebuilt (RESSURECT reuses it): file order, not OpenSF's slot
 * order (bodiless ones sit in the last slots). Returns how many; with none the shot is the ordinary one. */
int game_volley_collect(const sf_game *g, int *ids) {
    int ord[MAX_ENEMIES], n = 0;
    int32_t px = (int32_t)g->px, py = (int32_t)g->py;
    world_enemy_order(g->w, ord);
    for (int oi = 0; oi < MAX_ENEMIES && n < 100; oi++) {
        const enemy_t *e = &g->w->enemies[ord[oi]];
        if (!e->active || e->state == ST_DEAD || e->hp <= 0) continue;
        if (e->x + e->rect[2] < px - 2000 || e->x + e->rect[0] > px + 2000 ||
            e->y + e->rect[3] < py - 2000 || e->y + e->rect[1] > py + 2000) continue;
        ids[n++] = ord[oi];
    }
    return n;
}

/* The special shot's blow frame: a bolt at each gathered enemy that still lives (the engine's
 * volley bolts, missile 9000, draw height 400), one absorption roll for the record, and one point
 * of the weapon's durability (0x467550) when the weapon has any left. Returns the bolts loosed. */
int game_fire_volley(sf_game *g, int dir, const int *ids, int n) {
    (void)dir;
    int fired = 0;
    if (!game_has_bowgun(g)) return 0;
    int asset = g->w->arrow_asset >= 0 ? g->w->arrow_asset : g->w->bolt_asset;
    /* the attack record is made once (one absorption roll, 0x44f990) and copied into every effect */
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    int blood = game_blow_absorb(g) != 0;
    /* the volley's own record (0x438a90) has word 0x22 = 20006 (0x4e26) fixed, no spark roll of its own: the
     * normal bolt's 21000 + rand % 4 / 21007 + rand % 3 belongs to 0x437fe0 only */
    const int32_t spark = 20006;
    for (int k = 0; asset >= 0 && k < n; k++) {
        const enemy_t *e = &g->w->enemies[ids[k]];
        if (!e->active || e->state == ST_DEAD || e->hp <= 0) continue;
        missile_t *b = world_new_missile(g->w);
        if (!b) break;
        b->kind = MS_FX;
        b->asset = -1; /* nothing to draw until the wait is over */
        b->chart = 8;
        b->life = 1000; /* the effect ends it (tick 11) */
        b->strike_in = -1;
        b->spell = -1;
        b->shooter = -1;
        b->impact_asset = -1;
        b->from_player = 1;
        b->opt = 1;
        b->has_box = 1;
        b->box[0] = b->box[1] = -5;
        b->box[2] = b->box[3] = 5;
        fx_half(b, 5);
        b->strike_for = 0;
        b->volley = 1;
        b->vol_wait = -2;
        b->vol_speed = 400;
        b->vol_target = ids[k];
        b->vol_asset = asset;
        b->blood = blood;
        b->hit_fx = spark;
        b->hit_fx2 = w && w->hit_fx > 0 ? w->hit_fx : 0;
        b->hit_sfx = 7;
        b->eff_serial = ++g->w->effect_serial;
        fired++;
    }
    sf_econ_lose_durability(&g->inv->eq_st[SF_EQUIP_WEAPON], 1);
    return fired;
}

/* A spell of the player's lands on an enemy: magic hit against its magic
 * evasion, power + magic attack against its magic defense. */
static int game_spell_on_enemy(sf_game *g, enemy_t *e, const missile_t *b, int *kills, sf_audio *au) {
    double dx = (double)e->x - g->px, dy = (double)e->y - g->py;
    game_hit_fx(g, b, 2 + (int)(e - g->w->enemies), e->x, e->y);
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    sf_stagger_attack a;
    int spell_elem = sf_combat_spell_stagger(tbd, b->spell, b->level, e->has_es ? e->es.element : 0, &a);
    int dmg = 0, landed = 1;
    if (!e->has_es) dmg = b->attack > 0 ? b->attack : 1;
    else if (sf_combat_roll_hit(&sf_crt, b->hit, e->es.m_evasion)) /* 0x412a40, word 1 = 3: the spell's own element */
        dmg = sf_combat_spell_hits_enemy(&sf_crt, b->attack, spell_elem, e->es.element, e->es.m_defense);
    else {
        game_miss_fx(g, e->x, e->y, e->rect);
        landed = 0;
    }
    /* The hurt routine (0x459690) runs for every hit that lands: the record's word 0x49 is the
     * spell's id and a player's record counts a use of it (0x44f6f0(spell, 0)). A miss never gets
     * there. */
    if (!landed) return 0;
    if (tbd) sf_pstat_spell_use(&g->ps, tbd, b->spell);
    g->kill_by_spell = 1;
    g->hit_mark = sf_spell_mark(b->spell);
    int died = game_strike_dmg_ex(g, e, dmg, dx, dy, sqrt(dx * dx + dy * dy), &a,
                                  g->kill_by_partner ? 0 : game_elem_vs(g, e, 0));
    g->kill_by_spell = 0;
    /* the attack's word 0x48 is set only by Earth Spears and Sonic Blade (0x43e000, 0x43e5e0): the 20 % extra spark of
     * the hurt routine's tail (0x459690), rolled before the death check, so a killing blow rolls too */
    if (dmg > 0 && (b->spell == SF_SPELL_EARTH_SPEARS || b->spell == SF_SPELL_SONIC_BLADE))
        game_extra_spark(g, e);
    if (died && kills) (*kills)++;
    /* An option object's own hit sound (record words 0x76 / 0x77, -1 = none: the hurt routine 0x459690
     * plays only 0x3d and 0x77) plays when its blow lands, and nothing else does. */
    game_effect_hit_sound(g, b, au);
    return died;
}

static int game_shot_roll(sf_game *g, const missile_t *b);

/* What an enemy's missile or spell does to the player; a spell's hit
 * carries its mark into the stagger. */
static int game_shot_on_player(sf_game *g, const missile_t *b) {
    g->hit_mark = b->spell >= 0 && !b->trap ? sf_spell_mark(b->spell) : b->mark;
    int dmg = game_shot_roll(g, b);
    g->hit_mark = SF_MARK_NONE;
    return dmg;
}

/* What the hurt routine (0x443cb0) leaves on the player's body whenever an attack passed its hit
 * roll (a miss never reaches it), shield or no shield, damage or none: the attack's words 0x22 and
 * 0x4a, then with word 0x48 set, 20 % of the time 21011 or 21012 on a random chart. */
static void game_player_sparks(sf_game *g, int32_t fx, int32_t fx2, int chart, int extra) {
    if (g->pshake == 0) g->pshake = 4; /* the tail of 0x443cb0 starts the 4 tick flinch shake (+0x1588) */
    if (fx > 0) game_body_fx(g, fx, chart, 1, g->px, g->py);
    if (fx2 > 0) game_body_fx(g, fx2, chart, 1, g->px, g->py);
    if (extra && (int)(sf_rng_next(&sf_crt) % 100u) < 20) {
        int ch = (int)(sf_rng_next(&sf_crt) % 8u);
        game_body_fx(g, 21011 + (int32_t)(sf_rng_next(&sf_crt) % 2u), ch, 1, g->px, g->py);
    }
}

/* Word 0x48 of the attack: among the spells only Earth Spears and Sonic Blade set it (0x43e000, 0x43e5e0). */
static int shot_extra_spark(const missile_t *b) {
    return b->extra_spark || b->spell == SF_SPELL_EARTH_SPEARS || b->spell == SF_SPELL_SONIC_BLADE;
}

static void game_shot_sparks(sf_game *g, const missile_t *b) {
    game_player_sparks(g, b->hit_fx, b->hit_fx2, b->hit_chart - 1, shot_extra_spark(b));
}

static int game_shot_roll(sf_game *g, const missile_t *b) {
    g->hit_fx = b->kind == MS_FX ? b->x : sf_missile_x(&b->m);
    g->hit_fy = b->kind == MS_FX ? b->y : sf_missile_y(&b->m);
    g->hit_magic = b->spell >= 0;
    if (b->trap) { /* physical defense; the engine's hit rate of 9999 is 98 % after the evasion */
        int32_t ps[4];
        game_player_stats(g, ps);
        if (!sf_combat_roll_hit(&sf_crt, 9999, ps[3])) {
            game_miss_fx(g, g->px, g->py, PLAYER_RECT);
            return 0;
        }
        sf_stagger_attack a;
        sf_stagger_attack_plain(&a);
        a.chance = b->trap_chance;
        a.time = b->trap_time;
        a.hold = b->trap_hold;
        int dmg = b->trap_fixed ? b->attack /* word 0x25: the attack power as it is */
                                : sf_combat_trap_hits_player(&g->ct, &sf_crt, b->attack, game_blow_def(g, ps[1]), g->eff[SF_PS_M_DEFENSE]);
        int hp = game_player_struck(g, dmg, 0, NULL, &a, 0);
        game_shot_sparks(g, b); /* the tail of 0x443cb0: after the wear and stagger rolls */
        return hp;
    }
    if (b->shooter < 0 || b->shooter >= MAX_ENEMIES) return 0;
    const enemy_t *e = &g->w->enemies[b->shooter];
    if (!e->has_es) return 0;
    int32_t ps[4];
    game_player_stats(g, ps);
    if (b->spell >= 0) { /* spells: magic hit, magic power, magic defense */
        if (!sf_combat_roll_hit(&sf_crt, b->hit, g->eff[SF_PS_M_EVASION])) {
            game_miss_fx(g, g->px, g->py, PLAYER_RECT);
            return 0;
        }
        const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
        sf_stagger_attack a;
        int elem = sf_combat_spell_stagger(tbd, b->spell, b->level, 0, &a);
        int elv = (elem >= 0 && elem < SF_ELEM_COUNT) ? g->aff[elem] : 0;
        int slot = sf_combat_spell_slot_player(elem, elv);
        if (slot != 0) sf_combat_spell_stagger(tbd, b->spell, b->level, slot, &a);
        int hp = game_player_struck(g, sf_combat_enemy_hits_player(&g->ct, &sf_crt, b->attack,
                                                                   g->eff[SF_PS_M_DEFENSE], game_elem_vs(g, e, 1)),
                                    0, NULL, &a, elv);
        game_shot_sparks(g, b);
        return hp;
    }
    /* A missile's blow is kind 0 like a melee one (only a spell's kind 3 is
     * magic): it is dodged with the physical evasion. */
    if (!sf_combat_roll_hit(&sf_crt, e->es.hit[b->slot], ps[3])) {
        game_miss_fx(g, g->px, g->py, PLAYER_RECT);
        return 0;
    }
    sf_stagger_attack a;
    sf_stagger_attack_plain(&a);
    if (b->slot >= 0 && b->slot < SF_ENEMY_NATTACKS) {
        a.chance = e->es.stagger_chance[b->slot];
        a.time = e->es.stagger_time[b->slot];
        a.hold = e->es.hold[b->slot] != 0;
    }
    int elv = game_elem_vs(g, e, 1);
    int hp = game_player_struck(g, sf_combat_enemy_hits_player(&g->ct, &sf_crt, e->es.attack[b->slot], game_blow_def(g, ps[1]), elv),
                                0, NULL, &a, elv);
    game_shot_sparks(g, b);
    return hp;
}

/* A player's bolt or volley arrow landing on one body: the weapon's blow, its sparks, the stagger. */
static void game_bolt_blow(sf_game *g, const missile_t *b, enemy_t *e, int32_t px, int32_t py, int *kills,
                           sf_audio *au) {
    double dx = (double)e->x - px, dy = (double)e->y - py;
    g->blow_chart = -1;
    /* a bolt that lands rolls no wear (0x459690 never touches the weapon): its one point goes at the shot (0x437fe0) */
    int dmg = game_hit_enemy_ex(g, e, 0);
    if (dmg <= 0) return; /* a miss: the hurt routine (0x459690) never runs */
    game_weapon_fx(g, e, b->hit_fx, b->hit_fx2);
    sf_stagger_attack a;
    player_blow_stagger(g, &a);
    int died = game_strike_dmg_ex(g, e, dmg, dx, dy, sqrt(dx * dx + dy * dy), &a, game_elem_vs(g, e, 0));
    if (b->blood) game_enemy_blood(g, e);
    game_extra_spark(g, e); /* before the death check in 0x459690: a killing blow rolls too */
    if (died && kills) (*kills)++;
    /* The bolt is a 0x42a300 object: its hit sound is clip 7 (record word 0x77), played when the blow lands. */
    game_effect_hit_sound(g, b, au);
}

/* An effect's one strike: every enemy (player's spell) or the player
 * (enemy's) within its reach. Returns the damage to the player. */
static int game_fx_strike(sf_game *g, const missile_t *f, int32_t px, int32_t py, int *kills,
                          sf_audio *au) {
    if (f->volley) { /* the option's box of -5..5 on its tick 10: the nearest body it overlaps (0x45e1e0) */
        enemy_t *best = NULL;
        int64_t bd = 0;
        int ord[MAX_ENEMIES];
        world_enemy_order(g->w, ord);
        for (int oi = 0; oi < MAX_ENEMIES; oi++) {
            const int k = ord[oi];
            enemy_t *e = &g->w->enemies[k];
            if (!e->active || e->state == ST_DEAD) continue;
            if (e->x + e->rect[2] < f->x + f->box[0] || e->x + e->rect[0] > f->x + f->box[2] ||
                e->y + e->rect[3] < f->y + f->box[1] || e->y + e->rect[1] > f->y + f->box[3])
                continue;
            int64_t d = (int64_t)sqrt((double)(((int64_t)e->x - f->x) * ((int64_t)e->x - f->x) +
                                                ((int64_t)e->y - f->y) * ((int64_t)e->y - f->y)));
            if (!best || d < bd) {
                best = e;
                bd = d;
            }
        }
        if (best) game_bolt_blow(g, f, best, px, py, kills, au);
        return 0;
    }
    int64_t r2 = (int64_t)f->half * f->half;
    if (!f->from_player) {
        /* An enemy's (or a trap's) effect strikes every body in reach: the
         * player and the companion. */
        const partner_t *pt = &g->partner;
        int dmg = 0, pa = partner_targetable(g);
        if (f->has_box) {
            if (player_targetable(g) && px + PLAYER_RECT[2] >= f->x + f->box[0] &&
                px + PLAYER_RECT[0] <= f->x + f->box[2] && py + PLAYER_RECT[3] >= f->y + f->box[1] &&
                py + PLAYER_RECT[1] <= f->y + f->box[3])
                dmg = game_shot_on_player(g, f);
            pa = pa && pt->x + SF_PT_RECT[2] >= f->x + f->box[0] && pt->x + SF_PT_RECT[0] <= f->x + f->box[2] &&
                 pt->y + SF_PT_RECT[3] >= f->y + f->box[1] && pt->y + SF_PT_RECT[1] <= f->y + f->box[3];
        } else {
            int64_t dx = (int64_t)px - f->x, dy = (int64_t)py - f->y;
            if (player_targetable(g) && dx * dx + dy * dy <= r2) dmg = game_shot_on_player(g, f);
            int64_t ax = (int64_t)pt->x - f->x, ay = (int64_t)pt->y - f->y;
            pa = pa && ax * ax + ay * ay <= r2;
        }
        if (pa) game_shot_on_partner(g, f, au);
        for (int who = WHO_REMOTE; g->net_mode && who < WHO_END; who++) {
            int32_t x, y;
            const int32_t *rc;
            if (!remote_body(g, who, &x, &y, &rc)) continue;
            int64_t dx = (int64_t)x - f->x, dy = (int64_t)y - f->y;
            if (f->has_box ? x + rc[2] >= f->x + f->box[0] && x + rc[0] <= f->x + f->box[2] &&
                                 y + rc[3] >= f->y + f->box[1] && y + rc[1] <= f->y + f->box[3]
                           : dx * dx + dy * dy <= r2)
                remote_shot(g, f, who, au);
        }
        return dmg;
    }
    int ord[MAX_ENEMIES];
    world_enemy_order(g->w, ord);
    for (int oi = 0; oi < MAX_ENEMIES; oi++) {
        const int k = ord[oi];
        enemy_t *e = &g->w->enemies[k];
        if (!e->active || e->state == ST_DEAD) continue;
        int64_t dx = (int64_t)e->x - f->x, dy = (int64_t)e->y - f->y;
        if (f->mine == 2) { /* a blast: every body its box touches, physical defense, never misses */
            if (e->x + e->rect[2] < f->x + f->box[0] || e->x + e->rect[0] > f->x + f->box[2] ||
                e->y + e->rect[3] < f->y + f->box[1] || e->y + e->rect[1] > f->y + f->box[3])
                continue;
            /* the order of the original's trace, per body: the hit roll (the record's rate 9999 against its evasion, 0x413e26),
             * the damage, the stagger, the extra spark roll (word 0x48) */
            if (e->has_es && !sf_combat_roll_hit(&sf_crt, 9999, e->es.evasion)) {
                game_miss_fx(g, e->x, e->y, e->rect);
                continue;
            }
            int dmg = !e->has_es ? f->attack
                    : sf_combat_player_hits_enemy(&g->ct, &sf_crt, f->attack, 0, e->es.defense, 0);
            double ddx = (double)e->x - g->px, ddy = (double)e->y - g->py;
            int mdied = game_strike_dmg(g, e, dmg, ddx, ddy, sqrt(ddx * ddx + ddy * ddy));
            game_extra_spark(g, e);
            game_effect_hit_sound(g, f, au);
            if (mdied && kills) (*kills)++;
            game_weapon_fx(g, e, f->hit_fx, 0); /* the blow landed: its sparks on the body */
            continue;
        }
        if (f->opt && f->has_box) { /* the engine's: every body its box overlaps */
            if (e->x + e->rect[2] >= f->x + f->box[0] && e->x + e->rect[0] <= f->x + f->box[2] &&
                e->y + e->rect[3] >= f->y + f->box[1] && e->y + e->rect[1] <= f->y + f->box[3])
                game_spell_on_enemy(g, e, f, kills, au);
            continue;
        }
        if (dx * dx + dy * dy <= r2) game_spell_on_enemy(g, e, f, kills, au);
    }
    return 0;
}

/* A homing shot (the option tick's mode 1) turns toward its target by up
 * to 20 degrees a tick, while the target is not yet behind it on both axes
 * (seen from where it started); then it flies straight on for good. */
static void game_shot_home(sf_game *g, missile_t *b) {
    if (b->home_deg <= 0) return;
    const enemy_t *t = b->home - 1 < MAX_ENEMIES ? &g->w->enemies[b->home - 1] : NULL;
    int32_t cx = sf_missile_x(&b->m), cy = sf_missile_y(&b->m);
    if (!t || !t->active || t->state == ST_DEAD ||
        !(((b->home_x0 - t->x > 0) != (t->x - cx > 0)) || ((b->home_y0 - t->y > 0) != (t->y - cy > 0)))) {
        b->home = 0;
        return;
    }
    const double tau = 6.283184;
    const double rate = (double)b->home_deg * 0.01745328888888889;
    double want = atan2(-(double)(t->y - cy), (double)(t->x - cx));
    double d = fmod(want - b->ang, tau);
    if (d < 0.0) d += tau;
    if (d <= rate || d >= tau - rate) b->ang = want;
    else if (d <= tau / 2) b->ang += rate;
    else b->ang -= rate;
    double c = cos(b->ang), sn = -sin(b->ang);
    b->m.vx = (int64_t)llround(c * b->m.speed * 1000.0);
    b->m.vy = (int64_t)llround(sn * b->m.speed * 1000.0);
    b->m.dir = sf_world_dir8((int32_t)lround(c * 1000.0), (int32_t)lround(sn * 1000.0));
}

/* The option tick's "nearest" (0x45e1e0 with 0x414310): the distance truncated to a whole number,
 * kept only when strictly smaller, so two bodies less than a unit apart in range tie. */
static int64_t opt_near_dist(int64_t dx, int64_t dy) {
    return (int64_t)sqrt((double)(dx * dx + dy * dy));
}

/* Sets a shot up as the engine's option object flies (0x45e1e0): it stands on (sx, sy) on its first tick and
 * on tick n at start + heading x speed x n (truncated), heading `ang` radians, (cos, -sin); `life` ticks, -1 =
 * until a wall or a body. */
static void shot_fly(missile_t *b, int32_t sx, int32_t sy, double ang, int32_t speed, int life) {
    b->ang = ang;
    b->sh_speed = speed;
    b->sh_x0 = sx;
    b->sh_y0 = sy;
    b->sh_age = 0;
    b->sh_life = life;
    b->sh_incr = 0;
}

/* The solid scenery (class 0, +0xf8 == 0: a stateful object whose EXST is on and whose judgement box is
 * real) that the option object's box of -half..half at (x, y) touches and that stands nearest. Both
 * player shots (target flags 0x14) and enemy shots (0x13) carry the bit 0x10, so in the engine's touch
 * list (0x45e1e0) such an object competes with the bodies for the "nearest" one: when it is the
 * nearest, the shot hits it (no clip: the solid clip pair +0x2b0 is -1 in every creator) and no body.
 * Returns 1 and the truncated distance (0x414310) of the nearest, else 0. */
static int scenery_nearest(const sf_game *g, int32_t x, int32_t y, int half, int64_t *dist) {
    int found = 0;
    for (int i = 0; i < MAX_SOBJS; i++) {
        const sobj_t *so = &g->w->sobjs[i];
        if (!so->active || !so->solid || so->pass_shots || so->rect[2] <= so->rect[0] || so->rect[3] <= so->rect[1]) continue;
        if (x + half < so->x + so->rect[0] || x - half > so->x + so->rect[2] ||
            y + half < so->y + so->rect[1] || y - half > so->y + so->rect[3])
            continue;
        int64_t d = opt_near_dist((int64_t)so->x - x, (int64_t)so->y - y);
        if (!found || d < *dist) *dist = d;
        found = 1;
    }
    return found;
}

/* What an option shot (spells 12, 15, 21) does on the tick it stands at
 * (x, y), as the engine's tick 0x45e1e0: the bodies its box overlaps are
 * struck, all of them (hit_all) or only the nearest; with `pierce` each
 * body once and it flies on, else it ends on that tick. Adds the damage
 * to the player to *hurt; returns 1 if it ends here. */
static int game_opt_shot_hits(sf_game *g, missile_t *b, int32_t x, int32_t y, int32_t px, int32_t py,
                              int *kills, sf_audio *au, int *hurt) {
    if (!b->from_player) {
        /* The bodies the box overlaps: the player and the companion (the
         * engine's mask 0x13 names both). Nearest only, or all if it strikes
         * every body. */
        int pl = player_targetable(g) && !(b->pierce && b->struck_player) &&
                 !(x + b->half < px + PLAYER_RECT[0] || x - b->half > px + PLAYER_RECT[2] ||
                   y + b->half < py + PLAYER_RECT[1] || y - b->half > py + PLAYER_RECT[3]);
        const partner_t *pt = &g->partner;
        int pa = partner_targetable(g) && !(b->pierce && b->struck_partner) &&
                 !(x + b->half < pt->x + SF_PT_RECT[0] || x - b->half > pt->x + SF_PT_RECT[2] ||
                   y + b->half < pt->y + SF_PT_RECT[1] || y - b->half > pt->y + SF_PT_RECT[3]);
        if (pl && pa && !b->hit_all) {
            int64_t dp = opt_near_dist(px - x, py - y);
            int64_t da = opt_near_dist(pt->x - x, pt->y - y);
            if (da < dp) pl = 0;
            else pa = 0;
        }
        if (!b->hit_all && (pl || pa)) { /* a solid scenery object nearer than the body takes the shot */
            int64_t sd, bd = pl ? opt_near_dist(px - x, py - y) : opt_near_dist(pt->x - x, pt->y - y);
            if (scenery_nearest(g, x, y, b->half, &sd) && sd < bd) pl = pa = 0;
        }
        int64_t rd = 0;
        int rw = remote_in_box(g, x - b->half, y - b->half, x + b->half, y + b->half, x, y, &rd);
        if (rw && b->pierce && (b->struck_remote >> rw & 1)) rw = 0;
        if (rw && !b->hit_all) { /* the nearest of all the bodies and the solid scenery */
            int64_t sd;
            if (pl && opt_near_dist(px - x, py - y) <= rd) rw = 0;
            else if (pa && opt_near_dist(pt->x - x, pt->y - y) <= rd) rw = 0;
            else if (scenery_nearest(g, x, y, b->half, &sd) && sd < rd) rw = 0;
            if (rw) pl = pa = 0;
        }
        if (rw) {
            remote_shot(g, b, rw, au);
            b->struck_remote |= 1 << rw;
        }
        if (!pl && !pa && !rw) return 0;
        if (pl) {
            int dmg = game_shot_on_player(g, b);
            *hurt += dmg;
            if (dmg) game_effect_hit_sound(g, b, au);
            b->struck_player = 1;
        }
        if (pa) {
            game_shot_on_partner(g, b, au);
            b->struck_partner = 1;
        }
        return !b->pierce;
    }
    int near = -1, any = 0;
    int64_t nd = 0;
    int ord[MAX_ENEMIES];
    world_enemy_order(g->w, ord);
    for (int oi = 0; oi < MAX_ENEMIES; oi++) {
        const int k = ord[oi];
        enemy_t *e = &g->w->enemies[k];
        if (!e->active || e->state == ST_DEAD) continue;
        if (b->pierce && (STRUCK_GET(b, k))) continue;
        if (x + b->half < e->x + e->rect[0] || x - b->half > e->x + e->rect[2] ||
            y + b->half < e->y + e->rect[1] || y - b->half > e->y + e->rect[3])
            continue;
        any = 1;
        if (b->hit_all) {
            if (b->pierce) STRUCK_SET(b, k);
            game_spell_on_enemy(g, e, b, kills, au);
            continue;
        }
        int64_t dd = opt_near_dist((int64_t)e->x - x, (int64_t)e->y - y);
        if (near < 0 || dd < nd) {
            near = k;
            nd = dd;
        }
    }
    if (near >= 0 && !b->hit_all) { /* solid scenery competes in the nearest choice (0x45e1e0) */
        int64_t sd;
        if (scenery_nearest(g, x, y, b->half, &sd) && sd < nd) near = -1;
    }
    if (near >= 0) {
        if (b->pierce) STRUCK_SET(b, near);
        game_spell_on_enemy(g, &g->w->enemies[near], b, kills, au);
    }
    return any && !b->pierce;
}

/* One 33 ms tick of everything in flight or playing. Bolts and spell
 * missiles stop at walls and at the first body they touch; effects strike
 * once. Returns the damage dealt to the player; *kills counts the enemies
 * killed. */
static void game_mine_tail_one(sf_game *g, minerun_t *r);
static void run_step(sf_game *g, spellrun_t *r);

/* The player's own upkeep of a tick: the mine timer, the buffs without MP, the regeneration and
 * drain every third tick, the camera shake. */
void game_tick_begin(sf_game *g) {
    g->hp_unapplied = 0;
    if (g->mine_cooldown > 0) g->mine_cooldown--;
    if (g->eff[SF_PS_MP] <= 0 && (g->buff_moon || g->buff_berserk || g->buff_eshield || g->buff_mshield ||
                                  g->buff_counter))
        game_buffs_dry(g); /* nothing stays on without MP */
    /* Equipment % HP/MP regen, special items 98000003/98000004 (+5% each),
     * and Moon/Berserker MP drain: every 3rd tick with fractional accumulators. */
    if (++g->drain_tick % 3 == 0) {
        int32_t hp_pct = 0, mp_pct = 0;
        sf_pstat_regen_pct(g->eq, &hp_pct, &mp_pct);
        if (game_find_special(g, SF_HP_REGEN_ITEM_ID) >= 0) hp_pct += 5;
        if (game_find_special(g, SF_MP_REGEN_ITEM_ID) >= 0) mp_pct += 5;
        if (g->buff_moon) mp_pct += spell_tbl(g, 200, 0, g->buff_moon);
        if (g->buff_berserk) mp_pct += spell_tbl(g, 201, 0, g->buff_berserk);
        if (g->php && *g->php > 0) {
            int32_t hmax = g->php_max ? *g->php_max : g->eff[SF_PS_HP_MAX];
            *g->php = (int)sf_pstat_regen_step(*g->php, hmax, hp_pct, &g->hp_regen_acc, 1);
            g->eff[SF_PS_HP] = *g->php;
        }
        int moon = g->buff_moon;
        g->eff[SF_PS_MP] = sf_pstat_regen_step(g->eff[SF_PS_MP], g->eff[SF_PS_MP_MAX],
                                               mp_pct, &g->mp_drain_acc, 0);
        if (g->eff[SF_PS_MP] <= 0 &&
            (g->buff_moon || g->buff_berserk || g->buff_eshield || g->buff_mshield || g->buff_counter)) {
            game_buffs_dry(g);
            if (moon && !g->buff_moon && g->partner.active) partner_stats(g);
        }
    }
    g->shake_x = g->shake_y = 0;
    if (g->shake_t >= 0 && g->shake_t < g->shake_dur &&
        (!g->w->has_mct || g->shake_map == (int32_t)strtol(g->w->scenario_id, NULL, 10))) {
        int v = (g->shake_t & 1) ? g->shake_amp : 0;
        if (g->shake_axis == 0) g->shake_y = v;
        else g->shake_x = v;
        if (++g->shake_t >= g->shake_dur) g->shake_t = -1;
    } else {
        g->shake_t = -1;
    }
}

/* The objects' part of a tick (0x429ce0): every option object and missile once, in the order made
 * (the list is sorted by object number, 40000000+ counting up), not the order of the slots, which are
 * reused; one made during the pass comes last and is ticked in it. Returns the damage dealt to the
 * player. The effects (the spell objects, the mines' tails, the miss texts) come after, in
 * game_tick_effects. */
int game_tick_objects(sf_game *g, int32_t px, int32_t py, int *kills, sf_audio *au) {
    sf_game *const g0 = g;
    const int32_t px0 = px, py0 = py;
    int hurt = 0;
    for (int i = 0; i < MAX_MISSILES; i++) g->w->missiles[i].drawn = 0;
    for (uint32_t last = 0;;) {
        missile_t *b = NULL;
        if (g0->w->maker) { g = game_turn(g0, 0); px = px0; py = py0; }
        for (int i = 0; i < MAX_MISSILES; i++) {
            missile_t *c = &g->w->missiles[i];
            if (missile_live(c) && c->serial > last && (!b || c->serial < b->serial)) b = c;
        }
        if (!b) break;
        last = b->serial;
        if (b->miss) continue; /* an effect: ticked with the others */
        if (b->born_in_pass) { b->born_in_pass = 0; continue; }
        /* a picture only (sparks, blood, flashes, blasts): asked for in this tick, made in its effects pass */
        if (b->kind == MS_FX && b->strike_in < 0 && !b->mine && !b->volley && !b->chill && b->born == g->w->obj_tick) continue;
        if (b->owner) { /* another human's */
            if (!(g = game_turn(g0, b->owner))) { g = g0; b->life = b->m.active = 0; continue; }
            px = g->px; py = g->py;
        }
        b->drawn = 1;
        b->draw_t = b->anim_t;
        b->anim_t += (float)(b->cadence_pm > 0 ? b->cadence_pm : 1000) / 1000.0f;
        if (b->kind == MS_FX && b->mine == 1) { /* the mine's child (0x42bd40 and the option tick) */
            int age = b->mine_age++;
            if (b->mine_gone) { /* the mine sees its child gone: the blast */
                int32_t x = b->x, y = b->y, attack = b->attack;
                b->life = 0;
                if (g->net_mode) pnet_mine(g, 0x2d, b->mine_serial, x, y);
                game_mine_blast(g, x, y, attack, au);
                continue;
            }
            if (sf_mine_beeps(age) && au) { /* the armed mine's beep */
                audio_why(au, "armed mine beeps");
                audio_play_sfx_at(au, 0x36, 1.0f, g->px, g->py, b->x, b->y, 0);
            }
            /* The child: once its strike window opens, a body in its box ends it. The engine's child is
             * made by the mine's own tick (the effect pass, after the object pass), so its first tick is
             * one frame after the mine's s = 0: its age is `age - 1` here; the mine sees it gone in the
             * effect pass of the very frame it touched (0x429ce0 frees a finished object at once), so
             * the blast is on that frame. */
            int touched = 0;
            for (int k = 0; k < MAX_ENEMIES && age > 0 && sf_mine_can_strike(age - 1) && !touched; k++) {
                const enemy_t *e = &g->w->enemies[k];
                if (!e->active || e->state == ST_DEAD) continue;
                touched = e->x + e->rect[2] >= b->x - SF_MINE_TRIGGER && e->x + e->rect[0] <= b->x + SF_MINE_TRIGGER &&
                          e->y + e->rect[3] >= b->y - SF_MINE_TRIGGER && e->y + e->rect[1] <= b->y + SF_MINE_TRIGGER;
            }
            if (g->home) continue; /* another human's: it waits for his word (0x2d) */
            if (touched) {
                int32_t x = b->x, y = b->y, attack = b->attack;
                b->life = 0;
                if (g->net_mode) pnet_mine(g, 0x2d, b->mine_serial, x, y);
                game_mine_blast(g, x, y, attack, au);
            } else if (age + 1 >= SF_MINE_LIFE) {
                b->mine_gone = 1;
            }
            continue;
        }
        if (b->kind == MS_FX) {
            /* 0x45e1e0, in the engine's order: the point the line reaches this tick is worked out
             * first (start + heading x speed x n, n counting from 0), the strike is tested from where
             * the object stands (the box at its old spot), then it moves, then a following object
             * takes its target's spot. */
            int32_t nx = b->x, ny = b->y;
            if (b->fx_speed) {
                int32_t d = b->fx_speed * b->fx_n++;
                nx = b->fx_x0 + (int32_t)(cos(b->fx_ang) * d);
                ny = b->fx_y0 - (int32_t)(sin(b->fx_ang) * d);
            }
            if (b->strike_in > 0) {
                b->strike_in--;
            } else if (b->strike_in == 0) { /* once, or the first tick it touches */
                g->partner_struck = 0;
                int d = game_fx_strike(g, b, px, py, kills, au);
                hurt += d;
                if (b->strike_for-- <= 0) b->strike_in = -1; /* a jet (0x42a300 kind 2: strike all, +0x1e8 0, pierce 0) hits on every tick of its 5..30 window */
                if (d > 0) game_effect_hit_sound(g, b, au);
            }
            if (b->fx_speed) { /* flies on a line */
                if (b->fx_free) {
                    b->x = nx;
                    b->y = ny;
                } else {
                    /* the swept mover (0x414990, walls only, mode 1) from where it stands to the point
                     * its line has reached; it stops before a wall and tries again from there next
                     * tick, so it creeps along the wall as its target runs on. */
                    static const int32_t box[4] = { -1, -1, 1, 1 };
                    const int32_t from[2] = { b->x, b->y }, to[2] = { nx, ny };
                    int32_t out[2];
                    sf_nav_move_swept(&g->w->nav, from, box, to, 1, NULL, 0, 1, out);
                    b->x = out[0];
                    b->y = out[1];
                }
            }
            if (b->follow == 1) {
                b->x = px;
                b->y = py;
            } else if (b->follow == FOLLOW_PARTNER) {
                b->x = g->partner.x;
                b->y = g->partner.y;
            } else if (b->follow >= 2 && b->follow - 2 < MAX_ENEMIES) {
                const enemy_t *t = &g->w->enemies[b->follow - 2];
                if (t->active && t->state != ST_DEAD) {
                    b->x = t->x;
                    b->y = t->y;
                }
            }
            if (--b->life <= 0 && b->end_asset > 0) {
                missile_t *e = world_new_fx(g->w, b->end_asset - 1, b->x, b->y);
                if (e) e->follow = b->follow;
            }
            continue;
        }
        /* 0x45e1e0, in the engine's order: the point the line reaches this tick is worked out first (a homing
         * shot turns and steps from where it stands), the strike is tested with the box at the object's old
         * spot, the object then moves (swept, walls only) to that point, and the life is counted. */
        if (b->sh_age == 0 && (b->home || b->home_mode)) b->sh_incr = 1;
        if (b->home) game_shot_home(g, b);
        const int32_t x = sf_missile_x(&b->m), y = sf_missile_y(&b->m);
        int32_t nx, ny;
        if (b->sh_incr) {
            nx = x + (int32_t)(cos(b->ang) * b->sh_speed);
            ny = y - (int32_t)(sin(b->ang) * b->sh_speed);
        } else {
            int32_t d = b->sh_speed * b->sh_age;
            nx = b->sh_x0 + (int32_t)(cos(b->ang) * d);
            ny = b->sh_y0 - (int32_t)(sin(b->ang) * d);
        }
        int landed = 0;
        int on_body = 0;
        const int32_t box[4] = { -b->half, -b->half, b->half, b->half };
        if (b->opt) {
            landed = on_body = game_opt_shot_hits(g, b, x, y, px, py, kills, au, &hurt);
        } else if (b->from_player) {
            /* the bodies the box overlaps, the nearest one struck (a piercing bolt each once, and it flies on) */
            int near = -1;
            int64_t nd = 0;
            int ord[MAX_ENEMIES];
            world_enemy_order(g->w, ord);
            for (int oi = 0; oi < MAX_ENEMIES; oi++) {
                const int k = ord[oi];
                const enemy_t *e = &g->w->enemies[k];
                if (!e->active || e->state == ST_DEAD) continue;
                if (b->pierce && b->spell < 0 && (STRUCK_GET(b, k))) continue;
                if (x < e->x + e->rect[0] + box[0] || x > e->x + e->rect[2] + box[2] ||
                    y < e->y + e->rect[1] + box[1] || y > e->y + e->rect[3] + box[3])
                    continue;
                int64_t dd = opt_near_dist((int64_t)e->x - x, (int64_t)e->y - y);
                if (near < 0 || dd < nd) {
                    near = k;
                    nd = dd;
                }
            }
            if (near >= 0) { /* solid scenery competes in the nearest choice (0x45e1e0) */
                int64_t sd;
                if (scenery_nearest(g, x, y, b->half, &sd) && sd < nd) near = -1;
            }
            if (near >= 0) {
                enemy_t *e = &g->w->enemies[near];
                landed = on_body = 1;
                if (b->spell >= 0) {
                    game_spell_on_enemy(g, e, b, kills, au);
                } else {
                    if (b->pierce) {
                        STRUCK_SET(b, near);
                        landed = on_body = 0;
                    }
                    game_bolt_blow(g, b, e, px, py, kills, au);
                }
            }
        } else {
            /* The player or the companion, whichever the box overlaps and
             * stands nearer (the engine lists both and takes the nearest). */
            const partner_t *pt = &g->partner;
            int pl = player_targetable(g) &&
                     !(x + b->half < px + PLAYER_RECT[0] || x - b->half > px + PLAYER_RECT[2] ||
                       y + b->half < py + PLAYER_RECT[1] || y - b->half > py + PLAYER_RECT[3]);
            int pa = partner_targetable(g) &&
                     !(x + b->half < pt->x + SF_PT_RECT[0] || x - b->half > pt->x + SF_PT_RECT[2] ||
                       y + b->half < pt->y + SF_PT_RECT[1] || y - b->half > pt->y + SF_PT_RECT[3]);
            if (pl && pa) {
                int64_t dp = opt_near_dist(px - x, py - y);
                int64_t da = opt_near_dist(pt->x - x, pt->y - y);
                if (da < dp) pl = 0;
                else pa = 0;
            }
            if (pl || pa) { /* a solid scenery object nearer than the body takes the shot */
                int64_t sd, bd = pl ? opt_near_dist(px - x, py - y) : opt_near_dist(pt->x - x, pt->y - y);
                if (scenery_nearest(g, x, y, b->half, &sd) && sd < bd) pl = pa = 0;
            }
            int64_t rd = 0;
            int rw = remote_in_box(g, x - b->half, y - b->half, x + b->half, y + b->half, x, y, &rd);
            if (rw) {
                int64_t sd;
                if (pl && opt_near_dist(px - x, py - y) <= rd) rw = 0;
                else if (pa && opt_near_dist(pt->x - x, pt->y - y) <= rd) rw = 0;
                else if (scenery_nearest(g, x, y, b->half, &sd) && sd < rd) rw = 0;
            }
            if (rw) {
                landed = on_body = 1;
                remote_shot(g, b, rw, au);
            } else if (pl) {
                landed = on_body = 1;
                int dmg = game_shot_on_player(g, b);
                hurt += dmg;
                if (dmg) game_effect_hit_sound(g, b, au); /* the shot's own clip (7), as on the companion */
            } else if (pa) {
                landed = on_body = 1;
                game_shot_on_partner(g, b, au);
            }
        }
        /* walls (+0x40, +0x44): a shot that ends on walls finishes when it is blocked where it stands or when
         * the swept move to its point is cut short; it moves all the same. */
        {
            const int32_t from[2] = { x, y }, to[2] = { nx, ny };
            int32_t out[2];
            if (!sf_nav_area_free(&g->w->nav, from, box, 1, NULL, 0, 1)) landed = 1;
            if (sf_nav_move_swept(&g->w->nav, from, box, to, 1, NULL, 0, 1, out)) landed = 1;
            b->m.x = (int64_t)out[0] * 1000;
            b->m.y = (int64_t)out[1] * 1000;
        }
        b->sh_age++;
        if (b->sh_life != -1 && b->sh_age >= b->sh_life) b->m.active = 0;
        if (landed) {
            b->m.active = 0;
            /* On a body the hit effect plays instead when it is the same art
             * (Fire Ball's 10000011 is effect 20000). */
            int32_t hf = on_body && b->hit_fx ? effect_folder(b->hit_fx) : 0;
            if (b->impact_asset >= 0 && !(hf && get_opt_asset(g->w, g->gamedir, hf) == b->impact_asset))
                world_new_fx(g->w, b->impact_asset, sf_missile_x(&b->m), sf_missile_y(&b->m));
        }
    }
    return hurt;
}

/* Effect 9000 (0x42b9e0): a wait of rand % 15 ticks, then the arrow stands 1000 up and 1000 right of its
 * target (the speed's tenth as a height, a quarter as a distance), falls 400 and 100 a tick for ten ticks
 * onto the target's spot + 1, strikes on its tick 10 (the object's window) and is gone at tick 11. A
 * target that has gone at the start ends the effect; one that goes later leaves the arrow sliding on. */
static void game_volley_tick(sf_game *g, missile_t *b) {
    if (b->vol_wait == -2) b->vol_wait = (int)(sf_rng_next(&sf_crt) % 15u);
    if (b->vol_wait >= 0 && b->vol_wait == b->vol_t) {
        b->vol_wait = -1;
        b->vol_go = 1;
        b->vol_t = 0;
    }
    if (!b->vol_go) {
        b->vol_t++;
        return;
    }
    const enemy_t *e = b->vol_target >= 0 && b->vol_target < MAX_ENEMIES ? &g->w->enemies[b->vol_target] : NULL;
    int found = e && e->active;
    int sp = b->vol_speed;
    if (b->vol_t == 0) {
        if (!found) {
            b->life = 0;
            return;
        }
        int h = sp * 10;
        b->x = e->x + h / 4 + 1;
        b->y = e->y - h / 4 + 1;
        b->height = h;
        b->asset = b->vol_asset;
        b->strike_in = 10;
        b->vol_t = 1;
        return;
    }
    if (b->vol_t > 10) {
        b->life = 0;
        return;
    }
    b->height -= sp;
    if (b->height < 0) b->height = 0;
    if (found) {
        b->x = e->x + (10 - b->vol_t) * sp / 4 + 1;
        b->y = e->y - (10 - b->vol_t) * sp / 4 + 1;
    } else {
        b->x -= sp / 4;
        b->y += sp / 4;
    }
    b->vol_t++;
}

/* The effects' part of a tick (0x42fd60): the effect list, newest first (every new effect is put
 * at the head, 0x42fbb0), so the spell objects, the blasted mines and the miss texts run in
 * the opposite order to their making. One made during this pass starts at the next tick. */
void (*g_effect_trace)(uint32_t serial); /* test hook: told each effect the pass visits */
void game_tick_effects(sf_game *g) {
    enum { MAXE = MAX_RUNS + MAX_MINE_RUNS + MAX_MISSILES };
    struct eff_ent { uint32_t serial; int kind, idx; } e[MAXE];
    int n = 0;
    sf_world *w = g->w;
    for (int i = 0; i < MAX_RUNS; i++)
        if (w->runs[i].active) { e[n].serial = w->runs[i].eff_serial; e[n].kind = 0; e[n++].idx = i; }
    for (int i = 0; i < MAX_MINE_RUNS; i++)
        if (w->mruns[i].active) { e[n].serial = w->mruns[i].eff_serial; e[n].kind = 1; e[n++].idx = i; }
    for (int i = 0; i < MAX_MISSILES; i++)
        if (missile_live(&w->missiles[i]) && (w->missiles[i].miss || w->missiles[i].volley || w->missiles[i].chill)) {
            e[n].serial = w->missiles[i].eff_serial;
            e[n].kind = 2;
            e[n++].idx = i;
        }
    for (int i = 1; i < n; i++) { /* insertion sort, newest (largest serial) first */
        struct eff_ent k = e[i];
        int j = i - 1;
        while (j >= 0 && e[j].serial < k.serial) { e[j + 1] = e[j]; j--; }
        e[j + 1] = k;
    }
    sf_game *const g0 = g;
    w->in_effects = 1;
    for (int i = 0; i < n; i++) {
        const int owner = e[i].kind == 0 ? w->runs[e[i].idx].owner : e[i].kind == 1 ? w->mruns[e[i].idx].owner : w->missiles[e[i].idx].owner;
        if (owner || w->maker) {
            g = game_turn(g0, owner);
            if (!g) { /* he left the map: his effects go with him (0x42fef0) */
                if (e[i].kind == 0) w->runs[e[i].idx].active = 0;
                else if (e[i].kind == 1) w->mruns[e[i].idx].active = 0;
                else w->missiles[e[i].idx].life = 0;
                continue;
            }
        }
        if (g_effect_trace) g_effect_trace(e[i].serial);
        if (e[i].kind == 0) {
            if (w->runs[e[i].idx].active) run_step(g, &w->runs[e[i].idx]);
        } else if (e[i].kind == 1) {
            game_mine_tail_one(g, &w->mruns[e[i].idx]);
        } else if (missile_live(&w->missiles[e[i].idx])) {
            if (w->missiles[e[i].idx].chill) game_chill_tick(g, &w->missiles[e[i].idx]);
            else if (w->missiles[e[i].idx].volley) game_volley_tick(g, &w->missiles[e[i].idx]);
            else game_miss_tick(&w->missiles[e[i].idx]);
        }
    }
    if (w->maker) game_turn(g0, 0);
    w->in_effects = 0;
    w->obj_tick++;
}

int game_missiles_tick(sf_game *g, int32_t px, int32_t py, int *kills, sf_audio *au) {
    game_tick_begin(g);
    int hurt = game_tick_objects(g, px, py, kills, au);
    game_tick_effects(g);
    return hurt;
}

/* ---- mines ---- */

static int mine_rnd(void *ctx) { return sf_rng_next((sf_rng *)ctx); }

/* The blast (0x42bd40): OPTION 1001 over a 1200-wide square for one tick,
 * the mine's clip 0x1d, and the mine object, which carries on (its tail,
 * src/core/mine.c) throwing debris. The blast's body sparks are one of
 * effects 21000..21003, rolled now. */
static void game_mine_blast(sf_game *g, int32_t x, int32_t y, int32_t attack, sf_audio *au) {
    int asset = get_opt_asset(g->w, g->gamedir, 1001);
    missile_t *f = world_new_fx(g->w, asset, x, y);
    if (f) {
        f->from_player = 1;
        f->mine = 2;
        f->hit_sfx = 6; /* the blast's record word 0x77 (0x42bd40): clip 6 when it hurts a body */
        f->born_in_pass = 1; /* made in the effects pass of the tick the child went: it strikes on the next one */
        f->attack = attack;
        f->has_box = 1;
        f->box[0] = f->box[1] = -SF_MINE_BLAST;
        f->box[2] = f->box[3] = SF_MINE_BLAST;
        fx_half(f, SF_MINE_BLAST);
        f->strike_in = 0;
        f->hit_fx = 21000 + (int32_t)(sf_rng_next(&sf_crt) % 4);
    }
    for (int i = 0; i < MAX_MINE_RUNS; i++) {
        minerun_t *r = &g->w->mruns[i];
        if (r->active) continue;
        memset(r, 0, sizeof *r);
        r->active = 1;
        r->owner = g->w->maker;
        r->eff_serial = ++g->w->effect_serial;
        r->wait = 1;
        sf_mine_tail_init(&r->tail, x, y);
        for (int k = 0; k < 2 * SF_MINE_CHUNKS; k++) r->slot[k] = -1;
        break;
    }
    if (au) { /* the blast's own sound, clip 0x1d (0x42bd40) */
        audio_why(au, "mine blast");
        audio_play_sfx_at(au, 0x1d, 1.0f, g->px, g->py, x, y, 0);
    }
}

/* One tick of a blasted mine's tail: debris on the ground and the four chunks thrown into the
 * air, whose heights it steers while they live. */
static void game_mine_tail_one(sf_game *g, minerun_t *r) {
    if (!r->active) return;
    if (r->wait) { /* the record the touch frame's effect pass makes is ticked from the next frame (read from the original's draws: first debris 12 frames on) */
        r->wait = 0;
        return;
    }
    sf_mine_spawn sp[SF_MINE_MAX_SPAWN];
    int n = 0;
    const sf_mine_tail was = r->tail;
    if (!sf_mine_tail_tick(&r->tail, mine_rnd, &sf_crt, sp, &n)) r->active = 0;
    int fresh[2 * SF_MINE_CHUNKS] = { 0 };
    for (int k = 0; k < n; k++) {
        int asset = get_opt_asset(g->w, g->gamedir, sp[k].effect);
        missile_t *f = asset >= 0 ? world_new_fx(g->w, asset, sp[k].x, sp[k].y) : NULL;
        if (!f) continue;
        if (sp[k].life > 0) f->life = sp[k].life;
        if (sp[k].effect == 1004) fx_box(f, -3, -3, -2, -2); /* a chunk's trail (0x3ec) */
        else fx_half(f, 1);
        if (sp[k].speed) {
            f->fx_speed = sp[k].speed;
            f->fx_ang = sp[k].heading;
            f->fx_x0 = sp[k].x;
            f->fx_y0 = sp[k].y;
        }
        if (sp[k].chunk >= 0) {
            r->slot[sp[k].chunk] = (int)(f - g->w->missiles);
            r->serial[sp[k].chunk] = f->serial;
            fresh[sp[k].chunk] = 1;
        }
    }
    for (int k = 0; k < 2 * SF_MINE_CHUNKS; k++) {
        if (r->slot[k] < 0) continue;
        missile_t *f = &g->w->missiles[r->slot[k]];
        if (!missile_live(f) || f->serial != r->serial[k]) continue;
        /* the objects were put on the screen earlier in the tick (their own pass), so the height set now is the next picture's */
        const sf_mine_tail *t = fresh[k] ? &r->tail : &was;
        f->height = k < SF_MINE_CHUNKS ? t->height[k] : t->trail[k - SF_MINE_CHUNKS];
    }
}

/* Lays one of the carried mines at the player's feet (the bar's MINE button
 * or the mine key): one mine spent, 10 ticks before the next. Returns 1 if
 * laid. */
int game_lay_mine(sf_game *g) {
    if (g->ps.mines <= 0 || g->mine_cooldown > 0) return 0;
    int asset = get_opt_asset(g->w, g->gamedir, 1000);
    missile_t *m = world_new_fx(g->w, asset, g->px, g->py);
    if (!m) return 0;
    m->mine = 1;
    m->from_player = 1;
    m->life = SF_MINE_LIFE + 1; /* alive until the mine's own clock ends it */
    m->attack = sf_pstat_mine_power(g->eff, g->items->has_tbd ? &g->items->tbd : NULL);
    m->mine_serial = g->mine_serial++;
    if (g->net_mode) pnet_mine(g, 0x2c, m->mine_serial, g->px, g->py);
    g->ps.mines--;
    g->mine_cooldown = 10;
    return 1;
}

/* Another human's mine (info 0x10, 0x2c): it lies and beeps, but only his word 0x2d makes it blow. */
void game_actor_mine(sf_game *a, int serial, int32_t x, int32_t y, int age) {
    for (int i = 0; i < MAX_MISSILES; i++) {
        const missile_t *b = &a->w->missiles[i];
        if (missile_live(b) && b->mine == 1 && b->owner == a->actor && b->mine_serial == serial) return;
    }
    game_turn(a->home, a->actor);
    missile_t *m = world_new_fx(a->w, get_opt_asset(a->w, a->gamedir, 1000), x, y);
    game_turn(a->home, 0);
    if (!m) return;
    m->mine = 1;
    m->mine_age = age;
    m->mine_serial = serial;
    m->from_player = 1;
    m->life = SF_MINE_LIFE + 1;
    m->attack = sf_pstat_mine_power(a->eff, a->items->has_tbd ? &a->items->tbd : NULL);
}
void game_actor_mine_blast(sf_game *a, int serial) {
    for (int i = 0; i < MAX_MISSILES; i++) {
        missile_t *b = &a->w->missiles[i];
        if (!missile_live(b) || b->mine != 1 || b->owner != a->actor || b->mine_serial != serial) continue;
        b->life = 0;
        game_turn(a->home, a->actor);
        game_mine_blast(a, b->x, b->y, b->attack, a->au);
        game_turn(a->home, 0);
        return;
    }
}

/* ---- scenario effects and traps ---- */

/* The OPTION folder an effect id (20000+) plays, as the engine's switch
 * maps them; 0 for ids it handles some other way. */
static int32_t effect_folder(int32_t id) {
    static const int32_t map[][2] = {
        { 20000, 10000011 }, { 20001, 10000001 }, { 20005, 11000003 }, { 20006, 11000004 },
        { 20007, 11000005 }, { 20008, 11000006 }, { 20009, 11000007 }, { 20010, 11000008 },
        { 20011, 11000010 }, { 20014, 11000013 }, { 20015, 11000014 }, { 20016, 11000015 },
        { 20017, 11000016 }, { 20018, 10000020 }, { 21000, 11000000 }, { 21001, 11000001 }, { 21029, 11000241 }, { 21030, 11000251 }, /* Magic Shield, Counter Burst flashes */
        { 21002, 11000002 }, { 21003, 11000009 }, { 21013, 11000026 }, { 21019, 11000050 },
        { 21004, 11000017 }, { 21005, 11000018 }, { 21006, 11000019 }, { 21014, 11000027 }, { 21028, 11000230 }, /* 0x429ec0's rest */
        { 21021, 11000080 }, { 21022, 11000081 }, /* Dread Deathscythe's blade on a body */
        { 21023, 11000090 }, { 21024, 11000200 }, { 21025, 11000100 },
        { 21007, 11000020 }, { 21008, 11000021 }, { 21009, 11000022 }, /* bolt sparks */
        { 22000, 12000000 }, /* a weapon's hit effect (Item.Ibn tail[13]) */
        { 21010, 11000023 }, /* the player falls; also the corpse of an enemy */
        { 21011, 11000024 }, { 21012, 11000025 }, /* the extra spark of a blow (word 0x48) */
        { 21020, 11000060 }, /* revived by the special item */
    };
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
        if (map[i][0] == id) return map[i][1];
    return 0;
}

/* A purely visual effect on a spot, facing `dir` (-1 or 8: the shared chart), drawn `height`
 * high (the record's +0x24, which 0x42b860 hands the option: the scripts' CREATEEFFECT gives
 * its operand 3, every other caller 0). */
static void game_effect_ex(sf_game *g, int32_t id, int32_t x, int32_t y, int dir, int32_t height,
                           const int32_t *corner);
static void game_effect_h(sf_game *g, int32_t id, int32_t x, int32_t y, int dir, int32_t height) {
    game_effect_ex(g, id, x, y, dir, height, NULL);
}

/* `corner`: the box's (right, bottom) relative to (x, y) the creator passed (a script's operands 5 and 6), else
 * the body standing at (x, y) is the source (0x42b860 sorts by (right + 1, bottom + 1)). */
static void game_effect_ex(sf_game *g, int32_t id, int32_t x, int32_t y, int dir, int32_t height,
                           const int32_t *corner) {
    if (id == 21031) {
        game_blast_fx(g, x, y);
        return;
    }
    int32_t folder = effect_folder(id);
    int asset = folder ? get_opt_asset(g->w, g->gamedir, folder) : -1;
    if (asset < 0) return;
    missile_t *f = world_new_fx(g->w, asset, x, y);
    if (!f) return;
    const sf_caf *caf = &g->w->opt_cache[asset].caf;
    if (dir >= 0 && dir < 8 && caf->nanims > 0 && caf->anims[0].charts[dir].frames > 0) {
        f->chart = dir;
        f->life = caf_len(caf, 0, dir);
    }
    if (id >= 21010 && id <= 21012) f->life = 120, f->pool = 1; /* 0x42cba0 */
    f->height = height;
    if (corner) {
        /* the record box is relative to the spot, like a body's +0x20 box (0x42b860) */
        fx_box(f, corner[0] + 1, corner[1] + 1, corner[0] + 1, corner[1] + 1);
    } else {
        game_fx_sort_body(g, f, x == g->px && y == g->py ? 1 : 0, x, y);
    }
}

static void game_effect(sf_game *g, int32_t id, int32_t x, int32_t y, int dir) {
    game_effect_h(g, id, x, y, dir, 0);
}

void game_fx_at(sf_game *g, int32_t id, int32_t x, int32_t y) {
    game_effect(g, id, x, y, -1);
}

void game_fx_dir(sf_game *g, int32_t id, int32_t x, int32_t y, int dir) {
    game_effect(g, id, x, y, dir);
}

/* The engine sorts the option object of an effect record (0x42b860) by the point (right + 1,
 * bottom + 1) of the judgement box its creator passed (record +0x58, +0x5c; all four corners of the
 * object's rect), which for a body's spark is the body's own box (absolute). `follow` names the body as
 * in missile_t; follow 0 finds the enemy standing exactly at (x, y). Anything else keeps the +-30. */
static void game_fx_sort_body(const sf_game *g, missile_t *f, int follow, int32_t x, int32_t y) {
    const int32_t *rc = NULL;
    int32_t bx = x, by = y;
    if (follow == 1) {
        rc = PLAYER_RECT;
        bx = g->px;
        by = g->py;
    } else if (follow == FOLLOW_PARTNER) {
        if (g->partner.active) {
            rc = SF_PT_RECT;
            bx = g->partner.x;
            by = g->partner.y;
        }
    } else {
        int k = follow >= 2 ? follow - 2 : -1;
        if (k < 0)
            for (int i = 0; i < MAX_ENEMIES && k < 0; i++)
                if (g->w->enemies[i].active && g->w->enemies[i].x == x && g->w->enemies[i].y == y) k = i;
        if (k >= 0 && k < MAX_ENEMIES && g->w->enemies[k].active) {
            rc = g->w->enemies[k].rect;
            bx = g->w->enemies[k].x;
            by = g->w->enemies[k].y;
        }
    }
    if (!rc) return;
    int32_t cx = bx - x + rc[2] + 1, cy = by - y + rc[3] + 1; /* relative to the effect's own spot, so a follower keeps it */
    fx_box(f, cx, cy, cx, cy);
}

/* An effect riding a body (follow as in missile_t): a spell's hit effect,
 * the attack's word 0x22 on its word 0x23 chart (8, the shared one). */
static void game_body_fx(sf_game *g, int32_t id, int chart, int follow, int32_t x, int32_t y) {
    int32_t folder = effect_folder(id);
    int asset = folder ? get_opt_asset(g->w, g->gamedir, folder) : -1;
    missile_t *f = asset >= 0 ? world_new_fx(g->w, asset, x, y) : NULL;
    if (!f) return;
    f->follow = follow;
    game_fx_sort_body(g, f, follow, x, y);
    const sf_caf *caf = &g->w->opt_cache[asset].caf;
    if (chart >= 0 && chart < 8 && caf->nanims > 0 && caf->anims[0].charts[chart].frames > 0) {
        f->chart = chart;
        f->life = caf_len(caf, 0, chart);
    }
    if (id >= 21010 && id <= 21012) {
        /* 0x42cba0: held 120 ticks at opacity 500, which falls from tick 90; its record's "rides its owner" word (+0x9c) is 0, where
         * 0x42b860 sets 1 for every other body effect: the blood stays on the ground where the blow fell */
        f->life = 120;
        f->pool = 1;
        f->follow = 0;
    }
}

/* CREATEOPTIONANGLE (0x430f80 op 30), operand by operand as the engine reads them:
 *   0, 1  x, y            2  the OPTION object (0: a random trap shot, its hit effect
 *                            21007 + rand % 3, else 21000 + rand % 4)
 *   3     angle, degrees (times 0.01745328888888889), counter-clockwise from east, y down
 *   4     speed, units a tick (creation +0x48 -> option +0x118; 100 in 00010003)
 *   6     height (creation +0x54 -> option +0x124, the vertical offset; 350 for every shooter)
 *   5     the attack's power (record word 4)
 *   7     the start point's distance from (x, y) along the angle, truncated
 *   8     facing, below 0 = 8 (a jet's strip direction 1, 3, 5, 7)
 *   9     non-zero: the power is the damage as it stands (word 0x25)
 *   10, 11, 12  the stagger: chance (word 0x29), time (0x2b), hold (0x28); -1 = table 25
 *   13    word 0x48, "20 % extra spark" (not modelled)
 * The record's hit rate is 9999 and its attacker class an enemy's. Kind 2 is a jet
 * standing on its spot, hurting a 360-long strip toward `dir` for as long as its
 * chart plays; the other kinds fly from the start point at `speed`. */
static void game_trap(sf_game *g, const int32_t *a, int n) {
    if (n < 9) return;
    int32_t x = a[0], y = a[1], kind = a[2], speed = a[4], attack = a[5], height = a[6], off = a[7], dir = a[8];
    int asset = get_opt_asset(g->w, g->gamedir, kind);
    if (asset < 0) return;
    uint32_t r = (uint32_t)sf_rng_next(&sf_crt);
    int32_t spark = kind == 0 ? 21007 + (int32_t)(r % 3) : 21000 + (int32_t)(r % 4);
    int fixed = n >= 10 && a[9] != 0;
    int32_t chance = n >= 11 ? a[10] : -1, time = n >= 12 ? a[11] : -1;
    int hold = n >= 13 && a[12] != 0;
    if (kind == 2) {
        static const int32_t strip[8][4] = {
            { 0 }, { 0, -60, 360, 60 }, { 0 }, { -60, -360, 60, 0 },
            { 0 }, { -360, -60, 0, 60 }, { 0 }, { -60, 0, 60, 360 },
        };
        if (dir < 0 || dir > 7 || !(dir & 1)) return;
        missile_t *f = world_new_fx(g->w, asset, x, y);
        if (!f) return;
        f->chart = dir;
        f->life = caf_len(&g->w->opt_cache[asset].caf, 0, dir);
        f->height = height; /* as a shot: the pipe's mouth, above the floor the jet strikes on */
        f->born_in_pass = 1; /* queued by 0x42fdc0 like a shot: first ticked next tick */
        f->trap = 1;
        f->attack = attack;
        f->trap_fixed = fixed;
        f->trap_chance = chance;
        f->trap_time = time;
        f->trap_hold = hold;
        f->hit_fx = 0; /* 0x42a300 case 2 puts -1 in word 0x22: the steam hurts without a burst (the effect was rolled) */
        f->extra_spark = n >= 14 && a[13] != 0;
        f->has_box = 1;
        memcpy(f->box, strip[dir], sizeof f->box);
        f->strike_in = 5;   /* 0x42a300 kind 2: active ages 5..30, both ends included */
        f->strike_for = 25;
        return;
    }
    double rad = a[3] * 0.01745328888888889, c = cos(rad), s = -sin(rad);
    int32_t sx = x + (int32_t)(c * off), sy = y + (int32_t)(s * off); /* truncated, as the engine's */
    missile_t *b = world_new_missile(g->w);
    if (!b) return;
    if (sf_missile_launch(&b->m, sx, sy, sx + (int32_t)lround(c * 1000), sy + (int32_t)lround(s * 1000),
                          sf_world_dir8((int32_t)lround(c * 1000), (int32_t)lround(s * 1000)),
                          speed > 0 ? speed : 250, 1 << 24) != 0)
        return;
    b->kind = MS_SHOT;
    b->born_in_pass = 1; /* queued by 0x42fdc0, built in the effects pass: first ticked next tick */
    shot_fly(b, sx, sy, rad, speed > 0 ? speed : 250, -1); /* 0x42a300: endless but for kind 2 */
    b->trap = 1;
    b->trap_fixed = fixed;
    b->trap_chance = chance;
    b->trap_time = time;
    b->trap_hold = hold;
    b->hit_fx = spark;
    b->hit_sfx = 7; /* 0x42a300's clip 7 */
    b->extra_spark = n >= 14 && a[13] != 0;
    b->shooter = -1;
    b->asset = asset;
    b->spell = -1;
    b->attack = attack;
    b->half = SF_MISSILE_HALF;
    b->impact_asset = -1;
    b->height = height;
    b->layer_mask = arrow_layers(kind);
}

/* ---- the companion ---- */

enum { PT_ANIM_IDLE = SF_PT_ANIM_IDLE, PT_ANIM_WALK = SF_PT_ANIM_WALK, PT_ANIM_ATK = SF_PT_ANIM_ATK };

/* Table values at its level, plus the worn items' companion options, each at least 1,
 * then Moon (table 200) scaling and engine clamps (speeds 0..255). */
static void partner_stats(sf_game *g) {
    partner_t *pt = &g->partner;
    if (!g->items->has_tbd) return;
    sf_partner_stats_get(&g->items->tbd, pt->kind, g->ps.stats[SF_PS_COMPANION_LEVEL], &pt->st);
    int32_t *v[9] = { &pt->st.hp_max, &pt->st.attack, &pt->st.defense, &pt->st.hit, &pt->st.evasion,
                      &pt->st.m_attack, &pt->st.m_defense, &pt->st.m_hit, &pt->st.m_evasion };
    for (int i = 0; i < 9; i++) {
        *v[i] += pt->gear[i];
        if (*v[i] < 1) *v[i] = 1;
    }
    if (g->buff_moon) { /* Moon: table 200 rows 1..13 raise table 800 rows 0..12 by percent */
        const sf_tbd_table *t = sf_tbd_find(&g->items->tbd, 200);
        int32_t *w[13] = { &pt->st.attack_speed, &pt->st.walk_speed, &pt->st.run_speed, &pt->st.hp_max,
                           &pt->st.raw[4], &pt->st.attack, &pt->st.hit, &pt->st.defense, &pt->st.evasion,
                           &pt->st.m_attack, &pt->st.m_defense, &pt->st.m_hit, &pt->st.m_evasion };
        for (int r = 0; t && r < 13; r++)
            *w[r] += *w[r] * sf_tbd_get_int(t, r + 1, g->buff_moon - 1, 0) / 100;
    }
    int32_t *sp[3] = { &pt->st.attack_speed, &pt->st.walk_speed, &pt->st.run_speed };
    for (int i = 0; i < 3; i++) {
        if (*sp[i] < 0) *sp[i] = 0;
        if (*sp[i] > 255) *sp[i] = 255;
    }
    for (int i = 0; i < 9; i++) {
        if (*v[i] < 1) *v[i] = 1;
    }
    /* 0x4503d0 (the player's stat recompute): a living companion keeps its HP, cut to the new
     * maximum; Moon's cast (0x43d290) only flips the flag and never heals. */
    if (pt->hp > pt->st.hp_max) pt->hp = pt->st.hp_max;
}

static int game_has_item(const sf_game *g, sf_item_cat cat, int32_t id) {
    const sf_inv *inv = g->inv;
    if (!inv) return 0;
    for (int i = 0; i < SF_PSTAT_NEQUIP; i++)
        if (inv->eq[i] && inv->eq[i]->cat == cat && inv->eq[i]->id == id) return 1;
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list < STORE_LIST0 && inv->bag[i]->cat == cat &&
            inv->bag[i]->id == id)
            return 1;
    return 0;
}

void partner_sync_fields(partner_t *pt) {
    pt->x = pt->ai.x;
    pt->y = pt->ai.y;
    pt->dir = pt->ai.draw_dir;
    pt->draw_dx = pt->ai.draw_dx;
    pt->draw_dy = pt->ai.draw_dy;
    pt->anim = pt->ai.anim;
    pt->anim_t = pt->ai.anim_t;
    pt->target = pt->ai.target;
    pt->hp_rem = pt->ai.hp_rem;
    pt->order_x = pt->ai.order_x;
    pt->order_y = pt->ai.order_y;
    pt->order_idx = pt->ai.fetch_idx;
    if (pt->ai.order == SF_PT_ORD_FETCH) {
        pt->order = PT_ORD_FETCH;
    } else if (pt->ai.order == SF_PT_ORD_DASH || pt->ai.state == SF_PT_ST_DASH) {
        pt->order = PT_ORD_DASH;
    } else if (pt->ai.order == SF_PT_ORD_LEAP || pt->ai.state == SF_PT_ST_LEAP) {
        pt->order = pt->ai.target >= 0 ? PT_ORD_ATTACK : PT_ORD_MOVE;
    } else {
        pt->order = PT_ORD_NONE;
    }
}

static int pt_host_get_bodies(void *user, sf_nav_rect *out, int max) {
    return game_bodies((const sf_game *)user, 2, 0, 0xff, out, max);
}

static int pt_host_get_enemy(void *user, int idx, sf_pt_target_info *out) {
    const sf_game *g = (const sf_game *)user;
    if (!g || !g->w || idx < 0 || idx >= MAX_ENEMIES) return 0;
    const enemy_t *e = &g->w->enemies[idx];
    if (!e->active || e->state == ST_DEAD) return 0;
    out->alive = 1;
    out->x = e->x;
    out->y = e->y;
    memcpy(out->rect, e->rect, sizeof out->rect);
    return 1;
}

/* The scenario's SHOW (index 0), MEAN (index 1) or EXST (index 2) flag of an enemy as 0x4541c0 reads
 * it: its entry's value, -1 when there is none (and callers test != 0, so none passes). */
int enemy_flag(const sf_game *g, const enemy_t *e, int index) {
    if (g->home) g = g->home; /* the map's script holds them */
    if (!g->has_vm || e->mct_idx < 0 || e->mct_idx >= g->w->mct.nenemies) return -1;
    const sf_mct_char *c = &g->w->mct.enemies[e->mct_idx];
    int32_t ch = 14000000 + c->id;
    if (index == 0) return sf_scr_net_flag(&g->vm, sf_scr_show_flag(ch), c->show);
    if (index == 2) return sf_scr_net_flag(&g->vm, sf_scr_exst_flag(ch), c->exst);
    return sf_scr_net_flag(&g->vm, sf_scr_mean_flag(ch), c->mean);
}

/* Test hook (PTEMASK): the enemy's MEAN entry set to 0, so its selection bit is clear. */
static void enemy_mean_off(sf_game *g, const enemy_t *e) {
    if (!g->has_vm || e->mct_idx < 0 || e->mct_idx >= g->w->mct.nenemies) return;
    int32_t id = sf_scr_mean_flag(14000000 + g->w->mct.enemies[e->mct_idx].id);
    for (int i = 0; i < g->vm.nnet; i++)
        if (g->vm.net[i].id == id) g->vm.net[i].init_val = 0;
}

/* The companion's auto-engage filter (0x453e50 with filter 1): an enemy is skipped only when its
 * SHOW and its MEAN entries both exist and hold 0. */
static int enemy_shown_or_mean(const sf_game *g, const enemy_t *e) {
    return enemy_flag(g, e, 0) != 0 || enemy_flag(g, e, 1) != 0;
}

static int pt_host_find_nearest_enemy(void *user, int32_t cx, int32_t cy, int32_t max_gap) {
    const sf_game *g = (const sf_game *)user;
    if (!g || !g->w) return -1;
    int best = -1;
    int32_t best_gap = max_gap + 1;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &g->w->enemies[i];
        if (!e->active || e->state == ST_DEAD || e->hp <= 0 || !enemy_shown_or_mean(g, e)) continue;
        int32_t gap = sf_ai_gap(cx, cy, SF_PT_RECT, e->x, e->y, e->rect);
        if (gap <= max_gap && gap < best_gap) {
            best_gap = gap;
            best = i;
        }
    }
    return best;
}

static int pt_host_get_drop(void *user, int idx, sf_pt_target_info *out) {
    const sf_game *g = (const sf_game *)user;
    if (!g || !g->w || idx < 0 || idx >= MAX_DROPS) return 0;
    const drop_t *d = &g->w->drops[idx];
    if (!d->active) return 0;
    out->alive = 1;
    out->x = d->x;
    out->y = d->y;
    out->rect[0] = -16;
    out->rect[1] = -16;
    out->rect[2] = 15;
    out->rect[3] = 15;
    return 1;
}

static int enemy_is_down(const sf_game *g, const enemy_t *e) { /* its ELIV entry is 0 */
    if (g->home) g = g->home;
    return e->mct_idx >= 0 && g->enemy_dead && e->mct_idx < g->nenemy_dead && g->enemy_dead[e->mct_idx];
}

/* The enemy the companion's blow reaches at its strike cell (0x453fa0 with kind 2): the nearest
 * within SF_PT_ATK_REACH whose octant from the companion is exactly its facing, alive, passing
 * the SHOW/MEAN filter, and targetable (bit 31: MEAN not 0 and its ELIV entry not 0). */
int partner_blow_target(const sf_game *g) {
    const partner_t *pt = &g->partner;
    int best = -1;
    int32_t best_gap = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &g->w->enemies[i];
        if (!e->active || e->state == ST_DEAD || e->hp <= 0) continue;
        if (!enemy_shown_or_mean(g, e) || enemy_flag(g, e, 1) == 0) continue;
        if (enemy_is_down(g, e)) continue;
        int32_t gap = sf_ai_gap(pt->ai.x, pt->ai.y, SF_PT_RECT, e->x, e->y, e->rect);
        if (gap > SF_PT_ATK_REACH ||
            !sf_blow_sector(pt->ai.facing, sf_world_dir8(e->x - pt->ai.x, e->y - pt->ai.y), 0))
            continue;
        if (best < 0 || gap < best_gap) {
            best = i;
            best_gap = gap;
        }
    }
    return best;
}

/* Who the player's weapon blow reaches (0x4415b0 / 0x441720 / 0x4417f0, reach `PLAYER_REACH` as
 * the edge-to-edge gap of the player's 160 x 160 box). `mode` 0: one target (0x435e60, 0x439140): the
 * locked one (the enemy that was clicked, 0x441720: in reach, living, facing within one octant)
 * else the nearest living selectable enemy (strictly nearer replaces, so the first of equals
 * wins) with its octant equal to the facing or one off it. `mode` 1: every living selectable
 * enemy within the facing and two octants either side (0x4417f0, the Warrior's blows). `mode` 2:
 * the same in every direction (0x4417f0 with its last argument 1). Returns how many went to out. */
int game_blow_targets(const sf_game *g, int32_t px, int32_t py, int facing, int locked, int mode,
                      int *out, int max) {
    int n = 0;
    if (mode == 0 && locked >= 0 && locked < MAX_ENEMIES) {
        const enemy_t *e = &g->w->enemies[locked];
        if (e->active && e->state != ST_DEAD && e->hp > 0 &&
            sf_ai_gap(px, py, PLAYER_RECT, e->x, e->y, e->rect) <= PLAYER_REACH &&
            sf_blow_sector(facing, sf_world_dir8(e->x - px, e->y - py), 1)) {
            if (max > 0) out[n++] = locked;
            return n;
        }
    }
    int best = -1;
    int32_t best_gap = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &g->w->enemies[i];
        if (!e->active || e->state == ST_DEAD || e->hp <= 0) continue;
        if (!enemy_shown_or_mean(g, e) || enemy_flag(g, e, 1) == 0) continue;
        if (enemy_is_down(g, e)) continue;
        int32_t gap = sf_ai_gap(px, py, PLAYER_RECT, e->x, e->y, e->rect);
        if (gap > PLAYER_REACH) continue;
        int oct = sf_world_dir8(e->x - px, e->y - py);
        if (mode == 0) {
            if (!sf_blow_sector(facing, oct, 1)) continue;
            if (best < 0 || gap < best_gap) {
                best = i;
                best_gap = gap;
            }
        } else {
            int d = ((facing - oct) % 8 + 8) % 8;
            if (mode == 1 && d > 2 && d < 6) continue;
            if (n < max) out[n++] = i;
        }
    }
    if (mode == 0 && best >= 0 && max > 0) out[n++] = best;
    return n;
}

/* `blow`: the companion's own melee blow (0x45fff0): a hit plays clip 0x2c at the companion, a
 * miss shows the miss effect on the enemy; the leap and the dash play their own sounds. */
static void partner_strike_enemy(sf_game *g, enemy_t *e, int32_t ox, int32_t oy,
                                 int *kills, sf_audio *au, int blow, int spark) {
    partner_t *pt = &g->partner;
    if (e->has_es && !sf_combat_roll_hit(&sf_crt, pt->st.hit, e->es.evasion)) {
        game_miss_fx(g, e->x, e->y, e->rect);
        return;
    }
    /* the blow's spark (rand() & 3, 0x45ffa0) is rolled after the hit and before the damage (0x412a40) */
    int32_t spark_id = 21000 + (int32_t)(sf_rng_next(&sf_crt) % 4u);
    int dmg = !e->has_es ? pt->st.attack
            : sf_partner_calc_damage(&sf_crt, pt->st.attack, pt->st.element,
                                     e->es.defense, e->es.element);
    double dx = (double)e->x - ox, dy = (double)e->y - oy;
    game_body_fx(g, spark_id, -1, 0, e->x, e->y);
    g->kill_by_partner = 1;
    int died = game_strike_dmg(g, e, dmg, dx, dy, sqrt(dx * dx + dy * dy));
    g->kill_by_partner = 0;
    if (spark) game_extra_spark(g, e);
    if (blow && au) audio_play_sfx_at(au, 0x2c, 0.6f, g->px, g->py, pt->ai.x, pt->ai.y, 0);
    if (died && kills) (*kills)++;
}

/* The dash's blow on one enemy (0x460a00): the companion's hit roll (no miss text: the dash never
 * calls 0x417a60), its blow damage, one effect 21000 + rand % 4, and a record of its own: stagger
 * chance 100, time 10, push delay 3, no extra spark. The attacker point is 100 units behind the
 * enemy along the dash, so the push goes the way the companion runs. Returns 1 if it landed. */
static int partner_dash_strike(sf_game *g, enemy_t *e, int32_t dir_x, int32_t dir_y, int *kills) {
    partner_t *pt = &g->partner;
    if (e->has_es && !sf_combat_roll_hit(&sf_crt, pt->st.hit, e->es.evasion)) return 0;
    int dmg = !e->has_es ? pt->st.attack
            : sf_partner_calc_damage(&sf_crt, pt->st.attack, pt->st.element,
                                     e->es.defense, e->es.element);
    sf_stagger_attack a;
    sf_stagger_attack_plain(&a);
    a.chance = 100;
    a.time = 10;
    a.push_delay = 3;
    double dx = dir_x * 0.1, dy = dir_y * 0.1; /* 100 units along the dash, from thousandths */
    game_body_fx(g, 21000 + (int)(sf_rng_next(&sf_crt) % 4), -1, 0, e->x, e->y);
    g->kill_by_partner = 1;
    int died = game_strike_dmg_ex(g, e, dmg, dx, dy, 100.0, &a, 0);
    g->kill_by_partner = 0;
    if (died && kills) (*kills)++;
    return 1;
}

/* The leap's blow on one enemy (0x460420, at the anim-7 cell with status 0x40): the companion's hit
 * roll (a miss shows no text: the leap never calls 0x417a60), then a record of its own: kind 1,
 * physical, power **0** (so the blow does 1), the companion's element and level, hit effect 21000 +
 * rand % 4, melee flag 1, **word 0x48 = 1** (the 20 % extra spark), the stagger words of the leap
 * (table 800 + k rows 14, 15, 16: chance, time, hold = no push when non-zero), no hit-stop and no
 * clip (the 0x2e of the cell is the only sound). The attacker point is the companion. */
static int partner_leap_strike(sf_game *g, enemy_t *e, int *kills) {
    partner_t *pt = &g->partner;
    if (e->has_es && !sf_combat_roll_hit(&sf_crt, pt->st.hit, e->es.evasion)) return 0;
    int32_t fx = 21000 + (int32_t)(sf_rng_next(&sf_crt) % 4); /* made with the record, before the hurt routine */
    int dmg = 0; /* the leap's record has power (word 4) 0, and 0x459690 then works out no damage at all: it only staggers */
    sf_stagger_attack a;
    sf_stagger_attack_plain(&a);
    a.chance = pt->st.leap_stagger_chance;
    a.time = pt->st.leap_stagger_time;
    a.hold = pt->st.leap_knockback;
    double dx = (double)e->x - pt->ai.x, dy = (double)e->y - pt->ai.y;
    game_body_fx(g, fx, -1, 0, e->x, e->y);
    g->kill_by_partner = 1;
    int died = game_strike_dmg_ex(g, e, dmg, dx, dy, sqrt(dx * dx + dy * dy), &a, 0);
    g->kill_by_partner = 0;
    game_extra_spark(g, e);
    if (died && kills) (*kills)++;
    return 1;
}

void (*g_partner_sfx_trace)(int id, int32_t x, int32_t y);

static int partner_rect_hits(const enemy_t *e, int32_t cx, int32_t cy, const int32_t r[4]) {
    int32_t bx0 = cx + r[0], by0 = cy + r[1], bx1 = cx + r[2], by1 = cy + r[3];
    int32_t ex0 = e->x + e->rect[0], ey0 = e->y + e->rect[1];
    int32_t ex1 = e->x + e->rect[2], ey1 = e->y + e->rect[3];
    return !(bx1 < ex0 || ex1 < bx0 || by1 < ey0 || ey1 < by0);
}

static int partner_box_hits(const sf_game *g, const enemy_t *e, int32_t cx, int32_t cy, int32_t half) {
    (void)g;
    const int32_t r[4] = { -half, -half, half, half };
    return partner_rect_hits(e, cx, cy, r);
}

/* What can still be hit: out, alive and not INACTIVE (the engine's mask
 * test of 0x45e1e0, which also wants the owner's +0x15a0 == 0). */
static int partner_targetable(const sf_game *g) {
    const partner_t *pt = &g->partner;
    return pt->active && pt->hp > 0 && !pt->passive;
}

/* The companion's targetable bit (0x45ff50), which the enemies' target and blow searches test: set
 * unless it is down, leaping, dashing or exploding. Shots and area blows do not read it. */
static int partner_findable(const sf_game *g) {
    int st = g->partner.ai.state;
    return partner_targetable(g) && st != SF_PT_ST_DIE && st != SF_PT_ST_LEAP && st != SF_PT_ST_DASH &&
           st != SF_PT_ST_EXPLOSION;
}

/* The companion takes no hit while it leaps, lands or explodes (states 7, 8
 * and 10 return at the top of 0x45f9f0); a shot still ends on it. */
static int partner_untouchable(const sf_game *g) {
    int st = g->partner.ai.state;
    return st == SF_PT_ST_LEAP || st == SF_PT_ST_RESPAWN || st == SF_PT_ST_EXPLOSION;
}

static void game_partner_extra_spark(sf_game *g) {
    if ((int)(sf_rng_next(&sf_crt) % 100u) >= 20) return;
    int ch = (int)(sf_rng_next(&sf_crt) % 8u);
    game_body_fx(g, 21011 + (int32_t)(sf_rng_next(&sf_crt) % 2u), ch, FOLLOW_PARTNER, g->partner.x, g->partner.y);
}

/* A hit that landed on the companion (0x45f9f0, the vtable's +0x14 of its
 * class): damage off its HP; at 0 it is knocked out for 900 ticks (30 s), or
 * 600 (20 s) with special item 98000002, before it comes back at the
 * player's side; else a stagger from table 25 (or the attack's own numbers),
 * whose chance and time rise when the attack's element opposes its own, and
 * which a chilling spell turns to ice. (ax, ay) is where the blow came from. */
void partner_knock_out(sf_game *g) {
    partner_t *pt = &g->partner;
    pt->hp = 0;
    pt->hp_rem = 0;
    pt->active = 0;
    pt->target = -1;
    pt->order = PT_ORD_NONE;
    sf_partner_ai_ko(&pt->ai);
    if (g->ps.stats[SF_PS_COMPANION_DOWN] <= 0)
        g->ps.stats[SF_PS_COMPANION_DOWN] =
            game_has_item(g, SF_ITEM_MISC, 98000002) ? SF_PT_DOWN_FAST_TICKS : SF_PT_DOWN_TICKS;
}

static void game_partner_struck(sf_game *g, int dmg, const sf_stagger_attack *a, int opposing,
                                int mark, int32_t ax, int32_t ay, int extra) {
    partner_t *pt = &g->partner;
    if (!g->home) pt->hp -= dmg; /* another human's companion loses HP on his machine */
    g->partner_struck = 1;
    sf_partner_ai_flinch(&pt->ai); /* +0x228 = 4 (0x45f9f0's last line, reached by every landed blow) */
    /* 0x45f9f0 ends with the attack's body effects and then, with its word 0x48 set, the 20 % extra spark on the
     * companion (the chance, the chart, the id: 0x45fe8d, 0x45feb2, 0x45fedf), after the stagger roll and before the
     * knock-out state (confirmed against the original's trace) */
    if (pt->hp <= 0) {
        if (extra) game_partner_extra_spark(g);
        partner_knock_out(g);
        if (g->net_mode) pnet_companion_down(g);
        return;
    }
    sf_stagger st = sf_combat_stagger_partner(&g->ct, &sf_crt, pt->st.hp_max, dmg, a, opposing);
    if (st.staggered && st.time > 0) {
        sf_partner_ai_hurt(&pt->ai, st.time, st.push, st.push_delay, ax, ay);
        if (mark == SF_MARK_CHILL) game_chill(g, FOLLOW_PARTNER, pt->x, pt->y, st.time);
    }
    if (extra) game_partner_extra_spark(g);
    partner_sync_fields(pt);
}

static int partner_opposed(const sf_game *g, int attack_elem) {
    return attack_elem == (g->partner.st.element ^ 1);
}

/* An enemy's blow on the companion: sparks (21000..21003, rolled before the
 * hit as the blow object is made), its hit against the companion's evasion,
 * then (rand % 3 + 9) x attack x mult / 100 - defense with the element mult
 * of the pair (0x10002, see sf_partner_calc_damage). Returns the damage. */
static int game_enemy_hits_partner(sf_game *g, enemy_t *e, int slot, sf_audio *au) {
    partner_t *pt = &g->partner;
    int spark = 21000 + (int)(sf_rng_next(&sf_crt) % 4); /* rolled before the target is looked at (0x45a9a1) */
    if (!partner_targetable(g) || !e->has_es || slot < 0 || slot >= SF_ENEMY_NATTACKS) return 0;
    if (partner_untouchable(g)) return 0;
    if (!sf_combat_roll_hit(&sf_crt, e->es.hit[slot], pt->st.evasion)) {
        game_miss_fx(g, pt->x, pt->y, partner_rect(g, (int32_t[4]){ 0 }));
        return 0;
    }
    g->enemy_landed = 1; /* the blow passed its roll: the caller raises event 17 */
    int dmg = sf_partner_calc_damage(&sf_crt, e->es.attack[slot], e->es.element, pt->st.defense,
                                     pt->st.element);
    game_body_fx(g, spark, -1, FOLLOW_PARTNER, pt->x, pt->y);
    if (au) {
        audio_why(au, "enemy blow lands on the companion");
        audio_play_sfx_at(au, SF_SFX_BLOW_LANDS, 0.5f, g->px, g->py, pt->x, pt->y, 0);
    }
    sf_stagger_attack a;
    sf_stagger_attack_plain(&a);
    a.chance = e->es.stagger_chance[slot];
    a.time = e->es.stagger_time[slot];
    a.hold = e->es.hold[slot] != 0;
    game_partner_struck(g, dmg, &a, partner_opposed(g, e->es.element), SF_MARK_NONE, e->x, e->y, 1);
    return dmg;
}

/* An enemy's missile, spell effect or a trap's strike reaches the companion
 * (the same object tick as for the player, 0x45e1e0, case 5):
 *   - a missile hits with its slot's hit rate against the companion's
 *     physical evasion (the blow's kind is 0, not magic), for the slot's
 *     attack in the enemy's element, against the defense;
 *   - a spell hits with its magic hit against the magic evasion, for its
 *     power in the spell's own element (table 19), against the magic
 *     defense; its stagger numbers are table 70 + the companion's element;
 *   - a trap's hit rate is 9999 (98 %), its element -1, against the defense.
 * Returns the damage, 0 on a miss or when it cannot be hurt now. */
static int game_shot_on_partner(sf_game *g, const missile_t *b, sf_audio *au) {
    partner_t *pt = &g->partner;
    if (!partner_targetable(g) || partner_untouchable(g)) return 0;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    const enemy_t *e = b->shooter >= 0 && b->shooter < MAX_ENEMIES ? &g->w->enemies[b->shooter] : NULL;
    sf_stagger_attack a;
    sf_stagger_attack_plain(&a);
    int attack, hit, elem = -1, magic = 0, mark = SF_MARK_NONE;
    int32_t ox = b->kind == MS_FX ? b->x : sf_missile_x(&b->m);
    int32_t oy = b->kind == MS_FX ? b->y : sf_missile_y(&b->m);
    if (b->trap) {
        attack = b->attack;
        hit = 9999;
    } else if (b->spell >= 0) {
        magic = 1;
        attack = b->attack;
        hit = b->hit;
        elem = sf_combat_spell_stagger(tbd, b->spell, b->level, pt->st.element, &a);
        mark = sf_spell_mark(b->spell);
    } else {
        if (!e || !e->has_es || b->slot < 0 || b->slot >= SF_ENEMY_NATTACKS) return 0;
        attack = e->es.attack[b->slot];
        hit = e->es.hit[b->slot];
        elem = e->es.element;
        a.chance = e->es.stagger_chance[b->slot];
        a.time = e->es.stagger_time[b->slot];
        a.hold = e->es.hold[b->slot] != 0;
        mark = b->mark; /* the record's word 3 (kinds 5 and 7) */
    }
    if (!sf_combat_roll_hit(&sf_crt, hit, magic ? pt->st.m_evasion : pt->st.evasion)) {
        game_miss_fx(g, pt->x, pt->y, partner_rect(g, (int32_t[4]){ 0 }));
        return 0;
    }
    /* 0x412a40 answers a fixed-damage record (word 0x25 = 1) with its attack as it is, for the companion
     * too: no draw, no defense, no element (an attack of 0 or less deals nothing, 0x45f9f0). */
    int dmg = b->trap && b->trap_fixed ? (attack > 0 ? attack : 0)
                                       : sf_partner_calc_damage(&sf_crt, attack, elem,
                                                                magic ? pt->st.m_defense : pt->st.defense,
                                                                pt->st.element);
    if (!b->trap) game_hit_fx(g, b, FOLLOW_PARTNER, pt->x, pt->y); /* the record's words 0x22 and 0x4a */
    game_effect_hit_sound(g, b, au);
    game_partner_struck(g, dmg, &a, partner_opposed(g, elem), mark, ox, oy, shot_extra_spark(b));
    return dmg;
}

/* (Re)builds the companion from the sheet: kind, level, art. */
void partner_setup(sf_game *g) {
    partner_t *pt = &g->partner;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    int kind = g->ps.stats[SF_PS_COMPANION];
    if (!tbd || kind < 0 || kind >= SF_PARTNER_COUNT) {
        pt->present = 0;
        pt->active = 0;
        pt->order = PT_ORD_NONE;
        return;
    }
    pt->present = 1;
    if (g->ps.stats[SF_PS_COMPANION_DOWN] > 0) {
        pt->active = 0;
        pt->hp = 0;
        pt->hp_rem = 0;
        pt->target = -1;
        pt->order = PT_ORD_NONE;
        sf_partner_ai_ko(&pt->ai);
        return;
    }
    sf_partner_look look;
    if (sf_partner_look_get(tbd, kind, &look) != 0) { pt->present = 0; pt->active = 0; return; }
    if (!pt->ca.loaded || pt->look.folder != look.folder) {
        char dir[1536];
        free_char(&pt->ca);
        snprintf(dir, sizeof dir, "%s/Character/PARTNER/%08d", g->gamedir, (int)look.folder);
        if (load_char(dir, "Animation", &pt->ca) != 0) { pt->active = 0; return; }
    }
    pt->look = look;
    if (g->pet.leaving > 0) { /* OpenSF: off to town, a map change cuts the leap short */
        g->pet.leaving = 0;
        g->pet.away = PET_TRIP_TICKS;
    }
    if (g->pet.away > 0) {
        pt->kind = kind;
        pt->active = 0;
        pt->order = PT_ORD_NONE;
        return;
    }
    int fresh = !pt->active || pt->kind != kind;
    pt->kind = kind;
    pt->active = 1;
    partner_stats(g);
    if (fresh || pt->hp > pt->st.hp_max) {
        pt->hp = pt->st.hp_max;
        pt->hp_rem = 0;
        pt->ai.hp_rem = 0;
    }
    if (fresh && pt->ai.state != SF_PT_ST_RESPAWN) {
        sf_partner_ai_reset(&pt->ai, pt->x, pt->y);
    }
    partner_sync_fields(pt);
}

/* Next to the player, after a load or a warp. */
void partner_place(sf_game *g, int32_t px, int32_t py) {
    partner_t *pt = &g->partner;
    sf_partner_ai_place(&pt->ai, &g->w->nav, px, py, g->pdir);
    partner_sync_fields(pt);
}

/* 0x426200 (the companion's object `16000000 + player`): after a move the companion stands 200 units from the
 * player at angle(facing) - 2.094394666 rad, angle = {315, 0, 45, 90, 135, 180, 225, 270}[facing] degrees
 * (0x413fd0: facing 1 and anything out of range give 0), x + cos * 200, y - sin * 200 truncated (0x4140a0), with
 * no walkable test. Not used by game_load_world: the original's memory shows the wolf on the player after a warp, see partner_place_on_player. */
void partner_place_facing(sf_game *g, int32_t px, int32_t py, int dir) {
    static const int DEG[8] = { 315, 0, 45, 90, 135, 180, 225, 270 };
    partner_t *pt = &g->partner;
    double a = (dir >= 0 && dir < 8 ? DEG[dir] : 0) * 0.01745328888888889 - 2.094394666666666;
    int32_t hp_rem = pt->ai.hp_rem;
    sf_partner_ai_reset(&pt->ai, px + (int32_t)(cos(a) * 200), py - (int32_t)(sin(a) * 200));
    pt->ai.hp_rem = hp_rem;
    /* and it faces as the player does (0x426200 stores the player's +0x31c in the companion's +0x10) */
    if (dir >= 0 && dir < 8) pt->ai.facing = pt->ai.draw_dir = dir;
    partner_sync_fields(pt);
}

/* The first load of a session (read from the original's memory on a loaded save, 2026-12-11): the companion's
 * object is made on the player's own spot (x, y of the spawn, no offset, no walkable search) with the player's
 * facing in `+0x10`; every world load (first or warp) uses this, as read from the original's memory. */
void partner_place_on_player(sf_game *g, int32_t px, int32_t py, int dir) {
    partner_t *pt = &g->partner;
    int32_t hp_rem = pt->ai.hp_rem;
    sf_partner_ai_reset(&pt->ai, px, py);
    pt->ai.hp_rem = hp_rem;
    if (dir >= 0 && dir < 8) pt->ai.facing = pt->ai.draw_dir = dir;
    partner_sync_fields(pt);
}

void partner_toggle_passive(sf_game *g) {
    partner_t *pt = &g->partner;
    pt->passive ^= 1;
    sf_partner_ai_set_passive(&pt->ai, pt->passive);
    partner_sync_fields(pt);
    if (g->net_mode) pnet_companion_order(g, pt->ai.order); /* 0x445bd0, 0x441c00: the order in hand */
}

/* The engine's state 2 for the companion: following, no order, no target.
 * Only then does TAB + click on it bring up its status (0x448b50). */
int partner_free(const sf_game *g) {
    const partner_t *pt = &g->partner;
    return pt->present && pt->active && pt->hp > 0 && sf_partner_ai_is_free(&pt->ai);
}

/* TAB + L-click on one's own companion, once the player is in reach: its
 * status balloon over its head, the sheet TALKPARTNERSTATUS prints (0x4507a0). */
int partner_show_status(sf_game *g) {
    sf_dlg *d = g->dlg;
    /* 0x4507a0 first frees the previous status balloon (+0x1280) and makes a new one; it asks nothing else of
     * the window list, so only another kind of text box stands in the way (OpenSF's one dialog slot). */
    if (!d || (d->open && !d->status) || !partner_free(g)) return 0;
    memset(d, 0, sizeof *d);
    if (!game_partner_live_sheet(g, d->text, sizeof d->text)) return 0;
    d->cancel_item = -1;
    scs_text_to_ascii(d->speaker, sizeof d->speaker, g->partner.look.name ? g->partner.look.name : "");
    d->anchored = 1;
    d->wx = g->partner.x;
    d->wy = g->partner.y;
    d->lift = 65; /* as TALKPARTNERSTATUS: window 1, 65 px up */
    d->status = 1;
    d->thought = 1;
    d->open = 1;
    g->talk_serial++;
    return 1;
}

/* Whether the screen point is on the companion, with the pick's reach (the
 * engine's COMPANION kind, ranked after the others by default). */
int partner_under(const sf_game *g, int cam_x, int cam_y, int mx, int my) {
    const partner_t *pt = &g->partner;
    if (!pt->present || !pt->active || pt->hp <= 0) return 0;
    sf_actor a;
    if (!pick_actor_partner(pt, &a)) return 0;
    int h = pick_half();
    return sf_actor_pick(&a, cam_x, cam_y, mx - h, my - h, mx + h, my + h);
}

void partner_order_attack(sf_game *g, int enemy_idx) {
    partner_t *pt = &g->partner;
    if (!pt->active || pt->hp <= 0) return;
    if (enemy_idx < 0 || enemy_idx >= MAX_ENEMIES) return;
    const enemy_t *e = &g->w->enemies[enemy_idx];
    if (!e->active || e->state == ST_DEAD) return;
    if (sf_partner_ai_order_leap(&pt->ai, enemy_idx, e->x, e->y, NULL)) {
        partner_sync_fields(pt);
        if (g->net_mode) pnet_companion_order(g, SF_PT_ORD_LEAP);
    }
}

void partner_order_move(sf_game *g, int32_t gx, int32_t gy) {
    partner_t *pt = &g->partner;
    if (!pt->active || pt->hp <= 0) return;
    if (sf_partner_ai_order_leap(&pt->ai, -1, gx, gy, &g->w->nav)) {
        partner_sync_fields(pt);
        if (g->net_mode) pnet_companion_order(g, SF_PT_ORD_LEAP);
    }
}

void partner_order_fetch(sf_game *g, int drop_idx) {
    partner_t *pt = &g->partner;
    if (!pt->active || pt->hp <= 0) return;
    if (drop_idx < 0 || drop_idx >= MAX_DROPS || !g->w->drops[drop_idx].active) return;
    const drop_t *d = &g->w->drops[drop_idx];
    if (sf_partner_ai_order_fetch(&pt->ai, drop_idx, d->x, d->y)) {
        partner_sync_fields(pt);
        if (g->net_mode) pnet_companion_order(g, SF_PT_ORD_FETCH);
    }
}

void partner_order_dash(sf_game *g, int32_t gx, int32_t gy) {
    partner_t *pt = &g->partner;
    if (!pt->active || pt->hp <= 0) return;
    if (sf_partner_ai_order_dash(&pt->ai, g->px, g->py, gx, gy)) {
        pt->dash_ticks = SF_PT_DASH_TICKS;
        partner_sync_fields(pt);
        if (g->net_mode) pnet_companion_order(g, SF_PT_ORD_DASH);
    }
}

/* Another human's order to his companion (info 0x10, 0x2e): the order as he gave it, and state 2. */
void partner_net_order(sf_game *g, int code, int target, int32_t x, int32_t y) {
    partner_t *pt = &g->partner;
    if (!pt->active || pt->hp <= 0) return;
    pt->ai.order = code;
    pt->ai.target = code == SF_PT_ORD_FETCH ? -1 : target;
    pt->ai.fetch_idx = code == SF_PT_ORD_FETCH ? target : -1;
    pt->ai.order_x = x;
    pt->ai.order_y = y;
    pt->ai.state = SF_PT_ST_IDLE;
    pt->ai.busy = pt->ai.pending_state = 0;
    partner_sync_fields(pt);
}

/* One 33 ms tick: drives the core companion AI state machine (follow orbit,
 * auto-aggro/leash, TAB+L leap, TAB+R dash, fetch, bark, hurt, KO/respawn,
 * and INACTIVE HP regeneration). */
/* 0x4506b0: each tick the status balloon follows the companion while it is
 * in state 2; otherwise the balloon is deleted. */
static void partner_status_tick(sf_game *g) {
    sf_dlg *d = g->dlg;
    if (!d || !d->open || !d->status) return;
    if (partner_free(g)) {
        d->wx = g->partner.x;
        d->wy = g->partner.y;
    } else {
        d->open = 0;
        d->status = 0;
    }
}

void partner_tick(sf_game *g, int32_t px, int32_t py, int *kills, sf_audio *au) {
    partner_status_tick(g);
    partner_t *pt = &g->partner;
    if (pet_tick(g, au)) return;
    if (!pt->present) return;
    pt->asleep = g->php && *g->php <= 0;
    if (g->ps.stats[SF_PS_COMPANION_DOWN] <= 0 && !pt->active) return;

    sf_pt_host host = {
        .user = g,
        .nav = &g->w->nav,
        .caf = &pt->ca.caf,
        .get_enemy = pt_host_get_enemy,
        .get_bodies = pt_host_get_bodies,
        .find_nearest_enemy = pt_host_find_nearest_enemy,
        .get_drop = pt_host_get_drop,
    };
    sf_pt_tick_in in = {
        .px = px,
        .py = py,
        .player_alive = g->php ? (*g->php > 0) : 1,
        .passive = pt->passive,
        .has_voice = pt->look.flags[1] != 0,
        .hp = pt->hp,
        .hp_max = pt->st.hp_max,
        .attack_speed = pt->st.attack_speed,
        .walk_speed = pt->st.walk_speed,
        .run_speed = pt->st.run_speed,
        .leap_aoe = pt->st.leap_aoe,
    };
    sf_pt_tick_out out;
    sf_partner_ai_tick(&pt->ai, &host, &in, &g->ps.stats[SF_PS_COMPANION_DOWN], &out);

    if (out.respawned) {
        partner_setup(g);
        if (pt->active) {
            pt->hp = pt->st.hp_max;
            pt->hp_rem = 0;
            pt->ai.hp_rem = 0;
            partner_sync_fields(pt);
        }
        return;
    }
    if (!pt->active) return;

    if (out.hp_delta > 0 && pt->hp > 0) {
        pt->hp += out.hp_delta;
        if (pt->hp >= pt->st.hp_max) {
            pt->hp = pt->st.hp_max;
            pt->ai.hp_rem = 0;
        }
    }
    if (g_partner_sfx_trace) { /* test hook: the clips this tick asks for, in order, with or without audio */
        if (out.sfx_pre_id >= 0) g_partner_sfx_trace(out.sfx_pre_id, out.sfx_pre_x, out.sfx_pre_y);
        if (out.sfx_id >= 0) g_partner_sfx_trace(out.sfx_id, pt->ai.x, pt->ai.y);
        if (out.sfx_post_id >= 0) g_partner_sfx_trace(out.sfx_post_id, pt->ai.x, pt->ai.y);
    }
    if (out.sfx_pre_id >= 0 && au) /* the leap's first clip 0x2d, at the spot it leaves */
        audio_play_sfx_at(au, out.sfx_pre_id, 0.6f, g->px, g->py, out.sfx_pre_x, out.sfx_pre_y, 0);
    if (out.sfx_id >= 0 && au) {
        if (out.sfx_positional)
            audio_play_sfx_at(au, out.sfx_id, 0.6f, g->px, g->py, pt->ai.x, pt->ai.y, 0);
        else
            audio_play_sfx(au, out.sfx_id, 0.7f);
    }
    if (out.sfx_post_id >= 0 && au) /* and the second, once it has landed */
        audio_play_sfx_at(au, out.sfx_post_id, 0.6f, g->px, g->py, pt->ai.x, pt->ai.y, 0);
    if (out.pickup_drop >= 0 && out.pickup_drop < MAX_DROPS && !g->home) { /* another human's machine asks for it itself */
        drop_t *d = &g->w->drops[out.pickup_drop];
        if (d->active && !pet_fetch(g, d, au)) game_pickup(g, d, au);
    }
    if (out.melee_hit) {
        int hit_idx = partner_blow_target(g);
        if (hit_idx >= 0)
            partner_strike_enemy(g, &g->w->enemies[hit_idx], pt->ai.x, pt->ai.y, kills, au, 1, 1);
    }
    if (out.leap_aoe) {
        /* Everything the strike box meets (0x460420, the same resolver as the dash's): a scenery
         * object with +0xe8 = 1 and no link runs its [CHECK]; one with a link stands in for its
         * enemy; an enemy with HP and a passing hit roll takes the leap's own record. */
        unsigned char struck[MAX_ENEMIES] = { 0 };
        const int32_t h = out.leap_half;
        for (int i = 0; i < MAX_SOBJS; i++) {
            const sobj_t *so = &g->w->sobjs[i];
            if (!so->active || !so->mean) continue; /* the selection mask, as in the dash */
            if (pt->ai.x + h < so->x + so->rect[0] || pt->ai.x - h > so->x + so->rect[2] ||
                pt->ai.y + h < so->y + so->rect[1] || pt->ai.y - h > so->y + so->rect[3])
                continue;
            if (so->link >= 0) {
                int slot = world_enemy_slot(g->w, so->link);
                if (slot >= 0 && slot < MAX_ENEMIES) struck[slot] = 1;
            } else if (so->partner_use && so->usable && !g->home) {
                game_check_obj(g, i);
            }
        }
        int ord[MAX_ENEMIES];
        world_enemy_order(g->w, ord);
        for (int oi = 0; oi < MAX_ENEMIES; oi++) {
            const int i = ord[oi];
            enemy_t *e = &g->w->enemies[i];
            if (!e->active || e->state == ST_DEAD || e->hp <= 0) continue;
            /* the selection mask 0x417070(id, 0x80000000) for an enemy the box finds itself: its bit 31
             * is set while its MEAN entry is not 0 (0x459f60; none counts as set); one a linked scenery
             * object stands in for comes through that object's own mask */
            if (!struck[i] && !(partner_box_hits(g, e, pt->ai.x, pt->ai.y, h) && enemy_flag(g, e, 1) != 0)) continue;
            partner_leap_strike(g, e, kills);
        }
    }
    if (out.explosion) game_explosion_blast(g, out.explosion_half, kills, au);
    if (out.dash_hit) {
        /* Everything the box meets (0x460a00): a scenery object with +0xe8 = 1 and no link runs its
         * [CHECK] (the owner is the local player); one with a link stands in for its enemy; an
         * enemy with HP and a passing hit roll is struck. One strike per enemy; the first one
         * stops the dash for 5 ticks and plays clip 6 once. */
        const int32_t *bx = out.dash_box;
        int hit_any = 0;
        unsigned char struck[MAX_ENEMIES] = { 0 };
        for (int i = 0; i < MAX_SOBJS; i++) {
            const sobj_t *so = &g->w->sobjs[i];
            /* the selection mask 0x417070(id, 0x80000000): a scenery object's status bit 31 (its MEAN
             * flag, as for the people and the enemies: 0x45d420, 0x459f60) must be set */
            if (!so->active || !so->mean) continue;
            if (pt->ai.x + bx[2] < so->x + so->rect[0] || pt->ai.x + bx[0] > so->x + so->rect[2] ||
                pt->ai.y + bx[3] < so->y + so->rect[1] || pt->ai.y + bx[1] > so->y + so->rect[3])
                continue;
            if (so->link >= 0) {
                int slot = world_enemy_slot(g->w, so->link);
                if (slot >= 0 && slot < MAX_ENEMIES) struck[slot] = 1;
            } else if (so->partner_use && so->usable && !g->home) {
                int r = game_check_obj(g, i);
                if (getenv("PTCHECK")) fprintf(stderr, "dash: [CHECK] of scenery %d (id %d) ran: %d\n", i, (int)so->mct_id, r);
            }
        }
        int ord[MAX_ENEMIES];
        world_enemy_order(g->w, ord);
        for (int oi = 0; oi < MAX_ENEMIES; oi++) {
            const int i = ord[oi];
            enemy_t *e = &g->w->enemies[i];
            if (!e->active || e->state == ST_DEAD || e->hp <= 0) continue;
            if (!struck[i] && !(partner_rect_hits(e, pt->ai.x, pt->ai.y, bx) && enemy_flag(g, e, 1) != 0)) continue; /* the enemy's mask, as in the leap */
            if (partner_dash_strike(g, e, out.dash_dx, out.dash_dy, kills)) hit_any = 1;
        }
        if (hit_any) {
            sf_partner_ai_dash_hitstop(&pt->ai);
            if (au) audio_play_sfx_at(au, 6, 0.6f, g->px, g->py, pt->ai.x, pt->ai.y, 0);
        }
    }
    if (pt->ai.state == SF_PT_ST_DASH)
        pt->dash_ticks = SF_PT_DASH_TICKS - pt->ai.state_ticks;
    else
        pt->dash_ticks = 0;

    /* 0x45f550: while Moon is on, a companion that is not leaping, exploding or respawning and has HP
     * carries the bar object (OPTION 11000040, chart 8) on its spot; its counter runs while it shows */
    pt->bar_show = 0;
    if (g->buff_moon && pt->ai.state != SF_PT_ST_LEAP && pt->ai.state != SF_PT_ST_EXPLOSION &&
        pt->ai.state != SF_PT_ST_RESPAWN && pt->hp > 0) {
        pt->bar_asset = get_opt_asset(g->w, g->gamedir, 11000040);
        if (pt->bar_asset >= 0) {
            pt->bar_show = 1;
            pt->bar_t++;
        }
    }
    partner_sync_fields(pt);
}

/* ---- spell objects (10000 + spell): what each handler spawns and when
 * (0x42ae40 .. 0x42eeb0, docs/formats.md "Spell objects and their hits").
 * A cast makes one spellrun_t; run_step is its handler, once a tick. ---- */

enum { OPT_FOREVER = -1 };

/* A spell's option shot from (sx, sy) along `ang` (radians, (cos, -sin)) at
 * `speed` a tick for `life` ticks (OPT_FOREVER: until a wall or a body),
 * box -half..half, carrying the cast's attack; a landed blow plays sound 20
 * (every spell missile's +0x1dc). Like the engine's (start + speed * tick)
 * it stands on (sx, sy) on its first tick. Returns it, or NULL. */
static missile_t *opt_shot(sf_game *g, const spellrun_t *c, int32_t folder, int32_t sx, int32_t sy,
                           double ang, int32_t speed, int life, int32_t half) {
    int asset = get_opt_asset(g->w, g->gamedir, folder);
    missile_t *b = world_new_missile(g->w);
    if (!b) return NULL;
    if (speed <= 0) speed = 1;
    double cx = cos(ang), cy = -sin(ang);
    if (sf_missile_launch(&b->m, sx, sy, sx + (int32_t)lround(cx * 1000.0), sy + (int32_t)lround(cy * 1000.0),
                          0, speed, 1 << 24) != 0)
        return NULL;
    b->kind = MS_SHOT;
    shot_fly(b, sx, sy, ang, speed, life == OPT_FOREVER ? -1 : life > 0 ? life : 1);
    b->asset = asset;
    b->impact_asset = -1;
    b->from_player = c->from_player;
    b->shooter = c->shooter;
    b->slot = c->slot;
    b->spell = c->spell;
    b->level = c->level;
    b->attack = c->attack;
    b->hit = c->hit;
    b->hit_fx = c->hit_fx;
    b->hit_sfx = 20;
    b->half = half;
    if (half >= 80) fx_box(b, -half, -half, half - 1, half - 1);
    else fx_half(b, half);
    b->opt = 1;
    b->pierce = sf_spell_pierce(g->items->has_tbd ? &g->items->tbd : NULL, c->spell, c->level);
    b->home_deg = 20;
    if (c->from_player) {
        if (c->spell == SF_SPELL_FIRE_BALL || c->spell == SF_SPELL_ICE_BOLT ||
            c->spell == SF_SPELL_FLAME_STRIKE || c->spell == SF_SPELL_DREAD_DEATHSCYTHE ||
            c->spell == SF_SPELL_MEDUSA || c->spell == SF_SPELL_SONIC_BLADE ||
            c->spell == SF_SPELL_MUD_JAVELIN)
            b->height = SF_MISSILE_SPELL_HEIGHT;
    } else if (c->spell == SF_SPELL_FIRE_BALL || c->spell == SF_SPELL_ICE_BOLT ||
               c->spell == SF_SPELL_FLAME_STRIKE || c->spell == SF_SPELL_MEDUSA ||
               c->spell == SF_SPELL_MUD_JAVELIN || c->spell == SF_SPELL_ELEMENTAL_STRIKE) {
        b->height = SF_MISSILE_ENEMY_HEIGHT;
    }
    b->home_x0 = sx;
    b->home_y0 = sy;
    return b;
}

/* An effect standing on a spot, animation `anim` on chart `chart` (8 = the
 * shared one) for `life` ticks (<= 0: its chart's length). Returns it, or NULL. */
static missile_t *opt_fx_anim(sf_game *g, int32_t folder, int32_t x, int32_t y, int anim, int chart, int life) {
    int asset = get_opt_asset(g->w, g->gamedir, folder);
    if (asset < 0) return NULL;
    missile_t *f = world_new_fx(g->w, asset, x, y);
    if (!f) return NULL;
    const sf_caf *caf = &g->w->opt_cache[asset].caf;
    if (anim > 0 && anim < caf->nanims) {
        f->anim = anim;
        f->life = caf_len(caf, anim, 8);
    }
    if (chart >= 0 && chart < 8 && caf->nanims > f->anim && caf->anims[f->anim].charts[chart].frames > 0) {
        f->chart = chart;
        f->life = caf_len(caf, f->anim, chart);
    }
    if (life > 0) f->life = life;
    return f;
}

static missile_t *opt_fx(sf_game *g, int32_t folder, int32_t x, int32_t y, int chart, int life) {
    return opt_fx_anim(g, folder, x, y, 0, chart, life);
}

/* Makes f strike as an option object carrying the cast's attack: every body
 * its box (relative to its spot) overlaps, on its tick `at` only (the
 * window +0x8c..+0x90 = at..at); a landed blow plays `sfx` (0 = none set). */
static void opt_arm(const spellrun_t *r, missile_t *f, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int at,
                    int sfx) {
    if (!f) return;
    f->opt = 1;
    f->has_box = 1;
    f->box[0] = x0;
    f->box[1] = y0;
    f->box[2] = x1;
    f->box[3] = y1;
    f->strike_in = at;
    f->strike_for = 0;
    f->from_player = r->from_player;
    f->shooter = r->shooter;
    f->slot = r->slot;
    f->spell = r->spell;
    f->level = r->level;
    f->attack = r->attack;
    f->hit = r->hit;
    f->hit_fx = r->hit_fx;
    f->hit_sfx = sfx;
    fx_box(f, x0, y0, x1, y1);
}

/* A cast's flash on its caster (the box past the caster's corner). */
static missile_t *opt_flash(sf_game *g, const spellrun_t *r, int32_t folder, int32_t x, int32_t y) {
    missile_t *f = opt_fx(g, folder, x, y, 8, 0);
    if (f) fx_corner(f, r->rect);
    return f;
}

/* A strike nothing draws (Hell Fire's and Ice Blast's, kind -1): one tick,
 * the caster's box grown by 150 on every side. */
static void opt_burst(sf_game *g, const spellrun_t *r, int32_t x, int32_t y) {
    missile_t *f = world_new_fx(g->w, -1, x, y);
    if (!f) return;
    f->life = 1;
    opt_arm(r, f, r->rect[0] - 150, r->rect[1] - 150, r->rect[2] + 150, r->rect[3] + 150, 0, 20);
}

static int dir_of_angle(double ang) {
    return sf_geom_octant_of_angle(ang); /* 0x4140f0 */
}

/* The spot `d` units from (x, y) along `ang` (0x4140a0: both offsets cut toward zero). */
static void ahead(int32_t x, int32_t y, double ang, double d, int32_t *ox, int32_t *oy) {
    sf_geom_point_from_angle(x, y, ang, (int32_t)d, ox, oy);
}

/* An enemy's missile slot lets fly (0x45a2f0 -> the effect kinds 0..7, 0x429ec0 -> 0x42a300). The
 * record's kind is the slot's missile id; the OPTION it draws is 0, 1, 2, 3, 0, 0, 4, 0 for kinds
 * 0..7. The shot stands `missile_arg[2]` (the record's w48: 200, Phantoms 200) ahead of the enemy along the angle found
 * when the attack began and flies `missile_arg[1]` (w47: 50, Phantoms 60) a tick, drawn `missile_arg[0]` (w46: 250) high, until a wall
 * or a body, in a box of -30..30 (kind 6: -160..159); a landed blow plays clip 7 (kind 6: clip 20);
 * kinds 3 to 6 glow (light 0); kind 4 also sets off effect 20000 on the body, 5 the ice one and the
 * chill, 6 effect 21023, 7 the stone mark. Chapter 1's enemies all use kind 1. */
static void game_enemy_throw(sf_game *g, enemy_t *e, int32_t px, int32_t py) {
    (void)px;
    (void)py;
    int kind = e->es.missile_id;
    if (kind < 0 || kind > 7) return;
    spellrun_t c;
    memset(&c, 0, sizeof c);
    c.from_player = 0;
    c.shooter = (int)(e - g->w->enemies);
    c.slot = e->slot;
    c.spell = -1;
    /* The record's three words, as the original's arrow shows them (read from the option object in process memory: speed 50 a tick,
     * start 200 from the shooter, for the record 250, 50, 200): w46 is the draw height, w47 the speed, w48 the start distance. */
    int32_t speed = e->es.missile_arg[1] > 0 ? e->es.missile_arg[1] : 50;
    int32_t sx, sy;
    ahead(e->x, e->y, e->aim, (double)e->es.missile_arg[2], &sx, &sy);
    /* The record's body spark (word 0x22, 0x45a2f0): kinds 0, 4, 5 and 7 are one of 21007..21009,
     * the others one of 21000..21003; rolled as the object is made. */
    /* 0x45a78a rolls `0x5208 + (rand() & 3)` first and then every kind's case rolls again (the table at 0x45ac68: kind 0, 4, 5, 7
     * `% 3`, the rest `& 3`) and overwrites it: two draws a throw, the first one never used (confirmed against the draw trace) */
    (void)sf_rng_next(&sf_crt);
    uint32_t r = (uint32_t)sf_rng_next(&sf_crt);
    int32_t spark = kind == 0 || kind == 4 || kind == 5 || kind == 7 ? 21007 + (int32_t)(r % 3u)
                                                                       : 21000 + (int32_t)(r % 4u);
    if (kind == 2) {
        /* 0x42a300 case 2: a strip stands at the start spot for the length of its chart; its box is
         * set only for the cardinal directions 1, 3, 5 and 7 and the enemy's record passes 8, so it
         * strikes nothing (the trap's strip, game_trap, is the one that hurts). */
        int asset = get_opt_asset(g->w, g->gamedir, enemy_missile_folder(kind));
        missile_t *f = asset >= 0 ? world_new_fx(g->w, asset, sx, sy) : NULL;
        if (f) f->life = caf_len(&g->w->opt_cache[asset].caf, 0, 8);
        return;
    }
    missile_t *b = opt_shot(g, &c, enemy_missile_folder(kind), sx, sy, e->aim, speed, OPT_FOREVER, kind == 6 ? 160 : 30);
    if (!b) return;
    b->height = e->es.missile_arg[0];
    b->born_in_pass = 1; /* the arrow's first tick is the next one */
    b->hit_sfx = kind == 6 ? 20 : 7;
    b->pierce = 0;
    b->home_deg = 0;
    b->hit_fx = spark;
    b->extra_spark = 1; /* word 0x48 */
    b->hit_fx2 = kind == 4 ? 20000 : kind == 5 ? 21013 : kind == 6 ? 21023 : 0; /* word 0x4a: a second effect on the body */
    b->mark = kind == 5 ? SF_MARK_CHILL : kind == 7 ? SF_MARK_FREEZE : SF_MARK_NONE; /* word 3 */
    if (kind >= 3 && kind <= 6) b->light = 0; /* 0x42a300 sets the object's +0xc0 to 0 */
    b->layer_mask = arrow_layers(kind);
}
/* --test-foes: with the player fallen far away and the companion 250 units off, an enemy goes for the
 * companion (approach or blow); with no companion either it does not. Returns the enemies that did
 * (of the first six with a brain), restoring everything it touched. */
int game_foes_chase_test(sf_game *g, int32_t px, int32_t py) {
    int went = 0, tried = 0, idle_moved = 0;
    for (int i = 0; i < MAX_ENEMIES && tried < 6; i++) {
        enemy_t *e = &g->w->enemies[i];
        if (!e->active || e->hole || !e->brain || !e->has_es || e->asset_idx < 0 || e->state == ST_DEAD) continue;
        tried++;
        enemy_t saved = *e;
        partner_t psaved = g->partner;
        int down0 = g->player_down;
        const sf_caf *caf = &g->w->enemy_cache[e->asset_idx].caf;
        int32_t fx = e->x + 20000, fy = e->y;
        g->player_down = 1;
        (void)px;
        (void)py;
        g->partner.active = 1;
        g->partner.passive = 0;
        g->partner.hp = 100;
        g->partner.x = e->x + 250;
        g->partner.y = e->y;
        double d0 = 250.0, best = d0;
        int hurt = 0;
        for (int t = 0; t < 150; t++) {
            enemy_tick(g, e, caf, fx, fy, NULL);
            double dx = (double)e->x - g->partner.x, dy = (double)e->y - g->partner.y;
            double d = sqrt(dx * dx + dy * dy);
            if (d < best) best = d;
            hurt |= g->partner.hp < 100 || e->state == ST_ATK;
        }
        int ok = best < d0 - 60.0 || hurt;
        *e = saved;
        g->partner.active = 0; /* no companion, no player: nobody to go for */
        int idle_atk = 0;
        for (int t = 0; t < 150; t++) {
            enemy_tick(g, e, caf, fx, fy, NULL);
            idle_atk |= e->state == ST_ATK;
        }
        ok = ok && !idle_atk;
        double mx = (double)e->x - saved.x, my = (double)e->y - saved.y;
        idle_moved += sqrt(mx * mx + my * my) > 400.0;
        *e = saved;
        g->partner = psaved;
        g->player_down = down0;
        for (int k = 0; k < MAX_MISSILES; k++) g->w->missiles[k].m.active = 0, g->w->missiles[k].kind = MS_FX, g->w->missiles[k].life = 0;
        fprintf(stderr, "foes chase: enemy %d (%s): closes on the companion to %d of 250 / %s\n", i, saved.name,
                (int)best, ok ? "goes for it" : "does not");
        went += ok;
    }
    fprintf(stderr, "foes chase: %d of %d went for the companion while the player was down, %d wandered far with nobody: %s\n",
            went, tried, idle_moved, tried == 0 || went > 0 ? "ok" : "WRONG");
    return tried != 0 && went == 0;
}


/* --test-foes: every enemy missile kind through game_enemy_throw, against the record 0x45a2f0 and
 * 0x42a300 build; and the target search. Returns the number of wrong results. */
int game_foes_test(sf_game *g, enemy_t *e, int32_t px, int32_t py) {
    int bad = 0;
    int saved_id = e->es.missile_id, saved_slot = e->slot;
    double saved_aim = e->aim;
    e->slot = 0;
    e->aim = 0.0;
    for (int kind = 0; kind < 8; kind++) {
        for (int i = 0; i < MAX_MISSILES; i++) g->w->missiles[i].m.active = 0, g->w->missiles[i].kind = MS_FX, g->w->missiles[i].life = 0;
        e->es.missile_id = kind;
        game_enemy_throw(g, e, px, py);
        const missile_t *b = NULL, *f = NULL;
        for (int i = 0; i < MAX_MISSILES; i++) {
            if (!missile_live(&g->w->missiles[i])) continue;
            if (g->w->missiles[i].kind == MS_SHOT) b = &g->w->missiles[i];
            else f = &g->w->missiles[i];
        }
        if (kind == 2) {
            int ok = !b && f && !f->has_box && f->strike_in < 0;
            fprintf(stderr, "foes kind 2: strip %s (stands, strikes nothing)\n", ok ? "ok" : "WRONG");
            bad += !ok;
            continue;
        }
        if (!b) {
            fprintf(stderr, "foes kind %d: no missile (art missing?)\n", kind);
            continue;
        }
        int fx_ok = kind == 6 || kind == 3 || kind == 1 || kind == 2 ? b->hit_fx >= 21000 && b->hit_fx <= 21003
                                                                      : b->hit_fx >= 21007 && b->hit_fx <= 21009;
        int fx2_ok = b->hit_fx2 == (kind == 4 ? 20000 : kind == 5 ? 21013 : kind == 6 ? 21023 : 0);
        int mark_ok = b->mark == (kind == 5 ? SF_MARK_CHILL : kind == 7 ? SF_MARK_FREEZE : SF_MARK_NONE);
        int light_ok = (b->light == 0) == (kind >= 3 && kind <= 6);
        fprintf(stderr, "foes kind %d: spark %d, second %d, mark %d, light %d, half %d: %s\n", kind, (int)b->hit_fx,
                (int)b->hit_fx2, b->mark, b->light, (int)b->half, fx_ok && fx2_ok && mark_ok && light_ok ? "ok" : "WRONG");
        bad += !(fx_ok && fx2_ok && mark_ok && light_ok);
    }
    for (int i = 0; i < MAX_MISSILES; i++) g->w->missiles[i].m.active = 0, g->w->missiles[i].kind = MS_FX, g->w->missiles[i].life = 0;
    e->es.missile_id = saved_id;
    e->slot = saved_slot;
    e->aim = saved_aim;

    /* The hurt routine's tail (0x443cb0) on the player: a landed blow leaves its spark on the body,
     * a missile its two effects, and word 0x48 adds a third 20 % of the time; a miss leaves none. */
    {
        int32_t hit0 = e->es.hit[0];
        int trials = 400, landed = 0, sparks = 0, extra = 0, miss_sparks = 0, mfx = 0, mlanded = 0;
        sf_rng_seed(&sf_crt, 777);
        for (int t = 0; t < trials; t++) {
            for (int i = 0; i < MAX_MISSILES; i++) g->w->missiles[i].m.active = 0, g->w->missiles[i].kind = MS_FX, g->w->missiles[i].life = 0;
            e->es.hit[0] = 9999;
            g->enemy_landed = 0;
            game_enemy_hits(g, e, 0);
            int n = 0;
            for (int i = 0; i < MAX_MISSILES; i++) n += missile_live(&g->w->missiles[i]) && g->w->missiles[i].follow == 1 && !g->w->missiles[i].miss;
            if (g->enemy_landed) {
                landed++;
                sparks += n >= 1;
                extra += n >= 2;
            } else miss_sparks += n;
        }
        e->es.hit[0] = hit0;
        /* a kind-4 missile (two effects) on the player */
        e->es.missile_id = 4;
        e->slot = 0;
        e->es.hit[0] = 9999;
        for (int t = 0; t < 100; t++) {
            for (int i = 0; i < MAX_MISSILES; i++) g->w->missiles[i].m.active = 0, g->w->missiles[i].kind = MS_FX, g->w->missiles[i].life = 0;
            game_enemy_throw(g, e, px, py);
            const missile_t *b = NULL;
            for (int i = 0; i < MAX_MISSILES; i++)
                if (missile_live(&g->w->missiles[i]) && g->w->missiles[i].kind == MS_SHOT) b = &g->w->missiles[i];
            if (!b) break;
            missile_t copy = *b;
            copy.m.active = 0;
            for (int i = 0; i < MAX_MISSILES; i++) g->w->missiles[i].m.active = 0, g->w->missiles[i].kind = MS_FX, g->w->missiles[i].life = 0;
            game_shot_on_player(g, &copy);
            int n = 0;
            for (int i = 0; i < MAX_MISSILES; i++) n += missile_live(&g->w->missiles[i]) && g->w->missiles[i].follow == 1 && !g->w->missiles[i].miss;
            mlanded++;
            mfx += n >= 2;
        }
        for (int i = 0; i < MAX_MISSILES; i++) g->w->missiles[i].m.active = 0, g->w->missiles[i].kind = MS_FX, g->w->missiles[i].life = 0;
        e->es.hit[0] = hit0;
        e->es.missile_id = saved_id;
        e->slot = saved_slot;
        int sok = landed > 300 && sparks == landed && miss_sparks == 0 && extra * 100 >= landed * 10 && extra * 100 <= landed * 35;
        int mok = mlanded == 0 || mfx * 100 >= mlanded * 90; /* a roll that misses leaves none: about 98 % land */
        fprintf(stderr, "foes player sparks: %d of %d blows landed, %d with a spark, %d with the extra one (about 20 %%), %d on misses: %s\n",
                landed, trials, sparks, extra, miss_sparks, sok ? "ok" : "WRONG");
        fprintf(stderr, "foes player missile: %d of %d landed missiles left both body effects: %s\n", mfx, mlanded, mok ? "ok" : "WRONG");
        bad += !sok + !mok;
    }

    /* The target search, 0x459500: players first (alive), the companion only when none qualifies. */
    int32_t tx, ty;
    int down0 = g->player_down, pas0 = g->partner.passive, act0 = g->partner.active, hp0 = g->partner.hp;
    int32_t pxs = g->partner.x, pys = g->partner.y;
    g->partner.active = 1;
    g->partner.hp = 100;
    g->partner.passive = 0;
    g->partner.x = e->x + 40;
    g->partner.y = e->y;
    g->player_down = 0;
    int w1 = enemy_pick(g, e, e->x + 60, e->y, 0, 200, &tx, &ty);
    int w2 = enemy_pick(g, e, e->x + 5000, e->y, 0, 200, &tx, &ty);
    g->player_down = 1;
    int w3 = enemy_pick(g, e, e->x + 60, e->y, 0, 200, &tx, &ty);
    int w3x = tx == g->partner.x;
    g->partner.passive = 1;
    int w4 = enemy_pick(g, e, e->x + 60, e->y, 0, 200, &tx, &ty);
    g->partner.passive = 0;
    g->partner.hp = 0;
    int w5 = enemy_pick(g, e, e->x + 60, e->y, 0, 200, &tx, &ty);
    int ok = w1 == 1 && w2 == 2 && w3 == 2 && w3x && w4 == 0 && w5 == 0;
    fprintf(stderr, "foes pick: player %d, far player -> companion %d, player down %d, passive %d, knocked out %d: %s\n",
            w1, w2, w3, w4, w5, ok ? "ok" : "WRONG");
    bad += !ok;
    g->player_down = down0;
    g->partner.passive = pas0;
    g->partner.active = act0;
    g->partner.hp = hp0;
    g->partner.x = pxs;
    g->partner.y = pys;
    return bad;
}

static void run_sfx(sf_game *g, int id, int32_t x, int32_t y) {
    if (g->au) audio_play_sfx_at(g->au, id, 0.7f, g->px, g->py, x, y, 0);
}

enum {
    DS_FLASH = 11000027, DS_SCYTHE = 10000080, DS_BLADE = 10000081, DS_BLADE_LIFE = 90,
    SB_FLASH = 11000100, SB_BLADE = 10000090, SB_LIFE = 7,
    ES_FLASH = 11000210, ES_ORB = 10000100, ES_EVERY = 4,
    FS_LIFE = 90,
    PL_BOLT = 10000030, /* Plasma's and Lightning Storm's bolt, with 10000031 and 10000032 */
    MJ_BLAST = 10000111,
};

/* Elemental Strike's four blasts where an orb ended, one every 4 ticks:
 * fire, ice, lightning, earth. Only the ice and the earth (the even ones)
 * strike, on their first tick, every body in -240..239. */
static void es_blast(sf_game *g, const spellrun_t *r, int stage, int32_t x, int32_t y) {
    static const int32_t folder[5] = { 0, 12000000, 11000033, 10000030, 10000060 };
    static const int32_t hit_fx[5] = { 0, 20000, 21013, 20005, 21000 };
    missile_t *f = opt_fx(g, folder[stage], x, y, 8, 0);
    fx_box(f, -240, -240, 239, 239);
    if (f) f->light = 1; /* the stage object, not the two bolt graphics of stage 3 */
    if (f && stage % 2 == 0) {
        opt_arm(r, f, -240, -240, 239, 239, 0, 20);
        f->hit_fx = hit_fx[stage];
    }
    if (stage == 3) { /* the lightning's other two parts, which do not strike */
        fx_box(opt_fx(g, 10000031, x, y, 8, 0), -240, -240, 239, 239);
        fx_box(opt_fx(g, 10000032, x, y, 8, 0), -240, -240, 239, 239);
    }
    if (stage == 4) {
        run_sfx(g, 0x16, x, y);
        game_spell_shake(g, x, y);
    }
    run_sfx(g, 0x13, x, y);
}

/* Plasma's and Lightning Storm's bolt on a spot (0x42b540, 0x42e240):
 * 10000030 on one of its four animations, striking every body in
 * -100..100 on its first tick, and 10000031, 10000032 that do not. */
static void run_bolt(sf_game *g, const spellrun_t *r, int32_t x, int32_t y) {
    missile_t *f = opt_fx_anim(g, PL_BOLT, x, y, (int)(sf_rng_next(&sf_crt) % 4u), 8, 0);
    opt_arm(r, f, -100, -100, 100, 100, 0, 0);
    fx_box(opt_fx(g, PL_BOLT + 1, x, y, 8, 0), -100, -100, 100, 100);
    missile_t *l = opt_fx(g, PL_BOLT + 2, x, y, 8, 0);
    fx_box(l, -100, -100, 100, 100);
    if (l) l->light = 0; /* 0x9896a0 is the one piece that glows */
}

/* Keeps track of the run's i'th missile: 1 while it flies (its spot noted
 * in orb_x/orb_y), 0 once it is gone. */
static int run_orb_flies(sf_game *g, spellrun_t *r, int i) {
    const missile_t *b = r->orb_slot[i] >= 0 ? &g->w->missiles[r->orb_slot[i]] : NULL;
    if (b && missile_live(b) && b->run == (int)(r - g->w->runs) + 1 && b->orb == i) {
        r->orb_x[i] = sf_missile_x(&b->m);
        r->orb_y[i] = sf_missile_y(&b->m);
        return 1;
    }
    return 0;
}

static void run_orb_mark(sf_game *g, spellrun_t *r, int i, missile_t *b, int32_t sx, int32_t sy) {
    r->orb_slot[i] = b ? (int)(b - g->w->missiles) : -1;
    r->orb_x[i] = sx;
    r->orb_y[i] = sy;
    if (!b) return;
    b->run = (int)(r - g->w->runs) + 1;
    b->orb = i;
}

/* Fire Ball, Ice Bolt, Medusa and Mud Javelin (0x42ae40, 0x42b1c0, the
 * inline 10014 and 10016): a flash on the caster when made, then at the
 * wait one missile 180 ahead along the aim, flying until a wall or a body.
 * Mud Javelin's ends in a blast that strikes every body in -240..239 on
 * its 5th tick. */
static void run_missile(sf_game *g, spellrun_t *r, int32_t speed) {
    const sf_spell_look *look = sf_spell_look_of(r->spell);
    int mud = r->spell == SF_SPELL_MUD_JAVELIN;
    if (r->age == 0 && look->flash >= 0) opt_flash(g, r, look->flash, r->x, r->y);
    if (r->age == r->delay) {
        int32_t sx, sy;
        ahead(r->x, r->y, r->aim, 180.0, &sx, &sy);
        missile_t *b = opt_shot(g, r, look->missile, sx, sy, r->aim, speed, OPT_FOREVER, mud ? 80 : 50);
        if (b) b->light = 0;
        run_orb_mark(g, r, 0, b, sx, sy);
        run_sfx(g, r->spell == SF_SPELL_ICE_BOLT ? 0x5e : r->spell == SF_SPELL_MEDUSA ? 0x16 : 0x13, sx, sy);
        if (!mud) r->active = 0;
        return;
    }
    if (!mud || r->age < r->delay || run_orb_flies(g, r, 0)) return;
    missile_t *f = opt_fx(g, look->impact, r->orb_x[0], r->orb_y[0], 8, 0);
    opt_arm(r, f, -240, -240, 239, 239, 5, 20);
    run_sfx(g, 0x16, r->orb_x[0], r->orb_y[0]);
    game_spell_shake(g, r->orb_x[0], r->orb_y[0]);
    r->active = 0;
}

/* One tick of a spell at work; age 0 is the cast. Clears r->active when
 * nothing is left for it to do. */
static void run_step(sf_game *g, spellrun_t *r) {
    sf_world *w = g->w;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    const double tau = 6.283184;
    if (r->from_player) { /* the engine reads its owner's spot each time */
        r->x = g->px;
        r->y = g->py;
    } else if (r->shooter >= 0 && r->shooter < MAX_ENEMIES) {
        const enemy_t *e = &w->enemies[r->shooter];
        /* a corpse is still an object with a spot; one that has gone from the map's list leaves
         * (0, 0), the locals' value (0x42ae40 and every handler) */
        r->x = e->active ? e->x : 0;
        r->y = e->active ? e->y : 0;
    }
    int32_t speed = sf_spell_speed(tbd, r->spell, r->level);
    int since = r->age - r->delay; /* ticks since the wait ended */
    switch (r->spell) {
    case SF_SPELL_FIRE_BALL:
    case SF_SPELL_ICE_BOLT:
    case SF_SPELL_MEDUSA:
    case SF_SPELL_MUD_JAVELIN:
        run_missile(g, r, speed);
        break;
    case SF_SPELL_FLAME_STRIKE: /* N homing fire balls around the aim */
        if (r->age == 0) opt_flash(g, r, sf_spell_look_of(r->spell)->flash, r->x, r->y);
        if (since != 0) break;
        int32_t sx = r->x, sy = r->y;
        for (int i = 0; i < r->n; i++) {
            double ang = r->aim - (double)i * (tau / r->n);
            ahead(r->x, r->y, ang, 180.0, &sx, &sy);
            missile_t *b = opt_shot(g, r, sf_spell_look_of(r->spell)->missile, sx, sy, ang, speed, FS_LIFE, 80);
            if (b) {
                b->home = r->target;
                b->home_mode = 1;
                b->light = 0;
            }
        }
        run_sfx(g, 0x13, sx, sy); /* on the last start spot (0x42d6e0) */
        r->active = 0;
        break;
    case SF_SPELL_PLASMA: /* a bolt every 4 ticks, 200 further each time */
    case SF_SPELL_EARTH_SPEARS: { /* a spear every 8 ticks, 300 further */
        int plasma = r->spell == SF_SPELL_PLASMA, every = plasma ? 4 : 8;
        int half = plasma ? 100 : 150;
        if (since >= 0 && since % every == 0) {
            int32_t x, y;
            ahead(r->ox, r->oy, r->aim, (plasma ? 200.0 : 300.0) * r->k + 250.0, &x, &y);
            /* 0x4145b0 with mask 2 (walls, scenery, judge cells; exact rectangles) */
            if (!sf_nav_area_free(&w->nav, (const int32_t[2]){ x, y }, (const int32_t[4]){ -half, -half, half, half }, 0, NULL, 0, 0))
                r->stop[0] = 1; /* a wall ends the line */
            if (!r->stop[0] && plasma) {
                run_bolt(g, r, x, y);
                run_sfx(g, 0x15, x, y);
            } else if (!r->stop[0]) {
                opt_arm(r, opt_fx(g, sf_spell_look_of(r->spell)->missile, x, y, 8, 0), -150, -150, 150, 150, 0, 0);
                run_sfx(g, 0x16, x, y);
                game_spell_shake(g, x, y);
            }
            r->k++;
        }
        if (r->age + 1 >= r->delay + every * r->n) r->active = 0;
        break;
    }
    case SF_SPELL_LIGHTNING_STORM: /* four rings of N bolts, 4 ticks apart */
        if (since >= 0 && since % 4 == 0) {
            int32_t x = r->ox, y = r->oy; /* the last lane's spot stays for the sound */
            for (int j = 0; j < r->n; j++) {
                ahead(r->ox, r->oy, r->aim + (double)j * tau / r->n, 200.0 * r->k + 350.0, &x, &y);
                if (!sf_nav_area_free(&w->nav, (const int32_t[2]){ x, y }, (const int32_t[4]){ -100, -100, 100, 100 }, 0, NULL, 0, 0))
                    r->stop[j] = 1; /* this lane meets a wall */
                if (!r->stop[j]) run_bolt(g, r, x, y);
            }
            run_sfx(g, 0x15, x, y); /* at the last lane computed, stopped or not (0x42e240) */
            r->k++;
        }
        if (r->age + 1 >= r->delay + 16) r->active = 0;
        break;
    case SF_SPELL_HELL_FIRE: /* flames on the caster, then one blow around it */
        if (r->age == 3) {
            missile_t *f = opt_fx(g, sf_spell_look_of(r->spell)->flash, r->x, r->y, 8, 0);
            if (f) { /* 0x989682: the caster's own box, status 0x80 */
                fx_box(f, r->rect[0], r->rect[1], r->rect[2], r->rect[3]);
                f->under = 2;
            }
        }
        if (since != 0) break;
        {
            int32_t fire = sf_spell_look_of(r->spell)->missile;
            int a = get_opt_asset(w, g->gamedir, fire);
            int len = a >= 0 ? caf_len(&w->opt_cache[a].caf, 1, 8) : 0;
            missile_t *f1 = opt_fx_anim(g, fire, r->x, r->y, 1, 8, len);
            missile_t *f0 = opt_fx_anim(g, fire, r->x, r->y, 0, 8, len);
            if (f1) f1->height = SF_MISSILE_SPELL_HEIGHT;
            if (f0) f0->height = SF_MISSILE_SPELL_HEIGHT;
            fx_box(f1, r->rect[0] - 1, r->rect[1] - 1, r->rect[0] - 1, r->rect[1] - 1); /* behind the caster */
            if (f0) fx_corner(f0, r->rect);
        }
        opt_burst(g, r, r->x, r->y);
        /* 0x42a860 asks for the shake only within 3000 of the player (0x412690 itself allows 4000) */
        game_spell_shake(g, r->x, r->y);
        run_sfx(g, 0x1d, r->x, r->y);
        run_sfx(g, 0x17, r->x, r->y);
        r->active = 0;
        break;
    case SF_SPELL_ICE_BLAST: { /* its own clock: the wait is not read */
        const sf_spell_look *look = sf_spell_look_of(r->spell);
        if (r->age == 3) {
            r->ox = r->x; /* the spot is the caster's on tick 3 */
            r->oy = r->y;
            opt_flash(g, r, look->flash, r->ox, r->oy);
        }
        int len = r->end_len;
        if (r->age == len) {
            missile_t *f = opt_flash(g, r, look->missile, r->ox, r->oy);
            if (f) f->height = SF_MISSILE_SPELL_HEIGHT;
        }
        if (r->age == len + 4) {
            opt_burst(g, r, r->ox, r->oy);
            game_spell_shake(g, r->ox, r->oy);
        }
        if (r->age == len + 15) {
            missile_t *f = opt_flash(g, r, look->impact, r->ox, r->oy);
            if (f) {
                f->height = SF_MISSILE_SPELL_HEIGHT;
                f->under = 2; /* 0x9896b4: status 0x80 */
            }
        }
        if (r->age >= len + 4 && r->age <= len + 22 && (r->age - len - 4) % 3 == 2) run_sfx(g, 0x16, r->ox, r->oy);
        if (r->age + 1 >= len + 22) r->active = 0;
        break;
    }
    case SF_SPELL_DREAD_DEATHSCYTHE: {
        int32_t div = tbd ? sf_tbd_get_int(sf_tbd_find(tbd, 204), 0, 29, 8) : 8;
        int32_t lx = r->x, ly = r->y; /* the last blade's start, for the sound */
        for (int i = 0; i < r->n; i++) {
            double a = r->aim + sf_spell_fan_angle(r->n, i, div);
            int d = dir_of_angle(a);
            int32_t x, y;
            if (r->age == 0) { /* the scythes stand 150 ahead until the blades go */
                ahead(r->x, r->y, a, 150.0, &x, &y);
                missile_t *f = opt_fx(g, DS_SCYTHE, x, y, d, r->delay);
                if (f) {
                    fx_half(f, 50);
                    f->height = r->from_player ? SF_MISSILE_SPELL_HEIGHT : 0; /* the cast's own height (record +0x24): 0x45ac90 gives an enemy's 0 */
                }
            }
            if (since != 0) continue;
            ahead(r->x, r->y, a, 180.0, &x, &y);
            lx = x;
            ly = y;
            missile_t *b = opt_shot(g, r, DS_BLADE, x, y, a, speed, DS_BLADE_LIFE, 50);
            if (!b) continue;
            b->light = 0;
            b->hit_fx = 21021; /* the blade's two marks on the body, on its facing */
            b->hit_fx2 = 21022;
            b->hit_chart = d + 1;
        }
        if (r->age == 0) opt_flash(g, r, DS_FLASH, r->x, r->y);
        if (since == 0) {
            run_sfx(g, 0x5e, lx, ly); /* on the last start spot (0x42db10) */
            r->active = 0;
        }
        break;
    }
    case SF_SPELL_ELEMENTAL_STRIKE: {
        if (r->age == 0) opt_flash(g, r, ES_FLASH, r->x, r->y);
        if (since == 0) {
            int life = 25, a = get_opt_asset(w, g->gamedir, ES_ORB);
            if (a >= 0) life = caf_len(&w->opt_cache[a].caf, 0, 8);
            int32_t sx = r->x, sy = r->y;
            for (int i = 0; i < r->n; i++) {
                double ang = r->aim - (double)i * (tau / r->n);
                ahead(r->x, r->y, ang, 180.0, &sx, &sy);
                missile_t *b = opt_shot(g, r, ES_ORB, sx, sy, ang, speed, life, 80);
                run_orb_mark(g, r, i, b, sx, sy);
                if (b) {
                    b->light = 0;
                    b->home = r->target;
                    b->home_mode = 1;
                    b->cadence_pm = (speed * 1000) / 30;
                }
            }
            run_sfx(g, 0x13, sx, sy); /* on the last start spot (0x42eeb0) */
        }
        if (since > 0)
            for (int i = 0; i < r->n; i++) /* follow each orb; where it ends, the blasts begin */
                if (r->stage[i] == 0 && !run_orb_flies(g, r, i)) r->stage[i] = 1;
        int done = since >= 0;
        for (int i = 0; i < r->n; i++) {
            if (r->stage[i] == 0) {
                done = 0;
                continue;
            }
            if (r->stage[i] < 5 && r->count[i] % ES_EVERY == 0)
                es_blast(g, r, r->stage[i]++, r->orb_x[i], r->orb_y[i]);
            r->count[i]++;
            if (r->stage[i] < 5) done = 0;
        }
        if (done) r->active = 0;
        break;
    }
    default:
        r->active = 0;
        break;
    }
    r->age++;
}


/* The spell object of a cast c: Sonic Blade's blade at once (the swing's
 * blow), every other one a run that waits c->delay ticks. Returns 0 if
 * something was made. */
static int game_cast_own(sf_game *g, const spellrun_t *c, int32_t tx, int32_t ty) {
    sf_world *w = g->w;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    if (c->spell == SF_SPELL_SONIC_BLADE) { /* one blade, 200 ahead, 7 ticks */
        double a = c->aim;
        int32_t sx, sy;
        ahead(c->x, c->y, a, 200.0, &sx, &sy);
        missile_t *b = opt_shot(g, c, SB_BLADE, sx, sy, a, sf_spell_speed(tbd, c->spell, c->level), SB_LIFE, 80);
        if (!b) return -1;
        b->light = 0;
        b->born_in_pass = c->from_player; /* made by the player's swing inside the object pass: first ticked next tick, as a bolt */
        b->hit_all = 1;
        b->hit_chart = dir_of_angle(a) + 1;
        b->hit_sfx = 0x9b;
        /* the swing's own flash (effect 21025) is raised on the state's first tick (sfplay; game_player_cast for
         * the hooks); the blow's clip 0x9a goes off here (0x43e5e0, FUN_004456d0(0, 0x9a)) */
        if (c->from_player) run_sfx(g, 0x9a, c->x, c->y);
        return 0;
    }
    spellrun_t *r = NULL;
    for (int i = 0; i < MAX_RUNS && !r; i++)
        if (!w->runs[i].active) r = &w->runs[i];
    if (!r) return -1;
    *r = *c;
    r->active = 1;
    r->owner = w->maker;
    r->eff_serial = ++w->effect_serial;
    r->n = sf_spell_count(tbd, c->spell, c->level);
    if (r->n > MAX_ORBS) r->n = MAX_ORBS;
    r->ox = c->x; /* the object's own spot (ints 0x12/0x13): the caster's at the cast */
    r->oy = c->y;
    if (c->spell == SF_SPELL_ICE_BLAST) {
        int a = get_opt_asset(w, g->gamedir, sf_spell_look_of(c->spell)->flash);
        r->end_len = a >= 0 ? caf_len(&w->opt_cache[a].caf, 0, 8) : 8;
    }
    if ((c->spell == SF_SPELL_ELEMENTAL_STRIKE || c->spell == SF_SPELL_FLAME_STRIKE) && c->from_player) {
        int64_t best = 200 * 200; /* the orbs seek the enemy clicked on */
        for (int k = 0; k < MAX_ENEMIES; k++) {
            const enemy_t *e = &w->enemies[k];
            if (!e->active || e->state == ST_DEAD) continue;
            int64_t dx = (int64_t)e->x - tx, dy = (int64_t)e->y - ty;
            if (dx * dx + dy * dy <= best) {
                best = dx * dx + dy * dy;
                r->target = k + 1;
            }
        }
    }
    for (int i = 0; i < MAX_ORBS; i++) r->orb_slot[i] = -1;
    return 0; /* the object's first tick is the world's (0x45e1e0), not the cast's */
}

/* ---- casting ---- */

/* Makes the spell object of `spell` cast from (x, y) at (tx, ty); it acts
 * after `delay` ticks. attack and hit are the cast's own power and hit
 * rate. Returns 0 if something was made. */
static int game_cast(sf_game *g, int from_player, int shooter, int slot, int spell, int level, int delay,
                     int32_t attack, int32_t hit, int32_t x, int32_t y, int32_t tx, int32_t ty, int dir,
                     const double *aim) {
    static const int8_t step[8][2] = { /* a world step per facing (sf_world_dir8's inverse) */
        { 1, 1 }, { 1, 0 }, { 1, -1 }, { 0, -1 }, { -1, -1 }, { -1, 0 }, { -1, 1 }, { 0, 1 },
    };
    sf_spell_shape shape = sf_spell_look_of(spell)->shape;
    if (shape == SF_SPELL_NONE || shape == SF_SPELL_SELF) return -1;
    spellrun_t c;
    memset(&c, 0, sizeof c);
    c.spell = spell;
    c.delay = delay > 0 ? delay : 0;
    c.from_player = from_player;
    c.shooter = shooter;
    c.slot = slot;
    c.level = level;
    c.attack = attack;
    c.hit = hit;
    /* The record's hit effect: only the states that pick 21000 + rand % 4 draw (the player's Earth
     * Spears 0x43e000, Mud Javelin 0x43ecf0, Elemental Strike 0x43f2e0; an enemy's record,
     * 0x45ac90, for Earth Spears only). Every other cast draws nothing. */
    int draws = spell == SF_SPELL_EARTH_SPEARS ||
                (from_player && (spell == SF_SPELL_MUD_JAVELIN || spell == SF_SPELL_ELEMENTAL_STRIKE));
    c.hit_fx = sf_spell_hit_effect(spell, from_player, draws ? (uint32_t)sf_rng_next(&sf_crt) : 0u);
    c.x = x;
    c.y = y;
    if (from_player) {
        memcpy(c.rect, PLAYER_RECT, sizeof c.rect);
    } else if (shooter >= 0 && shooter < MAX_ENEMIES) {
        memcpy(c.rect, g->w->enemies[shooter].rect, sizeof c.rect);
    }
    int64_t dx = (int64_t)tx - x, dy = (int64_t)ty - y;
    if (dx == 0 && dy == 0) {
        dx = step[dir & 7][0];
        dy = step[dir & 7][1];
    }
    c.aim = aim ? *aim : atan2(-(double)dy, (double)dx);
    return game_cast_own(g, &c, tx, ty);
}

/* A learned spell OpenSF knows how to cast. */
int game_spell_ok(const sf_game *g, int spell) {
    return spell >= 0 && spell < SF_PSTAT_NSPELLS && g->ps.spell_flags[spell] != 0 &&
           sf_spell_look_of(spell)->shape != SF_SPELL_NONE;
}

/* The spell a right click casts at first: the first usable quick slot,
 * else the first usable spell learned. -1 if none. */
int game_first_spell(const sf_game *g) {
    for (int i = 0; i < SF_PSTAT_NQUICK; i++)
        if (game_spell_ok(g, g->ps.quick[i])) return g->ps.quick[i];
    for (int i = 0; i < SF_PSTAT_NSPELLS; i++)
        if (game_spell_ok(g, i)) return i;
    return -1;
}

int game_mp_adjust(const sf_game *g, int raw) { return g ? (int)sf_pstat_mp_cost(g->eq, raw) : raw; }

/* MP the spell costs now; -1 if it cannot be cast at all. */
int game_spell_cost(const sf_game *g, int spell, int *level) {
    if (!game_spell_ok(g, spell)) return -1;
    int lv = sf_pstat_spell_cast_level(g->eff, g->ps.spell_level[spell], g->power_ticks > 0);
    sf_spell_params sp;
    sf_spell_params_get(g->items->has_tbd ? &g->items->tbd : NULL, spell, lv, &sp);
    if (level) *level = lv;
    return (int)sf_pstat_mp_cost(g->eq, sp.mp > 0 ? sp.mp : 1);
}

/* The effect 21031 (0x5227, handled inline by 0x429ec0): the fire 10000000 twice (animations 1
 * and 0, height 200), the screen shake, clips 0x1d and 0x17. */
static void game_blast_fx(sf_game *g, int32_t x, int32_t y) {
    const int32_t fire = 10000000;
    int a = get_opt_asset(g->w, g->gamedir, fire);
    int len = a >= 0 ? caf_len(&g->w->opt_cache[a].caf, 1, 8) : 0;
    missile_t *f1 = opt_fx_anim(g, fire, x, y, 1, 8, len);
    missile_t *f0 = opt_fx_anim(g, fire, x, y, 0, 8, len);
    /* 0x429ec0, effect 0x5227: both parts R 500, G 500, B 1200; the first one's box ends at (-2, -2), behind the
     * companion, the second's is (1, 1, 2, 2), before it */
    for (int k = 0; k < 2; k++) {
        missile_t *f = k ? f0 : f1;
        if (!f) continue;
        f->height = SF_MISSILE_SPELL_HEIGHT;
        f->tint[0] = f->tint[1] = 500;
        f->tint[2] = 1200;
        if (k) fx_box(f, 1, 1, 2, 2);
        else fx_box(f, -1, -1, -2, -2);
    }
    game_spell_shake(g, x, y);
    run_sfx(g, 0x1d, x, y);
    run_sfx(g, 0x17, x, y);
}

/* The Explosion's cast frame (the cell with status 0x40 of the player's cast): the companion is
 * ordered to jump to the click's ground point and blast there (order 6, 0x44xxxx). Refused, with
 * the cast still played and its MP spent, during the order cooldown, in state 7, 9 or 10, or
 * when its box does not fit on the point. */
static int game_explosion(sf_game *g, int32_t tx, int32_t ty) {
    partner_t *pt = &g->partner;
    if (!pt->active || pt->hp < 0) return 0; /* 0x43ff48: the original refuses only HP < 0 */
    if (sf_partner_ai_order_explosion(&pt->ai, tx, ty, &g->w->nav)) {
        partner_sync_fields(pt);
        if (g->net_mode) pnet_companion_order(g, SF_PT_ORD_EXPLOSION);
    }
    return 1;
}

/* The blast of state 10 (0x461c40, at the anim-7 cell with status 0x40): effect 21031 on the
 * companion, then every enemy in the 640 x 640 box that the companion's hit roll (its own hit
 * against the enemy's evasion) reaches is hurt by a magical record of the owner's: power 1 (so
 * 1 damage after the magic defense, whatever the table says: T17[20] is 0 and the record's
 * word 4 is the literal 1), the element of table 19 row 20, the stagger of tables 70.. row 20 at
 * the level of the *Elemental Strike* slot (0x451e60(owner, 0x15) beside the table row 0x14:
 * the original's quirk, kept), and the hit effect 21000 + rand % 4. */
static void game_explosion_blast(sf_game *g, int32_t half, int *kills, sf_audio *au) {
    partner_t *pt = &g->partner;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    int32_t cx = pt->ai.x, cy = pt->ai.y;
    int lv = sf_pstat_spell_cast_level(g->eff, g->ps.spell_level[SF_SPELL_ELEMENTAL_STRIKE],
                                       g->power_ticks > 0);
    game_blast_fx(g, cx, cy);
    int32_t fx = 21000 + (int32_t)(sf_rng_next(&sf_crt) % 4u);
    int ord[MAX_ENEMIES];
    world_enemy_order(g->w, ord);
    for (int oi = 0; oi < MAX_ENEMIES; oi++) {
        const int i = ord[oi];
        enemy_t *e = &g->w->enemies[i];
        if (!e->active || e->state == ST_DEAD || e->hp <= 0) continue;
        if (!partner_box_hits(g, e, cx, cy, half)) continue;
        if (e->has_es && !sf_combat_roll_hit(&sf_crt, pt->st.hit, e->es.evasion)) continue;
        if (tbd) sf_pstat_spell_use(&g->ps, tbd, SF_SPELL_EXPLOSION); /* the record's word 0x49 = 20 */
        sf_stagger_attack a;
        int spell_elem = sf_combat_spell_stagger(tbd, SF_SPELL_EXPLOSION, lv,
                                                 e->has_es ? e->es.element : 0, &a);
        int dmg = e->has_es ? sf_combat_spell_hits_enemy(&sf_crt, 1, spell_elem, e->es.element,
                                                         e->es.m_defense)
                            : 1;
        double dx = (double)e->x - cx, dy = (double)e->y - cy;
        game_body_fx(g, fx, -1, 0, e->x, e->y);
        g->kill_by_partner = 1;
        int died = game_strike_dmg_ex(g, e, dmg, dx, dy, sqrt(dx * dx + dy * dy), &a, 0);
        g->kill_by_partner = 0;
        if (died && kills) (*kills)++;
    }
    (void)au;
}

/* The player's cast lands: MP spent, the spell spawned (or the heal
 * applied to *hp, up to max_hp), the spell's own experience counted.
 * Returns 1 if it went off. */
/* ---- Transport's portal (0x43a260 opens, 0x4201b0 draws, 0x420970 enters) ---- */

enum { PORTAL_ENTRY = 100, PORTAL_OPT = 10000020, PORTAL_REACH = 500, PORTAL_HALF = 50 };

static int32_t game_scen_no(const sf_game *g) {
    return (int32_t)strtol(g->w->scenario_id, NULL, 10);
}

static int game_spawn_pos(const sf_game *g, int32_t id, int32_t *x, int32_t *y) {
    if (!g->w->has_mct) return 0;
    for (int i = 0; i < g->w->mct.nspawns; i++)
        if (g->w->mct.spawns[i].id == id) {
            *x = g->w->mct.spawns[i].x;
            *y = g->w->mct.spawns[i].y;
            return 1;
        }
    return 0;
}

/* 0x43a260's probe: the swept strip from the player toward the portal's spot, as a free-area test
 * (0x4145b0, only_walls 0, kind mask 2 = the class-0 bodies, the solid scenery; no other body is passed: walls,
 * scenery and judge cells; mode 0)
 * on the box (-80, -580)..(79, 79) for "up", (-80, -80)..(79, 579) down, (-580, -80)..(79, 79) left and
 * (-80, -80)..(579, 79) right, all relative to the player. */
static int portal_room(const sf_game *g, int d) {
    static const int32_t BOX[4][4] = {
        { -80, -580, 79, 79 }, { -80, -80, 79, 579 }, { -580, -80, 79, 79 }, { -80, -80, 579, 79 },
    };
    const int32_t pos[2] = { g->px, g->py };
    return sf_nav_area_free(&g->w->nav, pos, BOX[d], 0, NULL, 0, 0);
}

/* Opens the portal 500 units from the player on the axis nearer the aim (-y, +y, -x, +x), or on
 * the first other axis (0..3) whose strip is free; the engine tries ONE strip's portal only (the
 * site check 0x420020 is the strip's own end box, so it cannot fail where the strip passed, apart
 * from a town). Not in a town (a map whose town is itself). Run on the state's first tick. */
static int game_portal_open(sf_game *g, int32_t tx, int32_t ty, sf_audio *au) {
    if (!g->w->has_mct) return 0;
    int32_t here = game_scen_no(g), town = g->w->mct.parent_id;
    static const int32_t OFF[4][2] = {
        { 0, -PORTAL_REACH }, { 0, PORTAL_REACH }, { -PORTAL_REACH, 0 }, { PORTAL_REACH, 0 },
    };
    int64_t dx = (int64_t)tx - g->px, dy = (int64_t)ty - g->py;
    int want = llabs(dy) < llabs(dx) ? (dx >= 0) + 2 : (dy >= 0);
    for (int k = -1; k < 4; k++) {
        int d = k < 0 ? want : k;
        if (k == want) continue;
        if (!portal_room(g, d)) continue;
        if (town == here) return 0;
        int32_t x = g->px + OFF[d][0], y = g->py + OFF[d][1];
        tportal_t *p = &g->tportal;
        memset(p, 0, sizeof *p);
        p->active = 1;
        p->scen = here;
        p->x = x;
        p->y = y;
        p->town = town;
        p->wait[0] = (int)(sf_rng_next(&sf_crt) % 90) + 1;
        p->wait[1] = (int)(sf_rng_next(&sf_crt) % 90) + 1;
        if (au) audio_play_sfx_at(au, 0x4f, 0.8f, g->px, g->py, x, y, 0);
        {
            const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
            if (tbd) sf_pstat_spell_use(&g->ps, tbd, SF_SPELL_TRANSPORT); /* 0x44f6f0(0, 0) */
        }
        return 1;
    }
    return 0;
}

/* The cast state's first tick (0x43a260): the portal is opened here, not at the blow frame. */
int game_transport_open(sf_game *g, int32_t tx, int32_t ty, sf_audio *au) {
    return game_portal_open(g, tx, ty, au);
}

void game_portal_tick(sf_game *g, sf_audio *au) {
    tportal_t *p = &g->tportal;
    g->w->portal_shown = 0;
    if (!p->active || !g->w->has_mct || g->warp_pending) return;
    int age = p->age++; /* the engine counts it on whichever end is drawn */
    int32_t here = game_scen_no(g), x, y;
    int side = here == p->scen ? 0 : here == p->town ? 1 : -1;
    if (side < 0) return;
    if (side == 0) {
        x = p->x;
        y = p->y;
    } else if (!game_spawn_pos(g, PORTAL_ENTRY * 4, &x, &y)) {
        return;
    }
    g->w->portal_shown = 1;
    g->w->portal_x = x;
    g->w->portal_y = y;
    g->w->portal_age = age;
    if (age < 27) {
        /* the flare waits for the fourth piece: its timer starts at 300, drops 50 a tick once age 21 is
         * reached and the flare's gate (+0x30 == 0) opens when it is 0, at age 27 (0x4201b0, confirmed:
         * the first end-of-flare draw of the original is 27 ticks after the one this had) */
    } else if (p->wait[side] > 0) {
        p->wait[side]--;
    } else { /* the flare (0x4201b0): OPTION 10000020's shared chart, a frame a tick */
        int asset = get_opt_asset(g->w, g->gamedir, PORTAL_OPT);
        int len = asset >= 0 ? caf_len(&g->w->opt_cache[asset].caf, 0, 8) : 1;
        if (p->frame[side] == 0) {
            if (asset >= 0) world_new_fx(g->w, asset, x, y);
            if (au) audio_play_sfx_at(au, 0x33, 0.6f, g->px, g->py, x, y, 0);
        }
        if (p->frame[side] >= len) p->frame[side] = len - 1;
        if (p->frame[side] == len - 1) { /* the last frame draws the rest to come: rand() % 0x3c + 0x1e */
            p->frame[side] = 0;
            p->wait[side] = (int)(sf_rng_next(&sf_crt) % 60) + 30;
        } else {
            p->frame[side]++;
        }
    }
    int in = g->px + PLAYER_RECT[2] >= x - PORTAL_HALF && g->px + PLAYER_RECT[0] <= x + PORTAL_HALF &&
             g->py + PLAYER_RECT[3] >= y - PORTAL_HALF && g->py + PLAYER_RECT[1] <= y + PORTAL_HALF;
    if (in && !p->inside[side]) {
        g->warp_pending = 1;
        if (side == 0) { /* to the town's portal */
            g->warp_scen = p->town;
            g->warp_spawn = PORTAL_ENTRY;
            g->warp_at = 0;
            p->inside[1] = 1;
        } else { /* back to the field spot; the owner's walk back closes it */
            g->warp_scen = p->scen;
            g->warp_spawn = -1;
            g->warp_at = 1;
            g->warp_x = p->x;
            g->warp_y = p->y;
            p->active = 0;
        }
    }
    p->inside[side] = in;
}

/* The click's refusals (0x441c00): in Increased-Power Mode only Berserker with the plain right
 * click, plus Moon and Energy Shield with SHIFT + right click; Sonic Blade without a weapon of
 * subtype 0, 1 or 3; Identify while it waits for its pick. */
/* A right click on an enemy casts at it only these spells (0x449a40); every other one goes to the
 * ground point of the click. */
int game_spell_aims_at_enemy(int spell) {
    return (spell >= 1 && spell <= 3) || (spell >= 0xb && spell <= 0x10) || spell == 0x15;
}

int game_can_cast_ex(const sf_game *g, int spell, int hp, int max_hp, int shift) {
    if (!game_spell_ok(g, spell)) return 0;
    if (g->power_ticks && (spell == SF_SPELL_BERSERKER ||
                           (shift && (spell == SF_SPELL_MOON || spell == SF_SPELL_ENERGY_SHIELD))))
        return 0;
    if (spell == SF_SPELL_SONIC_BLADE) {
        const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
        if (!w || (w->subtype != 0 && w->subtype != 1 && w->subtype != 3)) return 0;
    }
    if (spell == SF_SPELL_HEAL && hp >= max_hp) return 0;
    if (spell == SF_SPELL_IDENTIFY && g->identify_pick) return 0; /* 0x441c00: busy while +0x1624 == 1 */
    if (spell == SF_SPELL_EXPLOSION && !g->partner.active) return 0;
    if (spell == SF_SPELL_TRANSPORT &&
        (!g->w->has_mct || g->w->mct.tail[1] == 0)) /* 0x466460 (map +0x70) == 0 refuses */
        return 0;
    return 1;
}

int game_can_cast(const sf_game *g, int spell, int hp, int max_hp) {
    return game_can_cast_ex(g, spell, hp, max_hp, 0);
}

int game_cast_spend_mp(sf_game *g, int spell) {
    int cost = game_spell_cost(g, spell, NULL);
    if (cost < 0 || g->eff[SF_PS_MP] < cost) return 0;
    g->eff[SF_PS_MP] -= cost;
    return 1;
}

/* The cast's blow frame (cell flag 0x40, 0x4465xx): `+0x1624 = 1`; when the item window is shut
 * (`DAT_0048ce3c == 0`) it opens, with the other trade state reset. */
void game_identify_begin(sf_game *g) {
    g->identify_pick = 1;
    if (!g->inv->open) {
        g->inv->open = 1;
        g->inv->special_open = 0;
    }
}

/* The click of the pick (0x446320 -> 0x4471e8): backpack cell (gx, gy) with nothing in the hand; an
 * unidentified item there is identified (`0x4663c0(item, 1)`), the spell's use counted (`0x44f6f0(0x11, 0)`)
 * and the mode ends. Any other cell does nothing and the mode stays. Returns 1 when it identified. */
int game_identify_click(sf_game *g, sf_inv *inv, int gx, int gy) {
    if (!g->identify_pick || inv->held) return 0;
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list != 0 || gx < c->gx || gx >= c->gx + item_w(inv->bag[i]) || gy < c->gy ||
            gy >= c->gy + item_h(inv->bag[i]))
            continue;
        if (inv->bag_st[i].identified) return 0;
        inv->bag_st[i].identified = 1;
        const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
        if (tbd) sf_pstat_spell_use(&g->ps, tbd, SF_SPELL_IDENTIFY);
        g->identify_pick = 0;
        return 1;
    }
    return 0;
}

int game_player_cast_blow(sf_game *g, int spell, int32_t tx, int32_t ty, int dir, int wait,
                          int *hp, int max_hp) {
    if (!game_spell_ok(g, spell)) return 0;
    int lv = 1;
    game_spell_cost(g, spell, &lv);
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    sf_spell_params sp;
    sf_spell_params_get(tbd, spell, lv, &sp);
    const sf_spell_look *look = sf_spell_look_of(spell);
    int *toggle = spell == SF_SPELL_MOON ? &g->buff_moon : spell == SF_SPELL_BERSERKER ? &g->buff_berserk
                : spell == SF_SPELL_ENERGY_SHIELD ? &g->buff_eshield
                : spell == SF_SPELL_MAGIC_SHIELD ? &g->buff_mshield
                : spell == SF_SPELL_COUNTER_BURST ? &g->buff_counter : NULL;
    if (toggle) { /* casting again switches it off */
        /* 0x43d670: Energy Shield only switches on while MP (+0x1ac) is not 0. 0x440180 / 0x440530: each of
         * Magic Shield and Counter Burst switches the other off and restarts its own glow counter
         * (+0x162c / +0x1634) at 0 on every cast, on or off. */
        if (spell == SF_SPELL_ENERGY_SHIELD) {
            *toggle = *toggle ? 0 : (g->eff[SF_PS_MP] != 0 ? lv : 0);
        } else {
            *toggle = *toggle ? 0 : lv;
            if (spell == SF_SPELL_MAGIC_SHIELD) {
                g->buff_counter = 0;
                g->aura_t[3] = 0;
            } else if (spell == SF_SPELL_COUNTER_BURST) {
                g->buff_mshield = 0;
                g->aura_t[4] = 0;
            }
        }
        game_player_stats(g, NULL);
        if (spell == SF_SPELL_MOON && g->partner.active) {
            partner_stats(g);
        }
    } else if (spell == SF_SPELL_EXPLOSION) {
        if (!game_explosion(g, tx, ty)) return 0;
    } else if (spell == SF_SPELL_TRANSPORT) {
        if (!game_portal_open(g, tx, ty, g->au)) return 0; /* the test hooks; in play the first tick did it (sfplay) */
    } else if (spell == SF_SPELL_IDENTIFY) { /* the item window opens and waits for a pick */
        game_identify_begin(g);
    } else if (look->shape == SF_SPELL_SELF) { /* Heal: T17 percent of max + 21020 at height 0 (0x43ca60) */
        int add = max_hp * sp.power / 100;
        if (add > max_hp - *hp) add = max_hp - *hp;
        if (*hp != max_hp && tbd) sf_pstat_spell_use(&g->ps, tbd, spell); /* 0x44f6f0(6, 0) when HP was short */
        if (add > 0) *hp += add;
        missile_t *f = opt_fx(g, 11000060, g->px, g->py, 8, 0);
        if (f) fx_corner(f, PLAYER_RECT), f->follow = 1; /* 0x43ca60 passes height 0 (record +0x24) and the player's box; read 2026-12-11 */
        run_sfx(g, 0x11, g->px, g->py);
    } else if (game_cast(g, 1, -1, 0, spell, lv, wait,
                         spell == SF_SPELL_SONIC_BLADE /* 0x43e5e0: power% of the physical attack (+0x1b4), >= 1 */
                             ? (sp.power * g->eff[SF_PS_ATTACK] / 100 < 1 ? 1 : sp.power * g->eff[SF_PS_ATTACK] / 100)
                             : sp.power + g->eff[SF_PS_M_ATTACK] < 1 ? 1 : sp.power + g->eff[SF_PS_M_ATTACK], /* word 4 >= 1 */
                         sp.hit + g->eff[SF_PS_M_HIT], g->px, g->py, tx, ty, dir, NULL) != 0) {
        return 0;
    }
    return 1;
}

int game_player_cast(sf_game *g, int spell, int32_t tx, int32_t ty, int dir, int wait,
                     int *hp, int max_hp) {
    if (!game_can_cast(g, spell, *hp, max_hp)) return 0;
    int cost = game_spell_cost(g, spell, NULL);
    if (cost < 0 || g->eff[SF_PS_MP] < cost) return 0;
    if (spell == SF_SPELL_SONIC_BLADE) game_fx_at(g, 21025, g->px, g->py); /* the hooks: the swing's first tick */
    if (!game_player_cast_blow(g, spell, tx, ty, dir, wait, hp, max_hp)) return 0;
    return game_cast_spend_mp(g, spell);
}

/* An enemy's spell slot fires at the player. */
static void game_enemy_cast(sf_game *g, enemy_t *e, int32_t px, int32_t py) {
    int spell = e->es.spell_id[e->slot];
    sf_spell_params sp;
    sf_spell_params_get(g->items->has_tbd ? &g->items->tbd : NULL, spell, e->es.spell_level[e->slot], &sp);
    /* Made at the cast chart's blow frame; Hell Fire, Ice Blast and Dread
     * Deathscythe then wait 10 ticks (0x45ac90). */
    game_cast(g, 0, (int)(e - g->w->enemies), e->slot, spell, e->es.spell_level[e->slot],
              sf_spell_enemy_wait(spell), e->es.m_attack[e->slot],
              sp.hit + e->es.m_hit[e->slot], e->x, e->y, px, py, e->dir, &e->aim);
}

void game_enemy_cast_test(sf_game *g, int k, int spell, int level) {
    if (k < 0 || k >= MAX_ENEMIES || !g->w->enemies[k].active) return;
    enemy_t *e = &g->w->enemies[k];
    e->slot = 0;
    e->es.spell_id[0] = spell;
    e->es.spell_level[0] = level;
    game_enemy_cast(g, e, g->px, g->py);
}

/* Test hook (--test-partner-hit): what an enemy's blow, missile, spell or a
 * trap's jet does to the companion, `trials` times. The companion stands
 * where it is, the player far away; the last trial starts at 1 HP to show the
 * knock-out. Prints one line a trial. */
void game_partner_hit_test(sf_game *g, const char *what, int trials, sf_audio *au) {
    partner_t *pt = &g->partner;
    if (!pt->present) return;
    if (trials < 1) trials = 6;
    pt->passive = 0; /* a fresh player object starts it passive until SPACE (0x15a0) */
    int k = -1;
    for (int i = 0; i < MAX_ENEMIES && k < 0; i++)
        if (g->w->enemies[i].active && g->w->enemies[i].has_es && g->w->enemies[i].es.attack[0] > 0) k = i;
    if (k < 0) {
        fprintf(stderr, "partner-hit: no enemy with stats\n");
        return;
    }
    enemy_t *e = &g->w->enemies[k];
    int32_t fx = pt->x, fy = pt->y;
    int spell = -1;
    if (!strncmp(what, "spell:", 6)) spell = atoi(what + 6);
    int mode = !strcmp(what, "melee") ? 0 : !strcmp(what, "bolt") ? 1 : spell >= 0 ? 2 : !strcmp(what, "trap") || !strcmp(what, "trapfixed") ? 3 : -1;
    if (mode < 0) {
        fprintf(stderr, "--test-partner-hit: melee, bolt, spell:N, trap or trapfixed\n");
        return;
    }
    int32_t far_x = fx - 6000, far_y = fy;
    g->px = far_x;
    g->py = far_y;
    e->es.attack[0] = 400; /* strong enough to get through its defense and stagger it */
    e->es.m_attack[0] = 400;
    e->es.range[0] = 1800;
    if (getenv("PTPLAIN")) e->es.stagger_chance[0] = e->es.stagger_time[0] = -1; /* the table-25 blow */
    for (int t = 0; t < trials; t++) {
        if (!pt->active) { /* back from a knock-out */
            g->ps.stats[SF_PS_COMPANION_DOWN] = 0;
            pt->ai.x = fx;
            pt->ai.y = fy;
            partner_setup(g);
        }
        pt->x = pt->ai.x = fx;
        pt->y = pt->ai.y = fy;
        sf_partner_ai_reset(&pt->ai, fx, fy);
        pt->hp = t == trials - 1 && !getenv("PTSHOT") ? 1 : pt->st.hp_max;
        partner_sync_fields(pt);
        int hp0 = pt->hp;
        int kills = 0, hit_at = -1, live = 0, st_hit = pt->ai.state, hurt = 0;
        e->x = fx + (getenv("PTNEAR") ? 100 : 500);
        e->y = fy;
        e->slot = 0;
        e->dir = 5;
        if (mode == 0) {
            e->x = fx + 100;
            game_enemy_hits_partner(g, e, 0, au);
            if (pt->hp != hp0 || !pt->active) {
                hit_at = 0;
                st_hit = pt->ai.state;
                hurt = pt->ai.hurt_ticks;
            }
        } else if (mode == 1) {
            e->missile_asset = get_opt_asset(g->w, g->gamedir, 1);
            e->es.missile_id = 1;
            e->es.missile_arg[0] = 250;
            e->es.missile_arg[1] = 50;
            e->es.missile_arg[2] = 200;
            e->aim = atan2(-((double)fy - e->y), (double)fx - e->x);
            e->es.hit[0] = e->es.hit[0] > 0 ? e->es.hit[0] : 100;
            game_enemy_throw(g, e, fx, fy);
        } else if (mode == 2) {
            sf_spell_params sp;
            sf_spell_params_get(g->items->has_tbd ? &g->items->tbd : NULL, spell, 5, &sp);
            if (e->es.m_attack[0] <= 0) e->es.m_attack[0] = 60;
            game_cast(g, 0, k, 0, spell, 5, 0, e->es.m_attack[0], sp.hit + 100, e->x, e->y, fx, fy, e->dir, NULL);
        } else {
            int32_t a[14] = { fx - 100, fy, 2, 0, 0, 400, 0, 0, 1, 0, 0, 0, 0, 0 };
            if (!strcmp(what, "trapfixed")) a[9] = 1; /* word 0x25: the attack power is the damage (0x412a40) */
            game_trap(g, a, 14);
        }
        for (int i = 0; i < MAX_MISSILES; i++) live += missile_live(&g->w->missiles[i]);
        if (live == 0 && mode != 0) fprintf(stderr, "partner-hit: nothing was made (asset %d)\n", e->missile_asset);
        for (int tick = 0; tick < 80; tick++) {
            game_missiles_tick(g, far_x, far_y, &kills, au);
            if (hit_at < 0 && (pt->hp != hp0 || !pt->active)) {
                hit_at = tick;
                st_hit = pt->ai.state;
                hurt = pt->ai.hurt_ticks;
            }
            if (getenv("PTSHOT") && hit_at >= 0 && tick >= hit_at + 3) break; /* a picture of the hit */
        }
        fprintf(stderr,
                "partner-hit %s #%d: hp %d -> %d/%d%s, damage %d, tick %d, state %d (stagger %d ticks), down %d\n",
                what, t + 1, hp0, (int)pt->hp, (int)pt->st.hp_max, pt->active ? "" : " KNOCKED OUT",
                hp0 - (int)pt->hp, hit_at, st_hit, hurt,
                (int)g->ps.stats[SF_PS_COMPANION_DOWN]);
        if (getenv("PTSHOT") && t == trials - 1) break;
        for (int i = 0; i < MAX_MISSILES; i++) {
            g->w->missiles[i].life = 0;
            g->w->missiles[i].m.active = 0;
        }
    }
}

/* --test-partner explosion|dash: casts the Explosion at a point 700 east of the player with three
 * enemies set around it (inside the box, at its edge, outside), then ticks the companion and
 * reports its states, where it lands, and each enemy's HP. */
static int test_sfx_tick, test_sfx_n_2d, test_sfx_n_2e;
static void test_sfx_trace(int id, int32_t x, int32_t y) {
    fprintf(stderr, "  tick %3d: companion clip 0x%02x at %d,%d\n", test_sfx_tick, id, (int)x, (int)y);
    test_sfx_n_2d += id == 0x2d;
    test_sfx_n_2e += id == 0x2e;
}

void game_partner_ability_test(sf_game *g, const char *what) {
    partner_t *pt = &g->partner;
    if (!pt->present) { fprintf(stderr, "partner-test: no companion\n"); return; }
    if (!pt->active) partner_setup(g);
    if (!pt->active) { fprintf(stderr, "partner-test: companion not active\n"); return; }
    if (!strcmp(what, "follow")) { /* coming back: the run sheet with no streak; a dash: the streak on ticks 18..28 */
        partner_place(g, g->px, g->py);
        for (int i = 0; i < MAX_ENEMIES; i++) g->w->enemies[i].active = 0; /* nothing to fight on the way */
        pt->ai.x = g->px + 900;
        pt->ai.y = g->py;
        int run_ticks = 0, bad = 0, k = 0, dash_ticks = 0, streak = 0;
        for (int t = 0; t < 120; t++) {
            partner_tick(g, g->px, g->py, &k, NULL);
            if (pt->ai.state != SF_PT_ST_RUN) continue;
            run_ticks++;
            bad += pt->anim != SF_PT_ANIM_RUN || pt->ai.streak;
        }
        partner_place(g, g->px, g->py);
        int cast = sf_partner_ai_order_dash(&pt->ai, g->px, g->py, g->px + 400, g->py);
        for (int t = 0; t < 40; t++) {
            partner_tick(g, g->px, g->py, &k, NULL);
            streak += pt->ai.streak;
            if (pt->ai.state != SF_PT_ST_DASH) bad += pt->ai.streak && pt->ai.state_ticks != SF_PT_DASH_TICKS; /* its last tick already says idle */
            else dash_ticks++;
        }
        fprintf(stderr, "partner-test follow: %d run ticks; dash cast %d, %d ticks, %d with the streak (want %d); %d wrong: %s\n",
                run_ticks, cast, dash_ticks, streak, SF_PT_DASH_TICKS - SF_PT_DASH_STREAK, bad,
                run_ticks > 0 && !bad && cast && streak == SF_PT_DASH_TICKS - SF_PT_DASH_STREAK ? "ok" : "FAIL");
        return;
    }
    int dash = !strcmp(what, "dash"), leap = !strcmp(what, "leap");
    if (strcmp(what, "explosion") && !dash && !leap) { fprintf(stderr, "--test-partner: explosion, dash or leap\n"); return; }
    int32_t px = g->px, py = g->py, tx = px + 700, ty = py;
    int cx, cy;
    sf_nav_world_to_cell(&g->w->nav, tx, ty, &cx, &cy);
    if (sf_nav_nearest_walkable(&g->w->nav, cx, cy, 12, &cx, &cy)) sf_nav_cell_center(&g->w->nav, cx, cy, &tx, &ty);
    partner_place(g, px, py);
    pt->hp = pt->st.hp_max;
    static const int32_t off[3][2] = { { 100, 0 }, { 380, 0 }, { 1000, 0 } };
    int idx[3] = { -1, -1, -1 }, n = 0;
    for (int i = 0; i < MAX_ENEMIES && n < 3; i++) {
        enemy_t *e = &g->w->enemies[i];
        if (!e->active || e->state == ST_DEAD) continue;
        e->x = tx + off[n][0];
        e->y = ty + off[n][1];
        e->state = ST_IDLE;
        if (e->hp < 1000) e->hp = 1000;
        idx[n++] = i;
    }
    int cast = 0;
    if (dash) {
        int npu = 0;
        for (int i = 0; i < MAX_SOBJS; i++)
            if (g->w->sobjs[i].active && g->w->sobjs[i].partner_use) npu++;
        fprintf(stderr, "partner-test dash: %d scenery objects the companion can operate\n", npu); /* the enemies stand on the dash's line: 400, 560 east of the companion, and 300 aside */
        static const int32_t doff[3][2] = { { 400, 0 }, { 560, 120 }, { 700, 400 } };
        for (int j = 0; j < n; j++) {
            g->w->enemies[idx[j]].x = px + doff[j][0];
            g->w->enemies[idx[j]].y = py + doff[j][1];
        }
        tx = px + 1200;
        ty = py;
        if (getenv("PTCHECK")) { /* the companion on the first operable scenery object, looking at it */
            for (int i = 0; i < MAX_SOBJS; i++) {
                const sobj_t *so = &g->w->sobjs[i];
                if (!so->active || !so->partner_use) continue;
                pt->ai.x = so->x - 100;
                pt->ai.y = so->y;
                px = pt->ai.x - 50;
                py = pt->ai.y;
                g->px = px;
                g->py = py;
                tx = so->x + 400;
                ty = so->y;
                if (getenv("PTMASK")) g->w->sobjs[i].mean = 0; /* PTMASK=1: its selection bit (31 of +8) clear: the dash must pass it by */
                break;
            }
        }
        if (getenv("PTEMASK")) /* PTEMASK=1: the enemies' selection bit (their MEAN entry = 0) clear: the dash must pass them by */
            for (int j = 0; j < n; j++) enemy_mean_off(g, &g->w->enemies[idx[j]]);
        cast = sf_partner_ai_order_dash(&pt->ai, px, py, tx, ty);
        partner_sync_fields(pt);
    } else if (leap) { /* the enemies stand 100, 380 and 1000 east of the landing point (+-450 box) */
        for (int j = 0; j < n; j++) g->w->enemies[idx[j]].hp = g->w->enemies[idx[j]].max_hp = 5000;
        if (getenv("PTEMASK")) /* as for the dash: the leap must pass them by */
            for (int j = 0; j < n; j++) enemy_mean_off(g, &g->w->enemies[idx[j]]);
        cast = sf_partner_ai_order_leap(&pt->ai, idx[0], tx, ty, &g->w->nav);
        partner_sync_fields(pt);
    } else {
        g->ps.spell_flags[SF_SPELL_EXPLOSION] = 3;
        if (g->ps.spell_level[SF_SPELL_EXPLOSION] < 1) g->ps.spell_level[SF_SPELL_EXPLOSION] = 1;
        int hp = 100;
        cast = game_player_cast_blow(g, SF_SPELL_EXPLOSION, tx, ty, 2, 0, &hp, 100);
    }
    fprintf(stderr, "partner-test %s: target %d,%d cast=%d order %d (5 dash, 6 explosion), companion at %d,%d\n", what, tx, ty,
            cast, pt->ai.order, (int)pt->ai.x, (int)pt->ai.y);
    int last = -1, hp0[3] = { 0, 0, 0 };
    g_partner_sfx_trace = test_sfx_trace;
    for (int j = 0; j < n; j++) hp0[j] = g->w->enemies[idx[j]].hp;
    int k = 0, hits = 0, ticks = getenv("PTTICKS") ? atoi(getenv("PTTICKS")) : 200; /* PTTICKS: stop early, for a picture */
    for (int t = 0; t < ticks; t++) {
        int before[3] = { 0, 0, 0 };
        for (int j = 0; j < n; j++) before[j] = g->w->enemies[idx[j]].hp;
        test_sfx_tick = t;
        partner_tick(g, px, py, &k, NULL);
        game_missiles_tick(g, px, py, &k, NULL);
        if (getenv("PTFLINCH")) { /* a blow at tick N: the draw offset is (-10, +10), mirrored on an odd shake counter */
            int at = atoi(getenv("PTFLINCH"));
            if (t == at) sf_partner_ai_flinch(&pt->ai);
            if (t >= at - 1 && t <= at + 6)
                fprintf(stderr, "  tick %3d: shake %d, drawn at (%+d, %+d) from its spot\n", t, pt->ai.shake,
                        (int)pt->draw_dx, (int)pt->draw_dy);
        } else if (t == 0 || t == 20) {
            fprintf(stderr, "  tick %3d: drawn at (%+d, %+d) from its spot, state %d\n", t, (int)pt->draw_dx, (int)pt->draw_dy, pt->ai.state);
        }
        if (pt->ai.state != last) {
            last = pt->ai.state;
            fprintf(stderr, "  tick %3d: state %d at %d,%d\n", t, last, (int)pt->ai.x, (int)pt->ai.y);
        }
        for (int j = 0; j < n; j++) {
            enemy_t *e = &g->w->enemies[idx[j]];
            if (e->hp != before[j]) {
                fprintf(stderr, "  tick %3d: enemy %d (at %+d,%+d from the target) hp %d -> %d\n", t, j, (int)(e->x - tx),
                        (int)(e->y - ty), before[j], e->hp);
                hits++;
            }
            if (e->state == ST_HIT) e->state = ST_IDLE;
        }
    }
    for (int j = 0; j < n; j++)
        fprintf(stderr, "partner-test %s: enemy %d hp %d -> %d\n", what, j, hp0[j], g->w->enemies[idx[j]].hp);
    fprintf(stderr, "partner-test %s: %d hits\n", what, hits);
    g_partner_sfx_trace = NULL;
    if (leap)
        fprintf(stderr, "partner-test leap: clip 0x2d asked for %d times (two on the landing tick), 0x2e %d: %s\n",
                test_sfx_n_2d, test_sfx_n_2e, test_sfx_n_2d == 2 && test_sfx_n_2e >= 1 ? "ok" : "WRONG");
}

/* --test-order (with --crop): the tick's parts (0x4274f0) and the effect list's order. Effects of
 * every kind are made oldest to newest (miss texts, a blasted mine's tail, a spell object); the
 * effects pass must visit them newest first, whatever the kind. A mine is blasted: the debris its
 * tail spawns in the effects pass must not be ticked by the objects pass of the same tick. */
static uint32_t g_trace[32];
static int g_ntrace;
static void order_trace(uint32_t serial) {
    if (g_ntrace < 32) g_trace[g_ntrace++] = serial;
}

void game_order_test(sf_game *g) {
    int32_t x = g->px, y = g->py;
    int kk = 0;
    game_miss_fx(g, x, y, PLAYER_RECT);                      /* oldest */
    game_mine_blast(g, x + 300, y, 1, NULL);     /* a mine tail */
    game_miss_fx(g, x + 100, y, PLAYER_RECT);                /* a miss text between */
    spellrun_t *r = &g->w->runs[0];              /* a spell object, newest */
    memset(r, 0, sizeof *r);
    r->active = 1;
    r->spell = SF_SPELL_FIRE_BALL;
    r->age = -1000; /* waits: does nothing visible */
    r->delay = 100000;
    r->eff_serial = ++g->w->effect_serial;
    g_ntrace = 0;
    g_effect_trace = order_trace;
    game_tick_effects(g);
    g_effect_trace = NULL;
    int ok = g_ntrace == 4;
    fprintf(stderr, "order: effects visited (serials, expect newest first):");
    for (int i = 0; i < g_ntrace; i++) {
        fprintf(stderr, " %u", (unsigned)g_trace[i]);
        if (i > 0 && g_trace[i] >= g_trace[i - 1]) ok = 0;
    }
    fprintf(stderr, "\norder: %d effects, newest first: %s\n", g_ntrace, ok ? "yes" : "NO");
    r->active = 0;
    for (int i = 0; i < MAX_MISSILES; i++) g->w->missiles[i].life = 0;
    for (int i = 0; i < MAX_MINE_RUNS; i++) g->w->mruns[i].active = 0;
    game_mine_blast(g, x, y, 1, NULL);
    int made = 0, ticked = 0;
    for (int t = 0; t < 60 && !made; t++) {
        game_tick_objects(g, x, y, &kk, NULL);
        game_tick_effects(g);
        for (int i = 0; i < MAX_MISSILES; i++) {
            const missile_t *b = &g->w->missiles[i];
            if (missile_live(b) && b->kind == MS_FX && !b->mine && !b->miss) {
                made = t + 1;
                if (b->anim_t > 0.0f) ticked++;
            }
        }
    }
    fprintf(stderr, "order: debris first seen after tick %d; %d pieces already ticked by that tick's objects pass (expect 0)\n",
            made, ticked);
    /* the volley's gather (0x438a90): file order, then the enemies from no file; a body box that only
     * reaches into the 4000 box counts, one beyond it does not */
    enemy_t *keep = malloc(sizeof g->w->enemies);
    if (!keep) return;
    memcpy(keep, g->w->enemies, sizeof g->w->enemies);
    memset(g->w->enemies, 0, sizeof g->w->enemies);
    static const int mi[5] = { 7, -1, 2, 5, 0 }, dx[5] = { 100, 0, -300, 2050, 2200 };
    for (int i = 0; i < 5; i++)
        g->w->enemies[i] = (enemy_t){ .active = 1, .hp = 10, .x = x + dx[i], .y = y, .mct_idx = mi[i],
                                      .rect = { -100, -100, 100, 100 } };
    int ids[100], nv = game_volley_collect(g, ids);
    int vok = nv == 4 && ids[0] == 2 && ids[1] == 3 && ids[2] == 0 && ids[3] == 1;
    fprintf(stderr, "order: volley targets");
    for (int i = 0; i < nv; i++) fprintf(stderr, " %d", ids[i]);
    fprintf(stderr, " (expect 2 3 0 1): %s\n", vok ? "yes" : "NO");
    memcpy(g->w->enemies, keep, sizeof g->w->enemies);
    free(keep);
}

/* --test-nav: the engine's free-area test and swept move (0x4145b0, 0x414990) on a made-up grid:
 * a wall object 800..899 wide and a blocked judge cell, with the numbers the original's rules give.
 * Returns the number of wrong answers. */
int game_nav_test(void) {
    enum { N = 12 };
    sf_nav nav;
    memset(&nav, 0, sizeof nav);
    nav.w = nav.h = N;
    nav.mag_x = nav.mag_y = 160;
    nav.attr = calloc(N * N, 1);
    nav.walls = calloc(2, sizeof *nav.walls);
    nav.attr[0 * N + 7] = 1;              /* cell (7, 0): x 1120..1279, y 0..159 */
    nav.attr[3 * N + 9] = 3;              /* cell (9, 3): blocks, but conditional (bit 1) */
    nav.walls[nav.nwalls++] = (sf_nav_rect){ 800, 0, 899, 1599, 0 };
    nav.walls[nav.nwalls++] = (sf_nav_rect){ 0, 1200, 400, 1300, 1 }; /* a conditional wall */
    static const int32_t big[4] = { -80, -80, 79, 79 }, tiny[4] = { -10, -10, 10, 10 };
    int bad = 0;
#define CHECK(what, cond) do { int ok_ = (cond); fprintf(stderr, "nav: %-58s %s\n", what, ok_ ? "ok" : "WRONG"); bad += !ok_; } while (0)
    int32_t out[2];
    {
        const int32_t a[2] = { 500, 500 }, b[2] = { 1000, 500 };
        int cut = sf_nav_move_swept(&nav, a, big, b, 0, NULL, 0, 0, out);
        CHECK("160-wide box east at a wall stops at x = 720", cut == 1 && out[0] == 720 && out[1] == 500);
    }
    {
        const int32_t a[2] = { 500, 500 }, b[2] = { 1000, 700 };
        int cut = sf_nav_move_swept(&nav, a, big, b, 0, NULL, 0, 0, out);
        CHECK("diagonal: the other axis interpolated, (720, 588)", cut == 1 && out[0] == 720 && out[1] == 588);
    }
    {
        const int32_t a[2] = { 850, 500 }, b[2] = { 950, 500 };
        int cut = sf_nav_move_swept(&nav, a, tiny, b, 0, NULL, 0, 0, out);
        CHECK("already inside the wall at the start: it is ignored", cut == 0 && out[0] == 950);
    }
    {
        const int32_t a[2] = { 1000, 80 }, b[2] = { 1400, 80 }, c[2] = { 1000, 80 };
        int cut = sf_nav_move_swept(&nav, a, tiny, b, 0, NULL, 0, 0, out);
        CHECK("a blocked judge cell stops it at x = 1109", cut == 1 && out[0] == 1109);
        CHECK("the same cell as a free-area test, box on it", !sf_nav_area_free(&nav, (const int32_t[2]){ 1200, 80 }, tiny, 0, NULL, 0, 0));
        CHECK("... and beside it", sf_nav_area_free(&nav, (const int32_t[2]){ 1100, 80 }, tiny, 0, NULL, 0, 0));
        (void)c;
    }
    CHECK("mode 1: a conditional cell lets a mover through", sf_nav_area_free(&nav, (const int32_t[2]){ 1500, 520 }, tiny, 0, NULL, 0, 1));
    CHECK("mode 0: the same cell blocks", !sf_nav_area_free(&nav, (const int32_t[2]){ 1500, 520 }, tiny, 0, NULL, 0, 0));
    CHECK("mode 1: a conditional wall object lets a mover through", sf_nav_area_free(&nav, (const int32_t[2]){ 200, 1250 }, tiny, 0, NULL, 0, 1));
    CHECK("mode 0: the same wall blocks", !sf_nav_area_free(&nav, (const int32_t[2]){ 200, 1250 }, tiny, 0, NULL, 0, 0));
    {
        const sf_nav_rect body = { 300, 480, 340, 520, 0 };
        const int32_t a[2] = { 100, 500 }, b[2] = { 600, 500 };
        int cut = sf_nav_move_swept(&nav, a, tiny, b, 0, &body, 1, 0, out);
        CHECK("a character in the way stops it at x = 289", cut == 1 && out[0] == 289);
        cut = sf_nav_move_swept(&nav, a, tiny, b, 1, &body, 1, 0, out);
        CHECK("walls only: the character is not in the way", cut == 0 && out[0] == 600);
    }
    CHECK("outside the grid does not block (GetGroundRect clamps)", sf_nav_area_free(&nav, (const int32_t[2]){ -500, -500 }, tiny, 0, NULL, 0, 0));
    { /* solid scenery (class 0) blocks with only_walls 0 and, as the original's bolts show, with only_walls 1 */
        sf_nav_block_rect(&nav, 300, 700, 340, 740);
        const int32_t a[2] = { 100, 720 }, b[2] = { 600, 720 };
        CHECK("scenery blocks a body's sweep (x = 289)", sf_nav_move_swept(&nav, a, tiny, b, 0, NULL, 0, 0, out) == 1 && out[0] == 289);
        CHECK("walls only: scenery still cuts the sweep", sf_nav_move_swept(&nav, a, tiny, b, 1, NULL, 0, 1, out) == 1 && out[0] == 289);
        CHECK("walls only: a free-area test on scenery is blocked", !sf_nav_area_free(&nav, (const int32_t[2]){ 320, 720 }, tiny, 1, NULL, 0, 1));
        nav.ndyn = 0;
    }
    /* a debris chunk's flight (0x45e1e0): each tick the line's next point, swept from where it stands:
     * a wall stops it where it stands, and each tick tries again from there */
    {
        int32_t x = 700, y = 300, minx = x;
        static const int32_t one[4] = { -1, -1, 1, 1 };
        for (int n = 1; n <= 12; n++) {
            const int32_t from[2] = { x, y };
            const int32_t to[2] = { 700 + (int32_t)(60 * n * 0.866), 300 + (int32_t)(60 * n * 0.5) };
            sf_nav_move_swept(&nav, from, one, to, 1, NULL, 0, 1, out);
            x = out[0];
            y = out[1];
            if (x > minx) minx = x;
        }
        CHECK("a chunk meeting a wall stops before it (x 798) and never crosses it", x == 798 && minx == 798);
    }
    /* the slide hint (0x414990, slide 1..4): moving along the wall's foot, the box shifted toward the
     * wall touches it (2) all the way; past its end the contact is lost and the box is put one unit
     * toward the hint side where it was lost (so it can turn the corner) */
    {
        const int32_t a[2] = { 720, 1500 }, b[2] = { 720, 1800 };
        int cut = sf_nav_move_slide(&nav, a, big, b, 1, NULL, 0, 0, 4, out);
        CHECK("hint right along the wall: contact lost at its end, x + 1", cut == 1 && out[0] == 721 && out[1] >= 1670 && out[1] <= 1680);
        cut = sf_nav_move_slide(&nav, a, big, b, 1, NULL, 0, 0, 0, out);
        CHECK("... the same move without the hint is free", cut == 0 && out[0] == 720 && out[1] == 1800);
    }
    {
        const int32_t a[2] = { 300, 300 }, b[2] = { 330, 300 };
        int cut = sf_nav_move_slide(&nav, a, big, b, 1, NULL, 0, 0, 1, out);
        CHECK("hint up with nothing near: one unit up", cut == 1 && out[0] == 330 && out[1] == 299);
    }
    /* the walker (0x454930): east at a wall it stops at 720, then follows the wall down, turns its
     * end and reaches the goal */
    {
        sf_walk w;
        sf_walk_start(&w, 500, 500);
        const sf_walk_env env = { &nav, NULL, 0, NULL, 0, 0, 0 };
        int32_t cur[2] = { 500, 500 };
        const int32_t goal[2] = { 1500, 900 };
        int stuck_slide = 0, ticks = 0;
        for (; ticks < 200; ticks++) {
            int32_t o[2];
            sf_walk_move(&w, &env, cur, goal, goal, big, 100.0, 0, o);
            if (ticks < 12 && w.slide == 2 && w.back == 4) stuck_slide = 1;
            cur[0] = o[0];
            cur[1] = o[1];
            if (cur[0] == goal[0] && cur[1] == goal[1]) break;
        }
        fprintf(stderr, "nav: walker east at a long wall: arrived after %d ticks at (%d, %d)\n", ticks, cur[0], cur[1]);
        CHECK("the walker stops at the wall and follows it down (slide 2, back 4)", stuck_slide);
        CHECK("... turns its end and reaches the goal", cur[0] == goal[0] && cur[1] == goal[1]);
    }
    {
        /* a body in the way: the free walk is cut at it, and a mask-2 first try (the companion) goes through the body
         * while it does not follow a wall */
        sf_walk w;
        sf_walk_start(&w, 100, 100);
        const sf_nav_rect body = { 400, 20, 600, 180, 0 };
        const sf_walk_env blocked = { &nav, &body, 1, &body, 1, 0, 0 };
        const sf_walk_env scenery = { &nav, NULL, 0, &body, 1, 0, 0 };
        const int32_t cur[2] = { 100, 100 }, goal[2] = { 700, 100 }, small[4] = { -10, -10, 10, 10 };
        int32_t o[2];
        sf_walk_move(&w, &blocked, cur, goal, goal, small, 500.0, 0, o);
        CHECK("a body blocks the straight try: it stops 11 units before it", o[0] == 389 && o[1] == 100);
        sf_walk_start(&w, 100, 100);
        sf_walk_move(&w, &scenery, cur, goal, goal, small, 500.0, 0, o);
        CHECK("mask 2 (the companion): the body does not block the straight try", o[0] == 600 && o[1] == 100);
    }
    {   /* the player's steps are not whole units (the speed times the frame): the engine's truncation
         * would make him walk slower the faster the frame rate; the carry keeps the remainder */
        const sf_walk_env env = { &nav, NULL, 0, NULL, 0, 0, 0 };
        const int32_t goal[2] = { 1000, 100 };
        int32_t end[2][2];
        for (int smooth = 0; smooth < 2; smooth++) {
            sf_walk w = { .smooth = smooth };
            sf_walk_start(&w, 100, 100);
            int32_t cur[2] = { 100, 100 };
            for (int i = 0; i < 40; i++) {
                int32_t o[2];
                sf_walk_move(&w, &env, cur, goal, goal, tiny, 2.5, 0, o);
                cur[0] = o[0];
                cur[1] = o[1];
            }
            end[smooth][0] = cur[0];
            end[smooth][1] = cur[1];
        }
        CHECK("40 steps of 2.5 units: 80 as the engine's truncation, 100 with the carry",
              end[0][0] == 180 && end[1][0] == 200 && end[1][1] == 100);
    }
#undef CHECK
    free(nav.attr);
    free(nav.walls);
    free(nav.dyn);
    fprintf(stderr, "nav: %d wrong\n", bad);
    return bad;
}

/* --test-nav-diff: the wall index against the plain scan. For every scenario's map: random boxes
 * (free-area test) and random moves (swept, with and without the slide hint) over the exact walls,
 * the judge cells, some scenery made solid and some bodies, in both modes. Returns the number of
 * answers that differ (expect 0). */
static uint32_t nd_rng(uint32_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

static int nd_range(uint32_t *s, int lo, int hi) { return lo + (int)(nd_rng(s) % (uint32_t)(hi - lo + 1)); }

int game_nav_diff_test(const char *gamedir) {
    char sdir[1536];
    snprintf(sdir, sizeof sdir, "%s/Scenario", gamedir);
    DIR *d = opendir(sdir);
    if (!d) {
        fprintf(stderr, "nav-diff: no %s\n", sdir);
        return 1;
    }
    long queries = 0, diffs = 0, maps = 0, walls_tot = 0, cut = 0;
    char done[64][64];
    int ndone = 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char dir[1792], path[2048];
        snprintf(dir, sizeof dir, "%s/%s", sdir, de->d_name);
        sf_mct mct;
        memset(&mct, 0, sizeof mct);
        if (!sf_path_ci(path, sizeof path, dir, "Scenario.Mct") || sf_mct_load(&mct, path) != 0) continue;
        int seen = 0;
        for (int i = 0; i < ndone; i++) seen |= !strcmp(done[i], mct.map_name);
        if (seen || ndone >= 64) continue;
        snprintf(done[ndone++], 64, "%s", mct.map_name);
        sf_map map;
        memset(&map, 0, sizeof map);
        sf_nav nav;
        if (sf_map_load(&map, gamedir, mct.map_name) != 0 || !map.has_gnd || sf_nav_build(&nav, &map) != 0) {
            fprintf(stderr, "nav-diff: %s: map %s does not load\n", de->d_name, mct.map_name);
            continue;
        }
        maps++;
        walls_tot += nav.nwalls;
        uint32_t s = 2463534242u + (uint32_t)maps * 977u;
        long x_lo = (long)nav.x0 * nav.mag_x - 400, x_hi = (long)(nav.x0 + nav.w) * nav.mag_x + 400;
        long y_lo = (long)nav.y0 * nav.mag_y - 400, y_hi = (long)(nav.y0 + nav.h) * nav.mag_y + 400;
        for (int k = 0; k < 6; k++) { /* some scenery a script made solid */
            int32_t x = (int32_t)(x_lo + (long)(nd_rng(&s) % (uint32_t)(x_hi - x_lo)));
            int32_t y = (int32_t)(y_lo + (long)(nd_rng(&s) % (uint32_t)(y_hi - y_lo)));
            sf_nav_block_rect(&nav, x, y, x + nd_range(&s, 10, 200), y + nd_range(&s, 10, 200));
        }
        long mdiff = 0;
        for (int q = 0; q < 12000; q++) {
            int32_t pos[2];
            if (nav.nwalls && nd_rng(&s) % 10 < 7) {
                const sf_nav_rect *w = &nav.walls[nd_rng(&s) % (uint32_t)nav.nwalls];
                pos[0] = (w->l + w->r) / 2 + nd_range(&s, -250, 250);
                pos[1] = (w->t + w->b) / 2 + nd_range(&s, -250, 250);
            } else {
                pos[0] = (int32_t)(x_lo + (long)(nd_rng(&s) % (uint32_t)(x_hi - x_lo)));
                pos[1] = (int32_t)(y_lo + (long)(nd_rng(&s) % (uint32_t)(y_hi - y_lo)));
            }
            int32_t box[4] = { -nd_range(&s, 1, 60), -nd_range(&s, 1, 60), nd_range(&s, 1, 60), nd_range(&s, 1, 60) };
            sf_nav_rect chars[6];
            int nch = nd_range(&s, 0, 6);
            for (int i = 0; i < nch; i++) {
                int32_t cx = pos[0] + nd_range(&s, -150, 150), cy = pos[1] + nd_range(&s, -150, 150);
                chars[i] = (sf_nav_rect){ cx - 20, cy - 20, cx + 20, cy + 20, 0 };
            }
            int wo = nd_rng(&s) & 1, mode = nd_rng(&s) & 1;
            int a = sf_nav_area_free(&nav, pos, box, wo, chars, nch, mode);
            int b = sf_nav_area_free_ref(&nav, pos, box, wo, chars, nch, mode);
            queries++;
            if (a != b) {
                mdiff++;
                if (mdiff < 4) fprintf(stderr, "nav-diff: %s area_free (%d, %d) %d vs %d\n", mct.map_name, pos[0], pos[1], a, b);
            }
            int32_t to[2];
            int far = nd_rng(&s) % 4 == 0, kind = nd_rng(&s) % 3;
            int span = far ? (nd_rng(&s) % 4 == 0 ? 4000 : 900) : 40;
            to[0] = pos[0] + (kind == 1 ? 0 : nd_range(&s, -span, span));
            to[1] = pos[1] + (kind == 2 ? 0 : nd_range(&s, -span, span));
            int slide = kind ? nd_range(&s, 0, 4) : 0;
            int32_t o1[2], o2[2];
            int r1 = sf_nav_move_slide(&nav, pos, box, to, wo, chars, nch, mode, slide, o1);
            int r2 = sf_nav_move_slide_ref(&nav, pos, box, to, wo, chars, nch, mode, slide, o2);
            queries++;
            cut += r2;
            if (r1 != r2 || o1[0] != o2[0] || o1[1] != o2[1]) {
                mdiff++;
                if (mdiff < 4)
                    fprintf(stderr, "nav-diff: %s move (%d, %d) -> (%d, %d) slide %d: (%d, %d) %d vs (%d, %d) %d\n",
                            mct.map_name, pos[0], pos[1], to[0], to[1], slide, o1[0], o1[1], r1, o2[0], o2[1], r2);
            }
        }
        diffs += mdiff;
        sf_nav_free(&nav);
    }
    closedir(d);
    fprintf(stderr, "nav-diff: %ld maps, %ld walls, %ld queries (%ld moves cut short), %ld differences: %s\n",
            maps, walls_tot, queries, cut, diffs, diffs ? "WRONG" : "ok");
    return (int)diffs;
}

/* --test-reach: can the player still get to every place he could? Each trigger zone, NPC, usable
 * object and item on the map is walked to from the spawn twice, as the click does it: the old way
 * (a point over the grid of 160-unit cells, step_toward) and the engine's (the box over the exact
 * walls and the other bodies: the walker). A place reached the old way and not the new one is
 * listed. Returns how many. */
static int reach_walk(sf_game *g, int32_t sx, int32_t sy, int32_t tx, int32_t ty, int engine,
                      int32_t *ox, int32_t *oy) {
    sf_wp path[MAX_PATH];
    const sf_nav *nav = &g->w->nav;
    int n = engine ? player_path(nav, sx, sy, tx, ty, path, MAX_PATH)
                   : sf_nav_find_path(nav, sx, sy, tx, ty, path, MAX_PATH);
    double x = sx, y = sy;
    sf_walk w;
    int idx = 0, stuck = 0, repath = 0, dir = 0, steps = 0;
    sf_walk_start(&w, sx, sy);
    int32_t gx = n > 0 ? path[0].x : 0, gy = n > 0 ? path[0].y : 0;
    while (idx < n && steps++ < 6000) {
        if (engine) {
            g->px = (int32_t)llround(x);
            g->py = (int32_t)llround(y);
            int rc = player_walk_step(g, &w, &x, &y, gx, gy, 14.0, &dir);
            if (rc > 0) {
                idx++;
                repath = 0;
                stuck = 0;
                if (idx < n) { gx = path[idx].x; gy = path[idx].y; sf_walk_start(&w, (int32_t)x, (int32_t)y); }
            } else if (rc < 0 && ++stuck > 20) {
                int32_t fx = path[n - 1].x, fy = path[n - 1].y;
                n = idx = 0;
                if (!repath) {
                    repath = 1;
                    stuck = 0;
                    n = player_path(nav, (int32_t)llround(x), (int32_t)llround(y), fx, fy, path, MAX_PATH);
                    if (n > 0) { gx = path[0].x; gy = path[0].y; sf_walk_start(&w, (int32_t)x, (int32_t)y); }
                }
            } else if (rc == 0) {
                stuck = 0;
            }
        } else {
            int rc = step_toward(nav, &x, &y, path[idx].x, path[idx].y, 14.0, &dir);
            if (rc > 0) idx++;
            else if (rc < 0) break;
        }
    }
    *ox = (int32_t)llround(x);
    *oy = (int32_t)llround(y);
    return idx >= n;
}

int game_reach_test(sf_game *g, int32_t sx, int32_t sy) {
    int total = 0, old_ok = 0, new_ok = 0, lost = 0, gained = 0;
    /* The enemies and the companion stand still here and would wall off a corridor for good; in
     * the game they move (and die), so they are left out. The people (who stay where the scenario
     * put them) are not. */
    int partner_was = g->partner.active;
    if (!getenv("REACH_ENEMIES")) g->partner.active = 0;
    uint8_t was_active[MAX_ENEMIES];
    for (int i = 0; i < MAX_ENEMIES; i++) {
        was_active[i] = (uint8_t)g->w->enemies[i].active;
        if (!getenv("REACH_ENEMIES")) g->w->enemies[i].active = 0;
    }
    for (int pass = 0; pass < 4; pass++) {
        int count = pass == 0 ? g->w->mct.nobjs : pass == 1 ? MAX_NPCS : pass == 2 ? MAX_SOBJS : MAX_DROPS;
        for (int i = 0; i < count; i++) {
            int32_t tx, ty, ok_old, ok_new, ox, oy;
            const char *kind, *name = "";
            if (getenv("REACH_ONLY") && atoi(getenv("REACH_ONLY")) != pass * 1000 + i) continue; /* pass * 1000 + index */
            int zone = pass == 0;
            const sf_mct_obj *zo = NULL;
            if (pass == 0) {
                zo = &g->w->mct.objs[i];
                if (zo->model_id > 0 || zo->rect[2] <= zo->rect[0]) continue;
                tx = zo->x + (zo->rect[0] + zo->rect[2]) / 2;
                ty = zo->y + (zo->rect[1] + zo->rect[3]) / 2;
                kind = "zone";
            } else if (pass == 1) {
                const npc_t *c = &g->w->npcs[i];
                if (!c->active || !c->shown) continue;
                tx = c->x; ty = c->y; kind = "npc"; name = c->name;
            } else if (pass == 2) {
                const sobj_t *so = &g->w->sobjs[i];
                if (!so->active || !so->usable) continue;
                tx = so->x; ty = so->y; kind = "object"; name = so->name;
            } else {
                const drop_t *d = &g->w->drops[i];
                if (!d->active) continue;
                tx = d->x; ty = d->y; kind = "item";
            }
            for (int engine = 0; engine < 2; engine++) {
                int arrived = reach_walk(g, sx, sy, tx, ty, engine, &ox, &oy);
                double dx = tx - ox, dy = ty - oy, d2 = dx * dx + dy * dy;
                int ok;
                const int32_t *rr = pass == 1 ? g->w->npcs[i].rect : pass == 2 ? g->w->sobjs[i].rect : DROP_RECT;
                if (zone) ok = zone_contains(zo, ox, oy);
                else if (pass == 3) ok = click_in_reach(ox, oy, tx, ty, rr);
                else ok = click_in_reach(ox, oy, tx, ty, rr) || (arrived && d2 <= TALK_RANGE_BLOCKED * TALK_RANGE_BLOCKED);
                if (engine) ok_new = ok; else ok_old = ok;
            }
            total++;
            old_ok += ok_old;
            new_ok += ok_new;
            if (ok_old && !ok_new) {
                int32_t o1, o2, n1, n2;
                if (getenv("REACH_TRACE")) {
                    reach_walk(g, sx, sy, tx, ty, 0, &o1, &o2);
                    reach_walk(g, sx, sy, tx, ty, 1, &n1, &n2);
                    fprintf(stderr, "reach: %s %d: from (%d, %d) to (%d, %d); old ends (%d, %d), walker ends (%d, %d)\n",
                            kind, i, sx, sy, tx, ty, o1, o2, n1, n2);
                }
                lost++;
                fprintf(stderr, "reach: LOST %s %d %s at (%d, %d)\n", kind, i, name, tx, ty);
            } else if (!ok_old && ok_new) {
                gained++;
            }
        }
    }
    for (int i = 0; i < MAX_ENEMIES; i++) g->w->enemies[i].active = was_active[i];
    g->partner.active = partner_was;
    fprintf(stderr, "reach: %d places, %d reached the old way, %d with the walker, %d lost, %d gained: %s\n",
            total, old_ok, new_ok, lost, gained, lost ? "WRONG" : "ok");
    return lost;
}

/* One engine tick of the script: every [EXECFUNCTION] block, then [ONJUDGE]
 * for each zone the player stands in. Zones the player arrived inside stay
 * quiet until left, so a portal does not bounce back. */
/* Starts the batch SETTINGRAIN asked for and lets every streak fall (0x41fe20): five rand() draws
 * a streak in the engine's order (x, speed, length, opacity, angle), start y = -30, the head
 * (speed * age / 100) along the angle, the streak gone once the head is at y >= 479. The draw
 * (draw_rain) shows the age the engine drew at: one less than the age this leaves. */
static void rain_head(const rain_t *r, int age, int *hx, int *hy) {
    int d = r->speed * age / 100;
    *hx = r->x + (int)(r->ca * d);
    *hy = -30 - (int)(r->sa * d);
}

static void game_rain_tick(sf_game *g) {
    for (int n = 0; n < g->rain_batch && g->nrain < MAX_RAIN; n++) {
        rain_t *r = &g->rain[g->nrain++];
        r->age = 0;
        r->x = sf_rng_next(&sf_crt) % (SCREEN_W + 360) - 180;
        r->speed = 2000 + sf_rng_next(&sf_crt) % 1000;
        r->len = 5 + sf_rng_next(&sf_crt) % 10;
        r->alpha = 300 + sf_rng_next(&sf_crt) % 701;
        double a = 4.712388 - 3.141592 / (double)(sf_rng_next(&sf_crt) % 10 + 10);
        r->ca = cos(a);
        r->sa = sin(a);
    }
    g->rain_batch = 0;
    int k = 0;
    for (int i = 0; i < g->nrain; i++) {
        rain_t *r = &g->rain[i];
        int hx, hy;
        rain_head(r, r->age, &hx, &hy);
        if (hy >= 0x1df) continue;
        r->age++;
        g->rain[k++] = *r;
    }
    g->nrain = k;
}

static void blend_px(sf_surface *s, int x, int y, uint32_t rgb, int alpha) {
    if (x < 0 || y < 0 || x >= s->w || y >= s->h) return;
    uint32_t *p = s->px + (long)y * s->pitch + x, d = *p, o = 0;
    for (int sh = 0; sh < 24; sh += 8) {
        int dc = (int)(d >> sh & 255), sc = (int)(rgb >> sh & 255);
        o |= (uint32_t)sf_blend_ch(dc, sc, alpha) << sh;
    }
    *p = 0xFF000000u | o;
}

/* ---- the level-up message (0x450fb0, shown by 0x451a40, closed by 0x451cb0) ----
 * Built by the level-up routine 0x412fb0 (its only caller: no equipment change makes one) from
 * the base block before and after, as a text window of flags 0xa1 (a filled box, sized to its
 * text, centred in 640 x 416): black at 25 %, light-grey text, a white frame at 50 % one pixel
 * outside it. 900 ticks; the first 60 it stands, then it slides to the top right corner in 10
 * ticks and stays; a click inside it after the first 30 ticks closes it and is eaten. */

enum { LVMSG_TICKS = 900, LVMSG_STAND = 840, LVMSG_CLICKABLE = 870, LVMSG_COLW = 6, LVMSG_LINEH = 12 };

static void lvmsg_add(char *buf, size_t cap, const char *s) {
    size_t n = strlen(buf);
    if (n + 1 < cap) snprintf(buf + n, cap - n, "%s", s);
}

static void lvmsg_fmt(char *buf, size_t cap, const char *fmt, int v) {
    char tmp[96];
    snprintf(tmp, sizeof tmp, fmt, v);
    lvmsg_add(buf, cap, tmp);
}

static void lvmsg_class_name(int cls, int sex, char *out, size_t cap) {
    const char *n = cls == SF_CLASS_HUNTER ? "Hunter" : cls == SF_CLASS_WARRIOR ? "Warrior"
                  : cls == SF_CLASS_WIZARD ? (sex ? "Wizard" : "Witch")
                  : cls == SF_CLASS_NOVICE ? "Mercenary" : "";
    snprintf(out, cap, "%s", n);
}

/* The window's rect on a 640 x 480 screen, from its text. */
static void lvmsg_layout(sf_game *g) {
    int lines = 0, widest = 0, cur = 0, any = 0;
    for (const char *c = g->lvmsg; *c; c++) {
        any = 1;
        if (*c == '\n') {
            lines++;
            if (cur > widest) widest = cur;
            cur = 0;
            any = 0;
        } else {
            cur++;
        }
    }
    if (any) {
        lines++;
        if (cur > widest) widest = cur;
    }
    if (lines < 1) lines = 1;
    g->lvmsg_w = widest * LVMSG_COLW + 8;
    g->lvmsg_h = lines * LVMSG_LINEH + 8;
    g->lvmsg_x0 = (640 - g->lvmsg_w) / 2;
    g->lvmsg_y0 = (416 - g->lvmsg_h) / 2;
}

/* One tick of the window (0x451a40): after the first 60 ticks it slides to the top right in 10,
 * then the counter runs down and the window goes at 0. */
void game_lvmsg_tick(sf_game *g) {
    if (g->lvmsg_ticks <= 0) return;
    g->lvmsg_x = g->lvmsg_x0;
    g->lvmsg_y = g->lvmsg_y0;
    if (g->lvmsg_ticks < LVMSG_STAND) {
        int k = LVMSG_STAND - g->lvmsg_ticks;
        int x = ((640 - g->lvmsg_x0 - g->lvmsg_w) * k) / 10 + g->lvmsg_x0;
        int y = g->lvmsg_y0 - (g->lvmsg_y0 * k) / 10;
        if (x > 640 - g->lvmsg_w) x = 640 - g->lvmsg_w;
        if (y < 1) y = 1;
        g->lvmsg_x = x;
        g->lvmsg_y = y;
    }
    g->lvmsg_ticks--;
}

/* A click on the window (0x451cb0): after 30 ticks, inside it, it closes and the click is spent.
 * (mx, my) are screen pixels. Returns 1 if it ate the click. */
int game_lvmsg_click(sf_game *g, int mx, int my) {
    if (g->lvmsg_ticks <= 0 || g->lvmsg_ticks >= LVMSG_CLICKABLE) return 0;
    int x = mx - (SCREEN_W - 640) / 2;
    if (x < g->lvmsg_x || x >= g->lvmsg_x + g->lvmsg_w || my < g->lvmsg_y || my >= g->lvmsg_y + g->lvmsg_h)
        return 0;
    g->lvmsg_ticks = 0;
    return 1;
}

/* Builds the message from the base block before (`old`) and now, and shows it. */
void game_levelup_msg(sf_game *g, const sf_pstat *old) {
    static const struct { int stat; const char *fmt; } rows[13] = {
        { SF_PS_HP_MAX, "  HP                    +%4d    \n" },
        { SF_PS_MP_MAX, "  MP                    +%4d    \n" },
        { SF_PS_ATTACK_SPEED, "  Attack Speed          +%4d    \n" },
        { SF_PS_WALK_SPEED, "  Walking Speed         +%4d    \n" },
        { SF_PS_STRENGTH, "  Strength              +%4d    \n" },
        { SF_PS_ATTACK, "  Attack                +%4d    \n" },
        { SF_PS_DEFENSE, "  Defense               +%4d    \n" },
        { SF_PS_HIT, "  Hit Rate              +%4d    \n" },
        { SF_PS_EVASION, "  Evasion Rate          +%4d    \n" },
        { SF_PS_M_ATTACK, "  Magical Attack        +%4d    \n" },
        { SF_PS_M_DEFENSE, "  Magical Defense       +%4d    \n" },
        { SF_PS_M_HIT, "  Magical Hit Rate      +%4d    \n" },
        { SF_PS_M_EVASION, "  Magical Evasion Rate  +%4d    \n" },
    };
    /* the engine's own literals; the sheet's own names (table 600) say "Earth Spears" */
    static const char *const spell[SF_PSTAT_NSPELLS] = {
        "Transport", "Fire Ball", "Ice Bolt", "Plasma", "Hell Fire", "Ice Blast", "Heal", "Moon",
        "Berserker", "Energy Shield", "Earth Spear", "Flame Strike", "Dread Deathscythe",
        "Lightning Storm", "Medusa", "Sonic Blade", "Mud Javelin", "Identify", "Magic Shield ",
        "Counter Burst", "Explosion", "Elemental Strike",
    };
    const int32_t *o = old->stats, *n = g->ps.stats;
    char *t = g->lvmsg;
    const size_t cap = sizeof g->lvmsg;
    t[0] = 0;
    if (o[SF_PS_LEVEL] != n[SF_PS_LEVEL]) lvmsg_fmt(t, cap, "Level %d\n", n[SF_PS_LEVEL]);
    lvmsg_add(t, cap, "\n");
    for (int i = 0; i < 13; i++)
        if (o[rows[i].stat] != n[rows[i].stat]) lvmsg_fmt(t, cap, rows[i].fmt, n[rows[i].stat] - o[rows[i].stat]);
    lvmsg_add(t, cap, "\n");
    int got = 0;
    for (int i = 0; i < SF_PSTAT_NSPELLS; i++)
        if (old->spell_flags[i] == 0 && g->ps.spell_flags[i] != 0) {
            char line[64];
            snprintf(line, sizeof line, "Acquired [%s]\n", spell[i]);
            lvmsg_add(t, cap, line);
            got = 1;
        }
    if (got) lvmsg_add(t, cap, "\n");
    char name[16], line[96];
    lvmsg_class_name(n[SF_PS_CLASS_OFFER], n[SF_PS_SEX], name, sizeof name);
    if (n[SF_PS_LEVEL] == 5) {
        snprintf(line, sizeof line, "Changed your occupation to [%s]\n\n", name);
        lvmsg_add(t, cap, line);
    } else if (n[SF_PS_CLASS] != n[SF_PS_CLASS_OFFER]) {
        snprintf(line, sizeof line, "It is possible to change your occupation to [%s]\n\n", name);
        lvmsg_add(t, cap, line);
    }
    lvmsg_layout(g);
    g->lvmsg_ticks = LVMSG_TICKS;
    game_lvmsg_tick(g); /* the creation draws once, as 0x451a40 is called at the end of 0x450fb0 */
}

/* The window: the box, its frame and its text (what the window list and 0x451a40's four lines
 * draw each frame). */
void draw_levelup_msg(sf_surface *s, const sf_game *g) {
    if (!g || g->lvmsg_ticks <= 0 || g->lvmsg[0] == 0) return;
    int ox = (SCREEN_W - 640) / 2, x = ox + g->lvmsg_x, y = g->lvmsg_y, w = g->lvmsg_w, h = g->lvmsg_h;
    /* the four lines first, the box's fill over them (their right and bottom ones lie on its last column and row) */
    for (int i = 0; i <= w; i++) {
        blend_px(s, x - 1 + i, y - 1, 0xFFFFFFu, 500);
        blend_px(s, x - 1 + i, y - 1 + h, 0xFFFFFFu, 500);
    }
    for (int i = 0; i <= h; i++) {
        blend_px(s, x - 1, y - 1 + i, 0xFFFFFFu, 500);
        blend_px(s, x - 1 + w, y - 1 + i, 0xFFFFFFu, 500);
    }
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) blend_px(s, xx, yy, 0x000000u, 250);
    int row = 0, col = 0;
    for (const char *c = g->lvmsg; *c; c++) {
        if (*c == '\n') {
            row++;
            col = 0;
            continue;
        }
        draw_glyph(s, x + 4 + col * LVMSG_COLW, (y + 6 + row * LVMSG_LINEH) - 2, (unsigned char)*c, 0xFFE0E0E0u);
        col++;
    }
}

void draw_rain(sf_surface *s, const sf_game *g) {
    uint32_t rgb = (uint32_t)g->rain_rgb[0] << 16 | (uint32_t)g->rain_rgb[1] << 8 | g->rain_rgb[2];
    for (int i = g->nrain - 1; i >= 0; i--) { /* the engine's list starts with the newest */
        const rain_t *r = &g->rain[i];
        int hx, hy;
        rain_head(r, r->age - 1, &hx, &hy);
        int ex = hx + (int)(r->ca * r->len), ey = hy - (int)(r->sa * r->len);
        /* RKC_DIB::DrawLine: n = |dx| + 1, m = |dy| + 1; the long side steps by one, the other by i * short / long */
        int n = abs(ex - hx) + 1, m = abs(ey - hy) + 1, sx = ex < hx ? -1 : 1, sy = ey < hy ? -1 : 1;
        if (m < n)
            for (int j = 0; j < n; j++) blend_px(s, hx + sx * j, hy + sy * (j * m / n), rgb, r->alpha);
        else
            for (int j = 0; j < m; j++) blend_px(s, hx + sx * (j * n / m), hy + sy * j, rgb, r->alpha);
    }
}

/* The STARTVISUAL clock, one call a 33 ms tick: each page fades in from black
 * over 120 ticks, input only counts after 300, then turns the page (VisualNN
 * has several) or closes (Waiting.njp shows its pattern 4 alone). */
void game_visual_tick(sf_game *g) {
    if (g->vis_len < 0) return;
    if (g->vis_tick == 0 && !g->vis_loaded) {
        char dir[1600], path[1800], name[32];
        snprintf(dir, sizeof dir, "%s/System/Common/Pattern", g->gamedir ? g->gamedir : ".");
        if (g->vis_id == 0) snprintf(name, sizeof name, "Waiting.njp");
        else snprintf(name, sizeof name, "Visual%02d.njp", (int)g->vis_id);
        g->vis_loaded = sf_path_ci(path, sizeof path, dir, name) && sf_upd_load(&g->vis_upd, path) == 0;
        if (!g->has_wait_icon)
            g->has_wait_icon = sf_path_ci(path, sizeof path, dir, "WaitIcon.njp") &&
                               sf_upd_load(&g->wait_icon, path) == 0 && g->wait_icon.npatterns > 0;
        if (!g->vis_loaded) fprintf(stderr, "visual: cannot read %s\n", name);
    }
    if (!g->vis_loaded) { g->vis_len = -1; return; }
    if (++g->vis_tick < g->vis_len) { g->vis_click = 0; return; }
    if (!g->vis_click) return;
    g->vis_click = 0;
    if (g->vis_id != 0 && ++g->vis_page < g->vis_upd.npatterns) {
        g->vis_tick = 1;
        return;
    }
    sf_upd_free(&g->vis_upd);
    g->vis_loaded = 0;
    g->vis_len = -1;
}

void game_trigger_endgame(sf_game *g, int vis_id) {
    if (!g) return;
    g->endgame_pending = 1;
    g->endgame_vis_id = vis_id;
}

void draw_visual(sf_surface *s, const sf_game *g) {
    if (g->vis_len < 0 || !g->vis_loaded) return;
    int idx = g->vis_id == 0 ? 4 : g->vis_page;
    if (idx >= g->vis_upd.npatterns) return;
    /* The engine fades with the counter as it was before the tick's increment (0 on the first frame). */
    int c0 = g->vis_tick > 0 ? g->vis_tick - 1 : 0;
    int k = c0 < 120 ? c0 * 1000 / 120 : 1000;
    int16_t tint[3] = { (int16_t)k, (int16_t)k, (int16_t)k };
    int ox = (SCREEN_W - 640) / 2, oy = (SCREEN_H - 480) / 2;
    fill_rect(s, 0, 0, s->w, s->h, 0xFF000000u);
    /* The picture's packet has flags 5 (no colour key, 0x417bd0): palette index 0 is painted. */
    sf_draw_pattern_nokey(s, &g->vis_upd, idx, ox - g->vis_upd.patterns[idx].rect[0],
                          oy - g->vis_upd.patterns[idx].rect[1], -1, 1000, tint);
    if (g->vis_tick >= g->vis_len && g->has_wait_icon) { /* WaitIcon bobs: input is taken */
        int b = g->vis_tick % 15;
        sf_draw_pattern_tinted(s, &g->wait_icon, 0, ox + 590 + (b < 5 ? 0 : b < 10 ? 8 : 16),
                               oy + 440, -1, 1000, tint);
    }
}

/* Card.Njp places (640x480 screen): the house's row at y 70, the player's at
 * y 210 shifted 24 px left; HIT and STAND under the table. */


static void card_deal(sf_game *g, sf_card_hand *h, int down) {
    sf_card_deal(&g->card, h, &sf_crt, down, 0); /* 0x4035a0: the game's rand(), redrawn on a taken card */
}

/* One 33 ms tick of the table: the deal (house, player, house face down,
 * player), the player's hits, then the house draws to 17; 200 ticks show the
 * outcome before [ENDCARDGAME] runs. */
/* The table's sounds (0x40da90): clip 0x2c on every card dealt, 0x40 when
 * the result is the player's win and 0x41 when it is the house's. */
static void card_clip(sf_game *g, int clip) {
    if (g->au) audio_play_sfx(g->au, clip, 0.7f);
}

void game_card_tick(sf_game *g) {
    if (!g->card_on) return;
    int click = g->card_click;
    g->card_click = 0;
    if (g->card_end > 0) {
        if (click && g->card_end < 200) g->card_end = 1; /* a press anywhere shuts the outcome */
        if (g->card_end == 200) {
            g->card_result = sf_card_result(&g->card);
            if (g->card_result == 1) card_clip(g, 0x40);
            else if (g->card_result == 2) card_clip(g, 0x41);
        }
        if (--g->card_end == 0) {
            g->card_on = 0;
            if (g->has_vm) sf_scr_run(&g->vm, SF_SCS_ST_ENDCARDGAME, -1);
        }
        return;
    }
    if (!g->card_dealt) {
        int t = ++g->card_t;
        if (t == 15) { g->card_fly = 0; card_deal(g, &g->card.house, 0); card_clip(g, 0x2c); }
        if (t == 30) { g->card_fly = 1; card_deal(g, &g->card.player, 0); card_clip(g, 0x2c); }
        if (t == 45) { g->card_fly = 0; card_deal(g, &g->card.house, 1); card_clip(g, 0x2c); }
        if (t == 60) {
            card_clip(g, 0x2c);
            g->card_fly = 0;
            card_deal(g, &g->card.player, 0);
            g->card_dealt = 1;
            g->card_t = 0;
        }
        return;
    }
    /* the buttons, and the same tick goes on with the flight they start */
    if (click && g->card_fly == 0 && g->card_t % 15 == 0) {
        if (click == 1) {
            g->card_pending = 1;
            g->card_t++;
        } else if (click == 2) {
            g->card_fly = 1;
            g->card_stood = 1;
            if (g->card_house_done) g->card_end = 200;
            g->card_t = 1;
            sf_card_reveal(&g->card.house);
            if (g->card_end) { /* settled at once: the outcome's own tick runs now */
                game_card_tick(g);
                return;
            }
        }
    }
    if (g->card_t % 15) g->card_t++;
    if (g->card_t % 15 == 0 && g->card_fly == 1) { /* the house's turn */
        sf_card_reveal(&g->card.house);
        if (!g->card_pending) {
            if (!g->card_house_done) {
                int v = sf_card_value(&g->card.house);
                if (v > 16) g->card_house_done = 1;
                if (v == -1) {
                    g->card_house_done = 1;
                    g->card_end = 200;
                } else if (g->card_house_done) {
                    g->card_end = 200;
                } else {
                    g->card_pending = 1;
                    g->card_t++;
                }
            }
        } else if (!g->card_house_done) {
            card_deal(g, &g->card.house, 0);
            card_clip(g, 0x2c);
            g->card_pending = 0;
            g->card_t++;
        }
    }
    if (g->card_t % 15 == 0 && g->card_fly == 0 && g->card_pending) { /* a hit */
        card_deal(g, &g->card.player, 0);
        card_clip(g, 0x2c);
        g->card_t++;
        if (sf_card_value(&g->card.player) == -1) {
            g->card_stood = 1;
            g->card_house_done = 1;
            g->card_end = 200;
            sf_card_reveal(&g->card.house);
        }
        g->card_pending = 0;
    }
}

static void card_pat(sf_surface *s, const sf_upd *u, int idx, int x, int y, int alpha) {
    if (idx < 0 || idx >= u->npatterns) return;
    /* the table (65) and the BLACKJACK / BUST labels (57, 58) are the engine's flag 5, no key */
    if (idx == 65 || idx == 57 || idx == 58)
        sf_draw_pattern_nokey(s, u, idx, x, y, -1, alpha, NULL);
    else
        sf_draw_pattern_alpha(s, u, idx, x, y, -1, alpha);
}

/* 0x40da90's drawing, in its order (layer 14, the windows' own: under the bar). */
void draw_card_game(sf_surface *s, sf_game *g, const char_assets *pl, uint32_t weapon_layer) {
    if (!g->card_on) return;
    if (!g->card_loaded) {
        char dir[1600], path[1800];
        snprintf(dir, sizeof dir, "%s/System/Game/Pattern", g->gamedir ? g->gamedir : ".");
        g->card_loaded = sf_path_ci(path, sizeof path, dir, "Card.Njp") &&
                         sf_upd_load(&g->card_upd, path) == 0 ? 1 : -1;
    }
    if (g->card_loaded < 0) return;
    const sf_upd *u = &g->card_upd;
    int ox = (SCREEN_W - 640) / 2, oy = (SCREEN_H - 480) / 2;
    card_pat(s, u, 65, ox + 32, oy + 40, 1000);                      /* the table */
    for (int x = 562; x > 492; x -= 10) card_pat(s, u, 53, ox + x, oy + 60, 1000); /* the deck */
    if (g->items->has_status && g->items->status.npatterns > 119) /* the frame, over the deck's edge */
        sf_draw_pattern_nokey(s, &g->items->status, 119, ox, oy, -1, 1000, NULL);
    for (int row = 0; row < 2; row++) { /* 0 the house, 1 the player */
        const sf_card_hand *h = row ? &g->card.player : &g->card.house;
        int x0 = ox + 182 - 24 * row, y = oy + 70 + 140 * row;
        for (int i = 0; i < h->n; i++) {
            int x = h->n < 5 ? x0 + 80 * i
                  : i == h->n - 1 ? x0 + 240 : x0 + i * (240 / (h->n - 1));
            card_pat(s, u, 54, x - 3, y + 3, 500);
            card_pat(s, u, sf_card_pattern(h->c[i]), x, y, 1000);
        }
    }
    card_pat(s, u, 55, ox + 80, oy + 120, 1000); /* the dealer and the shadow */
    card_pat(s, u, 56, ox + 80, oy + 120, 500);
    draw_card_figures(s, g, pl, weapon_layer, ox, oy);
    if (!g->card_stood) {
        card_pat(s, u, 63, ox + CARD_HIT_X - 3, oy + CARD_BTN_Y + 3, 500);
        card_pat(s, u, 59, ox + CARD_HIT_X, oy + CARD_BTN_Y, 1000);
        card_pat(s, u, 63, ox + CARD_STAND_X - 3, oy + CARD_BTN_Y + 3, 500);
        card_pat(s, u, 60, ox + CARD_STAND_X, oy + CARD_BTN_Y, 1000);
    }
    int k = g->card_t % 15; /* the next card on its way from the deck */
    if (k && (!g->card_dealt || g->card_pending)) {
        const sf_card_hand *h = g->card_fly ? &g->card.house : &g->card.player;
        int tx = h->n + 1 < 5 ? (h->n + 1) * 80 + 78 + 24 * g->card_fly : 398 + 24 * g->card_fly;
        int ty = g->card_fly ? 70 : 210;
        int x = 492 + (tx - 492) * k / 15, y = 60 + (ty - 60) * k / 15;
        card_pat(s, u, 54, ox + x - 3, oy + y + 3, 500);
        card_pat(s, u, 53, ox + x, oy + y, 1000);
    }
    if (g->card_end == 0) return;
    for (int row = 0; row < 2; row++) { /* BLACKJACK / BUST */
        const sf_card_hand *h = row ? &g->card.player : &g->card.house;
        int v = sf_card_value(h), p = v == -1 ? 58 : h->n == 2 && v == 21 ? 57 : -1;
        if (p >= 0) card_pat(s, u, p, ox + (row ? 196 : 220), oy + (row ? 242 : 102), 1000);
    }
    if (g->card_end == 200) return; /* the outcome is settled on the next tick */
    int ph = g->card_result == 1 ? 62 : g->card_result == 2 ? 61 : 66; /* house's label */
    int pp = g->card_result == 1 ? 61 : g->card_result == 2 ? 62 : 66;
    card_pat(s, u, 64, ox + 36, oy + 143, 500);
    card_pat(s, u, ph, ox + 39, oy + 140, 1000);
    card_pat(s, u, 64, ox + 483, oy + 203, 500);
    card_pat(s, u, pp, ox + 486, oy + 200, 1000);
}

void game_npcs_early(sf_game *g) {
    if (!g->has_vm) return;
    game_npcs_tick(g);
    g->npcs_ticked = 1;
}

void game_script_tick(sf_game *g) {
    if (!g->has_vm) {
        if (!g->rain_split) game_rain_tick(g);
        return;
    }
    g->w->nlabels = 0;
    g->unlock_sw = 0;
    /* 0x4050f0 counts the name down only on a draw of the icons: not in view mode 1 or 0x11 (item window, trade, full-width windows) */
    if (g->quest_flash > 0 && !(g->inv && (g->inv->open || g->inv->special_open || g->inv->shop || g->inv->full_window)))
        g->quest_flash--;
    if (g->npcs_ticked) g->npcs_ticked = 0;
    else game_npcs_tick(g);
    sf_scr_run(&g->vm, SF_SCS_ST_EXECFUNCTION, -1);
    sf_scr_run_onjudge(&g->vm, judge_hit, g);
    /* the rain objects tick after the script: a SETTINGRAIN of this tick draws its streaks in this tick
     * (difftest 00000006: the original's draws of the batch are in frame 1, with the first EXECFUNCTION); in the frame the
     * original's HUD bars (their sparks) tick between the script and the rain (sfplay: game_rain_after) */
    if (!g->rain_split) game_rain_tick(g);
}

/* A world tick of a map only clients stand on (0x4274f0 in play mode 1 runs every map that has a player): the people, the
 * enemies, the falling items, the shots, the effects and the script, in the order of the host's own map. */
void game_foreign_tick(sf_game *g) {
    sf_world *w = g->w;
    int kills = 0, order[MAX_ENEMIES];
    game_npcs_early(g);
    world_enemy_order(w, order);
    for (int k = 0; k < MAX_ENEMIES; k++) {
        enemy_t *e = &w->enemies[order[k]];
        if (!e->active) continue;
        const sf_caf *caf = e->hole || e->asset_idx < 0 ? NULL : &w->enemy_cache[e->asset_idx].caf;
        if (e->state != ST_DEAD) {
            if (e->brain) enemy_tick(g, e, caf, g->px, g->py, NULL);
        } else if (e->hole) {
            if (e->death_t >= 0) game_corpse_tick(g, e, NULL);
            e->active = 0;
        } else if (e->death_t < 0 || game_corpse_tick(g, e, caf)) {
            e->active = 0;
        }
        if (e->shake) e->shake--;
    }
    for (int i = 0; i < MAX_DROPS; i++)
        if (w->drops[i].active && w->drops[i].item) {
            w->drops[i].halo++;
            sf_drop_fall_step(&w->drops[i].fall);
        }
    game_tick_objects(g, g->px, g->py, &kills, NULL);
    game_tick_effects(g);
    game_update_scripts(g, 1);
    g->warp_pending = g->dlg->open = g->endgame_pending = 0; /* a script's word to a player who is not on this machine */
}

void game_rain_after(sf_game *g, int ticks) {
    for (int i = 0; i < ticks; i++) game_rain_tick(g);
}

/* Advances the script clock: the engine's logic thread runs one tick every
 * 33 ms, talk box or not. */
void game_update_scripts(sf_game *g, int ticks) {
    if (!g->has_vm) return;
    for (int n = 0; n < ticks; n++) {
        game_script_tick(g);
        if (g->warp_pending) break;
    }
    game_sync_objects(g);
}

void game_script_stop(sf_game *g) {
    if (g->has_vm) sf_scr_free(&g->vm);
    g->has_vm = 0;
    free(g->enemy_dead);
    g->enemy_dead = NULL;
    g->nenemy_dead = 0;
    free(g->enemy_phase);
    g->enemy_phase = NULL;
    g->nenemy_phase = 0;
    g->w->nlabels = 0;
}


/* Test hook (--test-shield): the player's hurt routine against each damage kind with the shields
 * on, one line a case (0x443cb0): which of HP, MP, the buffs, the equipment and the attacker
 * moved. The first live enemy with stats is the attacker. */
void game_shield_test(sf_game *g) {
    enemy_t *e = NULL;
    for (int i = 0; i < MAX_ENEMIES && !e; i++)
        if (g->w->enemies[i].active && g->w->enemies[i].has_es && g->w->enemies[i].state != ST_DEAD)
            e = &g->w->enemies[i];
    if (!e) {
        fprintf(stderr, "shield-test: no enemy with stats\n");
        return;
    }
    static const struct { const char *name; int e, m, c, magic, melee, mp, hp, dmg; } cases[] = {
        { "energy shield, blow",           1, 0, 0, 0, 1, 100, 100, 30 },
        { "energy shield, arrow or trap",  1, 0, 0, 0, 0, 100, 100, 30 },
        { "energy shield, MP short",       1, 0, 0, 0, 1,  10, 100, 30 },
        { "energy shield, spell",          1, 0, 0, 1, 0, 100, 100, 30 },
        { "magic shield, spell",           0, 1, 0, 1, 0, 100, 100, 50 },
        { "magic shield, arrow",           0, 1, 0, 0, 0, 100, 100, 50 },
        { "magic shield, MP short",        0, 1, 0, 1, 0,   1, 100, 50 },
        { "counter burst, HP high",        0, 0, 1, 0, 1, 100, 100, 50 },
        { "counter burst, fatal blow",     0, 0, 1, 0, 1, 100,   5, 50 },
        { "all three, MP short",           1, 1, 1, 1, 1,   1, 100, 50 },
    };
    int hp = 100;
    int *old_hp = g->php;
    g->php = &hp;
    int32_t hmax = g->eff[SF_PS_HP_MAX], mmax = g->eff[SF_PS_MP_MAX];
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        hp = cases[k].hp;
        g->eff[SF_PS_HP_MAX] = 100;
        g->eff[SF_PS_MP_MAX] = 200;
        g->eff[SF_PS_MP] = cases[k].mp;
        g->buff_eshield = cases[k].e;
        g->buff_mshield = cases[k].m;
        g->buff_counter = cases[k].c;
        g->hit_magic = cases[k].magic;
        g->hurt_new = 0;
        g->hp_unapplied = 0; /* each case is a fresh tick */
        int ehp = e->hp;
        actor_state saved = e->state;
        sf_stagger_attack a;
        sf_stagger_attack_plain(&a);
        a.chance = 100;
        a.time = 10;
        int dur0 = 0, dur1 = 0;
        for (int s = 0; s < SF_EQUIP_ACCESSORY; s++) dur0 += g->inv->eq[s] ? g->inv->eq_st[s].durability : 0;
        int took = game_player_struck(g, cases[k].dmg, cases[k].melee, cases[k].melee ? e : NULL, &a, 0);
        for (int s = 0; s < SF_EQUIP_ACCESSORY; s++) dur1 += g->inv->eq[s] ? g->inv->eq_st[s].durability : 0;
        fprintf(stderr, "shield-test %-30s hit %2d -> HP loss %2d, MP %3d -> %3d, buffs e%d m%d c%d, "
                "stagger %d, wear %d, attacker HP %d -> %d\n",
                cases[k].name, cases[k].dmg, took, cases[k].mp, (int)g->eff[SF_PS_MP], g->buff_eshield,
                g->buff_mshield, g->buff_counter, g->hurt_new, dur0 - dur1, ehp, e->hp);
        e->hp = ehp;
        e->state = saved;
        g->hurt_new = 0;
    }
    g->hp_unapplied = 0;
    g->php = old_hp;
    g->eff[SF_PS_HP_MAX] = hmax;
    g->eff[SF_PS_MP_MAX] = mmax;
    g->buff_eshield = g->buff_mshield = g->buff_counter = 0;
    g->hit_magic = 0;
}

/* Test hook (--test-click): what the right click may cast (0x441c00) and where it aims (0x449a40). */
void game_click_rules_test(sf_game *g) {
    int pw = g->power_ticks;
    g->power_ticks = 900;
    static const int sp[] = { SF_SPELL_MOON, SF_SPELL_BERSERKER, SF_SPELL_ENERGY_SHIELD };
    for (size_t i = 0; i < 3; i++) { /* learned, so only the click's own rules refuse */
        g->ps.spell_flags[sp[i]] = 3;
        if (g->ps.spell_level[sp[i]] < 1) g->ps.spell_level[sp[i]] = 1;
    }
    g->ps.spell_flags[SF_SPELL_SONIC_BLADE] = 3;
    if (g->ps.spell_level[SF_SPELL_SONIC_BLADE] < 1) g->ps.spell_level[SF_SPELL_SONIC_BLADE] = 1;
    for (size_t i = 0; i < 3; i++)
        for (int sh = 0; sh < 2; sh++)
            fprintf(stderr, "click-rules: power mode, spell %d, %s click: %s\n", sp[i], sh ? "SHIFT" : "plain",
                    game_can_cast_ex(g, sp[i], 1, 100, sh) ? "allowed" : "refused");
    g->power_ticks = pw;
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    fprintf(stderr, "click-rules: Sonic Blade with weapon subtype %d: %s\n", w ? w->subtype : -1,
            game_can_cast_ex(g, SF_SPELL_SONIC_BLADE, 1, 100, 0) ? "allowed" : "refused");
    fprintf(stderr, "click-rules: aimed at the enemy:");
    for (int s = 0; s < SF_PSTAT_NSPELLS; s++)
        if (game_spell_aims_at_enemy(s)) fprintf(stderr, " %d", s);
    fprintf(stderr, "\n");
}
