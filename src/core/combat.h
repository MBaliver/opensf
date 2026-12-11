/* Enemy statistics and melee combat rules.
 *
 * Every enemy placed in a Scenario.Mct carries its own complete stat block
 * (the 320 bytes after the character header): there is no shared bestiary
 * table, two "Goblin"s in different areas are simply two different records.
 * This module names those fields and reimplements the integer arithmetic the
 * engine applies when a hit lands: hit chance, damage, stagger, experience
 * and the gold roll on death.
 *
 * Everything here is pure: no I/O apart from the optional Table.Tbd lookup,
 * no globals, and the random numbers come from a caller-owned generator that
 * reproduces the sequence of the C runtime the game was built with. */
#ifndef SF_COMBAT_H
#define SF_COMBAT_H

#include <stdint.h>

#include "tbd.h"

enum {
    SF_ENEMY_TAIL_SIZE = 320, /* bytes after an enemy's character header */
    SF_ENEMY_NATTACKS = 3,    /* melee slots, and as many spell slots */
    SF_ENEMY_AI_NAME_LEN = 32,
    SF_ELEM_COUNT = 8,        /* size of the player's elemental level arrays */
    SF_ELEM_LEVEL_MIN = -10,
    SF_ELEM_LEVEL_MAX = 10,
    SF_HIT_CHANCE_MIN = 20,   /* percent */
    SF_HIT_CHANCE_MAX = 98,
    SF_LEVEL_MAX = 100,
    SF_STAGGER_ROWS = 50,
    SF_ENEMY_WAKE_DISTANCE = 5000, /* an enemy only thinks with a live player this close */
};

/* Offsets below are 32-bit little-endian words into the 320-byte tail
 * ("w7" = bytes 28..31). Words not listed are 0 in all shipped scenarios or
 * are not read by the engine (w1, w6). */
typedef struct {
    int32_t group;       /* w0: -1, 0, 1, 3 or 4; stored with the header fields, meaning unknown */
    int32_t roam[4];     /* w2..w5: left, top, right, bottom of the wander area, relative to the
                          * spawn point (-800, -800, 799, 799 everywhere) */
    int32_t element;     /* w7: 0..5; opposes element ^ 1 (pairs 0/1, 2/3, 4/5) */
    int32_t rank;        /* w8: 1, or 100 for bosses (reflected damage is halved against 100) */
    int32_t hp_max;      /* w9 */
    int32_t defense;     /* w10 */
    int32_t evasion;     /* w11: 50 for every shipped enemy */
    int32_t m_defense;   /* w12 */
    int32_t m_evasion;   /* w13 */
    int32_t exp;         /* w14: experience for dealing all of its HP */
    int32_t drop_table;  /* w15: number handed to the drop generator on death (< 0 = nothing; 0 is a real row, 0x417550) */
    char ai_name[SF_ENEMY_AI_NAME_LEN + 1]; /* w16..w23: behaviour name looked up in the AI data
                                             * (Shift-JIS, NUL padded) */

    int32_t attack[SF_ENEMY_NATTACKS];      /* w24..w26: melee power per slot (0 = unused slot) */
    int32_t range[SF_ENEMY_NATTACKS];       /* w27..w29: reach; 159 = melee, 1800 = archers */
    int32_t hit[SF_ENEMY_NATTACKS];         /* w30..w32: hit rate */
    int32_t spell_id[SF_ENEMY_NATTACKS];    /* w33..w35: spell cast by slot, -1 = none */
    int32_t m_attack[SF_ENEMY_NATTACKS];    /* w36..w38: spell power */
    int32_t spell_level[SF_ENEMY_NATTACKS]; /* w39..w41 */
    int32_t m_hit[SF_ENEMY_NATTACKS];       /* w42..w44: added to the spell's own hit rate */

    int32_t missile_id;      /* w45: projectile launched by a melee slot, -1 = none */
    int32_t missile_arg[3];  /* w46, w47, w48: projectile parameters (250, 50, 200 for arrows) */
    int32_t missile_slot;    /* w49: the melee slot that fires it */

    int32_t gold_chance;     /* w50: percent */
    int32_t gold_min;        /* w51 */
    int32_t gold_max;        /* w52 */

    int32_t stagger_chance[SF_ENEMY_NATTACKS]; /* w53..w55: percent, -1 = use the stagger table */
    int32_t stagger_time[SF_ENEMY_NATTACKS];   /* w56..w58: ticks, -1 = use the stagger table */
    int32_t hold[SF_ENEMY_NATTACKS];           /* w59..w61: non-zero = the blow does not push its
                                                * victim and its stagger may pass 15 ticks (the
                                                * attack's word 0x28; 0 in every shipped enemy) */
    int32_t stagger_resist;      /* w62: subtracted from the chance to stagger it (999 = immune) */
    int32_t stagger_time_resist; /* w63: subtracted from the stagger time */
    int32_t push_immune;         /* w64: 1 = a stagger never pushes it */

    int32_t attack_anim[SF_ENEMY_NATTACKS];  /* w65..w67: Animation.Caf chart = 4 + value */
    int32_t spell_anim[SF_ENEMY_NATTACKS];   /* w68..w70: Animation.Caf chart = 7 + value */
    int32_t attack_speed[SF_ENEMY_NATTACKS]; /* w71..w73: index into sf_anim_speed_permille */
    int32_t spell_speed[SF_ENEMY_NATTACKS];  /* w74..w76: likewise (guess) */
    int32_t walk_anim_speed;                 /* w77: likewise (guess) */
    int32_t move_speed;                      /* w78: permille of the AI's own walking speed */
} sf_enemy_stats;

/* Animation frames advanced per game tick, in thousandths, for the speed
 * indices above (index 4 = one frame per tick). */
extern const int32_t sf_anim_speed_permille[10];

/* Decodes the 320 bytes that follow an enemy's character header. */
void sf_enemy_decode(sf_enemy_stats *out, const uint8_t *tail);

/* One enemy of a scenario, read straight from a Scenario.Mct buffer. */
typedef struct {
    int32_t id;
    int32_t char_id;
    char name[64];
    int32_t x, y;
    int32_t dir;
    sf_enemy_stats stats;
} sf_enemy_rec;

/* Walks a whole Scenario.Mct buffer and decodes its enemies into out[0..max).
 * Returns the number of enemies in the file (which may exceed max), or -1 if
 * the buffer is not a well-formed Scenario.Mct. */
int sf_enemy_scan_mct(const uint8_t *data, long len, sf_enemy_rec *out, int max);

/* ---- random numbers ---------------------------------------------------- */

/* The linear congruential generator of the game's C runtime: results are
 * 0..32767 and every roll below is "next() % n" exactly as the engine does
 * it, so a fight can be replayed from a seed. */
typedef struct {
    uint32_t state;
} sf_rng;

void sf_rng_seed(sf_rng *r, uint32_t seed);
int sf_rng_next(sf_rng *r);

/* ---- parameter tables -------------------------------------------------- */

/* The Table.Tbd tables combat reads. */
typedef struct {
    int32_t elem_attack[21];  /* table 7: tenths, by attacker's elemental level + 10 */
    int32_t elem_defense[21]; /* table 11: tenths, by defender's elemental level + 10 */
    int32_t next_level[SF_LEVEL_MAX]; /* table 13: experience needed to leave level i + 1 */
    int32_t exp_share[11];    /* table 14: percent of an enemy's exp, by tenths of its HP dealt */
    int32_t elem_stagger[10][2];           /* table 24: +chance, +time by the attacker's level - 1 */
    int32_t weak_stagger[10][2];           /* table 26: +chance, +time by the player's level + 10
                                            * in the attack's element, when below 0 */
    int32_t stagger[SF_STAGGER_ROWS][2];   /* table 25: chance, time by damage * 50 / max HP */
} sf_combat_tables;

/* Neutral values for running without game data: no elemental scaling,
 * experience proportional to the damage dealt, no level-ups, no stagger. */
void sf_combat_tables_neutral(sf_combat_tables *t);
/* Fills the tables from a parsed Table.Tbd; tables it lacks keep their
 * neutral values. Returns the number of tables found (7 when complete). */
int sf_combat_tables_from_tbd(sf_combat_tables *t, const sf_tbd *tbd);

/* ---- hit and damage ---------------------------------------------------- */

/* Percent chance that an attack with `hit` lands on a target with `evasion`:
 * hit - evasion, kept within 20..98. The same rule serves every attacker;
 * spells and projectiles compare against the magical evasion instead. */
int sf_combat_hit_chance(int hit, int evasion);
/* Rolls it (one random number). Returns 1 on a hit. */
int sf_combat_roll_hit(sf_rng *r, int hit, int evasion);

/* Damage of a player's weapon hit on an enemy (one random number).
 *   attack      the player's effective attack
 *   elem_level  the player's level, -10..10, in the element that opposes
 *               the enemy's (sf_combat_opposing(enemy.element)); 0 = none
 *   strong      non-zero for the attack kind whose roll is 100..120 %
 *               instead of 90..110 % (attack type 1 in the engine)
 * Always at least 1. There are no critical hits. */
int sf_combat_player_hits_enemy(const sf_combat_tables *t, sf_rng *r, int attack,
                                int elem_level, int enemy_defense, int strong);

/* Damage of a player's spell on an enemy (0x412a40, attack word 1 = 3): (rand % 3 + 9) x attack
 * x m / 100 - magic defense, m = 10 + (rand & 3) when the spell's element is the opposite of the
 * enemy's (element ^ 1), 7 + (rand & 3) when it is the same, else 10. The `rand() & 3` is drawn
 * BEFORE the damage roll and not at all for an unrelated element (one or two random numbers).
 * The player's own elemental levels play no part. Always at least 1. */
int sf_combat_spell_hits_enemy(sf_rng *r, int attack, int spell_elem, int enemy_elem, int enemy_m_defense);

/* Damage of an enemy's hit on a player (one random number).
 *   attack        the enemy's attack[slot] (or m_attack[slot] for a spell)
 *   defense       the player's effective defense (magical defense for a spell)
 *   resist_level  the player's level, -10..10, in the enemy's own element
 * Always at least 1. */
int sf_combat_enemy_hits_player(const sf_combat_tables *t, sf_rng *r, int attack,
                                int defense, int resist_level);

/* The same for an attack whose element is -1 (a trap's jet or shooter): the original indexes the
 * elemental-defense table with the player's MAGIC defense instead of a level (0x412a40), so the
 * multiplier is table[magic_defense + 10] when that is a row (magic defense -10..10) and -1
 * otherwise, which ADDS defense / 10 to the damage. Always at least 1. */
int sf_combat_trap_hits_player(const sf_combat_tables *t, sf_rng *r, int attack, int defense,
                               int magic_defense);

static inline int sf_combat_opposing(int element) { return element ^ 1; }

/* What a hit does besides damage. */
typedef struct {
    int staggered;  /* the victim plays its flinch animation */
    int time;       /* for this many ticks (push_delay included) */
    int push;       /* and is pushed away from the attacker, (time - t) * 120 / time a tick */
    int push_delay; /* ticks before the push starts */
} sf_stagger;

/* What an attack carries into the stagger roll: its words 0x28..0x2c and
 * 0x4c. A spell's (attack kind 3) chance, time and hold come from tables
 * 70..78 instead, see sf_combat_spell_stagger. */
typedef struct {
    int chance;       /* word 0x29: percent, -1 = table 25 by the damage */
    int chance_bonus; /* 0x2a: the attacker's (the player's weapon option 14) */
    int time;         /* 0x2b: ticks, -1 = table 25 */
    int time_bonus;   /* 0x2c: (weapon option 15) */
    int hold;         /* 0x28: non-zero = no push, and the time is not cut to 15 */
    int push_delay;   /* 0x4c: added to the time; the push waits as long */
} sf_stagger_attack;

/* The attack of a plain blow: everything from table 25, no bonus, a push. */
void sf_stagger_attack_plain(sf_stagger_attack *a);

/* What the victim takes away (the player's worn items, 0x450d90 mode 0;
 * an enemy's record words 62..64). */
typedef struct {
    int chance;      /* subtracted from the chance */
    int time;        /* subtracted from the time */
    int push_immune; /* non-zero: never pushed */
} sf_stagger_resist;

/* Fills a spell's stagger: table 19's value for the spell (its element,
 * which the engine also stores in word 0x28), and from table 70 + slot, row
 * `spell`, the three columns of `level` (chance, time, hold). The hold
 * holds only when both are non-zero. Returns the element (0 without the
 * tables, which leave `a` plain). */
int sf_combat_spell_stagger(const sf_tbd *tbd, int spell, int level, int slot,
                            sf_stagger_attack *a);
/* The slot of those tables for a spell of element `elem` on the player,
 * whose level in that element is `level`: elem when above 0, its opposite
 * when below, 8 at 0. On an enemy the slot is the enemy's own element. */
int sf_combat_spell_slot_player(int elem, int level);

/* Stagger roll for a hit of `damage` on an enemy (one random number).
 *   a           the attack, NULL = a plain blow
 *   elem_level  as in sf_combat_player_hits_enemy (1..10 adds table 24)
 * The enemy's own words 62..64 resist. */
sf_stagger sf_combat_stagger_enemy(const sf_combat_tables *t, sf_rng *r,
                                   const sf_enemy_stats *e, int damage,
                                   const sf_stagger_attack *a, int elem_level);

/* How the player takes a stagger, by what they are doing. */
enum {
    SF_FLINCH_NORMAL = 0,
    SF_FLINCH_ALWAYS = 1, /* casting: any hit interrupts */
    SF_FLINCH_ARMOR  = 2, /* the Warrior's chain: blows do not, spells do */
};

/* Stagger roll for a hit of `damage` on the player, whose max HP is hp_max
 * (one random number).
 *   a           the attack, NULL = a plain blow
 *   elem_level  the player's level in the attack's element: -10..-1 adds
 *               table 26 (row level + 10) to the chance and the time
 *   res         what the worn items take away, NULL = nothing
 *   mode        SF_FLINCH_*
 *   magic       a spell's hit (the Warrior's chain does not stop those) */
sf_stagger sf_combat_stagger_player(const sf_combat_tables *t, sf_rng *r, int hp_max,
                                    int damage, const sf_stagger_attack *a, int elem_level,
                                    const sf_stagger_resist *res, int mode, int magic);

/* Stagger roll for a hit of `damage` on the companion, whose max HP is
 * hp_max (one random number; the engine's 0x45f9f0). It has no worn items
 * to resist with and never refuses a flinch; a spell's chance, time and hold
 * are the caller's, read from tables 70..78 at the companion's element
 * (sf_combat_spell_stagger with that slot).
 *   opposing  the attack's element is the opposite of the companion's: table
 *             24's row 5 (a fixed level 6) adds to the chance and the time */
sf_stagger sf_combat_stagger_partner(const sf_combat_tables *t, sf_rng *r, int hp_max,
                                     int damage, const sf_stagger_attack *a, int opposing);

/* ---- life, death and rewards ------------------------------------------- */

/* The part of an enemy that changes during a fight. */
typedef struct {
    int32_t hp;
    int32_t dealt; /* damage the local player has dealt to it so far */
} sf_enemy_state;

void sf_enemy_spawn(sf_enemy_state *s, const sf_enemy_stats *e);
/* Applies a hit by the local player. Returns 1 if the enemy just died. */
int sf_enemy_take_damage(sf_enemy_state *s, int damage);

/* Experience a player gets when an enemy dies, from the damage that player
 * dealt to it (nothing if none): table 14's percentage of the enemy's exp. */
int sf_combat_exp_gain(const sf_combat_tables *t, const sf_enemy_stats *e, int dealt);

/* Adds experience and applies the level-up rule: on reaching the amount for
 * the current level, the level rises by one and the experience restarts at
 * 0 (the surplus is lost; at most one level per kill). Returns 1 on a
 * level-up. *exp is the save's stats[48], *level its stats[3]. */
int sf_combat_add_exp(const sf_combat_tables *t, int32_t *level, int32_t *exp, int gain);

/* Gold left by a dead enemy (one or two random numbers); 0 = none.
 * bonus_percent is the killer's equipment gold bonus (0 without any). */
int sf_combat_gold_drop(sf_rng *r, const sf_enemy_stats *e, int bonus_percent);

/* Whether a target in octant `octant` (0..7) is in the blow's sector of an attacker facing
 * `facing`: `slack` 1 = the facing or one off it (an enemy against a player, 0x453d50), 0 = the
 * facing exactly (against the companion, 0x453fa0). */
int sf_blow_sector(int facing, int octant, int slack);

/* The corpse of a dead enemy (state 11, 0x45bec0): its counter runs from 0, one a tick. The
 * death animation plays one frame per tick; after its last frame the body fades over 120 ticks;
 * the scenario is told of the death (ELIVn = 0, [ENEMYDEAD]) once the counter reaches
 * anim_len + 119. An enemy with no character (a hole) is told on the first tick. */
int sf_corpse_over(int counter, int anim_len);
/* Frame shown and opacity (0..1000) at that counter. */
int sf_corpse_frame(int counter, int anim_len);
int sf_corpse_opacity(int counter, int anim_len);

#endif
