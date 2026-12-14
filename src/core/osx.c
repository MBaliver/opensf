#include "osx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

static const uint8_t MAGIC[4] = { 'O', 'S', 'X', 0x1a };
enum { MAX_ENTRIES = 1 << 16, MAX_DATA = 1 << 20 };

uint32_t sf_osx_hash(const void *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 16777619u;
    return h;
}

int sf_osx_path(char *out, size_t n, const char *ssv_path) {
    const char *dot = strrchr(ssv_path, '.'), *sep = strrchr(ssv_path, '/');
    const char *bs = strrchr(ssv_path, '\\');
    if (bs > sep) sep = bs;
    size_t stem = dot && dot > (sep ? sep : ssv_path) ? (size_t)(dot - ssv_path) : strlen(ssv_path);
    int w = snprintf(out, n, "%.*s.osx", (int)stem, ssv_path);
    return w < 0 || (size_t)w >= n ? -1 : 0;
}

void sf_osx_free(sf_osx *o) {
    for (int i = 0; i < o->n; i++) free(o->e[i].data);
    free(o->e);
    memset(o, 0, sizeof *o);
}

int sf_osx_put(sf_osx *o, uint32_t tag, int32_t list, int32_t gx, int32_t gy, int32_t cat, int32_t id,
               const void *data, uint32_t len) {
    sf_osx_entry *e = realloc(o->e, (size_t)(o->n + 1) * sizeof *e);
    if (!e) return -1;
    o->e = e;
    uint8_t *d = malloc(len ? len : 1);
    if (!d) return -1;
    if (len) memcpy(d, data, len);
    o->e[o->n++] = (sf_osx_entry){ tag, list, gx, gy, cat, id, len, d };
    return 0;
}

static void drop(sf_osx *o, int i) {
    free(o->e[i].data);
    memmove(&o->e[i], &o->e[i + 1], (size_t)(o->n - i - 1) * sizeof *o->e);
    o->n--;
}

void sf_osx_remove_tag(sf_osx *o, uint32_t tag) {
    for (int i = o->n - 1; i >= 0; i--)
        if (o->e[i].tag == tag) drop(o, i);
}

int sf_osx_load(sf_osx *o, const char *path) {
    memset(o, 0, sizeof *o);
    long len;
    uint8_t *buf = sf_read_file(path, &len);
    if (!buf) {
        FILE *f = fopen(path, "rb"); /* there but unreadable is not "no file" */
        if (!f) return 1;
        fclose(f);
        fprintf(stderr, "osx: cannot read %s\n", path);
        return -1;
    }
    sf_rd r;
    sf_rd_init(&r, buf, len - 4);
    const uint8_t *magic = len >= 20 ? sf_rd_take(&r, 4) : NULL;
    int ok = magic && !memcmp(magic, MAGIC, 4) && sf_rd_i32(&r) == SF_OSX_VERSION;
    if (ok) {
        sf_rd tail;
        sf_rd_init(&tail, buf + len - 4, 4);
        ok = (uint32_t)sf_rd_i32(&tail) == sf_osx_hash(buf, (size_t)(len - 4));
    }
    o->ssv_hash = (uint32_t)sf_rd_i32(&r);
    int32_t n = sf_rd_i32(&r);
    if (n < 0 || n > MAX_ENTRIES) ok = 0;
    for (int32_t i = 0; ok && i < n; i++) {
        int32_t v[6], dl;
        for (int k = 0; k < 6; k++) v[k] = sf_rd_i32(&r);
        dl = sf_rd_i32(&r);
        const uint8_t *d = dl >= 0 && dl <= MAX_DATA ? sf_rd_take(&r, dl) : NULL;
        if (r.err || !d || sf_osx_put(o, (uint32_t)v[0], v[1], v[2], v[3], v[4], v[5], d, (uint32_t)dl)) ok = 0;
    }
    if (ok && (r.err || r.pos != r.len)) ok = 0;
    free(buf);
    if (!ok) {
        fprintf(stderr, "osx: %s is corrupt, ignored\n", path);
        sf_osx_free(o);
        return -1;
    }
    return 0;
}

/* Does list `l` of the save hold a record of cat/id at gx, gy? (two records may share a cell) */
static int holds(const sf_ssv *s, const sf_osx_entry *e) {
    if (e->list == SF_OSX_EQUIP)
        return e->gx >= 0 && e->gx < SF_SSV_NEQUIP && s->has_equip[e->gx] &&
               s->equip[e->gx].cat == e->cat && s->equip[e->gx].id == e->id;
    const sf_ssv_list *l = NULL;
    if (e->list >= SF_OSX_BAG && e->list <= SF_OSX_WAREHOUSE) l = &s->lists[e->list - SF_OSX_BAG];
    else if (e->list >= SF_OSX_STORE0 && e->list < SF_OSX_EXTRA0 && e->list - SF_OSX_STORE0 < s->nstores && s->stores)
        l = &s->stores[e->list - SF_OSX_STORE0];
    else if (e->list >= SF_OSX_EXTRA0 && e->list < SF_OSX_NLISTS) l = &s->extra[e->list - SF_OSX_EXTRA0];
    for (int i = 0; l && i < l->count; i++) {
        const sf_ssv_item *it = &l->items[i];
        if (it->gx == e->gx && it->gy == e->gy && it->cat == e->cat && it->id == e->id) return 1;
    }
    return 0;
}

int sf_osx_check(sf_osx *o, const sf_ssv *s, uint32_t ssv_hash) {
    if (o->n == 0 || o->ssv_hash == ssv_hash) return 0;
    fprintf(stderr, "osx: the save was written without its sidecar since; checking %d entries\n", o->n);
    int dropped = 0;
    o->rewritten = 1;
    for (int i = o->n - 1; i >= 0; i--) {
        const sf_osx_entry *e = &o->e[i];
        if (e->list == SF_OSX_FREE || holds(s, e)) continue;
        fprintf(stderr, "osx: dropped %.4s of item %d/%d at list %d cell %d,%d: no longer in the save\n",
                (const char *)&e->tag, (int)e->cat, (int)e->id, (int)e->list, (int)e->gx, (int)e->gy);
        drop(o, i);
        dropped++;
    }
    o->ssv_hash = ssv_hash;
    return dropped;
}

int sf_osx_load_for(sf_osx *o, const char *ssv_path, const sf_ssv *s) {
    char path[4096];
    memset(o, 0, sizeof *o);
    if (sf_osx_path(path, sizeof path, ssv_path) || sf_osx_load(o, path) != 0) return 0;
    long len;
    uint8_t *ssv = sf_read_file(ssv_path, &len);
    uint32_t h = ssv ? sf_osx_hash(ssv, (size_t)len) : 0;
    free(ssv);
    return sf_osx_check(o, s, h);
}

static void wr32(uint8_t **p, uint32_t v) {
    for (int k = 0; k < 4; k++) *(*p)++ = (uint8_t)(v >> (8 * k));
}

int sf_osx_save(const sf_osx *o, const char *path) {
    size_t len = 16 + 4;
    for (int i = 0; i < o->n; i++) len += 28 + o->e[i].len;
    uint8_t *buf = malloc(len), *p = buf;
    if (!buf) return -1;
    memcpy(p, MAGIC, 4);
    p += 4;
    wr32(&p, SF_OSX_VERSION);
    wr32(&p, o->ssv_hash);
    wr32(&p, (uint32_t)o->n);
    for (int i = 0; i < o->n; i++) {
        const sf_osx_entry *e = &o->e[i];
        wr32(&p, e->tag);
        wr32(&p, (uint32_t)e->list); wr32(&p, (uint32_t)e->gx); wr32(&p, (uint32_t)e->gy);
        wr32(&p, (uint32_t)e->cat); wr32(&p, (uint32_t)e->id);
        wr32(&p, e->len);
        memcpy(p, e->data, e->len);
        p += e->len;
    }
    wr32(&p, sf_osx_hash(buf, len - 4));

    char tmp[4096];
    int ok = snprintf(tmp, sizeof tmp, "%s.tmp", path) < (int)sizeof tmp;
    FILE *f = ok ? fopen(tmp, "wb") : NULL;
    ok = f && fwrite(buf, 1, len, f) == len;
    if (f && fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, path) != 0) {
        remove(path); /* rename() does not replace an existing file on every platform */
        ok = rename(tmp, path) == 0;
    }
    if (f && !ok) remove(tmp);
    free(buf);
    return ok ? 0 : -1;
}

int sf_osx_save_for(const sf_osx *o, const char *ssv_path) {
    char path[4096];
    if (sf_osx_path(path, sizeof path, ssv_path)) return -1;
    if (o->n == 0) {
        FILE *f = fopen(path, "rb");
        if (!f) return 0;
        fclose(f);
        return remove(path) == 0 ? 0 : -1;
    }
    long len;
    uint8_t *ssv = sf_read_file(ssv_path, &len);
    if (!ssv) return -1;
    sf_osx c = *o;
    c.ssv_hash = sf_osx_hash(ssv, (size_t)len);
    free(ssv);
    return sf_osx_save(&c, path);
}
