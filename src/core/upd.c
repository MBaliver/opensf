#include "upd.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "lz.h"
#include "rd.h"

static int row_stride(int bpp, int w) {
    int bytes;
    if (bpp == 1) bytes = (w + 7) / 8;
    else if (bpp == 4) bytes = (w + 1) / 2;
    else bytes = w;
    return (bytes + 3) & ~3;
}

static int read_part(sf_rd *r, sf_part *p, int shadow) {
    int32_t bpp = sf_rd_i32(r);
    p->w = sf_rd_i32(r);
    p->h = sf_rd_i32(r);
    int32_t packed = sf_rd_i32(r);
    if (r->err || p->w < 0 || p->h < 0) return -1;
    p->bpp = shadow ? 1 : (bpp == 4 ? 4 : 8);
    p->stride = row_stride(p->bpp, p->w);
    long size = (long)p->stride * p->h;
    p->pixels = NULL;
    if (size == 0) return 0;

    p->pixels = malloc((size_t)size);
    if (!p->pixels) return -1;
    if (!packed)
        return sf_rd_bytes(r, p->pixels, size) ? 0 : -1;

    const uint8_t *hdr = sf_rd_take(r, SF_LZ_HEADER_SIZE);
    uint32_t out_size, in_size;
    if (!hdr || !sf_lz_header(hdr, SF_LZ_HEADER_SIZE, &out_size, &in_size)) return -1;
    const uint8_t *src = sf_rd_take(r, (long)in_size);
    if (!src) return -1;
    memset(p->pixels, 0, (size_t)size);
    return sf_lz_decode(src, in_size, p->pixels, (size_t)size) < 0 ? -1 : 0;
}

int sf_upd_parse(sf_upd *u, const uint8_t *data, long len) {
    sf_rd r;
    memset(u, 0, sizeof *u);
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic) return -1;
    if (!memcmp(magic, "UnitePatData", 12)) u->kind = SF_UPD_UNITE;
    else if (!memcmp(magic, "NJudgeUniPat", 12)) u->kind = SF_UPD_JUDGE;
    else if (!memcmp(magic, "ShadowLowPat", 12)) u->kind = SF_UPD_SHADOW;
    else return -1;
    u->version = (magic[12] - '0') * 100 + (magic[13] - '0') * 10 + (magic[14] - '0');
    if (u->version < 0 || u->version > 3) return -1;

    u->nparts = sf_rd_i32(&r);
    if (r.err || u->nparts < 0) goto fail;
    if (u->version > 2) sf_rd_i32(&r); /* total pixel bytes, a sizing hint */
    u->parts = calloc((size_t)u->nparts + 1, sizeof *u->parts);
    for (int i = 0; i < u->nparts; i++)
        if (read_part(&r, &u->parts[i], u->kind == SF_UPD_SHADOW)) goto fail;

    u->npatterns = sf_rd_i32(&r);
    if (r.err || u->npatterns < 0) goto fail;
    if (u->version > 2) sf_rd_i32(&r); /* total entries, a sizing hint */
    u->patterns = calloc((size_t)u->npatterns + 1, sizeof *u->patterns);
    for (int i = 0; i < u->npatterns; i++) {
        sf_pattern *pt = &u->patterns[i];
        pt->nentries = sf_rd_i32(&r);
        if (r.err || pt->nentries < 0) goto fail;
        for (int k = 0; k < 4; k++) pt->rect[k] = sf_rd_i32(&r);
        if (u->kind == SF_UPD_UNITE) {
            pt->unite = malloc(0xA8);
            if (!sf_rd_bytes(&r, pt->unite, 0xA8)) goto fail;
        }
        pt->palette = u->version > 0 ? sf_rd_i32(&r) : -1; /* the constructor leaves -1: a version 0 file has no default palette */
        pt->entries = calloc((size_t)pt->nentries + 1, sizeof *pt->entries);
        for (int k = 0; k < pt->nentries; k++) {
            sf_entry *e = &pt->entries[k];
            e->a = sf_rd_i32(&r);
            e->part = sf_rd_i32(&r);
            if (e->part < 0 || e->part >= u->nparts) e->part = -1;
            e->x = sf_rd_i32(&r);
            e->y = sf_rd_i32(&r);
            e->b = sf_rd_i32(&r); /* palette offset */
            e->c = sf_rd_i32(&r); /* x scale per mille */
            e->d = sf_rd_i32(&r); /* y scale per mille */
        }
        if (r.err) goto fail;
    }

    u->npalettes = sf_rd_i32(&r);
    if (r.err || u->npalettes < 0) goto fail;
    u->palettes = calloc((size_t)u->npalettes + 1, sizeof *u->palettes);
    for (int i = 0; i < u->npalettes; i++) {
        for (int c = 0; c < 256; c++) {
            const uint8_t *q = sf_rd_take(&r, 4);
            if (!q) goto fail;
            u->palettes[i][c][0] = q[0];
            u->palettes[i][c][1] = q[1];
            u->palettes[i][c][2] = q[2];
            u->palettes[i][c][3] = 255;
        }
    }

    /* Optional trailer: one length-prefixed name per pattern. */
    if (u->version > 1 && r.pos + 4 <= r.len) {
        for (int i = 0; i < u->npatterns; i++) {
            int32_t n = sf_rd_i32(&r);
            if (r.err || n < 0) break;
            const uint8_t *s = sf_rd_take(&r, n);
            if (!s) break;
            u->patterns[i].name = malloc((size_t)n + 1);
            memcpy(u->patterns[i].name, s, (size_t)n);
            u->patterns[i].name[n] = 0;
        }
    }
    return 0;

fail:
    sf_upd_free(u);
    return -1;
}

int sf_upd_load(sf_upd *u, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_upd_parse(u, data, len);
    free(data);
    return rc;
}

void sf_upd_free(sf_upd *u) {
    if (u->parts)
        for (int i = 0; i < u->nparts; i++) free(u->parts[i].pixels);
    if (u->patterns)
        for (int i = 0; i < u->npatterns; i++) {
            free(u->patterns[i].entries);
            free(u->patterns[i].unite);
            free(u->patterns[i].name);
        }
    free(u->parts);
    free(u->patterns);
    free(u->palettes);
    memset(u, 0, sizeof *u);
}

int sf_part_pixel(const sf_part *p, int x, int y) {
    if (!p->pixels || x < 0 || y < 0 || x >= p->w || y >= p->h) return 0;
    /* rows are stored bottom-up, like a Windows DIB */
    const uint8_t *row = p->pixels + (long)(p->h - 1 - y) * p->stride;
    switch (p->bpp) {
    case 1: return (row[x >> 3] >> (7 - (x & 7))) & 1;
    case 4: return (x & 1) ? row[x >> 1] & 0x0F : row[x >> 1] >> 4;
    default: return row[x];
    }
}
