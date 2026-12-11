#include "tbd.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "fs.h"
#include "lz.h"
#include "rd.h"

static uint8_t *decode_tbd_payload(const uint8_t *data, long len, uint32_t compressed,
                                   uint32_t *out_sz, long *used_out) {
    sf_rd r;
    sf_rd_init(&r, data, len);
    if (!sf_rd_take(&r, 20)) return NULL;

    uint32_t sz = 0;
    uint8_t *dec = NULL;
    if (compressed == 0) {
        sz = (uint32_t)sf_rd_i32(&r);
        if (r.err || sz > 64u * 1024u * 1024u) return NULL;
        const uint8_t *raw = sf_rd_take(&r, (long)sz);
        if (!raw) return NULL;
        dec = malloc(sz ? sz : 1);
        if (!dec) return NULL;
        if (sz) memcpy(dec, raw, sz);
    } else {
        const uint8_t *lzh = sf_rd_take(&r, SF_LZ_HEADER_SIZE);
        uint32_t pack_sz = 0;
        if (!lzh || !sf_lz_header(lzh, SF_LZ_HEADER_SIZE, &sz, &pack_sz)) return NULL;
        if (sz > 64u * 1024u * 1024u || pack_sz > 64u * 1024u * 1024u) return NULL;
        const uint8_t *packed = sf_rd_take(&r, (long)pack_sz);
        if (!packed) return NULL;
        dec = malloc(sz ? sz : 1);
        if (!dec) return NULL;
        long got = sf_lz_decode(packed, pack_sz, dec, sz);
        if (got != (long)sz) { free(dec); return NULL; }
    }

    *out_sz = sz;
    *used_out = r.pos;
    return dec;
}

int sf_tbd_parse(sf_tbd *out, const uint8_t *data, long len) {
    memset(out, 0, sizeof *out);
    if (!data || len < 24 || strncasecmp((const char *)data, "TABLE DATA V", 12) != 0) return -1;

    sf_rd hr;
    sf_rd_init(&hr, data + 16, len - 16);
    uint32_t compressed = (uint32_t)sf_rd_i32(&hr);
    if (hr.err) return -1;

    uint32_t dec_sz = 0;
    long file_used = 0;
    uint8_t *dec = decode_tbd_payload(data, len, compressed, &dec_sz, &file_used);
    if (!dec) return -1;

    /* ReadBinaryFile (0x10001a40) reads with no checks: no cap on counts or sizes, bytes after the
     * last table are ignored, and a stream that ends early leaves the tables read so far (the list
     * was released first and the exe ignores the result). Here a table whose data runs past the end
     * of the stream is dropped and the load stops there. */
    sf_rd r;
    sf_rd_init(&r, dec, (long)dec_sz);
    int32_t nt = sf_rd_i32(&r);
    if (r.err || nt < 0) { free(dec); return -1; }
    if (nt > (long)dec_sz / 12 + 1) nt = (int32_t)(dec_sz / 12 + 1);

    out->tables = calloc((size_t)nt + 1, sizeof *out->tables);
    if (!out->tables) { free(dec); return -1; }

    for (int32_t i = 0; i < nt; i++) {
        sf_tbd_table *t = &out->tables[i];
        t->table_no = sf_rd_i32(&r);
        t->rows = sf_rd_i32(&r);
        t->cols = sf_rd_i32(&r);
        if (r.err || t->rows < 0 || t->cols < 0) break;
        int64_t ncells64 = (int64_t)t->rows * (int64_t)t->cols;
        if (ncells64 * 8 > (int64_t)dec_sz - r.pos) break; /* a value and a length word per cell */
        int cells = (int)ncells64;

        t->values = malloc((size_t)(cells ? cells : 1) * sizeof *t->values);
        t->strings = calloc((size_t)(cells ? cells : 1), sizeof *t->strings);
        if (!t->values || !t->strings) {
            free(t->values); free(t->strings);
            t->values = NULL; t->strings = NULL;
            break;
        }
        out->count = (int)i + 1;

        for (int c = 0; c < cells; c++) t->values[c] = sf_rd_i32(&r);

        for (int c = 0; c < cells && !r.err; c++) {
            uint32_t slen = (uint32_t)sf_rd_i32(&r);
            if (r.err) break;
            if (slen > 0) {
                const uint8_t *raw_s = sf_rd_take(&r, (long)slen);
                if (!raw_s) break;
                char *s = malloc((size_t)slen + 1);
                if (!s) break;
                for (uint32_t k = 0; k < slen; k++) s[k] = (char)(uint8_t)(~raw_s[k]);
                s[slen] = 0;
                t->strings[c] = s;
            }
        }
        if (r.err) { /* a table cut short is not kept */
            out->count = (int)i;
            for (int c = 0; c < cells; c++) free(t->strings[c]);
            free(t->strings); free(t->values);
            memset(t, 0, sizeof *t);
            break;
        }
    }

    free(dec);
    return (int)file_used;
}

int sf_tbd_load(sf_tbd *out, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_tbd_parse(out, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

void sf_tbd_free(sf_tbd *tbd) {
    for (int i = 0; i < tbd->count; i++) {
        sf_tbd_table *t = &tbd->tables[i];
        int cells = t->rows * t->cols;
        if (t->strings) {
            for (int c = 0; c < cells; c++) free(t->strings[c]);
            free(t->strings);
        }
        free(t->values);
    }
    free(tbd->tables);
    memset(tbd, 0, sizeof *tbd);
}

const sf_tbd_table *sf_tbd_find(const sf_tbd *tbd, int32_t table_no) {
    if (!tbd) return NULL;
    for (int i = 0; i < tbd->count; i++) {
        if (tbd->tables[i].table_no == table_no) return &tbd->tables[i];
    }
    return NULL;
}

int32_t sf_tbd_get_int(const sf_tbd_table *t, int row, int col, int32_t fallback) {
    if (!t) return fallback; /* the original has no table to ask: it faults */
    /* GetValue (0x10002520): a cell outside the table reads -1 */
    if (row < 0 || row >= t->rows || col < 0 || col >= t->cols) return -1;
    return t->values[row * t->cols + col];
}

const char *sf_tbd_get_str(const sf_tbd_table *t, int row, int col) {
    if (!t || row < 0 || row >= t->rows || col < 0 || col >= t->cols) return NULL;
    return t->strings[row * t->cols + col];
}
