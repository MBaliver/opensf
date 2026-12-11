#include "pstat.h"

#include <limits.h>
#include <math.h>
#include <string.h>

/* Table.Tbd tables used here. */
enum {
    TBL_SPEED_STEP = 4,         /* 8 rows: speed value / 32 -> step */
    TBL_EXP = 13,               /* 100 rows: experience to leave level row+1 */
    TBL_EXP_SHARE = 14,         /* 11 rows: tenths of the enemy's HP dealt -> percent */
    TBL_MINE_POWER = 23,        /* 100 rows, by level */
    TBL_SPELL_EXP = 27,         /* 22 x 20: uses to leave a spell level */
    TBL_COMPANIONS = 60,
    TBL_SPELL_POINTS = 100,     /* 100..103: points per level spent in each class */
    TBL_SPELL_NEED = 104,       /* 104..107: points each spell asks for */
    TBL_BERSERK = 201,          /* 13 x 30: percent per statistic, by spell level */
    TBL_COMPANION = 800,        /* + companion: row 18 = kills to leave a level */
    TBL_GROWTH = 900,           /* + 2 * class slot + (1 - sex) */
    COMPANION_EXP_ROW = 18,
    NCLASS_SLOTS = 4,
    NCLASS_IDS = 17,
};

/* Rows of a growth table, in order, name the statistic they feed. */
static const int GROWTH_STAT[13] = {
    SF_PS_ATTACK_SPEED, SF_PS_WALK_SPEED, SF_PS_HP_MAX, SF_PS_MP_MAX, SF_PS_STRENGTH,
    SF_PS_ATTACK, SF_PS_DEFENSE, SF_PS_M_ATTACK, SF_PS_M_DEFENSE,
    SF_PS_HIT, SF_PS_EVASION, SF_PS_M_HIT, SF_PS_M_EVASION,
};

/* Rows 1..12 of the Berserker table. */
static const int BERSERK_STAT[12] = {
    SF_PS_ATTACK_SPEED, SF_PS_WALK_SPEED, SF_PS_HP_MAX, SF_PS_MP_MAX,
    SF_PS_ATTACK, SF_PS_DEFENSE, SF_PS_M_ATTACK, SF_PS_M_DEFENSE,
    SF_PS_HIT, SF_PS_EVASION, SF_PS_M_HIT, SF_PS_M_EVASION,
};

/* Where each entry of an item's base block lands. */
static const int IBASE_STAT[SF_PSTAT_NBASE] = {
    SF_PS_ATTACK, SF_PS_HIT, SF_PS_DEFENSE, SF_PS_EVASION,
    SF_PS_M_ATTACK, SF_PS_M_HIT, SF_PS_M_DEFENSE, SF_PS_M_EVASION,
    SF_PS_ATTACK_SPEED, SF_PS_WALK_SPEED,
};

/* Statistics the eight affinity percentages scale, in order. */
static const int AFFINITY_STAT[SF_PSTAT_NAFFINITY] = {
    SF_PS_ATTACK, SF_PS_DEFENSE, SF_PS_HIT, SF_PS_EVASION,
    SF_PS_M_ATTACK, SF_PS_M_DEFENSE, SF_PS_M_HIT, SF_PS_M_EVASION,
};

/* Options that add straight onto a statistic. */
static const struct { int opt, stat; } OPT_STAT[] = {
    { SF_OPT_ATTACK, SF_PS_ATTACK },             { SF_OPT_DEFENSE, SF_PS_DEFENSE },
    { SF_OPT_HIT, SF_PS_HIT },                   { SF_OPT_EVASION, SF_PS_EVASION },
    { SF_OPT_M_ATTACK, SF_PS_M_ATTACK },         { SF_OPT_M_DEFENSE, SF_PS_M_DEFENSE },
    { SF_OPT_M_HIT, SF_PS_M_HIT },               { SF_OPT_M_EVASION, SF_PS_M_EVASION },
    { SF_OPT_ATTACK_SPEED, SF_PS_ATTACK_SPEED }, { SF_OPT_WALK_SPEED, SF_PS_WALK_SPEED },
    { SF_OPT_HP_MAX, SF_PS_HP_MAX },             { SF_OPT_MP_MAX, SF_PS_MP_MAX },
    { SF_OPT_STRENGTH, SF_PS_STRENGTH },         { SF_OPT_SPELL_LEVEL, SF_PS_SPELL_LEVEL_BONUS },
    { SF_OPT_MINE_POWER, SF_PS_MINE_POWER },     { SF_OPT_MINE_MAX, SF_PS_MINE_MAX },
    { SF_OPT_CAST_SPEED, SF_PS_CAST_SPEED },
};

static const sf_pstat_start_item START_ITEMS[] = {
    { 0, 1, 0, SF_EQUIP_BODY, -1 },
    { 1, 3, 0, 0, 0 }, { 1, 3, 10000000, 1, 0 },
    { 1, 3, 0, 0, 1 }, { 1, 3, 10000000, 1, 1 },
    { 1, 3, 0, 0, 2 }, { 1, 3, 10000000, 1, 2 },
    { 1, 3, 0, 0, 3 }, { 1, 3, 10000000, 1, 3 },
    { 2, 3, 0, 0, 0 }, { 2, 3, 10000000, 0, 1 },
    { 2, 3, 0, 1, 0 }, { 2, 3, 10000000, 1, 1 },
    { 2, 3, 0, 2, 0 }, { 2, 3, 10000000, 2, 1 },
    { 2, 3, 0, 3, 0 }, { 2, 3, 10000000, 3, 1 },
};

/* --- small helpers ------------------------------------------------------- */

static int32_t clamp32(int64_t v) {
    if (v > INT32_MAX) return INT32_MAX;
    if (v < INT32_MIN) return INT32_MIN;
    return (int32_t)v;
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

/* v plus pct percent of it, the percentage part truncated toward zero. */
static int32_t add_pct(int32_t v, int32_t pct) {
    return clamp32((int64_t)v + (int64_t)v * pct / 100);
}

static int32_t tbl(const sf_tbd *tbd, int no, int row, int col, int32_t fallback) {
    const sf_tbd_table *t = tbd ? sf_tbd_find(tbd, no) : NULL;
    return t ? sf_tbd_get_int(t, row, col, fallback) : fallback;
}

static uint64_t isqrt64(uint64_t v) {
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

/* Slot of a class in the growth and spell-point tables, or -1. */
static int class_slot(int cls) {
    switch (cls) {
    case SF_CLASS_NOVICE:  return 0;
    case SF_CLASS_WARRIOR: return 1;
    case SF_CLASS_WIZARD:  return 2;
    case SF_CLASS_HUNTER:  return 3;
    default:               return -1;
    }
}

/* The class history is 100 bytes packed little-endian into stats 49..73. */
static int history_get(const int32_t *stats, int i) {
    uint32_t w = (uint32_t)stats[SF_PS_CLASS_HISTORY + i / 4];
    return (int)(int8_t)(uint8_t)(w >> (8 * (i % 4)));
}

static void history_set(int32_t *stats, int i, int cls) {
    uint32_t w = (uint32_t)stats[SF_PS_CLASS_HISTORY + i / 4];
    int sh = 8 * (i % 4);
    w = (w & ~((uint32_t)0xff << sh)) | ((uint32_t)(uint8_t)cls << sh);
    stats[SF_PS_CLASS_HISTORY + i / 4] = (int32_t)w;
}

/* --- new character -------------------------------------------------------- */

int sf_pstat_growth_table(int cls, int sex) {
    int slot = class_slot(cls);
    if (slot < 0) return -1;
    return TBL_GROWTH + 2 * slot + (sex == 1 ? 0 : 1);
}

int sf_pstat_class_at(const sf_pstat *p, int level_index) {
    if (level_index < 0 || level_index >= SF_PSTAT_LEVEL_MAX) return -1;
    return history_get(p->stats, level_index);
}

/* Growth rows as the loader (0x44cac0) feeds them: row 12 goes to evasion. */
static const int LOAD_STAT[13] = {
    SF_PS_ATTACK_SPEED, SF_PS_WALK_SPEED, SF_PS_HP_MAX, SF_PS_MP_MAX, SF_PS_STRENGTH,
    SF_PS_ATTACK, SF_PS_DEFENSE, SF_PS_M_ATTACK, SF_PS_M_DEFENSE,
    SF_PS_HIT, SF_PS_EVASION, SF_PS_M_HIT, SF_PS_EVASION,
};

int sf_pstat_rebuild_base(int32_t stats[SF_PSTAT_NSTATS], const sf_tbd *tbd) {
    int sex = stats[SF_PS_SEX], level = stats[SF_PS_LEVEL];
    if (!tbd || (sex != 0 && sex != 1) || level < 1 || level > SF_PSTAT_LEVEL_MAX) return -1;
    int32_t out[SF_PSTAT_NSTATS];
    memcpy(out, stats, sizeof out);
    const sf_tbd_table *base = sf_tbd_find(tbd, sf_pstat_growth_table(SF_CLASS_NOVICE, sex));
    if (!base) return -1;
    for (int r = 0; r < 13; r++) out[LOAD_STAT[r]] = sf_tbd_get_int(base, r, 0, 0);
    int used[NCLASS_IDS] = {0};
    used[SF_CLASS_NOVICE] = 1; /* level 1 took column 0 of the novice table */
    for (int i = 1; i < level; i++) {
        int cls = history_get(stats, i);
        if (cls < 0 || cls >= NCLASS_IDS) return -1;
        const sf_tbd_table *g = sf_tbd_find(tbd, sf_pstat_growth_table(cls, sex));
        if (!g) return -1;
        for (int r = 0; r < 13; r++)
            out[LOAD_STAT[r]] = clamp32((int64_t)out[LOAD_STAT[r]] + sf_tbd_get_int(g, r, used[cls], 0));
        used[cls]++;
    }
    for (int r = 0; r < 13; r++) stats[LOAD_STAT[r]] = out[LOAD_STAT[r]];
    return 0;
}

int sf_pstat_new(sf_pstat *p, const sf_tbd *tbd, int sex) {
    memset(p, 0, sizeof *p);
    int32_t *s = p->stats;
    s[SF_PS_SEX] = sex;
    s[SF_PS_CLASS] = s[SF_PS_CLASS_OFFER] = SF_CLASS_NOVICE;
    s[SF_PS_LEVEL] = 1;
    for (int i = 0; i < SF_PSTAT_LEVEL_MAX; i++) history_set(s, i, SF_CLASS_NOVICE);
    s[SF_PS_MINE_MAX] = 10;
    s[SF_PS_CAST_SPEED] = 80;

    for (int i = 0; i < SF_PSTAT_NSPELLS; i++) p->spell_level[i] = 1;
    for (int i = 0; i < SF_PSTAT_NQUICK; i++) p->quick[i] = -1;
    for (int i = 0; i < SF_PSTAT_NCOMPANIONS; i++) p->comp_level[i] = 1;
    s[SF_PS_COMPANION] = 0;
    s[SF_PS_COMPANION_LEVEL] = p->comp_level[0];
    s[SF_PS_COMPANION_EXP] = p->comp_exp[0];
    p->mines = SF_PSTAT_START_MINES;
    p->scenario_id = 0;
    p->spawn_id = 0;

    const sf_tbd_table *t = tbd ? sf_tbd_find(tbd, sf_pstat_growth_table(SF_CLASS_NOVICE, sex)) : NULL;
    if (!t) return -1;
    for (int r = 0; r < 13; r++) s[GROWTH_STAT[r]] = sf_tbd_get_int(t, r, 0, 0);
    s[SF_PS_HP] = s[SF_PS_HP_MAX];
    s[SF_PS_MP] = s[SF_PS_MP_MAX];
    return 0;
}

int sf_pstat_start_items(const sf_pstat_start_item **out) {
    if (out) *out = START_ITEMS;
    return (int)(sizeof START_ITEMS / sizeof START_ITEMS[0]);
}

/* --- experience and levels ------------------------------------------------ */

int32_t sf_pstat_exp_needed(const sf_tbd *tbd, int level) {
    if (level < 1 || level >= SF_PSTAT_LEVEL_MAX) return 0;
    return tbl(tbd, TBL_EXP, level - 1, 0, 0);
}

int32_t sf_pstat_kill_exp(const sf_tbd *tbd, int32_t enemy_exp, int32_t damage, int32_t hp_max) {
    if (damage == 0 || hp_max == 0) return 0;
    int64_t tenths = (int64_t)damage * 10 / hp_max;
    if (tenths < 0) tenths = 0;
    if (tenths > 10) tenths = 10;
    int32_t pct = tbl(tbd, TBL_EXP_SHARE, (int)tenths, 0, 0);
    return clamp32((int64_t)pct * enemy_exp / 100);
}

void sf_pstat_count_kill(sf_pstat *p, int weapon_subtype, int by_spell) {
    int32_t *s = p->stats;
    s[SF_PS_KILLS]++;
    if (by_spell || weapon_subtype == 8 || weapon_subtype == 9)
        s[SF_PS_KILLS_MAGIC]++;
    else if (weapon_subtype >= 0 && weapon_subtype < 8)
        s[SF_PS_KILLS_WEAPON + weapon_subtype]++;
}

/* The first spell not yet known whose point requirement the current class
 * meets is learned; at most one per level. */
static int learn_spell(sf_pstat *p, const sf_tbd *tbd, int cls, const int32_t points[NCLASS_SLOTS]) {
    int slot = class_slot(cls);
    if (slot < 0) return -1;
    for (int i = 0; i < SF_PSTAT_NSPELLS; i++) {
        if (p->spell_flags[i] & 1) continue;
        if (tbl(tbd, TBL_SPELL_NEED + slot, i, 0, INT32_MAX) > points[slot]) continue;
        p->spell_flags[i] |= 3;
        p->spell_level[i] = 1;
        for (int q = 0; q < SF_PSTAT_NQUICK; q++)
            if (p->quick[q] == -1) { p->quick[q] = i; break; }
        return i;
    }
    return -1;
}

/* Which class the kills since the last level-up qualify for. */
static int offered_class(const int32_t *s, int cls) {
    int32_t total = s[SF_PS_KILLS];
    int32_t pct[9];
    for (int i = 0; i < 9; i++)
        pct[i] = total ? clamp32((int64_t)s[SF_PS_KILLS_WEAPON + i] * 100 / total) : 0;

    if (cls != SF_CLASS_WIZARD && pct[8] >= 20) return SF_CLASS_WIZARD;
    if (cls != SF_CLASS_HUNTER && pct[5] >= 30) return SF_CLASS_HUNTER;
    if (cls != SF_CLASS_WARRIOR && (int64_t)pct[0] + pct[1] + pct[3] >= 50) return SF_CLASS_WARRIOR;
    return cls;
}

int sf_pstat_level_up(sf_pstat *p, const sf_tbd *tbd, sf_pstat_levelup *out) {
    sf_pstat_levelup info;
    memset(&info, 0, sizeof info);
    info.learned_spell = -1;
    int32_t *s = p->stats;
    int cls = s[SF_PS_CLASS];
    int level = s[SF_PS_LEVEL];
    if (level < 1 || level >= SF_PSTAT_LEVEL_MAX) {
        if (out) *out = info;
        return 0;
    }

    /* The class held while the old level was played goes into the history,
     * then the levels spent in each class are counted (entry 0 included). */
    history_set(s, level, cls);
    level++;
    s[SF_PS_LEVEL] = level;
    int count[NCLASS_IDS] = {0};
    for (int i = 0; i < level; i++) {
        int h = history_get(s, i);
        if (h >= 0 && h < NCLASS_IDS) count[h]++;
    }

    /* Growth: one column per level spent in the class. */
    int slot = class_slot(cls);
    const sf_tbd_table *g = (tbd && slot >= 0) ? sf_tbd_find(tbd, sf_pstat_growth_table(cls, s[SF_PS_SEX])) : NULL;
    if (g) {
        for (int r = 0; r < 13; r++) {
            info.gain[r] = sf_tbd_get_int(g, r, count[cls] - 1, 0);
            s[GROWTH_STAT[r]] = clamp32((int64_t)s[GROWTH_STAT[r]] + info.gain[r]);
        }
    }

    /* Spell points: every level spent in a class is worth points in each of
     * the four spell lists. */
    int32_t points[NCLASS_SLOTS] = {0};
    for (int c = 0; c < NCLASS_IDS; c++) {
        int cs = class_slot(c);
        if (cs < 0) continue;
        for (int k = 0; k < NCLASS_SLOTS; k++)
            points[k] = clamp32((int64_t)points[k] + (int64_t)tbl(tbd, TBL_SPELL_POINTS + k, cs, 0, 0) * count[c]);
    }
    info.learned_spell = learn_spell(p, tbd, cls, points);

    if (level >= 5) {
        s[SF_PS_CLASS_OFFER] = offered_class(s, cls);
        if (level == 5) {
            s[SF_PS_CLASS_OFFER] = SF_CLASS_WARRIOR;
            s[SF_PS_CLASS] = SF_CLASS_WARRIOR;
            info.class_changed = 1;
        }
    }
    for (int i = SF_PS_KILLS; i <= SF_PS_KILLS_MAGIC; i++) s[i] = 0;

    info.leveled = 1;
    info.new_level = level;
    if (out) *out = info;
    return 1;
}

int sf_pstat_add_exp(sf_pstat *p, const sf_tbd *tbd, int32_t amount, sf_pstat_levelup *out) {
    int32_t *s = p->stats;
    if (out) { memset(out, 0, sizeof *out); out->learned_spell = -1; }
    if (s[SF_PS_LEVEL] >= SF_PSTAT_LEVEL_MAX) return 0;
    s[SF_PS_EXP] = clamp32((int64_t)s[SF_PS_EXP] + amount);
    /* The engine compares unsigned and drops any surplus on level-up. */
    uint32_t need = (uint32_t)tbl(tbd, TBL_EXP, s[SF_PS_LEVEL] - 1, 0, INT32_MAX);
    if ((uint32_t)s[SF_PS_EXP] < need) return 0;
    if (!sf_pstat_level_up(p, tbd, out)) return 0;
    s[SF_PS_EXP] = 0;
    return 1;
}

int sf_pstat_accept_class(sf_pstat *p) {
    if (p->stats[SF_PS_CLASS] == p->stats[SF_PS_CLASS_OFFER]) return 0;
    p->stats[SF_PS_CLASS] = p->stats[SF_PS_CLASS_OFFER];
    return 1;
}

/* --- spells and companions ------------------------------------------------ */

int sf_pstat_spell_use(sf_pstat *p, const sf_tbd *tbd, int spell) {
    return sf_pstat_spell_use_kind(p, tbd, spell, 0);
}

int sf_pstat_spell_use_kind(sf_pstat *p, const sf_tbd *tbd, int spell, int kind) {
    if (spell < 0 || spell >= SF_PSTAT_NSPELLS) return 0;
    if (!(p->spell_flags[spell] & 1)) return 0;
    /* 0x44f6f0: kind 1 counts only the three buffs that earn per kill (7..9), kind 0 everything else */
    if (kind == 1 ? (spell < 7 || spell > 9) : (spell >= 7 && spell <= 9)) return 0;
    int level = p->spell_level[spell];
    if (level < 1 || level >= SF_PSTAT_SPELL_LEVEL_MAX) return 0;
    p->spell_exp[spell]++;
    int32_t need = tbl(tbd, TBL_SPELL_EXP, spell, level - 1, INT32_MAX);
    if (need > p->spell_exp[spell]) return 0;
    p->spell_exp[spell] -= need;
    p->spell_level[spell] = level + 1;
    return 1;
}

int sf_pstat_companion_cap(int level) {
    int cap = level / 3 + 2;
    return cap > SF_PSTAT_COMPANION_LEVEL_MAX ? SF_PSTAT_COMPANION_LEVEL_MAX : cap;
}

int sf_pstat_companion_kill(sf_pstat *p, const sf_tbd *tbd) {
    int32_t *s = p->stats;
    int cap = sf_pstat_companion_cap(s[SF_PS_LEVEL]);
    int table = TBL_COMPANION + s[SF_PS_COMPANION];
    int gained = 0;

    if (s[SF_PS_COMPANION_LEVEL] < cap) s[SF_PS_COMPANION_EXP]++;
    else s[SF_PS_COMPANION_EXP] = 0;

    for (;;) {
        int32_t need = tbl(tbd, table, COMPANION_EXP_ROW, s[SF_PS_COMPANION_LEVEL] - 1, INT32_MAX);
        if (need > s[SF_PS_COMPANION_EXP]) break;
        if (s[SF_PS_COMPANION_LEVEL] >= cap) { s[SF_PS_COMPANION_EXP] = 0; break; }
        s[SF_PS_COMPANION_EXP] -= need;
        s[SF_PS_COMPANION_LEVEL]++;
        gained++;
    }
    if (s[SF_PS_COMPANION_LEVEL] == cap) s[SF_PS_COMPANION_EXP] = 0;

    int c = s[SF_PS_COMPANION];
    if (c >= 0 && c < SF_PSTAT_NCOMPANIONS) {
        p->comp_level[c] = s[SF_PS_COMPANION_LEVEL];
        p->comp_exp[c] = s[SF_PS_COMPANION_EXP];
    }
    return gained;
}

void sf_pstat_set_companion(sf_pstat *p, int companion) {
    int32_t *s = p->stats;
    if (companion < 0 || companion >= SF_PSTAT_NCOMPANIONS) return;
    int cur = s[SF_PS_COMPANION];
    if (cur >= 0 && cur < SF_PSTAT_NCOMPANIONS) {
        p->comp_level[cur] = s[SF_PS_COMPANION_LEVEL];
        p->comp_exp[cur] = s[SF_PS_COMPANION_EXP];
    }
    s[SF_PS_COMPANION] = companion;
    s[SF_PS_COMPANION_LEVEL] = p->comp_level[companion];
    s[SF_PS_COMPANION_EXP] = p->comp_exp[companion];
    s[SF_PS_COMPANION_DOWN] = 0;
}

/* --- items ---------------------------------------------------------------- */

static int32_t le32(const uint8_t *q) {
    return (int32_t)((uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24);
}

int sf_pstat_item_from_raw(sf_pstat_item *out, int cat, const int32_t *common,
                           const int32_t *tail, int ntail,
                           const uint8_t *inst, int inst_len) {
    /* i32 offsets inside the record tail, per category. */
    enum {
        W_NTAIL = 176, W_TWO_HANDED = 26, W_AFF_BASE = 27, W_OPTS = 35,
        A_NTAIL = 166, A_AFF_BASE = 17, A_OPTS = 25,
        C_NTAIL = 143,
        GEAR_INST = 200, ACC_INST = 192,
    };
    memset(out, 0, sizeof *out);
    if (!common || (cat != 0 && cat != 1 && cat != 2)) return -1;
    if ((cat == 0 && ntail != W_NTAIL) || (cat == 1 && ntail != A_NTAIL) || (cat == 2 && ntail != C_NTAIL))
        return -1;
    if (!tail) return -1;
    int want = cat == 2 ? ACC_INST : GEAR_INST;
    if (inst && inst_len < want) return -1;

    out->present = 1;
    out->cat = cat;
    out->subtype = common[0];
    out->inv_w = common[7];
    out->weight = common[9];
    out->identified = 1;
    if (cat != 2) {
        out->durability_max = tail[0];
        out->durability = tail[0];
        for (int i = 0; i < SF_PSTAT_NBASE; i++) out->base[i] = tail[1 + i];
        const int32_t *ab = tail + (cat == 0 ? W_AFF_BASE : A_AFF_BASE);
        for (int i = 0; i < SF_PSTAT_NAFFINITY; i++) out->affinity_base[i] = ab[i];
        if (cat == 0) out->two_handed = tail[W_TWO_HANDED];
    }
    if (inst) {
        for (int i = 0; i < SF_PSTAT_NOPTS; i++) out->opt[i] = le32(inst + 4 * i);
        for (int i = 0; i < SF_PSTAT_NAFFINITY; i++)
            out->affinity[i] = le32(inst + 4 * (SF_PSTAT_NOPTS + i));
        if (cat != 2) {
            out->durability = le32(inst + 4 * 47);
            if (out->durability > out->durability_max) out->durability = out->durability_max;
            out->identified = le32(inst + 4 * 48);
        } else {
            out->identified = le32(inst + 4 * 47);
        }
    }
    /* One option is a property of the item type, whatever the instance says. */
    int opts = cat == 0 ? W_OPTS : cat == 1 ? A_OPTS : 2;
    out->opt[SF_OPT_FIXED] = tail[opts + 3 * SF_OPT_FIXED];
    return 0;
}

int sf_pstat_two_handed(const sf_pstat_item *weapon) {
    if (!weapon || !weapon->present) return 0;
    if (weapon->subtype == 1 || weapon->subtype == 3) return 1;
    return weapon->two_handed != 0;
}

/* 1 if the slot's item takes part at all (the spare set never does, and a
 * shield is ignored while a two-handed weapon is held). */
static int slot_counts(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int slot) {
    if (slot >= SF_EQUIP_ALT_WEAPON || !equip[slot].present) return 0;
    if (slot == SF_EQUIP_SHIELD && sf_pstat_two_handed(&equip[SF_EQUIP_WEAPON])) return 0;
    return 1;
}

/* --- effective statistics --------------------------------------------------- */

void sf_pstat_bag_affinity(int32_t sum[SF_PSTAT_NAFFINITY], const sf_pstat_item *it) {
    if (!it || !it->present || it->cat != 2 || !it->identified || it->inv_w == 1) return;
    for (int i = 0; i < SF_PSTAT_NAFFINITY; i++) sum[i] = clamp32((int64_t)sum[i] + it->affinity[i]);
}

/* Eight poles on a circle of radius 20000; the closer the character's
 * alignment point is to a pole, the larger that pole's percentage. */
static const int32_t POLE[SF_PSTAT_NAFFINITY][2] = {
    { 0, 20000 }, { 0, -20000 }, { -20000, 0 }, { 20000, 0 },
    { 14140, -14140 }, { -14140, 14140 }, { -14140, -14140 }, { 14140, 14140 },
};

int sf_pstat_align_shift(int32_t stats[SF_PSTAT_NSTATS], int pole, int32_t step) {
    int32_t x0 = stats[SF_PS_ALIGN_X], y0 = stats[SF_PS_ALIGN_Y];
    if (pole == -2) {
        stats[SF_PS_ALIGN_X] = stats[SF_PS_ALIGN_Y] = 0;
    } else if (pole >= 0 && pole < SF_PSTAT_NAFFINITY && step > 0) {
        int64_t dx = (int64_t)POLE[pole][0] - x0, dy = (int64_t)POLE[pole][1] - y0;
        int64_t dist = (int64_t)isqrt64((uint64_t)(dx * dx) + (uint64_t)(dy * dy));
        if (dist <= step) { /* close enough: onto the pole */
            stats[SF_PS_ALIGN_X] = POLE[pole][0];
            stats[SF_PS_ALIGN_Y] = POLE[pole][1];
        } else {
            /* The engine walks the angle: cos and sin of atan2, times the step, truncated. */
            double ang = atan2((double)dy, (double)dx);
            stats[SF_PS_ALIGN_X] = clamp32(x0 + (int64_t)(cos(ang) * (double)step));
            stats[SF_PS_ALIGN_Y] = clamp32(y0 + (int64_t)(sin(ang) * (double)step));
        }
    }
    return stats[SF_PS_ALIGN_X] != x0 || stats[SF_PS_ALIGN_Y] != y0;
}

int sf_pstat_step_permille(int attack, int step) {
    /* The engine's tables of doubles: 2/3, 3/4, 4/5, 5/6, 6/7, 1, 7/6, 6/5,
     * 5/4, 4/3 for walking, 0.6 .. 1.5 for swings and, in every cast state
     * (0x439730..), 0.6, 0.7, 0.8, 1, 1.15 .. 1.9 for casts. */
    static const int WALK[10] = { 667, 750, 800, 833, 857, 1000, 1167, 1200, 1250, 1333 };
    static const int CAST[10] = { 600, 700, 800, 1000, 1150, 1300, 1450, 1600, 1750, 1900 };
    /* The bowgun's state (0x437fe0, states 0x13 and 0x14) and the Hunter's volley (0x438a90) carry tables of
     * their own (confirmed 2026-12-11 by the original's 12-tick hold-fire cycle at step 8). */
    static const int BOLT[10] = { 300, 400, 500, 600, 800, 1000, 1200, 1400, 1700, 2000 };
    static const int VOLLEY[10] = { 600, 900, 1200, 1300, 1500, 1700, 1900, 2200, 2700, 3000 };
    step = step < 0 ? 0 : step > 9 ? 9 : step;
    /* attack 3: the Warrior's chain states 0xb..0xc, 0xe..0x11 (0x4364e0, 0x436c20, 0x4372b0) carry their own
     * table, 0.8 .. 1.7 (confirmed: the first blow lands 1 tick earlier than with 0.6 .. 1.5); 4: the volley;
     * 5: the bowgun */
    return attack == 5 ? BOLT[step] : attack == 4 ? VOLLEY[step] : attack == 3 ? 800 + 100 * step
           : attack == 2 ? CAST[step] : attack ? 600 + 100 * step : WALK[step];
}

/* W[step] as a ratio; the engine's doubles round to the same integers after the multiply (53-bit
 * precision control, as the Windows runtime sets it). */
static const int WALK_NUM[10] = { 2, 3, 4, 5, 6, 1, 7, 6, 5, 4 };
static const int WALK_DEN[10] = { 3, 4, 5, 6, 7, 1, 6, 5, 4, 3 };

int sf_pstat_walk_units(int step, int run, int power) {
    if (power) step = 9;
    step = step < 0 ? 0 : step > 9 ? 9 : step;
    if (power) return run ? 40 * WALK_NUM[9] / WALK_DEN[9] : 20 * WALK_NUM[9] / WALK_DEN[9];
    int walk = 20 * WALK_NUM[step] / WALK_DEN[step];
    return run ? walk * 2 : walk;
}

int sf_pstat_walk_frame(int step, int ticks) {
    step = step < 0 ? 0 : step > 9 ? 9 : step;
    return ticks * WALK_NUM[step] / WALK_DEN[step];
}

int sf_pstat_power_ready(int32_t charge, int has_stone) {
    return charge >= SF_POWER_NEED || (has_stone && charge >= SF_POWER_NEED_STONE);
}

int sf_pstat_bowgun_pct(const int32_t stats[SF_PSTAT_NSTATS]) {
    if (stats[SF_PS_CLASS] == SF_CLASS_HUNTER) return 100;
    int lv = stats[SF_PS_LEVEL];
    if (lv < 0) lv = 0;
    if (lv > SF_PSTAT_LEVEL_MAX) lv = SF_PSTAT_LEVEL_MAX;
    int hunter_levels = 0;
    for (int i = 0; i < lv; i++)
        if (history_get(stats, i) == SF_CLASS_HUNTER) hunter_levels++;
    int pct = hunter_levels * 50 / 30 + 40;
    return pct > 90 ? 90 : pct;
}

int32_t sf_pstat_mp_cost(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t base_cost) {
    int64_t cost = base_cost;
    for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++) {
        if (!slot_counts(equip, slot)) continue;
        cost -= equip[slot].opt[SF_OPT_MP_COST];
    }
    return cost > 0 ? clamp32(cost) : 1;
}

void sf_pstat_absorb(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t *chance, int32_t *value) {
    int64_t ch = 0, val = 0;
    for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++) {
        if (!slot_counts(equip, slot)) continue;
        int32_t c = equip[slot].opt[SF_OPT_ABSORB_CHANCE];
        if (c != 0) {
            ch += c;
            val += equip[slot].opt[SF_OPT_ABSORB_VALUE];
        }
    }
    if (chance) *chance = clamp32(ch);
    if (value) *value = clamp32(val);
}

void sf_pstat_reflect(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t *chance, int32_t *pct) {
    int64_t ch = 0, val = 0;
    for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++) {
        if (!slot_counts(equip, slot)) continue;
        int32_t c = equip[slot].opt[SF_OPT_REFLECT_CHANCE];
        if (c != 0) {
            ch += c;
            val += equip[slot].opt[SF_OPT_REFLECT_VALUE];
        }
    }
    if (chance) *chance = clamp32(ch);
    if (pct) *pct = clamp32(val);
}

int32_t sf_pstat_stagger(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int weapon, int k) {
    static const int OPT[3] = { SF_OPT_STAGGER_CHANCE, SF_OPT_STAGGER_TIME, SF_OPT_STAGGER_HOLD };
    if (!equip || k < 0 || k > 2) return 0;
    if (weapon) {
        if (!equip[SF_EQUIP_WEAPON].present) return 0;
        int32_t v = equip[SF_EQUIP_WEAPON].opt[OPT[k]];
        return k == 2 ? v != 0 : v;
    }
    int64_t sum = 0;
    for (int slot = SF_EQUIP_HEAD; slot < SF_EQUIP_ALT_WEAPON; slot++) {
        if (!slot_counts(equip, slot)) continue;
        int32_t v = equip[slot].opt[OPT[k]];
        if (k == 2) {
            if (v != 0) return 1;
        } else {
            sum += v;
        }
    }
    return clamp32(sum);
}

void sf_pstat_regen_pct(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t *hp_pct, int32_t *mp_pct) {
    int64_t hp = 0, mp = 0;
    for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++) {
        if (!slot_counts(equip, slot)) continue;
        hp += equip[slot].opt[SF_OPT_HP_REGEN];
        mp += equip[slot].opt[SF_OPT_MP_REGEN];
    }
    if (hp_pct) *hp_pct = clamp32(hp);
    if (mp_pct) *mp_pct = clamp32(mp);
}

void sf_pstat_drug_pct(const sf_pstat_item equip[SF_PSTAT_NEQUIP], int32_t *hp_pct, int32_t *mp_pct) {
    int64_t hp = 0, mp = 0;
    for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++) {
        if (!slot_counts(equip, slot)) continue;
        hp += equip[slot].opt[22];
        mp += equip[slot].opt[23];
    }
    if (hp_pct) *hp_pct = clamp32(hp);
    if (mp_pct) *mp_pct = clamp32(mp);
}

int sf_drug_apply(const int32_t drug[10], sf_drug_state *s) {
    int32_t hp0 = s->hp, mp0 = s->mp;
    if (s->hp != s->hp_max) {
        int64_t v = (int64_t)s->hp + ((int64_t)drug[2] * (100 + s->hp_med)) / 100;
        v += (((int64_t)drug[4] * s->hp_max) / 100 * (100 + s->hp_med)) / 100;
        s->hp = clamp32(v > s->hp_max ? s->hp_max : v);
    }
    if (s->mp != s->mp_max) {
        int64_t v = (int64_t)s->mp + ((int64_t)drug[3] * (100 + s->mp_med)) / 100;
        v += (((int64_t)drug[5] * s->mp_max) / 100 * (100 + s->mp_med)) / 100;
        s->mp = clamp32(v > s->mp_max ? s->mp_max : v);
    }
    if (s->hp != hp0 || s->mp != mp0) return 1;
    if (s->comp_max > 0 && s->comp_hp > 0 && s->comp_hp != s->comp_max) {
        int64_t v = (int64_t)s->comp_hp + drug[6] + ((int64_t)drug[7] * s->comp_max) / 100;
        int32_t c = clamp32(v > s->comp_max ? s->comp_max : v);
        if (c != s->comp_hp) { s->comp_hp = c; return 1; }
    }
    return 0;
}

int32_t sf_pstat_regen_step(int32_t cur, int32_t max_val, int32_t pct,
                            int32_t *acc, int32_t min_val) {
    if (pct == 0) {
        if (acc) *acc = 0;
        return cur;
    }
    int64_t step = (int64_t)max_val * pct / 100;
    int32_t a = (acc ? *acc : 0) + (int32_t)(step % 100);
    if (a <= -100) {
        step -= 100;
        a += 100;
    } else if (a >= 100) {
        step += 100;
        a -= 100;
    }
    if (acc) *acc = a;
    int64_t next = (int64_t)cur + step / 100;
    if (next < min_val) next = min_val;
    if (next > max_val) next = max_val;
    return clamp32(next);
}

void sf_pstat_affinity(int32_t out[SF_PSTAT_NAFFINITY], const int32_t stats[SF_PSTAT_NSTATS],
                       const sf_pstat_item equip[SF_PSTAT_NEQUIP], const sf_pstat_mods *mods) {
    for (int i = 0; i < SF_PSTAT_NAFFINITY; i++) {
        int64_t dx = (int64_t)POLE[i][0] - stats[SF_PS_ALIGN_X];
        int64_t dy = (int64_t)POLE[i][1] - stats[SF_PS_ALIGN_Y];
        int64_t dist = (int64_t)isqrt64((uint64_t)(dx * dx) + (uint64_t)(dy * dy));
        int64_t v = (20000 - dist) / 2000;

        for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++) {
            if (!slot_counts(equip, slot)) continue;
            const sf_pstat_item *it = &equip[slot];
            v += it->affinity[i];
            if (it->cat != 2) v += it->affinity_base[i];
        }
        if (mods) v += mods->bag_affinity[i];
        out[i] = clampi(clamp32(v), -10, 10);
    }
}

static void clamp_block(int32_t *e) {
    static const int AT_LEAST_1[] = {
        SF_PS_ATTACK, SF_PS_DEFENSE, SF_PS_HIT, SF_PS_EVASION,
        SF_PS_M_ATTACK, SF_PS_M_DEFENSE, SF_PS_M_HIT, SF_PS_M_EVASION,
        SF_PS_HP_MAX, SF_PS_MP_MAX,
    };
    for (unsigned i = 0; i < sizeof AT_LEAST_1 / sizeof AT_LEAST_1[0]; i++)
        if (e[AT_LEAST_1[i]] < 1) e[AT_LEAST_1[i]] = 1;
    e[SF_PS_ATTACK_SPEED] = clampi(e[SF_PS_ATTACK_SPEED], 0, 255);
    e[SF_PS_WALK_SPEED] = clampi(e[SF_PS_WALK_SPEED], 0, 255);
}

void sf_pstat_companion_gear(int32_t out[9], const sf_pstat_item equip[SF_PSTAT_NEQUIP]) {
    /* Option triples 30..38 (Companion HP, Attack, Hit, Defense, Evasion, Magical Attack,
     * Magical Hit, Magical Defense, Magical Evasion) land in the companion's fields in
     * this order: HP, attack, defense, hit, evasion, m.attack, m.defense, m.hit, m.evasion. */
    static const int OPT_OF[9] = { 30, 31, 33, 32, 34, 35, 37, 36, 38 };
    memset(out, 0, 9 * sizeof out[0]);
    for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++) {
        if (!slot_counts(equip, slot)) continue;
        const sf_pstat_item *it = &equip[slot];
        if (it->cat != 2 && it->durability == 0) continue; /* a broken weapon / armour gives nothing */
        for (int i = 0; i < 9; i++) out[i] = clamp32((int64_t)out[i] + it->opt[OPT_OF[i]]);
    }
}

void sf_pstat_derive(int32_t eff[SF_PSTAT_NSTATS], const int32_t base[SF_PSTAT_NSTATS],
                     const sf_pstat_item equip[SF_PSTAT_NEQUIP], const sf_pstat_mods *mods,
                     const sf_tbd *tbd) {
    int32_t hp = eff[SF_PS_HP], mp = eff[SF_PS_MP];
    int32_t e[SF_PSTAT_NSTATS];
    memcpy(e, base, sizeof e);

    for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++) {
        if (!slot_counts(equip, slot)) continue;
        const sf_pstat_item *it = &equip[slot];
        if (it->cat != 2) {
            if (it->durability == 0) continue;          /* broken: no base, no options */
            for (int i = 0; i < SF_PSTAT_NBASE; i++)
                e[IBASE_STAT[i]] = clamp32((int64_t)e[IBASE_STAT[i]] + it->base[i]);
        }
        for (unsigned i = 0; i < sizeof OPT_STAT / sizeof OPT_STAT[0]; i++)
            e[OPT_STAT[i].stat] = clamp32((int64_t)e[OPT_STAT[i].stat] + it->opt[OPT_STAT[i].opt]);
    }

    int32_t aff[SF_PSTAT_NAFFINITY];
    sf_pstat_affinity(aff, e, equip, mods);
    for (int i = 0; i < SF_PSTAT_NAFFINITY; i++)
        e[AFFINITY_STAT[i]] = add_pct(e[AFFINITY_STAT[i]], aff[i]);
    /* A pair of affinities both at the +10 ceiling lifts a fifth statistic. */
    if (aff[0] == 10 && aff[1] == 10) e[SF_PS_HP_MAX] = add_pct(e[SF_PS_HP_MAX], 10);
    if (aff[2] == 10 && aff[3] == 10) e[SF_PS_ATTACK_SPEED] = add_pct(e[SF_PS_ATTACK_SPEED], 10);
    if (aff[4] == 10 && aff[5] == 10) e[SF_PS_MP_MAX] = add_pct(e[SF_PS_MP_MAX], 10);
    if (aff[6] == 10 && aff[7] == 10) e[SF_PS_CAST_SPEED] = add_pct(e[SF_PS_CAST_SPEED], 10);

    clamp_block(e);
    if (e[SF_PS_STRENGTH] < 0) e[SF_PS_STRENGTH] = 0;
    if (e[SF_PS_MINE_MAX] < 1) e[SF_PS_MINE_MAX] = 1;
    e[SF_PS_CAST_SPEED] = clampi(e[SF_PS_CAST_SPEED], 0, 255);

    if (mods && mods->berserk_level > 0) {
        const sf_tbd_table *t = tbd ? sf_tbd_find(tbd, TBL_BERSERK) : NULL;
        if (t) {
            for (int r = 0; r < 12; r++) {
                int32_t pct = sf_tbd_get_int(t, r + 1, mods->berserk_level - 1, 0);
                e[BERSERK_STAT[r]] = add_pct(e[BERSERK_STAT[r]], pct);
            }
            clamp_block(e);
        }
    }

    e[SF_PS_HP] = hp < e[SF_PS_HP_MAX] ? hp : e[SF_PS_HP_MAX];
    e[SF_PS_MP] = mp < e[SF_PS_MP_MAX] ? mp : e[SF_PS_MP_MAX];
    memcpy(eff, e, sizeof e);
}

void sf_pstat_refill(int32_t eff[SF_PSTAT_NSTATS]) {
    eff[SF_PS_HP] = eff[SF_PS_HP_MAX];
    eff[SF_PS_MP] = eff[SF_PS_MP_MAX];
}

int32_t sf_pstat_equip_weight(const sf_pstat_item equip[SF_PSTAT_NEQUIP]) {
    int64_t w = 0;
    for (int slot = 0; equip && slot < SF_EQUIP_ALT_WEAPON; slot++)
        if (slot_counts(equip, slot)) w += equip[slot].weight;
    return clamp32(w);
}

static int overloaded(const int32_t *eff, const sf_pstat_item *equip) {
    return eff[SF_PS_STRENGTH] < sf_pstat_equip_weight(equip);
}

int sf_pstat_walk_step(const int32_t eff[SF_PSTAT_NSTATS], const sf_pstat_item equip[SF_PSTAT_NEQUIP]) {
    if (overloaded(eff, equip)) return 0;
    return clampi(clamp32(((int64_t)eff[SF_PS_WALK_SPEED] + 32) / 32), 0, 9);
}

/* Attack and cast speed go through a table: value / 32 picks the row. */
static int table_step(int32_t v, const sf_tbd *tbd) {
    if (v > 255) v = 255;
    return clampi(clamp32((int64_t)tbl(tbd, TBL_SPEED_STEP, v / 32, 0, 0) + 1), 0, 9);
}

int sf_pstat_attack_step(const int32_t eff[SF_PSTAT_NSTATS], const sf_pstat_item equip[SF_PSTAT_NEQUIP],
                         const sf_tbd *tbd) {
    return overloaded(eff, equip) ? 0 : table_step(eff[SF_PS_ATTACK_SPEED], tbd);
}

int sf_pstat_cast_step(const int32_t eff[SF_PSTAT_NSTATS], const sf_pstat_item equip[SF_PSTAT_NEQUIP],
                       const sf_tbd *tbd) {
    return overloaded(eff, equip) ? 0 : table_step(eff[SF_PS_CAST_SPEED], tbd);
}

int sf_pstat_spell_cast_level(const int32_t eff[SF_PSTAT_NSTATS], int spell_level, int boosted) {
    int64_t lv = spell_level;
    if (boosted) lv += 2;
    lv = lv < 1 ? 1 : lv > SF_PSTAT_SPELL_LEVEL_MAX ? SF_PSTAT_SPELL_LEVEL_MAX : lv;
    lv += eff[SF_PS_SPELL_LEVEL_BONUS];
    return (int)(lv < 1 ? 1 : lv > 30 ? 30 : lv);
}

int32_t sf_pstat_mine_power(const int32_t eff[SF_PSTAT_NSTATS], const sf_tbd *tbd) {
    int64_t v = (int64_t)tbl(tbd, TBL_MINE_POWER, eff[SF_PS_LEVEL] - 1, 0, 0) + eff[SF_PS_MINE_POWER];
    return v < 1 ? 1 : clamp32(v);
}
