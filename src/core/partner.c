#include "partner.h"

#include <string.h>

int sf_partner_look_get(const sf_tbd *tbd, int kind, sf_partner_look *out) {
    memset(out, 0, sizeof *out);
    const sf_tbd_table *t = tbd ? sf_tbd_find(tbd, 60) : NULL;
    if (!t || kind < 0 || kind >= t->rows) return -1;
    out->name = sf_tbd_get_str(t, kind, 0);
    out->folder = sf_tbd_get_int(t, kind, 1, 0);
    for (int i = 0; i < 3; i++) out->tint[i] = (int16_t)sf_tbd_get_int(t, kind, 2 + i, 1000);
    out->flags[0] = sf_tbd_get_int(t, kind, 5, 0);
    out->flags[1] = sf_tbd_get_int(t, kind, 6, 0);
    return 0;
}

int sf_partner_stats_get(const sf_tbd *tbd, int kind, int level, sf_partner_stats *out) {
    memset(out, 0, sizeof *out);
    const sf_tbd_table *t = tbd ? sf_tbd_find(tbd, 800 + kind) : NULL;
    if (!t) return -1;
    if (level < 1) level = 1;
    if (level > t->cols) level = t->cols;
    for (int r = 0; r < 19 && r < t->rows; r++) {
        if (r <= 12)
            for (int c = 0; c < level; c++) out->raw[r] += sf_tbd_get_int(t, r, c, 0);
        else
            out->raw[r] = sf_tbd_get_int(t, r, level - 1, 0);
    }
    out->attack_speed = out->raw[0];
    out->walk_speed = out->raw[1];
    out->run_speed = out->raw[2];
    out->hp_max = out->raw[3];
    out->attack = out->raw[5];
    out->hit = out->raw[6];
    out->defense = out->raw[7];
    out->evasion = out->raw[8];
    out->m_attack = out->raw[9];
    out->m_defense = out->raw[10];
    out->m_hit = out->raw[11];
    out->m_evasion = out->raw[12];
    out->element = out->raw[13];
    out->leap_stagger_chance = out->raw[14];
    out->leap_stagger_time = out->raw[15];
    out->leap_knockback = out->raw[16];
    out->leap_aoe = out->raw[17];
    return 0;
}
