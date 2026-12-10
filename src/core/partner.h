/* Companions ("partners"): the six of Table.Tbd table 60 and their numbers.
 *
 * Table 60, one row per companion: name, Character/PARTNER folder, an RGB
 * tint in thousandths (the four dogs share folder 0 in different colours),
 * two flags (flags[1] enables idle bark/voice SFX). Table 800 + companion
 * holds its growth: rows 0..12 are summed over columns 0 .. level-1,
 * rows 13..17 are read at column level-1, and row 18 is the kill/EXP
 * threshold per level. */
#ifndef SF_PARTNER_H
#define SF_PARTNER_H

#include <stdint.h>

#include "tbd.h"

enum { SF_PARTNER_COUNT = 6 };

typedef struct {
    int32_t folder;     /* Character/PARTNER/<folder> */
    int16_t tint[3];    /* per mille */
    int32_t flags[2];   /* flags[1]: 1 = has voice/bark SFX, 0 = silent (Hawk) */
    const char *name;
} sf_partner_look;

typedef struct {
    int32_t attack_speed, walk_speed, run_speed;           /* rows 0, 1, 2 */
    int32_t hp_max;                                        /* row 3 */
    int32_t attack, hit, defense, evasion;                 /* rows 5, 6, 7, 8 */
    int32_t m_attack, m_defense, m_hit, m_evasion;         /* rows 9, 10, 11, 12 */
    int32_t element;                                       /* row 13 */
    int32_t leap_stagger_chance, leap_stagger_time;        /* rows 14, 15 */
    int32_t leap_knockback, leap_aoe;                      /* rows 16, 17 */
    int32_t raw[19];                   /* every row as the engine adds them up */
} sf_partner_stats;

/* Fills `out` for companion `kind` (row of table 60). Returns 0, or -1 if
 * the table or row is missing. */
int sf_partner_look_get(const sf_tbd *tbd, int kind, sf_partner_look *out);

/* Numbers of companion `kind` at `level` (1..). Returns 0, or -1 if its
 * table is missing. */
int sf_partner_stats_get(const sf_tbd *tbd, int kind, int level, sf_partner_stats *out);

#endif
