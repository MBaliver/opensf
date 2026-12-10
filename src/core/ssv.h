/* Saved games (Save/NNNN.Ssv, "ShadowFlare0005").
 *
 * A plain character header followed by an obfuscated body: the body repeats
 * the header and adds equipment, inventory grids, script flags, spells,
 * per-profession progress, the scenario to resume in, and storage lists. */
#ifndef SF_SSV_H
#define SF_SSV_H

#include <stdint.h>

enum {
    SF_SSV_NAME_LEN = 24,
    SF_SSV_NSTATS = 82,       /* i32 values after the name in the header */
    SF_SSV_NEQUIP = 11,
    SF_SSV_NQUICK = 8,
    SF_SSV_NSTORE_EXTRA = 4,
    SF_SSV_NSET_LOCK = 4,
};

/* Indices into sf_ssv.stats[] (confirmed against the engine's level-up screen,
 * except the two marked as guesses). */
enum {
    SF_SSV_SEX = 0,           /* what GETPLAYERSEX reports; 1 in the male test save */
    SF_SSV_LEVEL = 3,
    SF_SSV_ATTACK_SPEED = 4,
    SF_SSV_WALK_SPEED = 5,
    SF_SSV_HP_MAX = 6,
    SF_SSV_HP = 7,            /* guess: current HP */
    SF_SSV_MP_MAX = 8,
    SF_SSV_MP = 9,            /* guess: current MP */
    SF_SSV_STRENGTH = 10,
    SF_SSV_ATTACK = 11,
    SF_SSV_DEFENSE = 12,
    SF_SSV_HIT = 13,
    SF_SSV_EVASION = 14,
    SF_SSV_M_ATTACK = 15,
    SF_SSV_M_DEFENSE = 16,
    SF_SSV_M_HIT = 17,
    SF_SSV_M_EVASION = 18,
    SF_SSV_PROFESSION = 74,   /* index into the per-profession arrays */
    SF_SSV_PROF_LEVEL = 75,
    SF_SSV_PROF_EXP = 76,
};

typedef struct {
    int32_t cat;       /* Item.Ibn category (sf_item_cat) */
    int32_t id;        /* Item.Ibn id within the category */
    int32_t identified; /* 0 = unidentified; weapon/armor/accessory data has its own copy, which wins on load */
    int32_t gx, gy;    /* grid cell in its list; -1 for equipment slots */
    int32_t data_len;  /* 200 weapon/armor, 192 accessory, 4 misc (its value; gold: the pile), 0 consumable */
    uint8_t *data;
} sf_ssv_item;

typedef struct {
    int count;
    sf_ssv_item *items;
} sf_ssv_list;

typedef struct {
    char name[SF_SSV_NAME_LEN + 1];
    int32_t stats[SF_SSV_NSTATS];
    int header_matches;                  /* plain header == copy inside the body */

    int has_equip[SF_SSV_NEQUIP];        /* seen: 0 weapon, 2 body armor, 3 shield, 4 boots */
    sf_ssv_item equip[SF_SSV_NEQUIP];
    sf_ssv_list lists[3];                /* 0 = backpack grid, 1 = quick-use belt, 2 = unknown */

    int nvars[3];                        /* the scripts' QUESTn (48), WARPn (51), SAVEn (1000) */
    int32_t *vars[3];
    int nspells;                         /* 22 */
    int32_t *spells[3];                  /* three values per spell (level, ?, ?) */
    int32_t quick[SF_SSV_NQUICK];        /* spell quick slots, -1 = empty */
    int nprofs;                          /* 6 */
    int32_t *prof_level, *prof_exp;
    int32_t mines;                       /* the mines carried */
    int32_t run;                         /* 1 = RUN, 0 = WALK: the bar's toggle */
    int32_t scenario_id, spawn_id;       /* where the game resumes */
    int nstores;                         /* 10 */
    int32_t *store_vals;                 /* the scripts' EXSTRGn */
    sf_ssv_list *stores;
    sf_ssv_list extra[SF_SSV_NSTORE_EXTRA];
    /* The weapon sets (CapsLock). equip[0] and equip[3] always hold the set
     * in use and equip[9], equip[10] the other one; swapping exchanges them. */
    int32_t weapon_set;                  /* 0 = set I in use, 1 = set II */
    int32_t set_lock[SF_SSV_NSET_LOCK];  /* weapon I, weapon II, shield I, shield II:
                                            non-zero keeps that pair out of the swap */
} sf_ssv;

/* Parses a .Ssv buffer, verifying the body checksum. Returns bytes consumed,
 * or -1 on error. */
int sf_ssv_parse(sf_ssv *out, const uint8_t *data, long len);
/* Loads and parses a .Ssv file. Returns 0 on success, -1 on error. */
int sf_ssv_load(sf_ssv *out, const char *path);
void sf_ssv_free(sf_ssv *s);

/* Gold carried: the amount stored in the backpack's gold item (0 if none). */
int32_t sf_ssv_gold(const sf_ssv *s);

#endif
