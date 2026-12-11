#ifndef SF_PLAY_MODE_H
#define SF_PLAY_MODE_H

#include "play.h"

/* The mode dialog the Select screens open after "OK" (0x424d80): ONLINE MODE, SINGLE MODE, BACK on
 * Select.njp patterns 38 (box), 22/23, 24/25, 20/21. Online leads to the network pages (0x4253c0,
 * 0x425830), which OpenSF does not have (phase 5): choosing it does nothing. */
typedef struct {
    int sel;        /* +0x48: 0 online, 1 single, 2 back */
    int mlock;      /* +0x4c: the mouse must move before it picks again */
    int pmx, pmy;   /* +0x50, +0x54: the mouse of the last tick */
} mode_dlg;

enum { MODE_NONE = 0, MODE_SINGLE = 1, MODE_BACK = 2 };
enum { MK_UP = 1, MK_DOWN = 2, MK_ESC = 4, MK_ENTER = 8 };

void mode_dlg_open(mode_dlg *d);

/* One tick (0x424d80). `click`: the left button went down this tick; `keys`: MK_* edges; `lock`:
 * the engine's +0x60 (input of this tick already used). Returns MODE_*. */
int mode_dlg_tick(mode_dlg *d, int mx, int my, int click, unsigned keys, int lock, sf_audio *au);

void mode_dlg_draw(sf_surface *view, const sf_upd *njp, const mode_dlg *d);

#endif
