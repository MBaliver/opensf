/* Key bindings and the ESC menu's Key Bindings page (OpenSF's own; see
 * play_keys.h and docs/formats.md, "opensf-keys.cfg"). */
#include "play_keys.h"

const char *const KEYS_FILE = "opensf-keys.cfg";

#define K(k) { KIN_KEY, 0, (SDL_Keycode)(k) }
#define IN(kind, m) { (kind), (m), 0 }
#define NO { KIN_NONE, 0, 0 }

/* The defaults are the original's keys (docs/formats.md, "Window flags and
 * keys", "Choosing a spell", "Belt keys") and then OpenSF's extras. */
static const key_action ACTIONS[KA_COUNT] = {
    [KA_ITEM] = { "item", "ui.k_item", "Item Window", 0, { K(SDLK_I), NO } },
    [KA_STATUS] = { "status", "ui.k_status", "Status Window", 0, { K(SDLK_S), NO } },
    [KA_MAGIC] = { "magic", "ui.k_magic", "Magic Window", 0, { K(SDLK_M), NO } },
    [KA_SPECIAL] = { "special", "ui.k_special", "Special Item Window", 0, { K(SDLK_X), NO } },
    [KA_MAP] = { "map", "ui.k_map", "Map", 0, { K(SDLK_N), NO } },
    [KA_MAP_CENTER] = { "map_center", "ui.k_map_center", "Map: Back to the Player", 0,
                        { K(SDLK_RETURN), K(SDLK_KP_ENTER) } },
    [KA_MISSIONS] = { "missions", "ui.k_missions", "Mission List", 0, { K(SDLK_Q), NO } },
    [KA_HELP] = { "help", "ui.k_help", "Help", 0, { K(SDLK_H), NO } },
    [KA_VOLUME] = { "volume", "ui.k_volume", "Volume Window", 0, { K(SDLK_V), NO } },
    [KA_POWER] = { "power", "ui.k_power", "Increased-Power Mode", 0, { K(SDLK_P), NO } },
    [KA_WEAPON_SET] = { "weapon_set", "ui.k_weapon_set", "Swap Weapon Set", 0,
                        { K(SDLK_CAPSLOCK), NO } },
    [KA_MINE] = { "mine", "ui.k_mine", "Lay a Mine", 0, { K(SDLK_B), NO } },
    [KA_PARTNER] = { "partner", "ui.k_partner", "Companion Active/Inactive", 0,
                     { K(SDLK_SPACE), NO } },
    [KA_ORDERS] = { "orders", "ui.k_orders", "Companion Orders (hold)", KF_HOLD,
                    { K(SDLK_TAB), NO } },
    [KA_RUN_TOGGLE] = { "run_toggle", "ui.k_run_toggle", "Run/Walk", KF_REPEAT, { K(SDLK_R), NO } },
    [KA_RUN_HOLD] = { "run_hold", "ui.k_run_hold", "Run (hold)", KF_HOLD,
                      { K(SDLK_LCTRL), K(SDLK_RCTRL) } },
    [KA_ATTACK_HERE] = { "attack_here", "ui.k_attack_here", "Attack in Place (hold)", KF_HOLD,
                         { K(SDLK_LSHIFT), K(SDLK_RSHIFT) } },
    [KA_SHOW_DROPS] = { "show_drops", "ui.k_show_drops", "Names of Every Drop (hold)", KF_HOLD,
                        { K(SDLK_LALT), K(SDLK_RALT) } },
    [KA_BELT1] = { "belt_1", "ui.k_belt1", "Belt 1", 0, { K(SDLK_1), NO } },
    [KA_BELT2] = { "belt_2", "ui.k_belt2", "Belt 2", 0, { K(SDLK_2), NO } },
    [KA_BELT3] = { "belt_3", "ui.k_belt3", "Belt 3", 0, { K(SDLK_3), NO } },
    [KA_BELT4] = { "belt_4", "ui.k_belt4", "Belt 4", 0, { K(SDLK_4), NO } },
    [KA_BELT5] = { "belt_5", "ui.k_belt5", "Belt 5", 0, { K(SDLK_5), NO } },
    [KA_BELT6] = { "belt_6", "ui.k_belt6", "Belt 6", 0, { K(SDLK_6), NO } },
    [KA_BELT7] = { "belt_7", "ui.k_belt7", "Belt 7", 0, { K(SDLK_7), NO } },
    [KA_BELT8] = { "belt_8", "ui.k_belt8", "Belt 8", 0, { K(SDLK_8), NO } },
    [KA_SPELL1] = { "spell_1", "ui.k_spell1", "Spell Slot 1", 0, { K(SDLK_F1), NO } },
    [KA_SPELL2] = { "spell_2", "ui.k_spell2", "Spell Slot 2", 0, { K(SDLK_F2), NO } },
    [KA_SPELL3] = { "spell_3", "ui.k_spell3", "Spell Slot 3", 0, { K(SDLK_F3), NO } },
    [KA_SPELL4] = { "spell_4", "ui.k_spell4", "Spell Slot 4", 0, { K(SDLK_F4), NO } },
    [KA_SPELL5] = { "spell_5", "ui.k_spell5", "Spell Slot 5", 0, { K(SDLK_F5), NO } },
    [KA_SPELL6] = { "spell_6", "ui.k_spell6", "Spell Slot 6", 0, { K(SDLK_F6), NO } },
    [KA_SPELL7] = { "spell_7", "ui.k_spell7", "Spell Slot 7", 0, { K(SDLK_F7), NO } },
    [KA_SPELL8] = { "spell_8", "ui.k_spell8", "Spell Slot 8", 0, { K(SDLK_F8), NO } },
    [KA_ATTACK_SLOT] = { "attack_slot", "ui.k_attack_slot", "Plain Attack", 0, { K(SDLK_F9), NO } },
    [KA_SPELL_PREV] = { "spell_prev", "ui.k_spell_prev", "Previous Spell", 0,
                        { IN(KIN_WHEEL_UP, 0), NO } },
    [KA_SPELL_NEXT] = { "spell_next", "ui.k_spell_next", "Next Spell", 0,
                        { IN(KIN_WHEEL_DOWN, 0), NO } },
    [KA_ZOOM_IN] = { "zoom_in", "ui.k_zoom_in", "Camera Zoom In", KF_INERT,
                     { IN(KIN_WHEEL_UP, KM_CTRL), NO } },
    [KA_ZOOM_OUT] = { "zoom_out", "ui.k_zoom_out", "Camera Zoom Out", KF_INERT,
                      { IN(KIN_WHEEL_DOWN, KM_CTRL), NO } },
    [KA_MOVE_UP] = { "move_up", "ui.k_move_up", "Walk/Scroll Up", KF_HOLD, { K(SDLK_UP), NO } },
    [KA_MOVE_DOWN] = { "move_down", "ui.k_move_down", "Walk/Scroll Down", KF_HOLD,
                       { K(SDLK_DOWN), NO } },
    [KA_MOVE_LEFT] = { "move_left", "ui.k_move_left", "Walk/Scroll Left", KF_HOLD,
                       { K(SDLK_LEFT), NO } },
    [KA_MOVE_RIGHT] = { "move_right", "ui.k_move_right", "Walk/Scroll Right", KF_HOLD,
                        { K(SDLK_RIGHT), NO } },
    [KA_SCREENSHOT] = { "screenshot", "ui.k_screenshot", "Screenshot", 0,
                        { K(SDLK_PRINTSCREEN), NO } },
    [KA_SAVE_PICTURE] = { "save_picture", "ui.k_save_picture", "Save Picture", 0,
                          { K(SDLK_PAUSE), NO } },
    [KA_CREDITS] = { "credits", "ui.k_credits", "Credits", 0, { K(SDLK_SCROLLLOCK), NO } },
    [KA_QUICK_SAVE] = { "quick_save", "ui.k_quick_save", "Quick Save", 0, { K(SDLK_F12), NO } },
    [KA_MUTE] = { "mute", "ui.k_mute", "Mute", 0, { K(SDLK_F10), NO } },
    [KA_BGM_DOWN] = { "bgm_down", "ui.k_bgm_down", "Music Volume Down", KF_REPEAT,
                      { K(SDLK_MINUS), NO } },
    [KA_BGM_UP] = { "bgm_up", "ui.k_bgm_up", "Music Volume Up", KF_REPEAT,
                    { K(SDLK_EQUALS), NO } },
    [KA_BGM_NEXT] = { "bgm_next", "ui.k_bgm_next", "Next Music Track", 0, { K(SDLK_F11), NO } },
    [KA_SCEN_NEXT] = { "scenario_next", "ui.k_scen_next", "Next Scenario (debug)", 0,
                       { K(SDLK_PAGEDOWN), NO } },
    [KA_SCEN_PREV] = { "scenario_prev", "ui.k_scen_prev", "Previous Scenario (debug)", 0,
                       { K(SDLK_PAGEUP), NO } },
    [KA_WEAPON_LAYER] = { "weapon_layer", "ui.k_weapon_layer", "Weapon Layer (debug)", 0,
                          { K(SDLK_HOME), NO } },
    [KA_WALK_OVERLAY] = { "walk_overlay", "ui.k_walk_overlay", "Walkable Area (debug)", KF_REPEAT,
                          { K(SDLK_J), NO } },
    [KA_OBJECTS] = { "objects", "ui.k_objects", "Map Objects (debug)", KF_REPEAT,
                     { K(SDLK_O), NO } },
};

key_input g_keys[KA_COUNT][2];
keys_ui g_kui = { 0, 0, -1, 0, 0, 0 };
static int g_keys_ready;
static int g_kui_last = -1; /* the last action given an input, for the warning */

const key_action *keys_action(int a) { return a >= 0 && a < KA_COUNT ? &ACTIONS[a] : NULL; }

void keys_defaults(void) {
    for (int a = 0; a < KA_COUNT; a++) {
        g_keys[a][0] = ACTIONS[a].def[0];
        g_keys[a][1] = ACTIONS[a].def[1];
    }
    g_keys_ready = 1;
}

static void keys_ready(void) {
    if (!g_keys_ready) keys_defaults();
}

int keys_eq(const key_input *a, const key_input *b) {
    return a->kind == b->kind && a->kind != KIN_NONE && a->mods == b->mods &&
           (a->kind != KIN_KEY || a->key == b->key);
}

static int lower_eq(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char ca = a[i] >= 'A' && a[i] <= 'Z' ? (char)(a[i] + 32) : a[i];
        if (ca != b[i]) return 0;
    }
    return 1;
}

static const struct { uint8_t kind; const char *tok, *tr, *label; } MOUSE_IN[] = {
    { KIN_WHEEL_UP, "wheel_up", "ui.k_wheel_up", "Wheel Up" },
    { KIN_WHEEL_DOWN, "wheel_down", "ui.k_wheel_down", "Wheel Down" },
    { KIN_WHEEL_LEFT, "wheel_left", "ui.k_wheel_left", "Wheel Left" },
    { KIN_WHEEL_RIGHT, "wheel_right", "ui.k_wheel_right", "Wheel Right" },
    { KIN_MOUSE_MIDDLE, "mouse_middle", "ui.k_mouse_middle", "Middle Button" },
    { KIN_MOUSE_X1, "mouse_x1", "ui.k_mouse_x1", "Mouse Button 4" },
    { KIN_MOUSE_X2, "mouse_x2", "ui.k_mouse_x2", "Mouse Button 5" },
};
enum { N_MOUSE_IN = (int)(sizeof MOUSE_IN / sizeof *MOUSE_IN) };

int keys_parse(const char *txt, key_input *out) {
    static const struct { const char *p; uint8_t m; } MODS[] = {
        { "ctrl+", KM_CTRL }, { "shift+", KM_SHIFT }, { "alt+", KM_ALT },
    };
    key_input in = { KIN_NONE, 0, 0 };
    for (int again = 1; again;) {
        again = 0;
        for (int i = 0; i < 3; i++) {
            size_t n = strlen(MODS[i].p);
            if (strlen(txt) > n && lower_eq(txt, MODS[i].p, n)) {
                in.mods |= MODS[i].m;
                txt += n;
                again = 1;
            }
        }
    }
    if (lower_eq(txt, "key:", 4) && txt[4]) {
        const char *name = txt + 4;
        SDL_Keycode k = SDLK_UNKNOWN;
        if (name[0] == '0' && (name[1] == 'x' || name[1] == 'X') && name[2])
            k = (SDL_Keycode)strtoul(name + 2, NULL, 16);
        else
            k = SDL_GetKeyFromName(name);
        if (k == SDLK_UNKNOWN) return 0;
        in.kind = KIN_KEY;
        in.key = k;
        *out = in;
        return 1;
    }
    for (int i = 0; i < N_MOUSE_IN; i++)
        if (strlen(txt) == strlen(MOUSE_IN[i].tok) && lower_eq(txt, MOUSE_IN[i].tok, strlen(txt))) {
            in.kind = MOUSE_IN[i].kind;
            *out = in;
            return 1;
        }
    return 0;
}

static void mods_prefix(uint8_t m, char *out, size_t n, int file) {
    snprintf(out, n, "%s%s%s", m & KM_CTRL ? (file ? "ctrl+" : "Ctrl+") : "",
             m & KM_SHIFT ? (file ? "shift+" : "Shift+") : "", m & KM_ALT ? (file ? "alt+" : "Alt+") : "");
}

void keys_format(const key_input *in, char *out, size_t n) {
    char pre[32];
    mods_prefix(in->mods, pre, sizeof pre, 1);
    if (in->kind == KIN_KEY) {
        const char *name = SDL_GetKeyName(in->key);
        if (name && name[0] && SDL_GetKeyFromName(name) == in->key)
            snprintf(out, n, "%skey:%s", pre, name);
        else
            snprintf(out, n, "%skey:0x%X", pre, (unsigned)in->key);
        return;
    }
    for (int i = 0; i < N_MOUSE_IN; i++)
        if (MOUSE_IN[i].kind == in->kind) {
            snprintf(out, n, "%s%s", pre, MOUSE_IN[i].tok);
            return;
        }
    snprintf(out, n, "none");
}

void keys_name(const key_input *in, const sf_i18n *i18n, char *out, size_t n) {
    char pre[32];
    mods_prefix(in->mods, pre, sizeof pre, 0);
    if (in->kind == KIN_KEY) {
        const char *name = SDL_GetKeyName(in->key);
        if (name && name[0]) snprintf(out, n, "%s%s", pre, name);
        else snprintf(out, n, "%s0x%X", pre, (unsigned)in->key);
        return;
    }
    for (int i = 0; i < N_MOUSE_IN; i++)
        if (MOUSE_IN[i].kind == in->kind) {
            snprintf(out, n, "%s%s", pre, sf_tr(i18n, MOUSE_IN[i].tr, MOUSE_IN[i].label));
            return;
        }
    snprintf(out, n, "-");
}

int keys_load(const char *path) {
    keys_ready();
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    int seen[KA_COUNT] = { 0 };
    char line[256];
    while (fgets(line, sizeof line, f)) {
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' '))
            line[--len] = 0;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p || *p == '#') continue;
        char *sp = p;
        while (*sp && *sp != ' ' && *sp != '\t') sp++;
        if (!*sp) continue;
        *sp++ = 0;
        while (*sp == ' ' || *sp == '\t') sp++;
        int a = -1;
        for (int i = 0; i < KA_COUNT && a < 0; i++)
            if (!strcmp(p, ACTIONS[i].id)) a = i;
        if (a < 0) continue; /* an action this build does not know */
        if (!seen[a]) g_keys[a][0] = g_keys[a][1] = (key_input){ KIN_NONE, 0, 0 };
        if (!strcmp(sp, "none")) { seen[a] = seen[a] ? seen[a] : 1; continue; }
        key_input in;
        if (seen[a] < 2 && keys_parse(sp, &in)) g_keys[a][seen[a]++] = in;
        else if (!seen[a]) seen[a] = 1;
    }
    fclose(f);
    return 0;
}

int keys_store(const char *path) {
    keys_ready();
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "# OpenSF key bindings (ESC menu, Key Bindings). One input per line:\n"
               "# <action> <input>, at most two per action; \"<action> none\" = unbound.\n"
               "# Inputs: [ctrl+][shift+][alt+] then key:<SDL key name>, wheel_up, wheel_down,\n"
               "# wheel_left, wheel_right, mouse_middle, mouse_x1 or mouse_x2.\n");
    for (int a = 0; a < KA_COUNT; a++) {
        int any = 0;
        for (int s = 0; s < 2; s++) {
            if (g_keys[a][s].kind == KIN_NONE) continue;
            char tok[96];
            keys_format(&g_keys[a][s], tok, sizeof tok);
            fprintf(f, "%s %s\n", ACTIONS[a].id, tok);
            any = 1;
        }
        if (!any) fprintf(f, "%s none\n", ACTIONS[a].id);
    }
    return fclose(f) == 0 ? 0 : -1;
}

static int is_mod_key(SDL_Keycode k) {
    return k == SDLK_LCTRL || k == SDLK_RCTRL || k == SDLK_LSHIFT || k == SDLK_RSHIFT ||
           k == SDLK_LALT || k == SDLK_RALT || k == SDLK_LGUI || k == SDLK_RGUI;
}

static uint8_t mods_of(SDL_Keymod m) {
    return (uint8_t)((m & SDL_KMOD_CTRL ? KM_CTRL : 0) | (m & SDL_KMOD_SHIFT ? KM_SHIFT : 0) |
                     (m & SDL_KMOD_ALT ? KM_ALT : 0));
}

int keys_from_event(const SDL_Event *ev, key_input *out) {
    key_input in = { KIN_NONE, 0, 0 };
    if (ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_KEY_UP) {
        in.kind = KIN_KEY;
        in.key = ev->key.key;
        in.mods = is_mod_key(ev->key.key) ? 0 : mods_of(ev->key.mod);
        if (in.key == SDLK_UNKNOWN) return 0;
    } else if (ev->type == SDL_EVENT_MOUSE_WHEEL) {
        int y = ev->wheel.integer_y, x = ev->wheel.integer_x;
        if (ev->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) { y = -y; x = -x; }
        in.kind = y > 0 ? KIN_WHEEL_UP : y < 0 ? KIN_WHEEL_DOWN
                : x > 0 ? KIN_WHEEL_RIGHT : x < 0 ? KIN_WHEEL_LEFT : KIN_NONE;
        in.mods = mods_of(SDL_GetModState());
    } else if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        in.kind = ev->button.button == SDL_BUTTON_MIDDLE ? KIN_MOUSE_MIDDLE
                : ev->button.button == SDL_BUTTON_X1 ? KIN_MOUSE_X1
                : ev->button.button == SDL_BUTTON_X2 ? KIN_MOUSE_X2 : KIN_NONE;
        in.mods = mods_of(SDL_GetModState());
    }
    if (in.kind == KIN_NONE) return 0;
    *out = in;
    return 1;
}

int keys_hits(const key_input *in, uint8_t hit[KA_COUNT]) {
    keys_ready();
    int n = 0;
    memset(hit, 0, KA_COUNT);
    for (int pass = 0; pass < 2 && !n; pass++) { /* exact modifiers, then none */
        if (pass && !in->mods) break;
        key_input want = *in;
        if (pass) want.mods = 0;
        for (int a = 0; a < KA_COUNT; a++)
            for (int s = 0; s < 2; s++)
                if (!hit[a] && keys_eq(&g_keys[a][s], &want)) {
                    hit[a] = 1;
                    n++;
                }
    }
    return n;
}

int keys_event_hits(const SDL_Event *ev, uint8_t hit[KA_COUNT]) {
    key_input in;
    if (!keys_from_event(ev, &in)) {
        memset(hit, 0, KA_COUNT);
        return 0;
    }
    return keys_hits(&in, hit);
}

/* Keys the event stream says are down, besides the keyboard state: lets a test push
 * KEY_DOWN / KEY_UP events (the offscreen driver has no keyboard) and follows real ones. */
static bool g_ev_down[SDL_SCANCODE_COUNT];

void keys_note_event(const SDL_Event *ev) {
    if (ev->type != SDL_EVENT_KEY_DOWN && ev->type != SDL_EVENT_KEY_UP) return;
    if (ev->key.scancode > 0 && ev->key.scancode < SDL_SCANCODE_COUNT)
        g_ev_down[ev->key.scancode] = ev->type == SDL_EVENT_KEY_DOWN;
}

int keys_held(int a) {
    keys_ready();
    if (a < 0 || a >= KA_COUNT) return 0;
    const bool *ks = SDL_GetKeyboardState(NULL);
    SDL_MouseButtonFlags mb = SDL_GetMouseState(NULL, NULL);
    for (int s = 0; s < 2; s++) {
        const key_input *in = &g_keys[a][s];
        if (in->kind == KIN_KEY) {
            SDL_Scancode sc = SDL_GetScancodeFromKey(in->key, NULL);
            if (sc != SDL_SCANCODE_UNKNOWN && ((ks && ks[sc]) || g_ev_down[sc])) return 1;
        }
        if ((in->kind == KIN_MOUSE_MIDDLE && (mb & SDL_BUTTON_MMASK)) ||
            (in->kind == KIN_MOUSE_X1 && (mb & SDL_BUTTON_X1MASK)) ||
            (in->kind == KIN_MOUSE_X2 && (mb & SDL_BUTTON_X2MASK)))
            return 1;
    }
    return 0;
}

int keys_conflict(int a, int slot) {
    keys_ready();
    const key_input *in = &g_keys[a][slot];
    if (in->kind == KIN_NONE) return -1;
    for (int b = 0; b < KA_COUNT; b++)
        if (b != a && (keys_eq(&g_keys[b][0], in) || keys_eq(&g_keys[b][1], in))) return b;
    return -1;
}

int keys_spell_cycle(const sf_game *g, int sel, int step) {
    enum { N = SF_PSTAT_NQUICK + 1 }; /* the eight slots, then the plain attack */
    int cur = SF_PSTAT_NQUICK;
    for (int q = 0; q < SF_PSTAT_NQUICK && sel >= 0; q++)
        if (g->ps.quick[q] == sel) { cur = q; break; }
    for (int i = 1; i <= N; i++) {
        int q = ((cur + step * i) % N + N) % N;
        int sp = q == SF_PSTAT_NQUICK ? -1 : g->ps.quick[q];
        if (q != SF_PSTAT_NQUICK && !game_spell_ok(g, sp)) continue;
        if (sp != sel) return sp;
    }
    return sel;
}

/* ---- the page ----
 * Drawn like the ESC menu: the same see-through dark red box and thin frame,
 * the game's font, white text, yellow under the cursor. */

enum { KP_W = 600, KP_ROW = 16, KP_PER = 22, KP_C1 = 248, KP_C2 = 424, KP_CW = 164,
       KP_H = 8 + 20 + KP_PER * KP_ROW + 6 + 16 + 20 + 8,
       KP_PAGES = (KA_COUNT + KP_PER - 1) / KP_PER };

typedef struct { const char *t; int x, code, on; } kp_btn;

void keys_page_open(void) {
    keys_ready();
    g_kui.open = 1;
    g_kui.page = 0;
    g_kui.cap_a = -1;
    g_kui.cap_mod = 0;
}

void keys_page_close(int store) {
    if (store && g_kui.dirty && keys_store(KEYS_FILE) == 0) g_kui.dirty = 0;
    g_kui.open = 0;
    g_kui.cap_a = -1;
    g_kui.cap_mod = 0;
}

static void kp_label(char *out, size_t n, const sf_i18n *i18n, int a) {
    const key_action *k = &ACTIONS[a];
    if (k->flags & KF_INERT)
        snprintf(out, n, "%s %s", sf_tr(i18n, k->tr, k->label), sf_tr(i18n, "ui.k_later", "(later)"));
    else
        snprintf(out, n, "%s", sf_tr(i18n, k->tr, k->label));
}

int keys_page_walk(sf_surface *s, const sf_i18n *i18n, int mx, int my, int *slot) {
    keys_ready();
    const uint32_t WHITE = 0xFFFFFFFFu, GREY = 0xFF807870u, HOT = 0xFFFFE070u, RED = 0xFFE05050u,
                   FRAME = 0xFF8A8070u, CELL = 0xFF4A3830u;
    int x0 = (SCREEN_W - KP_W) / 2, y0 = (SCREEN_H - KP_H) / 2, hit = -1;
    if (g_kui.page < 0) g_kui.page = 0;
    if (g_kui.page >= KP_PAGES) g_kui.page = KP_PAGES - 1;
    if (s) {
        for (int y = y0; y < y0 + KP_H; y++)
            for (int x = x0; x < x0 + KP_W; x++) {
                uint32_t *p = &s->px[y * s->pitch + x];
                *p = 0xFF000000u | (((*p & 0xFCFCFCu) >> 2) + 0x1C0804u);
            }
        stroke_rect(s, x0, y0, KP_W, KP_H, FRAME);
        const char *t = sf_tr(i18n, "ui.k_title", "Key Bindings");
        draw_text(s, x0 + (KP_W - text_px_width(t)) / 2, y0 + 8, t, WHITE);
        fill_rect(s, x0 + 8, y0 + 25, KP_W - 16, 1, FRAME);
    }
    int ry0 = y0 + 8 + 20;
    for (int i = 0; i < KP_PER; i++) {
        int a = g_kui.page * KP_PER + i;
        if (a >= KA_COUNT) break;
        int y = ry0 + i * KP_ROW;
        int inert = (ACTIONS[a].flags & KF_INERT) != 0;
        if (s) {
            char lbl[128];
            kp_label(lbl, sizeof lbl, i18n, a);
            draw_text(s, x0 + 12, y + 2, lbl, inert ? GREY : WHITE);
        }
        for (int c = 0; c < 2; c++) {
            int cx = x0 + (c ? KP_C2 : KP_C1);
            int over = mx >= cx && mx < cx + KP_CW && my >= y + 1 && my < y + KP_ROW - 1;
            if (over) {
                hit = a;
                if (slot) *slot = c;
            }
            if (!s) continue;
            int cap = g_kui.cap_a == a && g_kui.cap_slot == c;
            char name[96];
            uint32_t col = inert ? GREY : WHITE;
            if (cap) {
                snprintf(name, sizeof name, "%s", sf_tr(i18n, "ui.k_press", "Press a key..."));
                col = HOT;
                fill_rect(s, cx, y + 1, KP_CW, KP_ROW - 2, 0xFF5A3020u);
            } else {
                keys_name(&g_keys[a][c], i18n, name, sizeof name);
                if (g_keys[a][c].kind == KIN_NONE) name[0] = 0; /* "-" is the minus key's */
                if (keys_conflict(a, c) >= 0) col = RED;
                if (over) col = HOT;
            }
            stroke_rect(s, cx, y + 1, KP_CW, KP_ROW - 2, over || cap ? FRAME : CELL);
            while (text_px_width(name) > KP_CW - 8 && strlen(name) > 1) name[strlen(name) - 1] = 0;
            draw_text(s, cx + 4, y + 2, name, col);
        }
    }
    /* the warning, or how it works */
    int ny = ry0 + KP_PER * KP_ROW + 6;
    if (s) {
        char note[512];
        uint32_t col = GREY;
        int ca = -1, cs = 0, cb = -1;
        for (int k = -1; k < KA_COUNT && cb < 0; k++) { /* the last one changed first */
            int a = k < 0 ? g_kui_last : k;
            if (a < 0) continue;
            for (int c = 0; c < 2 && cb < 0; c++)
                if ((cb = keys_conflict(a, c)) >= 0) { ca = a; cs = c; }
        }
        if (g_kui.cap_a >= 0) {
            snprintf(note, sizeof note, "%s", sf_tr(i18n, "ui.k_hint_cap",
                     "Key, wheel (with Ctrl/Shift/Alt) or mouse button 3-5 - ESC: cancel"));
            col = HOT;
        } else if (cb >= 0) {
            char in[96], la[128], lb[128];
            keys_name(&g_keys[ca][cs], i18n, in, sizeof in);
            kp_label(la, sizeof la, i18n, ca);
            kp_label(lb, sizeof lb, i18n, cb);
            snprintf(note, sizeof note, "%s %s: %s / %s", sf_tr(i18n, "ui.k_twice", "Used twice:"),
                     in, la, lb);
            col = RED;
        } else {
            snprintf(note, sizeof note, "%s", sf_tr(i18n, "ui.k_hint",
                     "Click: change - Right click: clear - ESC: back"));
        }
        while (text_px_width(note) > KP_W - 24 && strlen(note) > 1) note[strlen(note) - 1] = 0;
        draw_text(s, x0 + 12, ny + 2, note, col);
    }
    /* the buttons: page back and on, the defaults, back to the menu */
    int by = ny + 16 + 4;
    char pg[16];
    snprintf(pg, sizeof pg, "%d/%d", g_kui.page + 1, KP_PAGES);
    const char *prev = sf_tr(i18n, "ui.k_prev", "< PREV"), *next = sf_tr(i18n, "ui.k_next", "NEXT >");
    const char *defs = sf_tr(i18n, "ui.k_defaults", "Restore Defaults");
    const char *back = sf_tr(i18n, "ui.k_back", "Back");
    kp_btn B[4];
    int bx = x0 + 12;
    B[0] = (kp_btn){ prev, bx, KP_PREV, g_kui.page > 0 };
    bx += text_px_width(prev) + 12;
    int pgx = bx;
    bx += text_px_width(pg) + 12;
    B[1] = (kp_btn){ next, bx, KP_NEXT, g_kui.page < KP_PAGES - 1 };
    int rx = x0 + KP_W - 12 - text_px_width(back);
    B[3] = (kp_btn){ back, rx, KP_BACK, 1 };
    rx -= 24 + text_px_width(defs);
    B[2] = (kp_btn){ defs, rx, KP_DEFAULTS, 1 };
    if (s) {
        fill_rect(s, x0 + 8, by - 3, KP_W - 16, 1, FRAME);
        draw_text(s, pgx, by + 3, pg, WHITE);
    }
    for (int i = 0; i < 4; i++) {
        int w = text_px_width(B[i].t);
        int over = B[i].on && mx >= B[i].x - 4 && mx < B[i].x + w + 4 && my >= by && my < by + 18;
        if (over) hit = B[i].code;
        if (s) draw_text(s, B[i].x, by + 3, B[i].t, !B[i].on ? GREY : over ? HOT : WHITE);
    }
    return hit;
}

static void kp_bind(key_input in) {
    int a = g_kui.cap_a, c = g_kui.cap_slot;
    if (a < 0) return;
    if (keys_eq(&g_keys[a][!c], &in)) g_keys[a][!c] = (key_input){ KIN_NONE, 0, 0 };
    g_keys[a][c] = in;
    g_kui.dirty = 1;
    g_kui_last = a;
    g_kui.cap_a = -1;
    g_kui.cap_mod = 0;
}

int keys_page_event(const SDL_Event *ev, const sf_i18n *i18n, int mx, int my) {
    key_input in;
    if (g_kui.cap_a >= 0) { /* waiting for the new input */
        if (ev->type == SDL_EVENT_KEY_DOWN) {
            if (ev->key.repeat) return 0;
            if (ev->key.key == SDLK_ESCAPE) { g_kui.cap_a = -1; g_kui.cap_mod = 0; return 0; }
            if (is_mod_key(ev->key.key)) { g_kui.cap_mod = ev->key.key; return 0; }
            if (keys_from_event(ev, &in)) kp_bind(in);
        } else if (ev->type == SDL_EVENT_KEY_UP) {
            /* a modifier pressed and let go by itself is the input */
            if (g_kui.cap_mod && ev->key.key == g_kui.cap_mod)
                kp_bind((key_input){ KIN_KEY, 0, g_kui.cap_mod });
        } else if (ev->type == SDL_EVENT_MOUSE_WHEEL) {
            if (keys_from_event(ev, &in)) kp_bind(in);
        } else if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            if (keys_from_event(ev, &in)) kp_bind(in);
            else { g_kui.cap_a = -1; g_kui.cap_mod = 0; } /* left or right: never mind */
        }
        return 0;
    }
    if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_ESCAPE) return 1;
    if (ev->type == SDL_EVENT_MOUSE_WHEEL && keys_from_event(ev, &in)) {
        if (in.kind == KIN_WHEEL_UP && g_kui.page > 0) g_kui.page--;
        if (in.kind == KIN_WHEEL_DOWN && g_kui.page < KP_PAGES - 1) g_kui.page++;
        return 0;
    }
    if (ev->type != SDL_EVENT_MOUSE_BUTTON_DOWN) return 0;
    int slot = 0, r = keys_page_walk(NULL, i18n, mx, my, &slot);
    int left = ev->button.button == SDL_BUTTON_LEFT, right = ev->button.button == SDL_BUTTON_RIGHT;
    if (r >= 0 && left) {
        g_kui.cap_a = r;
        g_kui.cap_slot = slot;
        g_kui.cap_mod = 0;
    } else if (r >= 0 && right && g_keys[r][slot].kind != KIN_NONE) {
        g_keys[r][slot] = (key_input){ KIN_NONE, 0, 0 };
        g_kui.dirty = 1;
    } else if (left && r == KP_PREV) {
        g_kui.page--;
    } else if (left && r == KP_NEXT) {
        g_kui.page++;
    } else if (left && r == KP_DEFAULTS) {
        keys_defaults();
        g_kui.dirty = 1;
        g_kui_last = -1;
    } else if (left && r == KP_BACK) {
        return 1;
    }
    return 0;
}
