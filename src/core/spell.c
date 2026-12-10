#include "spell.h"

#include <string.h>

int sf_spell_params_get(const sf_tbd *tbd, int spell, int level, sf_spell_params *out) {
    memset(out, 0, sizeof *out);
    if (spell < 0 || spell >= SF_SPELL_COUNT) return -1;
    if (level < 1) level = 1;
    if (level > SF_SPELL_LEVELS) level = SF_SPELL_LEVELS;
    if (!tbd) return 0;
    out->power = sf_tbd_get_int(sf_tbd_find(tbd, 17), spell, level - 1, 0);
    out->hit = sf_tbd_get_int(sf_tbd_find(tbd, 18), spell, level - 1, 0);
    out->mp = sf_tbd_get_int(sf_tbd_find(tbd, 16), spell, level - 1, 0);
    return 0;
}

const char *sf_spell_name(const sf_tbd *tbd, int spell) {
    if (!tbd || spell < 0 || spell >= SF_SPELL_COUNT) return NULL;
    return sf_tbd_get_str(sf_tbd_find(tbd, 600 + spell), 0, 0);
}

sf_spell_show sf_spell_show_of(int spell) {
    switch (spell) {
    case 0: case SF_SPELL_MOON: case SF_SPELL_BERSERKER: case SF_SPELL_IDENTIFY:
        return SF_SPELL_SHOW_NONE;
    case SF_SPELL_HEAL:          return SF_SPELL_SHOW_HEAL_PCT;
    case SF_SPELL_ENERGY_SHIELD: return SF_SPELL_SHOW_DEF_PCT;
    case SF_SPELL_SONIC_BLADE:   return SF_SPELL_SHOW_ATTACK_PCT;
    case SF_SPELL_MAGIC_SHIELD:  return SF_SPELL_SHOW_SHIELD_PCT;
    case SF_SPELL_COUNTER_BURST: return SF_SPELL_SHOW_REFLECT_PCT;
    default:
        return spell > 0 && spell < SF_SPELL_COUNT ? SF_SPELL_SHOW_ATTACK : SF_SPELL_SHOW_NONE;
    }
}

int32_t sf_spell_exp_needed(const sf_tbd *tbd, int spell, int level) {
    if (!tbd || spell < 0 || spell >= SF_SPELL_COUNT || level < 1) return 0;
    return sf_tbd_get_int(sf_tbd_find(tbd, 27), spell, level - 1, 0);
}

/* From the engine's spell handlers: the OPTION folders each one spawns
 * (flash, missile, impact), the 250 the enemies launch Fire Ball and Ice
 * Bolt with and the -50..50 box of those two missiles. The strike and burst
 * radii are guesses. */
static const sf_spell_look LOOKS[SF_SPELL_COUNT] = {
    [SF_SPELL_FIRE_BALL] = { SF_SPELL_SHOT, 10000012, 10000010, 10000011, 250, 50 },
    [SF_SPELL_ICE_BOLT] = { SF_SPELL_SHOT, 11000027, 10000040, -1, 250, 50 },
    [SF_SPELL_PLASMA] = { SF_SPELL_STRIKE, -1, -1, 10000030, 0, 150 },
    [SF_SPELL_HELL_FIRE] = { SF_SPELL_STRIKE, 10000002, -1, 10000000, 0, 250 },
    [SF_SPELL_ICE_BLAST] = { SF_SPELL_BURST, -1, -1, 10000050, 0, 400 },
    [SF_SPELL_TRANSPORT] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 }, /* opens the portal, game_portal_open */
    [SF_SPELL_HEAL] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 },
    [SF_SPELL_IDENTIFY] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 },
    /* Kept on until cast again or MP runs out (Moon, Berserker, the shields,
     * Counter Burst), and the companion's Explosion: no graphic of their own here. */
    [SF_SPELL_MOON] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 },
    [SF_SPELL_BERSERKER] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 },
    [SF_SPELL_ENERGY_SHIELD] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 },
    [SF_SPELL_MAGIC_SHIELD] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 },
    [SF_SPELL_COUNTER_BURST] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 },
    [SF_SPELL_EXPLOSION] = { SF_SPELL_SELF, -1, -1, -1, 0, 0 },
    [SF_SPELL_EARTH_SPEARS] = { SF_SPELL_STRIKE, -1, -1, 10000060, 0, 200 },
    [SF_SPELL_FLAME_STRIKE] = { SF_SPELL_SHOT, 10000012, 10000010, 10000011, 250, 50 },
    [SF_SPELL_LIGHTNING_STORM] = { SF_SPELL_STRIKE, -1, -1, 10000030, 0, 300 },
    /* The folders below are the ones each handler spawns (confirmed); how
     * they move and how far they reach is approximated with the shapes above. */
    [SF_SPELL_MEDUSA] = { SF_SPELL_STRIKE, -1, -1, 10000070, 0, 200 },
    [SF_SPELL_MUD_JAVELIN] = { SF_SPELL_SHOT, -1, 10000110, 10000111, 250, 50 },
    /* Their own handlers (0x42db10, 0x42a300, 0x42eeb0), as the engine has
     * them: speeds from table 35, the box half sides here. Dread Deathscythe
     * also stands scythes 10000080; Elemental Strike blasts where each orb
     * ends. Sonic Blade's flash is the player's cast (effect 21025). */
    [SF_SPELL_DREAD_DEATHSCYTHE] = { SF_SPELL_SHOT, 11000027, 10000081, -1, 0, 50 },
    [SF_SPELL_SONIC_BLADE] = { SF_SPELL_SHOT, 11000100, 10000090, -1, 0, 80 },
    [SF_SPELL_ELEMENTAL_STRIKE] = { SF_SPELL_SHOT, 11000210, 10000100, -1, 0, 80 },
};

int sf_spell_mark(int spell) {
    switch (spell) {
    case SF_SPELL_ICE_BOLT:
    case SF_SPELL_ICE_BLAST:
    case SF_SPELL_DREAD_DEATHSCYTHE:
        return SF_MARK_CHILL;
    case SF_SPELL_MEDUSA:
        return SF_MARK_FREEZE;
    default:
        return SF_MARK_NONE;
    }
}

int32_t sf_spell_hit_effect(int spell, int by_player, uint32_t r) {
    switch (spell) {
    case SF_SPELL_FIRE_BALL:
    case SF_SPELL_FLAME_STRIKE:
        return 20000;
    case SF_SPELL_HELL_FIRE:
        return 20001;
    case SF_SPELL_PLASMA:
    case SF_SPELL_LIGHTNING_STORM:
        return 20005;
    case SF_SPELL_ICE_BOLT:
    case SF_SPELL_ICE_BLAST:
    case SF_SPELL_DREAD_DEATHSCYTHE:
        return 21013;
    case SF_SPELL_MEDUSA:
        return 21019;
    case SF_SPELL_SONIC_BLADE: /* the enemies' cast has none */
        return by_player ? 21024 : 0;
    case SF_SPELL_EARTH_SPEARS:
        return 21000 + (int32_t)(r % 4);
    case SF_SPELL_MUD_JAVELIN:
        return by_player ? 21000 + (int32_t)(r % 4) : 20000;
    case SF_SPELL_ELEMENTAL_STRIKE:
        return by_player ? 21000 + (int32_t)(r % 4) : 21000;
    default:
        return 0;
    }
}

const sf_spell_look *sf_spell_look_of(int spell) {
    static const sf_spell_look none = { SF_SPELL_NONE, -1, -1, -1, 0, 0 };
    if (spell < 0 || spell >= SF_SPELL_COUNT || LOOKS[spell].shape == SF_SPELL_NONE) return &none;
    return &LOOKS[spell];
}

static int spell_level_col(int level) {
    if (level < 1) level = 1;
    if (level > SF_SPELL_LEVELS) level = SF_SPELL_LEVELS;
    return level - 1;
}

int32_t sf_spell_speed(const sf_tbd *tbd, int spell, int level) {
    if (!tbd || spell < 0 || spell >= SF_SPELL_COUNT) return 0;
    return sf_tbd_get_int(sf_tbd_find(tbd, 35), spell, spell_level_col(level), 0);
}

int sf_spell_pierce(const sf_tbd *tbd, int spell, int level) {
    if (!tbd || spell < 0 || spell >= SF_SPELL_COUNT) return 0;
    return sf_tbd_get_int(sf_tbd_find(tbd, 21), spell, spell_level_col(level), 0) == 1;
}

int sf_spell_count(const sf_tbd *tbd, int spell, int level) {
    int table;
    switch (spell) {
    case SF_SPELL_FLAME_STRIKE:
    case SF_SPELL_DREAD_DEATHSCYTHE:
    case SF_SPELL_LIGHTNING_STORM: table = 204; break;
    case SF_SPELL_PLASMA:          table = 205; break;
    case SF_SPELL_EARTH_SPEARS:    table = 206; break;
    case SF_SPELL_ELEMENTAL_STRIKE: table = 207; break;
    default: return 1;
    }
    int32_t n = tbd ? sf_tbd_get_int(sf_tbd_find(tbd, table), 0, spell_level_col(level), 1) : 1;
    return n > 0 ? (int)n : 1;
}

double sf_spell_fan_angle(int n, int i, int32_t div) {
    if (n <= 1) return 0.0;
    double span = (double)n * 2.5132736 / (double)(div > 0 ? div : 8);
    return -span * 0.5 + span / n * (double)(1 - n % 2) * 0.5 + (double)i * span / (double)(n - 1);
}
