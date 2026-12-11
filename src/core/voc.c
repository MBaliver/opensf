#include "voc.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

/* RKC_DSOUND_VOC::Read (0x100014d0). "VoiceData  V001" (exact) is the old layout: a count (0 is
 * accepted), then clips of name[256], the 18-byte format, a size and the data. Any other signature
 * that starts with "VoiceData  V" is read with its digits through atoi: below 3 there is no extra
 * word, from 3 on there is one (it must be >= 0), and the count must be > 0. A V002+ clip is a flags
 * word and name[256], then, when bit 0 is clear, a second name[256] (dropped), the format, a size
 * and the data; when bit 0 is set nothing follows and the clip shares the format and the samples of
 * the first other clip of the same name (case-insensitive), a missing source failing the load. */
static int voc_fail(sf_voc *v) {
    sf_voc_free(v);
    return -1;
}

static int voc_ieq(const char *a, const char *b) {
    for (;; a++, b++) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0;
        if (!x) return 1;
    }
}

int sf_voc_parse(sf_voc *v, const uint8_t *data, long len) {
    sf_rd r;
    memset(v, 0, sizeof *v);
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "VoiceData  V", 12) != 0) return -1;
    char digits[4] = { (char)magic[12], (char)magic[13], (char)magic[14], 0 };
    /* byte 15 is forced to 0 before the strcmp against "VoiceData  V001" */
    int old = memcmp(magic, "VoiceData  V001", 15) == 0;
    v->version = old ? 1 : atoi(digits);

    int32_t count = sf_rd_i32(&r);
    if (r.err) return -1;
    if (!old) {
        if (count <= 0) return -1;
        if (v->version >= 3) {
            v->extra = sf_rd_i32(&r);
            if (r.err || v->extra < 0) return -1;
        }
    } else if (count < 0) {
        return -1;
    }
    /* every clip takes at least 4 + 256 + 18 + 4 bytes (an alias 4 + 256) */
    if ((int64_t)count * 260 > len) return -1;

    v->clips = calloc((size_t)count + 1, sizeof *v->clips);
    if (!v->clips) return -1;

    int32_t *alias = calloc((size_t)count + 1, sizeof *alias);
    if (!alias) return voc_fail(v);
    for (int32_t i = 0; i < count; i++) {
        sf_voc_clip *c = &v->clips[i];
        v->count = (int)i + 1;
        c->flags = old ? 0 : sf_rd_i32(&r);

        const uint8_t *name = sf_rd_take(&r, 256);
        if (!name) { free(alias); return voc_fail(v); }
        size_t n = 0;
        while (n < sizeof c->name - 1 && n < 256 && name[n]) {
            c->name[n] = (char)name[n];
            n++;
        }
        c->name[n] = 0;
        if (c->flags & 1 && !old) { alias[i] = 1; continue; }
        if (!old && !sf_rd_take(&r, 256)) { free(alias); return voc_fail(v); }

        c->format_tag = (uint16_t)sf_rd_i16(&r);
        c->channels = (uint16_t)sf_rd_i16(&r);
        c->sample_rate = (uint32_t)sf_rd_i32(&r);
        (void)sf_rd_i32(&r); /* nAvgBytesPerSec */
        (void)sf_rd_i16(&r); /* nBlockAlign */
        c->bits = (uint16_t)sf_rd_i16(&r);
        (void)sf_rd_i16(&r); /* cbSize */

        uint32_t sz = (uint32_t)sf_rd_i32(&r);
        if (r.err) { free(alias); return voc_fail(v); }
        const uint8_t *payload = sf_rd_take(&r, (long)sz);
        if (!payload) { free(alias); return voc_fail(v); }

        c->pcm = malloc(sz ? sz : 1);
        if (!c->pcm) { free(alias); return voc_fail(v); }
        if (sz) memcpy(c->pcm, payload, sz);
        c->size = sz;
    }

    for (int32_t i = 0; i < count; i++) {
        if (!alias[i]) continue;
        int32_t src = -1;
        for (int32_t k = 0; k < count && src < 0; k++)
            if (k != i && voc_ieq(v->clips[k].name, v->clips[i].name)) src = k;
        if (src < 0) { free(alias); return voc_fail(v); }
        sf_voc_clip *c = &v->clips[i], *o = &v->clips[src];
        c->format_tag = o->format_tag;
        c->channels = o->channels;
        c->sample_rate = o->sample_rate;
        c->bits = o->bits;
        c->size = o->size;
        c->pcm = malloc(o->size ? o->size : 1);
        if (!c->pcm) { free(alias); return voc_fail(v); }
        if (o->size) memcpy(c->pcm, o->pcm, o->size);
    }
    free(alias);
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
