#include "ui_layout.h"

#include <ctype.h>
#include <string.h>

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

void sf_ui_layout_init(sf_ui_layout *l) {
    memset(l, 0, sizeof *l);
}

void sf_ui_layout_set(sf_ui_layout *l, const char *id, sf_anchor anchor,
                      int off_x, int off_y, int w, int h) {
    if (!id || !*id) return;
    sf_ui_slot *dst = NULL;
    for (int i = 0; i < l->count; i++) {
        if (strcmp(l->slots[i].id, id) == 0) {
            dst = &l->slots[i];
            break;
        }
    }
    if (!dst) {
        if (l->count >= SF_UI_MAX_SLOTS) return;
        dst = &l->slots[l->count++];
        memset(dst, 0, sizeof *dst);
        size_t n = strlen(id);
        if (n >= sizeof dst->id) n = sizeof dst->id - 1;
        memcpy(dst->id, id, n);
        dst->id[n] = 0;
    }
    dst->anchor = anchor;
    dst->off_x = off_x;
    dst->off_y = off_y;
    dst->w = w;
    dst->h = h;
}

const sf_ui_slot *sf_ui_layout_get(const sf_ui_layout *l, const char *id) {
    if (!id) return NULL;
    for (int i = 0; i < l->count; i++)
        if (strcmp(l->slots[i].id, id) == 0) return &l->slots[i];
    return NULL;
}

sf_ui_rect sf_ui_resolve(const sf_ui_layout *l, const char *id,
                         int screen_w, int screen_h, int default_w, int default_h) {
    const sf_ui_slot *s = sf_ui_layout_get(l, id);
    sf_anchor a = s ? s->anchor : SF_ANCHOR_TOP_LEFT;
    int ox = s ? s->off_x : 0;
    int oy = s ? s->off_y : 0;
    int w = (s && s->w > 0) ? s->w : default_w;
    int h = (s && s->h > 0) ? s->h : default_h;

    int col = (int)a % 3;
    int row = (int)a / 3;
    int bx = col == 0 ? 0 : (col == 1 ? (screen_w - w) / 2 : screen_w - w);
    int by = row == 0 ? 0 : (row == 1 ? (screen_h - h) / 2 : screen_h - h);
    return (sf_ui_rect){ bx + ox, by + oy, w, h };
}

int sf_ui_parse_anchor(const char *name) {
    if (!name) return -1;
    if (ci_eq(name, "top_left")) return SF_ANCHOR_TOP_LEFT;
    if (ci_eq(name, "top_center")) return SF_ANCHOR_TOP_CENTER;
    if (ci_eq(name, "top_right")) return SF_ANCHOR_TOP_RIGHT;
    if (ci_eq(name, "mid_left") || ci_eq(name, "middle_left")) return SF_ANCHOR_MID_LEFT;
    if (ci_eq(name, "center")) return SF_ANCHOR_CENTER;
    if (ci_eq(name, "mid_right") || ci_eq(name, "middle_right")) return SF_ANCHOR_MID_RIGHT;
    if (ci_eq(name, "bot_left") || ci_eq(name, "bottom_left")) return SF_ANCHOR_BOT_LEFT;
    if (ci_eq(name, "bot_center") || ci_eq(name, "bottom_center")) return SF_ANCHOR_BOT_CENTER;
    if (ci_eq(name, "bot_right") || ci_eq(name, "bottom_right")) return SF_ANCHOR_BOT_RIGHT;
    return -1;
}
