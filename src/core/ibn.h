/* Item database (System/Game/Parameter/Item.Ibn, "SFItemDataV0000").
 *
 * Holds all 5 item categories: weapons, armor/shields, accessories,
 * consumables, and misc/quest items. Payloads compressed with RCLIB-L have
 * each compressed byte mapped through a fixed 256-byte substitution table
 * before decompression, and item strings are stored bitwise-inverted (~b). */
#ifndef SF_IBN_H
#define SF_IBN_H

#include <stdint.h>

enum { SF_ITEM_NATTR = 39, SF_ITEM_NELEM = 8 };

typedef enum {
    SF_ITEM_WEAPON = 0,
    SF_ITEM_ARMOR = 1,
    SF_ITEM_ACCESSORY = 2,
    SF_ITEM_CONSUMABLE = 3,
    SF_ITEM_MISC = 4,
} sf_item_cat;

typedef struct {
    sf_item_cat cat;
    char *name;
    char *base_name;
    int32_t subtype;
    int32_t id;
    int32_t rarity;
    int32_t drop_weight;
    int32_t price;            /* base value: common[5] */
    int32_t price_fixed;      /* common[6]: non-zero = rolled attributes add nothing to the value */
    int32_t class_mask;       /* common[3]: bit mask tested by the drop/stock pickers */
    int32_t key_slot;         /* common[22]: -1 for ordinary items; otherwise the item lives in
                                 that special-item list (0 scenario, 1 collect, 2 extra,
                                 3 attribute drug) and shows no sale price */
    int32_t key_x, key_y;     /* common[23], [24]: its fixed cell in that list */
    int32_t inv_w, inv_h;
    int32_t weight;
    int32_t icon_file, icon_pat;
    int32_t icon_palette;     /* common[14]: the palette the inventory icon is drawn with, -1 = the pattern's own */
    int32_t ground_file, ground_pat;
    int32_t tint[3];
    int32_t durability;
    int32_t attack;           /* = base[0] */
    int32_t defense;          /* = base[2] */
    /* Weapons and armor, tail i32[1..10]: attack, hit, defense, evasion, the
     * magical four, attack speed, walk speed: added to the wearer's own. */
    int32_t base[10];
    int32_t level;
    int32_t req_level;
    int32_t equip_layer;      /* layer of the player's animation it shows, -1 = none */
    int32_t equip_tint[3];
    /* common[18]: a second layer the item shows, -1 = none (the engine reads
     * it for the weapon only), and common[19..21], that layer's tint. */
    int32_t equip_layer2;
    int32_t equip_tint2[3];
    /* Weapons, tail i32[14..16]: the tint of the slash trail (layer 2). */
    int32_t trail_tint[3];
    /* Weapons, tail i32[13]: effect id (20000+) played on a body the weapon
     * hits, its blows and its bolts alike; -1 = none. */
    int32_t hit_fx;
    /* Bowguns, tail i32[21..25] ("Orbit Efficiency" in the tooltip); other
     * weapons hold -1, 0, 100, 0, 0. */
    int32_t bolt_kind;        /* [21]: the bolt object (0..3) and its hit sparks; -1 = no bolts */
    int32_t bolt_pattern;     /* [22]: 0 one bolt, 1 two side by side, 3/5/7 a fan of that
                                 many; 2/4/6/8 as 0/3/5/7 but homing (unused by the data) */
    int32_t bolt_range;       /* [23]: 60..120 (100 elsewhere); handed to the bolt, unmapped */
    int32_t bolt_arg;         /* [24]: handed to fanned bolts as a double; 0 everywhere */
    int32_t bolt_pierce;      /* [25]: 1 = a bolt strikes each body once and flies on */
    int32_t two_handed;       /* weapons, tail i32[26]: non-zero hides offhand shield */
    int32_t effect_type;
    int32_t effect_value;
    /* Consumables, the whole 10-i32 tail: [0] level, [1] kind, [2] HP, [3] MP,
     * [4] HP %, [5] MP %, [6] companion HP, [7] companion HP %, [8] pole, [9] step. */
    int32_t drug[10];
    /* Consumables, tail i32[8] and [9]: the affinity pole (0..7) the alignment
     * point moves towards when used and how far; pole -1 = none, -2 = back to
     * the centre. */
    int32_t align_pole;
    int32_t align_step;
    /* Rolled properties (weapons, armor, accessories): {min, max, chance %}.
     * A new instance gets 0 when rand()%100 >= chance, else a value in
     * [min, max]. attr[16] is never rolled into a save: it always follows
     * the bank's min. elem_base is the fixed part of the 8 elemental values
     * (weapons and armor only). */
    int32_t attr[SF_ITEM_NATTR][3];
    int32_t elem[SF_ITEM_NELEM][3];
    int32_t elem_base[SF_ITEM_NELEM];
} sf_item;

typedef struct {
    sf_item *items;
    int count;
    int cat_count[5];
} sf_ibn;

/* Parses an Item.Ibn buffer. Returns bytes consumed, or -1 on error. */
int sf_ibn_parse(sf_ibn *out, const uint8_t *data, long len);
/* Loads and parses an Item.Ibn file. Returns 0 on success, -1 on error. */
int sf_ibn_load(sf_ibn *out, const char *path);
void sf_ibn_free(sf_ibn *ibn);
const sf_item *sf_ibn_find(const sf_ibn *ibn, sf_item_cat cat, int32_t id);

#endif
