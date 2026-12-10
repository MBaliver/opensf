#include "ssv.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"
#include "sbox.h"

enum {
    HEADER_LEN = SF_SSV_NAME_LEN + 4 * SF_SSV_NSTATS, /* 0x160 */
    MAX_LIST = 4096,
    MAX_ARRAY = 1 << 20,
    MAX_ITEM_DATA = 1 << 16,
};

static int rd_item(sf_rd *r, sf_ssv_item *it, int with_cell) {
    it->cat = sf_rd_i32(r);
    it->id = sf_rd_i32(r);
    it->identified = sf_rd_i32(r);
    it->gx = it->gy = -1;
    if (with_cell) {
        it->gx = sf_rd_i32(r);
        it->gy = sf_rd_i32(r);
    }
    it->data_len = sf_rd_i32(r);
    if (r->err || it->data_len < 0 || it->data_len > MAX_ITEM_DATA) { r->err = 1; return 0; }
    const uint8_t *src = sf_rd_take(r, it->data_len);
    if (!src) return 0;
    it->data = malloc((size_t)(it->data_len ? it->data_len : 1));
    if (!it->data) { r->err = 1; return 0; }
    memcpy(it->data, src, (size_t)it->data_len);
    return 1;
}

static int rd_list(sf_rd *r, sf_ssv_list *l) {
    int32_t n = sf_rd_i32(r);
    if (r->err || n < 0 || n > MAX_LIST) { r->err = 1; return 0; }
    l->items = calloc((size_t)(n ? n : 1), sizeof *l->items);
    if (!l->items) { r->err = 1; return 0; }
    for (int32_t i = 0; i < n; i++) {
        if (!rd_item(r, &l->items[i], 1)) return 0;
        l->count = (int)i + 1;
    }
    return 1;
}

static int32_t *rd_i32_array(sf_rd *r, int32_t n) {
    if (r->err || n < 0 || n > MAX_ARRAY) { r->err = 1; return NULL; }
    int32_t *a = malloc((size_t)(n ? n : 1) * sizeof *a);
    if (!a) { r->err = 1; return NULL; }
    for (int32_t i = 0; i < n; i++) a[i] = sf_rd_i32(r);
    return a;
}

static int parse_body(sf_ssv *out, const uint8_t *body, long len, const uint8_t *plain_header) {
    sf_rd r;
    sf_rd_init(&r, body, len);

    const uint8_t *hdr = sf_rd_take(&r, HEADER_LEN);
    if (!hdr) return -1;
    out->header_matches = memcmp(hdr, plain_header, HEADER_LEN) == 0;
    memcpy(out->name, hdr, SF_SSV_NAME_LEN);
    out->name[SF_SSV_NAME_LEN] = 0;
    {
        sf_rd hr;
        sf_rd_init(&hr, hdr + SF_SSV_NAME_LEN, 4 * SF_SSV_NSTATS);
        for (int i = 0; i < SF_SSV_NSTATS; i++) out->stats[i] = sf_rd_i32(&hr);
    }

    for (int i = 0; i < SF_SSV_NEQUIP; i++) {
        int32_t present = sf_rd_i32(&r);
        if (r.err) return -1;
        if (!present) continue;
        if (!rd_item(&r, &out->equip[i], 0)) return -1;
        out->has_equip[i] = 1;
    }
    for (int i = 0; i < 3; i++)
        if (!rd_list(&r, &out->lists[i])) return -1;

    for (int i = 0; i < 3; i++) {
        int32_t n = sf_rd_i32(&r);
        out->vars[i] = rd_i32_array(&r, n);
        if (r.err) return -1;
        out->nvars[i] = (int)n;
    }

    int32_t nsp = sf_rd_i32(&r);
    for (int i = 0; i < 3; i++) out->spells[i] = rd_i32_array(&r, nsp);
    if (r.err) return -1;
    out->nspells = (int)nsp;
    for (int i = 0; i < SF_SSV_NQUICK; i++) out->quick[i] = sf_rd_i32(&r);

    int32_t np = sf_rd_i32(&r);
    out->prof_level = rd_i32_array(&r, np);
    out->prof_exp = rd_i32_array(&r, np);
    if (r.err) return -1;
    out->nprofs = (int)np;

    out->mines = sf_rd_i32(&r);
    out->run = sf_rd_i32(&r);
    out->scenario_id = sf_rd_i32(&r);
    out->spawn_id = sf_rd_i32(&r);

    int32_t nst = sf_rd_i32(&r);
    if (r.err || nst < 0 || nst > MAX_LIST) return -1;
    out->store_vals = rd_i32_array(&r, nst);
    out->stores = calloc((size_t)(nst ? nst : 1), sizeof *out->stores);
    if (r.err || !out->stores) return -1;
    for (int32_t i = 0; i < nst; i++) {
        out->nstores = (int)i + 1;
        if (!rd_list(&r, &out->stores[i])) return -1;
    }
    for (int i = 0; i < SF_SSV_NSTORE_EXTRA; i++)
        if (!rd_list(&r, &out->extra[i])) return -1;
    out->weapon_set = sf_rd_i32(&r);
    for (int i = 0; i < SF_SSV_NSET_LOCK; i++) out->set_lock[i] = sf_rd_i32(&r);

    return r.err ? -1 : (int)r.pos;
}

int sf_ssv_parse(sf_ssv *out, const uint8_t *data, long len) {
    sf_rd r;
    memset(out, 0, sizeof *out);
    if (!data) return -1;
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "ShadowFlare0005", 16) != 0) return -1;
    const uint8_t *plain_header = sf_rd_take(&r, HEADER_LEN);
    int32_t body_len = sf_rd_i32(&r);
    const uint8_t *key = sf_rd_take(&r, 1);
    int32_t checksum = sf_rd_i32(&r);
    if (r.err || body_len < HEADER_LEN) return -1;
    const uint8_t *enc = sf_rd_take(&r, body_len);
    if (!enc) return -1;

    /* The writer XORs each byte with a random key, then stores the index of
     * the result in the substitution table. The checksum adds up the plain
     * bytes as signed chars. */
    uint8_t *body = malloc((size_t)body_len);
    if (!body) return -1;
    int32_t sum = 0;
    for (int32_t i = 0; i < body_len; i++) {
        body[i] = (uint8_t)(sf_sbox[enc[i]] ^ key[0]);
        sum += (int8_t)body[i];
    }
    int used = sum == checksum ? parse_body(out, body, body_len, plain_header) : -1;
    free(body);
    if (used != body_len) { /* the body must be consumed exactly */
        sf_ssv_free(out);
        return -1;
    }
    return (int)r.pos;
}

int sf_ssv_load(sf_ssv *out, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) { memset(out, 0, sizeof *out); return -1; }
    int rc = sf_ssv_parse(out, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

static void free_list(sf_ssv_list *l) {
    for (int i = 0; i < l->count; i++) free(l->items[i].data);
    free(l->items);
}

void sf_ssv_free(sf_ssv *s) {
    for (int i = 0; i < SF_SSV_NEQUIP; i++) free(s->equip[i].data);
    for (int i = 0; i < 3; i++) {
        free_list(&s->lists[i]);
        free(s->vars[i]);
        free(s->spells[i]);
    }
    free(s->prof_level);
    free(s->prof_exp);
    free(s->store_vals);
    for (int i = 0; i < s->nstores; i++) free_list(&s->stores[i]);
    free(s->stores);
    for (int i = 0; i < SF_SSV_NSTORE_EXTRA; i++) free_list(&s->extra[i]);
    memset(s, 0, sizeof *s);
}

int32_t sf_ssv_gold(const sf_ssv *s) {
    /* Gold sits in the backpack in piles of at most 10000. */
    int64_t total = 0;
    for (int i = 0; i < s->lists[0].count; i++) {
        const sf_ssv_item *it = &s->lists[0].items[i];
        if (it->cat == 4 && it->id == 0 && it->data_len == 4)
            total += (int32_t)((uint32_t)it->data[0] | (uint32_t)it->data[1] << 8 |
                               (uint32_t)it->data[2] << 16 | (uint32_t)it->data[3] << 24);
    }
    return total > INT32_MAX ? INT32_MAX : total < 0 ? 0 : (int32_t)total;
}
