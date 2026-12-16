#include "map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

/* RKC_RPGSCRN ReadUpdList (0x10002c90). The file is walked byte by byte (a Shift-JIS lead byte takes
 * its trail byte along) and every byte below 0x20 ends a token. The loop runs once per LF in the
 * file and each turn takes the next token: a pattern is slot `token index`, not line number (blank
 * lines take no slot), a last line without its LF is never counted, and the token "?" takes a slot
 * but loads nothing. A pattern file that fails to load fails the whole map. */
static int sjis_lead(unsigned char c) { return c == 0x80 || (c >= 0x81 && c <= 0x9f) || c >= 0xe0; }

static int load_lst(sf_map *m, const char *lst_path, const char *pattern_dir) {
    long len;
    uint8_t *data = sf_read_file(lst_path, &len);
    if (!data) return -1;
    data[len] = 0;

    int lines = 0;
    for (long i = 0; i < len; i++) {
        if (sjis_lead(data[i]) && i + 1 < len) { i++; continue; }
        if (data[i] == '\n') lines++;
    }
    for (long i = 0; i < len; i++) {
        if (sjis_lead(data[i]) && i + 1 < len) { i++; continue; }
        if (data[i] < 0x20) data[i] = 0;
    }
    m->nslots = lines;
    m->slot_names = calloc((size_t)lines + 1, sizeof *m->slot_names);
    m->slots = calloc((size_t)lines + 1, sizeof *m->slots);
    if (!m->slot_names || !m->slots) { free(data); return -1; }

    long pos = 0;
    int rc = 0;
    for (int i = 0; i < lines; i++) {
        while (pos < len && data[pos] == 0) pos++;
        if (pos >= len) break;
        char *tok = (char *)data + pos;
        pos += (long)strlen(tok);
        if (strcmp(tok, "?") == 0) continue;
        m->slot_names[i] = strdup(tok);
        char path[1024];
        sf_upd *u = calloc(1, sizeof *u);
        if (u && sf_path_ci(path, sizeof path, pattern_dir, tok) && sf_upd_load(u, path) == 0) {
            m->slots[i] = u;
        } else {
            fprintf(stderr, "map: pattern file %s not loaded\n", tok);
            free(u);
            rc = -1;
            break;
        }
    }
    free(data);
    return rc;
}

/* OpenSF: 13 shipped maps (d01_01..06, f00_01..07) hold one forgotten barrel (00f_obj00.njp, pattern 11) at world
 * 999507,13032, some 130000 pixels past the ground. Nothing that far out can be seen or touched: it is not read.
 * The scenery that only spills over a map's edge (up to 4000 pixels in the shipped files) stays. */
static void drop_strays(sf_map *m) {
    const long far = 20000, w = (long)m->gnd.w * m->gnd.chip_w, h = (long)m->gnd.h * m->gnd.chip_h;
    int n = 0;
    for (int i = 0; i < m->obl.count; i++) {
        int x, y;
        sf_obl_world_to_pixel(m->obl.objs[i].x, m->obl.objs[i].y, &x, &y);
        if (x < -far || y < -far || x > w + far || y > h + far) continue;
        m->obl.objs[n++] = m->obl.objs[i];
    }
    m->obl.count = n;
}

int sf_map_load(sf_map *m, const char *root, const char *name) {
    static const char *dirs[4] = { "Pattern", "Object", "Animation", "Ground" };
    static const char *exts[4] = { ".Lst", ".Obl", ".Anm", ".Gnd" };
    char mapdir[1024], path[2048], file[512];
    memset(m, 0, sizeof *m);

    snprintf(mapdir, sizeof mapdir, "%s/Map", root);
    snprintf(file, sizeof file, "%s.Map", name);
    long len;
    uint8_t *data = sf_path_ci(path, sizeof path, mapdir, file) ? sf_read_file(path, &len) : NULL;
    if (!data) return -1;
    sf_rd r;
    sf_rd_init(&r, data, len);
    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "MAPED_FILE v000", 15)) { free(data); return -1; }
    for (int i = 0; i < 4; i++) m->has[i] = sf_rd_i32(&r);
    free(data);

    char layerdir[1536];
    snprintf(layerdir, sizeof layerdir, "%s/Pattern", mapdir);
    snprintf(file, sizeof file, "%s%s", name, exts[0]);
    /* ReadMapFile (0x10002790): the first announced layer that fails fails the whole map */
    int bad = 0;
    if (m->has[0]) bad |= !sf_path_ci(path, sizeof path, layerdir, file) || load_lst(m, path, layerdir) != 0;

    snprintf(layerdir, sizeof layerdir, "%s/%s", mapdir, dirs[1]);
    snprintf(file, sizeof file, "%s%s", name, exts[1]);
    if (m->has[1]) {
        m->has_obl = sf_path_ci(path, sizeof path, layerdir, file) && sf_obl_load(&m->obl, path) == 0;
        bad |= !m->has_obl;
    }

    snprintf(layerdir, sizeof layerdir, "%s/%s", mapdir, dirs[3]);
    snprintf(file, sizeof file, "%s%s", name, exts[3]);
    if (m->has[3]) {
        m->has_gnd = sf_path_ci(path, sizeof path, layerdir, file) && sf_gnd_load(&m->gnd, path) == 0;
        bad |= !m->has_gnd;
    }
    if (bad) { sf_map_free(m); return -1; }
    if (m->has_obl && m->has_gnd) drop_strays(m);
    return 0;
}

void sf_map_free(sf_map *m) {
    for (int i = 0; i < m->nslots; i++) {
        free(m->slot_names[i]);
        if (m->slots[i]) {
            sf_upd_free(m->slots[i]);
            free(m->slots[i]);
        }
    }
    free(m->slot_names);
    free(m->slots);
    if (m->has_gnd) sf_gnd_free(&m->gnd);
    if (m->has_obl) sf_obl_free(&m->obl);
    memset(m, 0, sizeof *m);
}
