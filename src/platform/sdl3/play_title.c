#include "play_title.h"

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
    int slot_reveal;
    int smoke_start[NUM_SMOKE];
    uint32_t rng;

    int sfx_intro_played;
    int bgm_started;
    int bgm_wait;

    int title_sel;
    int stub_new_game;
    int has_saves;
    int has_free_slot;

    title_save_slot slots[NUM_SLOTS];
    int save_count;
    int save_sel;
    int del_confirm;
    int del_sel;

    int mx, my;
    int prev_mx, prev_my;
    int mouse_locked;
    uint64_t last_click_ms;
    int last_click_slot;

    float tick_acc;
    title_action result;
    char result_save[2048];
} title_state;

static uint32_t rng_next(uint32_t *s) {
    *s = *s * 1664525u + 1013904223u;
    return (*s >> 16) & 0x7FFFu;
}

static int clamp_pm(int v) {
    return v < 0 ? 0 : (v > 1000 ? 1000 : v);
}

static const char *job_name(int32_t sex, int32_t cls) {
    switch (cls) {
    case SF_CLASS_HUNTER:  return "Hunter";
    case SF_CLASS_WARRIOR: return "Warrior";
    case SF_CLASS_WIZARD:  return sex ? "Wizard" : "Witch";
    default:               return "Mercenary";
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

static uint32_t *load_bmp_rgba(const char *path, int *out_w, int *out_h) {
    long len = 0;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return NULL;
    if (len < 54 || data[0] != 'B' || data[1] != 'M') {
        free(data);
        return NULL;
    }
    uint32_t off = u32_le(data + 10);
    uint32_t dib_sz = u32_le(data + 14);
    int32_t w = i32_le(data + 18);
    int32_t h_raw = i32_le(data + 22);
    uint16_t planes = u16_le(data + 26);
    uint16_t bpp = u16_le(data + 28);
    uint32_t comp = u32_le(data + 30);

    int top_down = h_raw < 0;
    int32_t h = top_down ? -h_raw : h_raw;
    if (dib_sz < 40 || planes != 1 || comp != 0 || (bpp != 24 && bpp != 32) ||
        w <= 0 || h <= 0 || w > 1024 || h > 1024 || off < 54 || (long)off >= len) {
        free(data);
        return NULL;
    }
    uint64_t row_bytes = (((uint64_t)w * (uint64_t)bpp + 31u) / 32u) * 4u;
    if ((uint64_t)off + row_bytes * (uint64_t)h > (uint64_t)len) {
        free(data);
        return NULL;
    }
    uint32_t *px = malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!px) {
        free(data);
        return NULL;
    }
    int step = bpp / 8;
    for (int y = 0; y < h; y++) {
        int src_y = top_down ? y : (h - 1 - y);
        const uint8_t *row = data + off + (size_t)src_y * (size_t)row_bytes;
        uint32_t *dst = px + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) {
            const uint8_t *c = row + (size_t)x * (size_t)step;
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

static void enter_main_screen(title_state *st) {
    free_select_assets(st);
    load_title_assets(st);
    scan_saves(st);
    st->screen = TS_MAIN;
    st->fade_in = FADE_TICKS;
    st->trans = 0;
    st->tick = 0;
    st->stub_new_game = 0;
    st->del_confirm = 0;
    st->title_sel = st->has_free_slot ? 0 : (st->has_saves ? 1 : 2);
    st->mouse_locked = 1;
    for (int i = 0; i < NUM_SMOKE; i++)
        st->smoke_start[i] = (int)(rng_next(&st->rng) % 90u);
}

static void enter_saves_screen(title_state *st) {
    free_title_assets(st);
    load_select_assets(st);
    scan_saves(st);
    st->screen = TS_SAVES;
    st->fade_in = FADE_TICKS;
    st->trans = 0;
    st->tick = 0;
    st->slot_reveal = 0;
    st->save_sel = 0;
    st->del_confirm = 0;
    st->del_sel = 1;
    st->mouse_locked = 1;
    st->last_click_slot = -1;
}

static int delete_save_slot(title_state *st, int idx) {
    if (idx < 0 || idx >= st->save_count) return -1;
    const title_save_slot *sl = &st->slots[idx];
    if (sl->ssv_path[0]) remove(sl->ssv_path);
    if (sl->bmp_path[0]) remove(sl->bmp_path);
    scan_saves(st);
    st->save_sel = 0;
    st->del_confirm = 0;
    st->del_sel = 1;
    st->mouse_locked = 1;
    return 0;
}

static void title_init(title_state *st, const char *gamedir) {
    memset(st, 0, sizeof *st);
    snprintf(st->gamedir, sizeof st->gamedir, "%s", gamedir);
    st->rng = 0x5F7171Eu;
    st->last_click_slot = -1;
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
        /* Hook ready for Wave 3 Character Creation; show clean stub notice for now. */
        st->stub_new_game = 1;
    } else if (btn == 1) {
        st->trans = 2000;
    } else {
        st->trans = 3000;
    }
}

static void title_tick_step(title_state *st, sf_audio *au) {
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
                st->smoke_start[i] = st->tick + nf + 30 + (int)(rng_next(&st->rng) % 100u);
        }
        st->tick++;
        if (st->trans > 0) {
            st->trans++;
            if (st->trans == 1020) st->result = TITLE_ACT_NEW_GAME;
            else if (st->trans == 2020) enter_saves_screen(st);
            else if (st->trans == 3020) st->result = TITLE_ACT_EXIT;
        }
    } else {
        if (st->fade_in > 0) st->fade_in--;
        else if (st->slot_reveal < 64) st->slot_reveal++;
        st->tick++;
        if (st->trans > 0) {
            st->trans++;
            if (st->trans == 1020) {
                enter_main_screen(st);
            } else if (st->trans == 2020) {
                st->result = TITLE_ACT_EXIT;
            } else if (st->trans == 3020) {
                if (st->save_sel >= 0 && st->save_sel < st->save_count) {
                    snprintf(st->result_save, sizeof st->result_save, "%s",
                             st->slots[st->save_sel].ssv_path);
                    st->result = TITLE_ACT_LOAD_SAVE;
                } else {
                    st->trans = 0;
                }
            }
        }
    }
}

static void draw_thumb_alpha(sf_surface *dst, const title_save_slot *sl, int ax, int ay, int alpha) {
    if (!sl->has_thumb || !sl->thumb_px || alpha <= 0) return;
    int mw = sl->thumb_w < THUMB_W ? sl->thumb_w : THUMB_W;
    int mh = sl->thumb_h < THUMB_H ? sl->thumb_h : THUMB_H;
    for (int y = 0; y < mh; y++) {
        int dy = ay + y;
        if (dy < 0 || dy >= dst->h) continue;
        const uint32_t *src = sl->thumb_px + (size_t)y * (size_t)sl->thumb_w;
        uint32_t *out = dst->px + (long)dy * dst->pitch + ax;
        for (int x = 0; x < mw; x++) {
            int dx = ax + x;
            if (dx < 0 || dx >= dst->w) continue;
            uint32_t c = src[x];
            if (alpha >= 1000) {
                out[x] = c;
            } else {
                uint32_t r = ((c >> 16) & 255u) * (uint32_t)alpha / 1000u;
                uint32_t g = ((c >> 8) & 255u) * (uint32_t)alpha / 1000u;
                uint32_t b = (c & 255u) * (uint32_t)alpha / 1000u;
                out[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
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
    draw_text(view, 8, 462, "User:", ver_col);
    draw_text(view, 40, 462, "OpenSF", ver_col);
    draw_text(view, 530, 462, "Version 2.001.000", ver_col);

    if (st->stub_new_game) {
        fill_rect(view, 168, 176, 304, 128, 0xFF141010u);
        stroke_rect(view, 168, 176, 304, 128, 0xFFC0A060u);
        stroke_rect(view, 170, 178, 300, 124, 0xFF604828u);
        const char *h = "NEW GAME";
        const char *m1 = "Character creation is not yet implemented.";
        const char *m2 = "Click or press Enter / ESC to return.";
        win_text(view, 320 - text_px_width(h) / 2, 198, h, 0xFFE0C080u);
        win_text(view, 320 - text_px_width(m1) / 2, 228, m1, 0xFFE0E0E0u);
        win_text(view, 320 - text_px_width(m2) / 2, 260, m2, 0xFFA0A0A0u);
    }
}

static void render_save_card(sf_surface *view, const title_state *st, int i, int ui_alpha) {
    int col = i & 1;
    int row = i / 2;
    int sx = col * 304 + 32;
    int sy = row * 88 + 188;

    int rev = i * 2;
    int card_alpha = ui_alpha;
    if (st->fade_in == 0 && st->trans == 0) {
        if (st->slot_reveal < rev) return;
        if (st->slot_reveal < rev + 8) card_alpha = (st->slot_reveal - rev) * 125;
    }

    int occupied = i < st->save_count;
    int selected = occupied && (i == st->save_sel);
    int hovered = !st->del_confirm && st->fade_in == 0 && st->trans == 0 &&
                  pt_in(st->mx, st->my, sx + 1, sy + 1, 286, 74);

    int bright = selected ? 1000 : 500;
    int badge_state = hovered ? PULSE_FRAMES[(st->slot_reveal >> 2) & 7] : (selected ? 0 : 3);
    int16_t ct[3] = { (int16_t)bright, (int16_t)bright, (int16_t)bright };

    if (st->has_select) {
        sf_draw_pattern_tinted(view, &st->select_njp, 40, sx, sy, -1, card_alpha, ct);
        sf_draw_pattern_tinted(view, &st->select_njp, 42 + i * 4 + badge_state,
                               sx, sy + 28, -1, card_alpha, ct);
    }

    int txt_bright = bright * card_alpha / 1000;
    uint32_t c_val = scale_rgb(224, 224, 224, txt_bright);
    uint32_t c_lbl = scale_rgb(224, 192, 128, txt_bright);

    if (!occupied) {
        win_text(view, sx + 39, sy + 12, "No Data", c_val);
        return;
    }

    const title_save_slot *sl = &st->slots[i];
    char buf[64];

    win_text(view, sx + 39, sy + 12, "Level.", c_lbl);
    snprintf(buf, sizeof buf, "%d", (int)sl->level);
    win_text(view, sx + 81, sy + 12, buf, c_val);

    win_text(view, sx + 104, sy + 12, "Job.", c_lbl);
    win_text(view, sx + 134, sy + 12, job_name(sl->sex, sl->cls), c_val);

    win_text(view, sx + 200, sy + 12, "Sex.", c_lbl);
    win_text(view, sx + 230, sy + 12, sl->sex ? "Male" : "Female", c_val);

    win_text(view, sx + 39, sy + 32, "Name.", c_lbl);
    win_text(view, sx + 75, sy + 32, sl->name, c_val);

    win_text(view, sx + 39, sy + 52, "HP.", c_lbl);
    snprintf(buf, sizeof buf, "%d", (int)sl->hp_max);
    win_text(view, sx + 63, sy + 52, buf, c_val);

    win_text(view, sx + 100, sy + 52, "MP.", c_lbl);
    snprintf(buf, sizeof buf, "%d", (int)sl->mp_max);
    win_text(view, sx + 124, sy + 52, buf, c_val);

    win_text(view, sx + 160, sy + 52, "EXP.", c_lbl);
    snprintf(buf, sizeof buf, "%d", (int)sl->exp);
    win_text(view, sx + 190, sy + 52, buf, c_val);
}

static void render_title_saves(sf_surface *view, const title_state *st) {
    int ui_alpha = 1000, bg_bright = 1000;
    if (st->fade_in > 0) {
        ui_alpha = bg_bright = (FADE_TICKS - st->fade_in) * 50;
    } else if (st->trans > 0) {
        int f = st->trans % 1000;
        ui_alpha = clamp_pm(1000 - f * 1000 / 10);
        if (f > 5) bg_bright = clamp_pm(1000 + (5 - f) * 1000 / 15);
    }

    int16_t bg_tint[3] = { (int16_t)bg_bright, (int16_t)bg_bright, (int16_t)bg_bright };
    if (st->has_select) {
        sf_draw_pattern_tinted(view, &st->select_njp, 41, 0, 0, -1, 1000, bg_tint);
        sf_draw_pattern_tinted(view, &st->select_njp, 37, 0, 0, -1, bg_bright, bg_tint);
    }

    if (st->save_sel >= 0 && st->save_sel < st->save_count)
        draw_thumb_alpha(view, &st->slots[st->save_sel], THUMB_X, THUMB_Y, bg_bright);
    if (st->has_select)
        sf_draw_pattern_tinted(view, &st->select_njp, 39, 0, 0, -1, 1000, bg_tint);

    for (int i = 0; i < NUM_SLOTS; i++)
        render_save_card(view, st, i, ui_alpha);

    if (st->has_select) {
        int can_act = !st->del_confirm && st->fade_in == 0 && st->trans == 0;
        int hov_back = can_act && pt_in(st->mx, st->my, 394, 452, 71, 10);
        int hov_exit = can_act && pt_in(st->mx, st->my, 577, 9, 55, 10);
        int16_t full[3] = { 1000, 1000, 1000 };
        sf_draw_pattern_tinted(view, &st->select_njp, hov_back ? 3 : 2, 0, 0, -1, ui_alpha, full);
        sf_draw_pattern_tinted(view, &st->select_njp, hov_exit ? 1 : 0, 0, 0, -1, ui_alpha, full);

        if (st->save_sel >= 0 && st->save_sel < st->save_count) {
            int hov_ok = can_act && pt_in(st->mx, st->my, 568, 452, 35, 10);
            int hov_del = can_act && pt_in(st->mx, st->my, 63, 452, 105, 10);
            sf_draw_pattern_tinted(view, &st->select_njp, hov_ok ? 5 : 4, 0, 0, -1, ui_alpha, full);
            sf_draw_pattern_tinted(view, &st->select_njp, hov_del ? 13 : 6, 0, 0, -1, ui_alpha, full);
        }

        if (st->del_confirm && st->save_sel >= 0 && st->save_sel < st->save_count) {
            sf_draw_pattern(view, &st->select_njp, 38, 0, 0, -1);
            char l1[96];
            snprintf(l1, sizeof l1, "No.%d, %s", st->save_sel + 1, st->slots[st->save_sel].name);
            const char *l2 = "Are you sure you want to delete";
            const char *l3 = "this saved data?";
            win_text(view, 320 - text_px_width(l1) / 2, 190, l1, 0xFFFFFFFFu);
            win_text(view, 320 - text_px_width(l2) / 2, 210, l2, 0xFFFFFFFFu);
            win_text(view, 320 - text_px_width(l3) / 2, 230, l3, 0xFFFFFFFFu);

            int yes_hot = st->del_sel == 0 || pt_in(st->mx, st->my, 248, 276, 49, 12);
            int no_hot = !yes_hot && (st->del_sel == 1 || pt_in(st->mx, st->my, 349, 276, 38, 12));
            sf_draw_pattern(view, &st->select_njp, yes_hot ? 15 : 14, 0, 0, -1);
            sf_draw_pattern(view, &st->select_njp, no_hot ? 17 : 16, 0, 0, -1);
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
        hud_pattern(s, &items->cursor, 0, raw_mx, raw_my);
    }
}

static void handle_mouse_hover(title_state *st) {
    if (st->fade_in > 0 || st->trans > 0) return;

    if (st->screen == TS_MAIN) {
        if (st->stub_new_game) return;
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
    } else if (st->del_confirm) {
        int hov = -1;
        if (pt_in(st->mx, st->my, 248, 276, 49, 12)) hov = 0;
        else if (pt_in(st->mx, st->my, 349, 276, 38, 12)) hov = 1;
        if (hov >= 0 && (!st->mouse_locked || st->mx != st->prev_mx || st->my != st->prev_my)) {
            st->mouse_locked = 0;
            st->del_sel = hov;
        }
    }
}

static void handle_mouse_click(title_state *st, sf_audio *au, uint64_t now_ms) {
    if (st->fade_in > 0 || st->trans > 0) return;

    if (st->screen == TS_MAIN) {
        if (st->stub_new_game) {
            st->stub_new_game = 0;
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            return;
        }
        if (st->has_free_slot && pt_in(st->mx, st->my, 215, 366, 204, 22))
            title_activate_btn(st, 0, au);
        else if (st->has_saves && pt_in(st->mx, st->my, 216, 391, 203, 21))
            title_activate_btn(st, 1, au);
        else if (pt_in(st->mx, st->my, 271, 412, 99, 29))
            title_activate_btn(st, 2, au);
        return;
    }

    if (st->del_confirm) {
        if (pt_in(st->mx, st->my, 248, 276, 49, 12)) {
            delete_save_slot(st, st->save_sel);
            if (au) audio_play_sfx(au, 0x37, 1.0f);
        } else if (pt_in(st->mx, st->my, 349, 276, 38, 12)) {
            st->del_confirm = 0;
            if (au) audio_play_sfx(au, 0x37, 1.0f);
        }
        return;
    }

    if (pt_in(st->mx, st->my, 394, 452, 71, 10)) {
        if (au) audio_play_sfx(au, 0x37, 1.0f);
        st->trans = 1000;
        return;
    }
    if (pt_in(st->mx, st->my, 577, 9, 55, 10)) {
        if (au) audio_play_sfx(au, 0x37, 1.0f);
        st->trans = 2000;
        return;
    }
    if (st->save_sel >= 0 && st->save_sel < st->save_count) {
        if (pt_in(st->mx, st->my, 568, 452, 35, 10)) {
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            st->trans = 3000;
            return;
        }
        if (pt_in(st->mx, st->my, 63, 452, 105, 10)) {
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            st->del_confirm = 1;
            st->del_sel = 1;
            st->mouse_locked = 1;
            return;
        }
    }

    for (int i = 0; i < st->save_count; i++) {
        int sx = (i & 1) * 304 + 32;
        int sy = (i / 2) * 88 + 188;
        if (pt_in(st->mx, st->my, sx + 1, sy + 1, 286, 74)) {
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            if (st->last_click_slot == i && now_ms - st->last_click_ms <= 400) {
                st->save_sel = i;
                st->trans = 3000;
                st->last_click_slot = -1;
            } else {
                st->save_sel = i;
                st->last_click_slot = i;
                st->last_click_ms = now_ms;
            }
            return;
        }
    }
}

static void handle_key_down(title_state *st, SDL_Keycode key, sf_audio *au) {
    if (st->fade_in > 0 || st->trans > 0) return;

    if (st->screen == TS_MAIN) {
        if (st->stub_new_game) {
            if (key == SDLK_ESCAPE || key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
                st->stub_new_game = 0;
                if (au) audio_play_sfx(au, 0x37, 1.0f);
            }
            return;
        }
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
        return;
    }

    if (st->del_confirm) {
        if (key == SDLK_LEFT || key == SDLK_A || key == SDLK_UP || key == SDLK_W ||
            key == SDLK_RIGHT || key == SDLK_D || key == SDLK_DOWN || key == SDLK_S) {
            st->del_sel ^= 1;
            st->mouse_locked = 1;
            if (au) audio_play_sfx(au, 0x3a, 1.0f);
        } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
            if (st->del_sel == 0) delete_save_slot(st, st->save_sel);
            else st->del_confirm = 0;
            if (au) audio_play_sfx(au, 0x37, 1.0f);
        } else if (key == SDLK_ESCAPE) {
            st->del_confirm = 0;
            if (au) audio_play_sfx(au, 0x37, 1.0f);
        }
        return;
    }

    if (key == SDLK_ESCAPE) {
        if (au) audio_play_sfx(au, 0x37, 1.0f);
        st->trans = 1000;
        return;
    }
    if (st->save_count > 0) {
        int next = st->save_sel;
        if (key == SDLK_UP || key == SDLK_W) {
            next -= 2;
            if (next < 0) next = st->save_sel;
        } else if (key == SDLK_DOWN || key == SDLK_S) {
            next += 2;
            if (next >= st->save_count) next = st->save_count - 1;
        } else if (key == SDLK_LEFT || key == SDLK_A) {
            if (next > 0) next--;
        } else if (key == SDLK_RIGHT || key == SDLK_D) {
            if (next + 1 < st->save_count) next++;
        } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            st->trans = 3000;
            return;
        } else if (key == SDLK_DELETE) {
            if (au) audio_play_sfx(au, 0x37, 1.0f);
            st->del_confirm = 1;
            st->del_sel = 1;
            st->mouse_locked = 1;
            return;
        }
        if (next != st->save_sel) {
            st->save_sel = next;
            if (au) audio_play_sfx(au, 0x37, 1.0f);
        }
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

        float wx_m, wy_m, lx, ly;
        SDL_GetMouseState(&wx_m, &wy_m);
        SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
        st->mx = (int)lx - ox;
        st->my = (int)ly - oy;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                st->result = TITLE_ACT_EXIT;
                break;
            }
            if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                handle_key_down(st, ev.key.key, au);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       ev.button.button == SDL_BUTTON_LEFT) {
                SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                st->mx = (int)lx - ox;
                st->my = (int)ly - oy;
                handle_mouse_click(st, au, SDL_GetTicks());
            }
        }
        if (st->result != TITLE_ACT_NONE) break;

        handle_mouse_hover(st);
        st->prev_mx = st->mx;
        st->prev_my = st->my;

        st->tick_acc += dt;
        while (st->tick_acc >= 1.0f / 30.0f && st->result == TITLE_ACT_NONE) {
            st->tick_acc -= 1.0f / 30.0f;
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
        SDL_UpdateTexture(tex, NULL, fb, sw * 4);
        SDL_SetWindowTitle(win, st->screen == TS_MAIN ? "ShadowFlare - Title" : "ShadowFlare - Load Data");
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
    render_title_frame(&s, st, NULL, 0, -1, -1);

    SDL_Surface *surf = SDL_CreateSurfaceFrom(sw, sh, SDL_PIXELFORMAT_ARGB8888, fb, sw * 4);
    int ok = surf && SDL_SavePNG(surf, out_png);
    SDL_DestroySurface(surf);
    free(fb);
    title_free(st);
    free(st);
    return ok ? 0 : -1;
}
