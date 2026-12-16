/* OpenSF "Companion's Bag" (OSF_X(pet_bag); not in the original): the companion carries a 9 x 4 bag (list PET_LIST) and
 * takes it to town on its own to sell what is in it. The goods leave the bag as it sets off and their price, what a
 * shop pays, waits in g->pet.gold until it is back PET_TRIP_TICKS later; meanwhile there is no companion on the map.
 * The trip goes on whatever the switch says, so nothing is lost by turning it off. Bag and trip are kept in the
 * save's sidecar (docs/formats.md "<save>.osx"): the .Ssv never holds them. */
#include "play.h"

#define TAG_TRIP SF_OSX_TAG('P', 'E', 'T', 'T') /* i32 ticks left, i32 gold */
#define TAG_ITEM SF_OSX_TAG('P', 'E', 'T', 'I') /* i32 identified, i32 kept, the instance bytes of an .Ssv record */

enum { NOTE_TICKS = 150, STATE_MAX = 256 };

static void put32(uint8_t *p, int32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)((uint32_t)v >> (8 * i)); }
static int32_t get32(const uint8_t *p) {
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

int pet_takes(const sf_item *it) { /* special items have their own lists, mines are a count */
    return it && it->key_slot < 0 && !(it->cat == SF_ITEM_MISC && it->id == 1);
}

static int32_t sale_price(const sf_inv *inv, int i) {
    if (inv->bag_at[i].list != PET_LIST || inv->bag_at[i].keep) return 0;
    return item_sell_price(inv->bag[i], &inv->bag_st[i], inv->price_w); /* 0 for gold */
}

int32_t pet_sale(const sf_inv *inv, int *count) {
    int64_t sum = 0;
    int n = 0;
    for (int i = 0; i < inv->bag_count; i++) {
        int32_t p = sale_price(inv, i);
        if (p > 0) { sum += p; n += 1 + inv->bag_st[i].extra; }
    }
    if (count) *count = n;
    return sum > INT32_MAX / 2 ? INT32_MAX / 2 : (int32_t)sum;
}

int pet_state(const sf_game *g) {
    const partner_t *pt = &g->partner;
    if (g->pet.away > 0 || g->pet.leaving > 0) return PET_AWAY;
    if (!pt->present) return PET_NONE;
    if (!pt->active || pt->hp <= 0 || g->ps.stats[SF_PS_COMPANION_DOWN] > 0) return PET_DOWN;
    int n;
    pet_sale(g->inv, &n);
    if (!n) return PET_NO_GOODS;
    int st = pt->ai.state;
    if (st == SF_PT_ST_LEAP || st == SF_PT_ST_RESPAWN || st == SF_PT_ST_DASH || st == SF_PT_ST_EXPLOSION) return PET_BUSY;
    return PET_READY;
}

int pet_send(sf_game *g, sf_audio *au) {
    if (pet_state(g) != PET_READY) return 0;
    sf_inv *inv = g->inv;
    partner_t *pt = &g->partner;
    g->pet.gold += pet_sale(inv, NULL);
    for (int i = inv->bag_count - 1; i >= 0; i--)
        if (sale_price(inv, i) > 0) inv_remove(inv, i);
    /* it springs off with the leap's windup; the state keeps blows and orders off it */
    int len = caf_len(&pt->ca.caf, SF_PT_ANIM_LEAP_OUT, 8);
    sf_partner_ai_reset(&pt->ai, pt->x, pt->y);
    pt->ai.state = SF_PT_ST_LEAP;
    pt->ai.busy = 1;
    g->pet.leaving = g->pet.leave_len = len > 0 ? len : 1;
    if (au) audio_play_sfx(au, pt->look.flags[1] ? 0x58 : 0x3a, 0.7f); /* its bark; the hawk has no voice */
    return 1;
}

static void deliver(sf_game *g, sf_audio *au) {
    int32_t had = g->pet.gold;
    while (g->pet.gold > 0) {
        int32_t part = g->pet.gold;
        if (!inv_add_gold(g->inv, &g->gold, part)) { /* all or nothing: try a pile's worth */
            part = part > SF_ECON_GOLD_PILE ? SF_ECON_GOLD_PILE : part;
            if (!inv_add_gold(g->inv, &g->gold, part)) break;
        }
        g->pet.gold -= part;
    }
    if (g->pet.gold == had) return;
    g->pet.note_gold = had - g->pet.gold;
    g->pet.note_t = NOTE_TICKS;
    if (au) audio_play_sfx(au, 0x55, 0.7f);
}

/* Back at once: another companion takes its place (CHANGEPARTNER). */
void pet_recall(sf_game *g) {
    if (g->pet.away <= 0 && g->pet.leaving <= 0) return;
    g->pet.away = g->pet.leaving = 0;
    deliver(g, NULL);
}

/* One tick. Returns 1 while the companion's own tick is to be skipped. */
int pet_tick(sf_game *g, sf_audio *au) {
    partner_t *pt = &g->partner;
    if (g->inv->store_open && g->inv->store_wh == PET_WINDOW && !OSF_X(pet_bag)) g->inv->store_open = 0;
    if (g->pet.note_t > 0) g->pet.note_t--;
    if (g->pet.leaving > 0) {
        pt->ai.anim = SF_PT_ANIM_LEAP_OUT;
        pt->ai.draw_dir = 8;
        pt->ai.anim_t = (float)(g->pet.leave_len - g->pet.leaving);
        partner_sync_fields(pt);
        if (--g->pet.leaving == 0) {
            g->pet.away = PET_TRIP_TICKS;
            partner_setup(g);
        }
        return 1;
    }
    if (g->pet.away > 0) {
        if (g->pet.away == 1 && g->php && *g->php <= 0) return 1; /* not to a dead master */
        if (--g->pet.away > 0) return 1;
        partner_setup(g);
        if (pt->active) { /* it lands as after a knock-out (sf_partner_ai_tick's revival) */
            sf_partner_ai_reset(&pt->ai, g->px, g->py);
            pt->ai.state = SF_PT_ST_RESPAWN;
            pt->ai.busy = 1;
            pt->ai.anim = SF_PT_ANIM_LEAP_IN;
            pt->ai.draw_dir = 8;
            partner_sync_fields(pt);
        }
        deliver(g, au);
        return 1;
    }
    if (g->pet.gold > 0 && g->inv->tick % 30 == 0) deliver(g, au); /* the backpack had no room */
    return 0;
}

/* What it fetched goes into its bag: gear and the like. Gold, potions, mines and special items are the player's. */
int pet_fetch(sf_game *g, drop_t *d, sf_audio *au) {
    int gx, gy;
    const sf_item *it = d->item;
    if (!OSF_X(pet_bag) || !OSF_X(pet_fetch) || !d->active || !pet_takes(it) || it->cat == SF_ITEM_CONSUMABLE ||
        (it->cat == SF_ITEM_MISC && it->id == 0) ||
        !grid_find(g->inv, PET_LIST, item_w(it), item_h(it), &gx, &gy) ||
        !inv_put(g->inv, it, &d->st, (sf_cell){ PET_LIST, gx, gy, 0 }))
        return 0;
    d->active = 0;
    if (au) audio_play_sfx(au, 0x30, 0.7f);
    return 1;
}

void pet_window(sf_game *g) {
    sf_inv *inv = g->inv;
    if (!OSF_X(pet_bag) || inv->shop || !g->partner.present) return;
    if (inv->store_open && inv->store_wh == PET_WINDOW) { inv->store_open = 0; return; }
    inv->store_open = inv->open = 1;
    inv->store_wh = PET_WINDOW;
    inv->sheet_open = inv->magic_open = inv->special_open = 0;
    g->map_open = 0;
    g_win.missions = g_win.help = 0;
}

/* Before a save: the sidecar's entries of the bag and the trip. Returns 0, -1 out of memory. */
int pet_store(sf_game *g) {
    const sf_inv *inv = g->inv;
    uint8_t b[8 + STATE_MAX];
    int rc = 0;
    sf_osx_remove_tag(&g->side, TAG_TRIP);
    sf_osx_remove_tag(&g->side, TAG_ITEM);
    int away = g->pet.leaving > 0 ? PET_TRIP_TICKS : g->pet.away;
    if (away > 0 || g->pet.gold > 0) {
        put32(b, away);
        put32(b + 4, g->pet.gold);
        rc |= sf_osx_put(&g->side, TAG_TRIP, SF_OSX_FREE, 0, 0, 0, 0, b, 8);
    }
    for (int i = inv->bag_count - 1; i >= 0; i--) { /* oldest first: loading pushes them back in this order */
        if (inv->bag_at[i].list != PET_LIST) continue;
        int32_t cat = (int32_t)inv->bag[i]->cat;
        long len = sf_econ_state_size(cat);
        if (len < 0 || len > STATE_MAX || (len > 0 && sf_econ_state_encode(&inv->bag_st[i], cat, b + 8, STATE_MAX) != len)) { rc = -1; continue; }
        put32(b, inv->bag_st[i].identified);
        put32(b + 4, inv->bag_at[i].keep);
        for (int k = 0; k <= inv->bag_st[i].extra; k++) /* a stack: that many on its cell, as in the .Ssv */
            rc |= sf_osx_put(&g->side, TAG_ITEM, SF_OSX_FREE, inv->bag_at[i].gx, inv->bag_at[i].gy, cat, inv->bag[i]->id, b,
                         (uint32_t)(8 + len));
    }
    return rc ? -1 : 0;
}

/* After a save and its sidecar were loaded. */
void pet_load(sf_game *g) {
    for (int i = 0; i < g->side.n; i++) {
        const sf_osx_entry *e = &g->side.e[i];
        if (e->tag == TAG_TRIP && e->len == 8) {
            int32_t away = get32(e->data), gold = get32(e->data + 4);
            g->pet.away = away < 0 ? 0 : away > PET_TRIP_TICKS ? PET_TRIP_TICKS : away;
            g->pet.gold = gold < 0 ? 0 : gold;
        } else if (e->tag == TAG_ITEM && e->len >= 8) {
            sf_ssv_item rec = { .cat = e->cat, .id = e->id, .identified = get32(e->data), .gx = e->gx, .gy = e->gy,
                                .data = e->data + 8, .data_len = (int32_t)e->len - 8 };
            const sf_item *it = save_item(g->items, &rec);
            if (!pet_takes(it) || e->gx < 0 || e->gy < 0 || e->gx + item_w(it) > PACK_W || e->gy + item_h(it) > PACK_H) continue;
            sf_econ_kind k = item_kind(it);
            sf_econ_state st;
            load_state(&st, it, &k, &rec);
            inv_load_put(g->inv, it, &st, (sf_cell){ PET_LIST, e->gx, e->gy, get32(e->data + 4) != 0 });
        }
    }
}

/* ---- headless checks ---- */
void pet_fill(sf_game *g) {
    sf_inv *inv = g->inv;
    int kept = 0;
    for (int i = inv->bag_count - 1; i >= 0; i--) {
        int gx, gy;
        if (inv->bag_at[i].list != 0 || !pet_takes(inv->bag[i]) || (inv->bag[i]->cat == SF_ITEM_MISC && inv->bag[i]->id == 0) ||
            !grid_find(inv, PET_LIST, item_w(inv->bag[i]), item_h(inv->bag[i]), &gx, &gy))
            continue;
        inv->bag_at[i] = (sf_cell){ PET_LIST, gx, gy, 0 };
        if (!kept && sale_price(inv, i) > 0) kept = inv->bag_at[i].keep = 1;
    }
}

static int count_list(const sf_inv *inv, int list) {
    int n = 0;
    for (int i = 0; i < inv->bag_count; i++) n += inv->bag_at[i].list == list;
    return n;
}

static void run_trip(sf_game *g, int ticks) {
    int kills = 0;
    while (ticks-- > 0) {
        g->inv->tick++;
        partner_tick(g, g->px, g->py, &kills, NULL);
    }
}

int pet_test(sf_game *g, const char *base, const char *tmp) {
    sf_inv *inv = g->inv;
    int fail = 0, n = 0;
#define PT(c) do { if (!(c)) { fail++; fprintf(stderr, "pet: FAIL line %d: %s\n", __LINE__, #c); } } while (0)
    osf_x_set(osf_x_find("pet_bag"), 1);
    osf_x_set(osf_x_find("pet_fetch"), 1);
    PT(pet_state(g) == PET_NO_GOODS && !pet_send(g, NULL));
    pet_fill(g);
    int32_t value = pet_sale(inv, &n), gold0 = inv_gold_total(inv);
    int total = count_list(inv, PET_LIST);
    PT(n > 0 && value > 0 && total > n);
    PT(pet_send(g, NULL) && !pet_send(g, NULL) && count_list(inv, PET_LIST) == total - n);
    PT(inv_gold_total(inv) == gold0 && g->pet.gold == value);
    run_trip(g, 100);
    PT(!g->partner.active && g->pet.away > 0 && g->pet.away < PET_TRIP_TICKS);
    /* through a save in mid trip */
    int away = g->pet.away;
    PT(game_save(g, base, tmp) == 0);
    for (int i = inv->bag_count - 1; i >= 0; i--) if (inv->bag_at[i].list == PET_LIST) inv_remove(inv, i);
    memset(&g->pet, 0, sizeof g->pet);
    sf_ssv sv;
    PT(sf_ssv_load(&sv, tmp) == 0);
    for (int l = 0; l < 3; l++)
        PT(l == 2 || sv.lists[l].count == count_list(inv, l));
    sf_osx_free(&g->side);
    PT(sf_osx_load_for(&g->side, tmp, &sv) == 0);
    sf_ssv_free(&sv);
    pet_load(g);
    PT(g->pet.away == away && g->pet.gold == value && count_list(inv, PET_LIST) == total - n);
    int kept = 0;
    for (int i = 0; i < inv->bag_count; i++) kept += inv->bag_at[i].list == PET_LIST && inv->bag_at[i].keep;
    PT(kept == 1);
    run_trip(g, away - 1);
    PT(!g->partner.active && g->pet.gold == value);
    run_trip(g, 1);
    PT(g->partner.active && g->partner.hp == g->partner.st.hp_max && g->pet.gold == 0);
    PT(inv_gold_total(inv) == gold0 + value && g->gold == gold0 + value);
    run_trip(g, 60);
    PT(g->partner.ai.state != SF_PT_ST_RESPAWN && !g->partner.ai.busy);
    /* no room for the gold: it waits. Every pile and free cell is taken first */
    const sf_item *pill = NULL;
    for (int id = 0; id < 64 && !pill; id++) {
        pill = sf_ibn_find(&g->items->ibn, SF_ITEM_CONSUMABLE, id);
        if (pill && (item_w(pill) != 1 || item_h(pill) != 1)) pill = NULL;
    }
    for (int i = inv->bag_count - 1; i >= 0; i--)
        if (inv->bag_at[i].list == 0 && inv->bag[i]->cat == SF_ITEM_MISC && inv->bag[i]->id == 0) inv_remove(inv, i);
    sf_econ_state st;
    memset(&st, 0, sizeof st);
    st.identified = 1;
    for (int gx, gy; pill && grid_find(inv, 0, 1, 1, &gx, &gy);) inv_put(inv, pill, &st, (sf_cell){ 0, gx, gy, 0 });
    for (int i = 0; i < inv->bag_count; i++) inv->bag_at[i].keep = 0;
    value = pet_sale(inv, &n);
    PT(n == 1 && pet_send(g, NULL));
    partner_setup(g); /* a map change while it leaps */
    PT(!g->partner.active && g->pet.away == PET_TRIP_TICKS);
    run_trip(g, PET_TRIP_TICKS + 60);
    PT(g->partner.active && g->pet.gold == value && inv_gold_total(inv) == 0);
    for (int i = 0; i < inv->bag_count; i++) if (inv->bag_at[i].list == 0 && inv->bag[i] == pill) { inv_remove(inv, i); break; }
    run_trip(g, 31);
    PT(g->pet.gold == 0 && inv_gold_total(inv) == value);
    /* fetched: a sword to its bag, gold not */
    drop_t d;
    memset(&d, 0, sizeof d);
    d.active = 1;
    d.item = sf_ibn_find(&g->items->ibn, SF_ITEM_MISC, 0);
    PT(!pet_fetch(g, &d, NULL) && d.active);
    for (int id = 0; id < 64 && d.item && d.item->cat != SF_ITEM_WEAPON; id++) {
        const sf_item *w = sf_ibn_find(&g->items->ibn, SF_ITEM_WEAPON, id);
        if (w) d.item = w;
    }
    state_plain(d.item, &d.st);
    PT(pet_fetch(g, &d, NULL) && !d.active && count_list(inv, PET_LIST) == 1);
#undef PT
    fprintf(stderr, "pet: %d sold for %d, %s\n", n, (int)value, fail ? "FAIL" : "ok");
    return fail != 0;
}
