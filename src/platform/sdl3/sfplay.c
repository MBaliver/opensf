/* sfplay: simplified gameplay mockup over OpenSF's map, scenario, nav, audio, and sprite core.
 *
 *   sfplay                                       the title screen; finds or asks for the game folder (play_gamedir.c)
 *   sfplay [OPTIONS] GAMEDIR [SCENARIO_OR_MAP]   (default: 00000001 = Near the Remote Town)
 *   Options:
 *     --config FILE     load config file (default: ./opensf.cfg if present)
 *     --lang FILE       load localization file (overrides config lang.file)
 *     --fps N           0 = VSync (default), >0 = explicit FPS cap (e.g. 120, 144)
 *     --save FILE       start from an original save (Save/NNNN.Ssv): its scenario and
 *                       spawn point (unless SCENARIO_OR_MAP is given), max HP and equipment
 *     --crop OUT.png    headless render and exit
 *     --crop-vol OUT.png headless render with Volume Menu open and exit
 *     --crop-inv OUT.png headless render with Inventory Panel open and exit
 *     --crop-magic OUT.png / --crop-special OUT.png  the same with those windows open
 *     --crop-dlg OUT.png headless render talking to the first NPC whose script says something
 *     --crop-npc NAME   with --crop-dlg: talk to this NPC instead
 *     --crop-pick LIST  with --crop-dlg: then answer each box in turn, e.g. "x,x,1"
 *                       (a number picks that menu item, anything else just advances)
 *     --crop-cmd LIST   headless: issue script commands to the world before the picture,
 *                       e.g. "DRAWQUESTNAME,3" ("TICK,n" runs n script ticks,
 *                       "KILL,n" fells scenario enemy n)
 *     --crop-missions OUT.png headless render with the Mission List open
 *     --crop-mission N  with --crop-missions: with mission N's text up
 *     --crop-help OUT.png N headless render with page N of the Help open
 *     --crop-staff OUT.png T headless render of the credits at tick T
 *     --crop-confirm OUT.png headless render with the ESC exit confirm dialog open
 *     --crop-epilogue OUT.png headless render of the epilogue screen
 *     --crop-endgame OUT.png  headless render of the final photo and credits
 *     --replay FILE     scripted input at game-time ms (tools/difftest/README.md); its `shot` pictures go to
 *                       $OPENSF_REPLAY_OUT; the same file drives the original (tools/difftest/run_original.sh)
 *     --crop-osf OUT.png      headless render of the ESC menu's OpenSF Options page
 *     --crop-osf-tab N        with --crop-osf: its section N (0 General, 1 Interface, 2 Items, 3 Companion, 4 Camera)
 *     --test-extras     headless check of opensf-extras.cfg (written in the working folder) and the network override
 *     --crop-x NAME     with a crop: the OSF_EXTRAS switch NAME on (play.h; repeat for more)
 *     --crop-alt        with a crop: the "show drops" key held (needs --crop-x alt_tags); prints the tag under --crop-mx/my
 *     --crop-ctrl N     with a crop: a Ctrl+click (N = 2: Ctrl+Shift) at --crop-mx/my (needs --crop-x ctrl_move)
 *     --crop-sort LIST  with a crop: sort list LIST (0 backpack, 10..19 the storage tabs, 20 the warehouse) as the Sort button does
 *     --crop-autogold   with a crop: a settled gold drop under the player, then the walk-over pick-up (--crop-x auto_gold)
 *     --crop-text OUT.png     headless render of text samples: both faces, edge clipping, a translucent box
  *     --test-camera     headless check of the engine's scroll (cam.c), no game folder needed
 *     --test-input      headless check of the mouse input rules (hold-fire, the Warrior's two buttons, the hover walk); no game folder
 *     --test-input-live the mouse as SDL events in the running game: a tap, a hold, a bowgun held on an enemy
 *     --crop-at X,Y|enemy  with a crop: the player stands at world X,Y (or on the first live enemy)
 *     --crop-smooth     with a crop: "Smooth Camera" ON (the default is the engine's scroll)
 *     --hud-extras      with a crop: the five Interface switches hud_* ON (as --crop-x for each)
 *     --test-pick       with a crop: the mouse pick swept over the screen (sprite pixels in the Click Range box)
 *     --crop-range N    with a crop: the Click Range 0 (none) .. 4 (max)
 *     --crop-orig       with a crop: every OpenSF switch OFF (as the original)
 *     --test-flow F     test hook, no input needed: one second into the game
 *                       runs F = title (Save and Return to Title, YES),
 *                       exit (Save and Exit, YES), endgame (the finale) or esc (the ESC window holds
 *                       a toggle until it closes); warp (a door to the other test map, whose map
 *                       change rewrites the session's own save) or same (a door to the same map,
 *                       which does not)
 *     --crop-bar T PCT POP with a crop: the bottom bar T ticks after HP fell to PCT % (it starts full);
 *                       POP >= 0 puts the level digits at tick POP of their pop
 *     --crop-tab T      with a crop: the bar's CLOSE tab T ticks after a window opened (0x4088b0)
 *     --crop-bar-press K  with a crop: the bar's plate K just clicked (0 MENU, 1 STATUS, 2 ITEM; needs --crop-x bar_flash)
 *     --crop-pet M      with a crop: the companion's bag filled from the backpack: 0 its window, 1 in town, 3 and 4 the
 *                       notes over the bar (in town, back)
 *     --test-pet        with a crop and --save: headless check of the companion's bag, its trip and the sidecar (writes
 *                       pet-test.Ssv and .osx in the working folder)
 *     --test-script     headless checks of the script and AI rules on the shipped files (no window)
 *     --test-levelup    test hook: one second into the game the player levels up once (OPENSF_SFX_LOG=1 lists the sounds)
 *     --test-clock FPS  test hook: the game runs on a virtual clock of FPS frames a second for 10 s, the
 *                       player walking one way, and prints the ticks the world ran and the way walked
 *     --test-fall       with --test-clock: the player falls on tick 30 (the world must go on without him)
 *     --net-host        network play (phase 5): host a game (the title's ONLINE MODE > CREATE GAME); --net-bind IP limits the
 *                       interface (default every one, as the original), --net-port N (default 12648)
 *     --net-join IP     join the host at IP (ONLINE MODE > JOIN GAME). Without these the game is single player, unchanged
 *     --test-slot N     with --title: the Title Screen loads slot N by itself
 *     --crop-blood N    with a crop: the blood burst of a blow on the first enemy, N ticks old
 *     --test-click      with a crop: the right click's spell refusals and aiming (0x441c00, 0x449a40)
 *     --test-shield     with a crop: the player's hurt routine against each damage kind, shields on
 *     --crop-miss N     with a crop: the miss text (effect 20012) over the player and two enemies, N ticks old
 *     --crop-compass T  with a crop: the compass at tick T of its clock
 *                       (default: unfolded; -1 = gone)
 *     --crop-pstatus    with a crop: the companion's status, as TAB + click on it
 *     --crop-shots DIR  with a crop: also PrintScreen's and Pause's pictures into DIR
 *     --crop-icon       with a crop: the icon of weapon 80000098 at the corner, twice: the pattern's own palette,
 *                       then Item.Ibn common[14] (93) as the inventory draws it
 *     --crop-corpse K   with a crop: K = 1 the first enemy lies dead (death animation, last frame) with the
 *                       player just behind it (to its right); K = 2 the first enemy stands and the player lies fallen
 *                       (--crop-pose 4 N) just in front of it; both bodies are underlay cells (0x100, 0x20)
 *     --crop-enemy N    with a crop: stand by the scenario's Nth live enemy, cursor on it
 *     --crop-break N    with a crop: stand by the Nth bodiless enemy (an "Enemy Hole"), cursor on the
 *                       scenery that stands in for it; prints what the pick and the click resolve to
 *     --crop-break-order T  with --crop-break: TAB + click on the scenery, the companion fights T ticks
 *     --crop-lever ID T  with a crop: TAB + click on scenery object ID (a lever), T companion ticks
 *     --crop-break-hits K  with --crop-break: then K player blows on it, and --crop-break-ticks T
 *                       script ticks after; prints its HP and which pieces of scenery show
 *     --crop-bowgun     with a crop: wield the item bank's first bowgun
 *     --crop-keys OUT.png N  headless render of the ESC menu's Key Bindings page N (from 0)
 *     --crop-keys-cap ACTION with --crop-keys: that action's first cell waiting for an input
 *     --crop-bind ACTION INPUT  with a crop: bind INPUT (opensf-keys.cfg's syntax) to ACTION
 *     --crop-keys-file F with a crop: read the bindings from F (opensf-keys.cfg is not read)
 *     --crop-keys-save F with a crop: write the bindings, after --crop-bind, to F
 *     --crop-input LIST with a crop: feed these inputs (comma separated, the file's syntax,
 *                       e.g. "wheel_down,ctrl+wheel_up,key:F9") through the bindings first;
 *                       the spell bar's actions take effect, every action hit is printed;
 *                       with --crop-keys-cap: the inputs go to that action's cells instead
 *
 * Controls: every hotkey is an action of play_keys.c, rebound on the ESC
 * menu's Key Bindings page and kept in opensf-keys.cfg; the defaults are the
 * original's keys (I S M X N Q H V P B, 1..8 belt, F1..F8 spells, F9 attack,
 * CapsLock, Space, TAB/Ctrl/Shift held, PrintScreen, Pause, ScrollLock),
 * the wheel for the previous/next spell and OpenSF's extras (arrows, F10..F12,
 * - and =, PageUp/PageDown, Home, J, O). Fixed: left click (move, take, talk,
 * use the bar), right click (cast or attack), ESC (close a window, the menu)
 * and the keys inside dialogues and windows. */

#include <SDL3/SDL_main.h>
#include "play.h"
#include "geom.h"

#include <time.h>
#if defined(__GLIBC__)
#include <execinfo.h>
#endif
#include "play_keys.h"
#include "play_select.h"
#include "play_title.h"
#include "play_net.h"
#include "play_replay.h"
#include "play_endgame.h"
#include "play_gamedir.h"

int SCREEN_W = 640;
static int g_atk_starts; /* --test-input-live: the blows the click routine started */

/* Debug builds link AddressSanitizer, whose exit-time leak report is mostly
 * system libraries and reads like a crash to a player. ASAN_OPTIONS still
 * overrides this (detect_leaks=1 brings the report back). */
const char *__asan_default_options(void);
const char *__asan_default_options(void) { return "detect_leaks=0"; }


/* A unit step in the world toward screen direction `dir` (sf_world_dir8's:
 * 0 down, 2 right, 4 up, 6 left). */
/* Attacking or staggered: the player takes no new orders. */
#define P_BUSY(a) ((a) == P_ANIM_ATK || (a) == P_ANIM_HURT)
/* What the player does in one tick (SF_TICK_S = 33 ms). By default the engine's walk: trunc(W[r] * 20)
 * units a tick (run: twice that), the animation at floor(ticks * W[r]) frames, r from the walking
 * speed (0x450080, 0x4351f0; sf_pstat_walk_units / sf_pstat_walk_frame). "Fixed Walk Speed" on the
 * OpenSF Options page (g_opt.fixed_walk) brings back OpenSF's old walk and run strides (420 and 720
 * units a second) and animation paces (22, 24 and 20 frames a second), measured on elapsed time and
 * the same for every character; Increased-Power Mode then counts as the ratio of the two steps. */
#define PLAYER_WALK_STEP (420.0 * SF_TICK_S)
#define PLAYER_RUN_STEP (720.0 * SF_TICK_S)
#define PLAYER_WALK_FRAMES (22.0f * SF_TICK_S)
#define PLAYER_RUN_FRAMES (24.0f * SF_TICK_S)
#define PLAYER_IDLE_FRAMES (20.0f * SF_TICK_S)

/* The player's step this tick, in world units. */
static double player_stride(const sf_game *g, int running, double pw_walk) {
    if (OSF_OPT(fixed_walk)) return (running ? PLAYER_RUN_STEP : PLAYER_WALK_STEP) * pw_walk;
    return (double)sf_pstat_walk_units(g->walk_step, running, g->power_ticks != 0);
}

/* The walk or run animation after this tick's step: `*k` counts the ticks since the state began. */
static void player_walk_anim(const sf_game *g, sf_audio *au, int *panim, float *panim_t, int *k, int anim,
                             int running, float pw_walk) {
    if (*panim != anim) {
        *panim = anim;
        *panim_t = 0.0f;
        *k = 0;
    } else {
        (*k)++;
    }
    /* the footstep, clip 0 (0x4456d0): every 12th tick of the walk state, every 8th of the run's */
    if (*k % (running ? 8 : 12) == 0) audio_play_sfx(au, 0, 0.7f);
    if (OSF_OPT(fixed_walk))
        *panim_t += (running ? PLAYER_RUN_FRAMES : PLAYER_WALK_FRAMES) * pw_walk;
    else
        *panim_t = (float)sf_pstat_walk_frame(g->power_ticks ? SF_POWER_STEP : g->walk_step, *k);
}

static void dir8_world(int dir, double *wx, double *wy) {
    static const int sxs[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, sys[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
    /* screen = (0.15 (x - y), 0.10 (x + y)), as the camera follows the player */
    double sx = sxs[dir & 7] / 0.15, sy = sys[dir & 7] / 0.10;
    double dx = (sx + sy) / 2.0, dy = (sy - sx) / 2.0, n = sqrt(dx * dx + dy * dy);
    *wx = n > 0 ? dx / n : 0;
    *wy = n > 0 ? dy / n : 0;
}

/* The event an input would come as; returns the modifier state with it. */
static SDL_Keymod crop_event(const key_input *pin, SDL_Event *out) {
    const key_input in = *pin;
    SDL_Event ev;
    SDL_zero(ev);
    SDL_Keymod m = (SDL_Keymod)((in.mods & KM_CTRL ? SDL_KMOD_LCTRL : 0) |
                                (in.mods & KM_SHIFT ? SDL_KMOD_LSHIFT : 0) |
                                (in.mods & KM_ALT ? SDL_KMOD_LALT : 0));
    if (in.kind == KIN_KEY) {
        ev.type = SDL_EVENT_KEY_DOWN;
        ev.key.key = in.key;
        ev.key.mod = m;
        ev.key.down = true;
    } else if (in.kind >= KIN_WHEEL_UP && in.kind <= KIN_WHEEL_RIGHT) {
        ev.type = SDL_EVENT_MOUSE_WHEEL;
        ev.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
        ev.wheel.integer_y = in.kind == KIN_WHEEL_UP ? 1 : in.kind == KIN_WHEEL_DOWN ? -1 : 0;
        ev.wheel.integer_x = in.kind == KIN_WHEEL_RIGHT ? 1 : in.kind == KIN_WHEEL_LEFT ? -1 : 0;
        ev.wheel.y = (float)ev.wheel.integer_y;
        ev.wheel.x = (float)ev.wheel.integer_x;
    } else {
        ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        ev.button.button = in.kind == KIN_MOUSE_MIDDLE ? SDL_BUTTON_MIDDLE
                         : in.kind == KIN_MOUSE_X1 ? SDL_BUTTON_X1 : SDL_BUTTON_X2;
        ev.button.down = true;
    }
    *out = ev;
    return m;
}

/* --crop-input with --crop-keys-cap: the inputs as the page waiting for one
 * gets them, the modifiers pressed first and let go after, each into the
 * action's next cell. */
static void crop_feed_page(const char *list) {
    static const SDL_Keycode MODK[3] = { SDLK_LCTRL, SDLK_LSHIFT, SDLK_LALT };
    static const SDL_Keymod MODM[3] = { SDL_KMOD_LCTRL, SDL_KMOD_LSHIFT, SDL_KMOD_LALT };
    char buf[1024];
    int a = g_kui.cap_a, slot = 0;
    snprintf(buf, sizeof buf, "%s", list);
    for (char *tok = strtok(buf, ","); tok && a >= 0; tok = strtok(NULL, ",")) {
        key_input in;
        if (!keys_parse(tok, &in)) {
            fprintf(stderr, "input %s: not an input\n", tok);
            continue;
        }
        g_kui.cap_a = a;
        g_kui.cap_slot = slot;
        g_kui.cap_mod = 0;
        SDL_Event ev, mev;
        SDL_Keymod m = crop_event(&in, &ev), held = SDL_KMOD_NONE;
        for (int i = 0; i < 3; i++) /* the modifiers go down first */
            if (in.mods & (1 << i)) {
                SDL_zero(mev);
                mev.type = SDL_EVENT_KEY_DOWN;
                mev.key.key = MODK[i];
                mev.key.mod = held = (SDL_Keymod)(held | MODM[i]);
                SDL_SetModState(held);
                keys_page_event(&mev, NULL, -1, -1);
            }
        SDL_SetModState(m);
        keys_page_event(&ev, NULL, -1, -1);
        if (ev.type == SDL_EVENT_KEY_DOWN) { /* and up again: a lone modifier binds here */
            ev.type = SDL_EVENT_KEY_UP;
            ev.key.down = false;
            keys_page_event(&ev, NULL, -1, -1);
        }
        for (int i = 2; i >= 0; i--)
            if (in.mods & (1 << i)) {
                SDL_zero(mev);
                mev.type = SDL_EVENT_KEY_UP;
                mev.key.key = MODK[i];
                held = (SDL_Keymod)(held & ~MODM[i]);
                mev.key.mod = held;
                SDL_SetModState(held);
                keys_page_event(&mev, NULL, -1, -1);
            }
        SDL_SetModState(SDL_KMOD_NONE);
        char got[96];
        keys_format(&g_keys[a][slot], got, sizeof got);
        fprintf(stderr, "page: %s cell %d <- %s = %s%s\n", keys_action(a)->id, slot, tok, got,
                g_kui.cap_a < 0 ? "" : " (still waiting)");
        slot ^= 1;
    }
    g_kui.cap_a = -1;
}

/* --crop-input: each input made into the event it would be and put through
 * the bindings, as the event loop does; the spell bar's actions take effect.
 * Returns the selected spell after them. */
static int crop_feed_inputs(const sf_game *g, const char *list, int sel) {
    char buf[1024];
    snprintf(buf, sizeof buf, "%s", list);
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        key_input in;
        if (!keys_parse(tok, &in)) {
            fprintf(stderr, "input %s: not an input\n", tok);
            continue;
        }
        SDL_Event ev;
        SDL_Keymod m = crop_event(&in, &ev);
        SDL_SetModState(m); /* what the wheel and the buttons read */
        uint8_t hit[KA_COUNT];
        int n = keys_event_hits(&ev, hit);
        SDL_SetModState(SDL_KMOD_NONE);
        char names[512] = "";
        for (int a = 0; a < KA_COUNT; a++)
            if (hit[a]) {
                size_t l = strlen(names);
                snprintf(names + l, sizeof names - l, "%s%s", l ? " " : "", keys_action(a)->id);
            }
        if (hit[KA_SPELL_NEXT]) sel = keys_spell_cycle(g, sel, 1);
        else if (hit[KA_SPELL_PREV]) sel = keys_spell_cycle(g, sel, -1);
        for (int q = 0; q < SF_PSTAT_NQUICK; q++)
            if (hit[KA_SPELL1 + q] && game_spell_ok(g, g->ps.quick[q])) sel = g->ps.quick[q];
        if (hit[KA_ATTACK_SLOT]) sel = -1;
        fprintf(stderr, "input %s -> %s (selected spell %d)\n", tok, n ? names : "nothing", sel);
    }
    return sel;
}

/* What the original's bar is drawn over (render_set_prehud): the automap, the credits and the full-screen windows. */
typedef struct {
    sf_game *game;
    const char_assets *pl;
    const sf_item_bank *items;
    uint32_t weapon_layer;
    int32_t px, py;
    int mx, my;
} prehud_ctx;

static void prehud_draw(sf_surface *s, void *arg) {
    prehud_ctx *c = arg;
    game_map_reveal(c->game, c->px, c->py);
    draw_automap(s, c->game, c->px, c->py);
    g_win.mx = c->mx;
    g_win.my = c->my;
    g_win.mdown = (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) != 0;
    draw_windows(s, c->game, c->pl, c->weapon_layer);
    draw_card_game(s, c->game, c->pl, c->weapon_layer);
}

/* The camera. Default: the engine's scroll, the player's pixel minus the screen point he stands on (cam.h),
 * no clamp and no easing. "Smooth Camera" on: OpenSF's own, eased and kept inside the map. */
static void cam_snap_px(sf_camera *c, double px_f, double py_f, int map_w, int map_h) {
    if (g_opt.smooth_cam) sf_cam_snap(c, (px_f - py_f) * 0.15, (px_f + py_f) * 0.10, map_w, map_h);
    else sf_cam_orig_aim(c, (int32_t)llround(px_f), (int32_t)llround(py_f));
}

/* The engine's view mode (0x416fb0): a window in the right half puts the player at the centre of the left
 * half, one in the left half at the centre of the right half; both (or a full-width window) leave the
 * scroll where it was. */
static int cam_view_mode(const sf_game *g) {
    int right = g->inv && (g->inv->open || g->inv->special_open);
    int left = g->inv && (g->inv->shop || g->inv->store_open || g->inv->sheet_open || g->inv->magic_open);
    left |= g->map_open || g_win.warp; /* 0x48ce64, 0x48ce50 */
    if ((right && left) || g_win.missions || g_win.help || g->card_on) return SF_VIEW_NONE;
    return right ? SF_VIEW_LEFT : left ? SF_VIEW_RIGHT : SF_VIEW_FULL;
}

static void cam_follow_px(sf_camera *c, double dpx_f, double dpy_f, int map_w, int map_h, double dt,
                          const sf_game *g) {
    if (g_opt.smooth_cam) {
        sf_cam_follow(c, (dpx_f - dpy_f) * 0.15, (dpx_f + dpy_f) * 0.10, map_w, map_h, dt);
        return;
    }
    int mode = cam_view_mode(g);
    if (mode == SF_VIEW_NONE) return;
    sf_cam_set_view(c, mode, 320);
    sf_cam_orig_aim(c, (int32_t)llround(dpx_f), (int32_t)llround(dpy_f));
}

/* The engine's loading screen (0x402920 draws it for every repaint while the redraw state 0x48d8d4 is
 * 0..3; Waiting.njp patterns 1, 2 and 3 are its three bitmaps, built once at start-up by 0x4016b0): black,
 * the crossed swords (pattern 1, 240x240 at 200,120) and either the LOADING plate (pattern 3, at 572,443)
 * or, once a new game has loaded, the arrow (pattern 2, at 592 + 0..12, 450) that waits for Enter or a click. */
static int waiting_load(const char *gamedir, sf_upd *u) {
    char dir[1600], path[1800];
    snprintf(dir, sizeof dir, "%s/System/Common/Pattern", gamedir ? gamedir : ".");
    return sf_path_ci(path, sizeof path, dir, "Waiting.njp") && sf_upd_load(u, path) == 0;
}

static void loading_draw(uint32_t *fb, const sf_upd *u, int arrow) {
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) fb[i] = 0xFF000000u;
    sf_surface s = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
    int ox = (SCREEN_W - 640) / 2, oy = (SCREEN_H - 480) / 2;
    if (u->npatterns > 3) {
        sf_draw_pattern_nokey(&s, u, 1, ox, oy, -1, 1000, NULL);
        if (arrow < 0) sf_draw_pattern_nokey(&s, u, 3, ox + 0x23c, oy + 0x1bb, -1, 1000, NULL);
        else sf_draw_pattern_nokey(&s, u, 2, ox + 0x250 + arrow, oy + 0x1c2, -1, 1000, NULL);
    }
}

/* One presented frame of the loading plate: the engine paints it for as long as a map takes to load. */
static void loading_present(SDL_Renderer *ren, SDL_Texture *tex, uint32_t *fb, const char *gamedir) {
    sf_upd u;
    if (!ren || !tex || !fb || !waiting_load(gamedir, &u)) return;
    loading_draw(fb, &u, -1);
    sf_upd_free(&u);
    SDL_UpdateTexture(tex, NULL, fb, SCREEN_W * 4);
    SDL_RenderClear(ren);
    SDL_RenderTexture(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
}

/* What takes a click in the hover list's walk (0x448690 -> 0x449240, 0x449a40; 0x448aa0 -> 0x448b50, 0x4490b0).
 * The handlers act as they take and only one takes, so the walk only asks; the click then acts on that object. */
typedef struct { const sf_world *w; int ok; } hv_ctx;

/* 0x449240: an enemy, an NPC or scenery that is usable, a ground item; the companion (type 5) and
 * scenery without a [CHECK] pass the click on to the next object. */
static int hv_left_takes(void *u, const in_hover *h) {
    const sf_world *w = u;
    if (h->kind == 3) return h->idx >= 0 && w->sobjs[h->idx].usable;
    return (h->kind == 1 || h->kind == 2 || h->kind == 4) && h->idx >= 0;
}

/* 0x449a40: only an enemy, and only when the plain attack or an enemy-aimed spell is chosen. */
static int hv_right_takes(void *u, const in_hover *h) {
    const hv_ctx *c = u;
    return c->ok && h->kind == 1 && h->idx >= 0;
}

/* 0x448b50 (TAB + left): an enemy, a ground item, a lever the companion may use. */
static int hv_tab_left_takes(void *u, const in_hover *h) {
    const sf_world *w = u;
    if (h->kind == 3) return h->idx >= 0 && w->sobjs[h->idx].partner_use;
    return (h->kind == 1 || h->kind == 4) && h->idx >= 0;
}

/* 0x4490b0 (TAB + right): an enemy. */
static int hv_tab_right_takes(void *u, const in_hover *h) {
    (void)u;
    return h->kind == 1 && h->idx >= 0;
}

/* OPENSF_RNG_TRACE=FILE (tools/difftest, with OPENSF_REPLAY): one line `tick draw-index offset offset ...` per draw of sf_crt,
 * the numbers are the callers' return addresses minus the address of main (add main's symbol, `nm sfplay`, then addr2line -f -e sfplay). */
int main(int argc, char **argv);
static FILE *rng_trace_file;
static long rng_trace_tick;
#if defined(__GLIBC__)
static void rng_trace_hook(void) {
    void *bt[10];
    int n = backtrace(bt, 10);
    fprintf(rng_trace_file, "%ld %llu", rng_trace_tick, (unsigned long long)sf_crt.draws);
    for (int i = 2; i < n; i++) {
        fprintf(rng_trace_file, " %ld", (long)((char *)bt[i] - (char *)&main));
    }
    fputc('\n', rng_trace_file);
}
#else
static void rng_trace_hook(void) {}
#endif

int main(int argc, char **argv) {
    int crop_mode = 0, crop_vol = 0, crop_inv = 0, crop_dlg = 0, fps_override = -1;
    const char *crop_out = NULL, *cfg_path = NULL, *lang_override = NULL, *crop_shots = NULL;
    const char *gamedir = NULL, *target = NULL, *save_path = NULL, *save_out = NULL;
    const char *crop_npc = NULL, *crop_pick = NULL, *crop_ops = NULL, *crop_cmd = NULL;
    const char *test_sfcfg_dir = NULL, *replay_path = NULL;
    int crop_mine_show = -1, crop_mine_boom = -1, crop_mine = 0, new_sex = 1, crop_goto = -1, crop_use = -1, crop_ticks = 0, crop_vis = -1, crop_vis_ticks = 0, crop_card = 0, crop_card_hits = 0, crop_map = 0, crop_trap = 0, crop_shop = -1, crop_fight = 0, crop_portal = 0, crop_pose = -1, crop_pose_frame = 0, crop_pstatus = 0, crop_enemy = -1, crop_bowgun = 0, crop_break = -1, crop_break_hits = 0, crop_break_ticks = 0, crop_break_order = 0, crop_lever = -1, crop_lever_ticks = 0, crop_obj = -1, crop_miss = -1, crop_blood = -1, crop_corpse = 0, crop_icon = 0, crop_drops = -1, crop_identify = 0;
    int crop_bolt = 0, crop_weapon = -1, arg_spawn = -1, crop_cast = -2, crop_store = 0, crop_wh = 0;
    int crop_osf = 0, crop_alt = 0, crop_ctrl = 0, crop_sort = -1, crop_autogold = 0;
    int crop_pet = -1, test_pet = 0, test_stack = 0;
    int test_zoom = -9; /* --test-zoom N (with --crop): the camera zoom's level N against 1:1 */
    int crop_tab = 0, crop_sim = 0, crop_sheet = 0, crop_menu = 0, crop_confirm = 0, crop_width = 0, crop_gate = 0;
    int crop_magic = 0, crop_special = 0;
    int crop_missions = 0, crop_mission = -1, crop_help = -1, crop_staff = -1, crop_epilogue = 0, crop_text = 0;
    int crop_compass = 8;
    int crop_keys = -1;
    const char *crop_keys_cap = NULL, *crop_bind_a = NULL, *crop_bind_in = NULL, *crop_input = NULL;
    const char *crop_keys_file = NULL, *crop_keys_save = NULL;
    int audio_test = 0, test_nav = 0, test_script = 0, test_title = 0;
    int32_t crop_at[2] = { INT32_MIN, 0 };
    int test_pick = 0;
    int crop_bar_ticks = -1, crop_bar_pct = 100, crop_bar_pop = -1, test_levelup = 0, test_regen = 0, test_flow = 0, test_slot = -1, test_pt_trials = 0, test_dash = 0, test_drug = 0, test_inlive = 0, test_dash_off = 0, test_clock_fps = 0, test_fall = 0;
    const char *test_pt_hit = NULL, *test_pt_abil = NULL;
    int crop_lvup = -1, crop_lvup_levels = 1, test_order = 0, crop_occ = -2, crop_occ_dy = 100, crop_fade = -1;
    int test_shield = 0, test_click = 0;
    int test_reach = 0, test_tickcost = 0, test_navdiff = 0, test_chase = 0, test_corpse = 0, test_npc = 0, test_sector = 0, test_walker = 0, test_loot = 0, test_foes = 0, test_walkstep = 0, force_fixed_walk = 0;
    int use_title = 0, crop_title = 0, crop_saves = 0, crop_select = 0, crop_saves_del = -1;
    int crop_mx = -1, crop_my = -1, crop_hold = 0, crop_dbl = 0, crop_sure = 0, crop_mark = -1, crop_stone = 0;
    int crop_spell = -1, crop_spell_lv = 30, crop_spell_ticks = 8, crop_row = 0, crop_by_foe = 0;
    int crop_ring = 600; /* --crop-spell's arc radius */
    int cmd_mode = 0;    /* /w = 1, /f = 2: the original's command-line screen mode, over every saved setting */

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--crop") && i + 1 < argc) {
            crop_mode = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-vol") && i + 1 < argc) {
            crop_mode = 1; crop_vol = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-inv") && i + 1 < argc) {
            crop_mode = 1; crop_inv = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-dlg") && i + 1 < argc) {
            crop_mode = 1; crop_dlg = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-npc") && i + 1 < argc) {
            crop_npc = argv[++i];
        } else if (!strcmp(argv[i], "--crop-pick") && i + 1 < argc) {
            crop_pick = argv[++i];
        } else if (!strcmp(argv[i], "--crop-goto") && i + 1 < argc) {
            crop_goto = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-use") && i + 1 < argc) {
            crop_goto = crop_use = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--save-out") && i + 1 < argc) {
            save_out = argv[++i];
        } else if (!strcmp(argv[i], "--replay") && i + 1 < argc) {
            replay_path = argv[++i];
        } else if (!strcmp(argv[i], "--crop-ops") && i + 1 < argc) {
            crop_ops = argv[++i];
        } else if (!strcmp(argv[i], "--crop-miss") && i + 1 < argc) {
            /* the miss text over the player and the first two enemies, N ticks old */
            crop_miss = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-blood") && i + 1 < argc) {
            /* the blood burst of a blow on the first live enemy, N ticks old; prints the absorption roll's rate */
            crop_blood = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-portal") && i + 1 < argc) {
            /* Transport: 1 = open it and draw the field end, 2 = walk in and come back */
            crop_portal = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-at") && i + 1 < argc) { /* X,Y world position of the player */
            if (argv[i + 1][0] == 'e') { crop_at[0] = INT32_MAX; i++; } /* "enemy": on the first live one */
            else if (sscanf(argv[++i], "%d,%d", &crop_at[0], &crop_at[1]) != 2) crop_at[0] = INT32_MIN;
        } else if (!strcmp(argv[i], "--crop-range") && i + 1 < argc) { /* the Click Range: 0 none .. 4 MAX */
            g_opt.range = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--test-pick")) {
            test_pick = 1; /* with --crop: the pixel pick against the cursor swept over the screen */
        } else if (!strcmp(argv[i], "--test-input")) {
            return in_selftest() ? 1 : 0; /* timed input into hold-fire, the Warrior's two-button blow and the hover walk; no game folder */
        } else if (!strcmp(argv[i], "--test-extras")) {
            return extras_selftest(); /* writes opensf-extras.cfg in the working folder; no game folder */
        } else if (!strcmp(argv[i], "--test-camera")) {
            return sf_cam_selftest() ? 1 : 0; /* the engine's scroll on made-up positions; no game folder */
        } else if (!strcmp(argv[i], "--crop-pose") && i + 2 < argc) { /* chart, frame of the player */
            crop_pose = atoi(argv[++i]);
            crop_pose_frame = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-tab") && i + 1 < argc) {
            crop_tab = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-bar-press") && i + 1 < argc) {
            g_bar_flash[(unsigned)atoi(argv[++i]) % 3] = BAR_FLASH_TICKS;
        } else if (!strcmp(argv[i], "--crop-fight") && i + 1 < argc) {
            crop_fight = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-sheet") && i + 1 < argc) {
            crop_mode = 1; crop_sheet = crop_inv = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-magic") && i + 1 < argc) {
            crop_mode = crop_magic = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-special") && i + 1 < argc) {
            crop_mode = crop_special = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-menu") && i + 1 < argc) {
            crop_mode = crop_menu = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-orig")) { /* the original's blows */
            g_opt.fixed_walk = 0;
            g_opt.bg_sound = 0;
            g_opt.close_btn = 0;
            g_opt.balloon_on_screen = 0;
            g_opt.latin1_accents = 0;
            g_opt.help_extra = 0;
            g_opt.path_assist = 0;
            g_opt.usable_hint = 0;
            g_opt.belt_press = 0;
            g_opt.smooth_cam = 0;
        } else if (!strcmp(argv[i], "--hud-extras")) { /* with a crop: every OpenSF HUD extra ON */
            g_x.hud_belt_count = g_x.hud_class_progress = g_x.hud_enemy_info = g_x.hud_quest = g_x.hud_warnings = 1;
        } else if (!strcmp(argv[i], "--crop-smooth")) { /* with a crop: "Smooth Camera" ON */
            g_opt.smooth_cam = 1;
        } else if (!strcmp(argv[i], "--crop-osf") && i + 1 < argc) {
            crop_mode = crop_menu = 1; crop_osf = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-osf-tab") && i + 1 < argc) { /* with --crop-osf: the section shown */
            g_osf_tab = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-x") && i + 1 < argc) { /* with a crop: that OSF_EXTRAS switch ON */
            if (osf_x_find(argv[++i]) < 0) fprintf(stderr, "--crop-x: no switch %s\n", argv[i]);
            osf_x_set(osf_x_find(argv[i]), 1);
        } else if (!strcmp(argv[i], "--crop-alt")) {
            crop_alt = 1;
        } else if (!strcmp(argv[i], "--crop-ctrl") && i + 1 < argc) {
            crop_ctrl = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-sort") && i + 1 < argc) {
            crop_sort = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-autogold")) {
            crop_autogold = 1;
        } else if (!strcmp(argv[i], "--crop-gate") && i + 1 < argc) {
            crop_mode = crop_gate = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-missions") && i + 1 < argc) {
            crop_mode = crop_missions = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-mission") && i + 1 < argc) {
            crop_mission = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-help") && i + 2 < argc) {
            crop_mode = 1; crop_out = argv[++i]; crop_help = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-compass") && i + 1 < argc) {
            crop_compass = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-staff") && i + 2 < argc) {
            crop_mode = 1; crop_out = argv[++i]; crop_staff = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--width") && i + 1 < argc) {
            crop_width = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-mine")) { /* --crop-sim lays a mine under the first enemy */
            crop_mine = 1;
        } else if (!strcmp(argv[i], "--mine-boom") && i + 1 < argc) { /* with --crop-mine-show: a body touches it at tick T */
            crop_mine_boom = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-mine-show") && i + 1 < argc) { /* lay a mine, tick N, render */
            crop_mine_show = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--seed") && i + 1 < argc) { /* the C rand() stream's start; the original's is 1 */
            sf_crt_srand((uint32_t)strtoul(argv[++i], NULL, 0));
        } else if (!strcmp(argv[i], "--skip-draws") && i + 1 < argc) {
            /* harness only: the original's Title loop draws rand() before the load on the same thread as the
             * game (0x420df0 re-rolls a smoke start phase each time a plume ends: 11 times by the time a
             * difftest script has clicked through to the world); a run that starts in the world with --save
             * skips them, so the difftest advances sf_crt by that many */
            for (long n = atol(argv[++i]); n > 0; n--) (void)sf_crt_rand();
        } else if (!strcmp(argv[i], "--female")) { /* a new game without --save */
            new_sex = 0;
        } else if (!strcmp(argv[i], "--crop-cmd") && i + 1 < argc) {
            crop_cmd = argv[++i];
        } else if (!strcmp(argv[i], "--crop-store")) {
            crop_store = 1;
        } else if (!strcmp(argv[i], "--crop-pet") && i + 1 < argc) {
            crop_pet = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--test-stack")) { /* with a crop and --save: the stacks, through stack-test.Ssv in the working folder */
            test_stack = 1;
        } else if (!strcmp(argv[i], "--test-pet")) {
            test_pet = 1;
        } else if (!strcmp(argv[i], "--crop-wh")) {
            crop_store = 1; crop_wh = 1;
        } else if (!strcmp(argv[i], "--test-zoom") && i + 1 < argc) {
            test_zoom = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-mx") && i + 1 < argc) {
            crop_mx = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-my") && i + 1 < argc) {
            crop_my = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-mark") && i + 1 < argc) {
            crop_mode = 1; crop_sure = 1; crop_mark = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-spell") && i + 1 < argc) { /* N[:level[:ticks]] */
            crop_mode = 1;
            crop_spell = atoi(argv[++i]);
            const char *c1 = strchr(argv[i], ':');
            if (c1) crop_spell_lv = atoi(c1 + 1);
            const char *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
            if (c2) crop_spell_ticks = atoi(c2 + 1);
        } else if (!strcmp(argv[i], "--crop-row")) { /* --crop-spell's enemies in a row, not a fan */
            crop_row = 1;
        } else if (!strcmp(argv[i], "--crop-ring") && i + 1 < argc) { /* --crop-spell's arc radius */
            crop_ring = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-foe")) { /* --crop-spell cast by the middle enemy instead */
            crop_by_foe = 1;
        } else if (!strcmp(argv[i], "--crop-stone")) { /* the player drawn petrified */
            crop_stone = 1;
        } else if (!strcmp(argv[i], "--crop-sure")) { /* every hit staggers (table 25 at 100%) */
            crop_sure = 1;
        } else if (!strcmp(argv[i], "--crop-hold")) {
            crop_hold = 1;
        } else if (!strcmp(argv[i], "--crop-dbl")) {
            crop_dbl = 1;
            g_opt.dbl_click = 1; /* the test needs the OpenSF switch on */
        } else if (!strcmp(argv[i], "--crop-cast") && i + 1 < argc) {
            crop_cast = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--spawn") && i + 1 < argc) {
            arg_spawn = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-bolt") && i + 1 < argc) {
            crop_bolt = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-sim") && i + 1 < argc) {
            crop_sim = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-shop") && i + 1 < argc) {
            crop_shop = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-ticks") && i + 1 < argc) {
            crop_ticks = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-map")) {
            crop_map = 1;
        } else if (!strcmp(argv[i], "--crop-shots") && i + 1 < argc) {
            crop_shots = argv[++i];
        } else if (!strcmp(argv[i], "--crop-break") && i + 1 < argc) {
            crop_break = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-break-hits") && i + 1 < argc) {
            crop_break_hits = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-break-ticks") && i + 1 < argc) {
            crop_break_ticks = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-break-order") && i + 1 < argc) {
            crop_break_order = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-lever") && i + 2 < argc) {
            crop_lever = atoi(argv[++i]);
            crop_lever_ticks = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-obj") && i + 1 < argc) {
            crop_obj = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-icon")) {
            crop_icon = 1;
        } else if (!strcmp(argv[i], "--crop-corpse") && i + 1 < argc) {
            crop_corpse = atoi(argv[++i]);
            if (crop_enemy < 0) crop_enemy = 0;
        } else if (!strcmp(argv[i], "--crop-enemy") && i + 1 < argc) {
            crop_enemy = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-keys") && i + 2 < argc) {
            crop_mode = 1; crop_out = argv[++i]; crop_keys = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-keys-cap") && i + 1 < argc) {
            crop_keys_cap = argv[++i];
        } else if (!strcmp(argv[i], "--crop-bind") && i + 2 < argc) {
            crop_bind_a = argv[++i];
            crop_bind_in = argv[++i];
        } else if (!strcmp(argv[i], "--crop-keys-file") && i + 1 < argc) {
            crop_keys_file = argv[++i];
        } else if (!strcmp(argv[i], "--crop-keys-save") && i + 1 < argc) {
            crop_keys_save = argv[++i];
        } else if (!strcmp(argv[i], "--crop-input") && i + 1 < argc) {
            crop_input = argv[++i];
        } else if (!strcmp(argv[i], "--crop-bowgun")) {
            crop_bowgun = 1;
        } else if (!strcmp(argv[i], "--crop-weapon") && i + 1 < argc) {
            crop_weapon = atoi(argv[++i]); /* wear the weapon of that Item.Ibn id */
        } else if (!strcmp(argv[i], "--crop-pstatus")) {
            crop_pstatus = 1;
        } else if (!strcmp(argv[i], "--crop-card") && i + 2 < argc) {
            crop_card = atoi(argv[++i]);
            crop_card_hits = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-visual") && i + 2 < argc) {
            crop_vis = atoi(argv[++i]);
            crop_vis_ticks = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--test-sfcfg") && i + 1 < argc) {
            test_sfcfg_dir = argv[++i];
        } else if (!strcmp(argv[i], "--crop-identify")) {
            crop_mode = 1; crop_inv = 1; crop_identify = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-drops") && i + 1 < argc) {
            crop_drops = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-trap") && i + 1 < argc) {
            crop_trap = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--config") && i + 1 < argc) {
            cfg_path = argv[++i];
        } else if (!strcmp(argv[i], "--lang") && i + 1 < argc) {
            lang_override = argv[++i];
        } else if (!strcmp(argv[i], "--fps") && i + 1 < argc) {
            fps_override = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--save") && i + 1 < argc) {
            save_path = argv[++i];
        } else if (!strcmp(argv[i], "--test-script")) { /* headless script and AI checks on the shipped files */
            test_script = 1;
        } else if (!strcmp(argv[i], "--test-title")) { /* the Save List page's ticks, no window */
            test_title = 1;
        } else if (!strcmp(argv[i], "--audio-test")) { /* needs SDL_AUDIO_DRIVER=dummy */
            audio_test = 1;
        } else if (!strcmp(argv[i], "--test-partner-hit") && i + 1 < argc) {
            /* melee | bolt | spell:N | trap | trapfixed [trials]: enemy hits on the companion */
            test_pt_hit = argv[++i];
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') test_pt_trials = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--test-partner") && i + 1 < argc) {
            test_pt_abil = argv[++i]; /* with --crop: explosion */
        } else if (!strcmp(argv[i], "--crop-fade") && i + 1 < argc) {
            crop_fade = atoi(argv[++i]); /* 0 / 1: the Semi-transparent Objects option, over SFlare.Cfg's */
        } else if (!strcmp(argv[i], "--crop-occlude") && i + 1 < argc) {
            /* ID[:DY]: the player stands DY (100) behind scenery object ID, which draws over him
             * (the occluder fade, 0x4032c0); -1 lists the objects that could fade */
            crop_occ = atoi(argv[++i]);
            const char *colon = strchr(argv[i], ':');
            if (colon) crop_occ_dy = atoi(colon + 1);
        } else if (!strcmp(argv[i], "--test-nav")) {
            test_nav = 1; /* the free-area test and the swept move on a made-up grid; no game folder needed */
        } else if (!strcmp(argv[i], "--test-order")) {
            test_order = 1; /* with --crop: the tick's order and the effect list's */
        } else if (!strcmp(argv[i], "--test-shield")) {
            test_shield = 1; /* with --crop: the shields against each damage kind (0x443cb0) */
        } else if (!strcmp(argv[i], "--test-click")) {
            test_click = 1; /* with --crop: the right click's spell refusals and aiming */
        } else if (!strcmp(argv[i], "--test-npc")) {
            test_npc = 1; /* with --crop: the people's state machine (C_STOP, C_MOVABLE, C_ACTIONREQ) on a synthetic script */
        } else if (!strcmp(argv[i], "--test-corpse")) {
            test_corpse = 1; /* with --crop: kill a scenario enemy, tick its corpse, report when the scenario hears */
        } else if (!strcmp(argv[i], "--test-loot")) {
            test_loot = 1; /* with --crop: where gold lands, and how often a blow sparks */
        } else if (!strcmp(argv[i], "--test-chase")) {
            test_chase = 1; /* with --crop: the enemies nearest the player chase him for 300 ticks with the engine's walker */
        } else if (!strcmp(argv[i], "--test-tickcost")) {
            test_tickcost = 1; /* with --crop: 600 world ticks as the loop runs them (enemies, companion, objects, effects), ms per tick */
        } else if (!strcmp(argv[i], "--test-nav-diff")) {
            test_navdiff = 1; /* GAMEDIR: the wall index against the plain scan on random boxes and moves, every scenario's map */
        } else if (!strcmp(argv[i], "--test-reach")) {
            test_reach = 1; /* with --crop: every zone, NPC, object and item reached the old way and with the walker */
        } else if (!strcmp(argv[i], "--test-walker")) {
            test_walker = 1; /* with --crop: the approach/retreat jitter of 0x454310, as numbers */
        } else if (!strcmp(argv[i], "--test-walkstep")) {
            test_walkstep = 1; /* with --crop: the engine's walk step and animation per speed row, as numbers */
        } else if (!strcmp(argv[i], "--fixed-walk")) {
            force_fixed_walk = 1; /* OpenSF's old fixed walk and run strides (the "Fixed Walk Speed" option), over the saved options */
        } else if (!strcmp(argv[i], "--test-foes")) {
            test_foes = 1; /* with --crop: the enemy missile kinds, the target search, the body sparks on the player */
        } else if (!strcmp(argv[i], "--test-sector")) {
            test_sector = 1; /* with --crop: which octants around an enemy its blow reaches, per facing */
        } else if (!strcmp(argv[i], "--test-input-live")) {
            test_inlive = 1; /* the mouse as SDL events in the running game: a tap walks on, a held button stops on release */
        } else if (!strcmp(argv[i], "--test-dash")) {
            test_dash = 1; /* TAB + right click on an enemy, as SDL events, then report */
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') test_dash_off = atoi(argv[++i]); /* dog this far back */
        } else if (!strcmp(argv[i], "--crop-bar") && i + 3 < argc) {
            crop_bar_ticks = atoi(argv[++i]); crop_bar_pct = atoi(argv[++i]); crop_bar_pop = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-levelup") && i + 1 < argc) {
            /* T[:L]: gain L levels (default 1), then T ticks of the level-up message, rendered */
            crop_lvup = atoi(argv[++i]);
            const char *colon = strchr(argv[i], ':');
            if (colon) crop_lvup_levels = atoi(colon + 1);
        } else if (!strcmp(argv[i], "--test-levelup")) {
            test_levelup = 1; /* one second in: levels the player up once (the kill path's flags); OPENSF_SFX_LOG shows 0x3f / 0x40 */
        } else if (!strcmp(argv[i], "--test-drug")) {
            test_drug = 1; /* with --save: MP drugs on the belt and in the pack must raise MP (0x44a240); rc 0 = PASS */
        } else if (!strcmp(argv[i], "--test-regen")) {
            test_regen = 1; /* starts at half HP and MP and logs both once a second of play */
        } else if (!strcmp(argv[i], "--net-host")) {
            g_net_req.mode = 1;
        } else if (!strcmp(argv[i], "--net-join") && i + 1 < argc) {
            g_net_req.mode = 2;
            snprintf(g_net_req.ip, sizeof g_net_req.ip, "%s", argv[++i]);
        } else if (!strcmp(argv[i], "--net-bind") && i + 1 < argc) {
            snprintf(g_net_req.bind, sizeof g_net_req.bind, "%s", argv[++i]);
        } else if (!strcmp(argv[i], "--net-port") && i + 1 < argc) {
            g_net_req.port = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--test-fall")) { /* with --test-clock: the player falls after a second */
            test_fall = 1;
        } else if (!strcmp(argv[i], "--test-clock") && i + 1 < argc) {
            test_clock_fps = atoi(argv[++i]);
            if (test_clock_fps < 1) { fprintf(stderr, "--test-clock: frames a second, 1 or more\n"); return 2; }
        } else if (!strcmp(argv[i], "--test-slot") && i + 1 < argc) {
            test_slot = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--test-flow") && i + 1 < argc) {
            i++;
            test_flow = !strcmp(argv[i], "title") ? 1 : !strcmp(argv[i], "exit") ? 2
                      : !strcmp(argv[i], "endgame") ? 3 : !strcmp(argv[i], "esc") ? 4
                      : !strcmp(argv[i], "warp") ? 5 : !strcmp(argv[i], "same") ? 6 : 0;
            if (!test_flow) { fprintf(stderr, "--test-flow: title, exit, endgame, esc, warp or same\n"); return 2; }
        } else if (!strcmp(argv[i], "--title")) {
            use_title = 1;
        } else if (!strcmp(argv[i], "--crop-title") && i + 1 < argc) {
            crop_mode = 1; crop_title = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-saves") && i + 1 < argc) {
            crop_mode = 1; crop_saves = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-select") && i + 1 < argc) {
            crop_mode = 1; crop_select = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-saves-del") && i + 1 < argc) {
            crop_saves_del = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-confirm") && i + 1 < argc) {
            crop_mode = 1; crop_confirm = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-epilogue") && i + 1 < argc) {
            crop_mode = 1; crop_epilogue = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-text") && i + 1 < argc) {
            crop_mode = 1; crop_text = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-endgame") && i + 1 < argc) {
            crop_mode = 1; crop_epilogue = 2; crop_out = argv[++i];
        } else if (argv[i][0] == '/' && strchr("wWfF", argv[i][1]) && !argv[i][2]) {
            cmd_mode = (argv[i][1] | 0x20) == 'w' ? 1 : 2; /* /w windowed, /f full screen; the last wins (0x4014a0) */
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            return 2;
        } else if (!gamedir) {
            gamedir = argv[i];
        } else {
            target = argv[i];
        }
    }
    char app_dir[1000]; /* "/Save/0000.Ssv" is added to it in buffers of 1024 */
    if (argc == 1) { /* a double click */
        if (gamedir_app_start(app_dir, sizeof app_dir) != 0) return 1;
        gamedir = app_dir;
        use_title = 1;
    }
    if (!gamedir) {
        fprintf(stderr, "usage: sfplay [--config FILE] [--lang FILE] [--fps N] [--save FILE.Ssv] GAMEDIR [SCENARIO_OR_MAP]\n");
        return 2;
    }
    if (test_nav) return game_nav_test() ? 1 : 0;
    if (test_navdiff) return game_nav_diff_test(argc > 1 ? argv[argc - 1] : ".") ? 1 : 0;
    if (audio_test) return audio_selftest(gamedir);
    if (test_script) return script_selftest(gamedir);
    if (test_title) return play_title_selftest(gamedir) | play_select_selftest(gamedir);

    /* An original save picks the scenario, spawn point, max HP and gear. */
    sf_ssv save;
    int has_save = 0;
    int32_t start_spawn = 0;
    char save_target[16], who[64] = "";
    if (save_path) {
        if (sf_ssv_load(&save, save_path) != 0) {
            fprintf(stderr, "cannot read save %s\n", save_path);
            return 1;
        }
        has_save = 1;
        snprintf(who, sizeof who, "%s L%d  ", save.name, (int)save.stats[SF_SSV_LEVEL]);
        if (!target && save.scenario_id >= 0 && save.scenario_id <= 99999999) {
            snprintf(save_target, sizeof save_target, "%08d", (int)save.scenario_id);
            target = save_target;
            start_spawn = save.spawn_id;
        }
    }
    if (!target) target = "00000001";
    if (arg_spawn >= 0) start_spawn = arg_spawn;

    sf_cfg cfg;
    sf_cfg_defaults(&cfg);
    if (cfg_path) sf_cfg_load(&cfg, cfg_path);
    else sf_cfg_load(&cfg, "opensf.cfg");
    if (lang_override) snprintf(cfg.lang_file, sizeof cfg.lang_file, "%s", lang_override);
    if (fps_override >= 0) cfg.target_fps = fps_override;

    sf_i18n i18n;
    sf_i18n_init(&i18n);
    if (cfg.lang_file[0]) sf_i18n_load_file(&i18n, cfg.lang_file);

    if (crop_title || crop_saves || crop_select || crop_epilogue || crop_text) {
        SCREEN_W = crop_width >= 640 && crop_width <= 1920 ? crop_width : ASPECT_W[2];
        sf_upd font_upd;
        int has_font = 0;
        char fdir[1600], fpath[2048];
        snprintf(fdir, sizeof fdir, "%s/System/Common/Pattern", gamedir);
        if (sf_path_ci(fpath, sizeof fpath, fdir, "Font01.njp") && sf_upd_load(&font_upd, fpath) == 0) {
            const sf_pattern *fp = font_upd.npatterns > 0 ? &font_upd.patterns[0] : NULL;
            const sf_part *pt = fp && fp->nentries > 0 && fp->entries[0].part >= 0 &&
                                fp->entries[0].part < font_upd.nparts ? &font_upd.parts[fp->entries[0].part] : NULL;
            if (pt && pt->bpp == 8 && pt->w >= 96 && pt->h >= 192 && pt->pixels) {
                has_font = 1;
                g_font = &font_upd;
            } else {
                sf_upd_free(&font_upd);
            }
        }
        sf_upd font0_upd;
        int has_font0 = 0;
        if (sf_path_ci(fpath, sizeof fpath, fdir, "Font00.njp") && sf_upd_load(&font0_upd, fpath) == 0) {
            const sf_pattern *fp = font0_upd.npatterns > 0 ? &font0_upd.patterns[0] : NULL;
            const sf_part *pt = fp && fp->nentries > 0 && fp->entries[0].part >= 0 &&
                                fp->entries[0].part < font0_upd.nparts ? &font0_upd.parts[fp->entries[0].part] : NULL;
            if (pt && pt->bpp == 8 && pt->w >= 96 && pt->h >= 192 && pt->pixels) {
                has_font0 = 1;
                g_font0 = &font0_upd;
            } else {
                sf_upd_free(&font0_upd);
            }
        }
        int rc = crop_text ? play_text_demo(crop_out)
               : crop_select ? play_select_crop(gamedir, crop_out, SCREEN_W, SCREEN_H)
               : crop_epilogue
               ? play_endgame_crop(gamedir, NULL, NULL, &i18n, crop_out, SCREEN_W, SCREEN_H,
                                   crop_epilogue - 1)
               : play_title_crop(gamedir, crop_saves, crop_saves_del, crop_out, SCREEN_W, SCREEN_H);
        if (has_font) {
            g_font = NULL;
            sf_upd_free(&font_upd);
        }
        if (has_font0) {
            g_font0 = NULL;
            sf_upd_free(&font0_upd);
        }
        sf_i18n_free(&i18n);
        return rc == 0 ? 0 : 1;
    }

    sf_audio au;
    audio_init(&au, cfg.bgm_vol, cfg.sfx_vol);
    video_cfg video = { 0, 0, 2, 0 };
    { /* the original's own settings first; OpenSF's file, when there, overrides them */
        char cfgp[1024];
        sf_sfcfg sc;
        if (sf_path_ci(cfgp, sizeof cfgp, gamedir, "SFlare.Cfg") && sf_sfcfg_load(&sc, cfgp) == 0) {
            sfcfg_loaded(&sc);
            video.full = video.start_full = !sc.windowed; /* "Screen Mode at Start"; opensf-video.cfg overrides */
            g_opt.objects = sc.fade_occluders;
            g_opt.shadow = sc.shadow_trans;
            g_opt.darkness = sc.darkness;
            g_opt.range = sc.click_range;
            g_opt.range_box = sc.click_range_on;
            g_opt.save_image = sc.save_image;
            if (opt_prio_ok(sc.click_priority))
                for (int i = 0; i < 5; i++) g_opt.prio[i] = sc.click_priority[i];
            if (!crop_mode) {
                au.sfx_vol = sf_sfcfg_gain(sc.sfx_volume);
                au.bgm_vol = sf_sfcfg_gain(sc.bgm_volume);
            }
        }
    }
    if (!crop_mode) video_load(&video, &au.sfx_vol, &au.bgm_vol);
    if (cmd_mode) video.full = video.start_full = cmd_mode == 2;
    if (force_fixed_walk) g_opt.fixed_walk = 1;
    keys_defaults(); /* the original's keys; OpenSF's file, when there, overrides them */
    if (!crop_mode) keys_load(KEYS_FILE);
    else if (crop_keys_file && keys_load(crop_keys_file) != 0)
        fprintf(stderr, "cannot read %s\n", crop_keys_file);
    if (crop_fade >= 0) g_opt.objects = crop_fade;
    if (test_sfcfg_dir) { /* --test-sfcfg DIR "$SF": what the exit would write, into DIR (never the game folder) */
        fprintf(stderr, "sfcfg: read start mode %s, shadow %d objects %d dark %d range %d prio %d%d%d%d%d\n",
                video.start_full ? "FULL" : "WINDOW", g_opt.shadow, g_opt.objects, g_opt.darkness, g_opt.range,
                g_opt.prio[0], g_opt.prio[1], g_opt.prio[2], g_opt.prio[3], g_opt.prio[4]);
        int r0 = sfcfg_save(test_sfcfg_dir, &video, au.sfx_vol, au.bgm_vol); /* a no-op round trip */
        {
            char pa[1100], pb[1200];
            long la = 0, lb = 0;
            snprintf(pa, sizeof pa, "%s/SFlare.Cfg", test_sfcfg_dir);
            snprintf(pb, sizeof pb, "%s/SFlare.Cfg.opensf-bak", test_sfcfg_dir);
            uint8_t *da = sf_read_file(pa, &la), *db = sf_read_file(pb, &lb);
            fprintf(stderr, "sfcfg: round trip rc %d, the file %s the backup\n", r0,
                    da && db && la == lb && !memcmp(da, db, (size_t)la) ? "equals" : "DIFFERS from");
            free(da);
            free(db);
        }
        esc_toggle(&video, MR_SCREEN, video.start_full ? 0 : 1); /* the first row: the other mode */
        esc_toggle(&video, MR_SHADOW, g_opt.shadow ? 1 : 0);
        int shown_before = video.full;
        esc_commit(&video);
        fprintf(stderr, "sfcfg: after the row: start %s, window itself %s\n", video.start_full ? "FULL" : "WINDOW",
                video.full == shown_before ? "unchanged" : "CHANGED");
        g_opt.range = 4;
        g_opt.prio[0] = 3; g_opt.prio[1] = 4; g_opt.prio[2] = 0; g_opt.prio[3] = 2; g_opt.prio[4] = 1;
        au.sfx_vol = esc_pos_gain(150);
        au.bgm_vol = esc_pos_gain(0);
        int r1 = sfcfg_save(test_sfcfg_dir, &video, au.sfx_vol, au.bgm_vol);
        fprintf(stderr, "sfcfg: second write rc %d\n", r1);
        return 0;
    }
    sf_blit_options(g_opt.shadow, g_opt.objects);
    SCREEN_W = crop_width >= 640 && crop_width <= 1920 ? crop_width : ASPECT_W[video.aspect];

    sf_item_bank items;
    item_bank_init(&items, gamedir);
    scenario_list_scan(gamedir);
    g_frame_art = items.has_status ? &items.status : NULL;
    g_balloon_art = items.has_balloon ? &items.balloon : NULL;
    g_game_ui = items.has_hud;

    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    SDL_Texture *tex = NULL;
    uint32_t *fb = NULL;
    int sdl_ready = 0;
    char title_save_buf[1024] = "";
    int new_game_start = 0; /* the game starts from the character creation: it waits for a click after loading (0x48d8d8) */

    window_close_setup();
    if (use_title && !crop_mode) {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
            if (!SDL_Init(SDL_INIT_VIDEO)) {
                fprintf(stderr, "%s\n", SDL_GetError());
                item_bank_free(&items);
                sf_i18n_free(&i18n);
                return 1;
            }
        }
        audio_open(&au, gamedir, -1);
        SDL_CreateWindowAndRenderer(SF_WINDOW_TITLE, SCREEN_W * video.scale, SCREEN_H * video.scale,
                                    SDL_WINDOW_RESIZABLE, &win, &ren);
        if (video.full) SDL_SetWindowFullscreen(win, true);
        SDL_SetRenderLogicalPresentation(ren, SCREEN_W, SCREEN_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_SetRenderVSync(ren, cfg.target_fps == 0 ? 1 : 0);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        fb = malloc(sizeof(uint32_t) * SCREEN_W * SCREEN_H);
        sdl_ready = 1;
    }

    if (replay_path && use_title && !crop_mode) { /* --title --replay: the script drives the menus (play_replay.c) */
        sf_replay *mr = replay_load(replay_path);
        if (!mr) return 2;
        replay_menu_set(mr);
        replay_path = NULL;
    }
title_session:
    new_game_start = 0;
    if (use_title && !crop_mode) {
        memset(&g_win, 0, sizeof g_win);
        g_win.mis_sel = -1;
        g_win.staff_t = -1;
        g_win.dye_tab = -1;
        g_win.dye_dir = 7;
        g_win.wg_shown = -1; /* 0x41d3f0: +0xa030 = -1, +0xa034 = 1 */
        g_win.wg_settled = 1;
        g_compass.t = g_compass.shown = -1;
        g_compass.menu = 0;
        g_compass.name[0] = '\0';
        g_kui.open = 0;
        g_world_shot_want = 0;
        g_world_shot_ok = 0;
        g_hud = NULL;

        int menu_done = 0;
        if (test_slot >= 0) { /* --test-slot: the Title Screen loads slot N by itself, once */
            snprintf(title_save_buf, sizeof title_save_buf, "%s/Save/%04d.Ssv", gamedir, test_slot);
            test_slot = -1;
            menu_done = 1;
        }
        while (!menu_done) {
            title_action tact = play_title_run(win, ren, tex, fb, SCREEN_W, SCREEN_H,
                                               gamedir, &items, &au, &video, cfg.target_fps,
                                               title_save_buf, sizeof title_save_buf);
            if (tact == TITLE_ACT_LOAD_SAVE) {
                menu_done = 1;
            } else if (tact == TITLE_ACT_NEW_GAME) {
                select_action sact = play_select_run(win, ren, tex, fb, SCREEN_W, SCREEN_H,
                                                     gamedir, &items, &au, &video, cfg.target_fps,
                                                     title_save_buf, sizeof title_save_buf);
                if (sact == SELECT_ACT_CONFIRM) { menu_done = 1; new_game_start = 1; }
                else if (sact != SELECT_ACT_BACK) menu_done = -1;
            } else {
                menu_done = -1;
            }
        }
        if (menu_done < 0) {
            video_store(&video, au.sfx_vol, au.bgm_vol);
            if (!crop_mode && !g_quit_event) sfcfg_save(gamedir, &video, au.sfx_vol, au.bgm_vol); /* WM_USER+6: 0x401d10 */
            if (g_kui.dirty) keys_store(KEYS_FILE);
            audio_free(&au);
            free(fb);
            SDL_DestroyTexture(tex);
            SDL_DestroyRenderer(ren);
            SDL_DestroyWindow(win);
            SDL_Quit();
            item_bank_free(&items);
            sf_i18n_free(&i18n);
            return 0;
        }
        save_path = title_save_buf;
        target = NULL;
        has_save = 0;
        who[0] = '\0';
        start_spawn = 0;
        if (sf_ssv_load(&save, save_path) != 0) {
            fprintf(stderr, "cannot read save %s\n", save_path);
            goto title_session;
        }
        has_save = 1;
        snprintf(who, sizeof who, "%s L%d  ", save.name, (int)save.stats[SF_SSV_LEVEL]);
        if (save.scenario_id >= 0 && save.scenario_id <= 99999999) {
            snprintf(save_target, sizeof save_target, "%08d", (int)save.scenario_id);
            target = save_target;
            start_spawn = save.spawn_id;
        } else {
            target = "00000001";
        }
        if (arg_spawn >= 0) start_spawn = arg_spawn;
    }

    char pdir_path[1536];
    /* The save's sex picks the sprites, as the engine does (1 male, 0 female). */
    const char *body = (has_save ? save.stats[SF_SSV_SEX] : new_sex) ? "Male" : "Female";
    snprintf(pdir_path, sizeof pdir_path, "%s/Player/%s", gamedir, body);
    char_assets pl;
    if (load_char(pdir_path, "Animation00", &pl) != 0) {
        fprintf(stderr, "cannot load Player/%s/Animation00\n", body);
        if (has_save) sf_ssv_free(&save);
        if (sdl_ready) {
            audio_free(&au);
            free(fb);
            SDL_DestroyTexture(tex);
            SDL_DestroyRenderer(ren);
            SDL_DestroyWindow(win);
            SDL_Quit();
        }
        item_bank_free(&items);
        sf_i18n_free(&i18n);
        return 1;
    }

    sf_inv inv;
    inv_init(&inv, &items);
    inv.bank = &items;
    inv.open = crop_inv;
    sf_world world;
    memset(&world, 0, sizeof world);
    sf_dlg dlg;
    memset(&dlg, 0, sizeof dlg);

    static sf_game game;
    sf_osx_free(&game.side); /* the previous session's, back at the Title Screen */
    memset(&game, 0, sizeof game);
    game.w = &world;
    game.items = &items;
    game.inv = &inv;
    inv.game = &game;
    game.dlg = &dlg;
    game.i18n = &i18n;
    game.gamedir = gamedir;
    game.vis_len = -1;
    game.mask_scen = -1;
    g_hud = &game;
    if (save_path) { /* the game's own saves bring their explored maps along */
        const char *b = strrchr(save_path, '/');
        game.vanilla_masks = strncmp(b ? b + 1 : save_path, "opensf", 6) != 0;
        game.write_vanilla_masks = game.vanilla_masks && save_path == title_save_buf; /* a slot written back to */
    }
    game.level = 1;
    game.partner.passive = 1; /* 0x4...: the player object starts with +0x15a0 = 1 (INACTIVE until SPACE); a save does not hold it */
    game.globals.warp[0] = 1; /* the engine forces WARP0 on */
    /* Without a save: a new character (male unless --female), as the engine creates one. */
    if (!items.has_tbd || sf_pstat_new(&game.ps, &items.tbd, new_sex) != 0) {
        memset(&game.ps, 0, sizeof game.ps);
        game.ps.stats[SF_PS_SEX] = new_sex;
        game.ps.stats[SF_PS_LEVEL] = 1;
        game.ps.stats[SF_PS_HP_MAX] = 150;
        game.ps.stats[SF_PS_ATTACK] = game.ps.stats[SF_PS_DEFENSE] = 10;
        game.ps.stats[SF_PS_HIT] = game.ps.stats[SF_PS_EVASION] = 40;
    }
    if (!items.has_tbd || !sf_combat_tables_from_tbd(&game.ct, &items.tbd))
        sf_combat_tables_neutral(&game.ct);
    game.sex = new_sex;

    int save_hp_max = 0;
    sf_np_player net_rec;
    int net_rec_ok = 0;
    if (has_save) {
        /* The save's three variable arrays are the scripts' QUEST, WARP and SAVE. */
        inv_from_save(&inv, &items, &save);
        sf_osx_load_for(&game.side, save_path, &save);
        pet_load(&game);
        inv_stack_list(&inv, 0); /* with the switch on: the loose ones of the backpack */
        snprintf(inv.hero, sizeof inv.hero, "%.31s", save.name);
        inv.bank = &items;
        save_hp_max = (int)save.stats[SF_SSV_HP_MAX];
        game.gold = sf_ssv_gold(&save);
        game.level = save.stats[SF_SSV_LEVEL];
        game.exp = save.stats[48];
        memcpy(game.ps.stats, save.stats, sizeof game.ps.stats);
        if (items.has_tbd) {
            int32_t saved[SF_PSTAT_NSTATS];
            memcpy(saved, game.ps.stats, sizeof saved);
            if (sf_pstat_rebuild_base(game.ps.stats, &items.tbd) != 0)
                fprintf(stderr, "save: base statistics kept as saved (no growth table for the history)\n");
            for (int k = 0; k < SF_PSTAT_NSTATS; k++)
                if (saved[k] != game.ps.stats[k])
                    fprintf(stderr, "save: stat %d rebuilt from the growth tables: %d -> %d\n", k, (int)saved[k],
                            (int)game.ps.stats[k]);
        }
        /* the load runs the player's reset (0x440c20: it writes 0 to +0x15c, the respawn countdown, and fills HP and MP): a
         * save written with the companion knocked out starts with it alive (confirmed: stat 77 = 200 loads with HP 580) */
        game.ps.stats[SF_PS_COMPANION_DOWN] = 0;
        for (int i = 0; i < save.nspells && i < SF_PSTAT_NSPELLS; i++) {
            game.ps.spell_flags[i] = save.spells[0][i];
            game.ps.spell_level[i] = save.spells[1][i];
            game.ps.spell_exp[i] = save.spells[2][i];
        }
        for (int i = 0; i < SF_SSV_NQUICK && i < SF_PSTAT_NQUICK; i++) game.ps.quick[i] = save.quick[i];
        game.sex = save.stats[SF_SSV_SEX];
        game.ps.mines = save.mines;
        for (int i = 0; i < save.nvars[0] && i < SF_SCR_NQUEST; i++)
            game.globals.quest[i] = save.vars[0][i];
        for (int i = 0; i < save.nvars[1] && i < SF_SCR_NWARP; i++)
            game.globals.warp[i] = save.vars[1][i];
        for (int i = 0; i < save.nvars[2] && i < SF_SCR_NSAVE; i++)
            game.globals.save[i] = save.vars[2][i];
        for (int i = 0; i < save.nstores && i < SF_SCR_NEXSTRG; i++)
            game.globals.exstrg[i] = save.store_vals[i];
        if (g_net_req.mode) { /* network play: the record the other machines get (the worn items are the save's) */
            pnet_make_record(&net_rec, &game, save.name, &save, 0, 0, 0, 0);
            net_rec_ok = 1;
        }
        sf_ssv_free(&save);
    }

    int32_t px = 0, py = 0;
    int pdir = 0, bgm_idx = 1;
    int32_t cur_wx = 0, cur_wy = 0; /* the cursor's world point, read with the tick's input */
    if (use_title && sdl_ready && !crop_mode) loading_present(ren, tex, fb, gamedir);
    if (game_load_world(&game, gamedir, target, start_spawn, &px, &py, &pdir, &bgm_idx) != 0) {
        fprintf(stderr, "cannot load scenario or map %s\n", target);
        game_script_stop(&game);
        if (sdl_ready) {
            audio_free(&au);
            free(fb);
            SDL_DestroyTexture(tex);
            SDL_DestroyRenderer(ren);
            SDL_DestroyWindow(win);
            SDL_Quit();
        }
        item_bank_free(&items);
        free_char(&pl);
        sf_i18n_free(&i18n);
        return 1;
    }

    play_net pnet;
    int net_fail = 0; /* the page the title shows when the session could not start */
    memset(&pnet, 0, sizeof pnet);
    if (g_net_req.mode && !crop_mode) {
        if (!net_rec_ok) pnet_make_record(&net_rec, &game, "Player", NULL, 0, 0, 0, 0);
        int net_map = (int)strtol(target, NULL, 10);
        net_rec.scenario = net_map;
        net_rec.entry = start_spawn;
        net_rec.x = px;
        net_rec.y = py;
        net_rec.facing = pdir;
        char nerr[160] = "";
        if (pnet_start(&pnet, &g_net_req, gamedir, &net_rec, &items, &game, nerr, sizeof nerr) != 0) {
            /* the original shows error 3 (host) or 1 (client) on the title (0x41d970) */
            fprintf(stderr, "net: %s\n", nerr);
            net_fail = g_net_req.mode == 1 ? 3 : 1;
            memset(&pnet, 0, sizeof pnet);
        } else {
            fprintf(stderr, "net: %s as map %d at %d,%d\n", g_net_req.mode == 1 ? "hosting" : "joining", net_map,
                    (int)px, (int)py);
        }
    }

    int talk_npc_idx = -1, use_obj_idx = -1, talk_partner = 0;
    int want_shot = 0, pause_shot = 0; /* PrintScreen; Pause's picture not yet beside a save */
    if (crop_dlg) {
        /* Stand next to the NPC and run its script, answering as told. */
        int who = -1;
        for (int i = 0; i < MAX_NPCS && who < 0; i++) {
            if (!world.npcs[i].active || !world.npcs[i].mean) continue;
            if (crop_npc && !ci_eq(crop_npc, world.npcs[i].name)) continue;
            const npc_t *n = &world.npcs[i];
            int jx, jy;
            sf_nav_world_to_cell(&world.nav, n->x + 160, n->y + 160, &jx, &jy);
            if (sf_nav_nearest_walkable(&world.nav, jx, jy, 6, &jx, &jy))
                sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
            game.px = px;
            game.py = py;
            if (game_check_npc(&game, i)) who = i;
        }
        if (who < 0) {
            fprintf(stderr, "no NPC with dialogue in %s\n", target);
            game_script_stop(&game);
            world_free(&world);
            item_bank_free(&items);
            free_char(&pl);
            sf_i18n_free(&i18n);
            return 1;
        }
        const npc_t *n = &world.npcs[who];
        if (n->x != px || n->y != py) pdir = sf_world_dir8(n->x - px, n->y - py);
        for (const char *c = crop_pick; c && *c && dlg.open; ) {
            if (*c >= '0' && *c <= '9' && dlg.nitems > 0) {
                dlg_finish(&game, atoi(c));
            } else if (dlg.nitems > 0) {
                dlg_back_out(&game);
            } else { /* page through this box until the script moves on */
                int box = game.talk_serial;
                while (dlg.open && game.talk_serial == box) dlg_advance(&game, &cfg.ui, -1);
            }
            while (*c && *c != ',') c++;
            if (*c == ',') c++;
        }
    }
    if (crop_mode && world.has_mct) {
        /* Headless checks of the scripts: stand by an object (by its
         * Scenario.Mct id), let the script tick, then use the object. */
        for (int i = 0; crop_goto >= 0 && i < world.mct.nobjs; i++) {
            const sf_mct_obj *o = &world.mct.objs[i];
            if (o->id != crop_goto) continue;
            int jx, jy;
            sf_nav_world_to_cell(&world.nav, o->x, o->y, &jx, &jy);
            if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy))
                sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
            game.px = px;
            game.py = py;
            break;
        }
        for (int n = 0; n < crop_ticks && n < 100000 && !dlg.open; n++) game_script_tick(&game);
        if (crop_ticks > 0)
            fprintf(stderr, "rain: %d streaks, colour %d,%d,%d\n", game.nrain,
                    game.rain_rgb[0], game.rain_rgb[1], game.rain_rgb[2]);
        for (int i = 0; (crop_bowgun || crop_weapon >= 0) && items.has_ibn && i < items.ibn.count; i++) {
            const sf_item *it = &items.ibn.items[i];
            if (it->cat != SF_ITEM_WEAPON || (crop_weapon >= 0 ? it->id != crop_weapon : it->subtype != 5))
                continue;
            memset(&inv.eq_st[SF_EQUIP_WEAPON], 0, sizeof inv.eq_st[SF_EQUIP_WEAPON]);
            inv.eq_st[SF_EQUIP_WEAPON].durability = 100;
            inv.eq_st[SF_EQUIP_WEAPON].identified = 1;
            inv.eq[SF_EQUIP_WEAPON] = it;
            game_player_stats(&game, NULL);
            fprintf(stderr, "bowgun: %s, attack kept %d%%\n", it->name, sf_pstat_bowgun_pct(game.eff));
            break;
        }
        if (crop_pstatus && !partner_show_status(&game))
            fprintf(stderr, "pstatus: the companion is not free\n");
        if (crop_card > 0) { /* N ticks of blackjack: HIT the given times, then STAND */
            game_command(&game, SF_SCS_OP_STARTCARDGAME, NULL, 0);
            int hits = 0;
            for (int n = 0; n < crop_card && game.card_on; n++) {
                if (game.card_dealt && !game.card_stood && !game.card_pending && game.card_t % 15 == 0)
                    game.card_click = hits++ < crop_card_hits ? 1 : 2;
                game_card_tick(&game);
            }
            for (int r = 0; r < 2; r++) {
                const sf_card_hand *h = r ? &game.card.player : &game.card.house;
                fprintf(stderr, "card: %s", r ? "player" : "house ");
                for (int i = 0; i < h->n; i++)
                    fprintf(stderr, " %d/%d%s", h->c[i] >> 16 & 15, h->c[i] & 0xffff,
                            h->c[i] & SF_CARD_DOWN ? "v" : "");
                fprintf(stderr, " = %d\n", sf_card_value(h));
            }
            fprintf(stderr, "card: %s, result %d, end %d\n", game.card_on ? "on" : "closed",
                    game.card_result, game.card_end);
        }
        if (crop_vis >= 0) { /* a click on every tick once input counts */
            int32_t a = crop_vis;
            game_command(&game, SF_SCS_OP_STARTVISUAL, &a, 1);
            for (int n = 0; n < crop_vis_ticks && game.vis_len >= 0; n++) {
                game.vis_click = n + 1 < crop_vis_ticks && n >= 300;
                game_visual_tick(&game);
            }
            fprintf(stderr, "visual %d: %s, page %d of %d, tick %d\n", crop_vis,
                    game.vis_len >= 0 ? "on screen" : "closed", game.vis_page,
                    game.vis_loaded ? game.vis_upd.npatterns : 0, game.vis_tick);
        }
        if (crop_identify) { /* --crop-identify OUT: the Identify pick, step by step, then the window as it waits */
            sf_item_cat cats[3] = { SF_ITEM_WEAPON, SF_ITEM_ARMOR, SF_ITEM_ACCESSORY };
            int added = 0;
            for (int k = 0; k < 3; k++) {
                for (int n = 0; n < items.ibn.count; n++) {
                    const sf_item *c = &items.ibn.items[n];
                    if (c->cat != cats[k] || c->rarity < 1) continue;
                    sf_econ_state st = { 0 };
                    st.identified = k == 2; /* two unknown items and one known */
                    if (inv_add(&inv, c, &st) > 0) added++;
                    break;
                }
            }
            game.ps.spell_flags[SF_SPELL_IDENTIFY] = 1;
            int hp = 100;
            fprintf(stderr, "identify: %d items added; castable idle %d\n", added,
                    game_can_cast(&game, SF_SPELL_IDENTIFY, hp, 100));
            game_identify_begin(&game);
            fprintf(stderr, "identify: waiting %d, window open %d, castable while busy %d\n", game.identify_pick,
                    inv.open, game_can_cast(&game, SF_SPELL_IDENTIFY, hp, 100));
            /* the three just added are the first three (an item is pushed at the head, 0x466bc0), the
             * last added in front: entry first - i is the i-th one added */
            int idl[3] = { 1, 1, 1 }, first = added - 1;
#define ADDED(i) (first - (i))
            for (int i = 0; i < 3 && i < added; i++) idl[i] = inv.bag_st[ADDED(i)].identified;
            for (int i = 0; i < added; i++)
                fprintf(stderr, "identify: bag %d at %d,%d identified %d\n", i, inv.bag_at[i].gx, inv.bag_at[i].gy,
                        inv.bag_st[i].identified);
            int r_known = added > 2 ? game_identify_click(&game, &inv, inv.bag_at[ADDED(2)].gx, inv.bag_at[ADDED(2)].gy) : -1;
            int r_empty = game_identify_click(&game, &inv, 8, 3);
            fprintf(stderr, "identify: known item -> %d, empty cell -> %d, still waiting %d\n", r_known, r_empty,
                    game.identify_pick);
            int r_unk = added > 0 ? game_identify_click(&game, &inv, inv.bag_at[ADDED(0)].gx, inv.bag_at[ADDED(0)].gy) : -1;
            fprintf(stderr, "identify: unknown item -> %d (identified %d -> %d), waiting %d\n", r_unk, idl[0],
                    added > 0 ? inv.bag_st[ADDED(0)].identified : -1, game.identify_pick);
#undef ADDED
            game_identify_begin(&game); /* the second unknown one stays for the picture */
        }
        if (crop_drops >= 0) { /* --crop-drops T: six drops beside the player, T ticks into their fall */
            static const struct { int cat, rar; } WANT[6] = { { 0, 3 }, { 1, 2 }, { 2, 0 }, { 3, 0 }, { 4, 0 }, { 0, 0 } };
            int placed = 0, slots[6];
            for (int k = 0; k < 6; k++) {
                const sf_item *pick = NULL;
                for (int n = 0; n < items.ibn.count && !pick; n++) {
                    const sf_item *c = &items.ibn.items[n];
                    if ((int)c->cat == WANT[k].cat && c->rarity == WANT[k].rar &&
                        (WANT[k].cat != 4 || c->id == 0 || k != 4)) pick = c;
                }
                if (!pick) continue;
                slots[placed++] = world_spawn_drop(&world, &items, pick, px + (k - 3) * 90 + 40, py + 80 + (k & 1) * 50);
            }
            for (int n = 0; n < crop_drops; n++)
                for (int k = 0; k < placed; k++)
                    if (slots[k] >= 0 && sf_drop_fall_step(&world.drops[slots[k]].fall))
                        fprintf(stderr, "drop %d lands at tick %d: clip 0x%x\n", k, n + 1,
                                sf_drop_land_clip(world.drops[slots[k]].item->cat, world.drops[slots[k]].item->id));
            fprintf(stderr, "drops: %d placed, height of the first %d\n", placed,
                    placed > 0 && slots[0] >= 0 ? (int)world.drops[slots[0]].fall.height : -1);
        }
        if (crop_trap > 0) { /* scripts and missiles; the player steps into the first jet */
            int jets = 0, shots = 0, hurt = 0, hits = 0, effects = 0, placed = 0;
            for (int n = 0; n < crop_trap && n < 100000; n++) {
                int before[MAX_MISSILES];
                for (int j = 0; j < MAX_MISSILES; j++) before[j] = missile_live(&world.missiles[j]);
                game_script_tick(&game);
                for (int j = 0; j < MAX_MISSILES; j++) {
                    const missile_t *b = &world.missiles[j];
                    if (before[j] || !missile_live(b)) continue;
                    if (b->trap && b->kind == MS_FX) {
                        jets++;
                        if (!placed) { /* the middle of its strip */
                            placed = 1;
                            game.px = px = b->x + (b->box[0] + b->box[2]) / 2;
                            game.py = py = b->y + (b->box[1] + b->box[3]) / 2;
                            fprintf(stderr, "trap: player put at %d,%d in a jet facing %d, life %d\n",
                                    (int)px, (int)py, b->chart, b->life);
                        }
                    } else if (b->trap) shots++;
                    else effects++;
                }
                int d = game_missiles_tick(&game, px, py, NULL, NULL);
                hurt += d;
                hits += d > 0;
            }
            fprintf(stderr, "trap: %d jets, %d shots, %d effects in %d ticks; %d hits, %d damage\n",
                    jets, shots, effects, crop_trap, hits, hurt);
        }
        if (crop_cmd && *crop_cmd) {
            game_player_stats(&game, NULL);
            game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX];
        }
        for (const char *c = crop_cmd; c && *c; ) { /* NAME,a,b,...;NAME,... */
            char name[32];
            int32_t a[16];
            int na = 0, nl = 0, op = -1;
            while (*c && *c != ',' && *c != ';' && nl < (int)sizeof name - 1) name[nl++] = *c++;
            name[nl] = 0;
            while (*c == ',' && na < 16) a[na++] = (int32_t)strtol(c + 1, (char **)&c, 10);
            while (*c && *c != ';') c++;
            if (*c == ';') c++;
            for (int k = 0; k < SF_SCS_NOPCODES; k++)
                if (!strcmp(name, sf_scs_opcode_name(k))) op = k;
            if (!strcmp(name, "TICK")) {
                for (int n = 0; n < (na ? a[0] : 1) && n < 100000; n++) game_script_tick(&game);
            } else if (!strcmp(name, "KILL")) { /* scenario enemy a[0] falls, as to a blow */
                for (int k = 0; na && k < MAX_ENEMIES; k++) {
                    enemy_t *e = &world.enemies[k];
                    if (!e->active || e->state == ST_DEAD || e->mct_idx < 0 ||
                        world.mct.enemies[e->mct_idx].id != a[0])
                        continue;
                    e->hp = 0;
                    e->state = ST_DEAD;
                    e->anim = E_ANIM_DIE;
                    game_enemy_dies(&game, e);
                }
            } else if (op >= 0) {
                game_command(&game, op, a, na);
            } else {
                fprintf(stderr, "--crop-cmd: no command %s\n", name);
            }
        }
        for (int i = 0; crop_cmd && i < MAX_DROPS; i++) { /* what CREATEITEM and the drop tables put down */
            const drop_t *d = &world.drops[i];
            if (d->active && d->item && d->item->cat == SF_ITEM_MISC && d->item->id == 0)
                fprintf(stderr, "drop %d: gold %d at (%d, %d)\n", i, (int)d->amount, (int)d->x, (int)d->y);
        }
        if (test_npc && game_npc_selftest(&game)) return 1;
        game_sync_objects(&game);
        for (int i = 0; crop_use >= 0 && i < MAX_SOBJS; i++)
            if (world.sobjs[i].active && world.sobjs[i].mct_id == crop_use) {
                if (!game_check_obj(&game, i))
                    fprintf(stderr, "object %d has nothing to run\n", crop_use);
                game_sync_objects(&game);
                break;
            }
    }
    /* Headless check of enemy behaviour: the player stands still next to the
     * first enemy and the others think for that many ticks. */
    for (int i = 0; crop_mode && crop_sim > 0 && i < MAX_ENEMIES; i++) {
        const enemy_t *first = &world.enemies[i];
        if (!first->active || !first->brain) continue;
        static const int32_t off[8][2] = { {500, 0}, {0, 500}, {-500, 0}, {0, -500},
                                           {350, 350}, {-350, -350}, {350, -350}, {0, 0} };
        for (int k = 0; k < 8; k++)
            if (sf_nav_world_walkable(&world.nav, first->x + off[k][0], first->y + off[k][1])) {
                px = first->x + off[k][0];
                py = first->y + off[k][1];
                break;
            }
        int swings[MAX_ENEMIES] = {0}, blows[MAX_ENEMIES] = {0}, hurt[MAX_ENEMIES] = {0};
        int shot_hurt = 0, shots = 0, pkills = 0, mkills = 0;
        if (crop_mine) {
            game_player_stats(&game, NULL);
            game.px = first->x;
            game.py = first->y;
            int32_t hp0 = first->hp, carried = game.ps.mines;
            int laid = game_lay_mine(&game);
            fprintf(stderr, "mine: carried %d, laid %d, power %d, %s hp %d\n", (int)carried, laid, (int)sf_pstat_mine_power(game.eff, items.has_tbd ? &items.tbd : NULL),
                    first->name, (int)hp0);
            for (int t = 0; t < 60; t++) game_missiles_tick(&game, px, py, &mkills, NULL); /* armed at 45, blast next tick */
            fprintf(stderr, "mine: %s hp %d after the blast, %d killed, %d mines left\n", first->name,
                    (int)first->hp, mkills, (int)game.ps.mines);
        }
        game.px = px; game.py = py;
        if (game.partner.active) partner_place(&game, px, py);
        for (int t = 0; t < crop_sim && t < 100000; t++) {
            shot_hurt += game_missiles_tick(&game, px, py, NULL, NULL);
            partner_tick(&game, px, py, &pkills, NULL);
            for (int j = 0; j < MAX_ENEMIES; j++) {
                enemy_t *e = &world.enemies[j];
                if (!e->active || !e->brain || e->state == ST_DEAD) continue;
                int was = e->state == ST_ATK, hit = e->hit_done;
                hurt[j] += enemy_tick(&game, e, &world.enemy_cache[e->asset_idx].caf, px, py, &au);
                swings[j] += !was && e->state == ST_ATK;
                blows[j] += was && !hit && e->hit_done;
            }
            for (int j = 0; j < MAX_MISSILES; j++)
                shots += missile_live(&world.missiles[j]) && world.missiles[j].anim_t == 0.0f;
        }
        fprintf(stderr, "sim missiles: %d launched, %d damage to the player\n", shots, shot_hurt);
        if (game.partner.active)
            fprintf(stderr, "sim partner %s (kind %d, level %d, folder %d): %d kills, exp %d, at %d,%d anim %d, hp %d/%d\n",
                    game.partner.look.name ? game.partner.look.name : "?", game.partner.kind,
                    (int)game.ps.stats[SF_PS_COMPANION_LEVEL], (int)game.partner.look.folder, pkills,
                    (int)game.ps.stats[SF_PS_COMPANION_EXP], (int)game.partner.x, (int)game.partner.y,
                    game.partner.anim, (int)game.partner.hp, (int)game.partner.st.hp_max);
        else
            fprintf(stderr, "sim partner: none (companion %d, down %d, %d kills before)\n",
                    (int)game.ps.stats[SF_PS_COMPANION], (int)game.ps.stats[SF_PS_COMPANION_DOWN], pkills);
        for (int j = 0; j < MAX_MISSILES; j++)
            if (world.missiles[j].kind == MS_SHOT && world.missiles[j].m.active)
                fprintf(stderr, "sim missile in flight at %d,%d facing %d\n",
                        (int)sf_missile_x(&world.missiles[j].m), (int)sf_missile_y(&world.missiles[j].m),
                        world.missiles[j].m.dir);
        for (int j = 0; j < MAX_ENEMIES; j++) {
            const enemy_t *e = &world.enemies[j];
            if (e->active && e->brain && swings[j])
                fprintf(stderr, "sim %s%s: %d swings, %d reached the swing's middle, %d damage, gap %d\n",
                        e->name, e->es.missile_id >= 0 ? " (thrower)" : "", swings[j], blows[j], hurt[j],
                        (int)sf_ai_gap(e->x, e->y, e->rect, px, py, PLAYER_RECT));
        }
        break;
    }
    if (crop_mode && crop_mine_show >= 0) {
        game_player_stats(&game, NULL);
        game.px = px;
        game.py = py;
        if (game.ps.mines <= 0) game.ps.mines = 3;
        int laid = game_lay_mine(&game);
        for (int m = 0; m < MAX_MISSILES; m++) /* a step aside, so the player does not cover it */
            if (world.missiles[m].kind == MS_FX && world.missiles[m].mine == 1) { world.missiles[m].x += 700; world.missiles[m].y += 300; }
        int mk = 0;
        for (int t = 0; t < crop_mine_show; t++) {
            if (t == crop_mine_boom) /* the child's touch: it ends, and the mine blasts on the next tick */
                for (int m = 0; m < MAX_MISSILES; m++)
                    if (world.missiles[m].kind == MS_FX && world.missiles[m].mine == 1) world.missiles[m].mine_gone = 1;
            game_missiles_tick(&game, px + 5000, py, &mk, &au);
        }
        int live = 0;
        for (int m = 0; m < MAX_MISSILES; m++) live += world.missiles[m].kind == MS_FX && world.missiles[m].mine == 1 && world.missiles[m].life > 0;
        fprintf(stderr, "mine-show: laid %d, ticks %d, armed mines still lying %d\n", laid, crop_mine_show, live);
    }
    /* Headless check of the bowgun: shoot that many bolts at the nearest
     * enemy, 600 world units away, and let them fly. */
    for (int i = 0, best = -1; crop_mode && crop_bolt > 0 && i <= MAX_ENEMIES; i++) {
        if (i < MAX_ENEMIES) {
            const enemy_t *e = &world.enemies[i];
            if (e->active && e->state != ST_DEAD &&
                (best < 0 || llabs((long long)e->x - px) + llabs((long long)e->y - py) <
                             llabs((long long)world.enemies[best].x - px) +
                             llabs((long long)world.enemies[best].y - py)))
                best = i;
            continue;
        }
        if (best < 0) break;
        enemy_t *e = &world.enemies[best];
        game.px = e->x - 600;
        game.py = e->y;
        int hp0 = e->hp, k = 0, ticks = 0;
        for (int n = 0; n < crop_bolt && e->state != ST_DEAD; n++) {
            game_fire_bolt(&game, best, 2);
            for (int t = 0; t < 30; t++, ticks++) game_missiles_tick(&game, game.px, game.py, &k, NULL);
            if (e->state == ST_HIT) e->state = ST_IDLE;
        }
        int fx = 0;
        for (int m = 0; m < MAX_MISSILES; m++) fx += world.missiles[m].kind == MS_FX;
        fprintf(stderr, "bolt %s: hp %d -> %d after %d ticks, %d killed, %d effects\n",
                e->name, hp0, e->hp, ticks, k, fx);
        game.px = px;
        game.py = py;
    }
    /* Headless check of casting: spell N (-1 = the first usable one) at the
     * nearest enemy, 500 away, until MP runs out or it dies. */
    if (crop_mode && crop_blood >= 0) {
        game_player_stats(&game, NULL);
        sf_pstat_item *wp = &game.eq[SF_EQUIP_WEAPON];
        int32_t keep_c = wp->opt[SF_OPT_ABSORB_CHANCE], keep_v = wp->opt[SF_OPT_ABSORB_VALUE];
        wp->present = 1;
        wp->opt[SF_OPT_ABSORB_CHANCE] = 30;
        wp->opt[SF_OPT_ABSORB_VALUE] = 1;
        int bleeds = 0;
        for (int t = 0; t < 10000; t++) bleeds += game_blow_absorb(&game) != 0;
        fprintf(stderr, "blood: absorption roll with a 30 %% chance: %d of 10000 blows bleed\n", bleeds);
        wp->opt[SF_OPT_ABSORB_CHANCE] = keep_c;
        wp->opt[SF_OPT_ABSORB_VALUE] = keep_v;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            enemy_t *e = &world.enemies[i];
            if (!e->active || e->state == ST_DEAD) continue;
            e->x = px + 300;
            e->y = py + 100;
            game_enemy_blood(&game, e);
            break;
        }
        for (int t = 0; t < crop_blood; t++) game_missiles_tick(&game, px, py, NULL, NULL);
        int live = 0;
        for (int m = 0; m < MAX_MISSILES; m++) live += world.missiles[m].kind == MS_FX && world.missiles[m].life > 0;
        fprintf(stderr, "blood: %d effects alive after %d ticks\n", live, crop_blood);
    }
    if (crop_mode && crop_miss >= 0) {
        game_miss_fx(&game, px, py, PLAYER_RECT);
        for (int i = 0, n = 0; i < MAX_ENEMIES && n < 2; i++) {
            if (!world.enemies[i].active || world.enemies[i].state == ST_DEAD) continue;
            game_miss_fx(&game, world.enemies[i].x, world.enemies[i].y, world.enemies[i].rect);
            n++;
        }
        for (int t = 0; t < crop_miss; t++) {
            game_missiles_tick(&game, px, py, NULL, NULL);
            for (int m = 0; m < MAX_MISSILES; m++)
                if (world.missiles[m].miss && t == crop_miss - 1)
                    fprintf(stderr, "miss: tick %d height %d shown %d life %d\n", t, world.missiles[m].height,
                            world.missiles[m].miss_shown, world.missiles[m].life);
        }
    }
    if (crop_mode && crop_portal) {
        game_player_stats(&game, NULL);
        game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX];
        game.ps.spell_flags[SF_SPELL_TRANSPORT] = 3;
        if (game.ps.spell_level[SF_SPELL_TRANSPORT] < 1) game.ps.spell_level[SF_SPELL_TRANSPORT] = 1;
        game.px = px;
        game.py = py;
        int hp = 50, ok = game_player_cast(&game, SF_SPELL_TRANSPORT, px + 1000, py, 0, 0, &hp, 50);
        fprintf(stderr, "portal: cast ok=%d at %d,%d (player %d,%d, town %d)\n", ok,
                (int)game.tportal.x, (int)game.tportal.y, (int)px, (int)py, (int)game.tportal.town);
        if (crop_portal == 2)
            for (int t = 0; t < 120; t++) { /* the flare comes within 90 ticks */
                game_missiles_tick(&game, px, py, NULL, NULL);
                game_portal_tick(&game, NULL);
            }
        if (ok && crop_portal == 1) { /* the picture: the player beside the flare */
            for (int k = 0; k < 200; k++) { /* until a flare starts, then a few of its frames */
                int before = game.tportal.wait[0];
                game_portal_tick(&game, NULL);
                if (game.tportal.wait[0] > before && game.tportal.age > 30) break; /* pieces settled */
            }
            for (int t = 0; t < 10; t++) game_missiles_tick(&game, px, py, NULL, NULL);
        }
        if (ok && (crop_portal == 3 || crop_portal == 4)) { /* the pieces alone: settled, or mid-drop */
            game.tportal.wait[0] = 1000;
            for (int t = crop_portal == 3 ? 40 : 11; t > 0; t--) game_portal_tick(&game, NULL);
        }
        if (ok && crop_portal == 2) { /* stand in it */
            game.px = game.tportal.x;
            game.py = game.tportal.y;
            game_portal_tick(&game, NULL);
            fprintf(stderr, "portal: in -> warp %d to %d entry %d\n", game.warp_pending,
                    (int)game.warp_scen, (int)game.warp_spawn);
            char to[16];
            int nb = 0;
            snprintf(to, sizeof to, "%08d", (int)game.warp_scen);
            if (game.warp_pending && game_load_world(&game, gamedir, to, game.warp_spawn, &px, &py, &pdir, &nb) == 0) {
                fprintf(stderr, "portal: arrived at %s %d,%d\n", to, (int)px, (int)py);
                game_portal_tick(&game, NULL); /* still standing on the town end: no bounce */
                fprintf(stderr, "portal: on arrival warp=%d\n", game.warp_pending);
                game.px = px + 400; /* step off, then back on */
                game_portal_tick(&game, NULL);
                game.px = px;
                game_portal_tick(&game, NULL);
                fprintf(stderr, "portal: back -> warp %d to %d spot %d,%d open=%d\n", game.warp_pending,
                        (int)game.warp_scen, (int)game.warp_x, (int)game.warp_y, game.tportal.active);
                game.warp_pending = 0;
                for (int t = 0; t < 120; t++) {
                    game_missiles_tick(&game, px + 400, py, NULL, NULL);
                    game.px = px + 400;
                }
            }
        }
    }
    if (crop_mode && crop_sure)
        for (int r = 0; r < SF_STAGGER_ROWS; r++) {
            game.ct.stagger[r][0] = 100;
            if (game.ct.stagger[r][1] < 30) game.ct.stagger[r][1] = 30;
        }
    /* The nearest enemy brought beside the player and hit with spell N until
     * it staggers, a few ticks into its mark (ice or stone). */
    if (crop_mode && crop_mark >= 0 && crop_mark < SF_PSTAT_NSPELLS) {
        game_player_stats(&game, NULL);
        game.ps.spell_flags[crop_mark] = 3;
        if (game.ps.spell_level[crop_mark] < 1) game.ps.spell_level[crop_mark] = 1;
        int best = -1;
        for (int i = 0; i < MAX_ENEMIES; i++)
            if (world.enemies[i].active && world.enemies[i].state != ST_DEAD && world.enemies[i].brain) {
                best = i;
                break;
            }
        if (best >= 0) {
            enemy_t *e = &world.enemies[best];
            e->x = px + 350;
            e->y = py + 50;
            e->state = ST_IDLE;
            game.px = px;
            game.py = py;
            int k = 0, hp = 50, tries = 0;
            for (; tries < 20 && e->state != ST_HIT && e->state != ST_DEAD; tries++) {
                game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX];
                game_player_cast(&game, crop_mark, e->x, e->y, 1, 0, &hp, 100);
                for (int t = 0; t < 40 && e->state != ST_HIT; t++)
                    game_missiles_tick(&game, game.px, game.py, &k, NULL);
            }
            for (int t = 0; t < 6; t++) game_missiles_tick(&game, game.px, game.py, &k, NULL);
            fprintf(stderr, "mark: %s after %d casts: state hit=%d mark=%d\n", e->name, tries,
                    e->state == ST_HIT, e->mark);
        }
    }
    /* Spell N at a level, cast once east at up to five enemies brought in
     * front of the player (on an arc 600 away or --crop-ring R, or in a row
     * with --crop-row),
     * then `ticks` ticks: who it struck and how often, for the picture. */
    if (crop_mode && crop_spell >= 0 && crop_spell < SF_PSTAT_NSPELLS) {
        game_player_stats(&game, NULL);
        game.ps.spell_flags[crop_spell] = 3;
        game.ps.spell_level[crop_spell] = crop_spell_lv;
        game.px = px;
        game.py = py;
        int idx[5], n = 0;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            enemy_t *e = &world.enemies[i];
            if (!e->active || e->state == ST_DEAD) continue;
            if (n >= 5) {
                e->x = px - 3000; /* the rest out of the way */
                e->y = py - 3000;
                continue;
            }
            double a = (n - 2) * 0.35;
            e->x = crop_row ? px + 350 + 160 * n : px + (int32_t)(cos(a) * crop_ring);
            e->y = crop_row ? py : py - (int32_t)(sin(a) * crop_ring);
            e->state = ST_IDLE;
            idx[n++] = i;
        }
        int hp0[5], hits[5] = { 0 }, k = 0, hp = 50, lv = 0;
        for (int j = 0; j < n; j++) hp0[j] = world.enemies[idx[j]].hp;
        int cost = game_spell_cost(&game, crop_spell, &lv);
        game.eff[SF_PS_MP] = cost > game.eff[SF_PS_MP_MAX] ? cost : game.eff[SF_PS_MP_MAX];
        int ok = 0, hurt = 0;
        if (crop_by_foe && n > 2) {
            game_enemy_cast_test(&game, idx[2], crop_spell, crop_spell_lv);
            ok = 1;
        } else {
            int chart = game_cast_chart(&pl.caf, crop_spell, 1);
            fprintf(stderr, "cast chart %d (%d frames, then chart %d: %d), wait %d ticks, hold %d frames\n", chart,
                    caf_len(&pl.caf, chart, 1), chart + 1, caf_len(&pl.caf, chart + 1, 1),
                    game_cast_wait(&game, &pl.caf, crop_spell, 1), game_cast_hold(&game, crop_spell));
            ok = game_player_cast(&game, crop_spell, px + crop_ring, py, 1, game_cast_wait(&game, &pl.caf, crop_spell, 1),
                                  &hp, 100);
        }
        for (int t = 0; t < crop_spell_ticks; t++) {
            int before[5];
            for (int j = 0; j < n; j++) before[j] = world.enemies[idx[j]].hp;
            hurt += game_missiles_tick(&game, game.px, game.py, &k, NULL);
            for (int j = 0; j < n; j++) {
                enemy_t *e = &world.enemies[idx[j]];
                if (e->hp != before[j]) hits[j]++;
                if (e->state == ST_HIT) e->state = ST_IDLE; /* stand still for the next hit */
            }
            int shots = 0, fx = 0;
            for (int m = 0; m < MAX_MISSILES; m++)
                if (missile_live(&world.missiles[m])) {
                    if (world.missiles[m].kind == MS_SHOT) shots++;
                    else fx++;
                }
            fprintf(stderr, "spell tick %d: %d shots, %d effects, player hurt %d\n", t, shots, fx, hurt);
        }
        fprintf(stderr, "spell %d at level %d (cast level %d): ok=%d; player hurt %d\n", crop_spell,
                crop_spell_lv, lv, ok, hurt);
        for (int j = 0; j < n; j++) {
            const enemy_t *e = &world.enemies[idx[j]];
            fprintf(stderr, "  %s at %+d,%+d: hp %d -> %d, hit on %d ticks\n", e->name, (int)(e->x - px),
                    (int)(e->y - py), hp0[j], e->hp, hits[j]);
        }
        for (int m = 0; m < MAX_MISSILES; m++) {
            const missile_t *b = &world.missiles[m];
            if (missile_live(b) && b->kind == MS_SHOT)
                fprintf(stderr, "  shot at %+d,%+d facing %d\n", (int)(sf_missile_x(&b->m) - px),
                        (int)(sf_missile_y(&b->m) - py), b->m.dir);
        }
    }
    for (int i = 0; crop_mode && test_corpse && i < MAX_ENEMIES; i++) {
        enemy_t *e = &world.enemies[i];
        if (!e->active || !e->has_es || e->hole || e->mct_idx < 0 || e->asset_idx < 0 || !game.enemy_dead) continue;
        const sf_caf *caf = &world.enemy_cache[e->asset_idx].caf;
        int len = caf_len(caf, E_ANIM_DIE, caf->nanims > E_ANIM_DIE &&
                          sf_caf_chart_length(&caf->anims[E_ANIM_DIE].charts[8]) > 0 ? 8 : 0);
        e->hp = 0;
        e->state = ST_DEAD;
        e->anim = E_ANIM_DIE;
        game_enemy_dies(&game, e);
        int told = -1, early = game.enemy_dead[e->mct_idx];
        for (int t = 0; t < 1000 && told < 0; t++) {
            int before = game.enemy_dead[e->mct_idx];
            int done = game_corpse_tick(&game, e, caf);
            if (done || (!before && game.enemy_dead[e->mct_idx])) told = t;
        }
        fprintf(stderr, "corpse %s: animation %d frames, scenario told at tick %d (expected %d), told before the corpse ticked: %d\n",
                e->name, len, told, len + 119, early);
        fprintf(stderr, "corpse: %s\n", early == 0 && told == len + 119 ? "ok" : "WRONG");
        break;
    }
    for (int i = 0; crop_mode && test_loot && i < MAX_ENEMIES; i++) {
        enemy_t *e = &world.enemies[i];
        if (!e->active || !e->has_es || e->es.gold_chance <= 0) continue;
        int golds = 0, wrong = 0, trials = 2000;
        for (int t = 0; t < trials; t++) {
            for (int d = 0; d < MAX_DROPS; d++) world.drops[d].active = 0;
            game_enemy_killed(&game, e);
            for (int d = 0; d < MAX_DROPS; d++) {
                if (!world.drops[d].active || world.drops[d].amount <= 0) continue;
                golds++;
                if (world.drops[d].x != e->x + e->rect[2] || world.drops[d].y != e->y + e->rect[3] + 100) wrong++;
            }
        }
        fprintf(stderr, "loot %s: gold chance %d%%: %d of %d kills dropped gold, %d at the wrong place (expected %d,%d)\n",
                e->name, (int)e->es.gold_chance, golds, trials, wrong, (int)(e->x + e->rect[2]), (int)(e->y + e->rect[3] + 100));
        int sparks = 0;
        for (int t = 0; t < trials; t++) {
            for (int m = 0; m < MAX_MISSILES; m++) world.missiles[m].kind = MS_SHOT, world.missiles[m].m.active = 0, world.missiles[m].life = 0;
            game_extra_spark(&game, e);
            for (int m = 0; m < MAX_MISSILES; m++) sparks += missile_live(&world.missiles[m]) && world.missiles[m].kind == MS_FX;
        }
        fprintf(stderr, "loot: extra spark on %d of %d blows (expected about 20%%)\n", sparks, trials);
        fprintf(stderr, "loot: %s\n", wrong == 0 && golds > 0 && sparks > trials * 15 / 100 && sparks < trials * 25 / 100 ? "ok" : "WRONG");
        break;
    }
    if (crop_mode && test_chase) {
        /* The five enemies nearest the spawn walk at the player (who stands still) through the real
         * walls and the other bodies: the gap to him every 50 ticks. */
        int idx[5], n = 0;
        for (int pass = 0; pass < 5; pass++) {
            int best = -1;
            for (int i = 0; i < MAX_ENEMIES; i++) {
                const enemy_t *e = &world.enemies[i];
                if (!e->active || e->state == ST_DEAD || e->hole || !e->has_es || e->asset_idx < 0) continue;
                int taken = 0;
                for (int k = 0; k < n; k++) taken |= idx[k] == i;
                if (taken) continue;
                if (best < 0 || llabs((long long)e->x - px) + llabs((long long)e->y - py) <
                                llabs((long long)world.enemies[best].x - px) + llabs((long long)world.enemies[best].y - py))
                    best = i;
            }
            if (best >= 0) idx[n++] = best;
        }
        game.px = px;
        game.py = py;
        for (int k = 0; k < n; k++) {
            enemy_t *e = &world.enemies[idx[k]];
            fprintf(stderr, "chase: enemy %d (%s) starts %d units away", idx[k], e->name,
                    (int)sqrt(((double)e->x - px) * ((double)e->x - px) + ((double)e->y - py) * ((double)e->y - py)));
            for (int t = 1; t <= 300; t++) {
                enemy_tick(&game, e, &world.enemy_cache[e->asset_idx].caf, px, py, NULL);
                if (e->state == ST_ATK && e->anim_t > 0.0f) e->state = ST_IDLE; /* no blows: only the walk is measured */
                if (t % 50 == 0)
                    fprintf(stderr, ", %d", (int)sqrt(((double)e->x - px) * ((double)e->x - px) + ((double)e->y - py) * ((double)e->y - py)));
            }
            fprintf(stderr, " (slide %d)\n", e->walk.slide);
        }
    }
    if (crop_mode && test_tickcost) {
        double sum = 0.0, worst = 0.0;
        const int nt = 600;
        int tk = 0;
        game.px = px;
        game.py = py;
        int hop = 0;
        int32_t x_was[MAX_ENEMIES], y_was[MAX_ENEMIES];
        for (int i = 0; i < MAX_ENEMIES; i++) { x_was[i] = world.enemies[i].x; y_was[i] = world.enemies[i].y; }
        for (int t = 0; t < nt; t++) {
            struct timespec t0, t1;
            if (t % 60 == 0) { /* the player stands by the next live enemy, so that the pack is awake and walking */
                for (int k = 0; k < MAX_ENEMIES; k++) {
                    const enemy_t *e = &world.enemies[(hop + k) % MAX_ENEMIES];
                    if (e->active && !e->hole && e->state != ST_DEAD) {
                        px = e->x + 500;
                        py = e->y;
                        hop = (hop + k + 1) % MAX_ENEMIES;
                        break;
                    }
                }
                game.px = px;
                game.py = py;
            }
            clock_gettime(CLOCK_MONOTONIC, &t0);
            game.pdir = pdir;
            game_tick_begin(&game);
            for (int i = 0; i < MAX_ENEMIES; i++) {
                enemy_t *e = &world.enemies[i];
                if (!e->active || e->hole) continue;
                const char_assets *ca = &world.enemy_cache[e->asset_idx];
                if (e->brain && e->state != ST_DEAD && e->has_es && e->asset_idx >= 0) {
                    enemy_tick(&game, e, &ca->caf, px, py, NULL);
                    if (e->state == ST_ATK && e->anim_t > 0.0f) e->state = ST_IDLE; /* no blows: only the walk */
                }
            }
            partner_tick(&game, px, py, &tk, NULL);
            game_tick_objects(&game, px, py, &tk, NULL);
            game_tick_effects(&game);
            clock_gettime(CLOCK_MONOTONIC, &t1);
            double ms = (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
            sum += ms;
            if (ms > worst) worst = ms;
        }
        int moved = 0;
        for (int i = 0; i < MAX_ENEMIES; i++) moved += world.enemies[i].active && (world.enemies[i].x != x_was[i] || world.enemies[i].y != y_was[i]);
        fprintf(stderr, "tickcost: %s: %d ticks, avg %.3f ms, worst %.3f ms (%d enemies moved, %d walls)\n", world.scenario_id, nt, sum / nt, worst, moved, world.nav.nwalls);
    }
    if (crop_mode && test_reach) {
        game.px = px;
        game.py = py;
        game_reach_test(&game, px, py);
    }
    if (crop_mode && test_walker) {
        /* A walker at the origin and a target 1000 east, standing still, so that every tick is a
         * roll (interval 1) or a keep (interval 4): the rolls land inside -60..+60 degrees. */
        sf_rng r;
        sf_rng_seed(&r, 12345);
        int bad = 0, rolls = 0, jittered = 0, ticks = 20000;
        double amin = 99.0, amax = -99.0;
        for (int every = 1; every <= 4; every += 3) {
            sf_walker w;
            sf_walker_start(&w, 0, 0);
            int changes = 0;
            int32_t lx = 0, ly = 0;
            for (int t = 0; t < ticks; t++) {
                sf_walker_goal(&w, &r, every, 40, 0, 0, 1000.0, 0.0);
                if (w.gx != lx || w.gy != ly) changes++;
                lx = w.gx; ly = w.gy;
                if (w.gx != 1000 || w.gy != 0) {
                    double a = atan2((double)w.gy, (double)w.gx) * 180.0 / 3.14159265358979;
                    if (a < amin) amin = a;
                    if (a > amax) amax = a;
                    jittered++;
                }
                rolls++;
            }
            /* standing still, the goal is never "reached" after the first tick, so rolls happen on
             * every `every`-th tick only */
            fprintf(stderr, "walker every %d chance 40%%: goal changed on %d of %d ticks\n", every, changes, ticks);
            if (every == 4 && (changes > ticks / 4 + 1 || changes < ticks / 4 / 3)) bad++;
        }
        fprintf(stderr, "walker: jittered goals %d of %d, angle %.1f..%.1f degrees (limit +-60)\n", jittered, rolls, amin, amax);
        if (amin < -60.5 || amax > 60.5 || amax < 55.0 || amin > -55.0) bad++;
        fprintf(stderr, "walker: %s\n", bad ? "WRONG" : "ok");
    }
    if (crop_mode && test_walkstep) {
        /* 0x450080: the step is trunc(W[r] * 20), a run twice that, the animation frame floor(tick * W[r]) */
        static const int walk_ref[10] = { 13, 15, 16, 16, 17, 20, 23, 24, 25, 26 };
        static const int frames_ref[10][12] = {
            { 0, 0, 1, 2, 2, 3, 4, 4, 5, 6, 6, 7 }, { 0, 0, 1, 2, 3, 3, 4, 5, 6, 6, 7, 8 },
            { 0, 0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 8 }, { 0, 0, 1, 2, 3, 4, 5, 5, 6, 7, 8, 9 },
            { 0, 0, 1, 2, 3, 4, 5, 6, 6, 7, 8, 9 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },
            { 0, 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12 }, { 0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 12, 13 },
            { 0, 1, 2, 3, 5, 6, 7, 8, 10, 11, 12, 13 }, { 0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14 },
        };
        int bad = 0;
        for (int r = 0; r < 10; r++) {
            int w = sf_pstat_walk_units(r, 0, 0), ru = sf_pstat_walk_units(r, 1, 0);
            fprintf(stderr, "walkstep row %d: walk %d, run %d, frames", r, w, ru);
            for (int k = 0; k < 12; k++) {
                int f = sf_pstat_walk_frame(r, k);
                fprintf(stderr, " %d", f);
                bad += f != frames_ref[r][k];
            }
            fprintf(stderr, "\n");
            bad += w != walk_ref[r] || ru != 2 * walk_ref[r];
        }
        int pw = sf_pstat_walk_units(0, 0, 1), pr = sf_pstat_walk_units(0, 1, 1);
        fprintf(stderr, "walkstep Increased-Power Mode: walk %d, run %d (row 9 factor: 20 and 40 x 4/3)\n", pw, pr);
        bad += pw != 26 || pr != 53;
        fprintf(stderr, "walkstep: %s\n", bad ? "WRONG" : "ok");
    }
    for (int i = 0; crop_mode && test_foes && i < MAX_ENEMIES; i++) {
        enemy_t *e = &world.enemies[i];
        if (!e->active || !e->has_es) continue;
        int bad = game_foes_test(&game, e, px, py) + game_foes_chase_test(&game, px, py);
        fprintf(stderr, "foes: %s\n", bad ? "WRONG" : "ok");
        break;
    }
    for (int i = 0; crop_mode && test_sector && i < MAX_ENEMIES; i++) {
        enemy_t *e = &world.enemies[i];
        if (!e->active || !e->has_es) continue;
        static const int32_t ring[8][2] = { {70, 70}, {100, 0}, {70, -70}, {0, -100},
                                            {-70, -70}, {-100, 0}, {-70, 70}, {0, 100} };
        int bad = 0;
        for (int f = 0; f < 8; f++) {
            e->dir = f;
            fprintf(stderr, "sector facing %d reaches octants:", f);
            for (int k = 0; k < 8; k++) {
                int o = sf_world_dir8(ring[k][0], ring[k][1]);
                int hit = sf_enemy_blow_target(&game, e, 5000, e->x + ring[k][0], e->y + ring[k][1]) == 1;
                if (hit) fprintf(stderr, " %d", o);
                if (hit != (o == f || o == (f + 1) % 8 || o == (f + 7) % 8)) bad++;
            }
            fprintf(stderr, "\n");
        }
        e->dir = 0;
        fprintf(stderr, "sector: %s\n", bad ? "WRONG" : "ok");
        { /* 0x413ec0 on the raw world delta: 45-degree world sectors, 226 / 676 ... tenths of a degree */
            static const int chk[][3] = { {1,0,1}, {1,-1,2}, {0,-1,3}, {-1,-1,4}, {-1,0,5}, {-1,1,6}, {0,1,7}, {1,1,0},
                                          {2,1,0}, {1,2,0}, {5,-2,1}, {5,-3,2}, {-3,-5,4}, {0,0,1} };
            int bad3 = 0;
            for (unsigned k = 0; k < sizeof chk / sizeof chk[0]; k++)
                if (sf_world_dir8(chk[k][0], chk[k][1]) != chk[k][2]) bad3++;
            fprintf(stderr, "facing octants (0x413ec0): %s\n", bad3 ? "WRONG" : "ok");
        }
        { /* 0x413fd0 + 0x4140a0: the engine's short constants make 200 * sin(90 deg) cut to 199 */
            static const int want[8][2] = { {141,141}, {200,0}, {141,-141}, {0,-199}, {-141,-141}, {-199,0}, {-141,141}, {0,199} };
            int bad4 = 0;
            for (int f = 0; f < 8; f++) {
                int32_t gx, gy;
                sf_geom_point_from_angle(0, 0, sf_geom_facing_angle(f), 200, &gx, &gy);
                if (gx != want[f][0] || gy != want[f][1] || sf_geom_octant_of_angle(sf_geom_facing_angle(f)) != f) bad4++;
            }
            fprintf(stderr, "facing angles and points (0x413fd0, 0x4140a0, 0x4140f0): %s\n", bad4 ? "WRONG" : "ok");
        }
        if (game.partner.active) { /* the companion's blow: exactly its facing octant */
            int bad2 = 0;
            game.partner.ai.x = e->x - 60;
            game.partner.ai.y = e->y - 60;
            int want = sf_world_dir8(60, 60);
            for (int f = 0; f < 8; f++) {
                game.partner.ai.facing = f;
                int t = partner_blow_target(&game);
                fprintf(stderr, "companion facing %d: blow reaches %s\n", f, t == i ? "the enemy" : t < 0 ? "nobody" : "another");
                if ((t == i) != (f == want)) bad2++;
            }
            fprintf(stderr, "companion sector: %s\n", bad2 ? "WRONG" : "ok");
        }
        break;
    }
    if (crop_mode && test_shield) game_shield_test(&game);
    if (crop_mode && test_click) game_click_rules_test(&game);
    if (crop_mode && test_order) {
        game.px = px;
        game.py = py;
        game_order_test(&game);
    }
    if (crop_mode && crop_lvup >= 0) {
        game_player_stats(&game, NULL);
        const sf_tbd *ltbd = game.items->has_tbd ? &game.items->tbd : NULL;
        for (int k = 0; ltbd && k < crop_lvup_levels; k++) {
            sf_pstat before = game.ps;
            sf_pstat_levelup lu;
            if (sf_pstat_level_up(&game.ps, ltbd, &lu) && lu.leveled) game_levelup_msg(&game, &before);
        }
        for (int t = 0; t < crop_lvup; t++) game_lvmsg_tick(&game);
        fprintf(stderr, "levelup: level %d, message %dx%d at %d,%d, %d ticks left\n", (int)game.ps.stats[SF_PS_LEVEL],
                game.lvmsg_w, game.lvmsg_h, game.lvmsg_x, game.lvmsg_y, game.lvmsg_ticks);
        fputs(game.lvmsg, stderr);
        int ate = game_lvmsg_click(&game, (SCREEN_W - 640) / 2 + game.lvmsg_x + 2, game.lvmsg_y + 2);
        fprintf(stderr, "levelup: a click in it %s\n", ate ? "closed it" : "did nothing");
        if (ate) game.lvmsg_ticks = 1; /* keep it for the picture */
    }
    if (crop_mode && test_pt_abil) {
        game_player_stats(&game, NULL);
        game.px = px;
        game.py = py;
        game_partner_ability_test(&game, test_pt_abil);
    }
    if (crop_mode && test_pt_hit) {
        game_player_stats(&game, NULL);
        game_partner_hit_test(&game, test_pt_hit, test_pt_trials, NULL);
    }
    if (crop_mode && crop_cast >= -1) {
        game_player_stats(&game, NULL);
        game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX];
        int spell = crop_cast >= 0 ? crop_cast : game_first_spell(&game);
        if (spell >= 0 && spell < SF_PSTAT_NSPELLS && !game.ps.spell_flags[spell]) {
            game.ps.spell_flags[spell] = 3; /* the test teaches it at level 1 */
            if (game.ps.spell_level[spell] < 1) game.ps.spell_level[spell] = 1;
            fprintf(stderr, "cast: spell %d taught for the test\n", spell);
        }
        int best = -1;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            const enemy_t *e = &world.enemies[i];
            if (e->active && e->state != ST_DEAD &&
                (best < 0 || llabs((long long)e->x - px) + llabs((long long)e->y - py) <
                             llabs((long long)world.enemies[best].x - px) +
                             llabs((long long)world.enemies[best].y - py)))
                best = i;
        }
        fprintf(stderr, "cast: spell %d (%s) ok=%d cost=%d mp=%d/%d\n", spell,
                sf_spell_name(items.has_tbd ? &items.tbd : NULL, spell) ? sf_spell_name(&items.tbd, spell) : "?",
                game_spell_ok(&game, spell), game_spell_cost(&game, spell, NULL),
                (int)game.eff[SF_PS_MP], (int)game.eff[SF_PS_MP_MAX]);
        for (int i = 0; i < SF_PSTAT_NSPELLS; i++)
            if (game.ps.spell_flags[i])
                fprintf(stderr, "  knows %d %s lv %d\n", i, sf_spell_name(&items.tbd, i) ? sf_spell_name(&items.tbd, i) : "?",
                        (int)game.ps.spell_level[i]);
        if (best >= 0) {
            enemy_t *e = &world.enemies[best];
            game.px = e->x - 500;
            game.py = e->y;
            int hp0 = e->hp, casts = 0, k = 0, hp = 50, marks[3] = { 0, 0, 0 }, fx = 0, rehit = 0;
            int exp0 = game.ps.spell_exp[spell], lv0 = game.ps.spell_level[spell];
            while (e->state != ST_DEAD && casts < 40 &&
                   !(casts > 0 && sf_spell_look_of(spell)->shape == SF_SPELL_SELF) && /* toggles: once */
                   game_player_cast(&game, spell, e->x, e->y, 2, 0, &hp, 100)) {
                casts++;
                if (casts == 1) /* the object's first tick is the world's: it is made at age 0 */
                    for (int r = 0; r < MAX_RUNS; r++)
                        if (world.runs[r].active) {
                            fprintf(stderr, "cast: the spell object of spell %d is age %d the moment it is made\n",
                                    world.runs[r].spell, world.runs[r].age);
                            break;
                        }
                int iced = 0;
                for (int t = 0; t < 60; t++) {
                    game_missiles_tick(&game, game.px, game.py, &k, NULL);
                    for (int m = 0; m < MAX_MISSILES && !iced; m++) /* the ice rides the body */
                        iced = world.missiles[m].kind == MS_FX && world.missiles[m].life > 0 &&
                               world.missiles[m].follow == 2 + best;
                }
                fx += iced;
                if (e->state == ST_HIT && e->mark >= 0 && e->mark < 3) marks[e->mark]++;
                if (e->state == ST_HIT && e->mark == SF_MARK_FREEZE && !rehit++) {
                    /* petrified: a second hit must not restart it */
                    float left = e->state_timer;
                    game.hit_mark = SF_MARK_NONE;
                    game_strike(&game, e, 500.0, 0.0, 500.0);
                    fprintf(stderr, "cast: petrified, hit again: still %d, timer %.0f -> %.0f\n",
                            e->state == ST_HIT && e->mark == SF_MARK_FREEZE, left, e->state_timer);
                }
                if (e->state == ST_HIT) e->state = ST_IDLE;
                e->mark = SF_MARK_NONE;
            }
            fprintf(stderr, "cast: spell exp %d -> %d (level %d -> %d) after %d casts: one use per landed hit, none for the click\n",
                    exp0, (int)game.ps.spell_exp[spell], lv0, (int)game.ps.spell_level[spell], casts);
            fprintf(stderr, "cast: staggers none %d, chilled %d, petrified %d; ice on the body %d\n",
                    marks[0], marks[1], marks[2], fx);
            fprintf(stderr, "cast %s: hp %d -> %d after %d casts, mp left %d, %d killed, magic kills %d\n",
                    e->name, hp0, e->hp, casts, (int)game.eff[SF_PS_MP], k,
                    (int)game.ps.stats[SF_PS_KILLS_MAGIC]);
        }
        game.px = px;
        game.py = py;
    }
    static sf_audio au_off; /* no device: inventory ops run silent */
    if (crop_mode && crop_fight > 0) {
        fprintf(stderr, "fight: durability before");
        for (int k = 0; k < SF_EQUIP_ACCESSORY; k++)
            fprintf(stderr, " [%d] %d/%d", k, inv.eq[k] ? (int)inv.eq_st[k].durability : -1,
                    inv.eq[k] ? (int)inv.eq[k]->durability : -1);
        fprintf(stderr, "\n");
    }
    for (int i = 0, n = 0; crop_mode && i < MAX_ENEMIES && n < crop_fight; i++) {
        /* Headless check of the combat rules: trade blows until it drops. */
        enemy_t *e = &world.enemies[i];
        if (!e->active || e->state == ST_DEAD) continue;
        int swings = 0, taken = 0;
        if (e->has_es) { /* the numbers the rules give, for the table in the render notes */
            int32_t ps[4];
            game_player_stats(&game, ps);
            int elv = game_elem_vs(&game, e, 0), rlv = game_elem_vs(&game, e, 1);
            int pm = game.ct.elem_attack[elv + 10], em = game.ct.elem_defense[rlv + 10];
            fprintf(stderr, "table %-10s lv%d hp %4d def %3d eva %3d | player atk %d hit %d (%d%%) elem %+d x%d.%d -> dmg %d..%d",
                    e->name, (int)game.level, e->max_hp, e->es.defense, e->es.evasion, ps[0], ps[2],
                    sf_combat_hit_chance(ps[2], e->es.evasion), elv, pm / 10, pm % 10,
                    ps[0] * 9 * pm / 100 - e->es.defense > 0 ? ps[0] * 9 * pm / 100 - e->es.defense : 1,
                    ps[0] * 11 * pm / 100 - e->es.defense > 0 ? ps[0] * 11 * pm / 100 - e->es.defense : 1);
            for (int k = 0; k < SF_ENEMY_NATTACKS; k++) {
                if (e->es.attack[k] <= 0) continue;
                int def = ps[1] * em / 10, lo = 9 * e->es.attack[k] / 10 - def, hi = 11 * e->es.attack[k] / 10 - def;
                fprintf(stderr, " | slot%d atk %d hit %d (%d%%) def %d x%d.%d -> dmg %d..%d", k, e->es.attack[k],
                        e->es.hit[k], sf_combat_hit_chance(e->es.hit[k], ps[3]), ps[1], em / 10, em % 10,
                        lo < 1 ? 1 : lo, hi < 1 ? 1 : hi);
            }
            fprintf(stderr, "\n");
        }
        while (e->hp > 0 && swings < 10000) {
            int dmg = game_hit_enemy(&game, e);
            e->dealt += dmg < e->hp ? dmg : e->hp;
            e->hp -= dmg;
            taken += game_enemy_hits(&game, e, 0);
            game.hp_unapplied = 0; /* the fight test never subtracts HP */
            swings++;
        }
        e->state = ST_DEAD;
        e->x = px + 100 + 40 * n; e->y = py + 100;
        game_enemy_killed(&game, e);
        game_enemy_state(&game, e, 1);
        fprintf(stderr, "fight %s hp=%d element %d (levels %d attacking, %d resisting): %d swings, took %d; "
                "level %d exp %d gold-on-hand %d; mp %d, buffs moon %d berserk %d eshield %d mshield %d counter %d\n",
                e->name, e->max_hp, e->has_es ? (int)e->es.element : -1, game_elem_vs(&game, e, 0),
                game_elem_vs(&game, e, 1), swings, taken, (int)game.level, (int)game.exp, (int)game.gold,
                (int)game.eff[SF_PS_MP], game.buff_moon, game.buff_berserk, game.buff_eshield, game.buff_mshield,
                game.buff_counter);
        n++;
    }
    if (crop_mode && crop_fight > 0) {
        fprintf(stderr, "fight: durability after ");
        for (int k = 0; k < SF_EQUIP_ACCESSORY; k++)
            fprintf(stderr, " [%d] %d/%d", k, inv.eq[k] ? (int)inv.eq_st[k].durability : -1,
                    inv.eq[k] ? (int)inv.eq[k]->durability : -1);
        fprintf(stderr, "\n");
    }
    /* Headless check of the inventory: b<n> buys stock entry n of shop 0,
     * s<n> sells bag entry n, e<n> uses (wears) it, u<slot> takes gear off,
     * g<id> hands over special item id (SETITEMDIRECT), d<id> takes that
     * attribute medicine, q<slot*100+spell> puts a spell on a quick slot,
     * t<slot> uses a belt pocket, p<kills> counts kills and tries the power mode,
     * H<object id> CCHECKn on that object (far, beside, released, then 200 held ticks), w0 swaps the weapon set (CapsLock), r0 flips RUN/WALK, y<n> right clicks
     * gold pile n (the amount box), v<cat*1e8+id> picks up a drop (x<n> its gold, h1 item window open), c<cat*1e8+id> / f<..> CHECKITEMEXIST / DELETEITEM, n<op> runs one command (63) into NET flags 1, 2, T<attack> a trap jet on the player (negative: fixed damage), P<cat*1e8+id> prints its value and sale prices, L<mask> sets the weapon set locks, i0 rebuilds the base stats, a<n> lets n ticks pass (the belt's press), m<n> sets MP, z<amount> types into the box, j0 / j1 Enter / Esc. */
    int32_t ops_amount = 0;
    for (const char *c = crop_mode ? crop_ops : NULL; c && *c; ) {
        int n = atoi(c + 1), ok = 0, hp = 1;
        game.gold = inv.gold = inv_gold_total(&inv);
        inv.shop = *c == 'b' || *c == 's' ? &game.shops[0] : NULL;
        if (*c == 'b') ok = shop_buy(&inv, &cfg.ui, &game.gold, n);
        else if (*c == 's') { ok = inv_use(&inv, &au_off, &hp, 100, n) == 2; game.gold = inv.gold; }
        else if (*c == 'e') { int before = inv.bag_count; inv_use(&inv, &au_off, &hp, 100, n); ok = before != inv.bag_count || hp != 1; }
        else if (*c == 'm') { game.eff[SF_PS_MP] = n; ok = 1; } /* m<n>: MP to n */
        else if (*c == 'a') { for (int k = 0; k < n; k++) belt_press_tick(&inv); ok = 1; } /* a<n>: n ticks pass */
        else if (*c == 'u' && n >= 0 && n < SF_PSTAT_NEQUIP) ok = inv_unequip(&inv, n);
        else if (*c == 'w') ok = inv_swap_weapon_set(&inv, NULL, -1);
        else if (*c == 'r') { inv.run_mode ^= 1; ok = 1; }
        else if (*c == 'k' && n >= 0 && n < inv.bag_count && inv.bag_at[n].list == 0) {
            int gx, gy; /* k<n>: bag entry n into storage tab 0 */
            ok = grid_find(&inv, STORE_LIST0, item_w(inv.bag[n]), item_h(inv.bag[n]), &gx, &gy);
            if (ok) inv.bag_at[n] = (sf_cell){ STORE_LIST0, gx, gy, 0 };
        }
        else if (*c == 'x') { ops_amount = n; ok = 1; } /* x<n>: gold in the next pickup */
        else if (*c == 'h') { inv.open = n != 0; ok = 1; } /* h<0|1>: the item window */
        else if (*c == 'v' && game.items->has_ibn) { /* v<cat*1e8+id>: picks up a drop of that item (0x449ef0) */
            drop_t d;
            memset(&d, 0, sizeof d);
            d.item = sf_ibn_find(&game.items->ibn, (sf_item_cat)(n / 100000000), n % 100000000);
            d.active = d.item != NULL;
            d.amount = ops_amount;
            if (d.item) state_plain(d.item, &d.st);
            int bag0 = inv.bag_count, mines0 = game.ps.mines, left0 = d.amount;
            game_player_stats(&game, NULL);
            ok = game_pickup(&game, &d, &au_off);
            fprintf(stderr, "pickup %d: %s, bag %d -> %d, mines %d -> %d/%d, hand %s, gold on ground %d -> %d\n", n,
                    ok ? "taken" : "left on the ground", bag0, inv.bag_count, mines0, (int)game.ps.mines,
                    (int)game.eff[SF_PS_MINE_MAX], inv.held ? "full" : "empty", left0, (int)d.amount);
            for (int i = 0; i < inv.bag_count - bag0; i++) /* pushed at the head */
                fprintf(stderr, "  new entry: list %d cell %d,%d amount %d\n", inv.bag_at[i].list,
                        inv.bag_at[i].gx, inv.bag_at[i].gy, (int)inv.bag_st[i].amount);
        }
        else if (*c == 'V') { /* V<n>: the Hunter's volley at every enemy within 2000, then n world ticks (0x42b9e0) */
            for (int k = 0; k < MAX_ENEMIES; k++) /* stand 500 units from the first live enemy */
                if (world.enemies[k].active && world.enemies[k].state != ST_DEAD) {
                    game.px = world.enemies[k].x - 500;
                    game.py = world.enemies[k].y;
                    break;
                }
            int vol_ids[100], vol_n = game_volley_collect(&game, vol_ids);
            int fired = game_fire_volley(&game, 0, vol_ids, vol_n), kills = 0, first = -1, last_live = -1, spawned_at = -1;
            int hp0 = 0, hp1 = 0;
            for (int k = 0; k < MAX_ENEMIES; k++) if (world.enemies[k].active) hp0 += world.enemies[k].hp;
            for (int t = 0; t < n; t++) {
                game_tick_begin(&game);
                game_tick_objects(&game, game.px, game.py, &kills, NULL);
                game_tick_effects(&game);
                int live = 0, shown = 0;
                for (int k = 0; k < MAX_MISSILES; k++)
                    if (missile_live(&world.missiles[k]) && world.missiles[k].volley) {
                        live++;
                        shown += world.missiles[k].asset >= 0;
                    }
                if (live) last_live = t;
                if (shown && spawned_at < 0) spawned_at = t;
                hp1 = 0;
                for (int k = 0; k < MAX_ENEMIES; k++) if (world.enemies[k].active) hp1 += world.enemies[k].hp;
                if (hp1 < hp0 && first < 0) first = t;
            }
            fprintf(stderr, "volley: %d arrows; first drawn tick %d, first damage tick %d, last arrow tick %d, hp %d -> %d, kills %d\n",
                    fired, spawned_at, first, last_live, hp0, hp1, kills);
            ok = fired > 0;
        }
        else if (*c == 'l') { /* l0: knock the companion out, l1: hurt it to 1 HP, l2: HEALLIFE (0x430f80 op 7) */
            if (n == 0) { game.ps.stats[SF_PS_COMPANION_DOWN] = SF_PT_DOWN_TICKS; partner_setup(&game); }
            else if (n == 1 && game.partner.active) game.partner.hp = 1;
            else if (n == 2) game_command(&game, SF_SCS_OP_HEALLIFE, NULL, 0);
            ok = 1;
            fprintf(stderr, "companion: active %d hp %d/%d down %d\n", game.partner.active, game.partner.hp,
                    game.partner.st.hp_max, (int)game.ps.stats[SF_PS_COMPANION_DOWN]);
        }
        else if (*c == 'c') { /* c<cat*1e8+id>: CHECKITEMEXIST (0x430f80 op 58) */
            ok = game_query(&game, SF_SCR_Q_ITEM_EXISTS, n / 100000000, n % 100000000);
            fprintf(stderr, "exists %d: %d\n", n, ok);
        } else if (*c == 'f') { /* f<cat*1e8+id>: DELETEITEM (op 59) */
            int32_t a[2] = { n / 100000000, n % 100000000 }, before = inv.bag_count;
            game_command(&game, SF_SCS_OP_DELETEITEM, a, 2);
            ok = inv.bag_count != before;
            fprintf(stderr, "deleted %d: bag %d -> %d\n", n, before, inv.bag_count);
        }
        else if (*c == 'n') { /* n<op>: a one-command script of opcode op (63 GETPARTNERLIFE, ...) whose two
                               * operands are the NET flags 1 and 2, both starting at -7777 */
            sf_scs_op ops[2] = { { 5, 1 }, { 5, 2 } };
            sf_scs_cmd cmd = { n, 2, ops };
            sf_scs_sent sent = { 1, &cmd };
            sf_scs_status stt = { 0, SF_SCS_ST_ROUTIN, 0, 0 };
            sf_scs scs;
            memset(&scs, 0, sizeof scs);
            scs.nstatus = 1; scs.status = &stt;
            scs.nsentences = 1; scs.sentences = &sent;
            sf_scr vm;
            if (sf_scr_init(&vm, &scs, &game.globals, &game.vm.host, 1) == 0) {
                sf_scr_add_net_flag(&vm, 1, -7777);
                sf_scr_add_net_flag(&vm, 2, -7777);
                sf_scr_run(&vm, SF_SCS_ST_ROUTIN, 0);
                fprintf(stderr, "script op %d: flags %d, %d\n", n, (int)sf_scr_net_flag(&vm, 1, 0),
                        (int)sf_scr_net_flag(&vm, 2, 0));
                sf_scr_free(&vm);
                ok = 1;
            }
        }
        else if (*c == 'i') { /* i0: spoil the twelve rebuilt base stats, then rebuild them as a load does (0x44cac0) */
            static const int rebuilt[12] = { 4, 5, 6, 8, 10, 11, 12, 13, 14, 15, 16, 17 };
            int32_t before[SF_PSTAT_NSTATS];
            memcpy(before, game.ps.stats, sizeof before);
            for (int k = 0; k < 12; k++) game.ps.stats[rebuilt[k]] += 777 + k;
            game.ps.stats[SF_PS_M_EVASION] += 555; /* the loader does not touch this one */
            ok = game.items->has_tbd && sf_pstat_rebuild_base(game.ps.stats, &game.items->tbd) == 0;
            int back = 0;
            for (int k = 0; k < 12; k++) back += game.ps.stats[rebuilt[k]] == before[rebuilt[k]];
            fprintf(stderr, "rebuild: %d of 12 back to the saved value, magic evasion %d -> %d\n", back,
                    (int)before[SF_PS_M_EVASION], (int)game.ps.stats[SF_PS_M_EVASION]);
        }
        else if (*c == 'L') { /* L<mask>: the saved set locks (bit 0 weapon I .. bit 3 shield II), as a save would hold them */
            for (int k = 0; k < 4; k++) inv.alt_lock[k] = (n >> k) & 1;
            ok = 1;
            fprintf(stderr, "locks: weapon %d locked %d, shield %d locked %d (set %d in use)\n", inv.eq[SF_EQUIP_WEAPON] ? 1 : 0,
                    slot_locked(&inv, SF_EQUIP_WEAPON), inv.eq[SF_EQUIP_SHIELD] ? 1 : 0, slot_locked(&inv, SF_EQUIP_SHIELD),
                    inv.alt_set + 1);
        }
        else if (*c == 'P' && game.items->has_ibn) { /* P<cat*1e8+id>: value and sale price of a fresh copy (0x4661c0) */
            const sf_item *it = sf_ibn_find(&game.items->ibn, (sf_item_cat)(n / 100000000), n % 100000000);
            ok = it != NULL;
            if (it) {
                sf_econ_state st;
                state_plain(it, &st);
                int32_t buy = item_buy_price(it, &st, inv.price_w), sell = item_sell_price(it, &st, inv.price_w);
                int32_t dmax = it->durability;
                st.durability = dmax / 2;
                int32_t half = item_sell_price(it, &st, inv.price_w);
                st.durability = 0;
                int32_t broken = item_sell_price(it, &st, inv.price_w);
                fprintf(stderr, "price %d (%s): value %d, sells %d, at half durability %d, broken %d (base %d)\n", n,
                        it->name, (int)buy, (int)sell, (int)half, (int)broken, (int)it->price);
            }
        }
        else if (*c == 'T') { /* T<attack>: a jet (CREATEOPTIONANGLE kind 2, facing 1) on the player; fixed damage when
                               * T<attack> is given as negative, else the formula; reports the damage over 40 ticks */
            game_player_stats(&game, NULL);
            int32_t a[14] = { game.px, game.py, 2, 0, 0, n < 0 ? -n : n, 350, 0, 1, n < 0, -1, -1, 0, 0 };
            game_command(&game, SF_SCS_OP_CREATEOPTIONANGLE, a, 14);
            int hurt = 0, kills = 0;
            for (int k = 0; k < 40; k++) hurt += game_missiles_tick(&game, game.px, game.py, &kills, NULL);
            ok = hurt > 0;
            fprintf(stderr, "trap: attack %d (%s): %d damage to the player\n", a[5], a[9] ? "fixed" : "against the defense", hurt);
        }
        else if (*c == 'y') ok = gold_prompt_open(&inv, n, 160, 120); /* y<n>: right click on gold pile n */
        else if (*c == 'z' && inv.gprompt.open) { /* z<amount>: types it over what the box holds */
            char t[16];
            inv.gprompt.len = inv.gprompt.cur = 0;
            inv.gprompt.text[0] = '\0';
            snprintf(t, sizeof t, "%d", n);
            gold_prompt_text(&inv, t);
            ok = 1;
        } else if (*c == 'j' && inv.gprompt.open) { /* j0: Enter, j1: Esc */
            gold_prompt_key(&inv, &au_off, n ? SDLK_ESCAPE : SDLK_RETURN);
            ok = inv.held != NULL;
            fprintf(stderr, "hand: %s %d\n", inv.held ? "gold" : "empty", inv.held ? (int)inv.held_st.amount : 0);
        }
        else if (*c == 'H') { /* H<Mct object id>: CCHECKn (0x4346b0 case 9) with the button held on it: from where the
                               * player stands, then beside it, then released; then 200 held script ticks (a lever countdown) */
            int32_t ch = 10000000 + n;
            const sobj_t *so = NULL;
            for (int i = 0; i < MAX_SOBJS && !so; i++)
                if (world.sobjs[i].active && world.sobjs[i].mct_id == n) so = &world.sobjs[i];
            if (so) {
                int32_t far_v, near_v, up_v, other_v;
                game.ptr_held = 1; game.ptr_obj = n;
                far_v = game_query(&game, SF_SCR_Q_CHAR_CHECK, ch, 0);
                game.px = so->x; game.py = so->y;
                near_v = game_query(&game, SF_SCR_Q_CHAR_CHECK, ch, 0);
                other_v = game_query(&game, SF_SCR_Q_CHAR_CHECK, ch + 1, 0);
                game.ptr_held = 0;
                up_v = game_query(&game, SF_SCR_Q_CHAR_CHECK, ch, 0);
                fprintf(stderr, "ccheck %d: far %d, beside %d, other object %d, button up %d\n", n, far_v, near_v, other_v, up_v);
                ok = !far_v && near_v && !other_v && !up_v;
                game.ptr_held = 1;
                for (int t = 0; t < 200; t++) {
                    game_script_tick(&game);
                    game_sync_objects(&game);
                    if (t % 40 == 39)
                        fprintf(stderr, "held %3d ticks: unlock switch %d, SHOW %d: %d, SHOW %d: %d\n", t + 1, game.unlock_sw,
                                n + 1000, (int)sf_scr_net_flag(&game.vm, sf_scr_show_flag(10000000 + n + 1000), -1), n + 2000,
                                (int)sf_scr_net_flag(&game.vm, sf_scr_show_flag(10000000 + n + 2000), -1));
                }
            }
        }
        else if (*c == 'g') {
            int32_t a[2] = { n >= 30000000 && n < 31000000 ? SF_ITEM_CONSUMABLE : SF_ITEM_MISC, n };
            int before = inv.bag_count;
            game_command(&game, SF_SCS_OP_SETITEMDIRECT, a, 2);
            ok = inv.bag_count > before;
        } else if (*c == 'd') {
            for (int i = 0; i < inv.bag_count && !ok; i++)
                if (inv.bag_at[i].list == SPEC_LIST0 + 3 && inv.bag[i]->id == n) ok = game_use_drug(&game, i);
            fprintf(stderr, "alignment %d,%d\n", (int)game.ps.stats[SF_PS_ALIGN_X], (int)game.ps.stats[SF_PS_ALIGN_Y]);
        } else if (*c == 'q') {
            magic_assign(&game.ps, n / 100, n % 100);
            ok = n / 100 < SF_PSTAT_NQUICK && game.ps.quick[n / 100] == n % 100;
        } else if (*c == 't') {
            int before = inv.bag_count, pocket = belt_item(&inv, n);
            hp = 1;
            ok = belt_use(&inv, &au_off, &hp, 100000, n);
            fprintf(stderr, "belt %d: bag %d -> %d, hp +%d, mp %d, pocket %s\n", n, before, inv.bag_count, hp - 1, (int)game.eff[SF_PS_MP],
                    pocket >= 0 && belt_item(&inv, n) >= 0 ? "still filled" : "empty");
        } else if (*c == 'p') {
            game_player_stats(&game, NULL);
            game.power_charge += n;
            int ready = game_power_ready(&game);
            ok = game_power_on(&game);
            fprintf(stderr, "power: ready %d, on for %d ticks, steps walk %d attack %d, fire ball level %d\n",
                    ready, game.power_ticks, game.walk_step, game.atk_step,
                    sf_pstat_spell_cast_level(game.eff, game.ps.spell_level[SF_SPELL_FIRE_BALL], game.power_ticks > 0));
        }
        inv.shop = NULL;
        game_player_stats(&game, NULL);
        fprintf(stderr, "op %c%d: %s  gold %d bag %d atk %d def %d  hp %d mp %d/%d\n", *c, n, ok ? "ok" : "refused",
                (int)game.gold, inv.bag_count, (int)inv.atk, (int)inv.def, hp, (int)game.eff[SF_PS_MP],
                (int)game.eff[SF_PS_MP_MAX]);
        while (*c && *c != ',') c++;
        if (*c == ',') c++;
    }
    if (crop_mode && save_out && game_save(&game, save_path, save_out) != 0)
        fprintf(stderr, "cannot write save %s\n", save_out);
    if (crop_mode && crop_shop >= 0 && crop_shop < MAX_SHOPS) {
        inv.shop = &game.shops[crop_shop];
        inv.open = 1;
    }
    if (crop_mode && crop_store) {
        inv.store_wh = crop_wh;
        inv.store_open = inv.open = 1;
        int stored = 0;
        for (int i = 0; i < inv.bag_count; i++) stored += inv.bag_at[i].list >= STORE_LIST0;
        fprintf(stderr, "storage: %d items\n", stored);
    }
    double px_f = (double)px, py_f = (double)py;

    int panim = P_ANIM_IDLE;
    int aim_enemy = -1; /* enemy the bowgun aims at, -1 = straight ahead */
    float panim_t = 0.0f;
    int php = 100, pmax_hp = 100, kills = 0;
    game.php = &php;
    game.php_max = &pmax_hp;
    (void)save_hp_max;
    inv.eff = game.eff;
    inv.aff = game.aff;
    inv.ps = &game.ps;
    inv.store_ok = game.globals.exstrg;
    if (!inv.hero[0]) snprintf(inv.hero, sizeof inv.hero, "Player");
    game_player_stats(&game, NULL);
    if (game.eff[SF_PS_HP_MAX] > 0) php = pmax_hp = game.eff[SF_PS_HP_MAX];
    game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX]; /* a load resumes at full MP */
    int sel_spell = -1; /* a session starts with the plain attack selected (0x41d970 sets player +0x1288 = 1): a right click attacks until a spell is picked */
    if (test_regen) {
        php = pmax_hp / 2;
        game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX] / 2;
    }
    if (test_drug) { /* the drugs on the state a loaded save leaves: MP, from the belt and the pack, as 0x44a240 */
        static sf_audio au_quiet;
        int bad = 0, tried = 0;
        for (int pass = 0; pass < 2; pass++) { /* 0 belt pocket, 1 right click on the pack row */
            int slot = -1, row = -1;
            for (int k = 0; k < BELT_W * BELT_H && slot < 0; k++) {
                int n = belt_item(&inv, k);
                if (n >= 0 && inv.bag[n]->cat == SF_ITEM_CONSUMABLE && inv.bag[n]->drug[3] > 0 && inv.bag[n]->drug[2] == 0) { slot = k; row = n; }
            }
            if (pass == 1)
                for (int i = 0; i < inv.bag_count && row < 0; i++)
                    if (inv.bag_at[i].list == 0 && inv.bag[i]->cat == SF_ITEM_CONSUMABLE && inv.bag[i]->drug[3] > 0) row = i;
            if (row < 0) { fprintf(stderr, "test-drug: no MP drug in the %s\n", pass ? "pack" : "belt"); continue; }
            tried++;
            const sf_item *it = inv.bag[row];
            int32_t mx = game.eff[SF_PS_MP_MAX];
            game.eff[SF_PS_MP] = 1;
            int hp0 = php, bag0 = 0, bag1 = 0; /* items, not cells: a stack keeps its cell */
            for (int i = 0; i < inv.bag_count; i++) bag0 += 1 + inv.bag_st[i].extra;
            int32_t want = 1 + it->drug[3] > mx ? mx : 1 + it->drug[3];
            if (pass == 0) belt_use(&inv, &au_quiet, &php, pmax_hp, slot);
            else inv_use(&inv, &au_quiet, &php, pmax_hp, row);
            int rose = game.eff[SF_PS_MP] > 1 && game.eff[SF_PS_MP] <= mx && game.eff[SF_PS_MP] == want;
            for (int i = 0; i < inv.bag_count; i++) bag1 += 1 + inv.bag_st[i].extra;
            int spent = bag1 == bag0 - 1;
            fprintf(stderr, "test-drug: %s %s: MP 1 -> %d/%d (want %d), HP %d -> %d, bag %d -> %d: %s\n", pass ? "pack" : "belt",
                    it->name, (int)game.eff[SF_PS_MP], (int)mx, (int)want, hp0, php, bag0, bag1,
                    rose && spent && php == hp0 ? "ok" : "FAIL");
            if (!(rose && spent && php == hp0)) bad = 1;
        }
        fprintf(stderr, "test-drug: %s\n", tried && !bad ? "ALL PASS" : "FAIL");
        return tried && !bad ? 0 : 1;
    }
    int32_t cast_tx = 0, cast_ty = 0;
    int cast_en = -1; /* the enemy it is cast at (+0x1264) */
    inv.sheet_open = crop_sheet;
    inv.magic_open = crop_magic;
    inv.special_open = crop_special;
    inv.magic_drag = -1;
    int patk_hit = 0;
    /* the blow being swung: its chart, its place in a Warrior's three, and
     * that blow's step forward (0, 10, 20 .. 60 units a tick until it lands) */
    int patk_begin = 0, patk_chart = P_ANIM_ATK, patk_step = 0, patk_lunge = 0;
    int patk_sonic_req = 0, patk_sonic = 0, patk_bow = 0; /* Sonic Blade (0x43e5e0) is a weapon swing that launches the blade at its blow */
    /* the Warrior's spin with a subtype-1 weapon (state 0xd, 0x437910): charts 21, 22 (facing 8), 23;
     * the ticks counted since it began (-1 = not entered), and whether it ran to its end */
    int patk_spin = 0, pspin_n = -1, pspin_done = 0, pspin_chart = 21, pspin_frame = 0, pspin_dir = 0;
    /* the cast playing: its spell (picked when it began), its chart (11 or
     * 13, then 12 or 14 held for pcast_hold frames) */
    int pcast_spell = -1, pcast_chart = P_ANIM_CAST, pcast_hold = 1;
    int pcast_n = -1; /* ticks counted since the state began (the engine's +0x30c; -1 = not entered yet) */
    /* The blow states (0x435e60 .. 0x439140): which one, the tick counter after this tick's update (the
     * engine's +0x30c), the last frame checked for the blow flag (+0x310), the first chart (patk_chart is
     * the one drawn) and the second, the Warrior's lunge flag (+0x584), the volley's gathered targets. */
    enum { AK_SWING, AK_UNARMED, AK_WARRIOR, AK_BOLT, AK_VOLLEY };
    int patk_kind = AK_SWING, patk_n = 0, patk_first = 1, patk_last = -1, patk_c1 = P_ANIM_ATK, patk_c2 = -1;
    /* 0x441c00: a Warrior's plain left click is the plain states 8/9/10 (0x435e60); only a right click in attack mode
     * (0x449a40) or the two buttons (0x448740) are 0xb/0xc/0xd (the chain, the lunge, the spin). `chain_next` is set
     * by those two sites just before PL_ATK_BEGIN and read once by the blow's first tick. */
    int chain_next = 0, patk_chainmode = 0;
    int patk_flag = 0, patk_done = 0, patk_chain = 0, patk_vol_n = 0, patk_vol_ids[100], patk_hold_prev = 0;
    int phurt_t = 0, phurt_time = 0, phurt_push = 0, phurt_delay = 0; /* the stagger's tick, length, push, delay */
    int pidle_from = -1; /* a walk that ended in the use of an object: the idle state goes on from its count */
    int phurt_show = -1, phurt_show_dir = 0, phurt_show_grey = 0; /* the frame the last tick drew: 0x435870 draws, then counts */
    double phurt_ang = 0.0; /* the push's angle (0x443cb0 stores 0x414080 of the player minus the blow's point at +0x1580) */
    double patk_lx = 0.0, patk_ly = 0.0;
    double patk_ang = 0.0; /* the blow's aim angle (+0x1268, 0x414080 of the click's delta), used by the Warrior's lunge */
    uint32_t weapon_layer = 0;
    int test_regen_t = 0;
    int test_regen_n = 0;
    int dead = 0, respawn = 0; /* the player fell (state 5, 0x435b60); the world goes on */
    /* Falling: chart 4 a frame a tick, drawn before the frame counter moves, then its last frame while
     * a counter runs; once that counter has reached DEATH_WAIT on the last frame the player is
     * sent back to the town by itself (no click, no key, no text: the state has none). */
    enum { DEATH_WAIT = 120 };
    int pdie_t = -1, pdie_wait = 0, pdie_draw = 0;
    int menu_was_open = 0, menu_open = 0, osf_open = 0, confirm_mode = CONFIRM_NONE, video_dirty = 0;
    int return_to_title = 0, test_flow_frames = 0;
    int want_save = 0;         /* 1 = save now, 2 = save and exit, 3 = save and return to title */
    int quit_after_shot = 0, quit_wait = 0; /* 1 = exit, 2 = return to title after shot */
    char own_save[1024] = "";  /* where F5 writes without --save-out */
    char saved_name[1024] = "";
    float saved_t = 0.0f;      /* the F5 notice stays this long */
    int saved_ok = 0;
    if (save_path) {
        const char *base = strrchr(save_path, '/');
        base = base ? base + 1 : save_path;
        /* ours, or a slot picked (or just created) on the Title Screen: that one is
         * written back, as the original does; a save given with --save never is */
        if (!strncmp(base, "opensf", 6) || save_path == title_save_buf)
            snprintf(own_save, sizeof own_save, "%s", save_path);
    }

    game.au = &au;
    game.save_base = save_path;
    game.save_out = save_out;
    game.own_save = own_save;
    au.vol_open = crop_vol;

    sf_camera cam;
    const enemy_t *crop_foe = NULL;
    for (int i = 0, n = 0; crop_mode && crop_enemy >= 0 && i < MAX_ENEMIES; i++) {
        const enemy_t *e = &world.enemies[i];
        if (!e->active || e->state == ST_DEAD || n++ != crop_enemy) continue;
        int jx, jy;
        sf_nav_world_to_cell(&world.nav, e->x - 250, e->y, &jx, &jy);
        if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy))
            sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
        game.px = px;
        game.py = py;
        px_f = (double)px;
        py_f = (double)py;
        crop_foe = e;
        if (crop_corpse == 1) { /* the corpse is drawn under the player behind it */
            enemy_t *me = &world.enemies[e - world.enemies];
            me->state = ST_DEAD;
            me->anim = 3;
            me->anim_t = 1000.0f;
            me->fade = 0;
            px = e->x + 150;
            py = e->y - 200;
        } else if (crop_corpse == 2) { /* the fallen player is drawn under the enemy behind him */
            px = e->x + 25;
            py = e->y + 25;
            if (crop_pose < 0) { crop_pose = 4; crop_pose_frame = 43; }
        }
        game.px = px;
        game.py = py;
        px_f = (double)px;
        py_f = (double)py;
        break;
    }
    if (crop_mode && crop_at[0] == INT32_MAX) {
        for (int i = 0; i < MAX_ENEMIES; i++) {
            const enemy_t *e = &world.enemies[i];
            if (!e->active || e->hole || e->state == ST_DEAD) continue;
            crop_at[0] = e->x; crop_at[1] = e->y;
            break;
        }
    }
    if (crop_mode && crop_at[0] != INT32_MIN && crop_at[0] != INT32_MAX) { /* --crop-at X,Y: the player stands there (world units) */
        px = crop_at[0]; py = crop_at[1];
        px_f = px; py_f = py;
        game.px = px; game.py = py;
    }
    sf_cam_init(&cam, SCREEN_W, SCREEN_H, cfg.camera_smooth);
    int map_pw0 = world.map.gnd.w * world.map.gnd.chip_w;
    int map_ph0 = world.map.gnd.h * world.map.gnd.chip_h;
    cam_snap_px(&cam, px_f, py_f, map_pw0, map_ph0);
    if (crop_mode && crop_lever >= 0) {
        sobj_t *lv = NULL, *twin = NULL;
        for (int i = 0; i < MAX_SOBJS; i++) {
            if (world.sobjs[i].active && world.sobjs[i].mct_id == crop_lever) lv = &world.sobjs[i];
            if (world.sobjs[i].active && world.sobjs[i].mct_id == crop_lever + 1) twin = &world.sobjs[i];
        }
        if (!lv || !game.partner.present) {
            fprintf(stderr, "lever: no object %d, or no companion\n", crop_lever);
        } else {
            int jx, jy;
            sf_nav_world_to_cell(&world.nav, lv->x + 600, lv->y, &jx, &jy);
            if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy))
                sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
            game.px = px;
            game.py = py;
            px_f = (double)px;
            py_f = (double)py;
            game_sync_objects(&game);
            fprintf(stderr, "lever: object %d usable %d partner_use %d shown %d, twin shown %d\n", (int)lv->mct_id,
                    lv->usable, lv->partner_use, lv->shown, twin ? twin->shown : -1);
            partner_place(&game, px, py);
            partner_order_move(&game, lv->x, lv->y);
            int pk = 0;
            for (int t = 0; t < crop_lever_ticks; t++) {
                partner_tick(&game, px, py, &pk, NULL);
                game_script_tick(&game);
                game_sync_objects(&game);
            }
            fprintf(stderr, "lever: after %d ticks the companion (order %d, state %d) is at %d,%d; object shown %d, twin shown %d\n",
                    crop_lever_ticks, game.partner.ai.order, game.partner.ai.state, (int)game.partner.ai.x,
                    (int)game.partner.ai.y, lv->shown, twin ? twin->shown : -1);
        }
    }
    if (crop_mode && crop_break >= 0) {
        enemy_t *hole = NULL;
        for (int i = 0, n = 0; i < MAX_ENEMIES && !hole; i++)
            if (world.enemies[i].active && world.enemies[i].hole && n++ == crop_break)
                hole = &world.enemies[i];
        if (!hole) {
            fprintf(stderr, "break: no bodiless enemy number %d\n", crop_break);
        } else {
            int32_t hid = world.mct.enemies[hole->mct_idx].id;
            int jx, jy;
            sf_nav_world_to_cell(&world.nav, hole->x, hole->y + hole->rect[3] + 120, &jx, &jy);
            if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy))
                sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
            game.px = px;
            game.py = py;
            px_f = (double)px;
            py_f = (double)py;
            sf_cam_init(&cam, SCREEN_W, SCREEN_H, cfg.camera_smooth);
            cam_snap_px(&cam, px_f, py_f,
                        world.map.gnd.w * world.map.gnd.chip_w, world.map.gnd.h * world.map.gnd.chip_h);
            const sobj_t *piece = NULL;
            for (int i = 0; i < MAX_SOBJS && !piece; i++)
                if (world.sobjs[i].active && world.sobjs[i].link == hid && world.sobjs[i].shown &&
                    world.sobjs[i].mean)
                    piece = &world.sobjs[i];
            int kind = 0, idx = -1;
            if (piece) {
                int ox, oy;
                sf_obl_world_to_pixel(piece->x, piece->y, &ox, &oy);
                crop_mx = ox - sf_cam_ix(&cam);
                crop_my = oy - sf_cam_iy(&cam) - 20;
                find_hover(&world, &items, sf_cam_ix(&cam), sf_cam_iy(&cam), crop_mx, crop_my, &kind, &idx);
            }
            fprintf(stderr, "break: hole %d (%s, hp %d/%d, defense %d) at %d,%d; scenery %d; the pick on it "
                    "is kind %d slot %d (enemy slot of the hole: %d)\n", (int)hid, hole->name, hole->hp,
                    hole->max_hp, (int)hole->es.defense, (int)hole->x, (int)hole->y,
                    piece ? (int)piece->mct_id : -1, kind, idx, world_enemy_slot(&world, hid));
            if (crop_break_order > 0 && game.partner.present && piece) {
                partner_place(&game, px, py);
                int before = hole->hp;
                partner_order_attack(&game, kind == 1 ? idx : -1);
                int pk = 0;
                for (int t = 0; t < crop_break_order; t++) {
                    partner_tick(&game, px, py, &pk, NULL);
                    game_script_tick(&game);
                    game_sync_objects(&game);
                }
                fprintf(stderr, "break: the companion (order %d, state %d) at %d,%d took the hole from %d to %d hp in %d ticks, %d kills\n",
                        game.partner.ai.order, game.partner.ai.state, (int)game.partner.ai.x, (int)game.partner.ai.y,
                        before, hole->hp, crop_break_order, pk);
            }
            int hits = 0, kills0 = kills;
            long gold0 = (long)game.gold;
            for (; hits < crop_break_hits && hole->active && hole->state != ST_DEAD; hits++) {
                double dx = (double)hole->x - px_f, dy = (double)hole->y - py_f;
                if (sf_ai_gap((int32_t)px_f, (int32_t)py_f, PLAYER_RECT, hole->x, hole->y, hole->rect) > PLAYER_REACH) { fprintf(stderr, "break: out of reach\n"); break; }
                if (game_strike(&game, hole, dx, dy, sqrt(dx * dx + dy * dy))) kills++;
            }
            for (int t = 0; t < crop_break_ticks; t++) {
                game_script_tick(&game);
                game_sync_objects(&game);
            }
            int shown = 0, hidden = 0, ndrops = 0;
            for (int i = 0; i < MAX_DROPS; i++) ndrops += world.drops[i].active;
            for (int i = 0; i < MAX_SOBJS; i++) {
                const sobj_t *so = &world.sobjs[i];
                if (!so->active || so->mct_id < hid || so->mct_id > hid + 14) continue;
                if (so->shown) shown++; else hidden++;
            }
            fprintf(stderr, "break: %d blows, hp %d/%d, %s, %d kills, exp %d, gold %ld -> %ld, drops: %d, "
                    "scenery of the group %d shown %d hidden, pick afterwards slot %d, level %d\n", hits, (int)hole->hp,
                    (int)hole->max_hp, hole->state == ST_DEAD || !hole->active ? "dead" : "alive",
                    kills - kills0, (int)game.exp, gold0, (long)game.gold,
                    ndrops, shown, hidden,
                    world_enemy_slot(&world, hid), (int)game.level);
        }
    }
    if (crop_mode && crop_occ >= -1) {
        const sobj_t *ob = NULL;
        for (int i = 0; i < MAX_SOBJS; i++) {
            const sobj_t *so = &world.sobjs[i];
            if (!so->active) continue;
            if (crop_occ < 0) {
                if (so->shown && !so->floor && !(so->blend & 0x2000))
                    fprintf(stderr, "occlude: object %d '%s' at %d,%d fadeable (floor %d, blend 0x%x)\n", (int)so->mct_id,
                            so->name, (int)so->x, (int)so->y, so->floor, (unsigned)so->blend);
            } else if (so->mct_id == crop_occ) {
                ob = so;
            }
        }
        if (ob) {
            px = ob->x;
            py = ob->y - crop_occ_dy;
            game.px = px; game.py = py; px_f = px; py_f = py;
            cam_snap_px(&cam, px_f, py_f, map_pw0, map_ph0);
            fprintf(stderr, "occlude: player at %d,%d behind object %d '%s' (%d,%d), floor %d blend 0x%x\n", px, py,
                    (int)ob->mct_id, ob->name, (int)ob->x, (int)ob->y, ob->floor, (unsigned)ob->blend);
        } else if (crop_occ >= 0) {
            fprintf(stderr, "occlude: no object %d\n", crop_occ);
        }
    }
    if (crop_mode && crop_obj >= 0) { /* stand by scenery object ID, cursor on it */
        const sobj_t *ob = NULL;
        for (int i = 0; i < MAX_SOBJS; i++)
            if (world.sobjs[i].active && world.sobjs[i].mct_id == crop_obj) ob = &world.sobjs[i];
        if (!ob) {
            fprintf(stderr, "obj: no object %d\n", crop_obj);
        } else {
            int jx, jy;
            sf_nav_world_to_cell(&world.nav, ob->x + 400, ob->y + 200, &jx, &jy);
            if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy))
                sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
            game.px = px; game.py = py; px_f = px; py_f = py;
            cam_snap_px(&cam, px_f, py_f, map_pw0, map_ph0);
            int ex, ey;
            sf_obl_world_to_pixel(ob->x, ob->y, &ex, &ey);
            crop_mx = ex - sf_cam_ix(&cam);
            crop_my = ey - sf_cam_iy(&cam) - 20;
            int hk, hi;
            find_hover(&world, &items, sf_cam_ix(&cam), sf_cam_iy(&cam), crop_mx, crop_my, &hk, &hi);
            fprintf(stderr, "obj %d: usable %d mean %d shown %d name '%s'; cursor %d,%d picks kind %d idx %d\n", crop_obj,
                    ob->usable, ob->mean, ob->shown, ob->name, crop_mx, crop_my, hk, hi);
        }
    }
    if (crop_mode && test_pick) {
        /* --test-pick: sweep the cursor over every pixel at Click Range 0 (a one-pixel box) and at the
         * default 16; each thing a pick finds must stand on its sprite, and a wider range reaches more
         * (a rival may win a pixel there, so the counts are only shown). The old hand-made boxes would have given every empty corner. */
        int bad = 0, seen = 0;
        int cnt[2][MAX_SOBJS + MAX_ENEMIES + MAX_NPCS + MAX_DROPS + 4];
        memset(cnt, 0, sizeof cnt);
        const int saved = g_opt.range;
        for (int i = 0; i < MAX_ENEMIES; i++) { /* look at the first live enemy */
            const enemy_t *e = &world.enemies[i];
            if (!e->active || e->hole || e->state == ST_DEAD) continue;
            cam_snap_px(&cam, (double)e->x, (double)e->y, map_pw0, map_ph0);
            break;
        }
        int cx = sf_cam_ix(&cam), cy = sf_cam_iy(&cam);
        int bb[MAX_SOBJS + MAX_ENEMIES + MAX_NPCS + MAX_DROPS + 4][4];
        for (unsigned i = 0; i < sizeof bb / sizeof bb[0]; i++) { bb[i][0] = bb[i][1] = 99999; bb[i][2] = bb[i][3] = -1; }
        for (int pass = 0; pass < 2; pass++) {
            g_opt.range = pass == 0 ? 0 : 2;
            for (int my = 0; my < SCREEN_H; my++)
                for (int mx = 0; mx < SCREEN_W; mx++) {
                    int k, ix;
                    find_hover(&world, &items, cx, cy, mx, my, &k, &ix);
                    if (k && ix >= 0) {
                        int at = (k == 1 ? 0 : k == 2 ? MAX_ENEMIES : k == 3 ? MAX_ENEMIES + MAX_NPCS
                                  : MAX_ENEMIES + MAX_NPCS + MAX_SOBJS) + ix;
                        cnt[pass][at]++;
                        if (pass == 0) {
                            if (mx < bb[at][0]) bb[at][0] = mx;
                            if (my < bb[at][1]) bb[at][1] = my;
                            if (mx > bb[at][2]) bb[at][2] = mx;
                            if (my > bb[at][3]) bb[at][3] = my;
                        }
                    }
                }
        }
        g_opt.range = saved;
        const char *KN[5] = { "", "enemy", "npc", "object", "item" };
        for (int i = 0; i < MAX_ENEMIES + MAX_NPCS + MAX_SOBJS + MAX_DROPS; i++) {
            if (!cnt[0][i] && !cnt[1][i]) continue;
            int k = i < MAX_ENEMIES ? 1 : i < MAX_ENEMIES + MAX_NPCS ? 2 : i < MAX_ENEMIES + MAX_NPCS + MAX_SOBJS ? 3 : 4;
            seen++;
            fprintf(stderr, "test-pick: %s #%d: %d pixels at range 0 (in a %d x %d area), %d at range 16\n", KN[k], i,
                    cnt[0][i], bb[i][2] - bb[i][0] + 1, bb[i][3] - bb[i][1] + 1, cnt[1][i]);
        }
        fprintf(stderr, "test-pick: %d things found, %d wrong\n", seen, bad);
        return bad ? 5 : 0;
    }
    if (crop_foe) {
        int ex, ey;
        sf_obl_world_to_pixel(crop_foe->x, crop_foe->y, &ex, &ey);
        crop_mx = ex - sf_cam_ix(&cam);
        crop_my = ey - sf_cam_iy(&cam) - 24;
        const uint8_t *nc = crop_foe->mct_idx >= 0 ? world.mct.enemies[crop_foe->mct_idx].rgba : NULL;
        fprintf(stderr, "enemy %s, element %d, name colour %02x%02x%02x, at screen %d,%d\n", crop_foe->name,
                crop_foe->has_es ? (int)crop_foe->es.element : -1, nc ? nc[0] : 0xE0, nc ? nc[1] : 0xE0,
                nc ? nc[2] : 0xE0, crop_mx, crop_my);
    }

    if (crop_mode) {
        uint32_t *fb = malloc(sizeof(uint32_t) * SCREEN_W * SCREEN_H);
        sf_surface s = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
        game.gold = inv.gold = inv_gold_total(&inv);
        inv.exp_pm = game_exp_pm(&game);
        if (crop_bar_ticks >= 0) {
            php = pmax_hp * crop_bar_pct / 100;
            hud_bar_simulate(&inv, php, pmax_hp, crop_bar_ticks, crop_bar_pop);
        }
        if (crop_mx >= 0 && crop_my >= 0) {
            if (crop_hold) {
                ui_mouse_click(&game, &inv, &au_off, &cfg.ui, &i18n, &s, items.has_hud,
                               &php, pmax_hp, crop_mx, crop_my, SDL_BUTTON_LEFT, 100);
            } else if (crop_ctrl) {
                int before = inv.bag_count;
                int took = OSF_X(ctrl_move) && ui_quick_move(&game, &inv, &au_off, &cfg.ui, crop_mx, crop_my, crop_ctrl == 2);
                int nst = 0;
                for (int k = 0; k < inv.bag_count; k++) nst += inv.bag_at[k].list >= STORE_LIST0;
                fprintf(stderr, "ctrl-click: %s, bag entries %d -> %d, in storage %d, gold %d, shop %d\n",
                        took ? "taken" : "not taken", before, inv.bag_count, nst, (int)game.gold,
                        inv.shop ? inv.shop->n : -1);
            } else if (crop_dbl) {
                ui_mouse_click(&game, &inv, &au_off, &cfg.ui, &i18n, &s, items.has_hud,
                               &php, pmax_hp, crop_mx, crop_my, SDL_BUTTON_LEFT, 100);
                ui_mouse_click(&game, &inv, &au_off, &cfg.ui, &i18n, &s, items.has_hud,
                               &php, pmax_hp, crop_mx, crop_my, SDL_BUTTON_LEFT, 150);
            }
            if (!inv.held) inv.tip_rest = 10;
        }
        if (crop_sort >= 0) {
            int ok = inv_sort_list(&inv, crop_sort), bad = 0, n = 0, gw, gh;
            uint8_t used[STORE_H][PACK_W] = { { 0 } };
            grid_dims(crop_sort, &gw, &gh);
            for (int k = 0; k < inv.bag_count; k++) { /* no two items share a cell, none sticks out */
                const sf_cell *c = &inv.bag_at[k];
                if (c->list != crop_sort) continue;
                n++;
                for (int y = c->gy; y < c->gy + item_h(inv.bag[k]); y++)
                    for (int x = c->gx; x < c->gx + item_w(inv.bag[k]); x++)
                        bad += x >= gw || y >= gh || used[y][x]++;
            }
            fprintf(stderr, "sort list %d: %s, %d items, %s\n", crop_sort, ok ? "sorted" : "refused", n,
                    bad ? "OVERLAP" : "no overlap");
        }
        if (crop_autogold) {
            const sf_item *gold_it = items.has_ibn ? sf_ibn_find(&items.ibn, SF_ITEM_MISC, 0) : NULL;
            int slot = gold_it ? world_spawn_drop(&world, &items, gold_it, px + 60, py + 40) : -1;
            if (slot >= 0) {
                world.drops[slot].amount = 123;
                while (world.drops[slot].fall.phase != 2) sf_drop_fall_step(&world.drops[slot].fall);
            }
            int32_t g0 = inv_gold_total(&inv);
            int took = OSF_X(auto_gold) ? game_auto_gold(&game, px, py, &au_off) : 0;
            fprintf(stderr, "auto gold: %d taken, gold %d -> %d\n", took, (int)g0, (int)inv_gold_total(&inv));
        }
        if (crop_alt) g_alt_tags = OSF_X(alt_tags);
        if (crop_bind_a) { /* a binding of the command line's, e.g. to show a clash */
            key_input in;
            int a = -1;
            for (int k = 0; k < KA_COUNT; k++)
                if (!strcmp(keys_action(k)->id, crop_bind_a)) a = k;
            if (a >= 0 && keys_parse(crop_bind_in, &in)) g_keys[a][0] = in;
            else fprintf(stderr, "--crop-bind: no action %s or input %s\n", crop_bind_a, crop_bind_in);
        }
        if (crop_keys_save && keys_store(crop_keys_save) != 0)
            fprintf(stderr, "cannot write %s\n", crop_keys_save);
        if (crop_input && !crop_keys_cap) sel_spell = crop_feed_inputs(&game, crop_input, sel_spell);
        game_show(&game, sel_spell, 1);
        if (crop_gate) {
            for (int i = 0; i < SF_SCR_NWARP; i++) game.globals.warp[i] = 1;
            warp_open(&game);
        }
        g_compass.t = g_compass.shown = crop_compass;
        g_world_shot_want = crop_shots != NULL;
        g_compass.menu = crop_menu || crop_confirm;
        int chk = 0, chi = -1;
        if (!crop_inv && !crop_menu && !crop_confirm && crop_keys < 0 && crop_mx >= 0 && crop_my >= 0)
            find_hover(&world, &items, sf_cam_ix(&cam), sf_cam_iy(&cam), crop_mx, crop_my, &chk, &chi);
        world.player_grey = crop_stone;
        world.player_dx = (game.pshake_draw & 1) ? 10 : -10;
        long zoom_bad = 0;
        if (test_stack) return stack_test(&game, save_path, "stack-test.Ssv");
        if (test_pet) return pet_test(&game, save_path, "pet-test.Ssv");
        if (crop_pet >= 0) {
            osf_x_set(osf_x_find("pet_bag"), 1);
            pet_fill(&game);
            if (crop_pet < 3) pet_window(&game);
            if (crop_pet == 1 || crop_pet == 3) {
                game.pet.away = 1262;
                partner_setup(&game);
            }
            if (crop_pet == 4) { game.pet.note_t = 9; game.pet.note_gold = 1234; }
        }
        if (test_zoom != -9) {
            /* The zoomed frame against the 1:1 one: each screen point must show, and pick, what the 1:1 frame has at
             * the world pixel zoom_mouse maps it to. Then the cursor's hover is read through the zoom for the picture. */
            const int cx = sf_cam_ix(&cam), cy = sf_cam_iy(&cam), W = SCREEN_W, H = SCREEN_H - HUD_H;
            uint32_t *ref = malloc(sizeof(uint32_t) * SCREEN_W * SCREEN_H);
            sf_surface rs = { ref, SCREEN_W, SCREEN_H, SCREEN_W };
            g_x.zoom = 1;
            g_opt.darkness = 1; /* the lights must land on the same world pixels too */
            for (int pass = 0; pass < 2; pass++) {
                g_zoom = pass ? test_zoom : 0;
                render_frame(pass ? &s : &rs, &world, &items, &pl, &inv, px, py, pdir, panim, 0, weapon_layer, php,
                             pmax_hp, NULL, 0, 0, cx, cy, 1, 0, 0.0f, &au, &cfg.ui, &i18n, &dlg, 0, -1, -1, -1,
                             &game.partner);
            }
            long n = 0, same = 0, picks = 0;
            for (int my = 210; my < H - 40; my += 2) /* under the compass and the crop's see-through window art */
                for (int mx = 40; mx < W - 40; mx += 2) {
                    int vcx = cx, vcy = cy, vmx = mx, vmy = my, k1, i1, k2, i2;
                    zoom_mouse(&vcx, &vcy, &vmx, &vmy);
                    int rx = vcx + vmx - cx, ry = vcy + vmy - cy; /* the same world pixel in the 1:1 frame */
                    if (rx < 40 || ry < 210 || rx >= W - 40 || ry >= H - 40) continue;
                    n++;
                    /* the HUD stays put: a point may show the 1:1 frame's pixel at its own spot instead */
                    same += test_zoom < 0 || fb[my * SCREEN_W + mx] == ref[ry * SCREEN_W + rx] || fb[my * SCREEN_W + mx] == ref[my * SCREEN_W + mx];
                    find_hover(&world, &items, vcx, vcy, vmx, vmy, &k1, &i1);
                    find_hover(&world, &items, cx, cy, rx, ry, &k2, &i2);
                    picks += k1 != 0;
                    zoom_bad += k1 != k2 || i1 != i2;
                }
            fprintf(stderr, "test-zoom: level %d, view %dx%d of %dx%d, shift %d,%d: %ld of %ld points show the same pixel, "
                    "%ld picks, %ld differ\n", test_zoom, g_zv.vw, g_zv.vh, g_zv.sw, g_zv.sh, g_zv.dx, g_zv.dy, same, n,
                    picks, zoom_bad);
            if (n == 0 || same * 1000 < n * 995) zoom_bad++;
            free(ref);
            if (crop_mx >= 0 && crop_my >= 0) {
                int vcx = cx, vcy = cy, vmx = crop_mx, vmy = crop_my;
                zoom_mouse(&vcx, &vcy, &vmx, &vmy);
                find_hover(&world, &items, vcx, vcy, vmx, vmy, &chk, &chi);
            }
        }
        for (int k = 0; k < crop_tab; k++) bar_tab_tick(&game, menu_open); /* the bar's CLOSE tab, T ticks after a window opened */
        render_frame(&s, &world, &items, &pl, &inv, px, py, crop_pose == P_ANIM_DIE ? 8 : pdir,
                     crop_pose >= 0 ? crop_pose : panim,
                     crop_pose >= 0 ? crop_pose_frame : 0, weapon_layer, php, pmax_hp,
                     NULL, 0, 0, sf_cam_ix(&cam), sf_cam_iy(&cam), 1, 0, 0.0f,
                     &au, &cfg.ui, &i18n, &dlg, chk, chi, crop_mx, crop_my, &game.partner);
        if (crop_alt) fprintf(stderr, "alt tags: %d drawn, under %d,%d: drop %d\n", g_atag_count(), crop_mx, crop_my,
                              alt_tag_at(crop_mx, crop_my));
        if (crop_map) { /* the automap after revealing around the player */
            game_map_reveal(&game, px, py);
            game.map_open = 1;
            draw_automap(&s, &game, px, py);
            fprintf(stderr, "map: scenario %d, mask %dx%d, %s, picture %s\n", (int)game.mask_scen,
                    game.mask.w, game.mask.h, game.vanilla_masks ? "game masks" : "own masks",
                    game.has_map_pic ? "yes" : "no");
        }
        if (crop_staff >= 0) {
            staff_start(gamedir);
            if (g_win.staff_t >= 0) g_win.staff_t = crop_staff;
            fprintf(stderr, "staff: %d lines\n", g_win.staff_n);
            draw_staff(&s, 0);
        }
        if (crop_missions) {
            int shown = 0;
            missions_open(&game);
            g_win.mis_page = crop_mission >= MIS_PER_PAGE;
            if (mission_state(&game, crop_mission)) g_win.mis_sel = crop_mission;
            for (int i = 0; i < SF_SCR_NQUEST; i++) shown += mission_state(&game, i) != 0;
            fprintf(stderr, "missions: %d listed\n", shown);
        }
        if (crop_help >= 0) {
            help_open(&game);
            g_win.help_page = g_opt.help_extra ? crop_help % HELP_PAGES : 0;
        }
        g_win.mx = crop_mx;
        g_win.my = crop_my;
        draw_windows(&s, &game, &pl, weapon_layer);
        if (crop_gate && crop_mx >= 0) { /* --crop-mx / --crop-my: left-press there afterwards and report */
            int page0 = g_win.warp_page;
            int took = win_click(&game, crop_mx, crop_my, 1);
            win_draw_tick(&game);
            fprintf(stderr, "gate click at %d,%d: took %d, page %d -> %d, open %d, warp %d to %d spawn %d\n", crop_mx, crop_my,
                    took, page0, g_win.warp_page, g_win.warp, game.warp_pending, (int)game.warp_scen, (int)game.warp_spawn);
        }
        if (crop_icon) {
            const sf_item *ic = sf_ibn_find(&items.ibn, SF_ITEM_WEAPON, 80000098);
            if (!ic) ic = sf_ibn_find(&items.ibn, SF_ITEM_WEAPON, 98);
            if (ic && ic->icon_file >= 0 && ic->icon_file < ICON_FILES && items.has_icons[ic->icon_file]) {
                const sf_upd *iu = &items.icons[ic->icon_file];
                fprintf(stderr, "icon: weapon %d palette %d of %d, pattern %d\n", (int)ic->id, (int)ic->icon_palette,
                        iu->npalettes, (int)ic->icon_pat);
                if (ic->icon_pat >= 0 && ic->icon_pat < iu->npatterns) {
                    const int32_t *ir = iu->patterns[ic->icon_pat].rect;
                    sf_draw_pattern(&s, iu, ic->icon_pat, 40 - ir[0], 40 - ir[1], -1);
                    sf_draw_pattern(&s, iu, ic->icon_pat, 120 - ir[0], 40 - ir[1], ic->icon_palette);
                }
            } else fprintf(stderr, "icon: no such weapon\n");
        }
        draw_card_game(&s, &game, &pl, weapon_layer);
        draw_visual(&s, &game);
        if (crop_shots) {
            char shot[1100];
            snprintf(shot, sizeof shot, "%s/crop.Ssv", crop_shots);
            if (save_shot_write(shot) != 0) fprintf(stderr, "cannot write the save picture\n");
            if (screenshot_write(crop_shots, &s, shot, sizeof shot) == 0) fprintf(stderr, "screenshot: %s\n", shot);
        }
        if (g_opt.range_box && g_game_ui && !crop_inv && !crop_menu && !crop_confirm && crop_keys < 0 && !g_win.dye && crop_mx >= 0 && crop_my >= 0 &&
            crop_my < SCREEN_H - HUD_H) {
            g_box_any = g_box_now; /* one frame, no ticks */
            draw_target_box(&s, crop_mx, crop_my, chk);
        }
        if (crop_confirm) {
            confirm_walk(&s, &i18n, CONFIRM_RETURN_TITLE, crop_mx, crop_my);
        } else if (crop_osf) {
            int val = 0;
            osf_walk(&s, &i18n, &video, crop_mx, crop_my, &val);
        } else if (crop_menu) {
            int val = 0;
            video_cfg v = { 0, 0, 2, 0 };
            menu_walk(&s, &i18n, &v, au.sfx_vol, au.bgm_vol, crop_mx, crop_my, &val);
            { /* the sliders' curve: p * 3000 / 200 - 3000 hundredths of a dB, 0 px = silence */
                int ok = esc_pos_gain(0) == 0.0f && esc_pos_gain(200) == 1.0f && esc_gain_pos(esc_pos_gain(100)) == 100 &&
                         esc_gain_pos(esc_pos_gain(37)) == 37 && esc_pos_gain(1) > 0.03f && esc_pos_gain(1) < 0.04f;
                fprintf(stderr, "esc volume curve: %s (p=100 -> gain %.4f)\n", ok ? "ok" : "WRONG", (double)esc_pos_gain(100));
            }
        }
        if (crop_keys >= 0) { /* the ESC menu's Key Bindings page */
            int slot = 0;
            keys_page_open();
            g_kui.page = crop_keys;
            for (int k = 0; crop_keys_cap && k < KA_COUNT; k++)
                if (!strcmp(keys_action(k)->id, crop_keys_cap)) {
                    g_kui.cap_a = k;
                    g_kui.cap_slot = 0;
                }
            if (crop_keys_cap && crop_input) crop_feed_page(crop_input); /* then show the result */
            keys_page_walk(&s, &i18n, crop_mx, crop_my, &slot);
        }
        SDL_Surface *surf = SDL_CreateSurfaceFrom(SCREEN_W, SCREEN_H, SDL_PIXELFORMAT_ARGB8888,
                                                  fb, SCREEN_W * 4);
        int ok = surf && SDL_SavePNG(surf, crop_out) && !zoom_bad;
        SDL_DestroySurface(surf);
        free(fb);
        game_script_stop(&game);
        world_free(&world);
        item_bank_free(&items);
        free_char(&pl);
        sf_i18n_free(&i18n);
        return ok ? 0 : 1;
    }

    if (!sdl_ready) {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
            if (!SDL_Init(SDL_INIT_VIDEO)) {
                fprintf(stderr, "%s\n", SDL_GetError());
                game_script_stop(&game);
                world_free(&world);
                item_bank_free(&items);
                free_char(&pl);
                sf_i18n_free(&i18n);
                return 1;
            }
        }
        audio_open(&au, gamedir, bgm_idx);

        SDL_CreateWindowAndRenderer("sfplay", SCREEN_W * video.scale, SCREEN_H * video.scale,
                                    SDL_WINDOW_RESIZABLE, &win, &ren);
        if (video.full) SDL_SetWindowFullscreen(win, true);
        SDL_SetRenderLogicalPresentation(ren, SCREEN_W, SCREEN_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_SetRenderVSync(ren, cfg.target_fps == 0 ? 1 : 0);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        fb = malloc(sizeof(uint32_t) * SCREEN_W * SCREEN_H);
        sdl_ready = 1;
    } else {
        audio_load_bgm(&au, gamedir, bgm_idx);
    }

    sf_wp path[MAX_PATH];
    int path_n = 0, path_i = 0;
    sf_walk pwalk = { .smooth = 0 };         /* the player's walker (0x454930): a fresh one for every waypoint; smooth = Fixed Walk Speed */
    int pw_idx = -1, pw_stuck = 0, pw_repath = 0, pwalk_k = 0;
    int32_t pw_gx = 0, pw_gy = 0;
    int run_toggle = inv.run_mode, show_objs = 1, show_judge = 0;
    int talk_hide = 0; /* ticks the tag, the light and the target box stay away: a talk is up, or was a tick ago */
    int hover_kind = 0, hover_idx = -1, pickup_drop_idx = -1;
    sf_input in_s; /* the mouse as the tick reads it (0x4562f0): the events only feed it */
    sf_in_state ins = { 0 };
    int mag_none = 0, sel_seen = -2; /* the bar's magic mode with no spell chosen (+0x1288 = 0, +0x127c = -1) */
    int walk_chase = 0;             /* the walk goes to an object (walker modes 1..4), not to a point (mode 0) */
    int chase_enemy = -1;           /* the enemy a click walks up to (0x449240 kind 2 out of reach: walker mode 1) */
    int chase_end = 0;               /* this tick the chase of an NPC / object / item ended: the target's check runs (0x449240 with 1) */
    int chase_walk = 0;              /* a chase's first tick is a walk, not a run (0x449240 asks only the run key, +0x5c; the held button's handler 0x44... then takes the toggle too) */
    int hold_en = -1, hold_dir = 0;  /* its target and facing */
    int hold_req = 0;                /* a blow requested by the bow's hold-fire, taken the tick the state is free (+0x318) */
    int warp_rest = 0; /* a warp (a gate or the respawn) was loaded: the next tick is the original's load tick, no world in it */
    int32_t last_gx = 0x7fffffff, last_gy = 0;
    {
        float mx0 = -1.0f, my0 = -1.0f, lx = -1.0f, ly = -1.0f;
        if (ren) {
            SDL_GetMouseState(&mx0, &my0);
            SDL_RenderCoordinatesFromWindow(ren, mx0, my0, &lx, &ly);
        }
        in_init(&in_s, (int)floorf(lx), (int)floorf(ly));
    }
    float repath_cd = 0.0f, elapsed = 0.0f, fps_disp = 60.0f;

    int scen_idx = 1;
    for (int i = 0; i < NUM_SCENARIOS; i++)
        if (ci_eq(target, SCENARIO_LIST[i])) scen_idx = i;

    /* The one logic clock (RKC_DBFCONTROL's frame tick, 0x41e4f0): a fixed 33 ms step, at most one a
     * frame and never caught up, so a slow machine slows the game down as it does the original. The
     * players, the world, the script, the windows and the map window all advance on it; `dt` is
     * only the display's own time (camera glide, notices, the click repeat). */
    enum { TICK_NS = SF_TICK_MS * 1000000 };
    /* The first frame already ticked: the engine steps its logic (0x41e4f0, entry scripts included) before it draws, so a
     * session never shows the world as the loader left it (an object an entry script hides was drawn raw on frame 0). */
    /* OPENSF_REPLAY_VCLOCK=1 (tools/difftest): a replay on virtual time, a frame every 1/fps s with no waiting, so a run
     * takes as long as the CPU needs and never depends on the machine's load */
    const int vclock_fps = replay_path && getenv("OPENSF_REPLAY_VCLOCK") && cfg.target_fps > 0 ? cfg.target_fps : 0;
    const int clock_fps = test_clock_fps > 0 ? test_clock_fps : vclock_fps;
    uint64_t prev_ns = clock_fps > 0 ? 0 : SDL_GetTicksNS(), tick_ns = TICK_NS, fake_ns = 0;
    long world_ticks = 0;     /* ticks the world has run: the one counter */
    sf_replay *replay = replay_path ? replay_load(replay_path) : NULL; /* --replay */
    long replay_ticks = 0;    /* ticks the frames have run, menus too: the replay's clock */
    if (replay_path && !replay) return 2;
    if (net_fail) { /* DAT_00482d74 = 3 / 1, 150 ticks, back to the title (0x41d970) */
        g_net_error = net_fail;
        g_net_error_ticks = 150;
        return_to_title = 1;
        goto done;
    }
    long test_enemy_ticks = 0;
    double ipx0 = 0.0, ipy0 = 0.0, test_walked = 0.0; /* the player's spot before this tick (drawn interpolated) */
    int test_dir_x = 0, test_dir_y = 0;
    game.map_persist = 1; /* past the headless paths: explored maps get saved */
    /* A new game waits on the loaded picture (0x48d8d4 = 2, 0x48d8d8 = 1; the frame tick returns before any
     * logic while it lasts): the arrow steps 4 px every 4 ticks over 16; Enter's release or a click on
     * x 592..627, y 450..471 goes on (0x402840, 0x4028a0). */
    if (new_game_start && use_title && sdl_ready && !crop_mode) {
        sf_upd wu;
        if (waiting_load(gamedir, &wu)) {
            int c = 0, arrow = 0, go = 0;
            SDL_FlushEvents(SDL_EVENT_KEY_UP, SDL_EVENT_KEY_UP);
            while (!go) {
                SDL_Event wev;
                while (SDL_PollEvent(&wev)) {
                    if (wev.type == SDL_EVENT_QUIT) { sf_upd_free(&wu); goto done; }
                    if (wev.type == SDL_EVENT_KEY_UP && (wev.key.key == SDLK_RETURN || wev.key.key == SDLK_KP_ENTER)) go = 1;
                    if (wev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && wev.button.button == SDL_BUTTON_LEFT) {
                        float lx, ly;
                        SDL_RenderCoordinatesFromWindow(ren, wev.button.x, wev.button.y, &lx, &ly);
                        int bx = (int)lx - (SCREEN_W - 640) / 2, by = (int)ly - (SCREEN_H - 480) / 2;
                        if (bx > 0x24f && bx < 0x274 && by > 0x1c1 && by < 0x1d8) go = 1;
                    }
                }
                if ((c & 3) == 0) arrow = c;
                loading_draw(fb, &wu, arrow);
                SDL_UpdateTexture(tex, NULL, fb, SCREEN_W * 4);
                SDL_RenderClear(ren);
                SDL_RenderTexture(ren, tex, NULL, NULL);
                SDL_RenderPresent(ren);
                c = (c + 1) & 15;
                if (!go && !vclock_fps) SDL_Delay(SF_TICK_MS);
            }
            sf_upd_free(&wu);
            prev_ns = test_clock_fps > 0 ? 0 : vclock_fps ? fake_ns : SDL_GetTicksNS();
        }
    }
    for (;;) {
        uint64_t now_ns;
        /* 0x41e4f0 (0x41e825): a warp asked for in an earlier frame (a gate, a script, the respawn) is loaded by the
         * next tick as all it does */
        const int warp_waiting = game.warp_pending || respawn;
        if (clock_fps > 0) { /* --test-clock or OPENSF_REPLAY_VCLOCK: virtual time, a frame every 1/FPS s */
            fake_ns += 1000000000ull / (uint64_t)clock_fps;
            now_ns = fake_ns;
        } else {
            now_ns = SDL_GetTicksNS();
        }
        float dt = (float)(now_ns - prev_ns) / 1e9f;
        uint64_t real_ns = now_ns - prev_ns;
        prev_ns = now_ns;
        if (dt > 0.0001f) {
            float inst_fps = 1.0f / dt;
            fps_disp += (inst_fps - fps_disp) * 0.08f;
        }
        if (dt > 0.05f) dt = 0.05f;
        elapsed += dt;
        if (repath_cd > 0.0f) repath_cd -= dt;
        int ticked = 0; /* this frame is a tick */
        tick_ns += real_ns;
        if (tick_ns >= TICK_NS) {
            tick_ns -= TICK_NS;
            if (tick_ns > TICK_NS) tick_ns = TICK_NS; /* no catch-up: the next frame ticks at once */
            ticked = 1;
        }
        if (game.identify_pick && !inv.open) game.identify_pick = 0; /* the window shut: the pick ends (0x41e4f0) */
        int wtick = ticked; /* the world's tick: not while a menu, a picture or a card holds it */
        int dlg_late = -1, dlg_late_set = 0; /* the talk box click taken after the world tick */
        if (test_clock_fps > 0 && test_fall && world_ticks == 30 && wtick) dead = 1; /* --test-fall */
        if (test_clock_fps > 0 && wtick && world_ticks % 60 == 0)
            fprintf(stderr, "clock: tick %ld, walked %.0f units\n", world_ticks, test_walked);
        if (test_clock_fps > 0 && fake_ns > 10000000000ull) {
            fprintf(stderr, "clock: %d frames a second for 10 s: %ld world ticks (%.2f a second), inventory ticks %d, "
                    "walked %.0f units (%.1f a second), map ticks %d, enemy ticks %ld, player %s\n", test_clock_fps,
                    world_ticks, (double)world_ticks / 10.0, (int)inv.tick, test_walked, test_walked / 10.0,
                    game.map_tick, test_enemy_ticks, dead ? "down" : "up");
            goto done;
        }

        int cam_x = sf_cam_ix(&cam), cam_y = sf_cam_iy(&cam);
        if (!g_opt.smooth_cam && cam_view_mode(&game) != SF_VIEW_NONE) {
            /* the engine's input reads the scroll the last paint left, the player's pixel at the end of the last tick;
             * OpenSF's camera follows the draw position between two ticks, which lags that by a fraction of a step */
            sf_camera t = cam;
            sf_cam_set_view(&t, cam_view_mode(&game), 320);
            sf_cam_orig_aim(&t, px, py);
            cam_x = sf_cam_ix(&t);
            cam_y = sf_cam_iy(&t);
        }

        if (win && SDL_TextInputActive(win) != (inv.gprompt.open != 0 || pnet.chat_open != 0)) {
            if (inv.gprompt.open || pnet.chat_open) SDL_StartTextInput(win);
            else SDL_StopTextInput(win);
        }
        SDL_Event ev;
        if (replay) {
            if (ticked) {
                replay_ticks++;
                static FILE *rng_log; /* OPENSF_RNG_LOG=FILE: `tick draws` of sf_crt every tick (tools/difftest) */
                if (!rng_log && getenv("OPENSF_RNG_LOG")) rng_log = fopen(getenv("OPENSF_RNG_LOG"), "w");
                if (rng_log) fprintf(rng_log, "%ld %llu\n", replay_ticks, (unsigned long long)sf_crt.draws);
                if (replay_ticks == 1 && getenv("OPENSF_KILLS")) game.power_charge = atoi(getenv("OPENSF_KILLS")); /* `# kills: N` (tools/difftest) */
                if (replay_ticks == 4 && getenv("OPENSF_PSTAT_LOG")) { /* OPENSF_PSTAT_LOG=FILE: the derived stats (eff) once, for tools/difftest */
                    FILE *pf = fopen(getenv("OPENSF_PSTAT_LOG"), "w");
                    if (pf) { for (int k = 0; k < SF_PSTAT_NSTATS; k++) fprintf(pf, "%d ", (int)game.eff[k]); fputc('\n', pf); fclose(pf); }
                }
                static FILE *pos_log; /* OPENSF_POS_LOG=FILE: `tick x y` of the player at the start of each tick */
                if (!pos_log && getenv("OPENSF_POS_LOG")) pos_log = fopen(getenv("OPENSF_POS_LOG"), "w");
                if (pos_log) fprintf(pos_log, "%ld %.4f %.4f cam %d %d\n", replay_ticks, px_f, py_f, sf_cam_ix(&cam), sf_cam_iy(&cam));
                static FILE *pa_log; /* OPENSF_PANIM_LOG=FILE: `tick chart t atk_n kind dir hp mp` of the player at the start of each tick (tools/difftest) */
                if (!pa_log && getenv("OPENSF_PANIM_LOG")) pa_log = fopen(getenv("OPENSF_PANIM_LOG"), "w");
                if (pa_log) fprintf(pa_log, "%ld %d %.2f %d %d %d %d %d\n", replay_ticks, (int)panim, (double)panim_t, patk_n, (int)patk_kind, pdir, php,
                                    (int)game.eff[SF_PS_MP]);
                static FILE *pt_log; /* OPENSF_PARTNER_LOG=FILE: `tick x,y,state,hp` of the companion at the start of each tick */
                if (!pt_log && getenv("OPENSF_PARTNER_LOG")) pt_log = fopen(getenv("OPENSF_PARTNER_LOG"), "w");
                if (pt_log) fprintf(pt_log, "%ld %d,%d,%d,%d,%d,%d\n", replay_ticks, (int)game.partner.x, (int)game.partner.y,
                                    (int)game.partner.ai.state, (int)game.partner.hp, (int)game.partner.st.attack, (int)game.partner.st.hit);
                static FILE *ene_log; /* OPENSF_ENEMY_LOG=FILE: `tick x,y ...` of every enemy slot at the start of each tick */
                if (!ene_log && getenv("OPENSF_ENEMY_LOG")) ene_log = fopen(getenv("OPENSF_ENEMY_LOG"), "w");
                if (ene_log) {
                    fprintf(ene_log, "%ld", replay_ticks);
                    for (int k = 0; k < MAX_ENEMIES; k++) if (world.enemies[k].active) fprintf(ene_log, " %d,%d", world.enemies[k].x, world.enemies[k].y);
                    fputc('\n', ene_log);
                    if (replay_ticks == 1) {
                        FILE *rf = fopen(getenv("OPENSF_ENEMY_LOG") ? "enemies.rect" : "/dev/null", "w");
                        if (rf) { for (int k = 0; k < MAX_ENEMIES; k++) if (world.enemies[k].active) fprintf(rf, "%d %d %d %d %d,%d\n", world.enemies[k].rect[0], world.enemies[k].rect[1], world.enemies[k].rect[2], world.enemies[k].rect[3], world.enemies[k].x, world.enemies[k].y); fclose(rf); }
                    }
                }
                static FILE *npc_log; /* OPENSF_NPC_LOG=FILE: `tick name:x,y,dir,state,req,busy,timer,frame,movable ...` of every NPC (tools/difftest) */
                if (!npc_log && getenv("OPENSF_NPC_LOG")) npc_log = fopen(getenv("OPENSF_NPC_LOG"), "w");
                if (npc_log) {
                    fprintf(npc_log, "%ld", replay_ticks);
                    for (int k = 0; k < MAX_NPCS; k++) {
                        const npc_t *nn = &world.npcs[k];
                        if (nn->active) fprintf(npc_log, " %s:%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", nn->name, nn->x, nn->y, nn->dir, nn->state, nn->req, nn->busy, nn->timer, nn->frame, nn->movable, nn->wgoal[0], nn->wgoal[1]);
                    }
                    fputc('\n', npc_log);
                }
                static FILE *ehp_log; /* OPENSF_EHP_LOG=FILE: `tick hp ...` of every enemy slot at the start of each tick */
                if (!ehp_log && getenv("OPENSF_EHP_LOG")) ehp_log = fopen(getenv("OPENSF_EHP_LOG"), "w");
                if (ehp_log) {
                    fprintf(ehp_log, "%ld", replay_ticks);
                    for (int k = 0; k < MAX_ENEMIES && world.enemies[k].active; k++) fprintf(ehp_log, " %d", (int)world.enemies[k].hp);
                    fputc('\n', ehp_log);
                }
                static FILE *ai_log; /* OPENSF_AI_LOG=FILE: `tick cur_action,action,event,ticks ...` of every enemy slot (tools/difftest) */
                if (!ai_log && getenv("OPENSF_AI_LOG")) ai_log = fopen(getenv("OPENSF_AI_LOG"), "w");
                if (ai_log) {
                    fprintf(ai_log, "%ld", replay_ticks);
                    for (int k = 0; k < MAX_ENEMIES; k++) { /* the holes stand in the last slots */
                        const enemy_t *en = &world.enemies[k];
                        if (!en->active) continue;
                        fprintf(ai_log, " %d,%d,%d,%d,%d,%d", en->cur_action, en->ai.act ? en->ai.act->action : -1, en->ai.event, en->ai.ticks, en->wcount, en->has_goal);
                    }
                    fputc('\n', ai_log);
                }
                rng_trace_tick = audio_log_tick = replay_ticks;
                if (!sf_crt_trace_hook && getenv("OPENSF_RNG_TRACE")) {
                    rng_trace_file = fopen(getenv("OPENSF_RNG_TRACE"), "w");
                    if (rng_trace_file) sf_crt_trace_hook = rng_trace_hook;
                }
            }
            /* The original's script clock starts when its HUD shows, at engine tick T0 (events.log); an event of
             * script time t fires there at tick T0 + (t + 16) / 33, and OpenSF's tick k is the original's frame k (the
             * same draws, the same enemy and player states; an event fired at tick k acts in tick k): OPENSF_REPLAY_T0=T0 fires it at the same state.
             * Without it t = 0 is OpenSF's first frame. */
            static long replay_t0 = -2, replay_lag = 0; /* OPENSF_REPLAY_LAG=1: the events act a tick later (the original takes an event in the frame it fires in or the next, run to run) */
            if (replay_t0 == -2 && getenv("OPENSF_REPLAY_LAG")) replay_lag = atol(getenv("OPENSF_REPLAY_LAG"));
            if (replay_t0 == -2) replay_t0 = getenv("OPENSF_REPLAY_T0") ? atol(getenv("OPENSF_REPLAY_T0")) : -1;
            int64_t replay_ms = replay_t0 >= 0 ? (int64_t)(replay_ticks - replay_lag - replay_t0) * SF_TICK_MS + 16
                                               : (int64_t)replay_ticks * SF_TICK_MS;
            if (replay_step(replay, replay_ms, win, ren, (SCREEN_W - 640) / 2,
                            (SCREEN_H - 480) / 2)) {
                fprintf(stderr, "replay: end at tick %ld (world ticks %ld)\n", replay_ticks, world_ticks);
                goto done;
            }
        }
        if (test_inlive && wtick && sdl_ready) { /* --test-input-live: left button as SDL events: a tap, then a hold */
            static long live_t = 0;
            static int32_t lp0x, lp0y, lpa[2], lpb[2], lpc[2], lpd[2], lpe[2];
            static int live_ok, live_e = -1, live_s0, live_s1, live_s2, live_s3, live_s4;
            long t = ++live_t;
            int sx, sy;
            sf_obl_world_to_pixel(px, py, &sx, &sy);
            float tx = (float)(sx - cam_x) + (t < 40 ? 220.0f : -220.0f), ty = (float)(sy - cam_y) + (t < 40 ? 80.0f : -80.0f);
#define LIVE_PUSH(typ, dn) do { \
        float wx_, wy_; \
        SDL_RenderCoordinatesToWindow(ren, tx, ty, &wx_, &wy_); \
        SDL_Event e_; \
        SDL_zero(e_); \
        e_.type = (typ); \
        if ((typ) == SDL_EVENT_MOUSE_MOTION) { e_.motion.x = wx_; e_.motion.y = wy_; } \
        else { e_.button.button = SDL_BUTTON_LEFT; e_.button.down = (dn); e_.button.x = wx_; e_.button.y = wy_; } \
        SDL_PushEvent(&e_); } while (0)
            if (t == 3) { lp0x = px; lp0y = py; LIVE_PUSH(SDL_EVENT_MOUSE_MOTION, 0); }
            if (t == 4) LIVE_PUSH(SDL_EVENT_MOUSE_BUTTON_DOWN, 1);
            if (t == 5) LIVE_PUSH(SDL_EVENT_MOUSE_BUTTON_UP, 0); /* a tap */
            if (t == 8) { lpa[0] = px; lpa[1] = py; }
            if (t == 20) { lpb[0] = px; lpb[1] = py; }
            if (t == 45) { LIVE_PUSH(SDL_EVENT_MOUSE_MOTION, 0); }
            if (t == 46) LIVE_PUSH(SDL_EVENT_MOUSE_BUTTON_DOWN, 1); /* the other way, held */
            if (t == 64) { lpc[0] = px; lpc[1] = py; }
            if (t == 66) LIVE_PUSH(SDL_EVENT_MOUSE_BUTTON_UP, 0); /* held 20 ticks: follows the mouse, stops on release */
            if (t == 70) { lpd[0] = px; lpd[1] = py; }
            if (t == 80) {
                lpe[0] = px; lpe[1] = py;
                double tap_after = hypot((double)(lpb[0] - lpa[0]), (double)(lpb[1] - lpa[1]));
                double held_walk = hypot((double)(lpc[0] - lpb[0]), (double)(lpc[1] - lpb[1]));
                double after_rel = hypot((double)(lpe[0] - lpd[0]), (double)(lpe[1] - lpd[1]));
                fprintf(stderr, "test-input-live: tap walked on after release %.0f units (want > 0); held walk %.0f; "
                        "after the release of a 20-tick hold: %.0f units more (want 0)\n", tap_after, held_walk, after_rel);
                live_ok = tap_after > 10.0 && after_rel < 1.0 && held_walk > 10.0;
            }
            /* phase 2: the bowgun, the left button held on an enemy for 40 ticks looses a bolt every time the state is
             * free (0x4488c0); the same hold with no weapon blows once */
            if (t == 90) {
                for (int i = 0; i < MAX_ENEMIES && live_e < 0; i++)
                    if (world.enemies[i].active && world.enemies[i].state != ST_DEAD && !world.enemies[i].hole) live_e = i;
                for (int i = 0; items.has_ibn && i < items.ibn.count; i++) {
                    const sf_item *it = &items.ibn.items[i];
                    if (it->cat != SF_ITEM_WEAPON || it->subtype != 5) continue;
                    memset(&inv.eq_st[SF_EQUIP_WEAPON], 0, sizeof inv.eq_st[SF_EQUIP_WEAPON]);
                    inv.eq_st[SF_EQUIP_WEAPON].durability = 100;
                    inv.eq_st[SF_EQUIP_WEAPON].identified = 1;
                    inv.eq[SF_EQUIP_WEAPON] = it;
                    game_player_stats(&game, NULL);
                    break;
                }
                if (live_e < 0 || !inv.eq[SF_EQUIP_WEAPON]) { fprintf(stderr, "test-input-live: no enemy or bowgun\n"); return 3; }
                const enemy_t *e = &world.enemies[live_e];
                int jx, jy;
                sf_nav_world_to_cell(&world.nav, e->x - 600, e->y, &jx, &jy);
                if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy)) sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
                px_f = px; py_f = py; game.px = px; game.py = py;
                cam_snap_px(&cam, px_f, py_f, map_pw0, map_ph0);
            }
            if (t >= 92 && live_e >= 0 && t < 400) {
                int ex, ey;
                sf_obl_world_to_pixel(world.enemies[live_e].x, world.enemies[live_e].y, &ex, &ey);
                tx = (float)(ex - cam_x);
                ty = (float)(ey - cam_y - 24);
                world.enemies[live_e].hp = world.enemies[live_e].max_hp > 0 ? world.enemies[live_e].max_hp : 1000; /* stay alive */
            }
            if (t == 95) LIVE_PUSH(SDL_EVENT_MOUSE_MOTION, 0);
            if (t == 97) { live_s0 = g_atk_starts; LIVE_PUSH(SDL_EVENT_MOUSE_BUTTON_DOWN, 1); }
            if (t == 140) { live_s1 = g_atk_starts; LIVE_PUSH(SDL_EVENT_MOUSE_BUTTON_UP, 0); }
            if (t == 170) {
                live_s2 = g_atk_starts;
                inv.eq[SF_EQUIP_WEAPON] = NULL;
                game_player_stats(&game, NULL);
            }
            if (t == 175) LIVE_PUSH(SDL_EVENT_MOUSE_MOTION, 0);
            if (t == 177) { live_s3 = g_atk_starts; LIVE_PUSH(SDL_EVENT_MOUSE_BUTTON_DOWN, 1); }
            if (t == 220) { live_s4 = g_atk_starts; LIVE_PUSH(SDL_EVENT_MOUSE_BUTTON_UP, 0); }
            if (t == 225) {
                int bow_ok = live_s1 - live_s0 >= 3 && live_s2 - live_s1 <= 1;
                int none_ok = live_s4 - live_s3 <= 1;
                fprintf(stderr, "test-input-live: bowgun held 43 ticks: %d blows (want >= 3), %d more after the release (want <= 1); "
                        "no weapon held 43 ticks: %d blows (want <= 1)\n", live_s1 - live_s0, live_s2 - live_s1, live_s4 - live_s3);
                fprintf(stderr, "test-input-live: %s\n", live_ok && bow_ok && none_ok ? "ALL PASS" : "FAIL");
                return live_ok && bow_ok && none_ok ? 0 : 1;
            }
            (void)lp0x; (void)lp0y;
#undef LIVE_PUSH
        }
        if (test_dash) { /* --test-dash: put the player by an enemy, then press TAB and right click on it */
            static int tdf = 0, tde = -1;
            static float tdt0 = 0;
            tdf++;
            if (tdf == 2) {
                for (int i = 0; i < MAX_ENEMIES && tde < 0; i++)
                    if (world.enemies[i].active && world.enemies[i].state != ST_DEAD && !world.enemies[i].hole)
                        tde = i;
                if (tde < 0) { fprintf(stderr, "test-dash: no enemy\n"); return 3; }
                const enemy_t *e = &world.enemies[tde];
                int jx, jy;
                sf_nav_world_to_cell(&world.nav, e->x - 500, e->y, &jx, &jy);
                if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy))
                    sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
                px_f = px; py_f = py; game.px = px; game.py = py;
                partner_place(&game, px, py);
                if (test_dash_off > 0) { game.partner.ai.x -= test_dash_off; game.partner.ai.y -= test_dash_off; }
                cam_snap_px(&cam, px_f, py_f, map_pw0, map_ph0);
                fprintf(stderr, "test-dash: player %d,%d enemy %d at %d,%d dog %d,%d state %d active %d passive %d\n", px, py,
                        tde, (int)e->x, (int)e->y, (int)game.partner.ai.x, (int)game.partner.ai.y,
                        game.partner.ai.state, game.partner.active, game.partner.passive);
            }
            if (tdf >= 12 && tde >= 0) {
                const enemy_t *e = &world.enemies[tde];
                int sx, sy;
                sf_obl_world_to_pixel(e->x, e->y, &sx, &sy);
                float lx = (float)(sx - cam_x), ly = (float)(sy - cam_y - 24), wx, wy;
                SDL_RenderCoordinatesToWindow(ren, lx, ly, &wx, &wy);
                if (tdf == 12) {
                    SDL_Event k = { .type = SDL_EVENT_KEY_DOWN };
                    k.key.scancode = SDL_SCANCODE_TAB; k.key.key = SDLK_TAB; k.key.down = true;
                    SDL_PushEvent(&k);
                    SDL_Event m = { .type = SDL_EVENT_MOUSE_MOTION };
                    m.motion.x = wx; m.motion.y = wy;
                    SDL_PushEvent(&m);
                }
                if (tdf == 14) {
                    SDL_Event b = { .type = SDL_EVENT_MOUSE_BUTTON_DOWN };
                    b.button.button = SDL_BUTTON_RIGHT; b.button.down = true; b.button.x = wx; b.button.y = wy;
                    SDL_PushEvent(&b);
                    fprintf(stderr, "test-dash: right click at screen %d,%d (enemy %d), gap to dog %d\n", (int)lx, (int)ly,
                            tde, (int)sf_ai_gap(game.partner.ai.x, game.partner.ai.y, SF_PT_RECT, px, py, SF_PT_RECT));
                }
                if (tdf >= 12 && game.partner.ai.state != 0) {
                    static int last = -1, lasto = -1;
                    if (game.partner.ai.state != last || game.partner.ai.order != lasto) {
                        last = game.partner.ai.state;
                        lasto = game.partner.ai.order;
                        fprintf(stderr, "test-dash: t=%.2f frame %d dog state %d order %d at %d,%d\n", (double)(elapsed - tdt0), tdf, last,
                                game.partner.ai.order, (int)game.partner.ai.x, (int)game.partner.ai.y);
                    }
                }
                if (tdf == 14) tdt0 = elapsed;
                if (tdt0 > 0 && elapsed > tdt0 + 3.0f) goto done;
            }
        }
        while (SDL_PollEvent(&ev)) {
            keys_note_event(&ev);
            if (ev.type == SDL_EVENT_MOUSE_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                ev.type == SDL_EVENT_MOUSE_BUTTON_UP) { /* the events only feed the tick's input state */
                float ex = ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.x : ev.button.x;
                float ey = ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.y : ev.button.y;
                float lx, ly;
                SDL_RenderCoordinatesFromWindow(ren, ex, ey, &lx, &ly);
                in_motion_event(&in_s, (int)floorf(lx), (int)floorf(ly));
                if (ev.type != SDL_EVENT_MOUSE_MOTION && (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT))
                    in_button_event(&in_s, ev.button.button == SDL_BUTTON_LEFT ? IN_LEFT : IN_RIGHT,
                                    ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
            }
            if (ev.type == SDL_EVENT_QUIT) goto done;
            if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) audio_set_focus(&au, 0);
            if (ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED) audio_set_focus(&au, 1);
            if (menu_open && g_kui.open) { /* the Key Bindings page takes every input */
                float wx_m, wy_m, lx, ly;
                SDL_GetMouseState(&wx_m, &wy_m);
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) { wx_m = ev.button.x; wy_m = ev.button.y; }
                SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
                uint8_t shot[KA_COUNT];
                if (g_kui.cap_a < 0 && ev.type == SDL_EVENT_KEY_UP && keys_event_hits(&ev, shot) &&
                    shot[KA_SCREENSHOT])
                    want_shot = 1;
                if (keys_page_event(&ev, &i18n, (int)lx, (int)ly)) keys_page_close(1);
                continue;
            }
            /* The actions this input is bound to (play_keys.c): keys act on
             * the press, PrintScreen's on the release as the engine takes it. */
            uint8_t hit[KA_COUNT];
            int nhit = keys_event_hits(&ev, hit);
            if (nhit && hit[KA_SCREENSHOT] &&
                (ev.type == SDL_EVENT_KEY_UP || ev.type == SDL_EVENT_MOUSE_WHEEL ||
                 ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN))
                want_shot = 1; /* in any state */
            if (ev.type == SDL_EVENT_KEY_UP) nhit = 0;
            /* RETURN opens the chat box (0x441970, single player too) unless something else holds the keys */
            const int chat_was = pnet.chat_open;
            if (pnet_event(&pnet, &ev, win, !menu_open && !dlg.open && !inv.gprompt.open && game.vis_len < 0 &&
                                      !game.card_on && !game.map_open && !g_win.missions && !g_win.help)) {
                if (!chat_was && pnet.chat_open) audio_play_sfx(&au, 0x3a, 1.0f); /* 0x441970 */
                continue;
            }
            if (inv.gprompt.open) { /* the gold amount box takes the keys; clicks do nothing */
                if (ev.type == SDL_EVENT_KEY_DOWN) gold_prompt_key(&inv, &au, ev.key.key);
                else if (ev.type == SDL_EVENT_TEXT_INPUT) gold_prompt_text(&inv, ev.text.text);
                continue;
            }
            if (game.vis_len >= 0) { /* a full-screen picture takes every input */
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                    (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat))
                    game.vis_click = 1;
                continue;
            }
            if (game.card_on) { /* the card game: the buttons are the tick's (0x4484f0), the keys do nothing */
                continue;
            }
            if (menu_open) {
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                    (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT) &&
                    confirm_mode == CONFIRM_NONE && !osf_open) {
                    /* 0x448550: the ESC window takes the clicks above y 412 only; the bar below is the
                     * tick's (belts, mine and run work under it), but its tab still shuts the window */
                    float lx, ly;
                    SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                    int bx = (int)lx - (SCREEN_W - 640) / 2, by = (int)ly - (SCREEN_H - 480);
                    if (by >= WIN_BOTTOM && !(ev.button.button == SDL_BUTTON_LEFT && pt_in(bx, by, 589, 402, 51, 12)))
                        continue;
                }
                if (confirm_mode == CONFIRM_SAVING) continue;
                if (confirm_mode != CONFIRM_NONE) {
                    if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) {
                        confirm_mode = CONFIRM_NONE;
                        audio_play_sfx(&au, 0x37, 0.7f);
                        continue;
                    }
                    if (ev.type != SDL_EVENT_MOUSE_BUTTON_DOWN ||
                        ev.button.button != SDL_BUTTON_LEFT)
                        continue;
                    float lx, ly;
                    SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                    int btn = confirm_walk(NULL, &i18n, confirm_mode, (int)lx, (int)ly);
                    if (btn == 1) {
                        audio_play_sfx(&au, 0x38, 0.7f);
                        if (confirm_mode == CONFIRM_RETURN_TITLE) {
                            want_save = 3;
                            confirm_mode = CONFIRM_SAVING;
                        } else if (confirm_mode == CONFIRM_SAVE_QUIT) {
                            want_save = 2;
                            confirm_mode = CONFIRM_SAVING;
                        } else {
                            g_exit_cfg = 1;
                            goto done;
                        }
                    } else if (btn == 2) {
                        confirm_mode = CONFIRM_NONE;
                        audio_play_sfx(&au, 0x37, 0.7f);
                    }
                    continue;
                }
                if (osf_open) { /* the OpenSF Options page */
                    if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) {
                        osf_open = 0;
                        continue;
                    }
                    if (ev.type != SDL_EVENT_MOUSE_BUTTON_DOWN || ev.button.button != SDL_BUTTON_LEFT)
                        continue;
                    float lx, ly;
                    SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                    int val = 0, row = osf_walk(NULL, &i18n, &video, (int)lx, (int)ly, &val);
                    if (row == OR_SCREEN) { video.full = video.start_full = val; esc_set_full(val); video_dirty = 1; }
                    if (row == OR_ASPECT) { video.aspect = val; video_dirty = 1; }
                    if (row == OR_SIZE) { video.scale = val + 1; video.full = video.start_full = 0; esc_set_full(0); video_dirty = 1; }
                    if (row == OR_KEYS) keys_page_open();
                    if (row == OR_SAVE) { want_save = 1; menu_open = 0; osf_open = 0; }
                    if (row == OR_EXIT) {
                        confirm_mode = CONFIRM_EXIT_NOSAVE;
                        audio_play_sfx(&au, 0x38, 0.7f);
                        osf_open = 0;
                    }
                    if (row == OR_SFX_MIX) g_opt.sfx_mix = !val;
                    if (row == OR_DBL_CLICK) g_opt.dbl_click = !val;
                    if (row == OR_END_CREDITS) g_opt.end_credits = !val;
                    if (row == OR_USABLE_HINT) g_opt.usable_hint = !val;
                    if (row == OR_BELT_PRESS) g_opt.belt_press = !val;
                    if (row == OR_SMOOTH_CAM) g_opt.smooth_cam = !val;
                    if (row == OR_FIXED_WALK) g_opt.fixed_walk = !val;
                    if (row == OR_BG_SOUND) g_opt.bg_sound = !val;
                    if (row == OR_CLOSE_BTN) g_opt.close_btn = !val;
                    if (row == OR_BALLOON) g_opt.balloon_on_screen = !val;
                    if (row == OR_LATIN1) g_opt.latin1_accents = !val;
                    if (row == OR_HELP_EXTRA) g_opt.help_extra = !val;
                    if (row == OR_PATH) g_opt.path_assist = !val;
                    if (row == OR_BACK) osf_open = 0;
                    if (row == OR_TAB) g_osf_tab = val;
                    if (row >= OR_X0) osf_x_set(row - OR_X0, !val);
                    continue;
                }
                if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) menu_open = 0;
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_RIGHT) {
                    /* 0x44adb0: a right click above the bar closes the ESC window (its toggles apply as on ESC) */
                    float rx, ry;
                    SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &rx, &ry);
                    if ((int)ry - (SCREEN_H - 480) < WIN_BOTTOM) menu_open = 0;
                    continue;
                }
                int down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                int drag = ev.type == SDL_EVENT_MOUSE_MOTION && (ev.motion.state & SDL_BUTTON_LMASK);
                if (!down && !drag) continue;
                float lx, ly;
                SDL_RenderCoordinatesFromWindow(ren, down ? ev.button.x : ev.motion.x,
                                                down ? ev.button.y : ev.motion.y, &lx, &ly);
                if (down && ev.button.button == SDL_BUTTON_LEFT &&
                    pt_in((int)lx - (SCREEN_W - 640) / 2, (int)ly - (SCREEN_H - 480), 589, 402, 51, 12)) {
                    g_bar_flash[BAR_BTN_MENU] = BAR_FLASH_TICKS;
                    menu_open = 0; /* 0x4458c0: the ESC tab closes the window first of all, clip 0x39 */
                    audio_play_sfx(&au, 0x39, 0.7f);
                    continue;
                }
                int val = 0;
                int row = menu_walk(NULL, &i18n, &video, au.sfx_vol, au.bgm_vol,
                                    (int)lx, (int)ly, &val);
                if (row == MR_SFX) audio_set_sfx_vol(&au, esc_pos_gain(val));
                if (row == MR_BGM) audio_set_bgm_vol(&au, esc_pos_gain(val));
                if (!down) continue;
                if (row >= MR_SCREEN && row <= MR_RANGE_BOX) {
                    audio_play_sfx(&au, 0x37, 0.7f);
                    esc_toggle(&video, row, val); /* held in a local copy until the window closes */
                }
                if (row == MR_RANGE) { g_opt.range = val; audio_play_sfx(&au, 0x37, 0.7f); }
                if (row == MR_PRIO) { opt_prio_click(&g_opt, val); audio_play_sfx(&au, 0x37, 0.7f); }
                if (row == MR_OPENSF) osf_open = 1;
                if (row == MR_MISSIONS) { audio_play_sfx(&au, 0x38, 0.7f); menu_open = 0; missions_open(&game); }
                if (row == MR_HELP) { audio_play_sfx(&au, 0x38, 0.7f); menu_open = 0; help_open(&game); }
                if (row == MR_MAP) {
                    audio_play_sfx(&au, 0x38, 0.7f);
                    menu_open = 0;
                    game.map_open ^= 1;
                    if (game.map_open) inv.open = inv.sheet_open = 0;
                }
                if (row == MR_SAVE_TITLE) {
                    confirm_mode = CONFIRM_RETURN_TITLE;
                    audio_play_sfx(&au, 0x38, 0.7f);
                }
                if (row == MR_SAVE_QUIT) {
                    confirm_mode = CONFIRM_SAVE_QUIT;
                    audio_play_sfx(&au, 0x38, 0.7f);
                }
                continue;
            }
            if (dead) {
                if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) {
                    g_exit_cfg = 1;
                    goto done;
                }
                continue;
            }
            if (g_win.dye && !dlg.open) { /* the dye window: ESC is Cancel, clicks above the bar */
                if (ev.type == SDL_EVENT_KEY_DOWN) {
                    if (ev.key.key == SDLK_ESCAPE) dye_cancel(&game);
                    continue;
                }
            }
            if (g_win.missions || g_win.help) { /* the two windows: every key, clicks above the bar */
                if (ev.type == SDL_EVENT_KEY_DOWN) {
                    if (!ev.key.repeat) win_key(&game, ev.key.key, hit[KA_HELP], hit[KA_MISSIONS]);
                    continue;
                }
            }
            /* The two mouse buttons the game reads (VK 1 and 2) only feed the tick's input state
             * (0x4562f0); what a press does is the click routine's, after this loop. */
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT))
                continue;
            if (ev.type == SDL_EVENT_MOUSE_WHEEL) { /* the windows' lists first */
                float wx, wy;
                SDL_RenderCoordinatesFromWindow(ren, ev.wheel.mouse_x, ev.wheel.mouse_y, &wx, &wy);
                int up = ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? ev.wheel.y < 0 : ev.wheel.y > 0;
                if (inv.shop && wx < SCREEN_W / 2.0f) {
                    if (ev.wheel.y != 0) shop_scroll_by(&inv, &cfg.ui, up ? -3 : 3);
                    continue;
                }
                if (inv.open && wx >= WIN_X && wy < WIN_H) {
                    if (ev.wheel.y != 0) inv_scroll_by(&inv, &cfg.ui, up ? -3 : 3);
                    continue;
                }
                if (inv.shop || dlg.open) continue;
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && nhit && dlg.open) continue;
            if (ev.type == SDL_EVENT_KEY_DOWN || (nhit && (ev.type == SDL_EVENT_MOUSE_WHEEL ||
                                                           ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN))) {
                int is_key = ev.type == SDL_EVENT_KEY_DOWN;
                int rep = is_key && ev.key.repeat;
                SDL_Keycode key = is_key ? ev.key.key : SDLK_UNKNOWN;
                if (key == SDLK_ESCAPE) {
                    /* 0x458080: cancel stores the script's cancel item; with choices and none given
                     * nothing happens, a box without choices just closes */
                    if (dlg.open) {
                        if (dlg.nitems <= 0 || dlg.cancel_item >= 0) dlg_back_out(&game);
                        continue;
                    }
                    if (au.vol_open) { au.vol_open = 0; au.vol_drag = 0; continue; }
                    /* 0x4429b0: with any window up ESC runs the close-every-window routine (0x4170f0), the trade
                     * window (the goods in hand go back), the map, the lists and the dye included; the ESC window
                     * opens only when none was */
                    if (inv.shop || inv.store_open || inv.open || inv.sheet_open || inv.magic_open || inv.special_open ||
                        game.map_open || g_win.missions || g_win.help || g_win.dye) {
                        if (inv.shop) { shop_return_held(&inv); inv.shop = NULL; }
                        ui_close_all(&game);
                        continue;
                    }
                    menu_open = 1;
                    continue;
                }
                if (dlg.open) {
                    /* the choice list's keys (0x458080): up / left one back, down / right one on, both
                     * stopping at the ends; confirm plays clip 0x39 */
                    if (dlg.nitems > 0 && (key == SDLK_UP || key == SDLK_W || key == SDLK_LEFT) && dlg.sel > 0)
                        dlg.sel--;
                    if (dlg.nitems > 0 && (key == SDLK_DOWN || key == SDLK_S || key == SDLK_RIGHT) &&
                        dlg.sel + 1 < dlg.nitems)
                        dlg.sel++;
                    if ((key == SDLK_SPACE || key == SDLK_RETURN || key == SDLK_KP_ENTER) &&
                        !ev.key.repeat) {
                        audio_play_sfx(&au, 0x39, 0.7f);
                        /* 0x458080 runs in the player's input step beside the click's 0x457fa0 (0x443494):
                         * taken after the world tick as the click (difftest epilogue: the TALKEND's C_MOVABLE) */
                        dlg_late = dlg.nitems > 0 ? dlg.sel : -1;
                        dlg_late_set = 1;
                    }
                    continue;
                }
                if (inv.shop && (key == SDLK_UP || key == SDLK_DOWN)) {
                    shop_scroll_by(&inv, &cfg.ui, key == SDLK_UP ? -1 : 1);
                    continue;
                }
                if (inv.open && !inv.shop && (key == SDLK_PAGEUP || key == SDLK_PAGEDOWN)) {
                    inv_scroll_by(&inv, &cfg.ui, key == SDLK_PAGEUP ? -5 : 5);
                    continue;
                }
                /* 0x4429b0: a window's key shuts the ones it is not to share the screen with: ITEM the SPECIAL
                 * list, the map, the mission list and the help; STATUS and MAGIC (one tab of the other) the
                 * stores, the map, the lists; SPECIAL the item window, the map, the lists. Not in a trade. */
                if (hit[KA_ITEM] && !rep && !inv.shop) {
                    inv.open ^= 1;
                    if (inv.open) { inv.special_open = 0; game.map_open = 0; g_win.missions = g_win.help = 0; }
                }
                if (hit[KA_STATUS] && !rep && !inv.shop) { /* the manual's keys */
                    inv.sheet_open ^= 1;
                    inv.magic_open = 0;
                    if (inv.sheet_open) { inv.store_open = 0; game.map_open = 0; g_win.missions = g_win.help = 0; }
                }
                if (hit[KA_MAGIC] && !rep && !inv.shop) { /* STATUS's other tab */
                    inv.magic_open ^= 1;
                    inv.sheet_open = 0;
                    if (inv.magic_open) { inv.store_open = 0; game.map_open = 0; g_win.missions = g_win.help = 0; }
                }
                if (hit[KA_SPECIAL] && !rep && !inv.shop) { /* in the item window's place */
                    inv.special_open ^= 1;
                    if (inv.special_open) { inv.open = 0; game.map_open = 0; g_win.missions = g_win.help = 0; }
                }
                if (hit[KA_POWER] && !rep) game_power_on(&game);
                for (int k = 0; k < BELT_W * BELT_H && k < 8 && !rep && !inv.shop; k++)
                    if (hit[KA_BELT1 + k]) belt_use(&inv, &au, &php, pmax_hp, k);
                if (hit[KA_MAP] && !rep) { /* 0x4429b0: the map shuts the left half's windows and the mission list only */
                    game.map_open ^= 1;
                    if (game.map_open) { inv.sheet_open = inv.magic_open = inv.store_open = 0; g_win.missions = 0; }
                }
                if (hit[KA_MISSIONS] && !rep) missions_open(&game);
                if (hit[KA_HELP] && !rep) help_open(&game);
                if (hit[KA_CREDITS] && !rep) staff_start(gamedir);
                if (hit[KA_SAVE_PICTURE] && !rep) { /* the save's picture, now */
                    g_world_shot_want = 1;
                    pause_shot = 1;
                }
                if (game.map_open && hit[KA_MAP_CENTER])
                    game.map_sx = game.map_sy = 0; /* back over the player */
                if (hit[KA_VOLUME] && !rep) { au.vol_open ^= 1; au.vol_drag = 0; }
                if (hit[KA_MUTE] && !rep) audio_toggle_mute(&au); /* OpenSF extras: */
                if (hit[KA_QUICK_SAVE] && !rep) want_save = 1;
                /* F1..F8: the eight spell quick slots; F9: the plain attack. */
                if (hit[KA_ATTACK_SLOT] && !rep) { sel_spell = -1; mag_none = 0; } /* 0x442b50: F9 chooses the plain attack */
                for (int q = 0; q < SF_PSTAT_NQUICK && q < 8 && !rep; q++)
                    if (hit[KA_SPELL1 + q] && game_spell_ok(&game, game.ps.quick[q]))
                        sel_spell = game.ps.quick[q]; /* the bar's bigger icon is all the engine shows */
                /* OpenSF: the wheel walks the bar (its slots, then the attack) */
                if ((hit[KA_SPELL_NEXT] || hit[KA_SPELL_PREV]) && !rep)
                    sel_spell = keys_spell_cycle(&game, sel_spell, hit[KA_SPELL_NEXT] ? 1 : -1);
                /* OpenSF's camera zoom (the "Camera Zoom" switch). Ctrl + wheel is its default: keys_hits takes the
                 * binding with the exact modifiers first, so the plain wheel's spell cycle does not fire with it; Ctrl
                 * is also "Run (hold)", so a walk while zooming runs */
                if ((hit[KA_ZOOM_IN] || hit[KA_ZOOM_OUT]) && OSF_X(zoom) && !rep) zoom_step(hit[KA_ZOOM_IN] ? 1 : -1);
                if (hit[KA_BGM_DOWN]) audio_set_bgm_vol(&au, au.bgm_vol - 0.05f);
                if (hit[KA_BGM_UP]) audio_set_bgm_vol(&au, au.bgm_vol + 0.05f);

                if (au.vol_open) {
                    if (key == SDLK_UP) au.vol_sel = (au.vol_sel + 2) % 3;
                    if (key == SDLK_DOWN) au.vol_sel = (au.vol_sel + 1) % 3;
                    if (key == SDLK_LEFT) {
                        if (au.vol_sel == 0) audio_set_bgm_vol(&au, au.bgm_vol - 0.05f);
                        else if (au.vol_sel == 1) audio_set_sfx_vol(&au, au.sfx_vol - 0.05f);
                        else audio_toggle_mute(&au);
                    }
                    if (key == SDLK_RIGHT) {
                        if (au.vol_sel == 0) audio_set_bgm_vol(&au, au.bgm_vol + 0.05f);
                        else if (au.vol_sel == 1) {
                            audio_set_sfx_vol(&au, au.sfx_vol + 0.05f);
                            audio_play_sfx(&au, 0x37, 0.6f);
                        } else audio_toggle_mute(&au);
                    }
                    continue;
                }

                if (hit[KA_WALK_OVERLAY]) show_judge ^= 1;
                if (hit[KA_OBJECTS]) show_objs ^= 1;
                if (hit[KA_RUN_TOGGLE]) run_toggle ^= 1;
                if (hit[KA_BGM_NEXT] && !rep)
                    audio_next_bgm(&au, gamedir);
                if ((hit[KA_SCEN_NEXT] || hit[KA_SCEN_PREV]) && !rep && !inv.open) {
                    int next = (scen_idx + (hit[KA_SCEN_NEXT] ? 1 : NUM_SCENARIOS - 1)) %
                               NUM_SCENARIOS;
                    int nbgm = au.bgm_index;
                    game.skip_autosave = 1; /* a debug jump, not a map change of the game's */
                    int jump = game_load_world(&game, gamedir, SCENARIO_LIST[next], 0, &px, &py, &pdir, &nbgm);
                    game.skip_autosave = 0;
                    if (jump == 0) {
                        px_f = (double)px; py_f = (double)py;
                        scen_idx = next;
                        path_n = path_i = 0;
                        pickup_drop_idx = -1;
                        talk_npc_idx = -1; talk_partner = 0;
                        use_obj_idx = -1;
                        audio_load_bgm(&au, gamedir, nbgm); /* restarts, as on every scenario load */
                        cam_snap_px(&cam, px_f, py_f,
                                    world.map.gnd.w * world.map.gnd.chip_w,
                                    world.map.gnd.h * world.map.gnd.chip_h);
                    }
                }
                if (hit[KA_MINE] && !rep) { /* lay a mine */
                    game.px = px;
                    game.py = py;
                    game_lay_mine(&game); /* the key lays it in silence; only the bar's button clicks (0x3a) */
                }
                if (hit[KA_WEAPON_SET] && !rep) { /* swap weapon/shield set I <-> II */
                    if (inv_swap_weapon_set(&inv, NULL, -1)) game_player_stats(&game, NULL); /* 0x4026e0 -> 0x451930: the key swaps in silence; only the button's click plays 0x3a */
                }
                if (hit[KA_WEAPON_LAYER] && !rep) { /* debug: cycle the weapon layer */
                    weapon_layer = weapon_layer >= 18 ? 0 : (weapon_layer < 12 ? 12 : weapon_layer + 1);
                    audio_play_sfx(&au, 0x37, 0.6f);
                }
                if (hit[KA_PET_BAG] && !rep) pet_window(&game);
                if (hit[KA_PARTNER] && !rep) /* the companion's Active/Inactive */
                    partner_toggle_passive(&game);
                if (!is_key) continue; /* a bound wheel or button: nothing else */
            }
            if (ev.type == SDL_EVENT_MOUSE_MOTION && au.vol_drag) {
                float lx = ev.motion.x, ly = ev.motion.y;
                SDL_RenderCoordinatesFromWindow(ren, ev.motion.x, ev.motion.y, &lx, &ly);
                sf_ui_rect pan = sf_ui_resolve(&cfg.ui, "vol_panel", SCREEN_W, SCREEN_H, 188, 88);
                int sld_x, sld_w, bgm_y, sfx_y, mute_y;
                vol_panel_geom(&pan, &sld_x, &sld_w, &bgm_y, &sfx_y, &mute_y);
                float v = (lx - (float)sld_x) / (float)sld_w;
                if (au.vol_drag == 1) audio_set_bgm_vol(&au, v);
                else if (au.vol_drag == 2) audio_set_sfx_vol(&au, v);
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT) {
                float lx = ev.button.x, ly = ev.button.y;
                SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                magic_drop(&inv, &game.ps, &au, (int)lx, (int)ly);
                au.vol_drag = 0;
            }
        }
        /* ---- the click routine: 0x441c00 with the chains it calls, once a 33 ms tick, from the input state ----
         * The events above only fed `in_s` (0x4562f0). Here, in the engine's order: the windows' and the
         * bar's chain (0x4458c0 for the left press, 0x445a40 for the right), then the world's part with
         * the held states: the bow's hold-fire (0x4488c0), the Warrior's two buttons (0x448740), TAB's
         * orders, SHIFT's stand and attack, and the walk, the blow or the cast. */
#define PL_BUSY() (P_BUSY(panim) && !(panim == P_ANIM_ATK && patk_done)) /* +0x2dc: the state's last frame clears it that tick */
#define PL_ATK_BEGIN() do { \
        patk_done = 0; \
        g_atk_starts++; \
        panim = P_ANIM_ATK; patk_begin = 1; panim_t = 0.0f; patk_hit = 0; path_n = path_i = 0; \
        walk_chase = 0; chase_walk = 0; chase_enemy = -1; hold_req = 0; \
        in_aim(&ins, cur_wx, cur_wy); /* +0x1268: the angle toward the click, read by the bowgun's bolt */ \
        game.bolt_aim_set = ins.aim_set; game.bolt_aim_x = ins.aim_x; game.bolt_aim_y = ins.aim_y; \
        patk_chainmode = chain_next && game.ps.stats[SF_PS_CLASS] == 6; chain_next = 0; \
        patk_hold_prev = ins.hold_flag; \
        if (in_is_bow_state(in_weapon_state(inv.eq[SF_EQUIP_WEAPON] ? inv.eq[SF_EQUIP_WEAPON]->subtype : -1))) \
            ins.hold_flag = 1; /* 0x439120 / 0x439130: entering a bow state sets +0x1620 */ \
    } while (0)
        if (sel_spell != sel_seen) { mag_none = 0; sel_seen = sel_spell; } /* a hotkey or the wheel chose */
        if (ticked) {
            chase_end = 0;
            in_poll(&in_s, SCREEN_W, SCREEN_H);
            if (warp_rest || warp_waiting) /* the tick that loads a map reads the buttons and does nothing with them: its click is lost */
                for (int bi = 0; bi < 2; bi++) in_s.b[bi].pressed = in_s.b[bi].released = 0;
            int mx = in_s.cx, my = in_s.cy;
            int bar_x = mx - (SCREEN_W - 640) / 2, bar_y = my - (SCREEN_H - 480); /* the 640 x 480 frame of 0x445bd0 */
            int chain_took = 0;
            int modal = (menu_open && g_kui.open) || inv.gprompt.open || game.vis_len >= 0 || dead ||
                        (menu_open && (confirm_mode != CONFIRM_NONE || osf_open));
            for (int bi = 0; bi < 2 && !modal; bi++) {
                if (!in_s.b[bi].pressed) continue;
                const int button = bi == IN_LEFT ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
                if (game_lvmsg_click(&game, mx, my)) { /* the level-up message takes the click first (0x4458c0, 0x445a40) */
                    chain_took = 1;
                    continue;
                }
                /* the dye window, the mission list and the help take the clicks above the bar */
                if (((g_win.dye && !dlg.open) || g_win.warp || g_win.missions || g_win.help) &&
                    win_click(&game, mx, my, button == SDL_BUTTON_LEFT)) {
                    chain_took = 1;
                    continue;
                }
                if (menu_open && bar_y < WIN_BOTTOM) continue; /* 0x448550: the ESC window's own (its events took it) */
                if (game.identify_pick && button == SDL_BUTTON_RIGHT) {
                    game.identify_pick = 0; /* 0x445a40: a right click ends the pick and is eaten */
                    chain_took = 1;
                    continue;
                }
                if (dlg.open) {
                    /* the talk box's click handler 0x457fa0 is a window's own update (0x457f60, step 22 of the frame tick
                     * 0x41e4f0), which runs after the world tick: what the script does on the answer (C_MOVABLE, a new
                     * talk) takes effect in the people's tick of the NEXT frame. Confirmed on Malse's pose (difftest,
                     * shop_services: it leaves the talk pose one tick after the click's frame). Run after the world tick. */
                    if (button == SDL_BUTTON_RIGHT && (dlg.nitems <= 0 || dlg.cancel_item >= 0))
                        dlg_late = -2; /* 0x457fa0: a right click cancels like ESC */
                    if (button == SDL_BUTTON_LEFT) {
                        int hit = dlg_walk(NULL, &dlg, &cfg.ui, &i18n, mx, my, -1);
                        if (hit >= 0 && dlg.nitems > 0) audio_play_sfx(&au, 0x39, 0.7f); /* 0x457fa0 */
                        dlg_late = hit; /* -1: the page / line advance; -2 is the cancel */
                        dlg_late_set = 1;
                    }
                    if (dlg_late == -2) dlg_late_set = 2;
                    chain_took = 1;
                    continue;
                }
                if (items.has_hud && button == SDL_BUTTON_LEFT && ui_tab_click(&au, bar_x, bar_y)) {
                    chain_took = 1; /* 0x445b50: the CLOSE tab comes before the windows and the bar */
                    continue;
                }
                if (inv.shop) { /* the shop window takes every click */
                    sf_surface screen = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
                    ui_mouse_click(&game, &inv, &au, &cfg.ui, &i18n, &screen, items.has_hud,
                                   &php, pmax_hp, mx, my, button, SDL_GetTicks());
                    chain_took = 1;
                    continue;
                }
                if (items.has_hud && button == SDL_BUTTON_LEFT && game.partner.present &&
                    pt_in(bar_x, bar_y, 0, 393, 112, 16)) {
                    partner_toggle_passive(&game); /* 0x445bd0: the toggle is silent */
                    chain_took = 1;
                    continue;
                }
                if (items.has_hud && button == SDL_BUTTON_RIGHT && OSF_X(pet_bag) && game.partner.present &&
                    pt_in(bar_x, bar_y, 0, 393, 112, 16)) { /* OpenSF: the right click opens its bag */
                    pet_window(&game);
                    chain_took = 1;
                    continue;
                }
                if (items.has_hud && button == SDL_BUTTON_LEFT &&
                    ui_esc_tab_click(&game, &au, bar_x, bar_y, &menu_open)) {
                    chain_took = 1;
                    continue;
                }
                if (items.has_hud && button == SDL_BUTTON_LEFT) {
                    /* 0x447570: the bar's quick spells and the attack icon */
                    int pick = magic_bar_walk(NULL, &inv, mx, my);
                    if (pick >= 0 && pick < SF_PSTAT_NQUICK) {
                        int to = game.ps.quick[pick];
                        if (to != sel_spell) audio_play_sfx(&au, 0x3a, 0.7f);
                        sel_spell = inv.sel_spell = to;
                        mag_none = 0;
                        sel_seen = sel_spell;
                    } else if (pick == SF_PSTAT_NQUICK) { /* the attack icon: the big one drops to magic mode with no spell */
                        mag_none = sel_spell < 0 && !mag_none;
                        sel_spell = inv.sel_spell = -1;
                        sel_seen = sel_spell;
                        audio_play_sfx(&au, 0x3a, 0.7f);
                    } else if (pick == -2 && sel_spell < 0) { /* an empty slot still sets the mode to magic (+0x1288 = 0) */
                        mag_none = 1;
                    }
                    if (pick != -1) {
                        chain_took = 1;
                        continue;
                    }
                    if (pt_in(mx - (SCREEN_W - 640) / 2, my, 25, 408, 34, 23) && game_power_on(&game)) {
                        audio_play_sfx(&au, 0x3a, 0.7f);
                        chain_took = 1;
                        continue;
                    }
                }
                if (button == SDL_BUTTON_LEFT && handle_volume_click(&au, &cfg.ui, &i18n, mx, my)) {
                    chain_took = 1;
                    continue;
                }
                {
                    sf_surface screen = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
                    if (ui_mouse_click(&game, &inv, &au, &cfg.ui, &i18n, &screen, items.has_hud,
                                       &php, pmax_hp, mx, my, button, SDL_GetTicks())) {
                        chain_took = 1;
                        continue;
                    }
                }
                if ((inv.sheet_open || inv.magic_open) && mx < 320 && my < 412) { /* 0x4474b0, 0x447790: the window swallows its area */
                    chain_took = 1;
                    continue;
                }
                if (game.map_open && button == SDL_BUTTON_RIGHT && mx < 320 && my < WIN_BOTTOM) {
                    game.map_open = 0; /* 0x44ad40: a right click in the map's half closes it */
                    chain_took = 1;
                    continue;
                }
                if (game.map_open && mx < 320 && my < 412) {
                    chain_took = 1;
                    continue;
                }
                if (items.has_hud && my >= SCREEN_H - HUD_H) { /* the bar is not ground */
                    if (button == SDL_BUTTON_LEFT) {
                        game.px = px; /* the MINE button lays it here */
                        game.py = py;
                        ui_bar_click(&game, &au, bar_x, bar_y, menu_open, &run_toggle);
                    }
                    chain_took = 1;
                    continue;
                }
                if (items.has_hud && button == SDL_BUTTON_RIGHT &&
                    bar_x > 588 && bar_x < 640 && bar_y > 401 && bar_y < 414) { /* 0x44a9b0: the ESC tab swallows the right click too */
                    chain_took = 1;
                    continue;
                }
                if (game.card_on) { /* 0x4484f0: the card table takes the clicks above y 412 (HIT, STAND) */
                    if (my < WIN_BOTTOM && button == SDL_BUTTON_LEFT) {
                        int cx = mx - (SCREEN_W - 640) / 2, cy = my - (SCREEN_H - 480) / 2;
                        game.card_click = 3; /* nowhere: only shuts the outcome */
                        if (cy >= CARD_BTN_Y && cy < CARD_BTN_Y + CARD_BTN_H) {
                            if (cx >= CARD_HIT_X && cx < CARD_HIT_X + CARD_BTN_W) game.card_click = 1;
                            if (cx >= CARD_STAND_X && cx < CARD_STAND_X + CARD_BTN_W) game.card_click = 2;
                        }
                    }
                    chain_took = 1;
                    continue;
                }
            }

            /* ---- 0x441c00: the world's part ---- */
            const int tab = keys_held(KA_ORDERS), shift = keys_held(KA_ATTACK_HERE);
            ins.attack_mode = sel_spell < 0 && !mag_none;
            in_head(&ins, &in_s, tab);
            int vcx = cam_x, vcy = cam_y, vmx = mx, vmy = my; /* the camera zoom's view: what the cursor is over */
            zoom_mouse(&vcx, &vcy, &vmx, &vmy);
            sf_obl_pixel_to_world(vcx + vmx, vcy + vmy, &cur_wx, &cur_wy);
            hover_tick(&world, &items, vcx, vcy, vmx, vmy);
            { /* CCHECK reads this very list and the tick's left button (0x4346b0 case 9) */
                int pk, pi;
                hover_tick_top(&world, &pk, &pi);
                game.ptr_held = in_s.b[IN_LEFT].down;
                game.ptr_obj = pk == 3 ? world.sobjs[pi].mct_id : -1;
            }
            int over_ui = (items.has_hud && my >= SCREEN_H - HUD_H) ||
                          ((inv.sheet_open || inv.magic_open || inv.store_open || game.map_open) && mx < 320 && my < 412) ||
                          (inv.open && mx >= WIN_X && my < 412) ||
                          (inv.special_open && mx >= SCREEN_W - 320 && my < 412);
            const int in_world = !modal && !chain_took && !over_ui && !menu_open && !game.card_on && !dlg.open &&
                                 !inv.shop && !game.identify_pick && !g_win.missions && !g_win.help &&
                                 !(g_win.dye) && game.vis_len < 0;
            if (shift && !dead && in_world && !PL_BUSY() && panim != P_ANIM_CAST && !modal) {
                int32_t fx, fy; /* SHIFT turns to the cursor each tick (param_1[199]) */
                sf_obl_pixel_to_world(vcx + vmx, vcy + vmy, &fx, &fy);
                if (fx != px || fy != py) pdir = sf_world_dir8(fx - px, fy - py);
            }
            if (in_world) {
                const sf_item *wp = inv.eq[SF_EQUIP_WEAPON];
                const int wstate = in_weapon_state(wp ? wp->subtype : -1);
                const int class6 = game.ps.stats[SF_PS_CLASS] == 6;
                const int lp = in_s.b[IN_LEFT].pressed, rp = in_s.b[IN_RIGHT].pressed;
                in_hover hl[96];
                int nh = 0;
                int32_t gx, gy;
                sf_obl_pixel_to_world(vcx + vmx, vcy + vmy, &gx, &gy);
                if (lp || rp || ins.hold_flag || (in_s.b[IN_LEFT].down && wstate >= 0x13) || ins.walk_hold)
                    nh = find_hover_list(&world, &items, vcx, vcy, vmx, vmy, hl, 96);
                if (lp && OSF_X(alt_tags) && keys_held(KA_SHOW_DROPS)) { /* a click on a drop's Alt tag takes that drop */
                    int tag = alt_tag_at(mx, my);
                    if (tag >= 0) { hl[0] = (in_hover){ 4, tag }; nh = 1; }
                }
                /* 0x441c00 runs the hold-fire only while the state is free (+0x2dc) and the button is held: a request
                 * kept from an earlier tick does not outlive the button (confirmed: a bowgun click fires once) */
                if (!in_hold_fire(&ins, &in_s, tab, wstate)) hold_req = 0;
                /* 0x441c00 leaves before the carried item, the two buttons, TAB's orders and the clicks while the player is busy
                 * (+0x2dc: a blow, a spell, a stagger): the bow's request below is OpenSF's way to take the next tick's */
                const int pl_busy = PL_BUSY() || panim == P_ANIM_CAST;
                if (inv.held) { /* the carried item (DAT_0048ce34): a left press drops it, 200 units out in the click's octant;
                                 * silent, its sound is the one of the landing (no caller asks 0x466110 for kind 2) */
                    if (lp && !inv.held_shop && !pl_busy) {
                        static const int8_t DIR_STEP[8][2] = {
                            { 1, 1 }, { 1, 0 }, { 1, -1 }, { 0, -1 },
                            { -1, -1 }, { -1, 0 }, { -1, 1 }, { 0, 1 },
                        };
                        int d = (gx != px || gy != py) ? sf_world_dir8(gx - px, gy - py) : (pdir & 7);
                        int32_t dx = px + DIR_STEP[d][0] * 200;
                        int32_t dy = py + DIR_STEP[d][1] * 200;
                        sf_econ_state dst = inv.held_st;
                        if (g_net_active) dst.extra = 0; /* the messages carry single items: one a click */
                        int slot = world_spawn_drop_st(&world, &items, inv.held, dx, dy, &dst);
                        if (slot >= 0 && dst.extra != inv.held_st.extra) {
                            inv.held_st.extra--;
                        } else if (slot >= 0) {
                            if (inv.held->cat == SF_ITEM_MISC && inv.held->id == 0)
                                world.drops[slot].amount = inv.held_st.amount;
                            inv.held = NULL;
                            inv.held_shop = NULL;
                        }
                    }
                } else if (in_hold_fire(&ins, &in_s, tab, wstate)) {
                    /* 0x4488c0: the bow looses another every tick, toward the first enemy the list has, else the cursor */
                    int en = -1;
                    for (int hi = nh - 1; hi >= 0 && en < 0; hi--)
                        if (hl[hi].kind == 1 && hl[hi].idx >= 0) en = hl[hi].idx;
                    int hdir = pdir;
                    if (en >= 0) {
                        const enemy_t *he = &world.enemies[en];
                        if (he->x != px || he->y != py) hdir = sf_world_dir8(he->x - px, he->y - py);
                    } else if (gx != px || gy != py) {
                        hdir = sf_world_dir8(gx - px, gy - py);
                    }
                    if (!PL_BUSY() && panim != P_ANIM_CAST) {
                        aim_enemy = en;
                        pdir = hdir;
                        PL_ATK_BEGIN();
                    } else { /* the engine asks only when the state is free (+0x2dc): a shot under way keeps its own target */
                        hold_req = 1;
                        hold_en = en;
                        hold_dir = hdir;
                    }
                } else if (!pl_busy) {
                    ins.hold_flag = 0; /* param_1[0x588] = 0 */
                    int wblow = in_warrior_blow(&in_s, class6, wstate);
                    if (wblow) {
                        /* 0x448740: left held, right pressed: the Warrior's chain blow toward the cursor, at the
                         * last (lowest) object of the list, whatever the mode, the spell or the hover */
                        if (gx != px || gy != py) pdir = sf_world_dir8(gx - px, gy - py);
                        aim_enemy = nh > 0 && hl[0].kind == 1 ? hl[0].idx : -1;
                        chain_next = 1;
                        PL_ATK_BEGIN();
                        chain_next = 0;
                    } else if (tab) {
                        /* TAB held: the companion's orders (0x448aa0 walks the list: 0x448b50 left, 0x4490b0 right) */
                        if (game.partner.active && game.partner.hp > 0) {
                            if (lp) {
                                int at = in_hover_walk(&in_s, IN_LEFT, hl, nh, hv_tab_left_takes, &world);
                                int k = at >= 0 ? hl[at].kind : 0, ix = at >= 0 ? hl[at].idx : -1;
                                if (k == 1) {
                                    partner_order_attack(&game, ix);
                                } else if (k == 4) {
                                    partner_order_fetch(&game, ix);
                                } else if (k == 3) {
                                    /* a lever the companion may operate (+0xe8): it leaps to it */
                                    partner_order_move(&game, world.sobjs[ix].x, world.sobjs[ix].y);
                                } else if (partner_under(&game, vcx, vcy, vmx, vmy)) {
                                    /* on the companion itself: walk up to it, then its status */
                                    talk_npc_idx = use_obj_idx = pickup_drop_idx = -1;
                                    if (click_in_reach(px_f, py_f, game.partner.x, game.partner.y, PLAYER_RECT)) {
                                        talk_partner = 0;
                                        path_n = path_i = 0;
                                        partner_show_status(&game); /* 0x448b50 type 5 plays no sound */
                                    } else if (!PL_BUSY()) {
                                        talk_partner = 1;
                                        walk_chase = 1; chase_walk = 1; chase_enemy = -1;
                                        ins.walk_hold = 0;
                                        path_n = player_path(&world.nav, px, py, game.partner.x,
                                                             game.partner.y, path, MAX_PATH);
                                        path_i = 0;
                                        repath_cd = 0.1f;
                                    }
                                } else {
                                    partner_order_move(&game, gx, gy);
                                }
                            } else if (rp) {
                                /* 0x4490b0: an enemy under the cursor makes the order; the dash runs at where it stands;
                                 * with none, the click's own spot is the dash's (0x441c00 under TAB) */
                                int at = in_hover_walk(&in_s, IN_RIGHT, hl, nh, hv_tab_right_takes, &world);
                                if (at >= 0)
                                    partner_order_dash(&game, world.enemies[hl[at].idx].x, world.enemies[hl[at].idx].y);
                                else
                                    partner_order_dash(&game, gx, gy);
                            }
                        }
                    } else if (shift && !lp && !rp) {
                        /* SHIFT held without a press: the player stands (state 1) */
                        path_n = path_i = 0;
                        walk_chase = 0; chase_walk = 0; chase_enemy = -1;
                    } else if (lp) {
                        /* 0x448690 walks the list; with nothing taking the press, SHIFT strikes in place toward the
                         * cursor and otherwise the player walks to the click */
                        int at = in_hover_walk(&in_s, IN_LEFT, hl, nh, hv_left_takes, &world);
                        if (at >= 0) {
                            hover_kind = hl[at].kind;
                            hover_idx = hl[at].idx;
                            talk_npc_idx = -1; talk_partner = 0;
                            use_obj_idx = -1;
                            walk_chase = 0; chase_walk = 0; chase_enemy = -1;
                            ins.walk_hold = 0; /* 0x449240: a walk to something starts with +0x370 = 0 too */
                            if (hover_kind == 3 && hover_idx >= 0 && world.sobjs[hover_idx].usable) {
                                pickup_drop_idx = -1;
                                const sobj_t *ho = &world.sobjs[hover_idx];
                                if (click_in_reach(px_f, py_f, ho->x, ho->y, ho->rect)) {
                                    if (!PL_BUSY() && game_check_obj(&game, hover_idx)) {
                                        if (ho->x != px || ho->y != py)
                                            pdir = sf_world_dir8(ho->x - px, ho->y - py);
                                        path_n = path_i = 0;
                                    }
                                } else if (!PL_BUSY()) {
                                    use_obj_idx = hover_idx;
                                    walk_chase = 1; chase_walk = 1; chase_enemy = -1;
                                    path_n = player_path(&world.nav, px, py, ho->x, ho->y, path, MAX_PATH);
                                    path_i = 0;
                                    repath_cd = 0.1f;
                                }
                            } else if (hover_kind == 2 && hover_idx >= 0) {
                                pickup_drop_idx = -1;
                                const npc_t *hn = &world.npcs[hover_idx];
                                if (click_in_reach(px_f, py_f, hn->x, hn->y, hn->rect)) { /* 0x449240: the box gap within 159 */
                                    if (!PL_BUSY() && game_check_npc(&game, hover_idx)) {
                                        if (hn->x != px || hn->y != py)
                                            pdir = sf_world_dir8(hn->x - px, hn->y - py);
                                        path_n = path_i = 0;
                                    }
                                } else if (!PL_BUSY()) {
                                    talk_npc_idx = hover_idx;
                                    walk_chase = 1; chase_walk = 1; chase_enemy = -1;
                                    path_n = player_path(&world.nav, px, py, hn->x, hn->y, path, MAX_PATH);
                                    path_i = 0;
                                    repath_cd = 0.1f;
                                }
                            } else if (hover_kind == 4 && hover_idx >= 0) {
                                drop_t *hd = &world.drops[hover_idx];
                                if (click_in_reach(px_f, py_f, hd->x, hd->y, DROP_RECT)) {
                                    if (!ins.hold_flag) game_pickup(&game, hd, &au); /* 0x449240: not while +0x1620 is set */
                                    pickup_drop_idx = -1;
                                } else if (!PL_BUSY()) {
                                    pickup_drop_idx = hover_idx;
                                    walk_chase = 1; chase_walk = 1; chase_enemy = -1;
                                    path_n = player_path(&world.nav, px, py, hd->x, hd->y, path, MAX_PATH);
                                    path_i = 0;
                                    repath_cd = 0.1f;
                                }
                            } else if (hover_kind == 1 && hover_idx >= 0) {
                                pickup_drop_idx = -1;
                                const enemy_t *he = &world.enemies[hover_idx];
                                /* 0x449240: a bowgun shoots from wherever the player stands */
                                int in_reach = game_has_bowgun(&game) ||
                                    sf_ai_gap((int32_t)px_f, (int32_t)py_f, PLAYER_RECT, he->x, he->y, he->rect) <= PLAYER_REACH;
                                if (in_reach && !PL_BUSY()) {
                                    aim_enemy = hover_idx;
                                    if (he->x != px || he->y != py)
                                        pdir = sf_world_dir8(he->x - px, he->y - py);
                                    PL_ATK_BEGIN();
                                } else if (!PL_BUSY()) {
                                    walk_chase = 1; chase_walk = 1; chase_enemy = hover_idx;
                                    path_n = player_path(&world.nav, px, py, he->x, he->y, path, MAX_PATH);
                                    path_i = 0;
                                    repath_cd = 0.1f;
                                }
                            }
                        } else if (shift) {
                            if (!PL_BUSY()) {
                                if (gx != px || gy != py) pdir = sf_world_dir8(gx - px, gy - py);
                                aim_enemy = -1;
                                cast_tx = gx, cast_ty = gy; /* +0x1274 */
                                PL_ATK_BEGIN();
                            }
                        } else {
                            /* nothing took it: walk to the click (walker mode 0, +0x370 = 0) */
                            pickup_drop_idx = -1;
                            talk_npc_idx = -1; talk_partner = 0;
                            use_obj_idx = -1;
                            walk_chase = 0; chase_walk = 0; chase_enemy = -1;
                            ins.walk_hold = 0;
                            hold_req = 0;
                            if (!PL_BUSY()) {
                                path_n = player_path(&world.nav, px, py, gx, gy, path, MAX_PATH);
                                path_i = 0;
                                pw_repath = 0;
                                repath_cd = 0.1f;
                                last_gx = gx;
                                last_gy = gy;
                            }
                        }
                    } else if (!rp) {
                        if (!in_s.b[IN_LEFT].down) {
                            /* the button is up: a walk it was held 10 ticks for stops (state 1), one to an enemy, a person or an
                             * item too (0x441c00 looks at the state, not at the walker's mode) */
                            if (ins.walk_hold && path_i < path_n && !PL_BUSY()) {
                                path_n = path_i = 0;
                                pickup_drop_idx = talk_npc_idx = use_obj_idx = -1; talk_partner = 0;
                                walk_chase = 0; chase_walk = 0; chase_enemy = -1;
                            }
                            ins.walk_hold = 0;
                        } else if (path_i < path_n && !PL_BUSY()) {
                            /* held: a walk to a point re-aims at the cursor every tick; ten ticks of it and the walk
                             * follows the mouse (+0x370 = 1) */
                            if (walk_chase) {
                                /* a walk to something (modes 1..4) keeps its target */
                            } else if (!OSF_OPT(path_assist) && pw_idx == path_i && path_n == 1) {
                                /* 0x442523 (the held button in the walk or run state, walker mode 0): the walker is not
                                 * restarted. If the new goal lies across the old one on either axis (old goal - old start,
                                 * times new goal - position) the wall-follow is dropped (+0x3c0, +0x3c4 = 0); then the goal
                                 * is the cursor and the start the body's own position, every tick. */
                                if ((int64_t)(int32_t)(pw_gx - pwalk.start[0]) * (int32_t)(gx - px) < 0 ||
                                    (int64_t)(int32_t)(pw_gy - pwalk.start[1]) * (int32_t)(gy - py) < 0) {
                                    pwalk.slide = pwalk.back = 0;
                                }
                                pwalk.start[0] = px;
                                pwalk.start[1] = py;
                                pw_gx = gx;
                                pw_gy = gy;
                                path[0].x = gx;
                                path[0].y = gy;
                                last_gx = gx;
                                last_gy = gy;
                            } else if (gx != last_gx || gy != last_gy) {
                                path_n = player_path(&world.nav, px, py, gx, gy, path, MAX_PATH);
                                path_i = 0;
                                pw_repath = 0;
                                last_gx = gx;
                                last_gy = gy;
                            }
                            if (in_s.b[IN_LEFT].held > 9) ins.walk_hold = 1;
                        }
                    } else if (!(shift && ins.attack_mode)) {
                        {
                            /* the right press: 0x448690 walks the list for an enemy (0x449a40), then the plain attack or the spell */
                            hv_ctx rc = { &world, ins.attack_mode || (sel_spell >= 0 && game_spell_aims_at_enemy(sel_spell)) };
                            int at = in_hover_walk(&in_s, IN_RIGHT, hl, nh, hv_right_takes, &rc);
                            int en = at >= 0 ? hl[at].idx : -1;
                            if (ins.attack_mode) {
                                if (!PL_BUSY() && panim != P_ANIM_CAST) {
                                    const enemy_t *he = en >= 0 ? &world.enemies[en] : NULL;
                                    int32_t tx = he ? he->x : gx, ty = he ? he->y : gy;
                                    if (tx != px || ty != py) pdir = sf_world_dir8(tx - px, ty - py);
                                    aim_enemy = en;
                                    chain_next = 1; /* 0x449a40: a right click's blow is the Warrior's 0xb/0xc/0xd */
                                    cast_tx = gx, cast_ty = gy; /* +0x1274 */
                                    PL_ATK_BEGIN();
                                }
                            } else if (!PL_BUSY() && panim != P_ANIM_CAST && sel_spell >= 0) {
                                if (game_can_cast_ex(&game, sel_spell, php, pmax_hp, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0)) {
                                    /* The selected spell, at the enemy under the cursor or the ground. */
                                    int cost = game_spell_cost(&game, sel_spell, NULL);
                                    cast_tx = gx;
                                    cast_ty = gy;
                                    cast_en = -1;
                                    if (en >= 0 && game_spell_aims_at_enemy(sel_spell)) {
                                        cast_en = en;
                                        cast_tx = world.enemies[en].x;
                                        cast_ty = world.enemies[en].y;
                                    }
                                    if (cost < 0 || game.eff[SF_PS_MP] < cost || pl.caf.nanims <= P_ANIM_CAST) {
                                        /* not enough MP: nothing happens, in silence */
                                    } else if (game_cast_spend_mp(&game, sel_spell)) {
                                        if (cast_tx != px || cast_ty != py)
                                            pdir = sf_world_dir8(cast_tx - px, cast_ty - py);
                                        if (sel_spell == SF_SPELL_SONIC_BLADE) {
                                            /* 0x43e5e0: state 0x25 is a weapon swing (charts by weapon, the swing pace), not a cast */
                                            panim = P_ANIM_ATK;
                                            panim_t = 0.0f;
                                            patk_hit = 0;
                                            patk_begin = 1;
                                            patk_chainmode = 0;
                                            patk_sonic_req = 1;
                                            path_n = path_i = 0;
                                            pcast_spell = sel_spell;
                                        } else {
                                        panim = P_ANIM_CAST;
                                        panim_t = 0.0f;
                                        patk_hit = 0;
                                        path_n = path_i = 0;
                                        pcast_spell = sel_spell;
                                        pcast_n = -1;
                                        pcast_chart = game_cast_chart(&pl.caf, sel_spell, pdir);
                                        pcast_hold = game_cast_hold(&game, sel_spell);
                                        /* MP is spent on click; the spell object waits for the blow
                                         * frame (0x43c490), while Sonic Blade and self spells act at blow. */
                                        if (sf_spell_look_of(sel_spell)->shape != SF_SPELL_SELF &&
                                            sel_spell != SF_SPELL_SONIC_BLADE) {
                                            game.px = px;
                                            game.py = py;
                                            game_player_cast_blow(&game, sel_spell, cast_tx, cast_ty, pdir,
                                                                  game_cast_wait(&game, &pl.caf, sel_spell, pdir),
                                                                  &php, pmax_hp);
                                            patk_hit = 1;
                                        }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        if (inv.open) inv.special_open = 0; /* one window a side */
        if (!inv.magic_open) inv.magic_drag = -1;

        /* R switches walk/run; CTRL held runs while walking (the manual). */
        int running = run_toggle || keys_held(KA_RUN_HOLD);
        inv.running = running;
        inv.run_mode = run_toggle;

        if (test_levelup && ++test_flow_frames == 30) {
            sf_pstat_levelup lu;
            const sf_tbd *ltbd = game.items->has_tbd ? &game.items->tbd : NULL;
            sf_pstat before = game.ps;
            if (ltbd && sf_pstat_level_up(&game.ps, ltbd, &lu) && lu.leveled) {
                game.level_up = 1;
                if (lu.class_changed) game.level_up_class = 1;
                game_levelup_msg(&game, &before);
                fprintf(stderr, "test-levelup: level %d class_changed %d\n", lu.new_level, lu.class_changed);
            }
            test_levelup = 0;
        }
        if (test_flow == 4) { /* --test-flow esc: a toggle is held until the ESC window closes */
            ++test_flow_frames;
            if (test_flow_frames == 30) {
                menu_open = 1;
                int val = 0;
                menu_walk(NULL, &i18n, &video, au.sfx_vol, au.bgm_vol, 0, 0, &val);
                esc_toggle(&video, MR_OBJECTS, 1); /* the second cell: OFF */
                fprintf(stderr, "esc flow: window open, objects %d (was on)\n", g_opt.objects);
            } else if (test_flow_frames == 34) {
                menu_open = 0;
            } else if (test_flow_frames == 38) {
                fprintf(stderr, "esc flow: window closed, objects %d (committed: %s)\n", g_opt.objects,
                        !g_opt.objects ? "ok" : "WRONG");
                g_opt.objects = 1;
                test_flow = 0;
            }
        }
        if (test_flow && test_flow != 4 && ++test_flow_frames == 30) { /* --test-flow: the YES click */
            if (test_flow >= 5) { /* a door to the other test map, or to this one */
                int here = atoi(world.scenario_id);
                game.warp_scen = test_flow == 6 ? here : here == 1 ? 0 : 1;
                game.warp_spawn = 0;
                game.warp_pending = 1;
            } else if (test_flow == 3) {
                game_trigger_endgame(&game, 0);
            } else {
                menu_open = 1;
                want_save = test_flow == 1 ? 3 : 2;
                confirm_mode = CONFIRM_SAVING;
            }
            test_flow = 0;
        }
        if (want_save) {
            /* Only ever over our own files: the one this game was
             * started from or has already written, else a new name. */
            const char *out = save_out ? save_out : own_save;
            if (!out[0]) {
                for (int n = 1; n < 100; n++) {
                    if (n == 1) snprintf(own_save, sizeof own_save, "opensf.Ssv");
                    else snprintf(own_save, sizeof own_save, "opensf-%d.Ssv", n);
                    FILE *f = fopen(own_save, "rb");
                    if (!f) break;
                    fclose(f);
                    own_save[0] = '\0';
                }
            }
            saved_t = 2.5f;
            saved_ok = out[0] && game_save(&game, save_path, out) == 0;
            if (saved_ok) {
                if (pause_shot && save_shot_write(out) == 0) pause_shot = 0;
                snprintf(saved_name, sizeof saved_name, "%s", out);
                fprintf(stderr, "saved to %s\n", out);
                audio_play_sfx(&au, 0x37, 0.7f);
            } else {
                fprintf(stderr, "cannot write save %s\n", out);
            }
            if ((want_save == 2 || want_save == 3) && saved_ok) {
                int ret_title = want_save == 3;
                if (!g_opt.save_image) {
                    if (ret_title) return_to_title = 1;
                    else g_exit_cfg = 1; /* "Save and Exit" */
                    goto done;
                }
                /* Save Image at Game End: the picture with this frame, then out */
                g_world_shot_ok = 0;
                g_world_shot_want = 1;
                pause_shot = 1;
                quit_after_shot = ret_title ? 2 : 1;
            } else if (want_save == 2 || want_save == 3) {
                confirm_mode = CONFIRM_NONE;
            }
            want_save = 0;
        }
        if (video_dirty) {
            video_dirty = 0;
            int w = ASPECT_W[video.aspect];
            uint32_t *nfb = malloc(sizeof(uint32_t) * (size_t)w * SCREEN_H);
            SDL_Texture *ntex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                                  SDL_TEXTUREACCESS_STREAMING, w, SCREEN_H);
            if (nfb && ntex) {
                SDL_SetTextureScaleMode(ntex, SDL_SCALEMODE_NEAREST);
                free(fb);
                SDL_DestroyTexture(tex);
                fb = nfb;
                tex = ntex;
                SCREEN_W = w;
                SDL_SetRenderLogicalPresentation(ren, SCREEN_W, SCREEN_H,
                                                 SDL_LOGICAL_PRESENTATION_LETTERBOX);
                SDL_SetWindowFullscreen(win, video.full != 0);
                if (!video.full)
                    SDL_SetWindowSize(win, SCREEN_W * video.scale, SCREEN_H * video.scale);
                sf_cam_init(&cam, SCREEN_W, SCREEN_H, cfg.camera_smooth);
                cam_snap_px(&cam, px_f, py_f,
                            world.map.gnd.w * world.map.gnd.chip_w,
                            world.map.gnd.h * world.map.gnd.chip_h);
            } else {
                free(nfb);
                if (ntex) SDL_DestroyTexture(ntex);
            }
        }

        /* The pictures and cards, and the world waiting behind them. */
        if (ticked && game.vis_len >= 0) game_visual_tick(&game); /* the world keeps running (0x41e4f0 has no gate) */
        /* The original's ESC window (0x48ce5c) is a window like the status window: the object tick 0x4274f0 and the frame
         * 0x41e4f0 have no gate on it, so the world keeps running under it (only the input is gated). Only OpenSF's own
         * pages (Options, Key Bindings), which the engine does not have, hold the world. */
        if (menu_open && (osf_open || g_kui.open)) {
            wtick = 0;
        }
        /* the original loads in a tick of its own (no world, no HUD sparks: warrior_road frame 250, death_act frame 866): the
         * tick after a load done in a frame without a tick, or this tick when the warp waits for it (no frame in between) */
        const int load_tick = ticked && (warp_rest || warp_waiting);
        if (load_tick) {
            warp_rest = 0;
            wtick = 0;
        }
        if (respawn) { /* back in the map's town, at its revive entry (0x435b60) */
            respawn = 0;
            dead = 0;
            game.death_begun = 0;
            pdie_t = -1;
            panim = P_ANIM_IDLE;
            panim_t = 0.0f;
            php = pmax_hp;
            game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX]; /* 0x440c20: HP and MP to max, the hit counter to 0 */
            game.pshake = 0;
            game.warp_pending = 1;
            game.warp_scen = world.has_mct ? world.mct.parent_id : 0;
            game.warp_spawn = world.has_mct ? world.mct.revive_entry : 0;
            path_n = path_i = 0;
            pickup_drop_idx = -1;
            talk_npc_idx = -1; talk_partner = 0;
            use_obj_idx = -1;
        }
        if (dead) {
            path_n = path_i = 0;
            talk_npc_idx = use_obj_idx = pickup_drop_idx = -1; talk_partner = 0;
            int dlen = caf_len(&pl.caf, P_ANIM_DIE, 8);
            if (pdie_t < 0) { /* just fell: the windows close, effect 21010 at the body */
                pdie_t = 0;
                pdie_wait = 0;
                pdie_draw = 0;
                inv.sheet_open = inv.magic_open = inv.special_open = 0;
                inv.magic_drag = -1;
                g_win.missions = 0;
                g_win.help = 0;
                if (g_win.dye >= 0) dye_cancel(&game);
                game.map_open = 0;
            }
            if (wtick && game.death_begun) {
                pdie_draw = pdie_t; /* this tick draws the frame, then the counter moves on (0x435b60) */
                if (pdie_t != dlen - 1) {
                    pdie_t++;
                } else {
                    if (pdie_wait >= DEATH_WAIT) respawn = 1; /* 0x435db3: +0x320 >= 0x78 before it counts on; loaded after this tick, then a rest tick */
                    pdie_wait++;
                }
            }
            panim = P_ANIM_DIE;
            panim_t = (float)pdie_draw;
        }


        float cur_mx = -1.0f, cur_my = -1.0f;
        {
            float wx_m, wy_m;
            SDL_GetMouseState(&wx_m, &wy_m);
            SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &cur_mx, &cur_my);
        }
        int sx_in = 0, sy_in = 0;
        win_yield(&game, dead);
        if (ticked) { /* the windows' own tick, which a menu does not stop */
            win_tick();
            bar_tab_tick(&game, menu_open);
            int imx = (int)cur_mx, imy = (int)cur_my;
            const sf_item *hit = !au.vol_open && !dlg.open
                ? ui_hovered_item(SCREEN_W, SCREEN_H, &inv, &cfg.ui, imx, imy, NULL, NULL) : NULL;
            /* 0x41e6xx: the rest counter (+0xa978) goes back to 0 on a tick that follows one in which no item was
             * hovered (the flag +0xa980 the tooltip tests set), and goes up on every tick the cursor did not move;
             * moving from one item to the next does not reset it */
            if (!inv.tip_flag) inv.tip_rest = 0;
            if (imx == inv.tip_mx && imy == inv.tip_my) inv.tip_rest++;
            inv.tip_mx = imx;
            inv.tip_my = imy;
            inv.tip_flag = hit != NULL;
        }
        if (ticked) { /* the map window's clock: blink and scroll per tick */
            game.map_tick++;
            if (game.map_open) {
                if (++game.map_flash == 60) game.map_flash = 0; /* 0x40d4d0 counts as it draws */
                game.map_sx += 16 * (keys_held(KA_MOVE_RIGHT) - keys_held(KA_MOVE_LEFT));
                game.map_sy += 10 * (keys_held(KA_MOVE_DOWN) - keys_held(KA_MOVE_UP));
            }
        }
        if (!au.vol_open && !dlg.open && !dead && !game.map_open) {
            sx_in = keys_held(KA_MOVE_RIGHT) - keys_held(KA_MOVE_LEFT); /* OpenSF extra */
            sy_in = keys_held(KA_MOVE_DOWN) - keys_held(KA_MOVE_UP);
        }
        if (test_clock_fps > 0) { /* --test-clock: walk the way with the most room, the first frame picks it */
            if (!test_dir_x && !test_dir_y) {
                static const int dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                double best = -1.0;
                for (int k = 0; k < 4; k++) {
                    double x = px_f, y = py_f;
                    for (int n = 0; n < 400; n++)
                        step_toward(&world.nav, &x, &y, x + dirs[k][1] * 150.0 + dirs[k][0] * 100.0,
                                    y + dirs[k][1] * 150.0 - dirs[k][0] * 100.0, 14.0, NULL);
                    double d = hypot(x - px_f, y - py_f);
                    if (d > best) { best = d; test_dir_x = dirs[k][0]; test_dir_y = dirs[k][1]; }
                }
            }
            sx_in = test_dir_x;
            sy_in = test_dir_y;
        }

        /* Increased-Power Mode puts walking on its top speed step. OpenSF
         * walks at one pace whatever the character's own step is, so the mode
         * counts as the ratio between the two. Swings and casts follow the
         * engine: frames per tick from the steps (game_swing_rate/cast_rate). */
        float pw_walk = 1.0f;
        if (game.power_ticks)
            pw_walk = (float)sf_pstat_step_permille(0, SF_POWER_STEP) /
                      (float)sf_pstat_step_permille(0, game.walk_step);
        if (panim != P_ANIM_HURT || dead) game.frozen = 0;
        if (game.hurt_new) { /* a blow staggered the player (engine state 4) */
            game.hurt_new = 0;
            if (!dead) {
                game.frozen = game.hurt_mark == SF_MARK_FREEZE;
                panim = P_ANIM_HURT;
                panim_t = 0.0f;
                phurt_t = 0;
                phurt_time = game.hurt_time > 0 ? game.hurt_time : 1;
                phurt_push = game.hurt_push;
                phurt_delay = game.hurt_delay;
                double hx = (int32_t)px_f - game.hurt_fx, hy = (int32_t)py_f - game.hurt_fy;
                double hl = sqrt(hx * hx + hy * hy);
                phurt_ang = sf_geom_angle_of_delta((int32_t)px_f - game.hurt_fx, (int32_t)py_f - game.hurt_fy);
                if (phurt_push && hl > 0.0)
                    pdir = sf_world_dir8((int32_t)lround(-hx), (int32_t)lround(-hy));
                path_n = path_i = 0;
                patk_hit = 0;
                patk_done = patk_chain = 0;
                patk_chart = P_ANIM_ATK;
                patk_spin = 0;
            }
        }
        if (game.hurt_zero) { /* a later hit zeroed the stagger's time: 0x435870 restarts it as one tick (t 0 of 1) */
            game.hurt_zero = 0;
            if (panim == P_ANIM_HURT && !dead && !game.frozen) {
                phurt_t = 0;
                phurt_time = 1;
            }
        }
        if (wtick && !dead && panim == P_ANIM_ATK && patk_done) { /* the blow's last frame was drawn; the state is 0 now */
            patk_done = 0;
            panim = P_ANIM_IDLE;
            panim_t = 0.0f;
            patk_chart = P_ANIM_ATK;
        }
        if (wtick) {
            ipx0 = px_f;
            ipy0 = py_f;
            world_ticks++;
            game.pshake_draw = game.pshake; /* this tick's state draws with it, then it runs down (0x443490) */
            if (game.pshake) game.pshake--;
        }
        if (wtick) phurt_show = -1;
        if (wtick && pidle_from >= 0) { /* 0x44943f: the use writes "last state = idle", so 0x434ef0 does not start its counter anew */
            if (!dead && (panim == P_ANIM_WALK || panim == P_ANIM_RUN)) {
                panim = P_ANIM_IDLE;
                panim_t = (float)pidle_from;
            }
            pidle_from = -1;
        }
        if (!wtick) {
            /* between ticks the player stands as the last one left it */
        } else if (dead) {
            /* the fall plays above */
        } else if (panim == P_ANIM_HURT) {
            /* the body is pushed (time - t) * 120 / time units a
             * tick, away from the blow. */
            if (phurt_push && phurt_delay == 0 && !game.frozen) {
                /* 0x435870: r = (time - t) * 120 / time in integers, the point 0x4140a0 (each offset cut toward zero) */
                int32_t d = (phurt_time - phurt_t) * 120 / phurt_time;
                if (d != 0) { /* then the swept mover (0x414990) with the player's box, every other body blocking (mask 0xff) */
                    const int32_t from[2] = { (int32_t)px_f, (int32_t)py_f };
                    int32_t to[2];
                    sf_geom_point_from_angle((int32_t)px_f, (int32_t)py_f, phurt_ang, d, &to[0], &to[1]);
                    int32_t out[2];
                    /* mask 0xff, not walls only: an enemy body stops the push too (0x435870 -> 0x414990, as the lunge) */
                    sf_nav_rect hbodies[MAX_ENEMIES + MAX_NPCS + 4];
                    int hnb = game_bodies(&game, 0, 0, 0xff, hbodies, (int)(sizeof hbodies / sizeof *hbodies));
                    sf_nav_move_swept(&world.nav, from, PLAYER_RECT, to, 0, hbodies, hnb, 0, out);
                    px_f = out[0];
                    py_f = out[1];
                }
            }
            /* the chart stretched over the time, its last frame on the last tick; petrified, frame 0 */
            int hlen = caf_len(&pl.caf, P_ANIM_HURT, pdir);
            phurt_show_grey = game.frozen;
            phurt_show = game.hurt_mark == SF_MARK_FREEZE ? 0
                         : phurt_t == phurt_time - 1 ? hlen - 1 : phurt_t * hlen / phurt_time;
            if (phurt_show < 0) phurt_show = 0;
            phurt_show_dir = pdir;
            if (++phurt_t >= phurt_time) {
                game.frozen = 0;
                panim = P_ANIM_IDLE;
                panim_t = 0.0f;
            }
            if (phurt_delay > 0) phurt_delay--;
            if (panim == P_ANIM_HURT) /* the count, for the log; the picture is phurt_show */
                panim_t = game.hurt_mark == SF_MARK_FREEZE ? 0.0f
                        : (float)phurt_t * (float)caf_len(&pl.caf, P_ANIM_HURT, pdir) / (float)phurt_time;
        } else if (panim == P_ANIM_CAST) {
            int cast_len = caf_len(&pl.caf, pcast_chart, pdir);
            float t0 = panim_t;
            /* the first call enters the state at frame 0 without counting; after it the frame is
             * the tick count times the pace, truncated (0x439730 and its siblings) */
            if (pcast_n < 0) {
                pcast_n = 0;
                panim_t = 0.0f;
                /* 0x43f8d0, the state's first tick: Identify raises effect 21028 (OPTION 11000230, height 0) on the caster */
                if (pcast_spell == SF_SPELL_IDENTIFY) game_fx_at(&game, 21028, px, py);
                if (game.net_mode && pcast_spell != SF_SPELL_TRANSPORT) /* Transport's goes with its portal's spot (pnet_tick) */
                    pnet_state(&game, 0x16 + pcast_spell, pdir, sf_geom_angle_of_delta(cast_tx - px, cast_ty - py), cast_en, cast_tx, cast_ty, px, py);
                /* 0x43a260, the state's first tick: Transport probes and opens the portal here */
                if (pcast_spell == SF_SPELL_TRANSPORT) {
                    game.px = px;
                    game.py = py;
                    game_transport_open(&game, cast_tx, cast_ty, &au);
                }
            } else {
                panim_t = (float)(int)((double)pcast_n * game_cast_rate(&game, pcast_spell));
                pcast_n++;
            }
            if (!patk_hit && caf_blow(&pl.caf, pcast_chart, pdir, t0, panim_t, cast_len / 2.0f)) {
                patk_hit = 1;
                if (pcast_spell != SF_SPELL_TRANSPORT)
                    game_player_cast_blow(&game, pcast_spell, cast_tx, cast_ty, pdir, 0, &php, pmax_hp);
            }
            /* the state ends once its frame reaches the chart's last + the hold */
            if ((int)panim_t >= cast_len - 1 + pcast_hold) {
                panim = P_ANIM_IDLE;
                panim_t = 0.0f;
            }
        } else if (panim == P_ANIM_ATK && (patk_spin || (patk_begin && patk_chainmode && !patk_sonic_req && game_attack_spin(&game, &pl.caf, pdir)))) {
            /* 0x437910: chart 21 (A frames), then chart 22 over facing 8 (B frames, three turns),
             * then chart 23 (C frames); the frame is the tick count times the swing pace, truncated.
             * Over the turns the Warrior moves 30 units a tick and, every 6th tick, strikes everyone
             * around him. */
            if (patk_begin) {
                patk_begin = 0;
                patk_spin = 1;
                pspin_n = -1;
                pspin_done = 0;
                dir8_world(pdir, &patk_lx, &patk_ly);
                patk_ang = aim_enemy >= 0 && aim_enemy < MAX_ENEMIES ? sf_geom_angle_of_delta(world.enemies[aim_enemy].x - px, world.enemies[aim_enemy].y - py)
                         : game.bolt_aim_set ? sf_geom_angle_of_delta(game.bolt_aim_x - px, game.bolt_aim_y - py)
                                             : sf_geom_facing_angle(pdir); /* the target of the click: the enemy under it, else the ground */
            }
            if (pspin_n < 0 && game.net_mode) pnet_state(&game, 0xd, pdir, patk_ang, aim_enemy, 0, 0, px, py);
            if (pspin_done) {
                patk_spin = 0;
                panim = P_ANIM_IDLE;
                panim_t = 0.0f;
                patk_chart = P_ANIM_ATK;
            } else {
                int A = caf_len(&pl.caf, 21, pdir), B = caf_len(&pl.caf, 22, 8), C = caf_len(&pl.caf, 23, pdir);
                double pace = (double)sf_pstat_step_permille(1, game.power_ticks ? SF_POWER_STEP : game.atk_step) / 1000.0;
                int f = 0;
                if (pspin_n < 0)
                    pspin_n = 0;
                else
                    f = (int)((double)++pspin_n * pace);
                static const int FIRST[8] = { 8, 0, 1, 2, 3, 4, 5, 6 }; /* where each facing starts the turn */
                if (f < A) {
                    pspin_chart = 21;
                    pspin_frame = f;
                    pspin_dir = pdir;
                } else if (f < A + 3 * B) {
                    pspin_chart = 22;
                    pspin_frame = (FIRST[pdir & 7] - A + f) % B;
                    pspin_dir = 8;
                } else {
                    if (f >= A + 3 * B + C) f = A + 3 * B + C - 1;
                    pspin_chart = 23;
                    pspin_frame = f - 3 * B - A;
                    pspin_dir = pdir;
                }
                patk_chart = pspin_chart;
                if (f >= A && f <= A + 3 * B) {
                    int every6 = pspin_n % 6 == 0;
                    if (pspin_n % 8 == 0) { /* the weapon's own sound, or clip 1 bare-handed: every 8 ticks, the blows every 6 */
                        const sf_item *wp = inv.eq[SF_EQUIP_WEAPON];
                        audio_why(&au, "spin swing sound");
                        audio_play_sfx(&au, wp && (wp->subtype == 4 || wp->subtype == 5) ? SF_SFX_SHOT
                                            : sf_sfx_weapon_swing(wp != NULL, wp ? wp->weight : 0), 1.0f);
                    }
                    int32_t sox, soy; /* 0x4140a0, r = 30 */
                    sf_geom_point_from_angle(0, 0, patk_ang, 30, &sox, &soy);
                    const int32_t sfrom[2] = { (int32_t)px_f, (int32_t)py_f };
                    const int32_t sto[2] = { sfrom[0] + sox, sfrom[1] + soy };
                    sf_nav_rect sbodies[MAX_ENEMIES + MAX_NPCS + 4];
                    int snb = game_bodies(&game, 0, 0, 0xff, sbodies, (int)(sizeof sbodies / sizeof *sbodies));
                    int32_t sout[2];
                    sf_nav_move_swept(&world.nav, sfrom, PLAYER_RECT, sto, 0, sbodies, snb, 0, sout);
                    px_f = sout[0];
                    py_f = sout[1];
                    if (every6) {
                        int tg[MAX_ENEMIES];
                        int nt = game_blow_targets(&game, (int32_t)px_f, (int32_t)py_f, pdir, aim_enemy, 2, tg, MAX_ENEMIES);
                        for (int k = 0; k < nt; k++) {
                            enemy_t *e = &world.enemies[tg[k]];
                            double dx = (double)e->x - px_f, dy = (double)e->y - py_f;
                            double d = sqrt(dx * dx + dy * dy);
                            game.blow_chart = 21;
                            game.strike_landed = 0;
                            if (game_strike(&game, e, dx, dy, d)) kills++;
                            if (game.strike_landed) { /* clip 6 for each body that took it (0x437910) */
                                audio_why(&au, "player's blow lands");
                                audio_play_sfx(&au, SF_SFX_BLOW_LANDS, 1.0f);
                            }
                        }
                    }
                }
                panim_t = (float)pspin_frame;
                if (f >= A + 3 * B + C - 1) pspin_done = 1; /* drawn this tick, idle from the next */
            }
        } else if (panim == P_ANIM_ATK) {
            if (patk_begin) {
                patk_begin = 0;
                patk_step = 0;
                patk_lunge = 0;
                patk_n = 0;
                patk_first = 1;
                patk_last = -1;
                patk_flag = 0;
                patk_done = 0;
                patk_chain = 0;
                patk_c2 = -1;
                game.blow_staff = 0;
                patk_sonic = patk_sonic_req;
                patk_sonic_req = 0;
                patk_bow = 0;
                dir8_world(pdir, &patk_lx, &patk_ly);
                patk_ang = aim_enemy >= 0 && aim_enemy < MAX_ENEMIES ? sf_geom_angle_of_delta(world.enemies[aim_enemy].x - px, world.enemies[aim_enemy].y - py)
                         : game.bolt_aim_set ? sf_geom_angle_of_delta(game.bolt_aim_x - px, game.bolt_aim_y - py)
                                             : sf_geom_facing_angle(pdir); /* the target of the click: the enemy under it, else the ground */
                const sf_item *wp = inv.eq[SF_EQUIP_WEAPON];
                int sub = wp ? wp->subtype : -1;
                if (patk_sonic) { /* 0x43e5e0: charts 15+16 (type 3), 19+20 (type 1), else 5+6; effect 21025 on the player at once */
                    patk_kind = AK_SWING;
                    patk_c1 = sub == 3 ? 15 : sub == 1 ? 19 : 5;
                    patk_c2 = patk_c1 + 1;
                    if (caf_len(&pl.caf, patk_c1, pdir) <= 1) { patk_c1 = 5; patk_c2 = 6; }
                    game.px = px;
                    game.py = py;
                    game_fx_at(&game, 21025, px, py);
                } else if (game_wield_bowgun(&game)) { /* state 0x14: chart 10; the Hunter's special (0x15) is rolled first */
                    patk_kind = AK_BOLT;
                    patk_c1 = caf_len(&pl.caf, 10, pdir) > 1 ? 10 : P_ANIM_ATK;
                    if (game_volley_roll(&game)) {
                        patk_vol_n = game_volley_collect(&game, patk_vol_ids);
                        if (patk_vol_n > 0) {
                            patk_kind = AK_VOLLEY;
                            ins.hold_flag = patk_hold_prev; /* 0x437fe0 returns after 0x438a90 before it sets +0x1620 */
                        }
                    }
                } else if (sub == 4) { /* state 0x13 (0x439130): the bowgun's function again, chart 10, nothing flies */
                    patk_kind = AK_BOLT;
                    patk_bow = 1;
                    patk_c1 = caf_len(&pl.caf, 10, pdir) > 1 ? 10 : P_ANIM_ATK;
                    game_bow_roll(&game);
                } else if (patk_chainmode && game_attack_lunges(&game)) { /* states 0xb, 0xc: one chart, the three blows chain */
                    patk_kind = AK_WARRIOR;
                    patk_c1 = game_attack_chart(&game, 0);
                    if (caf_len(&pl.caf, patk_c1, pdir) <= 1) patk_c1 = P_ANIM_ATK;
                } else if (sub == 0 || sub == 4 || sub == 1 || sub == 3) { /* states 8, 9, 10: charts 5+6, 15+16, 19+20 */
                    patk_kind = AK_SWING;
                    patk_c1 = sub == 3 ? 15 : sub == 1 ? 19 : 5;
                    patk_c2 = patk_c1 + 1;
                    if (caf_len(&pl.caf, patk_c1, pdir) <= 1) { patk_c1 = 5; patk_c2 = 6; }
                } else { /* state 7: the bare hand, or any other kind (a staff or rod hits with effects of its own) */
                    patk_kind = AK_UNARMED;
                    patk_c1 = 5;
                    patk_c2 = 6;
                    game.blow_staff = sub == 8 || sub == 9;
                }
                if (game.net_mode) /* 0x452bc0: the state begun */
                    pnet_state(&game, patk_sonic ? 0x16 + SF_SPELL_SONIC_BLADE : patk_kind == AK_VOLLEY ? 0x15 : patk_bow ? 0x13
                                      : patk_kind == AK_BOLT ? 0x14 : patk_kind == AK_WARRIOR ? (sub == 3 ? 0xc : 0xb)
                                      : patk_kind == AK_UNARMED ? 7 : sub == 3 ? 9 : sub == 1 ? 0xa : 8,
                               pdir, patk_ang, aim_enemy, cast_tx, cast_ty, px, py);
            }
            if (patk_chain) { /* the next blow of the Warrior's chain begins (the state's first tick, n = 0) */
                patk_chain = 0;
                patk_step++;
                patk_c1 = game_attack_chart(&game, patk_step);
                patk_n = 0;
                patk_first = 1;
                patk_last = -1;
                patk_flag = 0;
                patk_lunge = 0;
                patk_hit = 0;
                if (game.net_mode)
                    pnet_state(&game, (patk_c1 >= 15 ? 0xc : 0xb) + 3 * patk_step, pdir, patk_ang, aim_enemy, 0, 0, (int32_t)px_f, (int32_t)py_f);
            }
            const int warrior = patk_kind == AK_WARRIOR;
            const double rate = (double)sf_pstat_step_permille(warrior ? 3 : patk_kind == AK_VOLLEY ? 4 : patk_kind == AK_BOLT ? 5 : 1,
                                                               game.power_ticks ? SF_POWER_STEP : game.atk_step) / 1000.0;
            /* The frame of this tick: ftol(n * rate). The Warrior's first blow and the swing states
             * count first and multiply the new n; the other states multiply the old n and count after;
             * the first tick of a state enters at frame 0 (the Warrior's second and third blows run the
             * multiply on it too, with n = 0). */
            int f;
            if (warrior && patk_step > 0) {
                f = (int)((double)patk_n * rate);
                patk_n++;
            } else if (patk_first) {
                patk_n = 0;
                f = 0;
            } else if (patk_kind == AK_SWING || warrior) {
                patk_n++;
                f = (int)((double)patk_n * rate);
            } else {
                f = (int)((double)patk_n * rate);
                patk_n++;
            }
            patk_first = 0;
            const int len1 = caf_len(&pl.caf, patk_c1, pdir);
            int blow = 0;
            if (f < len1 && f != patk_last && pl.caf.anims && patk_c1 < pl.caf.nanims) {
                const sf_caf_chart *ch = &pl.caf.anims[patk_c1].charts[pdir];
                if (ch->nlayers > 0)
                    for (int i = patk_last + 1; i <= f && i < ch->layers[0].ncells; i++)
                        if (i >= 0 && (ch->layers[0].cells[i].status & SF_CELL_EVENT)) blow = 1;
            }
            if (warrior) { /* this blow's step forward, 0, 10, 20 .. 60 units, until the flag frame (+0x584) */
                if (blow) patk_flag = 1;
                if (!patk_flag && patk_lunge <= 60) {
                    /* 0x4140a0 from the aim angle: each offset cut toward zero (up the screen is minus y) */
                    int32_t lox, loy;
                    sf_geom_point_from_angle(0, 0, patk_ang, patk_lunge, &lox, &loy);
                    /* 0x414990 with mask 0xff: the swept move stops at a wall or at any other body (an enemy in reach) */
                    const int32_t lfrom[2] = { (int32_t)px_f, (int32_t)py_f };
                    const int32_t lto[2] = { lfrom[0] + lox, lfrom[1] + loy };
                    sf_nav_rect lbodies[MAX_ENEMIES + MAX_NPCS + 4];
                    int lnb = game_bodies(&game, 0, 0, 0xff, lbodies, (int)(sizeof lbodies / sizeof *lbodies));
                    int32_t lout[2];
                    sf_nav_move_swept(&world.nav, lfrom, PLAYER_RECT, lto, 0, lbodies, lnb, 0, lout);
                    px_f = lout[0];
                    py_f = lout[1];
                    patk_lunge += 10;
                }
            }
            if (blow && patk_sonic) { /* 0x43e5e0: the blade (object 10015) and clip 0x9a; no grunt, no blow on the bodies */
                patk_hit = 1;
                game.px = px;
                game.py = py;
                game_player_cast_blow(&game, SF_SPELL_SONIC_BLADE, cast_tx, cast_ty, pdir, 0, &php, pmax_hp);
            } else if (blow) {
                patk_hit = 1;
                if (patk_kind == AK_BOLT || patk_kind == AK_VOLLEY) { /* no grunt: the bolt (or the volley) alone */
                    game.blow_chart = -1;
                    if (patk_bow)
                        game_fire_bow(&game);
                    else if (patk_kind == AK_BOLT || game_fire_volley(&game, pdir, patk_vol_ids, patk_vol_n) == 0)
                        game_fire_bolt(&game, aim_enemy, pdir);
                } else {
                    if (patk_kind != AK_UNARMED) { /* the grunt (the bare hand's blow has none) */
                        audio_why(&au, "grunt on the blow frame");
                        audio_play_sfx(&au, sf_sfx_blow_grunt(game.sex == 1, patk_step), 1.0f);
                    }
                    /* One target (the clicked one when it is still in reach, else the nearest in the
                     * facing arc); the Warrior's chain strikes everyone in five octants, its first blow
                     * only when there is one target to begin with (0x435e60, 0x4364e0, 0x436c20,
                     * 0x4372b0, 0x439140). */
                    int tg[MAX_ENEMIES], nt = 0;
                    int32_t bx = (int32_t)px_f, by = (int32_t)py_f;
                    if (warrior) {
                        if (patk_step > 0 || game_blow_targets(&game, bx, by, pdir, aim_enemy, 0, tg, 1) > 0)
                            nt = game_blow_targets(&game, bx, by, pdir, aim_enemy, 1, tg, MAX_ENEMIES);
                    } else {
                        nt = game_blow_targets(&game, bx, by, pdir, aim_enemy, 0, tg, 1);
                    }
                    for (int k = 0; k < nt; k++) {
                        enemy_t *e = &world.enemies[tg[k]];
                        double dx = (double)e->x - px_f, dy = (double)e->y - py_f;
                        double d = sqrt(dx * dx + dy * dy);
                        game.blow_chart = patk_c1;
                        game.strike_landed = 0;
                        if (game_strike(&game, e, dx, dy, d)) kills++;
                        if (game.strike_landed) { /* clip 6 for every body the blow lands on (0x435e60) */
                            audio_why(&au, "player's blow lands");
                            audio_play_sfx(&au, SF_SFX_BLOW_LANDS, 1.0f);
                        }
                    }
                }
            }
            /* the weapon's own sound: when the counter reads 6 (5 in the bare hand's state) */
            if (patk_n == (patk_kind == AK_UNARMED ? 5 : 6)) {
                const sf_item *wp = inv.eq[SF_EQUIP_WEAPON];
                audio_why(&au, "weapon swing");
                audio_play_sfx(&au, patk_kind == AK_BOLT || patk_kind == AK_VOLLEY ? SF_SFX_SHOT
                                    : sf_sfx_weapon_swing(wp != NULL, wp ? wp->weight : 0), 1.0f);
            }
            /* the frame drawn: the first chart, then the second after it, held on the last frame */
            int dchart = patk_c1, dlen = len1, df = f;
            if (patk_c2 >= 0 && f >= len1) {
                df = f - len1;
                dchart = patk_c2;
                dlen = caf_len(&pl.caf, patk_c2, pdir);
            }
            if (df >= dlen) df = dlen - 1;
            patk_last = f;
            patk_chart = dchart;
            panim_t = (float)df;
            if (df == dlen - 1 && (patk_c2 < 0 || dchart == patk_c2)) { /* drawn this tick; the state ends */
                int next = warrior ? game_attack_chart(&game, patk_step + 1) : -1;
                if (next >= 0 && caf_len(&pl.caf, next, pdir) > 1)
                    patk_chain = 1;
                else
                    patk_done = 1;
            }
        } else if (sx_in != 0 || sy_in != 0) {
            path_n = path_i = 0;
            talk_npc_idx = -1; talk_partner = 0;
            use_obj_idx = -1;
            double wdx = sy_in * 150.0 + sx_in * 100.0;
            double wdy = sy_in * 150.0 - sx_in * 100.0;
            double step = player_stride(&game, running, pw_walk); /* one 33 ms tick */
            game.px = px;
            game.py = py;
            player_step_free(&game, &px_f, &py_f, px_f + wdx, py_f + wdy, step, &pdir);
            player_walk_anim(&game, &au, &panim, &panim_t, &pwalk_k, running ? P_ANIM_RUN : P_ANIM_WALK, running, pw_walk);
        } else if (path_i < path_n) {
            /* a chase of an NPC, a scenery object or a ground item (walker mode 1, 0x454310 case 1): each tick the
             * box gap to the target is read first, at most the range 150 (+0x3f0) the walk ends without a step and the
             * target's check runs (0x449240 with 1: the talk, the use, the pick-up); above it one rand() % 100 is
             * rolled against the chance 0 (never a jitter) and the walker steps. The first tick of the chase walks,
             * whatever the run toggle says: the click handler asks only the run key (0x449240, cfg +0x5c), the held
             * button's handler takes the toggle from the second tick on. */
            int chase_gap = -1;
            if (!OSF_OPT(path_assist)) {
                int32_t cx = (int32_t)llround(px_f), cy = (int32_t)llround(py_f);
                if (talk_npc_idx >= 0 && talk_npc_idx < MAX_NPCS) {
                    const npc_t *tn = &world.npcs[talk_npc_idx];
                    chase_gap = sf_ai_gap(cx, cy, PLAYER_RECT, tn->x, tn->y, tn->rect);
                } else if (use_obj_idx >= 0 && use_obj_idx < MAX_SOBJS) {
                    const sobj_t *to = &world.sobjs[use_obj_idx];
                    chase_gap = sf_ai_gap(cx, cy, PLAYER_RECT, to->x, to->y, to->rect);
                } else if (pickup_drop_idx >= 0 && pickup_drop_idx < MAX_DROPS && world.drops[pickup_drop_idx].active) {
                    const drop_t *td = &world.drops[pickup_drop_idx];
                    chase_gap = sf_ai_gap(cx, cy, PLAYER_RECT, td->x, td->y, DROP_RECT);
                } else if (chase_enemy >= 0 && world.enemies[chase_enemy].active &&
                           world.enemies[chase_enemy].state != ST_DEAD) {
                    /* the walker's goal is the enemy's spot of this tick (0x454310 case 1), the walker not restarted */
                    const enemy_t *te = &world.enemies[chase_enemy];
                    chase_gap = sf_ai_gap(cx, cy, PLAYER_RECT, te->x, te->y, te->rect);
                    if (path_n == 1 && pw_idx == path_i) {
                        pw_gx = path[0].x = te->x;
                        pw_gy = path[0].y = te->y;
                    }
                }
            }
            if (chase_gap >= 0) {
                if (chase_gap <= PLAYER_CHASE_RANGE) {
                    path_n = path_i = 0;
                    pw_idx = -1;
                    chase_end = 1;
                    chase_walk = 0;
                } else {
                    (void)sf_rng_next(&sf_crt); /* 0x454412: rand() % 100 < 0 */
                }
            }
          if (chase_end) {
            /* arrived: no step this tick */
          } else {
            if (chase_walk && in_s.b[IN_LEFT].held > 1) chase_walk = 0;
            const int run_now = chase_walk ? keys_held(KA_RUN_HOLD) : running;
            double step = player_stride(&game, run_now, pw_walk); /* one 33 ms tick */
            /* click-to-move is the engine's walker (0x454930, mode 0) toward each waypoint of
             * the path: the body's box over the exact walls and the other bodies */
            if (pw_idx != path_i || pw_gx != path[path_i].x || pw_gy != path[path_i].y) {
                sf_walk_start(&pwalk, px, py);
                pw_idx = path_i;
                pw_gx = path[path_i].x;
                pw_gy = path[path_i].y;
                pw_stuck = 0;
            }
            game.px = px;
            game.py = py;
            /* the engine's step is truncated every tick (ftol); the carried remainder is for the fixed-stride walk only */
            pwalk.smooth = OSF_OPT(fixed_walk);
            const double keep_x = px_f, keep_y = py_f;
            const int keep_dir = pdir;
            int rc = player_walk_step(&game, &pwalk, &px_f, &py_f, pw_gx, pw_gy, step, &pdir);
            if (pwalk.ended && !OSF_OPT(path_assist)) {
                /* 0x435371: the player takes the walker's step only when it returns 1; any other answer (arrived,
                 * passed the goal, walled in, a wall-follow that ends) leaves him where he was and ends the walk.
                 * The run state (0x435530, `running`) copies the position after the call whatever the answer
                 * (0x435759 is reached from both branches), so the step that crossed the goal stands and the walk ends. */
                if (!running) {
                    px_f = keep_x;
                    py_f = keep_y;
                }
                pdir = keep_dir; /* walking or running, the facing of the last step (seen: a wall-follow ending keeps facing 5, 1) */
                path_n = path_i = 0;
                pw_idx = -1;
            } else if (rc > 0 && !OSF_OPT(path_assist)) {
                pw_repath = 0; /* on the goal exactly: the walk ends on the next tick, when the walker finds nothing left to go */
            } else if (rc > 0) {
                path_i++;
                pw_repath = 0;
            } else if (rc < 0 && ++pw_stuck > 20) {
                /* walled in by a body or a corner the path did not see: aim the path again from
                 * here once, then give up (the click is dropped, as the engine's walker would) */
                int32_t fx = path[path_n - 1].x, fy = path[path_n - 1].y;
                path_n = path_i = 0;
                pw_idx = -1;
                if (!pw_repath) {
                    pw_repath = 1;
                    path_n = player_path(&world.nav, (int32_t)llround(px_f), (int32_t)llround(py_f), fx, fy,
                                         path, MAX_PATH);
                }
            } else if (rc == 0) {
                pw_stuck = 0;
            }
            if (chase_gap >= 0 && pwalk.ended && !OSF_OPT(path_assist)) chase_end = 1; /* any answer but 1 runs the target's check */
            player_walk_anim(&game, &au, &panim, &panim_t, &pwalk_k, run_now ? P_ANIM_RUN : P_ANIM_WALK, run_now, pw_walk);
          }
        } else {
            if (panim != P_ANIM_IDLE) { panim = P_ANIM_IDLE; panim_t = 0.0f; }
            if (dlg.open && 9 < pl.caf.nanims) panim_t = 0.0f; /* the message box's pose holds the counter (0x434ef0) */
            panim_t += OSF_OPT(fixed_walk) ? PLAYER_IDLE_FRAMES : 1.0f; /* the counter +0x308, a frame a tick (0x434ef0) */
        }
        if (hold_req && wtick && !dead && !P_BUSY(panim) && panim != P_ANIM_CAST && panim != P_ANIM_DIE) {
            aim_enemy = hold_en;
            pdir = hold_dir;
            PL_ATK_BEGIN(); /* the bow's request (0x4488c0) is taken the tick the last blow's state is over */
        }
        if (wtick) test_walked += hypot(px_f - ipx0, py_f - ipy0);
        px = (int32_t)llround(px_f);
        py = (int32_t)llround(py_f);

        if (pickup_drop_idx >= 0 && pickup_drop_idx < MAX_DROPS) {
            drop_t *td = &world.drops[pickup_drop_idx];
            if (!td->active) {
                pickup_drop_idx = -1;
            } else {
                if (click_in_reach(px_f, py_f, td->x, td->y, DROP_RECT) && (OSF_OPT(path_assist) || chase_end)) {
                    game_pickup(&game, td, &au);
                    pickup_drop_idx = -1;
                    path_n = path_i = 0;
                } else if (chase_end && !OSF_OPT(path_assist)) {
                    pickup_drop_idx = -1;
                }
            }
        }

        if (wtick && !dead && OSF_X(auto_gold)) game_auto_gold(&game, px, py, &au);

        /* The chase of an enemy ended (0x449240 with 1, kind 2): the blow at it, in reach or not (0x4497f3) */
        if (chase_end && chase_enemy >= 0) {
            const enemy_t *te = &world.enemies[chase_enemy];
            aim_enemy = chase_enemy;
            if (te->x != px || te->y != py) pdir = sf_world_dir8(te->x - px, te->y - py);
            PL_ATK_BEGIN();
        }

        /* Walking up to an NPC: talk once in reach. NPCs often stand on blocked
         * cells (behind counters), so accept a wider reach when the path ends. */
        if (talk_npc_idx >= 0 && talk_npc_idx < MAX_NPCS) {
            const npc_t *tn = &world.npcs[talk_npc_idx];
            double dx = (double)tn->x - px_f, dy = (double)tn->y - py_f;
            double d2 = dx * dx + dy * dy;
            int arrived = path_i >= path_n;
            if ((click_in_reach(px_f, py_f, tn->x, tn->y, tn->rect) && (OSF_OPT(path_assist) || chase_end)) ||
                (OSF_OPT(path_assist) && arrived && d2 <= TALK_RANGE_BLOCKED * TALK_RANGE_BLOCKED)) {
                if (game_check_npc(&game, talk_npc_idx)) {
                    if (tn->x != px || tn->y != py)
                        pdir = sf_world_dir8(tn->x - px, tn->y - py);
                }
                path_n = path_i = 0;
                talk_npc_idx = -1;
                use_obj_idx = -1;
            } else if (arrived) {
                talk_npc_idx = -1;
                use_obj_idx = -1;
            }
        }

        /* Walking up to the companion after TAB + click on it: its status in reach.
         * It moves, so the path is aimed again at where it stands now. */
        if (talk_partner) {
            if (click_in_reach(px_f, py_f, game.partner.x, game.partner.y, PLAYER_RECT)) {
                partner_show_status(&game); /* 0x448b50 type 5 plays no sound */
                path_n = path_i = 0;
                talk_partner = 0;
            } else if (path_i >= path_n || !game.partner.active || game.partner.hp <= 0) {
                talk_partner = 0;
            }
        }

        /* Walking up to a chest or lever: same reach rules, objects are solid. */
        if (use_obj_idx >= 0 && use_obj_idx < MAX_SOBJS) {
            const sobj_t *to = &world.sobjs[use_obj_idx];
            double d2 = obj_rect_dist2(px_f, py_f, to);
            int arrived = path_i >= path_n;
            if ((click_in_reach(px_f, py_f, to->x, to->y, to->rect) && (OSF_OPT(path_assist) || chase_end)) ||
                (OSF_OPT(path_assist) && arrived && d2 <= TALK_RANGE_BLOCKED * TALK_RANGE_BLOCKED)) {
                if (!OSF_OPT(fixed_walk) && (panim == P_ANIM_WALK || panim == P_ANIM_RUN)) pidle_from = pwalk_k;
                if (game_check_obj(&game, use_obj_idx)) {
                    if (to->x != px || to->y != py)
                        pdir = sf_world_dir8(to->x - px, to->y - py);
                }
                path_n = path_i = 0;
                use_obj_idx = -1;
            } else if (arrived) {
                use_obj_idx = -1;
            }
        }

        int pchart = panim == P_ANIM_ATK ? patk_chart : panim == P_ANIM_CAST ? pcast_chart : panim;
        if (panim == P_ANIM_IDLE || panim == P_ANIM_WALK || panim == P_ANIM_RUN) {
            /* a two-handed (subtype 1) or bow (subtype 3) weapon has its own stance charts: idle 24 / 25,
             * walk 26, run 27 / 28 (0x434ef0, 0x4351f0, 0x435530; the weapon's kind, 0x4663a0) */
            const sf_item *sw = inv.eq[SF_EQUIP_WEAPON];
            int k = sw && sw->subtype == 1 ? 1 : sw && sw->subtype == 3 ? 2 : 0;
            int c = k == 0 ? panim : panim == P_ANIM_IDLE ? 23 + k : panim == P_ANIM_WALK ? 26 : 26 + k;
            if (c < pl.caf.nanims) pchart = c;
        }
        /* While a script message box waits (the pending flag +0x410, set by 0x4530c0 and cleared when
         * the box is answered), the idle state draws chart 9 frame 0 and holds its counter at 0
         * (0x434ef0). */
        int pidle_msg = panim == P_ANIM_IDLE && dlg.open && 9 < pl.caf.nanims;
        if (pidle_msg) pchart = 9;
        /* the fall has one chart for every facing (the ninth) */
        int pdraw_dir = panim == P_ANIM_DIE ? 8 : panim == P_ANIM_ATK && patk_spin ? pspin_dir : pdir;
        int plen = caf_len(&pl.caf, pchart, pdraw_dir);
        /* Every state of the engine draws the body at (x + 10 i, y - 10 i), i = +1 on an odd hit
         * counter (+0x1588, 4 for four ticks after a hit tail ran), -1 otherwise: so it stands
         * 10 units left and 10 down of its spot and shakes only after a hit, not in the blows
         * (0x4351f0, 0x435870, 0x435b60, 0x4364e0 .. 0x439140 all read the one counter; nothing
         * else writes it). */
        /* the idle state draws its counter, then counts (0x434ef0): the picture is the count before this tick's */
        const float pidle_step = panim == P_ANIM_IDLE ? (OSF_OPT(fixed_walk) ? PLAYER_IDLE_FRAMES : 1.0f) : 0.0f;
        int pframe = pidle_msg || panim_t < pidle_step ? 0 : ((int)(panim_t - pidle_step)) % plen;
        if (panim == P_ANIM_CAST && (int)panim_t >= plen) { /* past the chart: the next one's first frame */
            int next = pcast_chart + 1 < pl.caf.nanims && pl.caf.anims[pcast_chart + 1].charts[pdir].frames > 0
                           ? pcast_chart + 1 : pcast_chart;
            pframe = next == pcast_chart ? plen - 1 : 0;
            pchart = next;
        }
        if (phurt_show >= 0 && !dead) { /* a stagger's tick, its last one included (the state is 0 by then) */
            pchart = P_ANIM_HURT;
            pframe = phurt_show;
            pdraw_dir = phurt_show_dir;
        }

        /* Scripts: zones the player walked into, then any scenario change they
         * (or a talk) asked for. Destinations the game does not ship are ignored. */
        game.px = px;
        game.py = py;
        game_player_stats(&game, NULL); /* gear may have changed */
        if (game.eff[SF_PS_HP_MAX] > 0) pmax_hp = game.eff[SF_PS_HP_MAX];
        if (php > pmax_hp) php = pmax_hp;
        if (game.level_up) { /* a new level refills HP */
            game.level_up = 0;
            php = pmax_hp;
            game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX];
            /* 0x412fb0: the forced switch to Warrior at level 5 plays clip 0x40 first, every
             * level-up ends with clip 0x3f */
            if (game.level_up_class) { au.why = "class change"; audio_play_sfx(&au, 0x40, 1.0f); }
            game.level_up_class = 0;
            au.why = "level up";
            audio_play_sfx(&au, 0x3f, 1.0f);
        }
        if (game.heal_pending) {
            game.heal_pending = 0;
            php = pmax_hp;
        }
        if (game.warp_pending) {
            char to_id[16], ddir[1536], dmct[2048];
            int32_t to_spawn = game.warp_spawn;
            int to_spot = game.warp_at;
            game.warp_pending = 0;
            game.warp_at = 0;
            snprintf(to_id, sizeof to_id, "%08d", (int)(game.warp_scen < 0 ? 0 : game.warp_scen));
            snprintf(ddir, sizeof ddir, "%s/Scenario/%s", gamedir, to_id);
            int net_from_map = (int)strtol(world.scenario_id, NULL, 10);
            if (use_title && sdl_ready && !crop_mode) loading_present(ren, tex, fb, gamedir);
            int nbgm = au.bgm_index;
            if (game.warp_scen >= 0 && game.warp_scen <= 99999999 &&
                sf_path_ci(dmct, sizeof dmct, ddir, "Scenario.Mct") &&
                game_load_world(&game, gamedir, to_id, to_spawn, &px, &py, &pdir, &nbgm) == 0) {
                if (to_spot) { /* a spot, not an entry: Transport's way back */
                    int jx, jy;
                    sf_nav_world_to_cell(&world.nav, game.warp_x, game.warp_y, &jx, &jy);
                    if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy))
                        sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
                    game.px = px;
                    game.py = py;
                }
                px_f = (double)px; py_f = (double)py;
                if (pnet.io) /* 0x41c9a0: info 0xe (or the hard position on the same map), the barrier is waited for */
                    pnet_map_changed(&pnet, net_from_map, (int)game.warp_scen, (int)to_spawn, 0, to_spot,
                                     to_spot ? (int32_t)game.warp_x : 0, to_spot ? (int32_t)game.warp_y : 0, 0, -1, px, py, pdir);
                for (int k = 0; k < NUM_SCENARIOS; k++)
                    if (ci_eq(to_id, SCENARIO_LIST[k])) scen_idx = k;
                path_n = path_i = 0;
                /* the new map's player starts idle (state 1, warrior_road: a Warrior blow's lunge stops at the warp) */
                walk_chase = 0; chase_walk = 0; chase_enemy = -1;
                if (!dead) { panim = P_ANIM_IDLE; panim_t = 0.0f; patk_done = 0; }
                pickup_drop_idx = -1;
                talk_npc_idx = -1; talk_partner = 0;
                use_obj_idx = -1;
                warp_rest = !load_tick; /* the respawn too: 0x435b60 asks with +0x43c = 1 as a gate does */
                /* 0x426200: the player stands (+0x314 = 1, counter +0x308 = 0), not busy (+0x2dc = 0), nothing pending
                 * (+0x318 = 0): a blow or a cast under way when the warp came is cut (warrior_road, a chain into a gate) */
                if (!dead) {
                    panim = P_ANIM_IDLE;
                    panim_t = 0.0f;
                    patk_hit = 0;
                    patk_done = patk_chain = 0;
                    patk_chart = P_ANIM_ATK;
                    patk_spin = 0;
                    hold_req = 0;
                }
                audio_load_bgm(&au, gamedir, nbgm); /* restarts, as on every scenario load */
                cam_snap_px(&cam, px_f, py_f,
                            world.map.gnd.w * world.map.gnd.chip_w,
                            world.map.gnd.h * world.map.gnd.chip_h);
            }
        }

        /* The original has no regeneration of its own: HP and MP only come back from
         * worn gear's Life/Mental Recovery and the two carried charms, in game_missiles_tick. */
        if (test_regen && wtick && ++test_regen_t >= 30) { /* about a second of ticks */
            test_regen_t = 0;
            fprintf(stderr, "regen t=%ds hp %d/%d mp %d/%d\n", ++test_regen_n, php, pmax_hp,
                    (int)game.eff[SF_PS_MP], (int)game.eff[SF_PS_MP_MAX]);
        }

        const float wdt = wtick ? SF_TICK_S : 0.0f; /* what the fallback enemies below count in */
        if (wtick) {
            for (int i = 0; i < MAX_SOBJS; i++)
                if (world.sobjs[i].active && world.sobjs[i].is_anim && world.sobjs[i].shown)
                    world.sobjs[i].anim_t += 1.0f; /* the scenery's frame counter: one a tick while it is shown (0x45ddd0) */
        }

        /* The enemies, missiles, spells and companion: one tick, never caught up. The world goes on while
         * the player lies fallen (0x41e4f0 runs the world tick whatever his state; the fall only waits
         * for a click): he is no target (enemies see nobody, shots pass through him) and keeps HP 0. */
        int ai_ticks = wtick;
        game.player_down = dead;
        if (dead) php = 0;

        /* only the cast states 0x16..0x24 (spells 0..14) always stagger (0x4444xx); Sonic Blade and the
         * spells from Mud Javelin up (0x25..0x2b) roll the ordinary chance */
        game.hurt_mode = panim == P_ANIM_CAST && pcast_spell >= 0 && pcast_spell <= 14 ? SF_FLINCH_ALWAYS
                         : panim == P_ANIM_ATK && patk_step <= 1 && patk_kind == AK_WARRIOR &&
                                   !game_has_bowgun(&game) ? SF_FLINCH_ARMOR
                         : SF_FLINCH_NORMAL;
        inv.sel_spell = sel_spell; /* the shields' price reads it (game_shield_cost) */
        for (int t = 0; t < ai_ticks; t++) {
            game_power_tick(&game, &au);
            inv.tick++;
            belt_press_tick(&inv);
            inv_window_tick(&inv);
            if (keys_held(KA_MINE) && !menu_open && !dlg.open && !dead && !pnet.chat_open) { /* the engine reads the key's state every tick */
                game.px = px;
                game.py = py;
                game_lay_mine(&game);
            }
            /* One engine tick (0x4274f0): the objects in the order of their numbers (the player's
             * own upkeep, the enemies, the companion, then the options and missiles), then the
             * effect list newest first, then the script (below, once the frame's ticks are done). */
            game_tick_begin(&game);
            if (dead && !game.death_begun) {
                game_death_begin(&game, &au);
                /* that first state tick also draws frame 0 and moves the counter (0x435b60: counter 1 at the end of
                 * the tick of the drop; difftest death / female_death) */
                pdie_t = 1;
                pdie_draw = 0;
            }
            /* the people (12000000 + id) come before the enemies (14000000 + id) in the objects pass (0x4298c0 keeps the list
             * sorted by number); in every shipped map their ids are in file order, so their slots are */
            if (wtick) game_npcs_early(&game);
            /* the objects pass visits the enemies in the order of their numbers, 14000000 + the Scenario.Mct record's id (not the
             * file order: 01000002 lists its nests' ids 30000.. first, and the original ticks enemies 0..35 before them, read from
             * the draws of its wander goals); the holes (bodiless, placed in the last slots) stand among them by their ids */
            int eorder[MAX_ENEMIES];
            world_enemy_order(&world, eorder); /* random bats (-1) keep their slot order after the file's */
            for (int oi = 0; oi < MAX_ENEMIES; oi++) {
                enemy_t *e = &world.enemies[eorder[oi]];
                if (!e->active) continue;
                const char_assets *ca = e->hole ? NULL : &world.enemy_cache[e->asset_idx];
                if (e->brain && e->state != ST_DEAD) {
                    int eh = enemy_tick(&game, e, ca ? &ca->caf : NULL, px, py, &au); /* a fallen player is no target: enemy_pick */
                    test_enemy_ticks++;
                    if (!dead && eh > 0 && game_player_damage(&game, &php, pmax_hp, eh, &au)) dead = 1;
                } else if (e->hole) {
                    /* a bodiless enemy without a list: only its dying tick (the loot, then the scenario is told) runs */
                    if (e->state == ST_DEAD && e->death_t >= 0) game_corpse_tick(&game, e, NULL);
                } else if (e->state == ST_DEAD && e->has_es) {
                    /* the corpse plays out on the engine's 33 ms ticks, then the scenario is told */
                    if (e->death_t < 0 || game_corpse_tick(&game, e, &ca->caf)) e->active = 0;
                }
                e->shake_draw = e->shake; /* this tick's state drew with it, then it runs down (0x459279) */
                if (e->shake) e->shake--;
            }
            game.px = px;
            game.py = py;
            partner_tick(&game, px, py, &kills, &au);
            for (int i = 0; i < MAX_DROPS; i++) { /* the bounce of a dropped item, one step a tick: the items (40000000 up) come
                                                     * after the enemies in the objects pass, so a kill's spoils move on that tick */
                drop_t *dr = &world.drops[i];
                if (!dr->active || !dr->item) continue;
                dr->halo++;
                if (sf_drop_fall_step(&dr->fall))
                    audio_play_sfx_at(&au, sf_drop_land_clip(dr->item->cat, dr->item->id), 0.7f, px, py,
                                      dr->x, dr->y, 0);
            }
            int hurt = game_tick_objects(&game, px, py, &kills, &au);
            game_tick_effects(&game);
            game_lvmsg_tick(&game);
            if (!dead && hurt > 0 && game_player_damage(&game, &php, pmax_hp, hurt, &au)) dead = 1;
        }

        for (int i = 0; i < MAX_ENEMIES; i++) {
            enemy_t *e = &world.enemies[i];
            if (!e->active) continue;
            if (e->hole) { /* bodiless: its list only waits; once dead it is gone */
                if (e->state == ST_DEAD) e->active = 0;
                continue;
            }
            const char_assets *ca = &world.enemy_cache[e->asset_idx];
            if (e->brain && e->state != ST_DEAD) continue; /* ticked with the objects above */
            if (e->cooldown > 0.0f) e->cooldown -= wdt;
            double dx = px_f - e->x, dy = py_f - e->y;
            double dist = sqrt(dx * dx + dy * dy);

            if (e->state == ST_DEAD && e->has_es) {
                /* the corpse is ticked with the objects above */
            } else if (e->state == ST_DEAD) {
                e->anim_t += 20.0f * wdt;
                e->state_timer -= wdt;
                if (e->state_timer <= 0.0f) {
                    if (e->has_es) {
                        e->active = 0; /* scenario enemies stay dead until the scenario reloads */
                    } else if (world.has_mct) {
                        game_enemy_state(&game, e, 0);
                        e->x = e->home_x; e->y = e->home_y;
                        e->hp = e->max_hp;
                        e->state = ST_IDLE;
                        e->anim = E_ANIM_IDLE;
                        e->anim_t = 0.0f;
                    } else {
                        spawn_random_bat(&world.nav, e, px, py);
                    }
                }
            } else if (e->state == ST_HIT) {
                e->anim_t += 22.0f * wdt;
                if ((int)e->anim_t >= caf_len(&ca->caf, E_ANIM_HIT, e->dir)) {
                    e->state = ST_IDLE;
                    e->anim = E_ANIM_IDLE;
                    e->anim_t = 0.0f;
                }
            } else if (e->state == ST_ATK) {
                e->anim_t += 22.0f * wdt;
                if (!e->hit_done && e->anim_t >= 12.0f) {
                    e->hit_done = 1;
                    if (dist <= 200.0) {
                        int edmg = game_enemy_hits(&game, e, 0);
                        audio_play_sfx_at(&au, 0x15, 0.7f, px, py, e->x, e->y, 0);
                        if (!dead && edmg > 0 && game_player_damage(&game, &php, pmax_hp, edmg, &au)) dead = 1;
                    }
                }
                if ((int)e->anim_t >= caf_len(&ca->caf, E_ANIM_ATK, e->dir)) {
                    e->state = ST_IDLE;
                    e->anim = E_ANIM_IDLE;
                    e->anim_t = 0.0f;
                }
            } else if (dist <= 170.0 && e->cooldown <= 0.0f) {
                e->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
                e->state = ST_ATK;
                e->anim = E_ANIM_ATK;
                e->anim_t = 0.0f;
                e->hit_done = 0;
                e->cooldown = 1.2f;
            } else if (dist <= 800.0 && dist > 150.0) {
                e->state = ST_MOVE;
                e->anim = E_ANIM_WALK;
                e->anim_t += 20.0f * wdt;
                double ex_f = (double)e->x, ey_f = (double)e->y;
                step_toward(&world.nav, &ex_f, &ey_f, px_f, py_f, 260.0 * wdt, &e->dir);
                e->x = (int32_t)llround(ex_f);
                e->y = (int32_t)llround(ey_f);
            } else {
                e->state = ST_IDLE;
                e->anim = E_ANIM_IDLE;
                e->anim_t += 16.0f * wdt;
                e->state_timer -= wdt;
                if (e->state_timer <= 0.0f) {
                    e->state_timer = 1.5f + (float)(sf_rng_next(&sf_crt) & 255) / 128.0f;
                    int32_t wx = e->home_x + (int32_t)(sf_rng_next(&sf_crt) % 400) - 200;
                    int32_t wy = e->home_y + (int32_t)(sf_rng_next(&sf_crt) % 400) - 200;
                    if (sf_nav_world_walkable(&world.nav, wx, wy)) {
                        e->goal_x = wx; e->goal_y = wy; e->has_goal = 1;
                    }
                }
                if (e->has_goal) {
                    e->anim = E_ANIM_WALK;
                    double ex_f = (double)e->x, ey_f = (double)e->y;
                    int rc = step_toward(&world.nav, &ex_f, &ey_f,
                                         (double)e->goal_x, (double)e->goal_y,
                                         160.0 * wdt, &e->dir);
                    e->x = (int32_t)llround(ex_f);
                    e->y = (int32_t)llround(ey_f);
                    if (rc != 0) e->has_goal = 0;
                }
            }
        }

        /* The script's tick comes last in the engine's (0x4274f0: objects, effects, script): what it
         * sets (a warp, a level, a talk) is taken up at the start of the next frame. */
        game.px = px;
        game.py = py;
        game.rain_split = 1;
        game_update_scripts(&game, wtick);
        /* 0x4201b0 runs right after the world's tick (0x41e9xx: 0x4274f0, then the portals): its draw is the frame's last but the
         * bars' (difftest mage_cast6 frame 457: after the trap's shot) */
        for (int t = 0; t < wtick; t++) game_portal_tick(&game, &au);
        if (wtick) { /* the HUD bars' logic tick, then the rain objects (the original's order in the frame, difftest 01000004) */
            hud_bar_advance(&inv, php > 0 ? php : game.hp_fallen, pmax_hp);
            win_draw_tick(&game);
            game_card_tick(&game); /* the card table is a window: its tick is its drawing's, after the bar's sparks */
            game_rain_after(&game, wtick);
        }
        if (dlg_late_set && dlg.open) { /* the talk box's click (see above), after the world tick */
            if (dlg_late_set == 2) dlg_back_out(&game);
            else dlg_advance(&game, &cfg.ui, dlg_late);
        }
        dlg_late_set = 0;
        if (pnet.io && wtick) { /* network play: the local streams out, the other players moved */
            int nmove = panim == P_ANIM_RUN ? 1 : panim == P_ANIM_WALK ? 0 : 2;
            int32_t ntx = px, nty = py;
            if (nmove != 2 && path_n > 0) { ntx = path[path_n - 1].x; nty = path[path_n - 1].y; }
            else if (nmove != 2) nmove = 2;
            pnet_in nin = { .g = &game, .map = (int)strtol(world.scenario_id, NULL, 10), .px = px, .py = py, .pdir = pdir,
                            .move = nmove, .tx = ntx, .ty = nty, .panim = panim, .spell = panim == P_ANIM_CAST ? pcast_spell : -1, .inv = &inv,
                            .cast_x = cast_tx, .cast_y = cast_ty };
            int nerr = pnet_tick(&pnet, &nin);
            if (pnet.tp_set) { /* the client's own spawn, once the host named the slot */
                pnet.tp_set = 0;
                px = pnet.tp_x; py = pnet.tp_y; pdir = pnet.tp_dir;
                px_f = (double)px; py_f = (double)py;
                path_n = path_i = 0;
                cam_snap_px(&cam, px_f, py_f, world.map.gnd.w * world.map.gnd.chip_w, world.map.gnd.h * world.map.gnd.chip_h);
            }
            if (nerr) { /* the link is gone: the title shows the error page for 150 ticks (0x41c7b0) */
                fprintf(stderr, "net: error %d, back to the title\n", nerr);
                g_net_error = nerr;
                g_net_error_ticks = 150;
                return_to_title = 1;
                goto done;
            }
        }

        int map_pw = world.map.gnd.w * world.map.gnd.chip_w;
        int map_ph = world.map.gnd.h * world.map.gnd.chip_h;
        /* The player moves on ticks; what is drawn (and what the camera follows) is where he is between
         * the last tick's start and its end, so the picture is as smooth as the display. Only a draw
         * position: nothing of the game reads it. A jump (a warp, a respawn) is not blended. */
        double dpx_f = px_f, dpy_f = py_f;
        if (!(menu_open || game.vis_len >= 0 || game.card_on) && fabs(px_f - ipx0) < 300.0 &&
            fabs(py_f - ipy0) < 300.0) {
            double al = replay ? 1.0 : (double)tick_ns / (double)TICK_NS; /* --replay: the picture at the tick's end, as the original paints it */
            dpx_f = ipx0 + (px_f - ipx0) * al;
            dpy_f = ipy0 + (py_f - ipy0) * al;
        }
        int32_t dpx = (int32_t)llround(dpx_f), dpy = (int32_t)llround(dpy_f);
        cam_follow_px(&cam, dpx_f, dpy_f, map_pw, map_ph, dt, &game);
        cam_x = sf_cam_ix(&cam) + (g_shake_x = game.shake_x);
        cam_y = sf_cam_iy(&cam) + (g_shake_y = game.shake_y);

        audio_update_bgm(&au);

        /* 0x40ee70 names and lights the tick's pick whatever window or bar lies under the arrow: only the ESC window, the dye
         * window and the gold amount box stop it (0x41e4f0; the windows are drawn over the tag) */
        /* a talk stops them too, and the target box: 0x443a58 sets 0x48d7e8 = 2 every tick of it, 0x41f42f counts it down */
        if (ticked) talk_hide = dlg.open ? 2 : talk_hide > 0 ? talk_hide - 1 : 0;
        if (!au.vol_open && !menu_open && !g_win.dye && !inv.gprompt.open && !talk_hide) {
            hover_tick_top(&world, &hover_kind, &hover_idx);
        } else {
            hover_kind = 0;
            hover_idx = -1;
        }
        int box_kind, box_idx; /* the target box takes its colour from the pick under those windows too (0x416bb0) */
        hover_tick_top(&world, &box_kind, &box_idx);

        sf_surface s = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
        game.gold = inv.gold = inv_gold_total(&inv);
        inv.exp_pm = game_exp_pm(&game);
        game_show(&game, sel_spell, panim == P_ANIM_IDLE);
        inv.mag_none = mag_none && sel_spell < 0;
        g_compass.menu = menu_open;
        if (ticked && !load_tick) compass_tick(&items); /* the tick that loads a map does not step the name's clock (seen in its fade: c03070000 w2) */
        world.player_grey = phurt_show >= 0 && !dead ? phurt_show_grey : game.frozen && panim == P_ANIM_HURT;
        world.player_dx = (game.pshake_draw & 1) ? 10 : -10;
        if (pnet.io) pnet_apply(&pnet, &world, pnet.lmap);
        {
            prehud_ctx pc = { &game, &pl, &items, weapon_layer, px, py, (int)cur_mx, (int)cur_my };
            render_set_prehud(prehud_draw, &pc);
            g_tip_defer = items.has_cursor; /* drawn after the game's arrow, below */
            g_alt_tags = OSF_X(alt_tags) && keys_held(KA_SHOW_DROPS);
            render_frame(&s, &world, &items, &pl, &inv, dpx, dpy, pdraw_dir, pchart, pframe,
                         weapon_layer, php, pmax_hp, path, path_n, path_i, cam_x, cam_y,
                         show_objs, show_judge, elapsed, &au, &cfg.ui, &i18n, &dlg,
                         hover_kind, hover_idx, (int)cur_mx, (int)cur_my, &game.partner);
            render_set_prehud(NULL, NULL);
            g_tip_defer = 0;
        }
        pnet_draw(&pnet, &s, cam_x, cam_y);
        draw_visual(&s, &game);
        if (saved_t > 0.0f) {
            char msg[1100];
            saved_t -= dt;
            if (saved_ok)
                snprintf(msg, sizeof msg, "%s: %s", sf_tr(&i18n, "ui.saved", "GAME SAVED"), saved_name);
            else
                snprintf(msg, sizeof msg, "%s", sf_tr(&i18n, "ui.save_failed", "COULD NOT SAVE"));
            /* The engine's only word on saving is "Now saving the data" while
             * it writes on the way out: bare text over its shadow, centred at
             * y 170 in (128, 128, 224). Ours goes there; red is OpenSF's own. */
            win_text(&s, (SCREEN_W - text_px_width(msg)) / 2, 170, msg,
                     saved_ok ? 0xFF8080E0u : 0xFFE05050u);
        }
        if (game.endgame_pending && !dlg.open) {
            /* Campaign finale: capture the final 391x114 world photo, persist
             * save/thumbnail if a safe output target is active, then launch
             * the Epilogue + Final Photo + Credits sequence. */
            sf_surface fs = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
            g_world_shot_want = 1;
            render_frame(&fs, &world, &items, &pl, &inv, px, py, pdir, P_ANIM_IDLE, 0,
                         weapon_layer, php, pmax_hp, NULL, 0, 0, sf_cam_ix(&cam),
                         sf_cam_iy(&cam), show_objs, show_judge, elapsed, &au, &cfg.ui,
                         &i18n, &dlg, 0, -1, -1, -1, &game.partner);
            const char *cur_save = save_out ? save_out : own_save;
            if (cur_save[0] && game_save(&game, save_path, cur_save) == 0 &&
                g_opt.save_image && g_world_shot_ok) {
                save_shot_write(cur_save);
            }
            if (game.vis_loaded) {
                sf_upd_free(&game.vis_upd);
                game.vis_loaded = 0;
            }
            game.vis_len = -1;
            game.endgame_pending = 0;
            fprintf(stderr, "finale: epilogue %d, then the credits\n", game.endgame_vis_id);
            endgame_action eg = play_endgame_run(win, ren, tex, fb, SCREEN_W, SCREEN_H,
                                                 gamedir, &game, &items, &au, &i18n, cfg.target_fps);
            if (eg == ENDGAME_RETURN_TITLE) return_to_title = 1;
            goto done;
        }
        if (menu_was_open && !menu_open) { /* the ESC window closed: its toggles apply now (0x4103c0) */
            if (esc_commit(&video)) video_dirty = 1;
        }
        menu_was_open = menu_open;
        if (menu_open) {
            float wx_m, wy_m, lx, ly;
            int val = 0;
            SDL_GetMouseState(&wx_m, &wy_m);
            SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
            if (g_kui.open) keys_page_walk(&s, &i18n, (int)lx, (int)ly, &val);
            else if (osf_open) osf_walk(&s, &i18n, &video, (int)lx, (int)ly, &val);
            else if (confirm_mode != CONFIRM_NONE) confirm_walk(&s, &i18n, confirm_mode, (int)lx, (int)ly);
            else menu_walk(&s, &i18n, &video, au.sfx_vol, au.bgm_vol, (int)lx, (int)ly, &val);
        }
        if (want_shot) { /* the frame as composed so far: no pick box, no arrow */
            char shot[1100];
            if (screenshot_write(gamedir, &s, shot, sizeof shot) == 0) fprintf(stderr, "screenshot: %s\n", shot);
            else fprintf(stderr, "cannot write a screenshot in %s\n", gamedir);
            want_shot = 0;
        }
        if (pause_shot && g_world_shot_ok) { /* beside our save, or with the next one */
            const char *cur = save_out ? save_out : own_save;
            if (cur[0]) {
                if (save_shot_write(cur) == 0) fprintf(stderr, "save picture beside %s\n", cur);
                pause_shot = 0;
            }
        }
        if (quit_after_shot && (!pause_shot || ++quit_wait > 2)) {
            if (quit_after_shot == 2) return_to_title = 1;
            else g_exit_cfg = 1;
            goto done;
        }
        {   /* 0x416bb0: no box at y >= 408 or in the half a window covers (view mode 1: x < 320 only, 0x10: x >= 320
             * only, 0x11: none); the ESC window and the map do not hide it from the free half */
            int vm = cam_view_mode(&game), bx = (int)cur_mx - (SCREEN_W - 640) / 2, by = (int)cur_my - (SCREEN_H - 480);
            int free_half = vm == SF_VIEW_FULL || (vm == SF_VIEW_LEFT && bx < 320) || (vm == SF_VIEW_RIGHT && bx >= 320);
            if (g_opt.range_box && g_game_ui && free_half && by < 408 && !au.vol_open && game.vis_len < 0 &&
                !inv.gprompt.open && !talk_hide) /* a full-screen picture and the gold amount box hide it; drawn with an item in hand, over the dye window too, and while the player lies fallen (original, 2026-12-14) */
                draw_target_box(&s, (int)cur_mx, (int)cur_my, box_kind);
        }
        if (items.has_cursor) { /* the game's own arrow, over everything */
            float wx_m, wy_m, lx, ly;
            SDL_GetMouseState(&wx_m, &wy_m);
            SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
            if (lx >= 0 && ly >= 0 && lx < SCREEN_W && ly < SCREEN_H) {
                hud_pattern(&s, &items.cursor, game.identify_pick && items.cursor.npatterns > 1 ? 1 : 0,
                            (int)lx, (int)ly); /* 0x4088b0: pattern 1 while Identify waits */
                SDL_HideCursor();
            } else {
                SDL_ShowCursor(); /* over the black bars */
            }
            ui_draw_tooltip(&s);
        }
        if (replay && replay_shot(replay, fb, SCREEN_W, (SCREEN_W - 640) / 2, (SCREEN_H - 480) / 2))
            fprintf(stderr, "replay: shot at tick %ld (world ticks %ld, %.0f ms)\n", replay_ticks, world_ticks,
                    (double)SDL_GetTicks());
        SDL_UpdateTexture(tex, NULL, fb, SCREEN_W * 4);

        const char *bgm_name = au.bgm.count > 0 ? au.bgm.clips[0].name : "none";
        const char *mode_lbl = running ? sf_tr(&i18n, "ui.run", "RUN")
                                       : sf_tr(&i18n, "ui.walk", "WALK");
        /* The engine's title never changes (0x402520); the HP / FPS line is a debugging aid: SFPLAY_DEBUG_TITLE=1. */
        static int dbg_title = -1;
        if (dbg_title < 0) dbg_title = getenv("SFPLAY_DEBUG_TITLE") != NULL;
        char title[512];
        if (!dbg_title) snprintf(title, sizeof title, "%s", SF_WINDOW_TITLE);
        else snprintf(title, sizeof title,
                 "sfplay  %s%s (%s)  HP %d/%d  L%d exp %d  Kills %d  [%s]  %.0f FPS  bgm:%s%s%s%s",
                 who, localized_area(&world, &i18n), world.map_name, php, pmax_hp,
                 (int)game.level, (int)game.exp, kills,
                 mode_lbl, fps_disp, bgm_name,
                 au.muted ? " [MUTE]" : "", show_objs ? "" : " [no-obj]",
                 show_judge ? " [judge]" : "");
        SDL_SetWindowTitle(win, title);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        if (cfg.target_fps > 0 && !vclock_fps) {
            uint64_t frame_ns = (uint64_t)(1000000000.0 / cfg.target_fps);
            uint64_t spent_ns = SDL_GetTicksNS() - now_ns;
            if (spent_ns < frame_ns) SDL_DelayNS(frame_ns - spent_ns);
        }
    }

done:
    pnet_stop(&pnet);
    replay_free(replay);
    game_map_leave(&game);
    game_script_stop(&game);
    if (game.vis_loaded) { sf_upd_free(&game.vis_upd); game.vis_loaded = 0; }
    if (game.has_wait_icon) { sf_upd_free(&game.wait_icon); game.has_wait_icon = 0; }
    if (game.card_loaded) { sf_upd_free(&game.card_upd); game.card_loaded = 0; }
    free_char(&game.partner.ca);
    game_stash_clear();
    world_free(&world);
    free_char(&pl);
    g_hud = NULL;
    if (return_to_title && !crop_mode) {
        /* back to the Title Screen, even when the game started straight from a save;
         * the slot picked there is the one written from now on */
        use_title = 1;
        save_out = NULL;
        fprintf(stderr, "back to the title screen\n");
        goto title_session;
    }
    video_store(&video, au.sfx_vol, au.bgm_vol);
    if (!crop_mode && g_exit_cfg) sfcfg_save(gamedir, &video, au.sfx_vol, au.bgm_vol); /* WM_USER+6: 0x401d10 */
    if (g_kui.dirty) keys_store(KEYS_FILE); /* changed, and the game closed on the page */
    audio_free(&au);
    free(fb);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    item_bank_free(&items);
    sf_i18n_free(&i18n);
    return 0;
}
