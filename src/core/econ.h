/* Item economy and the script service commands: what an item instance is
 * worth in the trade window (TRADE), what its repair costs (GETREPAIRPRICE,
 * REPAIR), and the identified flag (IDENTIFY, CHECKUNOPINIONITEM).
 *
 * Pure arithmetic on plain structs: the caller fills an sf_econ_kind from the
 * item bank (Item.Ibn) and an sf_econ_state from a save record or a fresh
 * roll, and passes the 47 price weights of Table.Tbd table 0x22. Nothing here
 * reads files or keeps state. */
#ifndef SF_ECON_H
#define SF_ECON_H

#include <stdint.h>

enum {
    SF_ECON_NATTR = 39,          /* rolled attributes of weapons, armor, accessories */
    SF_ECON_NELEM = 8,           /* rolled elemental values */
    SF_ECON_NWEIGHT = 47,        /* rows of Table.Tbd table 0x22: 8 elements, then 39 attributes */
    SF_ECON_WEIGHT_TABLE = 0x22,
    SF_ECON_ATTR_FLAG = 16,      /* attr[16]: fixed by the item bank, never rolled into a save */
    SF_ECON_GOLD_PILE = 10000,   /* most gold one inventory cell holds */
    SF_ECON_NEQUIP = 11,
};

/* Equipment slots in the order a save file stores them. */
enum {
    SF_ECON_SLOT_WEAPON = 0,
    SF_ECON_SLOT_HELMET = 1,     /* armor subtype 0 */
    SF_ECON_SLOT_BODY = 2,       /* armor subtype 1 */
    SF_ECON_SLOT_SHIELD = 3,     /* armor subtype 2 */
    SF_ECON_SLOT_BOOTS = 4,      /* armor subtype 3 */
    SF_ECON_SLOT_ACCESSORY = 5,  /* 5..8 */
    SF_ECON_SLOT_ALT_WEAPON = 9, /* the set swapped in by the weapon-switch key */
    SF_ECON_SLOT_ALT_SHIELD = 10,
};

/* What the item bank says about a kind of item (cat uses sf_item_cat values). */
typedef struct {
    int32_t cat, id;
    int32_t rarity;       /* 1 and 2 are created unidentified */
    int32_t price;        /* Item.Ibn common[5] */
    int32_t price_fixed;  /* Item.Ibn common[6]; non-zero: rolled values add nothing */
    int32_t dur_max;      /* weapons and armor: full durability (tail i32[0]) */
} sf_econ_kind;

/* What one instance carries on top of its kind. */
typedef struct {
    int32_t attr[SF_ECON_NATTR];
    int32_t elem[SF_ECON_NELEM];
    int32_t durability;   /* weapons and armor; 0 = broken */
    int32_t identified;   /* 0 = shown under its base name, cannot be equipped */
    int32_t tag;          /* weapons and armor: last word of the record, -1 by default (unmapped) */
    int32_t amount;       /* misc items: gold in the pile; for other misc items their value */
    int32_t extra;        /* OpenSF: a stack's items beyond the first (play_stack.c); 0 in the original */
} sf_econ_state;

/* An item as the service commands see it. kind == NULL means "empty slot". */
typedef struct {
    const sf_econ_kind *kind;
    sf_econ_state *state;
} sf_econ_item;

/* --- instance state ---------------------------------------------------- */

/* Bytes of per-instance data a save stores for a category (200, 200, 192, 0, 4). */
int sf_econ_state_size(int32_t cat);

/* A fresh instance with nothing rolled: full durability, amount = price,
 * identified unless the rarity is 1 or 2. */
void sf_econ_state_init(sf_econ_state *st, const sf_econ_kind *kind);

/* Rolls the attributes of a new weapon, armor or accessory the way the
 * engine does when it creates one: each {min, max, chance} triple becomes 0
 * when rnd() % 100 >= chance, else min + rnd() % (max - min + 1). attr_range
 * and elem_range are the item bank's triples. rnd must return a non-negative
 * int (the engine uses rand()). Also applies sf_econ_state_init. */
void sf_econ_state_roll(sf_econ_state *st, const sf_econ_kind *kind,
                        const int32_t attr_range[SF_ECON_NATTR][3],
                        const int32_t elem_range[SF_ECON_NELEM][3],
                        int (*rnd)(void *user), void *user);

/* Fills a state from a save's item record: `flag` is the record's third
 * i32 (the identified flag), data/len its instance bytes. Weapon, armor and
 * accessory data carry their own copy of the flag, which wins. Returns 0, or
 * -1 when len does not fit the category (the state is then left as
 * sf_econ_state_init made it). */
int sf_econ_state_decode(sf_econ_state *st, const sf_econ_kind *kind, int32_t flag,
                         const uint8_t *data, long len);

/* Writes the instance bytes a save would hold. Returns the byte count, or -1
 * when cap is too small. */
long sf_econ_state_encode(const sf_econ_state *st, int32_t cat, uint8_t *out, long cap);

/* What the engine does to loaded data before using it: every rolled value is
 * forced into the item bank's [min, max], attr[16] is replaced by the bank's
 * value, durability is capped at the maximum. Either range may be NULL. */
void sf_econ_state_clamp(sf_econ_state *st, const sf_econ_kind *kind,
                         const int32_t attr_range[SF_ECON_NATTR][3],
                         const int32_t elem_range[SF_ECON_NELEM][3]);

/* --- prices ------------------------------------------------------------ */

/* Wear (0x467550): takes `n` points off a weapon's or armor's durability. Returns 1 while some are
 * left and 0 once it is down to 0 (a result below 0 is cut to 0). The callers test the durability
 * for non-zero first, or draw the chance, as the engine does. */
int sf_econ_lose_durability(sf_econ_state *st, int32_t n);

/* Full value: what a shop charges for the item, and the number the tooltip
 * shows for a shop item. For gold it is the amount in the pile. weights may
 * be NULL (table missing): rolled values then add nothing. */
int32_t sf_econ_value(const sf_econ_kind *kind, const sf_econ_state *st,
                      const int32_t weights[SF_ECON_NWEIGHT]);
#define sf_econ_buy_price sf_econ_value

/* What a shop pays: a quarter of the value, scaled by remaining durability
 * for weapons and armor; never less than 1. */
int32_t sf_econ_sell_price(const sf_econ_kind *kind, const sf_econ_state *st,
                           const int32_t weights[SF_ECON_NWEIGHT]);

/* A shop takes anything but gold piles and items whose value is not positive. */
int sf_econ_can_sell(const sf_econ_kind *kind, const sf_econ_state *st,
                     const int32_t weights[SF_ECON_NWEIGHT]);

/* Cost of restoring a weapon or armor to full durability: 0 when it is
 * already full (and for every other category), otherwise at least 1. */
int32_t sf_econ_repair_price(const sf_econ_kind *kind, const sf_econ_state *st,
                             const int32_t weights[SF_ECON_NWEIGHT]);

/* Sets durability to the maximum (weapons and armor only). */
void sf_econ_repair(const sf_econ_kind *kind, sf_econ_state *st);

/* --- script commands --------------------------------------------------- */

/* Equipment slots (save order) a REPAIR / GETREPAIRPRICE operand names.
 * Returns how many were written to out (1 or 2), or 0 when the operand is
 * not 0..4. Operand 0 = both weapons, 1 = helmet, 2 = body armor,
 * 3 = both shields, 4 = boots. */
int sf_econ_repair_slots(int32_t operand, int out[2]);

/* GETREPAIRPRICE slot: 0..4 price the equipment sf_econ_repair_slots names;
 * any other value (the scripts pass -1) prices every weapon and armor in
 * the backpack. equip has SF_ECON_NEQUIP entries in save order. */
int32_t sf_econ_cmd_repair_price(int32_t operand, const sf_econ_item *equip,
                                 const sf_econ_item *bag, int nbag,
                                 const int32_t weights[SF_ECON_NWEIGHT]);

/* REPAIR slot: 0..4 as above; -1 repairs every weapon and armor in the
 * backpack; other values do nothing. The caller recomputes the character's
 * derived stats afterwards, as the engine does. */
void sf_econ_cmd_repair(int32_t operand, const sf_econ_item *equip,
                        const sf_econ_item *bag, int nbag);

/* IDENTIFY: marks the nine worn items (not the alternate weapon set), the
 * backpack and the warehouse (lists[2]) identified. Returns how many changed. */
int sf_econ_cmd_identify(const sf_econ_item *equip, const sf_econ_item *bag, int nbag,
                         const sf_econ_item *storage, int nstorage);

/* CHECKUNOPINIONITEM: 1 when IDENTIFY would change something, else 0. */
int sf_econ_cmd_has_unidentified(const sf_econ_item *equip, const sf_econ_item *bag, int nbag,
                                 const sf_econ_item *storage, int nstorage);

#endif
