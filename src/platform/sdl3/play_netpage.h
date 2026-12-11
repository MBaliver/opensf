#ifndef SF_PLAY_NETPAGE_H
#define SF_PLAY_NETPAGE_H

#include <SDL3/SDL.h>
#include "play.h"

/* The two title pages behind ONLINE MODE: CREATE GAME / JOIN GAME / BACK (0x4253c0, page 0xb) and the host
 * address page (0x425830, page 0xc: a 15-character text box, OK, BACK, a paste button). Same Select.njp
 * art as the mode dialog. What the player picked is left in g_net_req (play_net.h). */
typedef struct {
    int page;           /* 0xb or 0xc */
    int sel;            /* +0x48 on page 0xb: 0 create, 1 join, 2 back */
    int mlock;          /* +0x4c */
    int pmx, pmy;       /* +0x50, +0x54 */
    char ip[16];        /* the text box: at most 15 characters */
    int ip_len;
    int paste_down;     /* the paste button is held (drawn one pixel down and right) */
    int tick;
} netpage;

enum { NP_NONE = 0, NP_HOST, NP_JOIN, NP_BACK };
enum { NK_UP = 1, NK_DOWN = 2, NK_ESC = 4, NK_ENTER = 8 };

void netpage_open(netpage *p);
/* One tick (0x4253c0 / 0x425830). `click`: the left button went down this tick; `keys`: NK_*; `lock`: the
 * engine's +0x60. Returns NP_*; NP_JOIN fills `ip_out` (a dotted quad). */
int netpage_tick(netpage *p, int mx, int my, int click, unsigned keys, int lock, sf_audio *au, char ip_out[16]);
void netpage_text(netpage *p, const char *utf8); /* typed characters (page 0xc) */
void netpage_key(netpage *p, SDL_Keycode key, int ctrl); /* backspace, delete and paste */
int netpage_wants_text(const netpage *p);
void netpage_draw(sf_surface *view, const sf_upd *njp, const netpage *p);
/* "a.b.c.d" with every part 0..255: returns 1 and the normalised text in `out` (16 bytes). */
int netpage_parse_ip(const char *text, char out[16]);

#endif
