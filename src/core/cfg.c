#include "cfg.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"

static char *trim_ws(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = 0;
    return s;
}

static float clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

void sf_cfg_defaults(sf_cfg *c) {
    memset(c, 0, sizeof *c);
    c->target_fps = 0;
    c->camera_smooth = 12.0;
    c->bgm_vol = 0.45f;
    c->sfx_vol = 0.75f;
    sf_ui_layout_init(&c->ui);
    sf_ui_layout_set(&c->ui, "hp_bar",      SF_ANCHOR_TOP_LEFT,   12, 12, 124, 12);
    sf_ui_layout_set(&c->ui, "area_banner", SF_ANCHOR_TOP_LEFT,   12, 27,   0, 11);
    sf_ui_layout_set(&c->ui, "vol_button",  SF_ANCHOR_TOP_RIGHT,  -8, 10,  36, 14);
    sf_ui_layout_set(&c->ui, "vol_panel",   SF_ANCHOR_TOP_RIGHT,  -8, 30, 188, 88);
    sf_ui_layout_set(&c->ui, "inv_button",  SF_ANCHOR_TOP_RIGHT, -52, 10,  40, 14);
    sf_ui_layout_set(&c->ui, "inv_panel",   SF_ANCHOR_MID_RIGHT,  -8,  0, 224, 320);
    sf_ui_layout_set(&c->ui, "dlg_panel",   SF_ANCHOR_BOT_CENTER,  0, -10, 560, 96);
    sf_ui_layout_set(&c->ui, "shop_panel",  SF_ANCHOR_MID_LEFT,    8,  0, 250, 236);
}

static void parse_ui_slot(sf_ui_layout *ui, const char *id, const char *val) {
    char buf[128];
    size_t n = strlen(val);
    if (n >= sizeof buf) n = sizeof buf - 1;
    memcpy(buf, val, n);
    buf[n] = 0;

    char *tok[5] = {0};
    int nt = 0;
    char *p = buf;
    while (p && nt < 5) {
        char *comma = strchr(p, ',');
        if (comma) *comma = 0;
        tok[nt++] = trim_ws(p);
        p = comma ? comma + 1 : NULL;
    }
    if (nt < 3) return;
    int anch = sf_ui_parse_anchor(tok[0]);
    if (anch < 0) return;

    const sf_ui_slot *prev = sf_ui_layout_get(ui, id);
    int w = prev ? prev->w : 0;
    int h = prev ? prev->h : 0;
    int ox = atoi(tok[1]);
    int oy = atoi(tok[2]);
    if (nt >= 4 && tok[3][0]) w = atoi(tok[3]);
    if (nt >= 5 && tok[4][0]) h = atoi(tok[4]);
    sf_ui_layout_set(ui, id, (sf_anchor)anch, ox, oy, w, h);
}

int sf_cfg_load(sf_cfg *c, const char *path) {
    long len;
    uint8_t *raw = sf_read_file(path, &len);
    if (!raw) return -1;
    raw[len] = 0;

    char *p = (char *)raw;
    while (*p) {
        char *eol = strchr(p, '\n');
        char *next = eol ? eol + 1 : p + strlen(p);
        if (eol) *eol = 0;
        char *line = trim_ws(p);
        if (*line && *line != '#') {
            char *eq = strchr(line, '=');
            if (eq) {
                *eq = 0;
                char *k = trim_ws(line);
                char *v = trim_ws(eq + 1);
                if (strcmp(k, "video.fps") == 0) {
                    int fps = atoi(v);
                    c->target_fps = fps < 0 ? 0 : fps;
                } else if (strcmp(k, "camera.smooth") == 0) {
                    c->camera_smooth = strtod(v, NULL);
                } else if (strcmp(k, "audio.bgm_volume") == 0) {
                    c->bgm_vol = clamp01((float)strtod(v, NULL));
                } else if (strcmp(k, "audio.sfx_volume") == 0) {
                    c->sfx_vol = clamp01((float)strtod(v, NULL));
                } else if (strcmp(k, "lang.file") == 0) {
                    snprintf(c->lang_file, sizeof c->lang_file, "%s", v);
                } else if (strncmp(k, "ui.", 3) == 0 && k[3]) {
                    parse_ui_slot(&c->ui, k + 3, v);
                }
            }
        }
        p = next;
    }
    free(raw);
    return 0;
}
