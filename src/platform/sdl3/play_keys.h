/* Key bindings: OpenSF's own (the original has none). Every hotkey of the
 * game is an action with up to two inputs: a key, the wheel (vertical or
 * horizontal), the middle mouse button or buttons 4 and 5, each with or
 * without Ctrl, Shift and Alt. The ESC menu's Key Bindings page edits them;
 * they are kept in opensf-keys.cfg (docs/formats.md), never in SFlare.Cfg.
 * Left and right click (move, attack, cast), ESC and the keys inside
 * dialogues and windows stay fixed. */
#ifndef OPENSF_PLAY_KEYS_H
#define OPENSF_PLAY_KEYS_H

#include "play.h"

enum {
    KA_ITEM, KA_STATUS, KA_MAGIC, KA_SPECIAL, KA_MAP, KA_MAP_CENTER, KA_MISSIONS, KA_HELP,
    KA_VOLUME,
    KA_POWER, KA_WEAPON_SET, KA_MINE, KA_PARTNER, KA_ORDERS, KA_RUN_TOGGLE, KA_RUN_HOLD,
    KA_ATTACK_HERE, KA_SHOW_DROPS, KA_PET_BAG,
    KA_BELT1, KA_BELT2, KA_BELT3, KA_BELT4, KA_BELT5, KA_BELT6, KA_BELT7, KA_BELT8,
    KA_SPELL1, KA_SPELL2, KA_SPELL3, KA_SPELL4, KA_SPELL5, KA_SPELL6, KA_SPELL7, KA_SPELL8,
    KA_ATTACK_SLOT, KA_SPELL_PREV, KA_SPELL_NEXT,
    KA_ZOOM_IN, KA_ZOOM_OUT,
    KA_MOVE_UP, KA_MOVE_DOWN, KA_MOVE_LEFT, KA_MOVE_RIGHT,
    KA_SCREENSHOT, KA_SAVE_PICTURE, KA_CREDITS,
    KA_QUICK_SAVE, KA_MUTE, KA_BGM_DOWN, KA_BGM_UP, KA_BGM_NEXT,
    KA_SCEN_NEXT, KA_SCEN_PREV, KA_WEAPON_LAYER, KA_WALK_OVERLAY, KA_OBJECTS,
    KA_COUNT
};

/* What an input is. */
enum {
    KIN_NONE, KIN_KEY, KIN_WHEEL_UP, KIN_WHEEL_DOWN, KIN_WHEEL_LEFT, KIN_WHEEL_RIGHT,
    KIN_MOUSE_MIDDLE, KIN_MOUSE_X1, KIN_MOUSE_X2,
};
enum { KM_CTRL = 1, KM_SHIFT = 2, KM_ALT = 4 };

/* Action flags: held (read while down, not on the press), fires again on
 * key repeat, does nothing yet (an extra still to come). */
enum { KF_HOLD = 1, KF_REPEAT = 2, KF_INERT = 4 };

typedef struct {
    uint8_t kind, mods; /* KIN_*, KM_* */
    SDL_Keycode key;    /* KIN_KEY only */
} key_input;

typedef struct {
    const char *id;     /* the name in opensf-keys.cfg */
    const char *tr;     /* i18n key */
    const char *label;  /* English label */
    int flags;
    key_input def[2];
} key_action;

extern key_input g_keys[KA_COUNT][2];
extern const char *const KEYS_FILE;

const key_action *keys_action(int a);
void keys_defaults(void);
int keys_load(const char *path);         /* 0 = read; the defaults stay where it says nothing */
int keys_store(const char *path);
int keys_parse(const char *txt, key_input *out);         /* a file token; 1 = ok */
void keys_format(const key_input *in, char *out, size_t n); /* the file token */
void keys_name(const key_input *in, const sf_i18n *i18n, char *out, size_t n); /* for the page */
int keys_eq(const key_input *a, const key_input *b);

/* The input an event is: key down/up, wheel, middle/X1/X2 button down/up.
 * 0 when the event is none of those (or a sub-tick wheel movement). */
int keys_from_event(const SDL_Event *ev, key_input *out);
/* Marks in hit[] every action the input triggers: the bindings with exactly
 * its modifiers, else (none there) the ones without modifiers. Returns how
 * many. */
int keys_hits(const key_input *in, uint8_t hit[KA_COUNT]);
int keys_event_hits(const SDL_Event *ev, uint8_t hit[KA_COUNT]);
void keys_note_event(const SDL_Event *ev); /* feed every event: held keys also follow KEY_DOWN/UP */
int keys_held(int a); /* a held action's key or button is down */
/* The other action that shares action a's slot input, -1 if none. */
int keys_conflict(int a, int slot);

/* The spell bar: the next (step 1) or previous (-1) usable quick slot from
 * the selected spell, the plain attack (-1) after slot 8. */
int keys_spell_cycle(const sf_game *g, int sel, int step);

/* ---- the ESC menu's Key Bindings page ---- */
enum { KP_PREV = -2, KP_NEXT = -3, KP_DEFAULTS = -4, KP_BACK = -5 };
typedef struct {
    int open, page;
    int cap_a, cap_slot;  /* the cell waiting for an input, -1 = none */
    SDL_Keycode cap_mod;  /* a modifier key pressed while waiting, 0 = none */
    int dirty;            /* changed since the file was written */
} keys_ui;
extern keys_ui g_kui;

void keys_page_open(void);
void keys_page_close(int store);
/* Draws the page when s is given; returns the action under (mx, my) with
 * *slot its column, a KP_* button, or -1. */
int keys_page_walk(sf_surface *s, const sf_i18n *i18n, int mx, int my, int *slot);
/* An event while the page is up (mx, my: the cursor in screen pixels).
 * Returns 1 when the page should close (back to the menu). */
int keys_page_event(const SDL_Event *ev, const sf_i18n *i18n, int mx, int my);

#endif
