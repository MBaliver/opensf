#include "map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

static int load_lst(sf_map *m, const char *lst_path, const char *pattern_dir) {
    long len;
    uint8_t *data = sf_read_file(lst_path, &len);
    if (!data) return -1;
    data[len] = 0;

    int lines = 0;
    for (long i = 0; i < len; i++)
        if (data[i] == '\n') lines++;
    if (len && data[len - 1] != '\n') lines++;
    m->nslots = lines;
    m->slot_names = calloc((size_t)lines + 1, sizeof *m->slot_names);
    m->slots = calloc((size_t)lines + 1, sizeof *m->slots);

    char *p = (char *)data;
    for (int i = 0; i < lines && *p; i++) {
        char *eol = strchr(p, '\n');
        char *next = eol ? eol + 1 : p + strlen(p);
        if (eol) *eol = 0;
        size_t n = strlen(p);
        while (n && (unsigned char)p[n - 1] < 0x20) p[--n] = 0; /* strip \r */
        if (n && strcmp(p, "?") != 0) {
            m->slot_names[i] = strdup(p);
            char path[1024];
            sf_upd *u = calloc(1, sizeof *u);
            if (sf_path_ci(path, sizeof path, pattern_dir, p) && sf_upd_load(u, path) == 0) {
                m->slots[i] = u;
            } else {
                fprintf(stderr, "map: pattern file %s not loaded\n", p);
                free(u);
            }
        }
        p = next;
    }
    free(data);
    return 0;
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
    if (m->has[0] && sf_path_ci(path, sizeof path, layerdir, file)) load_lst(m, path, layerdir);

    snprintf(layerdir, sizeof layerdir, "%s/%s", mapdir, dirs[1]);
    snprintf(file, sizeof file, "%s%s", name, exts[1]);
    if (m->has[1] && sf_path_ci(path, sizeof path, layerdir, file))
        m->has_obl = sf_obl_load(&m->obl, path) == 0;

    snprintf(layerdir, sizeof layerdir, "%s/%s", mapdir, dirs[3]);
    snprintf(file, sizeof file, "%s%s", name, exts[3]);
    if (m->has[3] && sf_path_ci(path, sizeof path, layerdir, file))
        m->has_gnd = sf_gnd_load(&m->gnd, path) == 0;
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
