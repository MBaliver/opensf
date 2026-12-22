/* Random item generation: shop stock (script INITTRADE) and drop tables
 * (script CREATEITEMTABLE, also used for monster drops).
 *
 * Both draw from the item bank with the same weighted pick: every item of a
 * category that passes a rarity gate, a group mask and a level window is a
 * candidate weighted by its `drop_weight`.
 *
 * Table.Tbd tables involved:
 *   0x20 (32)  shop stock lists   row = INITTRADE argument, cells = rows of 0x21
 *   0x21 (33)  shop stock lines   category, level window, fixed id, count, ...
 *   0x1E (30)  drop tables        row = CREATEITEMTABLE argument
 *   0x1F (31)  drop pools         category, level window, fixed id, group mask
 *
 * The module is pure: no globals, the caller owns the RNG state. */
#ifndef SF_LOOT_H
#define SF_LOOT_H

#include <stdint.h>

#include "crt_rand.h"
#include "ibn.h"
#include "tbd.h"

#define SF_LOOT_TBD_DROP_TABLE 0x1E
#define SF_LOOT_TBD_DROP_POOL  0x1F
#define SF_LOOT_TBD_SHOP_LIST  0x20
#define SF_LOOT_TBD_SHOP_LINE  0x21

/* Shop window grid, in inventory cells. */
#define SF_SHOP_GRID_W 9
#define SF_SHOP_GRID_H 10
#define SF_SHOP_MAX_ITEMS (SF_SHOP_GRID_W * SF_SHOP_GRID_H)

/* Drops of one CREATEITEMTABLE call are spread on a ring of this radius
 * (world units) around the requested position: drop k of n sits at angle
 * 2*pi*k/n, i.e. (x + r*cos a, y - r*sin a). */
#define SF_LOOT_DROP_RING_RADIUS 200

/* Number of {min, max, chance%} attribute triples stored per equipment item
 * (39 attribute slots followed by 8 more), see sf_loot_roll_attrs(). */
#define SF_LOOT_ATTR_COUNT 47

/* The engine's rand() (crt_rand.h): the game passes &sf_crt. */
typedef sf_rng sf_loot_rng;

void sf_loot_seed(sf_loot_rng *rng, uint32_t seed);
/* Next value in 0..32767. */
int sf_loot_rand(sf_loot_rng *rng);
/* Nine decimal digits, each from one sf_loot_rand() call (0..999999999).
 * This is what the engine uses to index a weighted candidate list. */
int32_t sf_loot_rand9(sf_loot_rng *rng);

/* Called at the point where the engine instantiates a picked item, which is
 * where it rolls the instance attributes (and consumes RNG values). */
typedef void (*sf_loot_hook)(void *user, const sf_item *item, sf_loot_rng *rng);

typedef struct {
    const sf_tbd *tbd;
    const sf_ibn *ibn;
    /* Optional override of the per-item group mask, parallel to ibn->items.
     * NULL means each item's own common[3] (sf_item.class_mask, +0x88). */
    const uint32_t *item_mask;
    /* Optional, may be NULL. */
    sf_loot_hook hook;
    void *hook_user;
} sf_loot_ctx;

/* Candidate filter of the weighted pick. `cat` must be 0..3 (the engine never
 * picks misc items at random). `max_level` / `min_level` use -1 for "no
 * bound". `allow[r]` enables rarity r (0..3). */
typedef struct {
    sf_item_cat cat;
    int32_t max_level;
    int32_t min_level;
    uint8_t allow[4];
    uint32_t mask;
} sf_loot_filter;

/* Sum of the weights of all candidates (0 = none). */
int32_t sf_loot_weight(const sf_loot_ctx *ctx, const sf_loot_filter *f);
/* First candidate, in bank order, whose running weight exceeds `target`.
 * Returns NULL when target is out of range. */
const sf_item *sf_loot_pick(const sf_loot_ctx *ctx, const sf_loot_filter *f, int32_t target);

typedef struct {
    const sf_item *item;
    int x, y; /* top-left cell in the SF_SHOP_GRID_W x SF_SHOP_GRID_H grid */
    int seq;  /* how many items had been instantiated (the hook called) before this one, placed or not */
} sf_shop_slot;

/* Builds the stock of shop list `row` (the INITTRADE table argument).
 * Writes up to `max` entries (SF_SHOP_MAX_ITEMS always suffices) and returns
 * the number written. Items that do not fit in the grid are dropped, as in
 * the engine. Prices are not generated here: the shop UI derives them from
 * sf_item.price. */
int sf_loot_shop(const sf_loot_ctx *ctx, int row, sf_loot_rng *rng,
                 sf_shop_slot *out, int max);

typedef struct {
    const sf_item *item;
    int ring_index; /* k: position on the scatter ring */
    int ring_count; /* n: number of rolls made for this call */
} sf_loot_drop;

/* Rolls drop table `table` (the CREATEITEMTABLE argument, a row of 0x1E).
 * `party_count` is the number of active party slots (0..4); it is the number
 * of rolls for tables whose roll count is 0. Writes up to `max` entries and
 * returns the number of items dropped (0 is a normal outcome). Gold is not
 * produced by drop tables. */
int sf_loot_drop_table(const sf_loot_ctx *ctx, int table, int party_count,
                       sf_loot_rng *rng, sf_loot_drop *out, int max);

/* Maximum number of rolls a drop table makes (its roll count, or
 * `party_count` when that is 0); 0 for an unknown table. */
int sf_loot_drop_rolls(const sf_loot_ctx *ctx, int table, int party_count);

/* Rolls the instance attributes of a freshly generated equipment item.
 * `triples` holds SF_LOOT_ATTR_COUNT {min, max, chance%} entries taken from
 * the item's Item.Ibn tail (byte offset 140 for weapons, 100 for armor, 8 for
 * accessories); `out` receives SF_LOOT_ATTR_COUNT values (0 = attribute
 * absent). Consumables and misc items roll nothing. */
void sf_loot_roll_attrs(sf_item_cat cat, const int32_t *triples, int32_t *out,
                        sf_loot_rng *rng);

/* A dropped item's fall (the ground-item object's tick, 0x458930; confirmed): the item is made at
 * height 0 with a speed of 1600 and a gravity of 280; every tick, after the draw, `height += speed / 10`
 * (C division) and `speed -= 280`; when the height reaches 0 or less it is set to 0 and the item lands:
 * the first landing gives a speed of 700 (a small hop) and asks for the landing sound, the second
 * settles it for good. */
typedef struct {
    int32_t height, speed;
    int phase;   /* 0 first fall, 1 the hop, 2 settled */
    int32_t shown; /* the height on show: the object is drawn, then it moves (0x458930) */
} sf_drop_fall;

void sf_drop_fall_init(sf_drop_fall *f);
/* One tick; returns 1 on the tick of the first landing (play the sound). */
int sf_drop_fall_step(sf_drop_fall *f);
/* The landing clip (`0x466110` with k = 2): 0x5d for an accessory, 0x55 for gold (misc, id 0),
 * else 0x0f. */
int sf_drop_land_clip(sf_item_cat cat, int32_t id);

#endif
