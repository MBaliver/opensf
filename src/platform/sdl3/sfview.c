/* sfview: browse the frames of a ShadowFlare pattern file.
 *
 *   sfview FILE [SHADOW]          interactive viewer
 *   sfview --sheet OUT.png FILE [FIRST [COUNT]]
 *                                 contact sheet of non-empty frames
 *
 * Keys: Left/Right frame, PgUp/PgDn jump 50, Up/Down palette,
 *       +/- zoom, S toggle shadow overlay, Esc quit. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blit.h"
#include "upd.h"

static int non_empty(const sf_upd *u, int i) {
    const sf_pattern *p = &u->patterns[i];
    for (int e = 0; e < p->nentries; e++)
        if (p->entries[e].part >= 0) return 1;
    return 0;
}

static void bounds(const sf_upd *u, int i, int *x0, int *y0, int *x1, int *y1) {
    const sf_pattern *p = &u->patterns[i];
    *x0 = *y0 = 1 << 30;
    *x1 = *y1 = -(1 << 30);
    for (int e = 0; e < p->nentries; e++) {
        const sf_entry *en = &p->entries[e];
        if (en->part < 0) continue;
        const sf_part *pa = &u->parts[en->part];
        if (en->x < *x0) *x0 = en->x;
        if (en->y < *y0) *y0 = en->y;
        if (en->x + pa->w > *x1) *x1 = en->x + pa->w;
        if (en->y + pa->h > *y1) *y1 = en->y + pa->h;
    }
}

static int sheet(const char *out, const char *path, int first, int limit) {
    sf_upd u;
    if (sf_upd_load(&u, path)) { fprintf(stderr, "cannot read %s\n", path); return 1; }

    int cw = 1, ch = 1, n = 0;
    for (int i = first; i < u.npatterns && n < limit; i++) {
        if (!non_empty(&u, i)) continue;
        int x0, y0, x1, y1;
        bounds(&u, i, &x0, &y0, &x1, &y1);
        if (x1 - x0 > cw) cw = x1 - x0;
        if (y1 - y0 > ch) ch = y1 - y0;
        n++;
    }
    if (!n) { fprintf(stderr, "no frames\n"); return 1; }
    cw += 2; ch += 2;
    int cols = (limit < 1000 ? 1024 : 2048) / cw;
    if (cols < 1) cols = 1;
    if (cols > n) cols = n;
    int rows = (n + cols - 1) / cols;
    if (rows * ch > 16384) rows = 16384 / ch; /* clip huge files */

    SDL_Surface *s = SDL_CreateSurface(cols * cw, rows * ch, SDL_PIXELFORMAT_ARGB8888);
    SDL_FillSurfaceRect(s, NULL, 0xFF303040);
    sf_surface dst = { s->pixels, s->w, s->h, s->pitch / 4 };
    int k = 0;
    for (int i = first; i < u.npatterns && k < cols * rows && k < n; i++) {
        if (!non_empty(&u, i)) continue;
        int x0, y0, x1, y1;
        bounds(&u, i, &x0, &y0, &x1, &y1);
        int cx = (k % cols) * cw + 1, cy = (k / cols) * ch + 1;
        sf_draw_pattern(&dst, &u, i, cx - x0, cy - y0, -1);
        k++;
    }
    int ok = SDL_SavePNG(s, out);
    printf("%s: %d frames, %dx%d cells -> %s\n", path, n, cw, ch, ok ? out : SDL_GetError());
    SDL_DestroySurface(s);
    sf_upd_free(&u);
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc >= 4 && !strcmp(argv[1], "--sheet"))
        return sheet(argv[2], argv[3], argc > 4 ? atoi(argv[4]) : 0, argc > 5 ? atoi(argv[5]) : 1 << 30);
    if (argc < 2) {
        fprintf(stderr, "usage: sfview FILE [SHADOW] | sfview --sheet OUT.png FILE\n");
        return 2;
    }

    sf_upd u, sh;
    int have_shadow = 0;
    if (sf_upd_load(&u, argv[1])) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
    if (argc > 2 && sf_upd_load(&sh, argv[2]) == 0) have_shadow = 1;

    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    const int W = 320, H = 240;
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_CreateWindowAndRenderer("sfview", W * 3, H * 3, SDL_WINDOW_RESIZABLE, &win, &ren);
    SDL_SetRenderLogicalPresentation(ren, W, H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    uint32_t *fb = malloc(sizeof(uint32_t) * W * H);

    int cur = 0, pal = -1, show_shadow = 1, dirty = 1;
    while (cur < u.npatterns - 1 && !non_empty(&u, cur)) cur++;

    for (;;) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) goto done;
            if (ev.type != SDL_EVENT_KEY_DOWN) continue;
            int step = 0;
            switch (ev.key.key) {
            case SDLK_ESCAPE: goto done;
            case SDLK_RIGHT: step = 1; break;
            case SDLK_LEFT: step = -1; break;
            case SDLK_PAGEDOWN: step = 50; break;
            case SDLK_PAGEUP: step = -50; break;
            case SDLK_UP: pal = pal + 1 >= u.npalettes ? -1 : pal + 1; break;
            case SDLK_DOWN: pal = pal - 1 < -1 ? u.npalettes - 1 : pal - 1; break;
            case SDLK_S: show_shadow ^= 1; break;
            }
            if (step) {
                int dir = step > 0 ? 1 : -1, next = cur + step;
                while (next >= 0 && next < u.npatterns && !non_empty(&u, next)) next += dir;
                if (next >= 0 && next < u.npatterns) cur = next;
            }
            dirty = 1;
        }
        if (dirty) {
            for (int i = 0; i < W * H; i++) fb[i] = ((i / W / 8 + i % W / 8) & 1) ? 0xFF505060 : 0xFF404050;
            sf_surface s = { fb, W, H, W };
            if (have_shadow && show_shadow && cur < sh.npatterns)
                sf_draw_pattern(&s, &sh, cur, W / 2, H * 2 / 3, 0);
            sf_draw_pattern(&s, &u, cur, W / 2, H * 2 / 3, pal);
            fb[(H * 2 / 3) * W + W / 2] = 0xFFFF0000;
            SDL_UpdateTexture(tex, NULL, fb, W * 4);
            char title[256];
            const sf_pattern *p = &u.patterns[cur];
            snprintf(title, sizeof title, "sfview  frame %d/%d  palette %s%d  entries %d  %s", cur,
                     u.npatterns - 1, pal < 0 ? "default " : "", pal < 0 ? p->palette : pal,
                     p->nentries, p->name ? p->name : "");
            SDL_SetWindowTitle(win, title);
            dirty = 0;
        }
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_Delay(16);
    }
done:
    free(fb);
    SDL_Quit();
    sf_upd_free(&u);
    if (have_shadow) sf_upd_free(&sh);
    return 0;
}
