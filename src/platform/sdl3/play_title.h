#ifndef SF_PLAY_TITLE_H
#define SF_PLAY_TITLE_H

#include <stddef.h>
#include "play.h"

typedef enum {
    TITLE_ACT_NONE = 0,
    TITLE_ACT_LOAD_SAVE = 1,
    TITLE_ACT_NEW_GAME = 2,
    TITLE_ACT_EXIT = 3,
} title_action;

/* Runs the interactive Title Screen and 6-slot Save List inside an already
 * created SDL3 window/renderer/framebuffer. Returns TITLE_ACT_LOAD_SAVE (with
 * the chosen .Ssv path written to out_save), TITLE_ACT_NEW_GAME, or
 * TITLE_ACT_EXIT. */
title_action play_title_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex,
                            uint32_t *fb, int sw, int sh, const char *gamedir,
                            const sf_item_bank *items, sf_audio *au,
                            const video_cfg *video, int target_fps,
                            char *out_save, size_t out_save_sz);

/* Headless render of the Title Screen (saves=0) or 6-slot Save List (saves=1)
 * to `out_png` at dimensions `sw` x `sh`. When `saves` is non-zero and
 * `del_slot >= 0`, confirms deletion of that slot (removing its .Ssv and .Bmp)
 * before rendering the updated list. Returns 0 on success, -1 on error. */
int play_title_selftest(const char *gamedir);
int play_title_crop(const char *gamedir, int saves, int del_slot,
                    const char *out_png, int sw, int sh);

#endif
