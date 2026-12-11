#ifndef SF_PLAY_SELECT_H
#define SF_PLAY_SELECT_H

#include <stddef.h>
#include "play.h"

typedef enum {
    SELECT_ACT_NONE = 0,
    SELECT_ACT_CONFIRM = 1,
    SELECT_ACT_BACK = 2,
    SELECT_ACT_EXIT = 3,
} select_action;

/* Runs the interactive Character Creation screen (`System/Select/Pattern/Select.njp`)
 * inside an already created SDL3 window/renderer/framebuffer.
 * On SELECT_ACT_CONFIRM, creates a new level-1 Novice .Ssv in the first free
 * Save/NNNN.Ssv slot (0000..0005) and writes its path to `out_save`. */
select_action play_select_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex,
                              uint32_t *fb, int sw, int sh, const char *gamedir,
                              const sf_item_bank *items, sf_audio *au,
                              const video_cfg *video, int target_fps,
                              char *out_save, size_t out_save_sz);

/* Headless render of the Character Creation screen to `out_png` at `sw` x `sh`.
 * Returns 0 on success, -1 on error. */
int play_select_selftest(const char *gamedir);
int play_select_crop(const char *gamedir, const char *out_png, int sw, int sh);

#endif
