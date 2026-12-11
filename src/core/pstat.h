/* Player progression and derived statistics.
 *
 * The 82 values a save keeps after the character name are the character's
 * BASE statistics: what level-ups have built, without any equipment. The
 * engine keeps a second, EFFECTIVE copy in memory that it rebuilds from the
 * base block plus the worn items whenever something changes; that copy also
 * owns the current HP and MP, which is why a save always resumes at full
 * health. This module implements both halves: growth of the base block
 * (experience, level-ups, classes, spells, companions) and the rebuild of
 * the effective block.
 *
 * Nothing here reads files. Tables come from an already loaded Table.Tbd and
 * items are handed over as plain numbers, so the module depends on neither
 * the save parser nor the item database. */
#ifndef SF_PSTAT_H
#define SF_PSTAT_H

#include <stdint.h>

#include "tbd.h"

enum {
    SF_PSTAT_NSTATS = 82,
    SF_PSTAT_NEQUIP = 11,
    SF_PSTAT_NSPELLS = 22,
    SF_PSTAT_NQUICK = 8,
    SF_PSTAT_NCOMPANIONS = 6,
    SF_PSTAT_NOPTS = 39,        /* option values carried by every item instance */
    SF_PSTAT_NAFFINITY = 8,
    SF_PSTAT_NBASE = 10,        /* base statistic block of weapons and armor */
    SF_PSTAT_LEVEL_MAX = 100,
    SF_PSTAT_SPELL_LEVEL_MAX = 20,
    SF_PSTAT_COMPANION_LEVEL_MAX = 35,
    SF_PSTAT_START_MINES = 5,
};

/* Indices into the 82-value statistics block (same numbering as sf_ssv.stats). */
enum {
    SF_PS_SEX = 0,              /* 1 = male, 0 = female */
    SF_PS_CLASS = 1,            /* sf_pstat_class the character grows as */
    SF_PS_CLASS_OFFER = 2,      /* class the status window offers to switch to */
    SF_PS_LEVEL = 3,
    SF_PS_ATTACK_SPEED = 4,
    SF_PS_WALK_SPEED = 5,
    SF_PS_HP_MAX = 6,
    SF_PS_HP = 7,               /* live only in the effective block */
    SF_PS_MP_MAX = 8,
    SF_PS_MP = 9,               /* live only in the effective block */
    SF_PS_STRENGTH = 10,        /* also the weight the character can wear */
    SF_PS_ATTACK = 11,
    SF_PS_DEFENSE = 12,
    SF_PS_HIT = 13,
    SF_PS_EVASION = 14,
    SF_PS_M_ATTACK = 15,
    SF_PS_M_DEFENSE = 16,
    SF_PS_M_HIT = 17,
    SF_PS_M_EVASION = 18,
    SF_PS_ALIGN_X = 19,         /* point on the affinity compass, see sf_pstat_affinity */
    SF_PS_ALIGN_Y = 20,
    SF_PS_COMBAT_BLOCK = 21,    /* 21..37: copied into every attack the player makes */
    SF_PS_KILLS = 38,           /* kills since the last level-up */
    SF_PS_KILLS_WEAPON = 39,    /* 39..46: of those, by weapon subtype 0..7 */
    SF_PS_KILLS_MAGIC = 47,     /* of those, by spells or with a staff or rod */
    SF_PS_EXP = 48,             /* experience gathered inside the current level */
    SF_PS_CLASS_HISTORY = 49,   /* 49..73: 100 bytes, the class held at each level */
    SF_PS_COMPANION = 74,       /* active companion, a row of table 60 */
    SF_PS_COMPANION_LEVEL = 75,
    SF_PS_COMPANION_EXP = 76,
    SF_PS_COMPANION_DOWN = 77,  /* respawn countdown in ticks, 0 = up (0x461a2a, 0x45f6de) */
    SF_PS_MINE_MAX = 78,        /* mines that can be carried */
    SF_PS_MINE_POWER = 79,      /* added to a mine's per-level power */
    SF_PS_SPELL_LEVEL_BONUS = 80,
    SF_PS_CAST_SPEED = 81,
};

typedef enum {
    SF_CLASS_HUNTER = 5,
    SF_CLASS_WARRIOR = 6,
    SF_CLASS_WIZARD = 9,
    SF_CLASS_NOVICE = 16,
} sf_pstat_class;

/* Equipment slots, in the order a save stores them. */
enum {
    SF_EQUIP_WEAPON = 0,
    SF_EQUIP_HEAD = 1,
    SF_EQUIP_BODY = 2,
    SF_EQUIP_SHIELD = 3,
    SF_EQUIP_FEET = 4,
    SF_EQUIP_ACCESSORY = 5,     /* 5..8 */
    SF_EQUIP_ALT_WEAPON = 9,    /* the second weapon set: worn by nobody, counts for nothing */
    SF_EQUIP_ALT_SHIELD = 10,
};

/* Order of the base statistic block in Item.Ibn weapon and armor records. */
enum {
    SF_IBASE_ATTACK = 0,
    SF_IBASE_HIT,
    SF_IBASE_DEFENSE,
    SF_IBASE_EVASION,
    SF_IBASE_M_ATTACK,
    SF_IBASE_M_HIT,
    SF_IBASE_M_DEFENSE,
    SF_IBASE_M_EVASION,
    SF_IBASE_ATTACK_SPEED,
    SF_IBASE_WALK_SPEED,
};

/* Item options: the 39 values rolled for each item instance. */
enum {
    SF_OPT_ATTACK = 0,
    SF_OPT_DEFENSE = 1,
    SF_OPT_HIT = 2,
    SF_OPT_EVASION = 3,
    SF_OPT_M_ATTACK = 4,
    SF_OPT_M_DEFENSE = 5,
    SF_OPT_M_HIT = 6,
    SF_OPT_M_EVASION = 7,
    SF_OPT_ATTACK_SPEED = 8,
    SF_OPT_WALK_SPEED = 9,
    SF_OPT_HP_MAX = 10,
    SF_OPT_MP_MAX = 11,
    SF_OPT_STRENGTH = 12,
    SF_OPT_SPELL_LEVEL = 13,
    SF_OPT_STAGGER_CHANCE = 14, /* weapon: added to its blows' stagger chance; else taken off */
    SF_OPT_STAGGER_TIME = 15,   /* the same for the stagger time */
    SF_OPT_FIXED = 16,          /* not rolled: always the item type's own value */
    SF_OPT_STAGGER_HOLD = 16,   /* weapon: its blows push nothing and last past 15 ticks;
                                 * armour or accessory: the wearer is never pushed */
    SF_OPT_HP_REGEN = 17,       /* percent of max HP, see docs */
    SF_OPT_MP_REGEN = 18,
    SF_OPT_MP_COST = 19,        /* taken off every spell's MP cost (never below 1) */
    SF_OPT_PROC_CHANCE = 20,    /* percent chance to reflect melee damage */
    SF_OPT_PROC_VALUE = 21,     /* percent of melee damage reflected */
    SF_OPT_REFLECT_CHANCE = 20,
    SF_OPT_REFLECT_VALUE = 21,
    SF_OPT_ABSORB_CHANCE = 24,  /* percent chance of the blood burst on a blow (0x44f990) */
    SF_OPT_ABSORB_VALUE = 25,   /* its value: only whether it is non-zero matters (0x459690) */
    SF_OPT_MINE_POWER = 27,
    SF_OPT_MINE_MAX = 28,
    SF_OPT_CAST_SPEED = 29,
};

/* One worn item, reduced to what the statistics need. */
typedef struct {
    int present;
    int32_t cat;                /* 0 weapon, 1 armor/shield, 2 accessory */
    int32_t subtype;
    int32_t weight;
    int32_t inv_w;
    int32_t identified;
    int32_t two_handed;         /* weapons: the record's own flag */
    int32_t durability;         /* current; a weapon or armor at 0 gives nothing */
    int32_t durability_max;
    int32_t base[SF_PSTAT_NBASE];
    int32_t opt[SF_PSTAT_NOPTS];
    int32_t affinity_base[SF_PSTAT_NAFFINITY];
    int32_t affinity[SF_PSTAT_NAFFINITY];
} sf_pstat_item;

/* What the worn items' "Companion ..." options (triples 30..38, 0x4138b0) add to the companion:
 * out = HP, attack, defense, hit, evasion, magic attack, magic defense, magic hit, magic
 * evasion (the order of partner_stats). The player's own bonuses play no part. */
void sf_pstat_companion_gear(int32_t out[9], const sf_pstat_item equip[SF_PSTAT_NEQUIP]);

/* Things outside the worn items that change the effective statistics. */
typedef struct {
    int32_t bag_affinity[SF_PSTAT_NAFFINITY]; /* summed over charms lying in the backpack */
    int berserk_level;                        /* 0 = the Berserker state is off */
} sf_pstat_mods;

/* Everything about a character that progression touches. */
typedef struct {
    int32_t stats[SF_PSTAT_NSTATS];           /* the base block */
    int32_t spell_flags[SF_PSTAT_NSPELLS];    /* 3 once learned */
    int32_t spell_level[SF_PSTAT_NSPELLS];
    int32_t spell_exp[SF_PSTAT_NSPELLS];
    int32_t quick[SF_PSTAT_NQUICK];           /* spell quick slots, -1 = empty */
    int32_t comp_level[SF_PSTAT_NCOMPANIONS];
    int32_t comp_exp[SF_PSTAT_NCOMPANIONS];
    int32_t mines;
    int32_t scenario_id, spawn_id;
} sf_pstat;

typedef struct {
    int leveled;                /* 1 if a level was gained */
    int new_level;
    int learned_spell;          /* spell index, or -1 */
    int class_changed;          /* the forced switch to warrior at level 5 */
    int32_t gain[13];           /* growth table rows 0..12 that were added */
} sf_pstat_levelup;

/* What a new character owns. list: 0 = worn (gx is the slot), 1 = backpack,
 * 2 = quick-use belt; cat/id name an Item.Ibn record. */
typedef struct {
    int list;
    int32_t cat, id;
    int32_t gx, gy;
} sf_pstat_start_item;

/* --- new character ------------------------------------------------------ */

/* Fills in a level-1 character of the given sex (1 male, 0 female).
 * Returns 0, or -1 if the starting table is missing. */
int sf_pstat_new(sf_pstat *p, const sf_tbd *tbd, int sex);
/* The starting kit. Returns the number of entries (and their storage). */
int sf_pstat_start_items(const sf_pstat_start_item **out);

/* --- experience and levels ---------------------------------------------- */

/* Experience needed to leave `level` (1..99). 0 when there is no next level. */
int32_t sf_pstat_exp_needed(const sf_tbd *tbd, int level);
/* Experience a kill is worth to a player who dealt `damage` of the enemy's
 * `hp_max`; `enemy_exp` is the enemy's own experience value. */
int32_t sf_pstat_kill_exp(const sf_tbd *tbd, int32_t enemy_exp, int32_t damage, int32_t hp_max);
/* Records a kill for the class statistics. weapon_subtype is the wielded
 * weapon's subtype, or -1 when unarmed; by_spell is non-zero for spell kills. */
void sf_pstat_count_kill(sf_pstat *p, int weapon_subtype, int by_spell);
/* Adds experience and performs at most one level-up, as the engine does per
 * kill. Returns 1 if the level rose; the caller must then rebuild the
 * effective block and refill HP/MP (sf_pstat_derive, sf_pstat_refill). */
int sf_pstat_add_exp(sf_pstat *p, const sf_tbd *tbd, int32_t amount, sf_pstat_levelup *out);
/* The level-up itself (no experience check). Returns 1 if the level rose. */
int sf_pstat_level_up(sf_pstat *p, const sf_tbd *tbd, sf_pstat_levelup *out);
/* Takes the class the status window offers. Returns 1 if the class changed
 * (the effective block must then be rebuilt). */
int sf_pstat_accept_class(sf_pstat *p);
/* Growth table number for a class and sex, or -1 for an unknown class. */
int sf_pstat_growth_table(int cls, int sex);
int sf_pstat_class_at(const sf_pstat *p, int level_index);/* What the engine does after reading a save (0x44cac0): twelve base statistics
 * (attack speed, walking speed, HP max, MP max, strength, attack, defense, hit,
 * evasion, magic attack, defense and hit) are rebuilt from the level-1 table of
 * the sex plus, for every level gained, the growth column of the class held
 * then; the saved values are dropped. Row 12 of a growth table feeds evasion
 * (stat 14) here, not magic evasion: the engine's loader adds rows 10 and 12 to
 * stat 14 and never touches stat 18 (its level-up uses row 12 for stat 18).
 * `stats` is the base block of a save. Returns 0, or -1 (nothing changed) when
 * a table, the sex or a class in the history is missing or unknown. */
int sf_pstat_rebuild_base(int32_t stats[SF_PSTAT_NSTATS], const sf_tbd *tbd);

/* --- spells and companions ---------------------------------------------- */

/* One use of a learned spell (0x44f6f0): +1 on its counter, and a level when the counter reaches
 * the table's number. `kind` 0 is a spell's own use (a landed hit, the heal, the portal, a shield
 * that took a big hit): spells 7..9 (Moon, Berserker, Energy Shield) do not count then; kind 1 is
 * a kill made while one of those is on and counts them only. Returns 1 if the spell levelled. */
int sf_pstat_spell_use_kind(sf_pstat *p, const sf_tbd *tbd, int spell, int kind);
int sf_pstat_spell_use(sf_pstat *p, const sf_tbd *tbd, int spell);
/* Highest level a companion may reach at a character level. */
int sf_pstat_companion_cap(int level);
/* A kill by the player or the companion while the companion is alive.
 * Returns the number of companion levels gained. */
int sf_pstat_companion_kill(sf_pstat *p, const sf_tbd *tbd);
/* Switches the active companion, parking the current one's progress. */
void sf_pstat_set_companion(sf_pstat *p, int companion);

/* --- effective statistics ------------------------------------------------ */

/* Builds an item from raw records: `common` is the 25 leading i32 of an
 * Item.Ibn record, `tail` the ntail i32 that follow, `inst` the instance
 * bytes a save stores with the item (NULL = a pristine item with no rolled
 * options and full durability). Returns 0, or -1 if the sizes do not fit. */
int sf_pstat_item_from_raw(sf_pstat_item *out, int cat, const int32_t *common,
                           const int32_t *tail, int ntail,
                           const uint8_t *inst, int inst_len);
/* 1 if this weapon leaves no hand for a shield. */
int sf_pstat_two_handed(const sf_pstat_item *weapon);
/* The eight percentages (-10..10) applied to attack, defense, hit, evasion
 * and their magical counterparts. mods may be NULL. */
void sf_pstat_affinity(int32_t out[SF_PSTAT_NAFFINITY], const int32_t stats[SF_PSTAT_NSTATS],
                       const sf_pstat_item equip[SF_PSTAT_NEQUIP], const sf_pstat_mods *mods);
/* Contribution of one backpack item to sf_pstat_mods.bag_affinity. */
void sf_pstat_bag_affinity(int32_t sum[SF_PSTAT_NAFFINITY], const sf_pstat_item *it);
/* Rebuilds the effective block from the base block and the worn items. The
 * current HP and MP already in `eff` are kept (clamped to the new maxima).
 * mods may be NULL; tbd is only needed for the Berserker state. */
void sf_pstat_derive(int32_t eff[SF_PSTAT_NSTATS], const int32_t base[SF_PSTAT_NSTATS],
                     const sf_pstat_item equip[SF_PSTAT_NEQUIP], const sf_pstat_mods *mods,
                     const sf_tbd *tbd);
/* HP and MP to their maxima (after a load, a new game, a level-up). */
void sf_pstat_refill(int32_t eff[SF_PSTAT_NSTATS]);

/* Weight of everything worn; above the effective strength the character
 * cannot move, attack or cast (all three steps below become 0). */
int32_t sf_pstat_equip_weight(const sf_pstat_item equip[SF_PSTAT_NEQUIP]);
/* Speed steps 0..9 the engine turns the 0..255 speed values into. */
int sf_pstat_walk_step(const int32_t eff[SF_PSTAT_NSTATS], const sf_pstat_item equip[SF_PSTAT_NEQUIP]);
int sf_pstat_attack_step(const int32_t eff[SF_PSTAT_NSTATS], const sf_pstat_item equip[SF_PSTAT_NEQUIP],
                         const sf_tbd *tbd);
int sf_pstat_cast_step(const int32_t eff[SF_PSTAT_NSTATS], const sf_pstat_item equip[SF_PSTAT_NEQUIP],
                       const sf_tbd *tbd);
/* How fast a speed step plays, per mille of the plain rate: the walk and run
 * animations and strides (attack = 0), the swing (attack = 1) or a cast
 * (attack = 2, before the spell's own table 20 pace), the Warrior's chain blows (attack = 3),
 * the Hunter's volley (attack = 4) or the bowgun (attack = 5). */
int sf_pstat_step_permille(int attack, int step);
/* The player's walk as the engine does it (0x450080, 0x450d40, walk state 0x4351f0, run state
 * 0x435530): a step of trunc(W[step] * 20) world units a 33 ms tick, a run twice that, and the walk
 * animation at floor(ticks * W[step]) frames, W = 2/3, 3/4, 4/5, 5/6, 6/7, 1, 7/6, 6/5, 5/4, 4/3.
 * Increased-Power Mode (`power`) takes step 9 for both, a walk of 26 and a run of trunc(W[9] * 40) = 53.
 * Only the player's: the companion and the enemies have tables of their own. */
int sf_pstat_walk_units(int step, int run, int power);
/* Frame of the walk or run animation `ticks` ticks after the state began (0 on the first tick). */
int sf_pstat_walk_frame(int step, int ticks);

/* Increased-Power Mode: each kill charges it; at SF_POWER_NEED kills (or
 * SF_POWER_NEED_STONE with item 4/SF_POWER_STONE_ID carried) it can be
 * switched on, which empties the charge and lasts SF_POWER_TICKS ticks.
 * While on: walk and attack steps are 9, spells cast two levels higher
 * (`boosted` below) and the defense against blows counts 12/10. */
enum {
    SF_POWER_NEED = 50,
    SF_POWER_NEED_STONE = 30,
    SF_REVIVE_ITEM_ID = 98000000,   /* auto-revives at full HP/MP on lethal hit (consumed) */
    SF_POWER_STONE_ID = 98000001,
    SF_HP_REGEN_ITEM_ID = 98000003, /* +5% HP regen rate while carried */
    SF_MP_REGEN_ITEM_ID = 98000004, /* +5% MP regen rate while carried */
    SF_POWER_TICKS = 900,
    SF_POWER_STEP = 9,
};
int sf_pstat_power_ready(int32_t charge, int has_stone);

/* Bowgun attack percentage: 100 for Hunters, else 40..90 based on levels
 * spent as a Hunter in class_history. */
int sf_pstat_bowgun_pct(const int32_t stats[SF_PSTAT_NSTATS]);
/* Spell MP cost after subtracting worn SF_OPT_MP_COST options (never below 1). */
int32_t sf_pstat_mp_cost(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t base_cost);
/* Summed absorption chance (%) and value (options 24, 25, `0x44f990`) from worn gear; the value
 * counts only from items that carry a chance. */
void sf_pstat_absorb(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t *chance, int32_t *value);

/* Summed melee reflection chance (%) and reflected damage (%) from worn gear. */
void sf_pstat_reflect(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t *chance, int32_t *pct);
/* The stagger values of the worn items (the engine's 0x450d90), k = 0 the
 * chance, 1 the time, 2 the push flag (0/1). weapon = 1: the weapon's own,
 * which the player's blows carry; 0: the sum over head, body, feet, shield
 * (not under a two-handed weapon) and the four accessories, which a stagger
 * on the player loses (for k = 2: 1 if any of them has it). */
int32_t sf_pstat_stagger(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int weapon, int k);
/* Summed HP and MP regen rates (basis points per 3 ticks) from worn gear. */
void sf_pstat_regen_pct(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t *hp_pct, int32_t *mp_pct);
/* Summed worn "Effect of Stamina Medicine" / "Effect of Mental Medicine" (options 22 / 23):
 * percent added to what an HP / MP drug restores (0x44a240). */
void sf_pstat_drug_pct(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t *hp_pct, int32_t *mp_pct);
/* What a consumable restores (Item.Ibn consumable tail drug[10]: [2] HP, [3] MP, [4] HP %,
 * [5] MP %, [6] companion HP, [7] companion HP %; 0x44a240). hp_med / mp_med are the worn
 * medicine-effect percentages. */
typedef struct {
    int32_t hp, hp_max, mp, mp_max, comp_hp, comp_max; /* comp_max <= 0: no companion here */
    int32_t hp_med, mp_med;
} sf_drug_state;
/* Applies the drug; returns 1 when HP, MP or the (living) companion's HP changed, i.e. when
 * the item is used up. Nothing happens to a gauge already full. */
int sf_drug_apply(const int32_t drug[10], sf_drug_state *s);
/* One 3-tick fractional regen/drain step with hundredths accumulator *acc. */
int32_t sf_pstat_regen_step(int32_t cur, int32_t max_val, int32_t pct,
                            int32_t *acc, int32_t min_val);

/* An attribute medicine: moves the alignment point `step` towards affinity
 * pole `pole` (0..7), or back to the centre for pole -2. Returns 1 if the
 * point moved. */
int sf_pstat_align_shift(int32_t stats[SF_PSTAT_NSTATS], int pole, int32_t step);

/* Level a spell is cast at: its own level (two more when `boosted`, 1..20)
 * plus the effective bonus, 1..30. */
int sf_pstat_spell_cast_level(const int32_t eff[SF_PSTAT_NSTATS], int spell_level, int boosted);
/* Power of a mine laid by the character. */
int32_t sf_pstat_mine_power(const int32_t eff[SF_PSTAT_NSTATS], const sf_tbd *tbd);

#endif
