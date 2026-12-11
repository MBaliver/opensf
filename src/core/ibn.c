#include "ibn.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "lz.h"
#include "rd.h"
#include "sbox.h"


static char *rd_inv_str(sf_rd *r) {
    uint32_t n = (uint32_t)sf_rd_i32(r);
    if (r->err || n > 65536) { r->err = 1; return NULL; }
    const uint8_t *src = sf_rd_take(r, (long)n);
    if (!src) return NULL;
    char *s = malloc((size_t)n + 1);
    if (!s) { r->err = 1; return NULL; }
    for (uint32_t i = 0; i < n; i++) s[i] = (char)(uint8_t)(~src[i]);
    s[n] = 0;
    return s;
}

static uint8_t *decode_payload(const uint8_t *data, long len, int32_t checksum,
                               uint32_t compressed, uint32_t *out_sz, long *used_out) {
    sf_rd r;
    sf_rd_init(&r, data, len);
    if (!sf_rd_take(&r, 24)) return NULL;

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
        uint8_t *mapped = malloc(pack_sz ? pack_sz : 1);
        dec = malloc(sz ? sz : 1);
        if (!mapped || !dec) { free(mapped); free(dec); return NULL; }
        for (uint32_t i = 0; i < pack_sz; i++) mapped[i] = sf_sbox[packed[i]];
        long got = sf_lz_decode(mapped, pack_sz, dec, sz);
        free(mapped);
        if (got != (long)sz) { free(dec); return NULL; }
    }

    int32_t sum = 0;
    for (uint32_t i = 0; i < sz; i++) sum += (int32_t)(int8_t)dec[i];
    if (sum != checksum) { free(dec); return NULL; }

    *out_sz = sz;
    *used_out = r.pos;
    return dec;
}

int sf_ibn_parse(sf_ibn *out, const uint8_t *data, long len) {
    static const int TAIL_BYTES[5] = { 704, 664, 572, 40, 0 };
    memset(out, 0, sizeof *out);
    if (!data || len < 28 || memcmp(data, "SFItemDataV0000", 15) != 0) return -1;

    sf_rd hr;
    sf_rd_init(&hr, data + 16, len - 16);
    int32_t checksum = sf_rd_i32(&hr);
    uint32_t compressed = (uint32_t)sf_rd_i32(&hr);
    if (hr.err) return -1;

    uint32_t dec_sz = 0;
    long file_used = 0;
    uint8_t *dec = decode_payload(data, len, checksum, compressed, &dec_sz, &file_used);
    if (!dec) return -1;

    sf_rd r;
    sf_rd_init(&r, dec, (long)dec_sz);
    int cap = 0;

    for (int sec = 0; sec < 5; sec++) {
        int32_t cnt = sf_rd_i32(&r);
        if (r.err || cnt < 0 || cnt > 100000) { free(dec); sf_ibn_free(out); return -1; }
        out->cat_count[sec] = (int)cnt;
        if (out->count + cnt > cap) {
            int ncap = out->count + cnt;
            sf_item *ni = realloc(out->items, (size_t)ncap * sizeof *out->items);
            if (!ni) { free(dec); sf_ibn_free(out); return -1; }
            out->items = ni;
            cap = ncap;
        }
        for (int32_t k = 0; k < cnt; k++) {
            sf_item *it = &out->items[out->count];
            memset(it, 0, sizeof *it);
            it->cat = (sf_item_cat)sec;
            it->name = rd_inv_str(&r);
            it->base_name = rd_inv_str(&r);
            if (r.err || !it->name || !it->base_name) {
                free(it->name); free(it->base_name);
                free(dec); sf_ibn_free(out); return -1;
            }
            out->count++;

            int32_t common[25];
            for (int j = 0; j < 25; j++) common[j] = sf_rd_i32(&r);
            if (r.err) { free(dec); sf_ibn_free(out); return -1; }

            it->subtype = common[0];
            it->id = common[1];
            it->rarity = common[2];
            it->drop_weight = common[4];
            it->price = common[5];
            it->price_fixed = common[6];
            it->class_mask = common[3];
            it->key_slot = common[22];
            it->key_x = common[23];
            it->key_y = common[24];
            it->inv_w = common[7];
            it->inv_h = common[8];
            it->weight = common[9];
            it->icon_file = common[10];
            it->icon_pat = common[11];
            it->icon_palette = common[14];
            it->ground_file = common[12];
            it->ground_pat = common[13];
            it->tint[0] = common[15];
            it->tint[1] = common[16];
            it->tint[2] = common[17];
            it->equip_layer = -1;
            it->equip_layer2 = common[18];
            it->equip_tint2[0] = common[19];
            it->equip_tint2[1] = common[20];
            it->equip_tint2[2] = common[21];
            it->trail_tint[0] = it->trail_tint[1] = it->trail_tint[2] = 1000;
            it->align_pole = -1;
            it->hit_fx = it->bolt_kind = -1;
            it->equip_tint[0] = it->equip_tint[1] = it->equip_tint[2] = 1000;

            const uint8_t *tail = sf_rd_take(&r, TAIL_BYTES[sec]);
            if (!tail) { free(dec); sf_ibn_free(out); return -1; }
            sf_rd tr;
            sf_rd_init(&tr, tail, TAIL_BYTES[sec]);
            int32_t ex[27] = {0};
            int nex = TAIL_BYTES[sec] / 4;
            if (nex > 27) nex = 27;
            for (int j = 0; j < nex; j++) ex[j] = sf_rd_i32(&tr);

            /* i32 index of elem_base[8] / attr[39][3] / elem[8][3] in the tail */
            static const int ROLL_AT[3][3] = { { 27, 35, 152 }, { 17, 25, 142 }, { -1, 2, 119 } };
            if (sec <= SF_ITEM_ACCESSORY) {
                sf_rd pr;
                if (ROLL_AT[sec][0] >= 0) {
                    sf_rd_init(&pr, tail + 4 * ROLL_AT[sec][0], 4 * SF_ITEM_NELEM);
                    for (int j = 0; j < SF_ITEM_NELEM; j++) it->elem_base[j] = sf_rd_i32(&pr);
                }
                sf_rd_init(&pr, tail + 4 * ROLL_AT[sec][1], 12 * SF_ITEM_NATTR);
                for (int j = 0; j < SF_ITEM_NATTR; j++)
                    for (int k2 = 0; k2 < 3; k2++) it->attr[j][k2] = sf_rd_i32(&pr);
                sf_rd_init(&pr, tail + 4 * ROLL_AT[sec][2], 12 * SF_ITEM_NELEM);
                for (int j = 0; j < SF_ITEM_NELEM; j++)
                    for (int k2 = 0; k2 < 3; k2++) it->elem[j][k2] = sf_rd_i32(&pr);
            }

            if (sec == SF_ITEM_WEAPON) {
                it->durability = ex[0];
                for (int j = 0; j < 10; j++) it->base[j] = ex[1 + j];
                it->attack = ex[1];
                it->level = ex[11];
                it->req_level = ex[12];
                it->equip_layer = ex[17];
                it->equip_tint[0] = ex[18];
                it->equip_tint[1] = ex[19];
                it->equip_tint[2] = ex[20];
                it->trail_tint[0] = ex[14];
                it->trail_tint[1] = ex[15];
                it->trail_tint[2] = ex[16];
                it->hit_fx = ex[13];
                it->bolt_kind = ex[21];
                it->bolt_pattern = ex[22];
                it->bolt_range = ex[23];
                it->bolt_arg = ex[24];
                it->bolt_pierce = ex[25];
                it->two_handed = ex[26];
            } else if (sec == SF_ITEM_ARMOR) {
                it->durability = ex[0];
                for (int j = 0; j < 10; j++) it->base[j] = ex[1 + j];
                it->defense = ex[3];
                it->level = ex[11];
                it->req_level = ex[12];
                it->equip_layer = ex[13];
                it->equip_tint[0] = ex[14];
                it->equip_tint[1] = ex[15];
                it->equip_tint[2] = ex[16];
            } else if (sec == SF_ITEM_ACCESSORY) {
                it->level = ex[0];
                it->req_level = ex[1];
            } else if (sec == SF_ITEM_CONSUMABLE) {
                it->level = ex[0];
                it->effect_type = ex[1];
                it->effect_value = ex[2];
                it->align_pole = ex[8];
                it->align_step = ex[9];
                for (int j = 0; j < 10; j++) it->drug[j] = ex[j];
            }
        }
    }

    int exact = !r.err; /* the engine ignores bytes left after the last record */
    free(dec);
    if (!exact) { sf_ibn_free(out); return -1; }
    return (int)file_used;
}

int sf_ibn_load(sf_ibn *out, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_ibn_parse(out, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

void sf_ibn_free(sf_ibn *ibn) {
    for (int i = 0; i < ibn->count; i++) {
        free(ibn->items[i].name);
        free(ibn->items[i].base_name);
    }
    free(ibn->items);
    memset(ibn, 0, sizeof *ibn);
}

const sf_item *sf_ibn_find(const sf_ibn *ibn, sf_item_cat cat, int32_t id) {
    if (!ibn) return NULL;
    for (int i = 0; i < ibn->count; i++) {
        if (ibn->items[i].cat == cat && ibn->items[i].id == id)
            return &ibn->items[i];
    }
    return NULL;
}
