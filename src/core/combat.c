#include "combat.h"

#include <string.h>

#include "rd.h"

const int32_t sf_anim_speed_permille[10] = {
    300, 400, 600, 800, 1000, 1500, 2000, 2500, 3000, 4000,
};

/* ---- enemy record ------------------------------------------------------ */

static int32_t word(const uint8_t *tail, int index) {
    const uint8_t *q = tail + 4 * index;
    return (int32_t)((uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 |
                     (uint32_t)q[3] << 24);
}

static void words(int32_t *dst, const uint8_t *tail, int first, int n) {
    for (int i = 0; i < n; i++) dst[i] = word(tail, first + i);
}

void sf_enemy_decode(sf_enemy_stats *out, const uint8_t *tail) {
    memset(out, 0, sizeof *out);
    out->group = word(tail, 0);
    words(out->roam, tail, 2, 4);
    out->element = word(tail, 7);
    out->rank = word(tail, 8);
    out->hp_max = word(tail, 9);
    out->defense = word(tail, 10);
    out->evasion = word(tail, 11);
    out->m_defense = word(tail, 12);
    out->m_evasion = word(tail, 13);
    out->exp = word(tail, 14);
    out->drop_table = word(tail, 15);
    memcpy(out->ai_name, tail + 4 * 16, SF_ENEMY_AI_NAME_LEN);
    out->ai_name[SF_ENEMY_AI_NAME_LEN] = 0;

    words(out->attack, tail, 24, SF_ENEMY_NATTACKS);
    words(out->range, tail, 27, SF_ENEMY_NATTACKS);
    words(out->hit, tail, 30, SF_ENEMY_NATTACKS);
    words(out->spell_id, tail, 33, SF_ENEMY_NATTACKS);
    words(out->m_attack, tail, 36, SF_ENEMY_NATTACKS);
    words(out->spell_level, tail, 39, SF_ENEMY_NATTACKS);
    words(out->m_hit, tail, 42, SF_ENEMY_NATTACKS);

    out->missile_id = word(tail, 45);
    words(out->missile_arg, tail, 46, 3);
    out->missile_slot = word(tail, 49);

    out->gold_chance = word(tail, 50);
    out->gold_min = word(tail, 51);
    out->gold_max = word(tail, 52);

    words(out->stagger_chance, tail, 53, SF_ENEMY_NATTACKS);
    words(out->stagger_time, tail, 56, SF_ENEMY_NATTACKS);
    words(out->hold, tail, 59, SF_ENEMY_NATTACKS);
    out->stagger_resist = word(tail, 62);
    out->stagger_time_resist = word(tail, 63);
    out->push_immune = word(tail, 64);

    words(out->attack_anim, tail, 65, SF_ENEMY_NATTACKS);
    words(out->spell_anim, tail, 68, SF_ENEMY_NATTACKS);
    words(out->attack_speed, tail, 71, SF_ENEMY_NATTACKS);
    words(out->spell_speed, tail, 74, SF_ENEMY_NATTACKS);
    out->walk_anim_speed = word(tail, 77);
    out->move_speed = word(tail, 78);
}

/* ---- Scenario.Mct walk ------------------------------------------------- */

static int skip_id_list(sf_rd *r) {
    int32_t n = sf_rd_i32(r);
    if (r->err || n < 0 || n > 100000) return -1;
    return sf_rd_take(r, (long)n * 4) ? 0 : -1;
}

/* Reads a character header (shared by NPCs and enemies) up to, but not
 * including, the fixed-size tail. `rec` may be NULL to skip it. */
static int read_char_header(sf_rd *r, sf_enemy_rec *rec) {
    int32_t id = sf_rd_i32(r);
    int32_t char_id = sf_rd_i32(r);
    int32_t name_len = sf_rd_i32(r);
    if (r->err || name_len < 0 || name_len > 1024) return -1;
    const uint8_t *name = sf_rd_take(r, name_len);
    if (!name) return -1;
    if (name_len > 0 && !sf_rd_take(r, 4)) return -1; /* label colour */
    (void)sf_rd_i32(r);                               /* label_y */
    int32_t x = sf_rd_i32(r);
    int32_t y = sf_rd_i32(r);
    if (!sf_rd_take(r, 16)) return -1;                /* rect */
    int32_t dir = sf_rd_i32(r);
    if (!sf_rd_take(r, 16)) return -1;                /* four unknown words */
    int32_t has_layers = sf_rd_i32(r);
    if (r->err) return -1;
    if (has_layers != 0) {
        int32_t nlayers = sf_rd_i32(r);
        if (r->err || nlayers < 0 || nlayers > 1024) return -1;
        if (!sf_rd_take(r, (long)nlayers * 10)) return -1;
    }
    if (rec) {
        memset(rec, 0, sizeof *rec);
        rec->id = id;
        rec->char_id = char_id;
        size_t n = (size_t)name_len < sizeof rec->name - 1 ? (size_t)name_len
                                                          : sizeof rec->name - 1;
        memcpy(rec->name, name, n);
        rec->name[n] = 0;
        rec->x = x;
        rec->y = y;
        rec->dir = dir;
    }
    return 0;
}

int sf_enemy_scan_mct(const uint8_t *data, long len, sf_enemy_rec *out, int max) {
    sf_rd r;
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "MCED DATA v0000", 15) != 0) return -1;
    /* aid path, map path, three words, area name */
    if (!sf_rd_take(&r, 260 + 260 + 12 + 256)) return -1;
    for (int i = 0; i < 3; i++)
        if (skip_id_list(&r) < 0) return -1;

    int32_t nobjs = sf_rd_i32(&r);
    if (r.err || nobjs < 0 || nobjs > 10000) return -1;
    for (int32_t i = 0; i < nobjs; i++) {
        (void)sf_rd_i32(&r);
        (void)sf_rd_i32(&r);
        int32_t name_len = sf_rd_i32(&r);
        if (r.err || name_len < 0 || name_len > 1024) return -1;
        if (!sf_rd_take(&r, name_len)) return -1;
        if (name_len > 0 && !sf_rd_take(&r, 4)) return -1;
        /* label_y, x, y, rect, eleven words, 36 parameter bytes */
        if (!sf_rd_take(&r, 4 * (1 + 2 + 4 + 11) + 36)) return -1;
    }

    int32_t nnpcs = sf_rd_i32(&r);
    if (r.err || nnpcs < 0 || nnpcs > 10000) return -1;
    for (int32_t i = 0; i < nnpcs; i++) {
        if (read_char_header(&r, NULL) < 0) return -1;
        if (!sf_rd_take(&r, 48)) return -1;
    }

    int32_t nenemies = sf_rd_i32(&r);
    if (r.err || nenemies < 0 || nenemies > 10000) return -1;
    for (int32_t i = 0; i < nenemies; i++) {
        sf_enemy_rec *rec = (out && i < max) ? &out[i] : NULL;
        if (read_char_header(&r, rec) < 0) return -1;
        const uint8_t *tail = sf_rd_take(&r, SF_ENEMY_TAIL_SIZE);
        if (!tail) return -1;
        if (rec) sf_enemy_decode(&rec->stats, tail);
    }
    return (int)nenemies;
}

/* ---- random numbers ---------------------------------------------------- */

void sf_rng_seed(sf_rng *r, uint32_t seed) { r->state = seed; }

int sf_rng_next(sf_rng *r) {
    r->state = r->state * 214013u + 2531011u;
    return (int)((r->state >> 16) & 0x7fffu);
}

/* ---- parameter tables -------------------------------------------------- */

void sf_combat_tables_neutral(sf_combat_tables *t) {
    memset(t, 0, sizeof *t);
    for (int i = 0; i < 21; i++) {
        t->elem_attack[i] = 10;
        t->elem_defense[i] = 10;
    }
    for (int i = 0; i < 11; i++) t->exp_share[i] = i * 10;
}

static int load_column(int32_t *dst, int stride, int n, const sf_tbd *tbd, int32_t table_no,
                       int cols) {
    const sf_tbd_table *tb = sf_tbd_find(tbd, table_no);
    if (!tb) return 0;
    for (int row = 0; row < n && row < tb->rows; row++)
        for (int col = 0; col < cols && col < tb->cols; col++)
            dst[row * stride + col] = sf_tbd_get_int(tb, row, col, dst[row * stride + col]);
    return 1;
}

int sf_combat_tables_from_tbd(sf_combat_tables *t, const sf_tbd *tbd) {
    int found = 0;
    sf_combat_tables_neutral(t);
    if (!tbd) return 0;
    found += load_column(t->elem_attack, 1, 21, tbd, 7, 1);
    found += load_column(t->elem_defense, 1, 21, tbd, 11, 1);
    found += load_column(t->next_level, 1, SF_LEVEL_MAX, tbd, 13, 1);
    found += load_column(t->exp_share, 1, 11, tbd, 14, 1);
    found += load_column(&t->elem_stagger[0][0], 2, 10, tbd, 24, 2);
    found += load_column(&t->stagger[0][0], 2, SF_STAGGER_ROWS, tbd, 25, 2);
    found += load_column(&t->weak_stagger[0][0], 2, 10, tbd, 26, 2);
    return found;
}

/* ---- hit and damage ---------------------------------------------------- */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

int sf_combat_hit_chance(int hit, int evasion) {
    return clampi(hit - evasion, SF_HIT_CHANCE_MIN, SF_HIT_CHANCE_MAX);
}

int sf_combat_roll_hit(sf_rng *r, int hit, int evasion) {
    return sf_rng_next(r) % 100 < sf_combat_hit_chance(hit, evasion);
}

static int elem_row(int level) {
    return clampi(level, SF_ELEM_LEVEL_MIN, SF_ELEM_LEVEL_MAX) + 10;
}

int sf_combat_player_hits_enemy(const sf_combat_tables *t, sf_rng *r, int attack,
                                int elem_level, int enemy_defense, int strong) {
    int roll = sf_rng_next(r) % 3 + (strong ? 10 : 9); /* tenths */
    int mult = t->elem_attack[elem_row(elem_level)];   /* tenths */
    int dmg = attack * roll * mult / 100 - enemy_defense;
    return dmg < 1 ? 1 : dmg;
}

int sf_combat_spell_hits_enemy(sf_rng *r, int attack, int spell_elem, int enemy_elem, int enemy_m_defense) {
    int m = 10;
    if (spell_elem == sf_combat_opposing(enemy_elem)) m = 10 + (int)(sf_rng_next(r) & 3);
    else if (spell_elem == enemy_elem) m = 7 + (int)(sf_rng_next(r) & 3);
    int roll = (int)(sf_rng_next(r) % 3) + 9;
    int dmg = roll * attack * m / 100 - enemy_m_defense;
    return dmg < 1 ? 1 : dmg;
}

int sf_combat_enemy_hits_player(const sf_combat_tables *t, sf_rng *r, int attack,
                                int defense, int resist_level) {
    int mult = t->elem_defense[elem_row(resist_level)]; /* tenths */
    int roll = sf_rng_next(r) % 3 + 9;                  /* tenths */
    int dmg = roll * attack / 10 - defense * mult / 10;
    return dmg < 1 ? 1 : dmg;
}

int sf_combat_trap_hits_player(const sf_combat_tables *t, sf_rng *r, int attack, int defense,
                               int magic_defense) {
    /* 0x412a40, enemy attacker on the player: the multiplier is T11[resist[element] + 10] and a trap's
     * element is -1, which reads the word before the resist array: the player's magic defense. The
     * table lookup (RKC_RPG_TABLE GetValue) gives -1 outside its 21 rows. */
    int idx = magic_defense + 10;
    int mult = idx >= 0 && idx < 21 ? t->elem_defense[idx] : -1; /* tenths */
    int roll = sf_rng_next(r) % 3 + 9;                          /* tenths */
    int dmg = roll * attack / 10 - defense * mult / 10;
    return dmg < 1 ? 1 : dmg;
}

void sf_stagger_attack_plain(sf_stagger_attack *a) {
    a->chance = -1;
    a->chance_bonus = 0;
    a->time = -1;
    a->time_bonus = 0;
    a->hold = 0;
    a->push_delay = 0;
}

int sf_combat_spell_stagger(const sf_tbd *tbd, int spell, int level, int slot,
                            sf_stagger_attack *a) {
    sf_stagger_attack_plain(a);
    if (!tbd || spell < 0 || level < 1 || slot < 0 || slot > 8) return 0;
    const sf_tbd_table *el = sf_tbd_find(tbd, 19);
    const sf_tbd_table *tb = sf_tbd_find(tbd, 70 + slot);
    int elem = el ? sf_tbd_get_int(el, spell, 0, 0) : 0;
    if (!tb) return elem;
    int col = level * 3 - 3;
    a->chance = sf_tbd_get_int(tb, spell, col, 0);
    a->time = sf_tbd_get_int(tb, spell, col + 1, 0);
    a->hold = elem != 0 && sf_tbd_get_int(tb, spell, col + 2, 0) != 0;
    return elem;
}

int sf_combat_spell_slot_player(int elem, int level) {
    if (elem < 0 || elem > 7) return 8;
    return level > 0 ? elem : level < 0 ? elem ^ 1 : 8;
}

static int stagger_row(int damage, int hp_max) {
    int row = hp_max > 0 ? damage * 50 / hp_max : SF_STAGGER_ROWS - 1;
    return clampi(row, 0, SF_STAGGER_ROWS - 1);
}

/* The common tail of both rolls: the time, the cap and the push. */
static sf_stagger stagger_done(int time, const sf_stagger_attack *a, int push_immune) {
    sf_stagger out;
    if (time < 1) time = 1;
    if (!a->hold && time > 15) time = 15; /* a pushing hit's stagger is short */
    out.staggered = 1;
    out.time = time + (a->push_delay > 0 ? a->push_delay : 0);
    out.push = !a->hold && !push_immune;
    out.push_delay = a->push_delay > 0 ? a->push_delay : 0;
    return out;
}

sf_stagger sf_combat_stagger_enemy(const sf_combat_tables *t, sf_rng *r,
                                   const sf_enemy_stats *e, int damage,
                                   const sf_stagger_attack *a, int elem_level) {
    sf_stagger none = { 0, 0, 0, 0 };
    sf_stagger_attack plain;
    if (!a) {
        sf_stagger_attack_plain(&plain);
        a = &plain;
    }
    int elem_chance = 0, elem_time = 0;
    if (elem_level >= 1 && elem_level <= 10) {
        elem_chance = t->elem_stagger[elem_level - 1][0];
        elem_time = t->elem_stagger[elem_level - 1][1];
    }
    int row = stagger_row(damage, e->hp_max);

    int chance = a->chance == -1 ? t->stagger[row][0] : a->chance;
    chance += a->chance_bonus - e->stagger_resist + elem_chance;
    if (chance < 0) chance = 0;
    if (sf_rng_next(r) % 100 >= chance) return none;

    int time = a->time == -1 ? t->stagger[row][1] : a->time;
    time += a->time_bonus - e->stagger_time_resist + elem_time;
    return stagger_done(time, a, e->push_immune == 1);
}

sf_stagger sf_combat_stagger_player(const sf_combat_tables *t, sf_rng *r, int hp_max,
                                    int damage, const sf_stagger_attack *a, int elem_level,
                                    const sf_stagger_resist *res, int mode, int magic) {
    sf_stagger none = { 0, 0, 0, 0 };
    sf_stagger_attack plain;
    sf_stagger_resist zero = { 0, 0, 0 };
    if (!a) {
        sf_stagger_attack_plain(&plain);
        a = &plain;
    }
    if (!res) res = &zero;
    int weak_chance = 0, weak_time = 0;
    if (elem_level >= -10 && elem_level <= -1) {
        weak_chance = t->weak_stagger[elem_level + 10][0];
        weak_time = t->weak_stagger[elem_level + 10][1];
    }
    int row = stagger_row(damage, hp_max);

    int chance = a->chance == -1 ? t->stagger[row][0] : a->chance;
    chance += a->chance_bonus + weak_chance - res->chance;
    if (chance < 0) chance = 0;
    if (mode == SF_FLINCH_ALWAYS) chance = 9999;
    else if (mode == SF_FLINCH_ARMOR && !magic) chance = 0;
    if (sf_rng_next(r) % 100 >= chance) return none;

    int time = a->time == -1 ? t->stagger[row][1] : a->time;
    time += a->time_bonus + weak_time - res->time;
    return stagger_done(time, a, res->push_immune);
}

sf_stagger sf_combat_stagger_partner(const sf_combat_tables *t, sf_rng *r, int hp_max,
                                     int damage, const sf_stagger_attack *a, int opposing) {
    sf_stagger none = { 0, 0, 0, 0 };
    sf_stagger_attack plain;
    if (!a) {
        sf_stagger_attack_plain(&plain);
        a = &plain;
    }
    int row = stagger_row(damage, hp_max);
    int chance = a->chance == -1 ? t->stagger[row][0] : a->chance;
    chance += a->chance_bonus + (opposing ? t->elem_stagger[5][0] : 0);
    if (sf_rng_next(r) % 100 >= chance) return none;
    int time = a->time == -1 ? t->stagger[row][1] : a->time;
    time += a->time_bonus + (opposing ? t->elem_stagger[5][1] : 0);
    return stagger_done(time, a, 0);
}

/* ---- life, death and rewards ------------------------------------------- */

void sf_enemy_spawn(sf_enemy_state *s, const sf_enemy_stats *e) {
    s->hp = e->hp_max;
    s->dealt = 0;
}

int sf_enemy_take_damage(sf_enemy_state *s, int damage) {
    if (s->hp <= 0 || damage <= 0) return 0;
    /* Only the part that removed HP counts towards the experience share. */
    s->dealt += damage > s->hp ? s->hp : damage;
    s->hp -= damage;
    if (s->hp < 0) s->hp = 0;
    return s->hp == 0;
}

int sf_combat_exp_gain(const sf_combat_tables *t, const sf_enemy_stats *e, int dealt) {
    if (dealt == 0 || e->hp_max == 0) return 0;
    int tenths = clampi(dealt * 10 / e->hp_max, 0, 10);
    return t->exp_share[tenths] * e->exp / 100;
}

int sf_combat_add_exp(const sf_combat_tables *t, int32_t *level, int32_t *exp, int gain) {
    if (*level < SF_LEVEL_MAX) *exp += gain;
    if (*level < 1 || *level >= SF_LEVEL_MAX) return 0;
    int32_t need = t->next_level[*level - 1];
    if (need <= 0 || (uint32_t)*exp < (uint32_t)need) return 0;
    *level += 1;
    *exp = 0;
    return 1;
}

int sf_combat_gold_drop(sf_rng *r, const sf_enemy_stats *e, int bonus_percent) {
    int scale = bonus_percent + 100;
    if (scale <= 0) return 0;
    if (sf_rng_next(r) % 100 >= e->gold_chance) return 0;
    int span = e->gold_max - e->gold_min + 1;
    if (span <= 0) return 0; /* the engine would divide by zero here; no shipped enemy does */
    int amount = (sf_rng_next(r) % span + e->gold_min) * scale / 100;
    return amount < 1 ? 1 : amount;
}

/* ---- the corpse (0x45bec0) ---- */

int sf_corpse_over(int counter, int anim_len) {
    return counter >= (anim_len < 1 ? 1 : anim_len) + 119;
}

int sf_corpse_frame(int counter, int anim_len) {
    int last = (anim_len < 1 ? 1 : anim_len) - 1;
    return counter < last ? counter : last;
}

int sf_corpse_opacity(int counter, int anim_len) {
    int len = anim_len < 1 ? 1 : anim_len;
    if (counter < len - 1) return 1000;
    int o = ((len - counter) + 119) * 1000 / 120;
    return o < 0 ? 0 : o > 1000 ? 1000 : o;
}

int sf_blow_sector(int facing, int octant, int slack) {
    int d = ((facing - octant) % 8 + 8) % 8;
    return d == 0 || (slack > 0 && (d == 1 || d == 7));
}
