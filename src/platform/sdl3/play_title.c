#include "play_title.h"
#include "play_mode.h"
#include "play_replay.h"
#include "play_netpage.h"
#include "play_net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    TITLE_W = 640,
    TITLE_H = 480,
    NUM_SMOKE = 10,
    NUM_SLOTS = 6,
    FADE_TICKS = 20,
    BGM_DELAY_TICKS = 60,
    THUMB_X = 224,
    THUMB_Y = 60,
    THUMB_W = 391,
    THUMB_H = 114,
};

static const int SMOKE_POS[NUM_SMOKE][2] = {
    { 222, 282 }, { 535, 208 }, { 122, 472 }, { 562,  60 }, {  62,  54 },
    { 547, 350 }, {  53, 377 }, { 566, 294 }, { 113, 473 }, { 420, 463 },
};

static const int PULSE_FRAMES[8] = { 3, 2, 1, 0, 0, 1, 2, 3 };

typedef enum {
    TS_MAIN = 0,
    TS_SAVES = 1,
} title_screen_id;

typedef struct {
    int occupied;
    int slot_num;
    char ssv_path[2048];
    char bmp_path[2048];
    char name[SF_SSV_NAME_LEN + 1];
    int32_t level;
    int32_t sex;
    int32_t cls;
    int32_t hp_max;
    int32_t mp_max;
    int32_t exp;
    int has_thumb;
    int thumb_w;
    int thumb_h;
    uint32_t *thumb_px;
} title_save_slot;

typedef struct {
    char gamedir[1024];
    title_screen_id screen;

    sf_upd title_njp;
    int has_title;
    sf_upd smoke_njp[NUM_SMOKE];
    sf_caf smoke_caf[NUM_SMOKE];
    int has_smoke[NUM_SMOKE];

    sf_upd select_njp;
    int has_select;

    int fade_in;
    int trans;
    int tick;
    int smoke_start[NUM_SMOKE];

    int sfx_intro_played;
    int bgm_started;
    int bgm_wait;

    int title_sel;
    /* The Save List page (0x422e30), field for field: */
    int bg0;          /* this[0]: the fade of the background */
    int dim;          /* this[1]: what the page is dimmed to behind a dialog (440) */
    int input_on;     /* +0x18 */
    int dialog;       /* +0x28: 0 none, 1 delete, 10 mode, 0x14 starting */
    int sel48;        /* +0x48: the delete dialog's choice (0 YES, 1 NO) */
    int mlock;        /* +0x4c */
    int pmx, pmy;     /* +0x50, +0x54 */
    int lock;         /* +0x60: input of this tick already used */
    int reveal;       /* +0x14: cards appear, then the badge pulse of a hovered one */
    int dbl_timer;    /* +0x44 */
    int dbl_x, dbl_y; /* +0x58, +0x5c */
    int pick;         /* +0x3c: the slot chosen for the game */
    int in_click;     /* left button went down since the last tick */
    unsigned in_keys; /* ST_K_* edges since the last tick */
    int r_ui;         /* local_3c: the page's fade */
    int r_card_drawn[NUM_SLOTS], r_card_alpha[NUM_SLOTS], r_card_bright[NUM_SLOTS], r_card_badge[NUM_SLOTS];
    int r_back, r_exit, r_ok, r_del;
    int r_yes_no;     /* the delete dialog's lit button: 1 YES, 2 NO */
    mode_dlg mode;
    netpage np;       /* ONLINE MODE's pages */
    int has_saves;
    int has_free_slot;

    title_save_slot slots[NUM_SLOTS];
    int save_count;
    int save_sel;

    int mx, my;
    int prev_mx, prev_my;
    int mouse_locked;

    float tick_acc;
    title_action result;
    char result_save[2048];
} title_state;


static int clamp_pm(int v) {
    return v < 0 ? 0 : (v > 1000 ? 1000 : v);
}

static const char *job_name(int32_t sex, int32_t cls) {
    switch (cls) {
    case SF_CLASS_HUNTER:  return "Hunter";
    case SF_CLASS_WARRIOR: return "Warrior";
    case SF_CLASS_WIZARD:  return sex ? "Wizard" : "Witch";
    case SF_CLASS_NOVICE:  return "Mercenary";
    default:               return ""; /* the name table (0x421e10) holds the empty string elsewhere */
    }
}

static uint32_t u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t i32_le(const uint8_t *p) {
    return (int32_t)u32_le(p);
}

static uint16_t u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

/* RKC_DIB::ReadFile(path, -1) as the engine's thumbnail loader uses it: 14 + 40 header bytes are
 * read as they are (no "BM", planes, compression or header-size test), the palette size comes
 * from the bit count (1, 4, 8: 2, 16, 256 entries read right after the header; the colours-used
 * field is ignored), then `stride * height` bytes from bfOffBits. Any other bit count, a height
 * that is not positive or a short file fails. 16-bit files load in the engine but cannot be drawn
 * (its transfers take 1, 4, 8 or 24-bit sources), so they give nothing here. Rows use the standard
 * 4-byte stride (the engine's 24-bit stride carries one extra pixel; deliberate, see formats.md). */
static uint32_t *load_bmp_rgba(const char *path, int *out_w, int *out_h) {
    long len = 0;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return NULL;
    if (len < 54) {
        free(data);
        return NULL;
    }
    uint32_t off = u32_le(data + 10);
    int32_t w = i32_le(data + 18);
    int32_t h = i32_le(data + 22);
    uint16_t bpp = u16_le(data + 28);
    int npal = bpp == 1 ? 2 : bpp == 4 ? 16 : bpp == 8 ? 256 : 0;
    if (!(npal || bpp == 24) || w <= 0 || h <= 0 || (long)(54 + npal * 4) > len) {
        free(data);
        return NULL;
    }
    uint64_t row_bytes = (((uint64_t)w * (uint64_t)bpp + 31u) / 32u) * 4u;
    if ((uint64_t)off + row_bytes * (uint64_t)h > (uint64_t)len ||
        (uint64_t)w * (uint64_t)h > (1u << 26)) {
        free(data);
        return NULL;
    }
    uint32_t *px = malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!px) {
        free(data);
        return NULL;
    }
    const uint8_t *pal = data + 54;
    for (int y = 0; y < h; y++) {
        const uint8_t *row = data + off + (size_t)(h - 1 - y) * (size_t)row_bytes;
        uint32_t *dst = px + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) {
            const uint8_t *c;
            if (bpp == 24) {
                c = row + (size_t)x * 3;
            } else {
                int i = bpp == 8 ? row[x]
                      : bpp == 4 ? (row[x >> 1] >> ((x & 1) ? 0 : 4)) & 15
                                 : (row[x >> 3] >> (7 - (x & 7))) & 1;
                c = pal + 4 * i;
            }
            dst[x] = 0xFF000000u | ((uint32_t)c[2] << 16) | ((uint32_t)c[1] << 8) | (uint32_t)c[0];
        }
    }
    free(data);
    *out_w = (int)w;
    *out_h = (int)h;
    return px;
}

static void free_save_slots(title_state *st) {
    for (int i = 0; i < NUM_SLOTS; i++) {
        free(st->slots[i].thumb_px);
        st->slots[i].thumb_px = NULL;
    }
    memset(st->slots, 0, sizeof st->slots);
    st->save_count = 0;
}

static void scan_saves(title_state *st) {
    free_save_slots(st);
    st->has_saves = 0;
    st->has_free_slot = 0;

    char save_dir[1536];
    if (!sf_path_ci(save_dir, sizeof save_dir, st->gamedir, "Save")) {
        st->has_free_slot = 1;
        return;
    }

    int count = 0;
    for (int slot = 0; slot < NUM_SLOTS; slot++) {
        char fname[32], ssv_path[2048];
        snprintf(fname, sizeof fname, "%04d.Ssv", slot);
        if (!sf_path_ci(ssv_path, sizeof ssv_path, save_dir, fname)) {
            st->has_free_slot = 1;
            continue;
        }
        sf_ssv sv;
        if (sf_ssv_load(&sv, ssv_path) != 0) continue;

        title_save_slot *dst = &st->slots[count++];
        dst->occupied = 1;
        dst->slot_num = slot;
        snprintf(dst->ssv_path, sizeof dst->ssv_path, "%s", ssv_path);
        snprintf(dst->name, sizeof dst->name, "%s", sv.name);
        dst->level = sv.stats[SF_SSV_LEVEL];
        dst->sex = sv.stats[SF_SSV_SEX];
        dst->cls = sv.stats[SF_PS_CLASS];
        dst->hp_max = sv.stats[SF_SSV_HP_MAX];
        dst->mp_max = sv.stats[SF_SSV_MP_MAX];
        dst->exp = sv.stats[SF_PS_EXP];
        sf_ssv_free(&sv);

        char bname[32], bmp_path[2048];
        snprintf(bname, sizeof bname, "%04d.Bmp", slot);
        if (sf_path_ci(bmp_path, sizeof bmp_path, save_dir, bname)) {
            snprintf(dst->bmp_path, sizeof dst->bmp_path, "%s", bmp_path);
            dst->thumb_px = load_bmp_rgba(bmp_path, &dst->thumb_w, &dst->thumb_h);
            dst->has_thumb = dst->thumb_px != NULL;
        }
        st->has_saves = 1;
    }
    st->save_count = count;
    if (count < NUM_SLOTS) st->has_free_slot = 1;
    if (st->save_sel >= st->save_count) st->save_sel = st->save_count > 0 ? 0 : 0;
}

static void free_title_assets(title_state *st) {
    if (st->has_title) {
        sf_upd_free(&st->title_njp);
        st->has_title = 0;
    }
    for (int i = 0; i < NUM_SMOKE; i++) {
        if (st->has_smoke[i]) {
            sf_upd_free(&st->smoke_njp[i]);
            sf_caf_free(&st->smoke_caf[i]);
            st->has_smoke[i] = 0;
        }
    }
}

static void free_select_assets(title_state *st) {
    if (st->has_select) {
        sf_upd_free(&st->select_njp);
        st->has_select = 0;
    }
}

static int load_title_assets(title_state *st) {
    free_title_assets(st);
    char pdir[1536], path[2048];
    snprintf(pdir, sizeof pdir, "%s/System/Title/Pattern", st->gamedir);
    if (!sf_path_ci(path, sizeof path, pdir, "Title.njp") ||
        sf_upd_load(&st->title_njp, path) != 0)
        return -1;
    st->has_title = 1;

    for (int i = 0; i < NUM_SMOKE; i++) {
        char fn[32], fc[32], pn[2048], pc[2048];
        snprintf(fn, sizeof fn, "Smoke%02d.Njp", i);
        snprintf(fc, sizeof fc, "Smoke%02d.Caf", i);
        if (sf_path_ci(pn, sizeof pn, pdir, fn) &&
            sf_path_ci(pc, sizeof pc, pdir, fc) &&
            sf_upd_load(&st->smoke_njp[i], pn) == 0) {
            if (sf_caf_load(&st->smoke_caf[i], pc) == 0 && st->smoke_caf[i].nanims > 0)
                st->has_smoke[i] = 1;
            else
                sf_upd_free(&st->smoke_njp[i]);
        }
    }
    return 0;
}

static int load_select_assets(title_state *st) {
    free_select_assets(st);
    char pdir[1536], path[2048];
    snprintf(pdir, sizeof pdir, "%s/System/Select/Pattern", st->gamedir);
    if (!sf_path_ci(path, sizeof path, pdir, "Select.njp") ||
        sf_upd_load(&st->select_njp, path) != 0)
        return -1;
    st->has_select = 1;
    return 0;
}

static void title_load_bgm(sf_audio *au, const char *gamedir) {
    if (!au || !au->dev) return;
    if (au->bgm_stream) {
        SDL_DestroyAudioStream(au->bgm_stream);
        au->bgm_stream = NULL;
    }
    sf_voc_free(&au->bgm);
    au->bgm_index = -1;

    char dir[1536], path[2048];
    snprintf(dir, sizeof dir, "%s/System/Title/Music", gamedir);
    if (!sf_path_ci(path, sizeof path, dir, "BGM00.Voc") ||
        sf_voc_load(&au->bgm, path) != 0 || au->bgm.count <= 0)
        return;

    audio_music_start(au);
}

static void enter_main_screen(title_state *st) {
    free_select_assets(st);
    load_title_assets(st);
    scan_saves(st);
    st->screen = TS_MAIN;
    st->fade_in = FADE_TICKS;
    st->trans = 0;
    st->tick = 0;
    st->title_sel = st->has_free_slot ? 0 : (st->has_saves ? 1 : 2);
    st->mouse_locked = 1;
    /* 0x420c40 builds the title on ANOTHER thread than the one that runs the title loop and the game
     * (measured: the C runtime's per-thread holdrand of the logic thread is 10 steps behind the count of
     * rand() calls, and a thread block with exactly these 10 draws exists), so these ten start phases come
     * from a stream of their own, seed 1, and the game's stream (sf_crt) is untouched. Only the first time: a title
     * built again (back from Character Creation) is built by the logic thread (draw trace: its 10 draws at 0x420d98
     * follow the smoke restarts' at 0x4218c2 in the same thread), from sf_crt. */
    static sf_rng title_init_rng = { 1u, 0 };
    static int built;
    sf_rng *rng = built++ ? &sf_crt : &title_init_rng;
    for (int i = 0; i < NUM_SMOKE; i++)
        st->smoke_start[i] = (int)((uint32_t)sf_rng_next(rng) % 90u);
}

static void enter_saves_screen(title_state *st) {
    free_title_assets(st);
    load_select_assets(st);
    scan_saves(st);
    st->screen = TS_SAVES;
    st->fade_in = FADE_TICKS;
    st->trans = 0;
    st->tick = 0;
    /* 0x421a00 with argument 1 */
    st->dialog = 0;
    st->lock = 1;
    st->reveal = 0;
    st->save_sel = 0;
    st->input_on = 1;
    st->mlock = 1;
    st->dbl_timer = 0;
    st->in_click = 0;
    st->in_keys = 0;
}

static int delete_save_slot(title_state *st, int idx) {
    if (idx < 0 || idx >= st->save_count) return -1;
    const title_save_slot *sl = &st->slots[idx];
    if (sl->ssv_path[0]) remove(sl->ssv_path);
    if (sl->bmp_path[0]) remove(sl->bmp_path);
    scan_saves(st);
    st->save_sel = 0; /* the list node goes, the choice goes back to the first (+0x1c = 0) */
    return 0;
}

static void title_init(title_state *st, const char *gamedir) {
    memset(st, 0, sizeof *st);
    snprintf(st->gamedir, sizeof st->gamedir, "%s", gamedir);
    enter_main_screen(st);
}

static void title_free(title_state *st) {
    free_title_assets(st);
    free_select_assets(st);
    free_save_slots(st);
}

static int title_btn_available(const title_state *st, int btn) {
    if (btn == 0) return st->has_free_slot;
    if (btn == 1) return st->has_saves;
    return btn == 2;
}

static void title_step_sel(title_state *st, int dir, sf_audio *au) {
    int cur = st->title_sel;
    for (int k = 0; k < 3; k++) {
        cur += dir;
        if (cur < 0) cur = 0;
        if (cur > 2) cur = 2;
        if (title_btn_available(st, cur)) break;
    }
    if (!title_btn_available(st, cur)) cur = 2;
    if (cur != st->title_sel) {
        st->title_sel = cur;
        st->mouse_locked = 1;
        if (au) audio_play_sfx(au, 0x3a, 1.0f);
    }
}

static void title_activate_btn(title_state *st, int btn, sf_audio *au) {
    if (st->trans != 0 || !title_btn_available(st, btn)) return;
    st->mouse_locked = 1;
    if (au) audio_play_sfx(au, 0x38, 1.0f);
    if (btn == 0) {
        st->trans = 1000;
    } else if (btn == 1) {
        st->trans = 2000;
    } else {
        st->trans = 3000;
    }
}

enum { ST_K_UP = 1, ST_K_DOWN = 2, ST_K_LEFT = 4, ST_K_RIGHT = 8, ST_K_ESC = 16, ST_K_ENTER = 32, ST_K_DEL = 64 };
enum { DLG_NONE = 0, DLG_DELETE = 1, DLG_MODE = 10, DLG_NET = 0xb, DLG_START = 0x14 };

static void sfx(sf_audio *au, int id) {
    if (au) audio_play_sfx(au, id, 1.0f);
}

/* 0x4228b0, the delete confirmation. Returns 1 while it stays open. */
static int delete_dlg_tick(title_state *st, sf_audio *au) {
    unsigned k = st->in_keys;
    int click = st->in_click, mx = st->mx, my = st->my, lit = 0;
    if (k & (ST_K_UP | ST_K_LEFT)) {
        st->mlock = 1;
        if (st->sel48 != 0) {
            st->sel48 = 0;
            sfx(au, 0x3a);
        }
    }
    if (k & (ST_K_DOWN | ST_K_RIGHT)) {
        st->mlock = 1;
        if (st->sel48 != 1) {
            st->sel48 = 1;
            sfx(au, 0x3a);
        }
    }
    int moved = st->pmx != mx || st->pmy != my;
    /* YES: 248..296 x 276..287 */
    int in = mx > 0xf7 && mx < 0x129 && my > 0x113 && my < 0x120;
    if (in && st->mlock == 1 && moved) st->mlock = 0;
    if (in && st->mlock == 0) {
        lit = 1;
        st->sel48 = 0;
        if (click) {
            delete_save_slot(st, st->save_sel);
            sfx(au, 0x37);
            return 0;
        }
    }
    if ((k & ST_K_ENTER) && st->sel48 == 0) {
        delete_save_slot(st, st->save_sel);
        sfx(au, 0x37);
        return 0;
    }
    /* NO: 349..386 x 276..287 */
    in = mx > 0x15c && mx < 0x183 && my > 0x113 && my < 0x120;
    if (in && st->mlock == 1 && moved) st->mlock = 0;
    if (in && st->mlock == 0) {
        lit = 2;
        st->sel48 = 1;
        if (click) {
            sfx(au, 0x37);
            return 0;
        }
    }
    if ((k & ST_K_ESC) || ((k & ST_K_ENTER) && st->sel48 == 1)) {
        sfx(au, 0x37);
        return 0;
    }
    st->r_yes_no = lit ? lit : st->sel48 + 1;
    st->pmx = mx;
    st->pmy = my;
    return 1;
}

/* 0x421c50 + 0x422e30 (+ 0x424d80): one tick of the Save List page. The input of the tick is the
 * edges collected since the last one; everything the page draws is left in st->r_*. */
static void saves_tick(title_state *st, sf_audio *au) {
    int mx = st->mx, my = st->my;
    unsigned keys = st->in_keys;
    int click = st->in_click;
    if (mx < 0 || mx > 0x27f || my < 0 || my > 0x1df) click = 0; /* 0x4562f0: off the window, no click */

    if (st->fade_in > 0) {
        st->bg0 = (21 - st->fade_in) * 50;
        st->fade_in--;
        st->dim = st->bg0;
    }
    if (!st->input_on) {
        if (st->dim >= 0x1f5) st->dim -= 0x50;
    } else if (st->fade_in == 0 && st->dim < 1000) {
        st->dim += 0x50;
    }
    st->tick++;

    /* 0x422e30 */
    if (st->dialog == DLG_DELETE) {
        st->lock = 1;
        st->in_click = click;
        if (!delete_dlg_tick(st, au)) {
            st->input_on = 1;
            st->dialog = 0;
            st->lock = 1;
        }
    }
    int c = st->trans;
    if (c == 0x3fe) { /* 1022: back to the title */
        enter_main_screen(st);
        goto done;
    }
    if (c == 0x7e6) { /* 2022: quit */
        st->result = TITLE_ACT_EXIT;
        goto done;
    }
    if (c > 0) st->trans = ++c;
    if (st->bg0 < st->dim) st->dim = st->bg0;
    int ui;
    if (st->fade_in == 0) {
        ui = 1000;
        if (c != 0) {
            ui = 1000 - ((c % 1000) * 1000) / 10;
            if (ui < 0) ui = 0;
        }
        if (c % 1000 > 5) st->bg0 = ((5 - c % 1000) * 1000) / 15 + 1000;
        if (st->bg0 < 0) st->bg0 = 0;
        if (st->bg0 < st->dim) st->dim = st->bg0;
        if (st->dim < ui) ui = st->dim;
    } else {
        ui = st->dim;
        st->dbl_timer = 0;
    }
    st->r_ui = ui;

    int dbl = 0, n = st->save_count;
    if (st->dialog == DLG_NONE) {
        int s0 = st->save_sel;
        if (n && !st->lock) {
            if ((keys & ST_K_UP) && (st->save_sel -= 2) < 0) st->save_sel = 0;
            if (keys & ST_K_DOWN) {
                st->save_sel += 2;
                if (st->save_sel > n - 1) st->save_sel = n - 1;
            }
            if ((keys & ST_K_LEFT) && (st->save_sel -= 1) < 0) st->save_sel = 0;
            if (keys & ST_K_RIGHT) {
                st->save_sel += 1;
                if (st->save_sel > n - 1) st->save_sel = n - 1;
            }
        }
        if (st->save_sel != s0) sfx(au, 0x37);
        if (st->dbl_timer) st->dbl_timer--;
        if (click && !st->lock) {
            if (st->dbl_timer == 0 || st->dbl_x != mx || st->dbl_y != my) {
                st->dbl_timer = 10;
                st->dbl_x = mx;
                st->dbl_y = my;
            } else {
                dbl = 1;
                st->dbl_timer = 0;
                st->dbl_x = -1;
            }
        }
    }

    /* the cards, 0x422e30's loop */
    int hovered = 0;
    memset(st->r_card_drawn, 0, sizeof st->r_card_drawn);
    for (int i = 0; i < NUM_SLOTS; i++) {
        int base = i * 2, rv = st->reveal;
        if (rv < base) break;
        int sx = (i & 1) * 0x130 + 0x20, sy = (i / 2) * 0x58 + 0xbc;
        int alpha = rv < base + 8 ? (rv - base) * 0x7d : ui;
        int occupied = i < n;
        int bright = i == st->save_sel ? 1000 : 500;
        int badge = i == st->save_sel ? 0 : 3;
        if (st->input_on && st->trans == 0 && rv > 0x1b && mx > sx && mx < sx + 0x11f && my > sy && my < sy + 0x4c) {
            badge = PULSE_FRAMES[(rv >> 2) & 7];
            st->reveal = rv + 1;
            hovered = 1;
            if (st->dialog == DLG_NONE && click && occupied && !st->lock) {
                st->save_sel = i;
                sfx(au, 0x37);
                if (dbl) {
                    st->pick = i;
                    st->dialog = DLG_MODE;
                    mode_dlg_open(&st->mode);
                    st->lock = 1;
                    st->input_on = 0;
                    sfx(au, 0x37);
                }
            }
        }
        if (!occupied) {
            badge = 3;
            bright = 500;
        }
        st->r_card_drawn[i] = 1;
        st->r_card_alpha[i] = alpha;
        st->r_card_bright[i] = bright > 1000 ? 1000 : bright;
        st->r_card_badge[i] = badge;
    }
    if (st->fade_in == 0 && st->reveal < 0x1c) st->reveal++;
    if (st->reveal > 0x1b && !hovered) st->reveal = 0x40;

    /* BACK: 393..465 x 451..462, ESC */
    c = st->trans;
    int inb = st->input_on && c == 0 && mx >= 0x189 && mx <= 0x1d1 && my >= 0x1c3 && my <= 0x1ce;
    st->r_back = (c >= 1000 && c < 2000) || inb || (st->input_on && c == 0 && (keys & ST_K_ESC) && !st->lock);
    if (st->r_back && st->dialog == DLG_NONE && c == 0 && (click || (keys & ST_K_ESC)) && !st->lock) {
        st->trans = 1000;
        sfx(au, 0x37);
    }
    /* EXIT: 576..632 x 8..19 */
    c = st->trans;
    inb = st->input_on && c == 0 && mx >= 0x240 && mx <= 0x278 && my >= 8 && my <= 0x13;
    st->r_exit = (c >= 2000 && c < 3000) || inb;
    if (inb && st->dialog == DLG_NONE && click && !st->lock) {
        st->trans = 2000;
        sfx(au, 0x37);
    }
    st->r_ok = st->r_del = -1;
    if (st->save_sel >= 0 && st->save_sel < n) {
        c = st->trans;
        /* OK: 567..603 x 451..462, Enter */
        inb = mx >= 0x237 && mx <= 0x25b && my >= 0x1c3 && my <= 0x1ce;
        st->r_ok = st->input_on && c == 0 && (inb || ((keys & ST_K_ENTER) && !st->lock));
        if (st->r_ok && st->dialog == DLG_NONE && (click || (keys & ST_K_ENTER))) {
            st->pick = st->save_sel;
            st->dialog = DLG_MODE;
            mode_dlg_open(&st->mode);
            st->lock = 1;
            st->input_on = 0;
            sfx(au, 0x37);
        }
        /* DELETE: 62..168 x 451..462, the Delete key */
        inb = mx >= 0x3e && mx <= 0xa8 && my >= 0x1c3 && my <= 0x1ce;
        st->r_del = st->input_on && c == 0 && (inb || ((keys & ST_K_DEL) && !st->lock));
        if (st->r_del && st->dialog == DLG_NONE && (click || (keys & ST_K_DEL))) {
            st->input_on = 0;
            st->dialog = DLG_DELETE;
            st->lock = 1;
            st->sel48 = 1;
            st->mlock = 1;
            sfx(au, 0x37);
        }
    }

    /* 0x421c50's switch on the dialog, after the page */
    if (st->dialog == DLG_MODE) {
        int r = mode_dlg_tick(&st->mode, mx, my, click, (keys & ST_K_UP ? MK_UP : 0) | (keys & ST_K_DOWN ? MK_DOWN : 0) |
                              (keys & ST_K_ESC ? MK_ESC : 0) | (keys & ST_K_ENTER ? MK_ENTER : 0), st->lock, au);
        if (r == MODE_SINGLE) {
            g_net_req.mode = 0;
            st->dialog = DLG_START;
            st->lock = 1;
        } else if (r == MODE_ONLINE) {
            netpage_open(&st->np);
            st->dialog = DLG_NET;
            st->lock = 1;
        } else if (r == MODE_BACK) {
            st->dialog = DLG_NONE;
            st->lock = 1;
            st->input_on = 1;
        }
    } else if (st->dialog == DLG_NET) {
        char ip[16] = "";
        int r = netpage_tick(&st->np, mx, my, click, (keys & ST_K_UP ? NK_UP : 0) | (keys & ST_K_DOWN ? NK_DOWN : 0) |
                             (keys & ST_K_ESC ? NK_ESC : 0) | (keys & ST_K_ENTER ? NK_ENTER : 0), st->lock, au, ip);
        if (r == NP_HOST || r == NP_JOIN) {
            g_net_req.mode = r == NP_HOST ? 1 : 2;
            snprintf(g_net_req.ip, sizeof g_net_req.ip, "%s", ip);
            st->dialog = DLG_START;
            st->lock = 1;
        } else if (r == NP_BACK) {
            mode_dlg_open(&st->mode);
            st->dialog = DLG_MODE;
            st->lock = 1;
        }
    } else if (st->dialog == DLG_START) {
        if (st->trans == 0) st->trans = 0x1392;
        if (st->trans == 0x13a0) {
            if (st->pick >= 0 && st->pick < n) {
                snprintf(st->result_save, sizeof st->result_save, "%s", st->slots[st->pick].ssv_path);
                st->result = TITLE_ACT_LOAD_SAVE;
            } else {
                st->result = TITLE_ACT_EXIT;
            }
        }
    }
done:
    st->lock = 0; /* the end of 0x421c50 */
    st->in_click = 0;
    st->in_keys = 0;
}

static void title_tick_step(title_state *st, sf_audio *au) {
    if (st->screen == TS_MAIN && g_net_error_ticks > 0) { /* 0x420f75: the page is the whole tick, the title stands still */
        if (--g_net_error_ticks == 0) g_net_error = 0;
        return;
    }
    if (st->screen == TS_MAIN) {
        if (st->fade_in > 0) {
            st->fade_in--;
        } else {
            if (!st->sfx_intro_played) {
                st->sfx_intro_played = 1;
                if (au) audio_play_sfx(au, 0x3e, 1.0f);
            }
            if (!st->bgm_started && ++st->bgm_wait >= BGM_DELAY_TICKS) {
                st->bgm_started = 1;
                title_load_bgm(au, st->gamedir);
            }
        }
        for (int i = 0; i < NUM_SMOKE; i++) {
            if (!st->has_smoke[i]) continue;
            int nf = sf_caf_chart_length(&st->smoke_caf[i].anims[0].charts[8]);
            if (nf > 0 && st->tick == st->smoke_start[i] + nf - 1)
                st->smoke_start[i] = st->tick + nf + 30 + (int)((uint32_t)sf_rng_next(&sf_crt) % 100u);
        }
        st->tick++;
        if (st->trans > 0) {
            st->trans++;
            if (st->trans == 1020) st->result = TITLE_ACT_NEW_GAME;
            else if (st->trans == 2020) enter_saves_screen(st);
            else if (st->trans == 3020) st->result = TITLE_ACT_EXIT;
        }
    } else {
        saves_tick(st, au);
    }
}

/* The save picture: a DIB packet (flags 0x1005: no colour key, no clip, opacity `alpha`), so
 * RKC_DIB::TransferToDIBEx at its own size, level `alpha`: d' = d * (1000 - L) / 1000 + s * L / 1000
 * against what is already in the view (documented in formats.md). */
static void draw_thumb_alpha(sf_surface *dst, const title_save_slot *sl, int ax, int ay, int alpha) {
    if (!sl->has_thumb || !sl->thumb_px || alpha <= 0 || alpha > 1000) return;
    for (int y = 0; y < sl->thumb_h; y++) {
        int dy = ay + y;
        if (dy < 0 || dy >= dst->h) continue;
        const uint32_t *src = sl->thumb_px + (size_t)y * (size_t)sl->thumb_w;
        uint32_t *out = dst->px + (long)dy * dst->pitch;
        for (int x = 0; x < sl->thumb_w; x++) {
            int dx = ax + x;
            if (dx < 0 || dx >= dst->w) continue;
            uint32_t c = src[x];
            if (alpha >= 1000) {
                out[dx] = c;
            } else {
                uint32_t d = out[dx];
                uint32_t r = (uint32_t)sf_blend_ch((int)((d >> 16) & 255u), (int)((c >> 16) & 255u), alpha);
                uint32_t g = (uint32_t)sf_blend_ch((int)((d >> 8) & 255u), (int)((c >> 8) & 255u), alpha);
                uint32_t b = (uint32_t)sf_blend_ch((int)(d & 255u), (int)(c & 255u), alpha);
                out[dx] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
    }
}

static uint32_t scale_rgb(uint8_t r, uint8_t g, uint8_t b, int bright) {
    uint32_t rr = (uint32_t)r * (uint32_t)bright / 1000u;
    uint32_t gg = (uint32_t)g * (uint32_t)bright / 1000u;
    uint32_t bb = (uint32_t)b * (uint32_t)bright / 1000u;
    return 0xFF000000u | (rr << 16) | (gg << 8) | bb;
}

static void render_title_main(sf_surface *view, const title_state *st) {
    if (g_net_error > 0 && g_net_error_ticks > 0) { /* the network error page (0x420e60), white over a black shadow */
        static const char *const l1[4] = { "", "Network Connection Error!", "Network Communication Error!",
                                           "Network Errors have occurred." };
        static const char *const l2[4] = { "", "Please check if your IP Address and", "Please verify that you are properly",
                                           "Please check your Network Settings" };
        static const char *const l3[4] = { "", "version of the game are correct.", "connected.", "configuration." };
        int e = g_net_error > 3 ? 3 : g_net_error;
        /* nothing else of the title is drawn: Title.njp pattern 5 keyed (flags 4) over the cleared screen */
        fill_rect(view, 0, 0, view->w, view->h, 0xFF000000u);
        if (st->has_title) sf_draw_pattern(view, &st->title_njp, 5, 0, 0, -1);
        int face = text_face(0); /* Font00, line pitch 12 + 1 */
        const char *rows[5] = { l1[e], l2[e], l3[e], g_net_error_why,
                                "Please contact our Support Center if you continue to have problems." };
        for (int i = 0; i < 5; i++) {
            if (!rows[i][0]) continue;
            draw_text(view, 0x41, 0x61 + 13 * i, rows[i], 0xFF000000u);
            draw_text(view, 0x40, 0x60 + 13 * i, rows[i], 0xFFE0E0E0u);
        }
        text_face(face);
        return;
    }

    int bg_bright = 1000, ui_alpha = 1000;
    if (st->fade_in > 0) {
        bg_bright = ui_alpha = (FADE_TICKS - st->fade_in) * 50;
    } else if (st->trans > 0) {
        int f = st->trans % 1000;
        ui_alpha = clamp_pm(1000 - f * 1000 / FADE_TICKS);
        if (f > 5) bg_bright = clamp_pm(1000 + (5 - f) * 1000 / 15);
    }

    int16_t bg_tint[3] = { (int16_t)bg_bright, (int16_t)bg_bright, (int16_t)bg_bright };
    if (st->has_title) {
        sf_draw_pattern_tinted(view, &st->title_njp, 0, 0, 0, -1, 1000, bg_tint);
        sf_draw_pattern_tinted(view, &st->title_njp, 4, 0, 0, -1, 1000, bg_tint);
    }

    for (int i = 0; i < NUM_SMOKE; i++) {
        if (!st->has_smoke[i]) continue;
        int nf = sf_caf_chart_length(&st->smoke_caf[i].anims[0].charts[8]);
        if (st->tick >= st->smoke_start[i] && st->tick < st->smoke_start[i] + nf) {
            int frame = st->tick - st->smoke_start[i];
            sf_draw_caf_frame_tinted(view, &st->smoke_caf[i], &st->smoke_njp[i], NULL,
                                     0, 8, frame, SMOKE_POS[i][0], SMOKE_POS[i][1],
                                     0, -1, bg_tint);
        }
    }

    if (st->has_title) {
        static const int BTN_PAT[3] = { 1, 2, 3 };
        for (int b = 0; b < 3; b++) {
            if (!title_btn_available(st, b)) continue;
            int active = (st->title_sel == b);
            int br = active ? 1000 : 500;
            int16_t bt[3] = { (int16_t)br, (int16_t)br, (int16_t)br };
            sf_draw_pattern_tinted(view, &st->title_njp, BTN_PAT[b], 0, 0, -1, ui_alpha, bt);
        }
    }

    uint32_t ver_col = scale_rgb(128, 128, 128, ui_alpha);
    draw_text(view, 8, 460, "User:", ver_col);
    /* the name is HKLM\\SOFTWARE\\Missinglink\\ShadowFlare "User" (0x401282..0x401368); a machine without that key shows the default, 29 dashes */
    draw_text(view, 40, 460, "-----------------------------", ver_col);
    char ver[32];
    snprintf(ver, sizeof ver, "Version %d.%03d.%03d", SF_NET_BUILD_A, sf_net_build_b, SF_NET_BUILD_C);
    draw_text(view, 530, 460, ver, ver_col);

}

/* Text with the engine's +1,+1 black shadow at one alpha (SetStringsPacket's last argument). */
static void card_text(sf_surface *v, int x, int y, const char *t, uint32_t col, int alpha) {
    draw_text_alpha(v, x + 1, y + 1, t, 0xFF000000u, alpha);
    draw_text_alpha(v, x, y, t, col, alpha);
}

/* 0x421e10: a slot card at (sx, sy), `alpha` its opacity, `bright` its brightness (500 unselected,
 * 1000 selected). The colours are the brightness alone: the engine puts `bright * 0xe0 / 1000` in
 * the grey and scales the labels' (0xe0, 0xc0, 0x80) by it. */
static void render_save_card(sf_surface *view, const title_state *st, int i) {
    int sx = (i & 1) * 304 + 32, sy = (i / 2) * 88 + 188;
    int alpha = st->r_card_alpha[i], bright = st->r_card_bright[i];
    int16_t ct[3] = { (int16_t)bright, (int16_t)bright, (int16_t)bright };
    int occupied = i < st->save_count;

    if (st->has_select) {
        sf_draw_pattern_nokey(view, &st->select_njp, 40, sx, sy, -1, alpha, ct);
        sf_draw_pattern_nokey(view, &st->select_njp, 42 + i * 4 + st->r_card_badge[i], sx, sy + 28, -1, alpha, ct);
    }

    int e8 = bright > 1000 ? 0xe0 : (bright * 0xe0 / 1000) & 0xff;
    uint32_t c_val = 0xFF000000u | ((uint32_t)e8 << 16) | ((uint32_t)e8 << 8) | (uint32_t)e8;
    uint32_t c_lbl = 0xFF000000u | ((uint32_t)e8 << 16) | ((uint32_t)(e8 * 0xc0 / 0xe0) << 8) |
                     (uint32_t)(e8 * 0x80 / 0xe0);

    int pf = text_face(0); /* 0x421e10: the card's text is Font00 (MS Mincho) */
    if (!occupied) {
        card_text(view, sx + 39, sy + 12, "No Data", c_val, alpha);
        text_face(pf);
        return;
    }

    const title_save_slot *sl = &st->slots[i];
    char buf[64];

    card_text(view, sx + 39, sy + 12, "Level.", c_lbl, alpha);
    snprintf(buf, sizeof buf, "%d", (int)sl->level);
    card_text(view, sx + 81, sy + 12, buf, c_val, alpha);

    card_text(view, sx + 104, sy + 12, "Job.", c_lbl, alpha);
    card_text(view, sx + 134, sy + 12, job_name(sl->sex, sl->cls), c_val, alpha);

    card_text(view, sx + 200, sy + 12, "Sex.", c_lbl, alpha);
    card_text(view, sx + 230, sy + 12, sl->sex ? "Male" : "Female", c_val, alpha);

    card_text(view, sx + 39, sy + 32, "Name.", c_lbl, alpha);
    card_text(view, sx + 75, sy + 32, sl->name, c_val, alpha);

    card_text(view, sx + 39, sy + 52, "HP.", c_lbl, alpha);
    snprintf(buf, sizeof buf, "%d", (int)sl->hp_max);
    card_text(view, sx + 63, sy + 52, buf, c_val, alpha);

    card_text(view, sx + 100, sy + 52, "MP.", c_lbl, alpha);
    snprintf(buf, sizeof buf, "%d", (int)sl->mp_max);
    card_text(view, sx + 124, sy + 52, buf, c_val, alpha);

    card_text(view, sx + 160, sy + 52, "EXP.", c_lbl, alpha);
    snprintf(buf, sizeof buf, "%d", (int)sl->exp);
    card_text(view, sx + 190, sy + 52, buf, c_val, alpha);
    text_face(pf);
}

/* 0x422e30's drawing, from what saves_tick left in st->r_*. */
static void render_title_saves(sf_surface *view, const title_state *st) {
    int dim = st->dim, ui = st->r_ui;
    int16_t bg_tint[3] = { (int16_t)dim, (int16_t)dim, (int16_t)dim };
    if (st->has_select) {
        sf_draw_pattern_nokey(view, &st->select_njp, 41, 0, 0, -1, 1000, bg_tint);
        sf_draw_pattern_nokey(view, &st->select_njp, 37, 0, 0, -1, dim, bg_tint);
    }

    if (st->save_sel >= 0 && st->save_sel < st->save_count)
        draw_thumb_alpha(view, &st->slots[st->save_sel], THUMB_X, THUMB_Y, dim);
    if (st->has_select)
        sf_draw_pattern_tinted(view, &st->select_njp, 39, 0, 0, -1, 1000, bg_tint);

    for (int i = 0; i < NUM_SLOTS; i++)
        if (st->r_card_drawn[i]) render_save_card(view, st, i);

    if (st->has_select) {
        /* the buttons keep full opacity and fade by brightness (the packet's last three words) */
        int16_t fade[3] = { (int16_t)ui, (int16_t)ui, (int16_t)ui };
        sf_draw_pattern_tinted(view, &st->select_njp, st->r_back ? 3 : 2, 0, 0, -1, 1000, fade);
        sf_draw_pattern_tinted(view, &st->select_njp, st->r_exit ? 1 : 0, 0, 0, -1, 1000, fade);
        if (st->r_ok >= 0) {
            sf_draw_pattern_tinted(view, &st->select_njp, st->r_ok ? 5 : 4, 0, 0, -1, 1000, fade);
            sf_draw_pattern_tinted(view, &st->select_njp, st->r_del ? 13 : 6, 0, 0, -1, 1000, fade);
        }

        if (st->dialog == DLG_DELETE && st->save_sel >= 0 && st->save_sel < st->save_count) {
            sf_draw_pattern_nokey(view, &st->select_njp, 38, 0, 0, -1, 1000, NULL);
            char l1[96];
            snprintf(l1, sizeof l1, "No.%d, %s", st->save_sel + 1, st->slots[st->save_sel].name);
            const char *l2 = "Are you sure you want to delete";
            const char *l3 = "this saved data?";
            /* 0x4228b0: Font00, x = 0x140 - n * 7 / 2 (the engine counts 7 px a letter, one more than
             * the advance, so the lines sit a little left of centre), y 0xbe, 0xd2, 0xe6 */
            int pf = text_face(0);
            win_text(view, 0x140 - (int)strlen(l1) * 7 / 2, 190, l1, 0xFFFFFFFFu);
            win_text(view, 0x140 - (int)strlen(l2) * 7 / 2, 210, l2, 0xFFFFFFFFu);
            win_text(view, 0x140 - (int)strlen(l3) * 7 / 2, 230, l3, 0xFFFFFFFFu);
            text_face(pf);
            sf_draw_pattern(view, &st->select_njp, st->r_yes_no == 1 ? 15 : 14, 0, 0, -1);
            sf_draw_pattern(view, &st->select_njp, st->r_yes_no == 2 ? 17 : 16, 0, 0, -1);
        } else if (st->dialog == DLG_NET) {
            netpage_draw(view, &st->select_njp, &st->np);
        } else if (st->dialog == DLG_MODE) {
            mode_dlg_draw(view, &st->select_njp, &st->mode);
        }
    }
}

static void render_title_frame(sf_surface *s, const title_state *st, const sf_item_bank *items,
                               int draw_cursor, int raw_mx, int raw_my) {
    fill_rect(s, 0, 0, s->w, s->h, 0xFF000000u);
    if (s->w >= TITLE_W && s->h >= TITLE_H) {
        int ox = (s->w - TITLE_W) / 2;
        int oy = (s->h - TITLE_H) / 2;
        sf_surface view = { s->px + (long)oy * s->pitch + ox, TITLE_W, TITLE_H, s->pitch };
        if (st->screen == TS_MAIN) render_title_main(&view, st);
        else render_title_saves(&view, st);
    }
    if (draw_cursor && items && items->has_cursor &&
        raw_mx >= 0 && raw_my >= 0 && raw_mx < s->w && raw_my < s->h) {
        if (st->screen == TS_SAVES) { /* 0x421c50: the cursor is drawn at the page's fade (this[0]) */
            const sf_pattern *cp = items->cursor.npatterns > 0 ? &items->cursor.patterns[0] : NULL;
            int16_t ct[3] = { (int16_t)st->bg0, (int16_t)st->bg0, (int16_t)st->bg0 };
            if (cp) sf_draw_pattern_tinted(s, &items->cursor, 0, raw_mx - cp->rect[0], raw_my - cp->rect[1], -1, 1000, ct);
        } else {
            hud_pattern(s, &items->cursor, 0, raw_mx, raw_my);
        }
    }
}

static void handle_mouse_hover(title_state *st) {
    if (st->screen == TS_SAVES) return;
    if (st->fade_in > 0 || st->trans > 0 || g_net_error_ticks > 0) return;

    if (st->screen == TS_MAIN) {
        int over = -1;
        if (st->has_free_slot && pt_in(st->mx, st->my, 215, 366, 204, 22)) over = 0;
        else if (st->has_saves && pt_in(st->mx, st->my, 216, 391, 203, 21)) over = 1;
        else if (pt_in(st->mx, st->my, 271, 412, 99, 29)) over = 2;

        if (over >= 0) {
            if (!st->mouse_locked || st->mx != st->prev_mx || st->my != st->prev_my) {
                st->mouse_locked = 0;
                st->title_sel = over;
            }
        }
    }
}

static void handle_mouse_click(title_state *st, sf_audio *au) {
    if (st->screen == TS_SAVES) { /* the tick reads it (0x4562f0 polls the buttons once a tick) */
        st->in_click = 1;
        return;
    }
    if (st->fade_in > 0 || st->trans > 0 || g_net_error_ticks > 0) return;

    if (st->screen == TS_MAIN) {
        if (st->has_free_slot && pt_in(st->mx, st->my, 215, 366, 204, 22))
            title_activate_btn(st, 0, au);
        else if (st->has_saves && pt_in(st->mx, st->my, 216, 391, 203, 21))
            title_activate_btn(st, 1, au);
        else if (pt_in(st->mx, st->my, 271, 412, 99, 29))
            title_activate_btn(st, 2, au);
        return;
    }
}

static void handle_key_down(title_state *st, SDL_Keycode key, sf_audio *au) {
    if (st->screen == TS_SAVES) { /* 0x4562f0: only the table's keys, as edges the tick reads */
        if (st->dialog == DLG_NET && netpage_wants_text(&st->np) && !(key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_ESCAPE))
            netpage_key(&st->np, key, (SDL_GetModState() & SDL_KMOD_CTRL) != 0); /* the address box: backspace, paste */
        else if (key == SDLK_UP) st->in_keys |= ST_K_UP;
        else if (key == SDLK_DOWN) st->in_keys |= ST_K_DOWN;
        else if (key == SDLK_LEFT) st->in_keys |= ST_K_LEFT;
        else if (key == SDLK_RIGHT) st->in_keys |= ST_K_RIGHT;
        else if (key == SDLK_ESCAPE) st->in_keys |= ST_K_ESC;
        else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) st->in_keys |= ST_K_ENTER;
        else if (key == SDLK_DELETE) st->in_keys |= ST_K_DEL;
        return;
    }
    if (st->fade_in > 0 || st->trans > 0 || g_net_error_ticks > 0) return;

    if (key == SDLK_UP || key == SDLK_W) {
        title_step_sel(st, -1, au);
    } else if (key == SDLK_DOWN || key == SDLK_S) {
        title_step_sel(st, 1, au);
    } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
        title_activate_btn(st, st->title_sel, au);
    } else if (key == SDLK_ESCAPE) {
        st->title_sel = 2;
        title_activate_btn(st, 2, au);
    }
}

title_action play_title_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex,
                            uint32_t *fb, int sw, int sh, const char *gamedir,
                            const sf_item_bank *items, sf_audio *au,
                            const video_cfg *video, int target_fps,
                            char *out_save, size_t out_save_sz) {
    (void)video;
    title_state *st = calloc(1, sizeof *st);
    if (!st) return TITLE_ACT_EXIT;
    title_init(st, gamedir);

    uint64_t prev_ns = SDL_GetTicksNS();
    int ox = (sw - TITLE_W) / 2;
    int oy = (sh - TITLE_H) / 2;

    while (st->result == TITLE_ACT_NONE) {
        uint64_t now_ns = SDL_GetTicksNS();
        float dt = (float)(now_ns - prev_ns) / 1e9f;
        prev_ns = now_ns;
        if (dt > 0.05f) dt = 0.05f;

        if (replay_menu_begin(win, ren, ox, oy)) {
            g_quit_event = 1;
            st->result = TITLE_ACT_EXIT;
            break;
        }
        float wx_m, wy_m, lx, ly;
        SDL_GetMouseState(&wx_m, &wy_m);
        SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
        st->mx = (int)lx - ox;
        st->my = (int)ly - oy;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                g_quit_event = 1;
                st->result = TITLE_ACT_EXIT;
                break;
            }
            if (ev.type == SDL_EVENT_TEXT_INPUT) {
                if (st->screen == TS_SAVES && st->dialog == DLG_NET) netpage_text(&st->np, ev.text.text);
            } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                handle_key_down(st, ev.key.key, au);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       ev.button.button == SDL_BUTTON_LEFT) {
                SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                st->mx = (int)lx - ox;
                st->my = (int)ly - oy;
                handle_mouse_click(st, au);
            }
        }
        if (st->result != TITLE_ACT_NONE) break;
        {   /* the address box (page 0xc) takes typed text */
            int want = st->screen == TS_SAVES && st->dialog == DLG_NET && netpage_wants_text(&st->np);
            if (want != (int)SDL_TextInputActive(win)) {
                if (want) SDL_StartTextInput(win);
                else SDL_StopTextInput(win);
            }
        }

        handle_mouse_hover(st);
        st->prev_mx = st->mx;
        st->prev_my = st->my;

        st->tick_acc += dt;
        if (st->tick_acc >= SF_TICK_S) { /* one tick a frame, never caught up (RKC_DBFCONTROL's logic thread) */
            st->tick_acc -= SF_TICK_S;
            if (st->tick_acc > SF_TICK_S) st->tick_acc = SF_TICK_S;
            replay_menu_tick();
            title_tick_step(st, au);
        }
        if (st->result != TITLE_ACT_NONE) break;

        audio_update_bgm(au);

        sf_surface s = { fb, sw, sh, sw };
        render_title_frame(&s, st, items, 1, (int)lx, (int)ly);
        if (items && items->has_cursor) {
            if (lx >= 0 && ly >= 0 && lx < sw && ly < sh) SDL_HideCursor();
            else SDL_ShowCursor();
        }
        replay_menu_shot(fb, sw, ox, oy);
        SDL_UpdateTexture(tex, NULL, fb, sw * 4);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        if (target_fps > 0) {
            uint64_t frame_ns = (uint64_t)(1000000000.0 / target_fps);
            uint64_t spent_ns = SDL_GetTicksNS() - now_ns;
            if (spent_ns < frame_ns) SDL_DelayNS(frame_ns - spent_ns);
        }
    }

    title_action res = st->result;
    if (res == TITLE_ACT_LOAD_SAVE && out_save && out_save_sz > 0)
        snprintf(out_save, out_save_sz, "%s", st->result_save);
    title_free(st);
    free(st);
    return res;
}

int play_title_crop(const char *gamedir, int saves, int del_slot,
                    const char *out_png, int sw, int sh) {
    title_state *st = calloc(1, sizeof *st);
    if (!st) return -1;
    title_init(st, gamedir);
    if (saves) {
        enter_saves_screen(st);
        for (int t = 0; t < 45; t++) title_tick_step(st, NULL);
        if (del_slot >= 0 && del_slot < st->save_count) {
            delete_save_slot(st, del_slot);
            for (int t = 0; t < 20; t++) title_tick_step(st, NULL);
        }
    } else {
        for (int t = 0; t < 35; t++) title_tick_step(st, NULL);
    }

    uint32_t *fb = malloc(sizeof(uint32_t) * (size_t)sw * (size_t)sh);
    if (!fb) {
        title_free(st);
        free(st);
        return -1;
    }
    sf_surface s = { fb, sw, sh, sw };
    if (getenv("OPENSF_TITLE_ERROR")) { /* a reference shot of the network error page */
        g_net_error = atoi(getenv("OPENSF_TITLE_ERROR"));
        g_net_error_ticks = 150;
    }
    render_title_frame(&s, st, NULL, 0, -1, -1);

    SDL_Surface *surf = SDL_CreateSurfaceFrom(sw, sh, SDL_PIXELFORMAT_ARGB8888, fb, sw * 4);
    int ok = surf && SDL_SavePNG(surf, out_png);
    SDL_DestroySurface(surf);
    free(fb);
    title_free(st);
    free(st);
    return ok ? 0 : -1;
}

/* --test-title: the Save List page's ticks against what 0x421c50, 0x422e30, 0x4228b0 and 0x424d80
 * do (nothing is deleted; needs one save in the folder). */
int play_title_selftest(const char *gamedir) {
    title_state *st = calloc(1, sizeof *st);
    if (!st) return 1;
    int bad = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL %s\n", msg); bad++; } } while (0)
    title_init(st, gamedir);
    enter_saves_screen(st);
    if (st->save_count < 1) {
        printf("title: no save in the folder, skipped\n");
        title_free(st);
        free(st);
        return 0;
    }
    st->mx = 400;
    st->my = 440;
    for (int t = 0; t < 70; t++) title_tick_step(st, NULL);
    CHECK(st->reveal == 0x40, "cards revealed, idle badge counter 0x40");
    CHECK(st->dim == 1000 && st->input_on, "page undimmed");

    /* Enter opens the mode dialog and dims the page to 440 */
    st->in_keys = ST_K_ENTER;
    title_tick_step(st, NULL);
    CHECK(st->dialog == DLG_MODE && !st->input_on, "Enter opens the mode dialog");
    for (int t = 0; t < 10; t++) title_tick_step(st, NULL);
    CHECK(st->dim == 440, "page dims to 440 behind a dialog");
    st->in_keys = ST_K_DOWN;
    title_tick_step(st, NULL);
    CHECK(st->mode.sel == 1, "DOWN picks SINGLE MODE");
    st->in_keys = ST_K_ESC;
    title_tick_step(st, NULL);
    CHECK(st->dialog == DLG_NONE && st->input_on, "ESC in the dialog is BACK");
    for (int t = 0; t < 10; t++) title_tick_step(st, NULL);
    CHECK(st->dim == 1000, "page undims");

    /* Single: the fade-out, the game at tick 15 after the choice */
    st->in_keys = ST_K_ENTER;
    title_tick_step(st, NULL);
    st->in_keys = ST_K_DOWN;
    title_tick_step(st, NULL);
    st->in_keys = ST_K_ENTER;
    title_tick_step(st, NULL);
    CHECK(st->dialog == DLG_START, "SINGLE MODE starts");
    int t = 0;
    while (st->result == TITLE_ACT_NONE && t < 40) {
        title_tick_step(st, NULL);
        t++;
    }
    CHECK(st->result == TITLE_ACT_LOAD_SAVE && t == 15, "the game starts 15 ticks after the choice");

    /* the delete dialog: UP/LEFT is YES, DOWN/RIGHT is NO, ESC closes */
    st->result = TITLE_ACT_NONE;
    enter_saves_screen(st);
    for (t = 0; t < 70; t++) title_tick_step(st, NULL);
    st->in_keys = ST_K_DEL;
    title_tick_step(st, NULL);
    CHECK(st->dialog == DLG_DELETE && st->sel48 == 1, "Delete opens the confirmation on NO");
    st->in_keys = ST_K_LEFT;
    title_tick_step(st, NULL);
    CHECK(st->sel48 == 0, "LEFT picks YES");
    st->in_keys = ST_K_LEFT;
    title_tick_step(st, NULL);
    CHECK(st->sel48 == 0, "LEFT again stays on YES");
    st->in_keys = ST_K_RIGHT;
    title_tick_step(st, NULL);
    CHECK(st->sel48 == 1, "RIGHT picks NO");
    st->in_keys = ST_K_ESC;
    title_tick_step(st, NULL);
    CHECK(st->dialog == DLG_NONE && st->save_count >= 1, "ESC closes it, nothing deleted");

    /* BACK leaves 23 ticks after the press */
    for (t = 0; t < 12; t++) title_tick_step(st, NULL);
    st->in_keys = ST_K_ESC;
    title_tick_step(st, NULL);
    CHECK(st->trans == 1000, "ESC starts the fade");
    for (t = 0; t < 22; t++) title_tick_step(st, NULL);
    CHECK(st->screen == TS_SAVES, "still on the list 22 ticks later");
    title_tick_step(st, NULL);
    CHECK(st->screen == TS_MAIN, "the title 23 ticks after the press");

    /* a double click: two presses within 10 ticks on one spot open the dialog, 11 do not */
    enter_saves_screen(st);
    for (t = 0; t < 70; t++) title_tick_step(st, NULL);
    st->mx = 42;
    st->my = 198;
    st->in_click = 1;
    title_tick_step(st, NULL);
    for (t = 0; t < 8; t++) title_tick_step(st, NULL);
    st->in_click = 1;
    title_tick_step(st, NULL);
    CHECK(st->dialog == DLG_MODE, "a second press 9 ticks later is a double click");
    enter_saves_screen(st);
    for (t = 0; t < 70; t++) title_tick_step(st, NULL);
    st->mx = 42;
    st->my = 198;
    st->in_click = 1;
    title_tick_step(st, NULL);
    for (t = 0; t < 10; t++) title_tick_step(st, NULL);
    st->in_click = 1;
    title_tick_step(st, NULL);
    CHECK(st->dialog == DLG_NONE, "a second press 11 ticks later is not");
#undef CHECK
    printf(bad ? "title: %d FAILED\n" : "title: ALL PASS\n", bad);
    title_free(st);
    free(st);
    return bad ? 1 : 0;
}
