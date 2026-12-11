/* --replay FILE: scripted input for sfplay (tools/difftest/README.md has the file format). The
 * same file drives the original under xdotool (tools/difftest/run_original.sh), so both can be
 * compared. Self-contained: sfplay.c only calls replay_load, replay_step and replay_shot. */
#ifndef OPENSF_PLAY_REPLAY_H
#define OPENSF_PLAY_REPLAY_H

#include <SDL3/SDL.h>
#include <stdint.h>

typedef struct sf_replay sf_replay;

sf_replay *replay_load(const char *path); /* NULL = unreadable or malformed (says why on stderr) */
/* Feed every event due at game time `ms` (ticks * 33) as SDL events and warp the mouse.
 * ox, oy: where the 640x480 game screen starts in the logical screen. Returns 1 when the script
 * said `end` (the caller leaves the loop as for a window close). */
int replay_step(sf_replay *r, int64_t ms, SDL_Window *win, SDL_Renderer *ren, int ox, int oy);
/* If a `shot NAME` fell due, write the 640x480 game screen at (ox, oy) of the ARGB frame as
 * $OPENSF_REPLAY_OUT/NAME.ppm (default: the current folder), once. Returns 1 if it did. */
int replay_shot(sf_replay *r, const uint32_t *fb, int fb_w, int ox, int oy);
void replay_free(sf_replay *r);

/* The menu loops (play_title.c, play_select.c) call these when a script is attached with replay_menu_set. */
void replay_menu_set(sf_replay *r);
int replay_menu_active(void);
int replay_menu_begin(SDL_Window *win, SDL_Renderer *ren, int ox, int oy); /* 1 = the script said `end` */
void replay_menu_tick(void);
void replay_menu_shot(const uint32_t *fb, int fb_w, int ox, int oy);

#endif
