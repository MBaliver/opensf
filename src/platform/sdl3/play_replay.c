#include "play_replay.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* click = move at T, press at T + CLICK_PRESS_MS, release CLICK_HOLD_MS later; key = press at T,
 * release KEY_HOLD_MS later (the original ignores shorter presses). run_original.sh uses the same. */
enum { CLICK_PRESS_MS = 300, CLICK_HOLD_MS = 150, KEY_HOLD_MS = 150 };

enum { OP_MOVE, OP_DOWN, OP_UP, OP_KEYDOWN, OP_KEYUP, OP_SHOT, OP_END, OP_TEXT };

typedef struct { int64_t ms; int op, a, b; char name[48]; } rp_ev;

struct sf_replay {
    rp_ev *ev;
    int n, cap, next;
    int mx, my;    /* last position, 640x480 game coordinates */
    char shot[48]; /* pending shot name */
    int shift;     /* a Shift key is held (the key events' mod) */
    char dir[512]; /* OPENSF_REPLAY_OUT or "." */
    int menu;      /* drives the title and the character select */
};

static void add(sf_replay *r, int64_t ms, int op, int a, int b, const char *name) {
    if (r->n == r->cap) {
        int c = r->cap ? r->cap * 2 : 64;
        rp_ev *e = realloc(r->ev, (size_t)c * sizeof *e);
        if (!e) return;
        r->ev = e;
        r->cap = c;
    }
    rp_ev *e = &r->ev[r->n++];
    memset(e, 0, sizeof *e);
    e->ms = ms; e->op = op; e->a = a; e->b = b;
    if (name) snprintf(e->name, sizeof e->name, "%s", name);
}

static int button_of(const char *s) { return s[0] == 'r' || s[0] == 'R' ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT; }

/* Key names as xdotool spells them (what run_original.sh sends), to SDL keycodes. */
static SDL_Keycode key_of(const char *s) {
    static const struct { const char *n; SDL_Keycode k; } T[] = {
        { "Escape", SDLK_ESCAPE }, { "Return", SDLK_RETURN }, { "space", SDLK_SPACE }, { "Tab", SDLK_TAB },
        { "Shift_L", SDLK_LSHIFT }, { "Control_L", SDLK_LCTRL }, { "Alt_L", SDLK_LALT }, { "Caps_Lock", SDLK_CAPSLOCK },
        { "Left", SDLK_LEFT }, { "Right", SDLK_RIGHT }, { "Up", SDLK_UP }, { "Down", SDLK_DOWN },
        { "Scroll_Lock", SDLK_SCROLLLOCK }, { "Delete", SDLK_DELETE }, { "BackSpace", SDLK_BACKSPACE }, { "Prior", SDLK_PAGEUP }, { "Next", SDLK_PAGEDOWN }, { "Home", SDLK_HOME },
    };
    for (size_t i = 0; i < sizeof T / sizeof *T; i++)
        if (!strcmp(s, T[i].n)) return T[i].k;
    if (s[0] == 'F' && s[1] >= '1' && s[1] <= '9') return SDLK_F1 + (SDL_Keycode)(atoi(s + 1) - 1);
    if (s[0] && !s[1]) return (SDL_Keycode)tolower((unsigned char)s[0]);
    return SDLK_UNKNOWN;
}

sf_replay *replay_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "replay: cannot read %s\n", path); return NULL; }
    sf_replay *r = calloc(1, sizeof *r);
    if (!r) { fclose(f); return NULL; }
    const char *out = getenv("OPENSF_REPLAY_OUT");
    snprintf(r->dir, sizeof r->dir, "%s", out && out[0] ? out : ".");
    char line[256];
    int ln = 0, bad = 0;
    long long last = 0;
    while (fgets(line, sizeof line, f)) {
        ln++;
        char *h = strchr(line, '#');
        if (h) *h = 0;
        long long t;
        char op[24] = "", s1[48] = "", s2[48] = "", s3[8] = "";
        int n = sscanf(line, "%lld %23s %47s %47s %7s", &t, op, s1, s2, s3);
        if (n < 1) continue;
        if (n < 2 || t < last) { fprintf(stderr, "replay: %s:%d: bad or out-of-order line\n", path, ln); bad = 1; break; }
        last = t;
        int x = atoi(s1), y = atoi(s2);
        if (!strcmp(op, "move") && n >= 4) add(r, t, OP_MOVE, x, y, NULL);
        else if (!strcmp(op, "click") && n >= 4) {
            int bt = button_of(s3);
            add(r, t, OP_MOVE, x, y, NULL);
            add(r, t + CLICK_PRESS_MS, OP_DOWN, bt, 0, NULL);
            add(r, t + CLICK_PRESS_MS + CLICK_HOLD_MS, OP_UP, bt, 0, NULL);
        } else if (!strcmp(op, "down")) add(r, t, OP_DOWN, button_of(s1), 0, NULL);
        else if (!strcmp(op, "up")) add(r, t, OP_UP, button_of(s1), 0, NULL);
        else if ((!strcmp(op, "key") || !strcmp(op, "keydown") || !strcmp(op, "keyup")) && n >= 3) {
            SDL_Keycode k = key_of(s1);
            if (k == SDLK_UNKNOWN) { fprintf(stderr, "replay: %s:%d: unknown key %s\n", path, ln, s1); bad = 1; break; }
            if (strcmp(op, "keyup")) add(r, t, OP_KEYDOWN, (int)k, 0, s1); /* the name keeps the case a menu types */
            if (!strcmp(op, "key")) add(r, t + KEY_HOLD_MS, OP_KEYUP, (int)k, 0, NULL);
            else if (!strcmp(op, "keyup")) add(r, t, OP_KEYUP, (int)k, 0, NULL);
        } else if (!strcmp(op, "shot") && n >= 3) add(r, t, OP_SHOT, 0, 0, s1);
        else if (!strcmp(op, "end")) /* OPENSF_REPLAY_END_EXTRA=MS: keep running after `end`, as the original does until run_original.sh stops it */
            add(r, t + (getenv("OPENSF_REPLAY_END_EXTRA") ? atoll(getenv("OPENSF_REPLAY_END_EXTRA")) : 0), OP_END, 0, 0, NULL);
        else if (!strcmp(op, "text") && n >= 3) { /* typed text (SDL text input); '_' stands for a space */
            for (char *c = s1; *c; c++) if (*c == '_') *c = ' ';
            add(r, t, OP_TEXT, 0, 0, s1);
        }
        else { fprintf(stderr, "replay: %s:%d: unknown op '%s'\n", path, ln, op); bad = 1; break; }
    }
    fclose(f);
    if (bad) { replay_free(r); return NULL; }
    for (int i = 1; i < r->n; i++) /* click and key expand to later times: insertion sort, stable */
        for (int j = i; j > 0 && r->ev[j - 1].ms > r->ev[j].ms; j--) {
            rp_ev t = r->ev[j]; r->ev[j] = r->ev[j - 1]; r->ev[j - 1] = t;
        }
    fprintf(stderr, "replay: %s: %d events\n", path, r->n);
    return r;
}

int replay_step(sf_replay *r, int64_t ms, SDL_Window *win, SDL_Renderer *ren, int ox, int oy) {
    while (r->next < r->n && r->ev[r->next].ms <= ms) {
        const rp_ev *e = &r->ev[r->next++];
        SDL_Event ev;
        SDL_zero(ev);
        float wx = 0, wy = 0;
        switch (e->op) {
        case OP_MOVE:
            r->mx = e->a; r->my = e->b;
            SDL_RenderCoordinatesToWindow(ren, (float)(e->a + ox), (float)(e->b + oy), &wx, &wy);
            SDL_WarpMouseInWindow(win, wx, wy); /* what SDL_GetMouseState reads */
            ev.type = SDL_EVENT_MOUSE_MOTION;
            ev.motion.x = wx; ev.motion.y = wy;
            SDL_PushEvent(&ev);
            break;
        case OP_DOWN:
        case OP_UP:
            SDL_RenderCoordinatesToWindow(ren, (float)(r->mx + ox), (float)(r->my + oy), &wx, &wy);
            ev.type = e->op == OP_DOWN ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            ev.button.button = (Uint8)e->a; ev.button.down = e->op == OP_DOWN; ev.button.clicks = 1;
            ev.button.x = wx; ev.button.y = wy;
            SDL_PushEvent(&ev);
            break;
        case OP_KEYDOWN:
        case OP_KEYUP:
            ev.type = e->op == OP_KEYDOWN ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            ev.key.key = (SDL_Keycode)e->a;
            ev.key.scancode = SDL_GetScancodeFromKey(ev.key.key, NULL);
            ev.key.down = e->op == OP_KEYDOWN;
            if (e->a == SDLK_LSHIFT || e->a == SDLK_RSHIFT) r->shift = e->op == OP_KEYDOWN;
            ev.key.mod = r->shift ? SDL_KMOD_SHIFT : 0;
            SDL_PushEvent(&ev);
            if (r->menu && e->op == OP_KEYDOWN && e->name[0] > 32 && e->name[0] < 127 && !e->name[1]) { /* a typed character: what the name box reads */
                SDL_Event te;
                SDL_zero(te);
                te.type = SDL_EVENT_TEXT_INPUT;
                te.text.text = e->name;
                SDL_PushEvent(&te);
            }
            break;
        case OP_TEXT:
            ev.type = SDL_EVENT_TEXT_INPUT;
            ev.text.text = e->name;
            SDL_PushEvent(&ev);
            break;
        case OP_SHOT:
            snprintf(r->shot, sizeof r->shot, "%s", e->name);
            break;
        case OP_END:
            return 1;
        }
        fprintf(stderr, "replay: t=%lld op=%d (%d,%d)\n", (long long)e->ms, e->op, e->a, e->b);
    }
    return 0;
}

static void write_ppm(const char *dir, const char *name, const uint32_t *fb, int fb_w, int ox, int oy) {
    char path[640];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "replay: cannot write %s\n", path); return; }
    fprintf(f, "P6\n640 480\n255\n");
    for (int y = 0; y < 480; y++)
        for (int x = 0; x < 640; x++) {
            uint32_t p = fb[(size_t)(y + oy) * (size_t)fb_w + (size_t)(x + ox)];
            unsigned char c[3] = { (unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p };
            fwrite(c, 1, 3, f);
        }
    fclose(f);
    fprintf(stderr, "replay: shot %s\n", path);
}

/* A shot also writes the 5 frames before (NAME_m1..) and after (NAME_p1..): the original's picture is taken
 * from the outside, on the event's tick or a few later, so the comparison picks the closest of them. */
enum { REPLAY_NEAR_MAX = 40 }; /* OPENSF_REPLAY_NEAR=N: more of them, for a picture taken late on a busy machine */
int replay_shot(sf_replay *r, const uint32_t *fb, int fb_w, int ox, int oy) {
    static uint32_t *ring[REPLAY_NEAR_MAX]; /* the last frames' 640 x 480 windows */
    static int nring;                   /* frames seen */
    static char post[48];
    static int post_k;
    static int near;
    if (!near) {
        near = getenv("OPENSF_REPLAY_NEAR") ? atoi(getenv("OPENSF_REPLAY_NEAR")) : 5;
        near = near < 1 ? 1 : near > REPLAY_NEAR_MAX ? REPLAY_NEAR_MAX : near;
    }
    char nm[64];
    int hit = 0, same = 0;
    if (post[0] && nring && ring[(nring - 1) % near]) {
        const uint32_t *p = ring[(nring - 1) % near];
        int y = 0;
        while (y < 480 && !memcmp(p + (size_t)y * 640, fb + (size_t)(y + oy) * (size_t)fb_w + (size_t)ox, 640 * sizeof *p)) y++;
        same = y == 480;
    }
    if (post[0] && !same) {
        snprintf(nm, sizeof nm, "%s_p%d", post, ++post_k);
        write_ppm(r->dir, nm, fb, fb_w, ox, oy);
        if (post_k == near) post[0] = 0;
    }
    if (r->shot[0]) {
        write_ppm(r->dir, r->shot, fb, fb_w, ox, oy);
        for (int k = 1; k <= near && k <= nring; k++) {
            const uint32_t *p = ring[(nring - k) % near];
            if (!p) continue;
            snprintf(nm, sizeof nm, "%s_m%d", r->shot, k);
            write_ppm(r->dir, nm, p, 640, 0, 0);
        }
        snprintf(post, sizeof post, "%s", r->shot);
        post_k = 0;
        r->shot[0] = 0;
        hit = 1;
    }
    /* two frames a tick: one alike the last is not a neighbour */
    if (nring && ring[(nring - 1) % near]) {
        const uint32_t *p = ring[(nring - 1) % near];
        int y = 0;
        while (y < 480 && !memcmp(p + (size_t)y * 640, fb + (size_t)(y + oy) * (size_t)fb_w + (size_t)ox, 640 * sizeof *p)) y++;
        if (y == 480) return hit;
    }
    uint32_t **slot = &ring[nring % near];
    if (!*slot) *slot = malloc(640 * 480 * sizeof **slot);
    if (*slot)
        for (int y = 0; y < 480; y++)
            memcpy(*slot + (size_t)y * 640, fb + (size_t)(y + oy) * (size_t)fb_w + (size_t)ox, 640 * sizeof **slot);
    nring++;
    return hit;
}

void replay_free(sf_replay *r) {
    if (!r) return;
    free(r->ev);
    free(r);
}

/* The menus (Title Screen, Character Creation) run their own loops: the script is theirs from the first title tick on,
 * its clock is the menus' own ticks (33 ms each). */
static sf_replay *g_menu_rp;
static long g_menu_ticks;

void replay_menu_set(sf_replay *r) {
    g_menu_rp = r;
    if (r) r->menu = 1;
    /* OPENSF_REPLAY_MENU_AHEAD=N: the script clock starts N ticks in (run_osf.sh: 2; run_original.sh puts t = 0 at the
     * title object's tick 0, read from its memory) */
    if (r && getenv("OPENSF_REPLAY_MENU_AHEAD")) g_menu_ticks = atol(getenv("OPENSF_REPLAY_MENU_AHEAD"));
}
int replay_menu_active(void) { return g_menu_rp != NULL; }
int replay_menu_begin(SDL_Window *win, SDL_Renderer *ren, int ox, int oy) {
    if (!g_menu_rp) return 0;
    return replay_step(g_menu_rp, (int64_t)g_menu_ticks * 33, win, ren, ox, oy);
}
void replay_menu_tick(void) { g_menu_ticks++; }
void replay_menu_shot(const uint32_t *fb, int fb_w, int ox, int oy) {
    if (g_menu_rp && replay_shot(g_menu_rp, fb, fb_w, ox, oy)) fprintf(stderr, "replay: shot at menu tick %ld\n", g_menu_ticks);
}
