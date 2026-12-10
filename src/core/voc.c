#include "voc.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

int sf_voc_parse(sf_voc *v, const uint8_t *data, long len) {
    sf_rd r;
    memset(v, 0, sizeof *v);
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "VoiceData  V", 12) != 0) return -1;
    int ver = 0;
    for (int i = 12; i < 15; i++) {
        if (magic[i] < '0' || magic[i] > '9') return -1;
        ver = ver * 10 + (magic[i] - '0');
    }
    v->version = ver;

    int32_t count = sf_rd_i32(&r);
    v->extra = sf_rd_i32(&r);
    if (r.err || count < 0 || count > 10000) return -1;

    v->clips = calloc((size_t)count + 1, sizeof *v->clips);
    if (!v->clips) return -1;

    for (int32_t i = 0; i < count; i++) {
        sf_voc_clip *c = &v->clips[i];
        c->flags = sf_rd_i32(&r);

        const uint8_t *name = sf_rd_take(&r, 512);
        if (!name) { sf_voc_free(v); return -1; }
        size_t n = 0;
        while (n < sizeof c->name - 1 && n < 512 && name[n]) {
            c->name[n] = (char)name[n];
            n++;
        }
        c->name[n] = 0;

        c->format_tag = (uint16_t)sf_rd_i16(&r);
        c->channels = (uint16_t)sf_rd_i16(&r);
        c->sample_rate = (uint32_t)sf_rd_i32(&r);
        (void)sf_rd_i32(&r); /* nAvgBytesPerSec */
        (void)sf_rd_i16(&r); /* nBlockAlign */
        c->bits = (uint16_t)sf_rd_i16(&r);
        (void)sf_rd_i16(&r); /* cbSize */

        uint32_t sz = (uint32_t)sf_rd_i32(&r);
        if (r.err) { sf_voc_free(v); return -1; }
        const uint8_t *payload = sf_rd_take(&r, (long)sz);
        if (!payload) { sf_voc_free(v); return -1; }

        c->pcm = malloc(sz ? sz : 1);
        if (!c->pcm) { sf_voc_free(v); return -1; }
        if (sz) memcpy(c->pcm, payload, sz);
        c->size = sz;
        v->count = (int)i + 1;
    }

    return (int)r.pos;
}

int sf_voc_load(sf_voc *v, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_voc_parse(v, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

void sf_voc_free(sf_voc *v) {
    for (int i = 0; i < v->count; i++)
        free(v->clips[i].pcm);
    free(v->clips);
    memset(v, 0, sizeof *v);
}
