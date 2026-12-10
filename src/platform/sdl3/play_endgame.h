#ifndef SF_PLAY_ENDGAME_H
#define SF_PLAY_ENDGAME_H

#include "play.h"

typedef enum {
    ENDGAME_RETURN_TITLE = 0,
    ENDGAME_EXIT = 1,
} endgame_action;

/* Runs the campaign-end Epilogue, Final Photo & Credits sequence inside the
 * existing SDL3 window/renderer/framebuffer. Returns ENDGAME_RETURN_TITLE on
 * completion/skip or ENDGAME_EXIT on window close (SDL_EVENT_QUIT). */
endgame_action play_endgame_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex,
                                uint32_t *fb, int sw, int sh, const char *gamedir,
                                const sf_game *g, const sf_item_bank *items,
                                sf_audio *au, const sf_i18n *i18n, int target_fps);

/* Headless render of the Epilogue (stage=0) or Credits + Final Photo (stage=1)
 * screen to `out_png` at dimensions `sw` x `sh`. Returns 0 on success, -1 on error. */
int play_endgame_crop(const char *gamedir, const sf_game *g, const sf_item_bank *items,
                      const sf_i18n *i18n, const char *out_png, int sw, int sh, int stage);

#endif
