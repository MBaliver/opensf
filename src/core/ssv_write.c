#include "ssv_write.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crt_rand.h"
#include "sbox.h"

enum {
    MAGIC_LEN = 16,
    HEADER_LEN = SF_SSV_NAME_LEN + 4 * SF_SSV_NSTATS, /* 0x160 */
    PREFIX_LEN = MAGIC_LEN + HEADER_LEN + 4 + 1 + 4,  /* everything before the body */
    MAX_BODY = 1 << 28,
};

static const char magic[MAGIC_LEN] = "ShadowFlare0005";

/* Growable little-endian output buffer; `err` latches on the first failure. */
typedef struct {
    uint8_t *p;
    long len, cap;
    int err;
} wbuf;

static uint8_t *wb_reserve(wbuf *w, long n) {
    if (w->err || n < 0 || n > MAX_BODY - w->len) { w->err = 1; return NULL; }
    if (w->len + n > w->cap) {
        long cap = w->cap ? w->cap : 4096;
        while (cap < w->len + n) cap *= 2;
        uint8_t *q = realloc(w->p, (size_t)cap);
        if (!q) { w->err = 1; return NULL; }
        w->p = q;
        w->cap = cap;
    }
    uint8_t *at = w->p + w->len;
    w->len += n;
    return at;
}

static void put_i32(uint8_t *q, int32_t v) {
    uint32_t u = (uint32_t)v;
    q[0] = (uint8_t)u;
    q[1] = (uint8_t)(u >> 8);
    q[2] = (uint8_t)(u >> 16);
    q[3] = (uint8_t)(u >> 24);
}

static int32_t get_i32(const uint8_t *q) {
    return (int32_t)((uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24);
}

static void wb_i32(wbuf *w, int32_t v) {
    uint8_t *q = wb_reserve(w, 4);
    if (q) put_i32(q, v);
}

static void wb_bytes(wbuf *w, const void *src, long n) {
    if (n > 0 && !src) { w->err = 1; return; }
    uint8_t *q = wb_reserve(w, n);
    if (q && n > 0) memcpy(q, src, (size_t)n);
}

static void wb_i32_array(wbuf *w, const int32_t *a, int n) {
    if (n < 0 || (n > 0 && !a)) { w->err = 1; return; }
    for (int i = 0; i < n && !w->err; i++) wb_i32(w, a[i]);
}

static void wb_item(wbuf *w, const sf_ssv_item *it, int with_cell) {
    wb_i32(w, it->cat);
    wb_i32(w, it->id);
    wb_i32(w, it->identified);
    if (with_cell) {
        wb_i32(w, it->gx);
        wb_i32(w, it->gy);
    }
    if (it->data_len < 0) { w->err = 1; return; }
    wb_i32(w, it->data_len);
    wb_bytes(w, it->data, it->data_len);
}

static void wb_list(wbuf *w, const sf_ssv_list *l) {
    if (l->count < 0 || (l->count > 0 && !l->items)) { w->err = 1; return; }
    wb_i32(w, (int32_t)l->count);
    for (int i = 0; i < l->count && !w->err; i++) wb_item(w, &l->items[i], 1);
}

static void wb_header(wbuf *w, const sf_ssv *s) {
    uint8_t *q = wb_reserve(w, HEADER_LEN);
    if (!q) return;
    memcpy(q, s->name, SF_SSV_NAME_LEN);
    for (int i = 0; i < SF_SSV_NSTATS; i++) put_i32(q + SF_SSV_NAME_LEN + 4 * i, s->stats[i]);
}

int sf_ssv_body(const sf_ssv *s, uint8_t **out, long *out_len) {
    if (out) *out = NULL;
    if (out_len) *out_len = 0;
    if (!s || !out || !out_len) return -1;
    if (s->nspells != SF_SSV_WRITE_NSPELLS || s->nstores != SF_SSV_WRITE_NSTORES) return -1;
    if (s->nprofs < 0 || (s->nprofs > 0 && (!s->prof_level || !s->prof_exp))) return -1;
    if (!s->stores) return -1;

    wbuf w = {0};
    wb_header(&w, s);

    for (int i = 0; i < SF_SSV_NEQUIP; i++) {
        wb_i32(&w, s->has_equip[i] ? 1 : 0);
        if (s->has_equip[i]) wb_item(&w, &s->equip[i], 0);
    }
    for (int i = 0; i < 3; i++) wb_list(&w, &s->lists[i]);

    for (int i = 0; i < 3; i++) {
        wb_i32(&w, (int32_t)s->nvars[i]);
        wb_i32_array(&w, s->vars[i], s->nvars[i]);
    }

    wb_i32(&w, (int32_t)s->nspells);
    for (int i = 0; i < 3; i++) wb_i32_array(&w, s->spells[i], s->nspells);
    for (int i = 0; i < SF_SSV_NQUICK; i++) wb_i32(&w, s->quick[i]);

    /* The header holds the live values of the current profession; the engine
     * copies them into the per-profession arrays right before writing. */
    int32_t cur = s->stats[SF_SSV_PROFESSION];
    wb_i32(&w, (int32_t)s->nprofs);
    for (int i = 0; i < s->nprofs; i++)
        wb_i32(&w, i == cur ? s->stats[SF_SSV_PROF_LEVEL] : s->prof_level[i]);
    for (int i = 0; i < s->nprofs; i++)
        wb_i32(&w, i == cur ? s->stats[SF_SSV_PROF_EXP] : s->prof_exp[i]);

    wb_i32(&w, s->mines);
    wb_i32(&w, s->run);
    wb_i32(&w, s->scenario_id);
    wb_i32(&w, s->spawn_id);

    wb_i32(&w, (int32_t)s->nstores);
    wb_i32_array(&w, s->store_vals, s->nstores);
    for (int i = 0; i < s->nstores && !w.err; i++) wb_list(&w, &s->stores[i]);
    for (int i = 0; i < SF_SSV_NSTORE_EXTRA; i++) wb_list(&w, &s->extra[i]);
    wb_i32(&w, s->weapon_set);
    for (int i = 0; i < SF_SSV_NSET_LOCK; i++) wb_i32(&w, s->set_lock[i]);

    if (w.err) { free(w.p); return -1; }
    *out = w.p;
    *out_len = w.len;
    return 0;
}

int sf_ssv_serialize_key(const sf_ssv *s, int key, uint8_t **out, long *out_len) {
    if (out) *out = NULL;
    if (out_len) *out_len = 0;
    if (!out || !out_len) return -1;
    if (key == SF_SSV_KEY_RANDOM) key = sf_crt_rand() & 0xff;
    if (key < 0 || key > 0xff) return -1;

    uint8_t *body;
    long body_len;
    if (sf_ssv_body(s, &body, &body_len) != 0) return -1;
    if (body_len > INT32_MAX - PREFIX_LEN) { free(body); return -1; }

    uint8_t *file = malloc((size_t)(PREFIX_LEN + body_len));
    if (!file) { free(body); return -1; }

    /* stored = index of (plain ^ key) in the substitution table. */
    uint8_t inverse[256];
    for (int i = 0; i < 256; i++) inverse[sf_sbox[i]] = (uint8_t)i;

    uint8_t *q = file;
    memcpy(q, magic, MAGIC_LEN);
    q += MAGIC_LEN;
    memcpy(q, body, HEADER_LEN); /* the clear header is the body's first 0x160 bytes */
    q += HEADER_LEN;
    put_i32(q, (int32_t)body_len);
    q += 4;
    *q++ = (uint8_t)key;

    uint32_t sum = 0; /* wraps like the engine's 32-bit counter */
    for (long i = 0; i < body_len; i++) {
        sum = sum + (uint32_t)(int32_t)(int8_t)body[i];
        q[4 + i] = inverse[body[i] ^ (uint8_t)key];
    }
    put_i32(q, (int32_t)sum);

    free(body);
    *out = file;
    *out_len = PREFIX_LEN + body_len;
    return 0;
}

int sf_ssv_serialize(const sf_ssv *s, uint8_t **out, long *out_len) {
    return sf_ssv_serialize_key(s, SF_SSV_KEY_RANDOM, out, out_len);
}

int sf_ssv_save(const sf_ssv *s, const char *path) {
    if (!path) return -1;
    uint8_t *file;
    long len;
    if (sf_ssv_serialize(s, &file, &len) != 0) return -1;

    static const char suffix[] = ".tmp";
    size_t plen = strlen(path);
    char *tmp = malloc(plen + sizeof suffix);
    if (!tmp) { free(file); return -1; }
    memcpy(tmp, path, plen);
    memcpy(tmp + plen, suffix, sizeof suffix);

    int ok = 0;
    FILE *f = fopen(tmp, "wb");
    if (f) {
        ok = fwrite(file, 1, (size_t)len, f) == (size_t)len;
        if (fclose(f) != 0) ok = 0;
        if (ok && rename(tmp, path) != 0) {
            /* rename() does not replace an existing file on every platform */
            remove(path);
            ok = rename(tmp, path) == 0;
        }
        if (!ok) remove(tmp);
    }
    free(tmp);
    free(file);
    return ok ? 0 : -1;
}

int sf_ssv_decode_body(const uint8_t *data, long len, uint8_t **body, long *body_len, int *key) {
    if (body) *body = NULL;
    if (body_len) *body_len = 0;
    if (key) *key = 0;
    if (!data || len < PREFIX_LEN || memcmp(data, magic, MAGIC_LEN) != 0) return -1;

    const uint8_t *q = data + MAGIC_LEN + HEADER_LEN;
    int32_t n = get_i32(q);
    uint8_t k = q[4];
    int32_t checksum = get_i32(q + 5);
    if (n < HEADER_LEN || n > len - PREFIX_LEN) return -1;

    const uint8_t *enc = data + PREFIX_LEN;
    uint8_t *plain = malloc((size_t)n);
    if (!plain) return -1;
    uint32_t sum = 0;
    for (int32_t i = 0; i < n; i++) {
        plain[i] = (uint8_t)(sf_sbox[enc[i]] ^ k);
        sum = sum + (uint32_t)(int32_t)(int8_t)plain[i];
    }
    if ((int32_t)sum != checksum) { free(plain); return -1; }

    if (key) *key = k;
    if (body_len) *body_len = n;
    if (body) *body = plain;
    else free(plain);
    return 0;
}

int sf_ssv_new(sf_ssv *s, const char *name) {
    enum { NQUEST = 48, NWARP = 51, NSAVE = 1000, NPROF = 6 };
    static const int nvars[3] = { NQUEST, NWARP, NSAVE };
    int ok = 1;

    memset(s, 0, sizeof *s);
    snprintf(s->name, sizeof s->name, "%s", name);
    for (int i = 0; i < 3; i++) {
        s->nvars[i] = nvars[i];
        ok &= (s->vars[i] = calloc((size_t)nvars[i], sizeof *s->vars[i])) != NULL;
        ok &= (s->spells[i] = calloc(SF_SSV_WRITE_NSPELLS, sizeof *s->spells[i])) != NULL;
    }
    s->nspells = SF_SSV_WRITE_NSPELLS;
    for (int i = 0; i < SF_SSV_NQUICK; i++) s->quick[i] = -1;
    s->nprofs = NPROF;
    ok &= (s->prof_level = calloc(NPROF, sizeof *s->prof_level)) != NULL;
    ok &= (s->prof_exp = calloc(NPROF, sizeof *s->prof_exp)) != NULL;
    ok &= (s->store_vals = calloc(SF_SSV_WRITE_NSTORES, sizeof *s->store_vals)) != NULL;
    ok &= (s->stores = calloc(SF_SSV_WRITE_NSTORES, sizeof *s->stores)) != NULL;
    if (!ok) {
        sf_ssv_free(s);
        return -1;
    }
    s->nstores = SF_SSV_WRITE_NSTORES;
    for (int i = 0; i < NPROF; i++) s->prof_level[i] = 1;
    /* A new character carries 5 mines and walks (the engine's run flag
     * starts at 0); set I in use, no locks. */
    s->mines = 5;
    s->run = 0;
    return 0;
}
