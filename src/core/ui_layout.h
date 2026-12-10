/* Anchor-based UI / HUD layout system (resolution- and target-independent). */
#ifndef SF_UI_LAYOUT_H
#define SF_UI_LAYOUT_H

typedef enum {
    SF_ANCHOR_TOP_LEFT = 0,
    SF_ANCHOR_TOP_CENTER,
    SF_ANCHOR_TOP_RIGHT,
    SF_ANCHOR_MID_LEFT,
    SF_ANCHOR_CENTER,
    SF_ANCHOR_MID_RIGHT,
    SF_ANCHOR_BOT_LEFT,
    SF_ANCHOR_BOT_CENTER,
    SF_ANCHOR_BOT_RIGHT,
} sf_anchor;

typedef struct {
    int x, y, w, h;
} sf_ui_rect;

typedef struct {
    char id[32];
    sf_anchor anchor;
    int off_x, off_y;
    int w, h;
} sf_ui_slot;

enum { SF_UI_MAX_SLOTS = 32 };

typedef struct {
    sf_ui_slot slots[SF_UI_MAX_SLOTS];
    int count;
} sf_ui_layout;

void sf_ui_layout_init(sf_ui_layout *l);
void sf_ui_layout_set(sf_ui_layout *l, const char *id, sf_anchor anchor,
                      int off_x, int off_y, int w, int h);
const sf_ui_slot *sf_ui_layout_get(const sf_ui_layout *l, const char *id);
/* Resolves a slot against (screen_w, screen_h). If `w`/`h` in the slot is <= 0,
 * uses `default_w`/`default_h`. */
sf_ui_rect sf_ui_resolve(const sf_ui_layout *l, const char *id,
                         int screen_w, int screen_h, int default_w, int default_h);
/* Parses anchor name ("top_left", "bottom_right", "center", etc.). Returns -1 if unknown. */
int sf_ui_parse_anchor(const char *name);

#endif
