#include "play_netpage.h"
#include "play_net.h"
#include <stdio.h>
#include <string.h>

static void sfx(sf_audio *au, int id) {
    if (au) audio_play_sfx(au, id, 1.0f);
}
static int in_box(int x, int y, int l, int r, int t, int b) { return x > l && x < r && y > t && y < b; }

void netpage_open(netpage *p) {
    memset(p, 0, sizeof *p);
    p->page = 0xb;
    p->mlock = 1;
}

int netpage_parse_ip(const char *text, char out[16]) {
    int a[4], n = 0;
    char tail;
    if (sscanf(text, "%d.%d.%d.%d%c", &a[0], &a[1], &a[2], &a[3], &tail) != 4) {
        if (sscanf(text, "%d.%d.%d.%d", &a[0], &a[1], &a[2], &a[3]) != 4) return 0;
        n = 4;
    } else {
        return 0; /* trailing characters */
    }
    (void)n;
    for (int i = 0; i < 4; i++)
        if (a[i] < 0 || a[i] > 255) return 0;
    snprintf(out, 16, "%d.%d.%d.%d", a[0], a[1], a[2], a[3]);
    return 1;
}

static int page_b(netpage *p, int mx, int my, int click, unsigned keys, int lock, sf_audio *au) {
    if ((keys & NK_UP) && !lock && p->sel != 0) { p->sel--; sfx(au, 0x3a); p->mlock = 1; }
    if ((keys & NK_DOWN) && !lock && p->sel != 2) { p->sel++; sfx(au, 0x3a); p->mlock = 1; }
    int moved = p->pmx != mx || p->pmy != my;
    int r = NP_NONE;
    /* CREATE GAME 241..398 x 208..219 */
    int in = in_box(mx, my, 0xf0, 399, 0xcf, 0xdc);
    if (in && p->mlock == 1 && moved) p->mlock = 0;
    if (in) {
        p->sel = 0;
        if (click && !lock) { sfx(au, 0x38); r = NP_HOST; }
    }
    /* JOIN GAME 240..399 x 243..252 */
    in = in_box(mx, my, 0xee, 0x191, 0xf1, 0xfe);
    if (in && p->mlock == 1 && moved) p->mlock = 0;
    if (in) {
        p->sel = 1;
        if (click && !lock && r == NP_NONE) { sfx(au, 0x37); p->page = 0xc; p->ip_len = 0; p->ip[0] = '\0'; r = NP_NONE; return -1; }
    }
    /* BACK or ESC */
    in = in_box(mx, my, 0x11b, 0x165, 0x116, 0x123);
    if (in && p->mlock == 1 && moved) p->mlock = 0;
    if (in || (keys & NK_ESC)) {
        p->sel = 2;
        if ((click || (keys & NK_ESC)) && !lock) { sfx(au, 0x38); return NP_BACK; }
    }
    if ((keys & NK_ENTER) && !lock && r == NP_NONE) {
        if (p->sel == 0) { sfx(au, 0x38); r = NP_HOST; }
        else if (p->sel == 1) { sfx(au, 0x37); p->page = 0xc; p->ip_len = 0; p->ip[0] = '\0'; return -1; }
        else { sfx(au, 0x38); return NP_BACK; }
    }
    return r;
}

static int page_c(netpage *p, int mx, int my, int click, unsigned keys, int lock, sf_audio *au, char ip_out[16]) {
    int ok_hover = in_box(mx, my, 0x170, 0x197, 0x113, 0x121);
    if (p->ip_len > 0 && (click || (keys & NK_ENTER)) && !lock && (ok_hover || (keys & NK_ENTER))) {
        if (netpage_parse_ip(p->ip, ip_out)) { sfx(au, 0x38); return NP_JOIN; }
        sfx(au, 0x3a); /* not an address: the box stays */
    }
    int back_hover = in_box(mx, my, 0xe9, 0x132, 0x113, 0x121);
    if ((back_hover && click && !lock) || (keys & NK_ESC)) {
        sfx(au, 0x37);
        p->page = 0xb;
        p->sel = 1;
        p->mlock = 1;
        return NP_NONE;
    }
    p->paste_down = in_box(mx, my, 0x175, 0x189, 0xe3, 0xf5) && click;
    if (p->paste_down) netpage_key(p, SDLK_V, 1);
    return NP_NONE;
}

int netpage_tick(netpage *p, int mx, int my, int click, unsigned keys, int lock, sf_audio *au, char ip_out[16]) {
    int r;
    p->tick++;
    if (p->page == 0xb) {
        r = page_b(p, mx, my, click, keys, lock, au);
        if (r == -1) r = NP_NONE; /* moved on to page 0xc */
    } else {
        r = page_c(p, mx, my, click, keys, lock, au, ip_out);
    }
    p->pmx = mx;
    p->pmy = my;
    return r;
}

void netpage_text(netpage *p, const char *utf8) {
    if (p->page != 0xc) return;
    for (; *utf8 && p->ip_len < 15; utf8++) {
        char c = *utf8;
        if ((c >= '0' && c <= '9') || c == '.') p->ip[p->ip_len++] = c; /* an address: digits and dots */
    }
    p->ip[p->ip_len] = '\0';
}

void netpage_key(netpage *p, SDL_Keycode key, int ctrl) {
    if (p->page != 0xc) return;
    if (key == SDLK_BACKSPACE && p->ip_len > 0) p->ip[--p->ip_len] = '\0';
    else if (key == SDLK_DELETE) { p->ip_len = 0; p->ip[0] = '\0'; }
    else if (key == SDLK_V && ctrl && SDL_HasClipboardText()) {
        char *t = SDL_GetClipboardText();
        if (t) {
            p->ip_len = 0;
            p->ip[0] = '\0';
            netpage_text(p, t);
            SDL_free(t);
        }
    }
}

int netpage_wants_text(const netpage *p) { return p->page == 0xc; }

void netpage_draw(sf_surface *view, const sf_upd *njp, const netpage *p) {
    sf_draw_pattern_nokey(view, njp, 38, 0, 0, -1, 1000, NULL);
    if (p->page == 0xb) {
        sf_draw_pattern(view, njp, p->sel == 0 ? 27 : 26, 0, 0, -1);
        sf_draw_pattern(view, njp, p->sel == 1 ? 29 : 28, 0, 0, -1);
        sf_draw_pattern(view, njp, p->sel == 2 ? 21 : 20, 0, 0, -1);
        return;
    }
    int ok_hover = in_box(p->pmx, p->pmy, 0x170, 0x197, 0x113, 0x121);
    int back_hover = in_box(p->pmx, p->pmy, 0xe9, 0x132, 0x113, 0x121);
    int paste_hover = in_box(p->pmx, p->pmy, 0x175, 0x189, 0xe3, 0xf5);
    if (p->ip_len > 0) sf_draw_pattern(view, njp, ok_hover ? 19 : 18, 0, 0, -1);
    sf_draw_pattern(view, njp, back_hover ? 21 : 20, -0x33, -3, -1);
    sf_draw_pattern(view, njp, paste_hover ? 33 : 32, p->paste_down, p->paste_down, -1);
    win_text(view, 0xf4, 0xce, "Host IP Adress", 0xFF000000u);
    win_text(view, 0xf3, 0xcd, "Host IP Adress", 0xFFFFFFFFu);
    char shown[20];
    snprintf(shown, sizeof shown, "%s%s", p->ip, (p->tick / 15) & 1 ? "_" : "");
    win_text(view, 0xf3 + 1, 0xe1 + 5, shown, 0xFF000000u);
    win_text(view, 0xf3, 0xe1 + 4, shown, 0xFFFFFFFFu);
}
