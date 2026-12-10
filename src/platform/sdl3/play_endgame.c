#include "play_endgame.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    EG_FADE_TICKS = 120,
    EG_WAIT_TICKS = 300,
    EG_CREDITS_SKIP_GUARD = 15,
};

typedef enum {
    EG_STAGE_EPILOGUE = 0,
    EG_STAGE_CREDITS = 1,
} eg_stage;

typedef struct {
    sf_upd vis_upd;
    int vis_loaded;
    int vis_id;
    int page;
    sf_upd wait_icon;
    int has_wait_icon;
    eg_stage stage;
    int tick;
    int credits_tick;
    float acc;
} eg_state;

static int eg_load_assets(eg_state *st, const char *gamedir, int vis_id) {
    char dir[1600], path[1800], name[32];
    st->vis_id = vis_id;
    snprintf(dir, sizeof dir, "%s/System/Common/Pattern", gamedir ? gamedir : ".");
    if (vis_id == 0) snprintf(name, sizeof name, "Waiting.njp");
    else snprintf(name, sizeof name, "Visual%02d.njp", vis_id);

    st->vis_loaded = sf_path_ci(path, sizeof path, dir, name) &&
                     sf_upd_load(&st->vis_upd, path) == 0 && st->vis_upd.npatterns > 0;
    st->has_wait_icon = sf_path_ci(path, sizeof path, dir, "WaitIcon.njp") &&
                        sf_upd_load(&st->wait_icon, path) == 0 && st->wait_icon.npatterns > 0;
    return st->vis_loaded ? 0 : -1;
}

static void eg_free_assets(eg_state *st) {
    if (st->vis_loaded) {
        sf_upd_free(&st->vis_upd);
        st->vis_loaded = 0;
    }
    if (st->has_wait_icon) {
        sf_upd_free(&st->wait_icon);
        st->has_wait_icon = 0;
    }
}

static int eg_pattern_index(const eg_state *st) {
    if (!st->vis_loaded) return -1;
    int idx = st->vis_id == 0 ? 4 : st->page;
    if (idx < 0 || idx >= st->vis_upd.npatterns) return -1;
    return idx;
}

static void eg_draw_photo(sf_surface *s, int x0, int y0) {
    if (!g_world_shot_ok) return;
    fill_rect(s, x0 - 3, y0 - 3, SAVE_SHOT_W + 6, SAVE_SHOT_H + 6, 0xFF140C08u);
    stroke_rect(s, x0 - 3, y0 - 3, SAVE_SHOT_W + 6, SAVE_SHOT_H + 6, 0xFFC0A050u);
    stroke_rect(s, x0 - 1, y0 - 1, SAVE_SHOT_W + 2, SAVE_SHOT_H + 2, 0xFF584420u);
    for (int y = 0; y < SAVE_SHOT_H; y++) {
        int dy = y0 + y;
        if (dy < 0 || dy >= s->h) continue;
        const uint32_t *src = g_world_shot + (long)y * SAVE_SHOT_W;
        uint32_t *dst = s->px + (long)dy * s->pitch;
        for (int x = 0; x < SAVE_SHOT_W; x++) {
            int dx = x0 + x;
            if (dx >= 0 && dx < s->w) dst[dx] = src[x];
        }
    }
}

static void eg_render(sf_surface *s, const eg_state *st, const sf_game *g,
                      const sf_item_bank *items, const sf_i18n *i18n) {
    int ox = (s->w - 640) / 2;
    int oy = (s->h - 480) / 2;
    fill_rect(s, 0, 0, s->w, s->h, 0xFF000000u);

    int pat = eg_pattern_index(st);
    if (st->stage == EG_STAGE_EPILOGUE) {
        int k = st->tick < EG_FADE_TICKS ? st->tick * 1000 / EG_FADE_TICKS : 1000;
        if (k < 0) k = 0;
        if (k > 1000) k = 1000;
        int16_t tint[3] = { (int16_t)k, (int16_t)k, (int16_t)k };
        if (pat >= 0) {
            sf_draw_pattern_tinted(s, &st->vis_upd, pat,
                                   ox - st->vis_upd.patterns[pat].rect[0],
                                   oy - st->vis_upd.patterns[pat].rect[1], -1, 1000, tint);
        }
        if (st->tick >= EG_WAIT_TICKS && st->has_wait_icon) {
            int b = st->tick % 15;
            int bob = b < 5 ? 0 : b < 10 ? 8 : 16;
            sf_draw_pattern_tinted(s, &st->wait_icon, 0, ox + 590 + bob, oy + 440, -1, 1000, tint);
        }
        return;
    }

    /* Stage 1, on black: the final photo of the world (the save's 391x114
     * picture, taken as the finale started) on the left, and the original's
     * SHADOW FLARE STAFF roll on the right. The WaitIcon bobs once a click
     * may leave. */
    (void)items;
    (void)i18n;
    (void)g;
    if (g_world_shot_ok) {
        int px = (s->w - 220 - SAVE_SHOT_W) / 2;
        if (px < 8) px = 8;
        eg_draw_photo(s, px, (s->h - SAVE_SHOT_H) / 2);
    }
    if (st->credits_tick >= EG_CREDITS_SKIP_GUARD && st->has_wait_icon) {
        int b = st->credits_tick % 15;
        int bob = b < 5 ? 0 : b < 10 ? 8 : 16;
        sf_draw_pattern(s, &st->wait_icon, 0, ox + 590 + bob, oy + 440, -1);
    }
    draw_staff(s, 0);
}

endgame_action play_endgame_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex,
                                uint32_t *fb, int sw, int sh, const char *gamedir,
                                const sf_game *g, const sf_item_bank *items,
                                sf_audio *au, const sf_i18n *i18n, int target_fps) {
    eg_state st;
    memset(&st, 0, sizeof st);
    int vis_id = g ? g->endgame_vis_id : 0;
    if (eg_load_assets(&st, gamedir, vis_id) != 0) {
        /* If epilogue art is missing, fall through straight to credits if available. */
        st.stage = EG_STAGE_CREDITS;
        g_win.staff_t = -1;
        staff_start(gamedir);
        if (g_win.staff_n <= 0) return ENDGAME_RETURN_TITLE;
    }

    uint64_t prev_ns = SDL_GetTicksNS();
    endgame_action res = ENDGAME_RETURN_TITLE;
    int running = 1;

    while (running) {
        uint64_t now_ns = SDL_GetTicksNS();
        float dt = (float)(now_ns - prev_ns) / 1e9f;
        prev_ns = now_ns;
        if (dt > 0.05f) dt = 0.05f;

        int advance = 0;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                res = ENDGAME_EXIT;
                running = 0;
                break;
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) {
                advance = 1;
            } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER ||
                    ev.key.key == SDLK_SPACE || ev.key.key == SDLK_ESCAPE)
                    advance = 1;
            }
        }
        if (!running) break;

        if (advance) {
            if (st.stage == EG_STAGE_EPILOGUE) {
                if (st.tick >= EG_WAIT_TICKS) {
                    if (au) audio_play_sfx(au, 0x37, 0.7f);
                    if (st.vis_id != 0 && st.page + 1 < st.vis_upd.npatterns) {
                        st.page++;
                        st.tick = 1;
                    } else {
                        st.stage = EG_STAGE_CREDITS;
                        st.credits_tick = 0;
                        g_win.staff_t = -1;
                        staff_start(gamedir);
                        if (au) audio_load_bgm(au, gamedir, 0);
                        if (g_win.staff_n <= 0) {
                            res = ENDGAME_RETURN_TITLE;
                            break;
                        }
                    }
                }
            } else if (st.credits_tick >= EG_CREDITS_SKIP_GUARD) {
                if (au) audio_play_sfx(au, 0x37, 0.7f);
                res = ENDGAME_RETURN_TITLE;
                break;
            }
        }

        st.acc += dt;
        while (st.acc >= 1.0f / 30.0f) {
            st.acc -= 1.0f / 30.0f;
            if (st.stage == EG_STAGE_EPILOGUE) {
                st.tick++;
            } else {
                st.credits_tick++;
                win_tick();
                if (g_win.staff_t < 0 || g_win.staff_t >= STAFF_HOLD + STAFF_FADE) {
                    res = ENDGAME_RETURN_TITLE;
                    running = 0;
                    break;
                }
            }
        }
        if (!running) break;

        if (au) audio_update_bgm(au);

        sf_surface s = { fb, sw, sh, sw };
        eg_render(&s, &st, g, items, i18n);

        if (items && items->has_cursor) {
            float wx_m, wy_m, lx, ly;
            SDL_GetMouseState(&wx_m, &wy_m);
            SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
            if (lx >= 0 && ly >= 0 && lx < sw && ly < sh) {
                hud_pattern(&s, &items->cursor, 0, (int)lx, (int)ly);
                SDL_HideCursor();
            } else {
                SDL_ShowCursor();
            }
        }

        SDL_UpdateTexture(tex, NULL, fb, sw * 4);
        SDL_SetWindowTitle(win, st.stage == EG_STAGE_EPILOGUE ? "ShadowFlare - Epilogue"
                                                              : "ShadowFlare - Credits");
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        if (target_fps > 0) {
            uint64_t frame_ns = (uint64_t)(1000000000.0 / target_fps);
            uint64_t spent_ns = SDL_GetTicksNS() - now_ns;
            if (spent_ns < frame_ns) SDL_DelayNS(frame_ns - spent_ns);
        }
    }

    g_win.staff_t = -1;
    eg_free_assets(&st);
    return res;
}

int play_endgame_crop(const char *gamedir, const sf_game *g, const sf_item_bank *items,
                      const sf_i18n *i18n, const char *out_png, int sw, int sh, int stage) {
    if (!gamedir || !out_png || sw <= 0 || sh <= 0) return -1;
    eg_state st;
    memset(&st, 0, sizeof st);
    int vis_id = g ? g->endgame_vis_id : 0;
    if (eg_load_assets(&st, gamedir, vis_id) != 0) {
        eg_free_assets(&st);
        return -1;
    }

    int prev_staff_t = g_win.staff_t;
    if (stage == 0) {
        st.stage = EG_STAGE_EPILOGUE;
        st.tick = EG_WAIT_TICKS;
    } else {
        st.stage = EG_STAGE_CREDITS;
        st.credits_tick = 240;
        g_win.staff_t = -1;
        staff_start(gamedir);
        if (g_win.staff_t >= 0) g_win.staff_t = 240;
    }

    uint32_t *fb = malloc(sizeof(uint32_t) * (size_t)sw * (size_t)sh);
    if (!fb) {
        g_win.staff_t = prev_staff_t;
        eg_free_assets(&st);
        return -1;
    }
    sf_surface s = { fb, sw, sh, sw };
    eg_render(&s, &st, g, items, i18n);

    SDL_Surface *surf = SDL_CreateSurfaceFrom(sw, sh, SDL_PIXELFORMAT_ARGB8888, fb, sw * 4);
    int ok = surf && SDL_SavePNG(surf, out_png);
    if (surf) SDL_DestroySurface(surf);
    free(fb);
    g_win.staff_t = prev_staff_t;
    eg_free_assets(&st);
    return ok ? 0 : -1;
}
