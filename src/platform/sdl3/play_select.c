#include "play_select.h"
#include "newchar.h"
#include "play_mode.h"
#include "play_replay.h"
#include "play_netpage.h"
#include "play_net.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

enum { DLG_MODE = 10, DLG_START = 0x14 };

enum {
    SEL_W = 640,
    SEL_H = 480,
    FADE_TICKS = 20,
    SLIDE_TICKS = 20,
    SLIDE_DX = 97, /* 0x61 px portrait shift toward center */
    BOX_X = 190,   /* 0xbe */
    BOX_Y = 407,   /* 0x197 */
    BOX_W = 130,   /* 0x82 */
    BOX_H = 20,    /* 12 + 8 */
};

typedef enum {
    SEL_PHASE_SEX = 0,
    SEL_PHASE_NAME = 1,
} select_phase;

typedef struct {
    char gamedir[1024];
    sf_upd select_njp;
    int has_select;

    select_phase phase;
    int fade_in;
    int trans;        /* +0xc: 1000.. Back (leaves at 1022), 2000.. Exit (2022), 0x1392.. the game (0x13a0) */
    int slide_trans;  /* 0x482da0: 1000..1020 slide to center, 2000..2020 slide back; 999 = chosen this tick */
    int slide_shown;  /* the value this tick drew (0x423ca0 draws the counter, then counts it) */
    int tick;

    int sex_sel;      /* 0 = left (Male, sex=1), 1 = right (Female, sex=0) */
    int chosen_sex;   /* 1 = Male, 0 = Female */
    char name[SF_NEWCHAR_MAX_NAME + 1];
    int name_len;
    int cursor;
    int text_input_on;
    SDL_Window *win;
    const sf_item_bank *items;

    /* the page's own fields, as 0x423ca0 keeps them */
    int bg0;            /* this[0] */
    int dim;            /* this[1]: the page behind a dialog dims to 440 */
    int input_on;       /* +0x18 */
    int dialog;         /* +0x28: 0 none (sex), 10 mode dialog, 0x14 starting the game */
    mode_dlg mode;
    netpage np;         /* ONLINE MODE's pages (dialog 0xb) */
    int lock;           /* +0x60 */
    int in_click;
    unsigned in_keys;
    int r_ui;           /* lVar13, the page's fade */
    int pending_slot;   /* the free slot the character will take */
    char error_msg[128];

    int mx, my;
    int prev_mx, prev_my;
    int mouse_locked;

    float tick_acc;
    select_action result;
    char result_save[2048];
} select_state;

static int clamp_pm(int v) {
    return v < 0 ? 0 : (v > 1000 ? 1000 : v);
}

static void blend_rect(sf_surface *s, int x, int y, int w, int h,
                       uint8_t cr, uint8_t cg, uint8_t cb, int alpha) {
    if (alpha <= 0) return;
    if (alpha > 1000) alpha = 1000;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > s->w ? s->w : x + w;
    int y1 = y + h > s->h ? s->h : y + h;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = s->px + (long)py * s->pitch;
        for (int px = x0; px < x1; px++) {
            uint32_t dst = row[px];
            uint32_t r = (uint32_t)sf_blend_ch((int)((dst >> 16) & 255u), cr, alpha);
            uint32_t g = (uint32_t)sf_blend_ch((int)((dst >> 8) & 255u), cg, alpha);
            uint32_t b = (uint32_t)sf_blend_ch((int)(dst & 255u), cb, alpha);
            row[px] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
}

static int ensure_dir(const char *path) {
#ifdef _WIN32
    if (_mkdir(path) == 0 || errno == EEXIST) return 0;
#else
    if (mkdir(path, 0755) == 0 || errno == EEXIST) return 0;
#endif
    return -1;
}

static void set_text_input(select_state *st, SDL_Window *win, int on) {
    if (!win || st->text_input_on == on) return;
    if (on) SDL_StartTextInput(win);
    else SDL_StopTextInput(win);
    st->text_input_on = on;
}

static int load_select_assets(select_state *st) {
    char pdir[1536], path[2048];
    snprintf(pdir, sizeof pdir, "%s/System/Select/Pattern", st->gamedir);
    if (!sf_path_ci(path, sizeof path, pdir, "Select.njp") ||
        sf_upd_load(&st->select_njp, path) != 0)
        return -1;
    st->has_select = 1;
    return 0;
}

static void select_free(select_state *st) {
    if (st->has_select) {
        sf_upd_free(&st->select_njp);
        st->has_select = 0;
    }
}

static void select_load_bgm_if_needed(sf_audio *au, const char *gamedir) {
    if (!au || !au->dev || au->bgm.count > 0) return;
    char dir[1536], path[2048];
    snprintf(dir, sizeof dir, "%s/System/Title/Music", gamedir);
    if (!sf_path_ci(path, sizeof path, dir, "BGM00.Voc") ||
        sf_voc_load(&au->bgm, path) != 0 || au->bgm.count <= 0)
        return;

    const sf_voc_clip *c = &au->bgm.clips[0];
    SDL_AudioSpec spec;
    spec.format = c->bits == 16 ? SDL_AUDIO_S16 : SDL_AUDIO_U8;
    spec.channels = (int)c->channels;
    spec.freq = (int)c->sample_rate;
    au->bgm_stream = SDL_CreateAudioStream(&spec, NULL);
    if (!au->bgm_stream) return;
    SDL_SetAudioStreamGain(au->bgm_stream, au->bgm_vol);
    SDL_BindAudioStream(au->dev, au->bgm_stream);
    SDL_PutAudioStreamData(au->bgm_stream, c->pcm, (int)c->size);
}

static int select_init(select_state *st, const char *gamedir) {
    memset(st, 0, sizeof *st);
    snprintf(st->gamedir, sizeof st->gamedir, "%s", gamedir);
    if (load_select_assets(st) != 0) return -1;
    st->phase = SEL_PHASE_SEX;
    st->fade_in = FADE_TICKS;
    st->chosen_sex = 1;
    st->mouse_locked = 1;
    st->input_on = 1; /* 0x421a00 */
    st->lock = 1;
    return 0;
}

static void enter_name_phase(select_state *st, int sex_idx, sf_audio *au, SDL_Window *win) {
    st->sex_sel = sex_idx;
    st->chosen_sex = (sex_idx == 0) ? 1 : 0;
    st->phase = SEL_PHASE_NAME;
    st->slide_trans = 999; /* 0x423ca0 sets 1000 after this tick's draw: the slide's frame 0 is drawn on the next tick */
    st->mouse_locked = 1;
    st->error_msg[0] = '\0';
    if (au) audio_play_sfx(au, 0x37, 1.0f);
    set_text_input(st, win, 1);
}

static void cancel_name_phase(select_state *st, sf_audio *au, SDL_Window *win) {
    st->phase = SEL_PHASE_SEX;
    st->slide_trans = 2000;
    st->sex_sel = 0; /* 0x423ca0: ESC puts the highlight back on the man (+0x48 = 0), whoever was chosen */
    st->mouse_locked = 1;
    st->error_msg[0] = '\0';
    set_text_input(st, win, 0);
    if (au) audio_play_sfx(au, 0x37, 1.0f);
}

/* OK on a name (0x423ca0): the slot's old thumbnail goes, the mode dialog opens over the page. The
 * character itself is made when SINGLE MODE is chosen. */
static void confirm_name(select_state *st, sf_audio *au) {
    if (st->name_len <= 0 || st->trans != 0 || !st->input_on) return;

    char save_dir[1536];
    if (!sf_path_ci(save_dir, sizeof save_dir, st->gamedir, "Save")) {
        snprintf(save_dir, sizeof save_dir, "%s/Save", st->gamedir);
        if (ensure_dir(save_dir) != 0) {
            snprintf(st->error_msg, sizeof st->error_msg, "Cannot create Save directory.");
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            return;
        }
    }

    int slot = sf_newchar_find_free_slot(save_dir);
    if (slot < 0) {
        snprintf(st->error_msg, sizeof st->error_msg, "All 6 save slots are full.");
        if (au) audio_play_sfx(au, 0x37, 1.0f);
        return;
    }
    st->pending_slot = slot;

    char bmp_name[32], bmp_path[2048];
    snprintf(bmp_name, sizeof bmp_name, "%04d.Bmp", slot);
    if (sf_path_ci(bmp_path, sizeof bmp_path, save_dir, bmp_name))
        remove(bmp_path);

    set_text_input(st, st->win, 0);
    st->dialog = DLG_MODE;
    mode_dlg_open(&st->mode);
    st->input_on = 0;
    st->lock = 1;
    if (au) audio_play_sfx(au, 0x37, 1.0f);
}

/* SINGLE MODE: writes the new character. Returns 0 when it could not. */
static int create_character(select_state *st) {
    char save_dir[1536];
    if (!sf_path_ci(save_dir, sizeof save_dir, st->gamedir, "Save"))
        snprintf(save_dir, sizeof save_dir, "%s/Save", st->gamedir);
    char ssv_path[2048];
    snprintf(ssv_path, sizeof ssv_path, "%s/%04d.Ssv", save_dir, st->pending_slot);
    const sf_item_bank *items = st->items;
    const sf_tbd *tbd = (items && items->has_tbd) ? &items->tbd : NULL;
    const sf_ibn *ibn = (items && items->has_ibn) ? &items->ibn : NULL;
    if (sf_newchar_write_file(ssv_path, st->name, st->chosen_sex, tbd, ibn) != 0) {
        snprintf(st->error_msg, sizeof st->error_msg, "Failed to create save file.");
        return 0;
    }
    snprintf(st->result_save, sizeof st->result_save, "%s", ssv_path);
    return 1;
}

/* 0x421c50 and 0x423ca0: the fades, the slide, the mode dialog. */
static void select_tick_step(select_state *st, sf_audio *au) {
    unsigned keys = st->in_keys;
    int click = st->in_click;
    st->in_keys = 0;
    st->in_click = 0;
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

    int c = st->trans;
    if (c == 0x3fe) { /* 1022 */
        st->result = SELECT_ACT_BACK;
        return;
    }
    if (c == 0x7e6) { /* 2022 */
        st->result = SELECT_ACT_EXIT;
        return;
    }
    if (c > 0) st->trans = ++c;
    if (st->bg0 < st->dim) st->dim = st->bg0;
    int ui;
    if (st->fade_in == 0) {
        ui = 1000;
        if (c != 0) {
            ui = 1000 - ((c % 1000) * 1000) / 20;
            if (ui < 0) ui = 0;
        }
        if (c % 1000 > 5) st->bg0 = ((5 - c % 1000) * 1000) / 15 + 1000;
        if (st->bg0 < 0) st->bg0 = 0;
        if (st->bg0 < st->dim) st->dim = st->bg0;
        if (st->dim < ui) ui = st->dim;
    } else {
        ui = st->dim;
    }
    st->r_ui = ui;

    st->slide_shown = st->slide_trans;
    if (st->fade_in == 0 && st->slide_trans > 0) /* 1020 and 2020 are drawn (0x4241b3, 0x424731), then cleared */
        st->slide_trans = st->slide_trans == 1020 || st->slide_trans == 2020 ? 0 : st->slide_trans + 1;
    st->tick++;

    if (st->dialog == DLG_MODE) {
        int r = mode_dlg_tick(&st->mode, st->mx, st->my, click, keys, st->lock, au);
        if (r == MODE_ONLINE) {
            netpage_open(&st->np);
            st->dialog = 0xb;
            st->lock = 1;
        } else if (r == MODE_SINGLE) {
            g_net_req.mode = 0;
            if (create_character(st)) {
                st->dialog = DLG_START;
            } else { /* no file, back to the name */
                st->dialog = 0;
                st->input_on = 1;
                set_text_input(st, st->win, 1);
            }
            st->lock = 1;
        } else if (r == MODE_BACK) {
            st->dialog = 0;
            st->input_on = 1;
            st->lock = 1;
            set_text_input(st, st->win, 1);
        }
    } else if (st->dialog == 0xb) {
        char ip[16] = "";
        int nr = netpage_tick(&st->np, st->mx, st->my, click, (keys & MK_UP ? NK_UP : 0) | (keys & MK_DOWN ? NK_DOWN : 0) |
                              (keys & MK_ESC ? NK_ESC : 0) | (keys & MK_ENTER ? NK_ENTER : 0), st->lock, au, ip);
        if (nr == NP_HOST || nr == NP_JOIN) {
            g_net_req.mode = nr == NP_HOST ? 1 : 2;
            snprintf(g_net_req.ip, sizeof g_net_req.ip, "%s", ip);
            if (create_character(st)) {
                st->dialog = DLG_START;
            } else { /* no file, back to the name */
                st->dialog = 0;
                st->input_on = 1;
                set_text_input(st, st->win, 1);
            }
            st->lock = 1;
        } else if (nr == NP_BACK) {
            mode_dlg_open(&st->mode);
            st->dialog = DLG_MODE;
            st->lock = 1;
        }
    } else if (st->dialog == DLG_START) {
        if (st->trans == 0) st->trans = 0x1392;
        if (st->trans == 0x13a0) st->result = SELECT_ACT_CONFIRM;
    }
    st->lock = 0;
}

static void render_select_view(sf_surface *view, const select_state *st) {
    int bg_bright = st->dim, ui_alpha = st->r_ui;

    int16_t bg_tint[3] = { (int16_t)bg_bright, (int16_t)bg_bright, (int16_t)bg_bright };
    int16_t full[3] = { 1000, 1000, 1000 };
    if (st->has_select) {
        sf_draw_pattern_nokey(view, &st->select_njp, 41, 0, 0, -1, 1000, bg_tint);
        sf_draw_pattern_nokey(view, &st->select_njp, 36, 0, 0, -1, 1000, bg_tint);
    }

    int can_act = st->input_on && st->trans == 0;
    int hov_back = st->trans >= 1000 && st->trans < 2000;
    int hov_exit = st->trans >= 2000 && st->trans < 3000;
    if (can_act) {
        hov_back = pt_in(st->mx, st->my, 393, 451, 73, 12);
        hov_exit = pt_in(st->mx, st->my, 576, 8, 57, 12);
    }
    if (st->has_select) { /* full opacity, the fade is the brightness (the packet's last three words) */
        int16_t fade[3] = { (int16_t)ui_alpha, (int16_t)ui_alpha, (int16_t)ui_alpha };
        sf_draw_pattern_tinted(view, &st->select_njp, hov_back ? 3 : 2, 0, 0, -1, 1000, fade);
        sf_draw_pattern_tinted(view, &st->select_njp, hov_exit ? 1 : 0, 0, 0, -1, 1000, fade);
    }

    int slide_f = 0;
    if (st->slide_shown == 999)
        slide_f = 0; /* the choosing tick still draws the two portraits */
    else if (st->slide_shown >= 1000 && st->slide_shown < 2000)
        slide_f = st->slide_shown - 1000;
    else if (st->slide_shown >= 2000 && st->slide_shown < 3000)
        slide_f = SLIDE_TICKS - (st->slide_shown - 2000);
    else if (st->phase == SEL_PHASE_NAME)
        slide_f = SLIDE_TICKS;

    if (st->has_select) {
        if (slide_f == 0) {
            int male_pat = (st->sex_sel == 0) ? 8 : 7;
            int fem_pat = (st->sex_sel == 1) ? 10 : 9;
            sf_draw_pattern_tinted(view, &st->select_njp, male_pat, 0, 0, -1, ui_alpha, full);
            sf_draw_pattern_tinted(view, &st->select_njp, 11, 0, 0, -1, ui_alpha / 2, full);
            sf_draw_pattern_tinted(view, &st->select_njp, fem_pat, 0, 0, -1, ui_alpha, full);
            sf_draw_pattern_tinted(view, &st->select_njp, 12, 0, 0, -1, ui_alpha / 2, full);
            sf_draw_pattern_tinted(view, &st->select_njp, 34, 0, 0, -1, 1000, bg_tint);
        } else {
            int dx = slide_f * SLIDE_DX / SLIDE_TICKS;
            int other_alpha = clamp_pm((1000 - slide_f * 1000 / SLIDE_TICKS) * ui_alpha / 1000);
            if (st->chosen_sex == 1) {
                if (other_alpha > 0) {
                    sf_draw_pattern_tinted(view, &st->select_njp, 9, 0, 0, -1, other_alpha, full);
                    sf_draw_pattern_tinted(view, &st->select_njp, 12, 0, 0, -1, other_alpha / 2, full);
                }
                sf_draw_pattern_tinted(view, &st->select_njp, 8, dx, 0, -1, ui_alpha, full);
                sf_draw_pattern_tinted(view, &st->select_njp, 11, dx, 0, -1, ui_alpha / 2, full);
            } else {
                if (other_alpha > 0) {
                    sf_draw_pattern_tinted(view, &st->select_njp, 7, 0, 0, -1, other_alpha, full);
                    sf_draw_pattern_tinted(view, &st->select_njp, 11, 0, 0, -1, other_alpha / 2, full);
                }
                sf_draw_pattern_tinted(view, &st->select_njp, 10, -dx, 0, -1, ui_alpha, full);
                sf_draw_pattern_tinted(view, &st->select_njp, 12, -dx, 0, -1, ui_alpha / 2, full);
            }
            int lbl_pat = (st->phase == SEL_PHASE_NAME) ? 35 : 34;
            sf_draw_pattern_tinted(view, &st->select_njp, lbl_pat, 0, 0, -1, 1000, bg_tint);
        }
    }

    if (st->phase == SEL_PHASE_NAME && st->trans == 0) {
        int box_alpha = 500 * ui_alpha / 1000;
        if (st->dialog == 0) {
            blend_rect(view, BOX_X, BOX_Y, BOX_W, BOX_H, 128, 128, 128, box_alpha); /* 0x424d80: fill (0x80,0x80,0x80) at 500, as the harness shows */
            /* 0x456bb0 draws the caret cell (6 x 12 at box + 4 + 6 x caret) whenever the box has one: no blink */
            int cx = BOX_X + 4 + st->cursor * 6;
            if (cx + 6 <= BOX_X + BOX_W - 4)
                blend_rect(view, cx, BOX_Y + 4, 6, 12, 0, 0, 255, box_alpha); /* the caret cell is blue (0,0,0xff) at 500 */
        }

        /* 0x423ca0: Font00 at (0xc2, 0x19b) = (BOX_X + 4, BOX_Y + 4), black at +1, +1; with a dialog
         * open the committed name stands there without the box */
        int pf = text_face(0);
        draw_text_alpha(view, BOX_X + 5, BOX_Y + 5, st->name, 0xFF000000u, ui_alpha);
        draw_text_alpha(view, BOX_X + 4, BOX_Y + 4, st->name, 0xFFFFFFFFu, ui_alpha);
        text_face(pf);

        if (st->has_select && (st->name_len > 0 || st->dialog)) {
            int hov_ok = can_act && !st->dialog && pt_in(st->mx, st->my, 567, 451, 37, 12);
            int16_t fade[3] = { (int16_t)ui_alpha, (int16_t)ui_alpha, (int16_t)ui_alpha };
            sf_draw_pattern_tinted(view, &st->select_njp, hov_ok ? 5 : 4, 0, 0, -1, 1000, fade);
        }
        if (st->error_msg[0] && !st->dialog)
            win_text(view, 320 - text_px_width(st->error_msg) / 2, 434, st->error_msg, 0xFFFF8080u);
    }
    if (st->has_select && st->dialog == DLG_MODE) mode_dlg_draw(view, &st->select_njp, &st->mode);
    if (st->has_select && st->dialog == 0xb) netpage_draw(view, &st->select_njp, &st->np);
}

static void render_select_frame(sf_surface *s, const select_state *st, const sf_item_bank *items,
                                int draw_cursor, int raw_mx, int raw_my) {
    fill_rect(s, 0, 0, s->w, s->h, 0xFF000000u);
    if (s->w >= SEL_W && s->h >= SEL_H) {
        int ox = (s->w - SEL_W) / 2;
        int oy = (s->h - SEL_H) / 2;
        sf_surface view = { s->px + (long)oy * s->pitch + ox, SEL_W, SEL_H, s->pitch };
        render_select_view(&view, st);
    }
    if (draw_cursor && items && items->has_cursor &&
        raw_mx >= 0 && raw_my >= 0 && raw_mx < s->w && raw_my < s->h) {
        if (1) { /* 0x421c50: the cursor is drawn at the page's fade (this[0]) */
            const sf_pattern *cp = items->cursor.npatterns > 0 ? &items->cursor.patterns[0] : NULL;
            int16_t ct[3] = { (int16_t)st->bg0, (int16_t)st->bg0, (int16_t)st->bg0 };
            if (cp) sf_draw_pattern_tinted(s, &items->cursor, 0, raw_mx - cp->rect[0], raw_my - cp->rect[1], -1, 1000, ct);
        } else {
            hud_pattern(s, &items->cursor, 0, raw_mx, raw_my);
        }
    }
}

/* The original's mouse choice makes no sound (only the keys do, 0x423ca0). */
static void handle_mouse_hover(select_state *st, sf_audio *au) {
    (void)au;
    if (st->trans > 0 || st->slide_trans > 0 || !st->input_on || st->dialog) return;
    if (st->phase != SEL_PHASE_SEX) return;

    int over = -1;
    if (pt_in(st->mx, st->my, 168, 107, 135, 272)) over = 0;
    else if (pt_in(st->mx, st->my, 390, 107, 100, 268)) over = 1;

    if (over >= 0 && (!st->mouse_locked || st->mx != st->prev_mx || st->my != st->prev_my)) {
        st->mouse_locked = 0;
        st->sex_sel = over;
    }
}

static void handle_mouse_click(select_state *st, const sf_item_bank *items,
                               sf_audio *au, SDL_Window *win) {
    (void)items;
    if (st->dialog == 0xb) { st->in_click = 1; return; }
    if (st->dialog == DLG_MODE) { /* the tick reads it */
        st->in_click = 1;
        return;
    }
    if (st->trans > 0 || !st->input_on || st->dialog) return;

    if (pt_in(st->mx, st->my, 393, 451, 73, 12)) {
        if (st->phase == SEL_PHASE_NAME) {
            cancel_name_phase(st, au, win);
        } else {
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            st->trans = 1000;
        }
        return;
    }
    if (pt_in(st->mx, st->my, 576, 8, 57, 12)) {
        set_text_input(st, win, 0);
        if (au) audio_play_sfx(au, 0x37, 1.0f);
        st->trans = 2000;
        return;
    }

    if (st->phase == SEL_PHASE_SEX) {
        if (st->slide_trans > 0) return;
        if (pt_in(st->mx, st->my, 168, 107, 135, 272))
            enter_name_phase(st, 0, au, win);
        else if (pt_in(st->mx, st->my, 390, 107, 100, 268))
            enter_name_phase(st, 1, au, win);
        return;
    }

    if (st->name_len > 0 && pt_in(st->mx, st->my, 567, 451, 37, 12))
        confirm_name(st, au);
}

static void handle_text_input(select_state *st, const char *txt) {
    if (st->dialog == 0xb) { if (txt) netpage_text(&st->np, txt); return; }
    if (st->trans > 0 || !st->input_on || st->dialog) return;
    if (st->phase != SEL_PHASE_NAME || !txt) return;

    for (const unsigned char *p = (const unsigned char *)txt; *p; p++) {
        if (*p < 0x20 || *p > 0x7e) continue;
        if (st->name_len >= SF_NEWCHAR_MAX_NAME) break;
        memmove(st->name + st->cursor + 1, st->name + st->cursor,
                (size_t)(st->name_len - st->cursor + 1));
        st->name[st->cursor++] = (char)*p;
        st->name_len++;
        st->error_msg[0] = '\0';
    }
}

static void handle_key_down(select_state *st, SDL_Keycode key, const sf_item_bank *items,
                            sf_audio *au, SDL_Window *win) {
    (void)items;
    if (st->dialog == 0xb) { /* ONLINE MODE: the address box takes backspace and paste, the rest are edges */
        if (netpage_wants_text(&st->np) && !(key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_ESCAPE))
            netpage_key(&st->np, key, (SDL_GetModState() & SDL_KMOD_CTRL) != 0);
        else if (key == SDLK_UP) st->in_keys |= MK_UP;
        else if (key == SDLK_DOWN) st->in_keys |= MK_DOWN;
        else if (key == SDLK_ESCAPE) st->in_keys |= MK_ESC;
        else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) st->in_keys |= MK_ENTER;
        return;
    }
    if (st->dialog == DLG_MODE) { /* 0x424d80: arrows, ESC and Enter as edges for the tick */
        if (key == SDLK_UP) st->in_keys |= MK_UP;
        else if (key == SDLK_DOWN) st->in_keys |= MK_DOWN;
        else if (key == SDLK_ESCAPE) st->in_keys |= MK_ESC;
        else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) st->in_keys |= MK_ENTER;
        return;
    }
    if (st->trans > 0 || !st->input_on || st->dialog) return;

    if (st->phase == SEL_PHASE_SEX) {
        if (key == SDLK_ESCAPE) {
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            st->trans = 1000;
            return;
        }
        if (st->fade_in > 0 || st->slide_trans > 0) return;
        /* keys 4 and 6 (up, left) pick the left portrait, 5 and 7 the right one, 0x3a when it changes */
        int want = (key == SDLK_UP || key == SDLK_LEFT) ? 0 : (key == SDLK_DOWN || key == SDLK_RIGHT) ? 1 : -1;
        if (want >= 0) {
            st->mouse_locked = 1;
            if (st->sex_sel != want) {
                st->sex_sel = want;
                if (au) audio_play_sfx(au, 0x3a, 1.0f);
            }
        } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            enter_name_phase(st, st->sex_sel, au, win);
        }
        return;
    }

    if (key == SDLK_ESCAPE) {
        cancel_name_phase(st, au, win);
    } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        if (st->name_len > 0) confirm_name(st, au);
    } else if (key == SDLK_BACKSPACE) {
        if (st->cursor > 0) {
            int w = sf_text_width_before(st->name, st->cursor);
            memmove(st->name + st->cursor - w, st->name + st->cursor,
                    (size_t)(st->name_len - st->cursor + 1));
            st->cursor -= w;
            st->name_len -= w;
            st->error_msg[0] = '\0';
        }
    } else if (key == SDLK_DELETE) {
        if (st->cursor < st->name_len) {
            int w = sf_text_width_at(st->name, st->cursor);
            if (w > st->name_len - st->cursor) w = st->name_len - st->cursor;
            memmove(st->name + st->cursor, st->name + st->cursor + w,
                    (size_t)(st->name_len - st->cursor - w + 1));
            st->name_len -= w;
            st->error_msg[0] = '\0';
        }
    } else if (key == SDLK_LEFT) {
        if (st->cursor > 0) st->cursor -= sf_text_width_before(st->name, st->cursor);
    } else if (key == SDLK_RIGHT) {
        if (st->cursor < st->name_len) {
            st->cursor += sf_text_width_at(st->name, st->cursor);
            if (st->cursor > st->name_len) st->cursor = st->name_len;
        }
    } else if (key == SDLK_HOME) {
        st->cursor = 0;
    } else if (key == SDLK_END) {
        st->cursor = st->name_len;
    }
}

select_action play_select_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex,
                              uint32_t *fb, int sw, int sh, const char *gamedir,
                              const sf_item_bank *items, sf_audio *au,
                              const video_cfg *video, int target_fps,
                              char *out_save, size_t out_save_sz) {
    (void)video;
    select_state *st = calloc(1, sizeof *st);
    if (!st) return SELECT_ACT_EXIT;
    if (select_init(st, gamedir) != 0) {
        free(st);
        return SELECT_ACT_BACK;
    }
    st->win = win;
    st->items = items;
    select_load_bgm_if_needed(au, gamedir);

    uint64_t prev_ns = SDL_GetTicksNS();
    int ox = (sw - SEL_W) / 2;
    int oy = (sh - SEL_H) / 2;

    while (st->result == SELECT_ACT_NONE) {
        uint64_t now_ns = SDL_GetTicksNS();
        float dt = (float)(now_ns - prev_ns) / 1e9f;
        prev_ns = now_ns;
        if (dt > 0.05f) dt = 0.05f;

        if (replay_menu_begin(win, ren, ox, oy)) {
            g_quit_event = 1;
            st->result = SELECT_ACT_EXIT;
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
                st->result = SELECT_ACT_EXIT;
                break;
            }
            if (ev.type == SDL_EVENT_TEXT_INPUT) {
                handle_text_input(st, ev.text.text);
            } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                if (!ev.key.repeat || (st->phase == SEL_PHASE_NAME && !st->dialog))
                    handle_key_down(st, ev.key.key, items, au, win);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       ev.button.button == SDL_BUTTON_LEFT) {
                SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                st->mx = (int)lx - ox;
                st->my = (int)ly - oy;
                handle_mouse_click(st, items, au, win);
            }
        }
        if (st->result != SELECT_ACT_NONE) break;
        if (st->dialog == 0xb) set_text_input(st, win, netpage_wants_text(&st->np));

        handle_mouse_hover(st, au);
        st->prev_mx = st->mx;
        st->prev_my = st->my;

        st->tick_acc += dt;
        if (st->tick_acc >= SF_TICK_S) { /* one tick a frame, never caught up (RKC_DBFCONTROL's logic thread) */
            st->tick_acc -= SF_TICK_S;
            if (st->tick_acc > SF_TICK_S) st->tick_acc = SF_TICK_S;
            replay_menu_tick();
            select_tick_step(st, au);
        }
        if (st->result != SELECT_ACT_NONE) break;

        audio_update_bgm(au);

        sf_surface s = { fb, sw, sh, sw };
        render_select_frame(&s, st, items, 1, (int)lx, (int)ly);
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

    set_text_input(st, win, 0);
    select_action res = st->result;
    if (res == SELECT_ACT_CONFIRM && out_save && out_save_sz > 0)
        snprintf(out_save, out_save_sz, "%s", st->result_save);
    select_free(st);
    free(st);
    return res;
}

int play_select_crop(const char *gamedir, const char *out_png, int sw, int sh) {
    select_state *st = calloc(1, sizeof *st);
    if (!st) return -1;
    if (select_init(st, gamedir) != 0) {
        free(st);
        return -1;
    }
    for (int t = 0; t < 35; t++) select_tick_step(st, NULL);

    uint32_t *fb = malloc(sizeof(uint32_t) * (size_t)sw * (size_t)sh);
    if (!fb) {
        select_free(st);
        free(st);
        return -1;
    }
    sf_surface s = { fb, sw, sh, sw };
    render_select_frame(&s, st, NULL, 0, -1, -1);

    SDL_Surface *surf = SDL_CreateSurfaceFrom(sw, sh, SDL_PIXELFORMAT_ARGB8888, fb, sw * 4);
    int ok = surf && SDL_SavePNG(surf, out_png);
    SDL_DestroySurface(surf);
    free(fb);
    select_free(st);
    free(st);
    return ok ? 0 : -1;
}

/* --test-select: the Character Creation page against 0x423ca0 and the mode dialog 0x424d80. It
 * writes one character into the first free slot of the folder's Save/ and removes it again. */
int play_select_selftest(const char *gamedir) {
    select_state *st = calloc(1, sizeof *st);
    if (!st) return 1;
    int bad = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL %s\n", msg); bad++; } } while (0)
    if (select_init(st, gamedir) != 0) {
        printf("select: no Select.njp, skipped\n");
        free(st);
        return 0;
    }
    sf_item_bank ib;
    item_bank_init(&ib, gamedir);
    st->items = &ib;
    for (int t = 0; t < 25; t++) select_tick_step(st, NULL);
    st->mx = 200;
    st->my = 200;
    handle_mouse_click(st, NULL, NULL, NULL);
    CHECK(st->phase == SEL_PHASE_NAME && st->chosen_sex == 1, "the left portrait is male");
    handle_text_input(st, "Zed");
    CHECK(st->name_len == 3, "the name is typed during the slide");
    /* the original's page.log (0x482da0): the choosing tick draws the portraits, the next draws slide frame 0,
     * the 21st after it draws 1020 (the whole shift) and clears the counter */
    select_tick_step(st, NULL);
    CHECK(st->slide_shown == 999 && st->slide_trans == 1000, "the choosing tick does not slide");
    for (int t = 0; t < 21; t++) select_tick_step(st, NULL);
    CHECK(st->slide_shown == 1020 && st->slide_trans == 0, "the slide ends 21 ticks after the choice");
    for (int t = 0; t < 3; t++) select_tick_step(st, NULL);
    handle_key_down(st, SDLK_RETURN, NULL, NULL, NULL);
    CHECK(st->dialog == DLG_MODE && !st->input_on, "Enter opens the mode dialog");
    char probe[2048];
    snprintf(probe, sizeof probe, "%s", st->result_save);
    CHECK(probe[0] == 0, "no character file before SINGLE MODE");
    select_tick_step(st, NULL);
    handle_key_down(st, SDLK_DOWN, NULL, NULL, NULL);
    select_tick_step(st, NULL);
    CHECK(st->mode.sel == 1, "DOWN picks SINGLE MODE");
    handle_key_down(st, SDLK_ESCAPE, NULL, NULL, NULL);
    select_tick_step(st, NULL);
    CHECK(st->dialog == 0 && st->input_on && st->phase == SEL_PHASE_NAME, "BACK returns to the name");
    for (int t = 0; t < 10; t++) select_tick_step(st, NULL);
    handle_key_down(st, SDLK_RETURN, NULL, NULL, NULL);
    select_tick_step(st, NULL);
    handle_key_down(st, SDLK_DOWN, NULL, NULL, NULL);
    select_tick_step(st, NULL);
    handle_key_down(st, SDLK_RETURN, NULL, NULL, NULL);
    select_tick_step(st, NULL);
    CHECK(st->dialog == DLG_START && st->result_save[0], "SINGLE MODE makes the character");
    int t = 0;
    while (st->result == SELECT_ACT_NONE && t < 40) {
        select_tick_step(st, NULL);
        t++;
    }
    CHECK(st->result == SELECT_ACT_CONFIRM && t == 15, "the game starts 15 ticks after the choice");
    if (st->result_save[0]) remove(st->result_save);
    item_bank_free(&ib);

    /* BACK from the sex page: gone 23 ticks after the press */
    memset(st, 0, sizeof *st);
    select_init(st, gamedir);
    for (t = 0; t < 25; t++) select_tick_step(st, NULL);
    handle_key_down(st, SDLK_ESCAPE, NULL, NULL, NULL);
    CHECK(st->trans == 1000, "ESC starts the fade");
    for (t = 0; t < 22; t++) select_tick_step(st, NULL);
    CHECK(st->result == SELECT_ACT_NONE, "not gone after 22 ticks");
    select_tick_step(st, NULL);
    CHECK(st->result == SELECT_ACT_BACK, "gone after 23");
    select_free(st);
#undef CHECK
    printf(bad ? "select: %d FAILED\n" : "select: ALL PASS\n", bad);
    free(st);
    return bad ? 1 : 0;
}
