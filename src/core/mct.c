#include "mct.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

static void copy_cstr(char *dst, size_t dst_sz, const uint8_t *src, size_t max_src) {
    size_t n = 0;
    while (n + 1 < dst_sz && n < max_src && src[n]) {
        dst[n] = (char)src[n];
        n++;
    }
    dst[n] = 0;
}

static void extract_map_name(char *dst, size_t dst_sz, const char *path) {
    const char *base = path;
    for (const char *p = path; *p; p++)
        if (*p == '\\' || *p == '/') base = p + 1;
    size_t len = strlen(base);
    if (len >= 4 && (base[len - 4] == '.')) len -= 4;
    if (len >= dst_sz) len = dst_sz - 1;
    memcpy(dst, base, len);
    dst[len] = 0;
}

static int read_id_list(sf_rd *r, int *out_n, int32_t **out_ids) {
    int32_t n = sf_rd_i32(r);
    if (r->err || n < 0 || n > 10000) return -1;
    int32_t *ids = n ? malloc((size_t)n * sizeof *ids) : NULL;
    if (n && !ids) return -1;
    for (int32_t i = 0; i < n; i++) ids[i] = sf_rd_i32(r);
    if (r->err) { free(ids); return -1; }
    *out_n = (int)n;
    *out_ids = ids;
    return 0;
}

static int read_char_entry(sf_rd *r, sf_mct_char *c, int extra_tail, uint8_t *tail_out) {
    c->id = sf_rd_i32(r);
    c->char_id = sf_rd_i32(r);
    int32_t nlen = sf_rd_i32(r);
    if (r->err || nlen < 0 || nlen > 1024) return -1;
    const uint8_t *nm = sf_rd_take(r, nlen);
    if (!nm) return -1;
    copy_cstr(c->name, sizeof c->name, nm, (size_t)nlen);
    c->rgba[0] = c->rgba[1] = c->rgba[2] = 0xE0;
    c->rgba[3] = 0xFF;
    if (nlen > 0) {
        const uint8_t *rg = sf_rd_take(r, 4); /* the name's colour */
        if (!rg) return -1;
        memcpy(c->rgba, rg, 4);
    }

    c->label_y = sf_rd_i32(r);
    c->x = sf_rd_i32(r);
    c->y = sf_rd_i32(r);
    for (int k = 0; k < 4; k++) c->rect[k] = sf_rd_i32(r);
    c->dir = sf_rd_i32(r);
    /* i32 nflags, then SHOW, MEAN, EXST: as in the object records */
    int32_t nflags = sf_rd_i32(r);
    if (r->err || nflags < 0 || nflags > 64) return -1;
    int32_t fl[3] = { 1, 1, 1 };
    for (int32_t k = 0; k < nflags; k++) {
        int32_t v = sf_rd_i32(r);
        if (k < 3) fl[k] = v;
    }
    c->show = fl[0];
    c->mean = fl[1];
    c->exst = fl[2];
    int32_t has_layers = sf_rd_i32(r);
    if (r->err) return -1;
    if (has_layers) {
        /* Four arrays one after the other: i32 shown[nl], then i16 red[nl],
         * green[nl], blue[nl]. */
        int32_t nl = sf_rd_i32(r);
        if (r->err || nl < 0 || nl > 1024) return -1;
        const uint8_t *q = sf_rd_take(r, (long)nl * 10);
        if (!q) return -1;
        c->has_layers = 1;
        for (int l = 0; l < SF_MCT_NLAYERS; l++) {
            int on = 1;
            if (l < nl) {
                const uint8_t *m = q + 4 * l;
                on = m[0] == 1 && !(m[1] | m[2] | m[3]); /* the engine draws on 1 only */
            }
            if (on) c->layer_mask |= 1u << l;
            for (int k = 0; k < 3; k++) {
                if (l < nl) {
                    const uint8_t *t = q + 4 * (long)nl + 2 * ((long)k * nl + l);
                    c->layer_tint[l][k] = (int16_t)(uint16_t)(t[0] | t[1] << 8);
                } else {
                    c->layer_tint[l][k] = 1000;
                }
            }
        }
    }
    const uint8_t *t = sf_rd_take(r, extra_tail);
    if (!t) return -1;
    if (tail_out) memcpy(tail_out, t, (size_t)extra_tail);
    return 0;
}

int sf_mct_parse(sf_mct *m, const uint8_t *data, long len) {
    sf_rd r;
    memset(m, 0, sizeof *m);
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "MCED DATA v0000", 15) != 0) return -1;

    if (!sf_rd_take(&r, 260)) return -1; /* aid_path */
    const uint8_t *mp = sf_rd_take(&r, 260);
    if (!mp) return -1;
    char map_raw[260];
    copy_cstr(map_raw, sizeof map_raw, mp, 260);
    extract_map_name(m->map_name, sizeof m->map_name, map_raw);

    m->parent_id = sf_rd_i32(&r);
    m->revive_entry = sf_rd_i32(&r);
    m->bgm_id = sf_rd_i32(&r);

    const uint8_t *area = sf_rd_take(&r, 256);
    if (!area || r.err) return -1;
    copy_cstr(m->area_name, sizeof m->area_name, area, 256);

    if (read_id_list(&r, &m->nobj_ids, &m->obj_ids) < 0 ||
        read_id_list(&r, &m->nnpc_ids, &m->npc_ids) < 0 ||
        read_id_list(&r, &m->nenemy_ids, &m->enemy_ids) < 0)
        goto fail;

    int32_t nobjs = sf_rd_i32(&r);
    if (r.err || nobjs < 0 || nobjs > 10000) goto fail;
    m->objs = calloc((size_t)nobjs + 1, sizeof *m->objs);
    if (!m->objs) goto fail;
    m->nobjs = (int)nobjs;
    for (int32_t i = 0; i < nobjs; i++) {
        sf_mct_obj *o = &m->objs[i];
        o->id = sf_rd_i32(&r);
        o->model_id = sf_rd_i32(&r);
        int32_t nlen = sf_rd_i32(&r);
        if (r.err || nlen < 0 || nlen > 1024) goto fail;
        const uint8_t *nm = sf_rd_take(&r, nlen);
        if (!nm) goto fail;
        copy_cstr(o->name, sizeof o->name, nm, (size_t)nlen);
        o->rgba[0] = o->rgba[1] = o->rgba[2] = 0xE0;
        o->rgba[3] = 0xFF;
        if (nlen > 0) {
            const uint8_t *rg = sf_rd_take(&r, 4);
            if (!rg) goto fail;
            memcpy(o->rgba, rg, 4);
        }
        o->label_y = sf_rd_i32(&r);
        o->x = sf_rd_i32(&r);
        o->y = sf_rd_i32(&r);
        for (int k = 0; k < 4; k++) o->rect[k] = sf_rd_i32(&r);
        int32_t rest[11];
        for (int k = 0; k < 11; k++) rest[k] = sf_rd_i32(&r);
        memcpy(o->raw, rest, sizeof o->raw);
        o->visible = rest[2];
        o->meaning = rest[3];
        o->solid = rest[4];
        o->use_pattern = rest[7];
        o->pattern_id = rest[8];
        o->anim_id = rest[9];
        o->hidden = rest[10];
        o->light = rest[6];
        o->height = sf_rd_i32(&r);
        o->partner_use = sf_rd_i32(&r);
        o->linked_enemy = sf_rd_i32(&r);
        o->blend = sf_rd_i32(&r);
        o->opacity = sf_rd_i32(&r);
        o->pass_shots = sf_rd_i32(&r) == 1;
        for (int k = 0; k < 3; k++) o->tint[k] = sf_rd_i32(&r);
        if (r.err) goto fail;
    }

    int32_t nnpcs = sf_rd_i32(&r);
    if (r.err || nnpcs < 0 || nnpcs > 10000) goto fail;
    m->npcs = calloc((size_t)nnpcs + 1, sizeof *m->npcs);
    if (!m->npcs) goto fail;
    m->nnpcs = (int)nnpcs;
    m->npc_tails = calloc((size_t)nnpcs + 1, sizeof *m->npc_tails);
    if (!m->npc_tails) goto fail;
    for (int32_t i = 0; i < nnpcs; i++)
        if (read_char_entry(&r, &m->npcs[i], 48, m->npc_tails[i]) < 0) goto fail;

    int32_t nenemies = sf_rd_i32(&r);
    if (r.err || nenemies < 0 || nenemies > 10000) goto fail;
    m->enemies = calloc((size_t)nenemies + 1, sizeof *m->enemies);
    m->enemy_tails = calloc((size_t)nenemies + 1, sizeof *m->enemy_tails);
    if (!m->enemies || !m->enemy_tails) goto fail;
    m->nenemies = (int)nenemies;
    for (int32_t i = 0; i < nenemies; i++)
        if (read_char_entry(&r, &m->enemies[i], 320, m->enemy_tails[i]) < 0) goto fail;

    int32_t nitems = sf_rd_i32(&r);
    if (r.err || nitems < 0 || nitems > 10000) goto fail;
    m->items = calloc((size_t)nitems + 1, sizeof *m->items);
    if (!m->items) goto fail;
    m->nitems = (int)nitems;
    for (int32_t i = 0; i < nitems; i++) {
        /* the characters' header, then a word the loader reads and drops and four of its own */
        sf_mct_char c;
        uint8_t raw[20];
        if (read_char_entry(&r, &c, sizeof raw, raw) < 0) goto fail;
        sf_rd t;
        sf_rd_init(&t, raw + 4, 16);
        sf_mct_item *it = &m->items[i];
        *it = (sf_mct_item){ .id = c.id, .x = c.x, .y = c.y, .show = c.show, .mean = c.mean, .exst = c.exst };
        it->kind = sf_rd_i32(&t);
        it->item = sf_rd_i32(&t);
        it->gold_min = sf_rd_i32(&t);
        it->gold_max = sf_rd_i32(&t);
    }

    int32_t nspawns = sf_rd_i32(&r);
    if (r.err || nspawns < 0 || nspawns > 10000) goto fail;
    m->spawns = calloc((size_t)nspawns + 1, sizeof *m->spawns);
    if (!m->spawns) goto fail;
    m->nspawns = (int)nspawns;
    for (int32_t i = 0; i < nspawns; i++) {
        m->spawns[i].id = sf_rd_i32(&r);
        m->spawns[i].x = sf_rd_i32(&r);
        m->spawns[i].y = sf_rd_i32(&r);
        m->spawns[i].dir = sf_rd_i32(&r);
    }

    for (int k = 0; k < 3; k++) m->tail[k] = sf_rd_i32(&r);
    if (r.err) goto fail;
    return (int)r.pos;

fail:
    sf_mct_free(m);
    return -1;
}

int sf_mct_load(sf_mct *m, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_mct_parse(m, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

int sf_mct_char_bodiless(const sf_mct_char *c) { return c->char_id < 0; }

int sf_mct_enemy_find(const sf_mct *m, int32_t id) {
    for (int i = 0; i < m->nenemies; i++)
        if (m->enemies[i].id == id) return i;
    return -1;
}

int sf_mct_obj_enemy(const sf_mct *m, const sf_mct_obj *o) {
    return o->linked_enemy < 0 ? -1 : sf_mct_enemy_find(m, o->linked_enemy);
}

void sf_mct_free(sf_mct *m) {
    free(m->obj_ids);
    free(m->npc_ids);
    free(m->enemy_ids);
    free(m->npc_tails);
    free(m->enemy_tails);
    free(m->objs);
    free(m->npcs);
    free(m->enemies);
    free(m->items);
    free(m->spawns);
    memset(m, 0, sizeof *m);
}

int sf_mct_npc_tail_get(const sf_mct *m, int npc, sf_mct_npc_tail *o) {
    if (!m || !m->npc_tails || npc < 0 || npc >= m->nnpcs) return 0;
    int32_t t[12];
    for (int k = 0; k < 12; k++) {
        const uint8_t *p = m->npc_tails[npc] + 4 * k;
        t[k] = (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
    }
    const sf_mct_char *c = &m->npcs[npc];
    o->cls = t[0]; o->t1 = t[1]; o->t2 = t[2]; o->t3 = t[3]; o->absolute = t[4] != 0;
    for (int k = 0; k < 4; k++) o->box[k] = t[5 + k] - (o->absolute ? (k & 1 ? c->y : c->x) : 0);
    o->t9 = t[9]; o->t10 = t[10]; o->balloon_y = t[11];
    return 1;
}
