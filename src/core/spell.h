/* Spells: their per-level numbers in Table.Tbd and how each one is shown.
 *
 * Table.Tbd holds one row per spell (22) and one column per spell level
 * (30) in several tables; the engine reads them with the spell's cast level:
 *   table 17  power: added to the caster's magic attack (players only)
 *   table 18  hit rate: added to the caster's magic hit
 *   table 16  MP cost
 *   table 35  the speed of what the spell launches, units per tick
 *   table 21  1 = it pierces: each body once, flying on (0x45e1e0's hit list)
 *   table 19  one value per spell, column 0 (unknown; 0..7)
 * The names are the first line of tables 600 + spell.
 *
 * The look (what Character/OPTION graphics a cast spawns) comes from the
 * engine's code, see docs/formats.md. */
#ifndef SF_SPELL_H
#define SF_SPELL_H

#include <stdint.h>

#include "tbd.h"

enum {
    SF_SPELL_COUNT = 22,
    SF_SPELL_LEVELS = 30,

    SF_SPELL_TRANSPORT = 0,
    SF_SPELL_FIRE_BALL = 1,
    SF_SPELL_ICE_BOLT = 2,
    SF_SPELL_PLASMA = 3,
    SF_SPELL_HELL_FIRE = 4,
    SF_SPELL_ICE_BLAST = 5,
    SF_SPELL_HEAL = 6,
    SF_SPELL_MOON = 7,
    SF_SPELL_BERSERKER = 8,
    SF_SPELL_ENERGY_SHIELD = 9,
    SF_SPELL_EARTH_SPEARS = 10,
    SF_SPELL_FLAME_STRIKE = 11,
    SF_SPELL_DREAD_DEATHSCYTHE = 12,
    SF_SPELL_LIGHTNING_STORM = 13,
    SF_SPELL_MEDUSA = 14,
    SF_SPELL_SONIC_BLADE = 15,
    SF_SPELL_MUD_JAVELIN = 16,
    SF_SPELL_IDENTIFY = 17,
    SF_SPELL_MAGIC_SHIELD = 18,
    SF_SPELL_COUNTER_BURST = 19,
    SF_SPELL_EXPLOSION = 20,
    SF_SPELL_ELEMENTAL_STRIKE = 21,
};

typedef struct {
    int32_t power;  /* table 17 */
    int32_t hit;    /* table 18 */
    int32_t mp;     /* table 16 */
} sf_spell_params;

/* Numbers of `spell` at cast level `level` (1..30, clamped). Missing tables
 * or rows give zeros. Returns 0, or -1 for a spell out of range. */
int sf_spell_params_get(const sf_tbd *tbd, int spell, int level, sf_spell_params *out);

/* English name (table 600 + spell, line 0), or NULL. */
const char *sf_spell_name(const sf_tbd *tbd, int spell);

/* What the MAGIC window prints beside a spell's MP cost: nothing, its power
 * (table 17 at the cast level) or that power as a percentage under one of
 * four other names. */
typedef enum {
    SF_SPELL_SHOW_NONE,
    SF_SPELL_SHOW_ATTACK,
    SF_SPELL_SHOW_HEAL_PCT,
    SF_SPELL_SHOW_DEF_PCT,
    SF_SPELL_SHOW_ATTACK_PCT,
    SF_SPELL_SHOW_SHIELD_PCT,
    SF_SPELL_SHOW_REFLECT_PCT,
} sf_spell_show;
sf_spell_show sf_spell_show_of(int spell);

/* Uses of a spell its level needs before the next (table 27, by spell and
 * level - 1); 0 if unknown. */
int32_t sf_spell_exp_needed(const sf_tbd *tbd, int spell, int level);

typedef enum {
    SF_SPELL_NONE,   /* not implemented: cannot be cast */
    SF_SPELL_SHOT,   /* its object launches missiles */
    SF_SPELL_STRIKE, /* its object strikes spots along the aim, away from the caster */
    SF_SPELL_BURST,  /* its object strikes around the caster */
    SF_SPELL_SELF,   /* on the caster (heal, the spells that stay on) */
} sf_spell_shape;

/* The Character/OPTION folders a spell object (10000 + spell) spawns:
 * a flash on the caster when it is made, its missile or main strike, and
 * what plays where a missile ends (-1 = none). From the handlers
 * 0x42ae40.. (docs/formats.md, "Spell objects and their hits"). */
typedef struct {
    sf_spell_shape shape;
    int32_t flash;
    int32_t missile;
    int32_t impact;
} sf_spell_look;

/* How a spell looks; shape SF_SPELL_NONE for those OpenSF does not cast. */
const sf_spell_look *sf_spell_look_of(int spell);

/* The player's cast chart: 13 (then 14 held) for the spells that throw
 * something at the aim, 11 (then 12) for the others (states 0x16 + spell,
 * 0x439730..0x440530). Sonic Blade is a weapon swing in the engine; 13 here. */
int sf_spell_cast_chart(int spell);

/* Ticks an enemy's spell object waits before it acts (0x45ac90): 10 for
 * Hell Fire, Ice Blast and Dread Deathscythe, 0 for the others. Ice Blast's
 * handler ignores its wait. */
int sf_spell_enemy_wait(int spell);

/* What a spell's hit leaves on a body it staggers: the attack's word 3, set
 * by the cast (players 0x439730.., enemies 0x45ac90). */
enum {
    SF_MARK_NONE = 0,
    SF_MARK_CHILL = 1,  /* ice: effect 21015..21018 on the body and sound 0x77 for the stagger */
    SF_MARK_FREEZE = 2, /* petrified: frame 0, drawn grey, the stagger cannot restart */
};
int sf_spell_mark(int spell);

/* The effect (20000+ id) a spell's hit plays on the body it touches, the
 * attack's word 0x22; 0 = none. Earth Spears, and for players Mud Javelin
 * and Elemental Strike, pick one of 21000..21003 per cast: `r` picks it. */
int32_t sf_spell_hit_effect(int spell, int by_player, uint32_t r);

/* Units per tick its missiles fly (table 35) and whether they pierce
 * (table 21) at cast level `level`: the spell object's +0x20 and +0x3a4,
 * filled by both casters (0x43c490.., 0x45ac90). 0 if unknown. */
int32_t sf_spell_speed(const sf_tbd *tbd, int spell, int level);
int sf_spell_pierce(const sf_tbd *tbd, int spell, int level);

/* How many blades, bolts or orbs a cast throws: row 0 of table 204 (Flame
 * Strike, Dread Deathscythe, Lightning Storm), 205 (Plasma), 206 (Earth
 * Spears) or 207 (Elemental Strike) at column level - 1; 1 for the others
 * or a missing table. */
int sf_spell_count(const sf_tbd *tbd, int spell, int level);

/* Dread Deathscythe's fan (0x42db10): the angle (radians) of blade i of n
 * relative to the aim. The fan spans n * 2.5132736 / div, div being table
 * 204 [0][29] (8); an even n is shifted by half a blade's share, so its
 * fan leans to one side, as the engine has it. */
double sf_spell_fan_angle(int n, int i, int32_t div);

#endif
