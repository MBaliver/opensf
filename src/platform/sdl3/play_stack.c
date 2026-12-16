/* OpenSF "Stack Potions and Food" (OSF_X(stack_items); not in the original): consumables of one kind share a cell. A
 * stack is one bag entry whose state counts the ones beyond the first (sf_econ_state.extra). In the .Ssv it is as many
 * records on the same cell, which the original loads, draws and writes back whole ("Two records on one cell" in
 * docs/formats.md), so nothing is lost there. The switch only governs making stacks: one already there stays one. */
#include "play.h"

enum { STACK_MAX = 20 };

static int stackable(const sf_item *it) { /* the medicines have their own cells */
    return it && it->cat == SF_ITEM_CONSUMABLE && it->key_slot < 0;
}

/* How many of (it, st) bag entry i can still take. */
static int stack_room(const sf_inv *inv, int i, const sf_item *it, const sf_econ_state *st) {
    if (!OSF_X(stack_items) || !stackable(it) || inv->bag[i] != it || inv->bag_st[i].identified != st->identified) return 0;
    const int room = STACK_MAX - 1 - inv->bag_st[i].extra;
    return room > 0 ? room : 0;
}

int inv_stack_pour(sf_inv *inv, int i, const sf_item *it, sf_econ_state *st) {
    const int room = stack_room(inv, i, it, st), n = st->extra + 1 < room ? st->extra + 1 : room;
    inv->bag_st[i].extra += n;
    st->extra -= n;
    return n;
}

int inv_stack(sf_inv *inv, int list, const sf_item *it, const sf_econ_state *st) {
    sf_econ_state left = *st;
    int room = 0;
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == list) room += stack_room(inv, i, it, st);
    if (room < st->extra + 1) return 0;
    for (int i = 0; i < inv->bag_count && left.extra >= 0; i++)
        if (inv->bag_at[i].list == list) inv_stack_pour(inv, i, it, &left);
    return 1;
}

void inv_stack_list(sf_inv *inv, int list) {
    for (int moved = 1; moved;) { /* until nothing moves: a stack emptied in part may still fill one further left */
        moved = 0;
        for (int i = 0; i < inv->bag_count; i++)
            for (int j = inv->bag_count - 1; j >= 0; j--) {
                const sf_cell *a = &inv->bag_at[i], *b = &inv->bag_at[j];
                if (i == j || a->list != list || b->list != list || a->keep != b->keep) continue;
                if (b->gx < a->gx || (b->gx == a->gx && b->gy < a->gy)) continue; /* into the one further left */
                if (!inv_stack_pour(inv, i, inv->bag[j], &inv->bag_st[j])) continue;
                moved = 1;
                if (inv->bag_st[j].extra >= 0) continue;
                inv_remove(inv, j);
                if (j < i) i--;
            }
    }
}

int inv_load_put(sf_inv *inv, const sf_item *it, const sf_econ_state *st, sf_cell at) {
    for (int i = 0; i < inv->bag_count && stackable(it); i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (inv->bag[i] != it || c->list != at.list || c->gx != at.gx || c->gy != at.gy) continue;
        inv->bag_st[i].extra += 1 + st->extra;
        return 1;
    }
    return inv_put(inv, it, st, at);
}

void inv_spend(sf_inv *inv, int i) {
    if (i >= 0 && i < inv->bag_count && inv->bag_st[i].extra > 0) inv->bag_st[i].extra--;
    else inv_remove(inv, i);
}

/* ---- headless check (--test-stack) ---- */
static int total(const sf_inv *inv, const sf_item *it, int list, int *cells) {
    int n = 0;
    *cells = 0;
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag[i] == it && (list < 0 || inv->bag_at[i].list == list)) { n += 1 + inv->bag_st[i].extra; ++*cells; }
    return n;
}

int stack_test(sf_game *g, const char *base, const char *tmp) {
    sf_inv *inv = g->inv;
    int fail = 0, c = 0, gx, gy;
    static sf_audio quiet; /* no device */
#define ST(x) do { if (!(x)) { fail++; fprintf(stderr, "stack: FAIL line %d: %s\n", __LINE__, #x); } } while (0)
    const sf_item *pill = sf_ibn_find(&g->items->ibn, SF_ITEM_CONSUMABLE, 1); /* Tablet +, for HP */
    sf_econ_state one;
    osf_x_set(osf_x_find("stack_items"), 0);
    if (!pill) return 1;
    state_plain(pill, &one);
    const int32_t each = item_sell_price(pill, &one, inv->price_w);
    for (int i = inv->bag_count - 1; i >= 0; i--) if (inv->bag_at[i].list < 2 || inv->bag[i] == pill) inv_remove(inv, i);
    ST(inv_add(inv, pill, &one) && inv_add(inv, pill, &one) && total(inv, pill, 0, &c) == 2 && c == 2); /* off: a cell each */
    osf_x_set(osf_x_find("stack_items"), 1);
    inv_stack_list(inv, 0);
    ST(total(inv, pill, 0, &c) == 2 && c == 1 && inv->bag_at[0].gx == 0 && inv->bag_at[0].gy == 0);
    drop_t d;
    for (int k = 0; k < 23; k++) { /* picked up: onto the stack, the 21st to a belt pocket */
        memset(&d, 0, sizeof d);
        d.active = 1;
        d.item = pill;
        d.st = one;
        ST(game_pickup(g, &d, NULL) && !d.active);
    }
    ST(total(inv, pill, 0, &c) == STACK_MAX && c == 1);
    ST(total(inv, pill, 1, &c) == 5 && c == 1);
    int b = belt_item(inv, 0);
    ST(b >= 0 && item_sell_price(pill, &inv->bag_st[b], inv->price_w) == 5 * each);
    /* through a save, as records on one cell */
    ST(game_save(g, base, tmp) == 0);
    sf_ssv sv;
    ST(sf_ssv_load(&sv, tmp) == 0);
    for (int l = 0; l < 2; l++) {
        int n = 0;
        for (int i = 0; i < sv.lists[l].count; i++) n += sv.lists[l].items[i].id == pill->id && sv.lists[l].items[i].cat == SF_ITEM_CONSUMABLE;
        ST(n == (l ? 5 : STACK_MAX));
    }
    inv_from_save(inv, g->items, &sv);
    sf_ssv_free(&sv);
    ST(total(inv, pill, 0, &c) == STACK_MAX && c == 1);
    ST(total(inv, pill, 1, &c) == 5 && c == 1);
    /* using: the backpack's go first, then the pocket's */
    for (int k = 0; k < 22; k++) {
        int hp = 1;
        ST(belt_use(inv, &quiet, &hp, 100000, 0));
    }
    ST(total(inv, pill, 0, &c) == 0 && total(inv, pill, 1, &c) == 3 && c == 1);
    /* the sort button joins what lies apart */
    osf_x_set(osf_x_find("stack_items"), 0);
    for (int k = 0; k < 25 && grid_find(inv, 0, 1, 1, &gx, &gy); k++) inv_put(inv, pill, &one, (sf_cell){ 0, gx, gy, 0 });
    osf_x_set(osf_x_find("stack_items"), 1);
    ST(total(inv, pill, 0, &c) == 25 && c == 25 && inv_sort_list(inv, 0));
    ST(total(inv, pill, 0, &c) == 25 && c == 2);
#undef ST
    fprintf(stderr, "stack: %s\n", fail ? "FAIL" : "ok");
    return fail != 0;
}
