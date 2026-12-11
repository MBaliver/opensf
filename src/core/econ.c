#include "econ.h"

#include <string.h>

enum {
    CAT_WEAPON = 0,
    CAT_ARMOR = 1,
    CAT_ACCESSORY = 2,
    CAT_CONSUMABLE = 3,
    CAT_MISC = 4,

    /* i32 positions inside a weapon/armor instance record */
    W_DURABILITY = SF_ECON_NATTR + SF_ECON_NELEM, /* 47 */
    W_IDENTIFIED = W_DURABILITY + 1,              /* 48 */
    W_TAG = W_DURABILITY + 2,                     /* 49 */
    /* accessories have no durability: the flag follows the rolled values */
    A_IDENTIFIED = SF_ECON_NATTR + SF_ECON_NELEM, /* 47 */

    SIZE_GEAR = 4 * (W_TAG + 1),          /* 200 */
    SIZE_GEAR_OLD = 4 * (W_IDENTIFIED + 1), /* 196: saves older than version 3, no tag */
    SIZE_ACCESSORY = 4 * (A_IDENTIFIED + 1), /* 192 */
    SIZE_MISC = 4,
};

/* The engine computes in 32-bit two's complement; these keep that behaviour
 * without relying on signed overflow. */
static int32_t wrap32(uint32_t u) {
    if (u <= 0x7fffffffu) return (int32_t)u;
    return (int32_t)(u - 0x80000000u) - 0x7fffffff - 1;
}

static uint32_t abs32(int32_t v) {
    return v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
}

static int32_t mul32(int32_t a, int32_t b) {
    return wrap32((uint32_t)a * (uint32_t)b);
}

/* Truncating division; 0 for a zero divisor (the engine would fault). */
static int32_t div32(int32_t a, int32_t b) {
    if (b == 0) return 0;
    return wrap32((uint32_t)((int64_t)a / (int64_t)b));
}

static int has_durability(const sf_econ_kind *kind) {
    return kind->cat == CAT_WEAPON || kind->cat == CAT_ARMOR;
}

static int has_rolls(const sf_econ_kind *kind) {
    return kind->cat == CAT_WEAPON || kind->cat == CAT_ARMOR || kind->cat == CAT_ACCESSORY;
}

static int32_t get_i32(const uint8_t *p) {
    return wrap32((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
                  (uint32_t)p[3] << 24);
}

static void put_i32(uint8_t *p, int32_t v) {
    uint32_t u = (uint32_t)v;
    p[0] = (uint8_t)u;
    p[1] = (uint8_t)(u >> 8);
    p[2] = (uint8_t)(u >> 16);
    p[3] = (uint8_t)(u >> 24);
}

/* --- instance state ---------------------------------------------------- */

int sf_econ_state_size(int32_t cat) {
    switch (cat) {
    case CAT_WEAPON:
    case CAT_ARMOR: return SIZE_GEAR;
    case CAT_ACCESSORY: return SIZE_ACCESSORY;
    case CAT_MISC: return SIZE_MISC;
    default: return 0;
    }
}

void sf_econ_state_init(sf_econ_state *st, const sf_econ_kind *kind) {
    memset(st, 0, sizeof *st);
    st->durability = has_durability(kind) ? kind->dur_max : 0;
    st->identified = !(kind->rarity == 1 || kind->rarity == 2);
    st->tag = -1;
    st->amount = kind->price;
}

/* Weapons draw no second number when min == max; armor and accessories
 * always draw one. The difference only matters for staying in step with a
 * shared random stream. */
static int32_t roll_one(const int32_t range[3], int skip_fixed, int (*rnd)(void *), void *user) {
    if (rnd(user) % 100 >= range[2]) return 0;
    if (skip_fixed && range[0] == range[1]) return range[0];
    int32_t pick = rnd(user);
    int32_t span = wrap32((uint32_t)range[1] - (uint32_t)range[0] + 1u);
    if (span == 0) return range[0]; /* the engine would divide by zero */
    return wrap32((uint32_t)range[0] + (uint32_t)(pick % span));
}

void sf_econ_state_roll(sf_econ_state *st, const sf_econ_kind *kind,
                        const int32_t attr_range[SF_ECON_NATTR][3],
                        const int32_t elem_range[SF_ECON_NELEM][3],
                        int (*rnd)(void *user), void *user) {
    sf_econ_state_init(st, kind);
    if (!has_rolls(kind) || !rnd) return;
    int skip_fixed = kind->cat == CAT_WEAPON;
    /* attributes first, then elements: the order fixes which random numbers
     * each one consumes */
    for (int i = 0; attr_range && i < SF_ECON_NATTR; i++)
        st->attr[i] = roll_one(attr_range[i], skip_fixed, rnd, user);
    for (int i = 0; elem_range && i < SF_ECON_NELEM; i++)
        st->elem[i] = roll_one(elem_range[i], skip_fixed, rnd, user);
}

int sf_econ_state_decode(sf_econ_state *st, const sf_econ_kind *kind, int32_t flag,
                         const uint8_t *data, long len) {
    sf_econ_state_init(st, kind);
    st->identified = flag;
    if (len < 0 || (len > 0 && !data)) return -1;

    if (has_rolls(kind)) {
        int gear = has_durability(kind);
        if (gear ? (len != SIZE_GEAR && len != SIZE_GEAR_OLD) : len != SIZE_ACCESSORY) return -1;
        for (int i = 0; i < SF_ECON_NATTR; i++) st->attr[i] = get_i32(data + 4 * i);
        for (int i = 0; i < SF_ECON_NELEM; i++)
            st->elem[i] = get_i32(data + 4 * (SF_ECON_NATTR + i));
        if (gear) {
            st->durability = get_i32(data + 4 * W_DURABILITY);
            st->identified = get_i32(data + 4 * W_IDENTIFIED);
            if (len == SIZE_GEAR) st->tag = get_i32(data + 4 * W_TAG);
        } else {
            st->identified = get_i32(data + 4 * A_IDENTIFIED);
        }
        return 0;
    }
    if (kind->cat == CAT_MISC) {
        if (len != SIZE_MISC) return -1;
        st->amount = get_i32(data);
        return 0;
    }
    return len == 0 ? 0 : -1;
}

long sf_econ_state_encode(const sf_econ_state *st, int32_t cat, uint8_t *out, long cap) {
    long need = sf_econ_state_size(cat);
    if (cap < need || (need > 0 && !out)) return -1;
    if (cat == CAT_MISC) {
        put_i32(out, st->amount);
        return need;
    }
    if (need == 0) return 0;
    for (int i = 0; i < SF_ECON_NATTR; i++) put_i32(out + 4 * i, st->attr[i]);
    for (int i = 0; i < SF_ECON_NELEM; i++) put_i32(out + 4 * (SF_ECON_NATTR + i), st->elem[i]);
    if (cat == CAT_ACCESSORY) {
        put_i32(out + 4 * A_IDENTIFIED, st->identified);
    } else {
        put_i32(out + 4 * W_DURABILITY, st->durability);
        put_i32(out + 4 * W_IDENTIFIED, st->identified);
        put_i32(out + 4 * W_TAG, st->tag);
    }
    return need;
}

static int32_t clamp_range(int32_t v, const int32_t range[3]) {
    /* same order as the engine: raise to min first, then cut to max */
    if (v < range[0]) v = range[0];
    if (range[1] < v) v = range[1];
    return v;
}

void sf_econ_state_clamp(sf_econ_state *st, const sf_econ_kind *kind,
                         const int32_t attr_range[SF_ECON_NATTR][3],
                         const int32_t elem_range[SF_ECON_NELEM][3]) {
    if (!has_rolls(kind)) return;
    for (int i = 0; elem_range && i < SF_ECON_NELEM; i++)
        st->elem[i] = clamp_range(st->elem[i], elem_range[i]);
    for (int i = 0; attr_range && i < SF_ECON_NATTR; i++) {
        if (i == SF_ECON_ATTR_FLAG) st->attr[i] = attr_range[i][0];
        else st->attr[i] = clamp_range(st->attr[i], attr_range[i]);
    }
    if (has_durability(kind) && kind->dur_max < st->durability) st->durability = kind->dur_max;
}

/* 0x467550: takes n points off the durability; 1 while some are left, 0 when it reaches 0 (a
 * negative result is cut to 0). */
int sf_econ_lose_durability(sf_econ_state *st, int32_t n) {
    int32_t d = wrap32((uint32_t)st->durability - (uint32_t)n);
    st->durability = d;
    if (d > 0) return 1;
    if (d < 0) st->durability = 0;
    return 0;
}

/* --- prices ------------------------------------------------------------ */

int32_t sf_econ_value(const sf_econ_kind *kind, const sf_econ_state *st,
                      const int32_t weights[SF_ECON_NWEIGHT]) {
    /* misc items keep their value in the instance (that is how gold works) */
    if (kind->cat == CAT_MISC) return st->amount;

    uint32_t v = (uint32_t)kind->price;
    if (kind->price_fixed == 0 && weights && has_rolls(kind)) {
        for (int i = 0; i < SF_ECON_NELEM; i++)
            v += (uint32_t)weights[i] * abs32(st->elem[i]);
        for (int i = 0; i < SF_ECON_NATTR; i++) {
            int32_t a = st->attr[i];
            /* weapons are charged for the flag being clear, the rest for it being set */
            if (i == SF_ECON_ATTR_FLAG && kind->cat == CAT_WEAPON) a = wrap32(1u - (uint32_t)a);
            v += (uint32_t)weights[SF_ECON_NELEM + i] * abs32(a);
        }
    }
    return wrap32(v);
}

int32_t sf_econ_sell_price(const sf_econ_kind *kind, const sf_econ_state *st,
                           const int32_t weights[SF_ECON_NWEIGHT]) {
    int32_t p = sf_econ_value(kind, st, weights);
    if (has_durability(kind)) {
        if (st->durability != 0 && kind->dur_max != 0)
            p = div32(mul32(st->durability, p), kind->dur_max);
        else
            p = 1; /* broken gear is worth nothing */
    }
    p = div32(p, 4);
    return p == 0 ? 1 : p;
}

int sf_econ_can_sell(const sf_econ_kind *kind, const sf_econ_state *st,
                     const int32_t weights[SF_ECON_NWEIGHT]) {
    if (kind->cat == CAT_MISC && kind->id == 0) return 0;
    return sf_econ_value(kind, st, weights) > 0;
}

int32_t sf_econ_repair_price(const sf_econ_kind *kind, const sf_econ_state *st,
                             const int32_t weights[SF_ECON_NWEIGHT]) {
    if (!has_durability(kind) || kind->dur_max == st->durability) return 0;
    int32_t missing = wrap32((uint32_t)kind->dur_max - (uint32_t)st->durability);
    int32_t tenth = div32(sf_econ_value(kind, st, weights), 10);
    int32_t p = div32(mul32(missing, tenth), kind->dur_max);
    return p == 0 ? 1 : p;
}

void sf_econ_repair(const sf_econ_kind *kind, sf_econ_state *st) {
    if (has_durability(kind)) st->durability = kind->dur_max;
}

/* --- script commands --------------------------------------------------- */

int sf_econ_repair_slots(int32_t operand, int out[2]) {
    switch (operand) {
    case 0:
        out[0] = SF_ECON_SLOT_WEAPON;
        out[1] = SF_ECON_SLOT_ALT_WEAPON;
        return 2;
    case 1: out[0] = SF_ECON_SLOT_HELMET; return 1;
    case 2: out[0] = SF_ECON_SLOT_BODY; return 1;
    case 3:
        out[0] = SF_ECON_SLOT_SHIELD;
        out[1] = SF_ECON_SLOT_ALT_SHIELD;
        return 2;
    case 4: out[0] = SF_ECON_SLOT_BOOTS; return 1;
    default: return 0;
    }
}

static int present(const sf_econ_item *it) {
    return it && it->kind && it->state;
}

int32_t sf_econ_cmd_repair_price(int32_t operand, const sf_econ_item *equip,
                                 const sf_econ_item *bag, int nbag,
                                 const int32_t weights[SF_ECON_NWEIGHT]) {
    uint32_t total = 0;
    int slots[2];
    int n = sf_econ_repair_slots(operand, slots);
    if (n > 0) {
        for (int i = 0; equip && i < n; i++) {
            const sf_econ_item *it = &equip[slots[i]];
            if (present(it)) total += (uint32_t)sf_econ_repair_price(it->kind, it->state, weights);
        }
    } else {
        for (int i = 0; bag && i < nbag; i++)
            if (present(&bag[i]))
                total += (uint32_t)sf_econ_repair_price(bag[i].kind, bag[i].state, weights);
    }
    return wrap32(total);
}

void sf_econ_cmd_repair(int32_t operand, const sf_econ_item *equip,
                        const sf_econ_item *bag, int nbag) {
    int slots[2];
    int n = sf_econ_repair_slots(operand, slots);
    for (int i = 0; equip && i < n; i++) {
        const sf_econ_item *it = &equip[slots[i]];
        if (present(it)) sf_econ_repair(it->kind, it->state);
    }
    if (operand == -1) {
        for (int i = 0; bag && i < nbag; i++)
            if (present(&bag[i])) sf_econ_repair(bag[i].kind, bag[i].state);
    }
}

/* The alternate weapon set is not reached by IDENTIFY or CHECKUNOPINIONITEM. */
enum { WORN_SLOTS = SF_ECON_SLOT_ALT_WEAPON };

static int identify_list(const sf_econ_item *list, int n, int apply) {
    int hits = 0;
    for (int i = 0; list && i < n; i++) {
        if (!present(&list[i]) || list[i].state->identified != 0) continue;
        hits++;
        if (apply) list[i].state->identified = 1;
    }
    return hits;
}

int sf_econ_cmd_identify(const sf_econ_item *equip, const sf_econ_item *bag, int nbag,
                         const sf_econ_item *storage, int nstorage) {
    return identify_list(equip, WORN_SLOTS, 1) + identify_list(bag, nbag, 1) +
           identify_list(storage, nstorage, 1);
}

int sf_econ_cmd_has_unidentified(const sf_econ_item *equip, const sf_econ_item *bag, int nbag,
                                 const sf_econ_item *storage, int nstorage) {
    return identify_list(equip, WORN_SLOTS, 0) + identify_list(bag, nbag, 0) +
           identify_list(storage, nstorage, 0) > 0;
}
