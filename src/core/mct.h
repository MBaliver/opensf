/* Scenario map-control files (Scenario/<id>/Scenario.Mct, "MCED DATA v0000").
 *
 * Names the map, area title, BGM track, placed triggers/objects, NPCs,
 * enemies, and player entry/spawn points for one scenario. */
#ifndef SF_MCT_H
#define SF_MCT_H

#include <stdint.h>

typedef struct {
    int32_t id;
    int32_t model_id;    /* -1 or 0 = trigger zone; >=0 = Character/OBJECT/<id> */
    char name[64];
    int32_t x, y;
    int32_t rect[4];     /* world-space trigger / collision rect relative to (x, y) */
    /* Initial values of the three state flags the engine keeps per object as
     * net flags (SHOWn, MEANn, EXSTn); scripts flip them with SETACTIVE etc. */
    int32_t visible;     /* raw[2], SHOW: 1 = drawn */
    int32_t meaning;     /* raw[3], MEAN: the mouse can pick it */
    int32_t solid;       /* raw[4], EXST: its judgement object is active (guess: blocks movement) */
    int32_t use_pattern; /* raw[7]: 1 = Pattern.Njp[pattern_id], 0 = Animation.Caf[anim_id] */
    int32_t pattern_id;  /* raw[8]: pattern index in Pattern.Njp (-1 = none) */
    int32_t anim_id;     /* raw[9]: animation index in Animation.Caf (-1 = none) */
    int32_t hidden;      /* raw[10]: 1 = floor layer (decals, plates), drawn under everything else */
    int32_t light;       /* raw[6]: light sprite punched into the darkness overlay, -1 = none */
    int32_t height;      /* tail[0] */
    int32_t partner_use; /* tail[1] = the engine's +0xe8: 1 = TAB + click sends the companion to
                          * operate it (a lever; not a breakable, see docs/formats.md) */
    int32_t linked_enemy;/* tail[2] = the engine's +0xec: clicking or striking it means enemy
                          * 14000000 + this (a bodiless "Enemy Hole" stands behind it), -1 = none */
    int32_t blend;       /* tail[3]: extra screen-object status bits */
    int32_t opacity;     /* tail[4]: initial SETCHARTRANS value, 0..1000 */
    int32_t pass_shots;  /* tail[5] = the engine's +0xf8: 1 = a missile flies through it although it is solid */
    int32_t tint[3];     /* tail[6..8]: R, G, B strength per mille, 1000 = as painted */
    int32_t raw[11];     /* the eleven ints after the rect, as stored */
    uint8_t rgba[4];     /* the name's colour (B, G, R; the 4th byte is unused), e0e0e0 when there is no name */
    int32_t label_y;     /* after the name: the hover tag's height above the object's spot (0x40ee70) */
} sf_mct_obj;

enum { SF_MCT_NLAYERS = 32 };

typedef struct {
    int32_t id;
    int32_t char_id;   /* Character/PEOPLE/<id>, PARTNER/<id-1000000>, or ENEMY/<id> */
    char name[64];
    uint8_t rgba[4];   /* the name's colour: B, G, R (0x40ee70 draws the hover name in it); e0e0e0 when there is no name */
    int32_t label_y;   /* after the name: the hover tag's height above the feet (0x40ee70); the talk balloon's offset is the tail's t11 */
    int32_t x, y;
    int32_t rect[4];
    int32_t dir;
    int32_t show, mean, exst; /* initial SHOW / MEAN / EXST flags (1 when the file has fewer) */
    /* Which layers of its animation are drawn and how each is tinted: what
     * tells the variants of one model apart (colours, weapon in hand). The
     * file lists 256 layers; the first SF_MCT_NLAYERS are kept. */
    int32_t has_layers;  /* 0 = no list: every layer, untinted */
    uint32_t layer_mask; /* bit l = layer l is drawn */
    int16_t layer_tint[SF_MCT_NLAYERS][3]; /* R, G, B per mille */
} sf_mct_char;

typedef struct {
    int32_t id;
    int32_t x, y;
    int32_t dir;
} sf_mct_spawn;

/* An item lying on the ground from the start (object 18000000 + id; chapters 2 to 4 only).
 * The loader 0x427b50 makes it with the item factory, so it rolls its attributes like any
 * new item, and never on a network client. */
typedef struct {
    int32_t id;
    int32_t x, y;
    int32_t kind, item;      /* Item.Ibn category and number */
    int32_t gold_min, gold_max; /* kind 4, item 0: rand() % (max - min + 1) + min pieces */
    int32_t show, mean, exst;
} sf_mct_item;

typedef struct {
    char map_name[64];  /* base name extracted from Map\<name>.map, e.g. "f00_02" */
    char area_name[128];
    int32_t parent_id;    /* the town this map belongs to (Transport's portal, respawn) */
    int32_t revive_entry; /* entry in parent_id where a fallen player comes back */
    int32_t bgm_id;

    int nobj_ids, nnpc_ids, nenemy_ids;
    int32_t *obj_ids, *npc_ids, *enemy_ids;

    int nobjs;
    sf_mct_obj *objs;
    int nnpcs;
    sf_mct_char *npcs;
    int nenemies;
    sf_mct_char *enemies;
    int nitems;
    sf_mct_item *items;
    uint8_t (*npc_tails)[48];    /* per NPC: the 12 words after its header, decoded by sf_mct_npc_tail */
    uint8_t (*enemy_tails)[320]; /* per enemy: its stat block, see sf_enemy_decode (combat.h) */
    int nspawns;
    sf_mct_spawn *spawns;
    int32_t tail[3];             /* map slots +0x2c, +0x70, +0x68; tail[1] == 0 refuses the Transport spell (0x466460) */
} sf_mct;

/* Enemies placed with no character model (char_id < 0, the "Enemy Hole"): bodiless
 * enemies that are hit through their body box and never drawn or moved. */
/* An NPC's tail (formats.md "NPC tail", 0x427b50): t0 class, t1..t3 three small numbers, t4 = 0 when the
 * box is relative to the NPC's position, else absolute, t5..t8 the box, t9/t10 two flags, t11 the talk
 * balloon's y offset (-65 in all shipped NPCs). `box` here is always relative to (x, y). */
typedef struct {
    int32_t cls, t1, t2, t3, absolute;
    int32_t box[4];
    int32_t t9, t10, balloon_y;
} sf_mct_npc_tail;
int sf_mct_npc_tail_get(const sf_mct *m, int npc, sf_mct_npc_tail *out);
int sf_mct_char_bodiless(const sf_mct_char *c);
/* Index in m->enemies of the enemy with Scenario.Mct id `id` (the number after 14000000
 * in scripts), -1 if there is none. */
int sf_mct_enemy_find(const sf_mct *m, int32_t id);
/* The enemy a scenery object stands in for (its +0xec), as an index in m->enemies:
 * -1 if the object is not linked or the enemy is not placed. */
int sf_mct_obj_enemy(const sf_mct *m, const sf_mct_obj *o);

/* Parses a Scenario.Mct buffer. Returns bytes consumed, or -1 on error. */
int sf_mct_parse(sf_mct *m, const uint8_t *data, long len);
/* Loads and parses a Scenario.Mct file. Returns 0 on success, -1 on error. */
int sf_mct_load(sf_mct *m, const char *path);
void sf_mct_free(sf_mct *m);

#endif
