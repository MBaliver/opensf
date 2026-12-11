#include "play_mode.h"

void mode_dlg_open(mode_dlg *d) {
    d->sel = 0;
    d->mlock = 1;
}

static void sfx(sf_audio *au, int id) {
    if (au) audio_play_sfx(au, id, 1.0f);
}

/* The boxes are the exe's open ranges: left < x < right, top < y < bottom. */
static int in_box(int x, int y, int l, int r, int t, int b) {
    return x > l && x < r && y > t && y < b;
}

int mode_dlg_tick(mode_dlg *d, int mx, int my, int click, unsigned keys, int lock, sf_audio *au) {
    if ((keys & MK_UP) && !lock && d->sel != 0) {
        d->sel--;
        sfx(au, 0x3a);
        d->mlock = 1;
    }
    if ((keys & MK_DOWN) && !lock && d->sel != 2) {
        d->sel++;
        sfx(au, 0x3a);
        d->mlock = 1;
    }
    int moved = d->pmx != mx || d->pmy != my;
    int r = MODE_NONE;

    /* ONLINE: 220..420 x 208..219 (page 0xb, clip 0x37) */
    int in = in_box(mx, my, 0xdb, 0x1a5, 0xcf, 0xdc);
    if (in && d->mlock == 1 && moved) d->mlock = 0;
    if (in && d->mlock == 0) {
        d->sel = 0;
        if (click && !lock) {
            sfx(au, 0x37);
            r = MODE_ONLINE;
        }
    }

    /* SINGLE: 222..417 x 242..253 */
    in = in_box(mx, my, 0xdd, 0x1a2, 0xf1, 0xfe);
    if (in && d->mlock == 1 && moved) d->mlock = 0;
    if (in && d->mlock == 0) {
        d->sel = 1;
        if (click && !lock) {
            sfx(au, 0x38);
            r = MODE_SINGLE;
        }
    }

    /* BACK (or ESC): 284..356 x 279..290 */
    in = in_box(mx, my, 0x11b, 0x165, 0x116, 0x123);
    if (in && d->mlock == 1 && moved) d->mlock = 0;
    if ((in && d->mlock == 0) || (keys & MK_ESC)) {
        d->sel = 2;
        if ((click || (keys & MK_ESC)) && !lock) {
            sfx(au, 0x38);
            return MODE_BACK;
        }
    }

    if ((keys & MK_ENTER) && !lock && r == MODE_NONE) {
        if (d->sel == 0) {
            sfx(au, 0x38);
            r = MODE_ONLINE;
        } else if (d->sel == 1) {
            sfx(au, 0x38);
            r = MODE_SINGLE;
        } else if (d->sel == 2) {
            sfx(au, 0x38);
            return MODE_BACK;
        }
    }
    d->pmx = mx;
    d->pmy = my;
    return r;
}

void mode_dlg_draw(sf_surface *view, const sf_upd *njp, const mode_dlg *d) {
    sf_draw_pattern_nokey(view, njp, 38, 0, 0, -1, 1000, NULL);
    sf_draw_pattern(view, njp, d->sel == 0 ? 23 : 22, 0, 0, -1);
    sf_draw_pattern(view, njp, d->sel == 1 ? 25 : 24, 0, 0, -1);
    sf_draw_pattern(view, njp, d->sel == 2 ? 21 : 20, 0, 0, -1);
}
