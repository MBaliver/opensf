/* sfmap: look at a map.
 *
 *   sfmap GAMEDIR NAME                    interactive, arrows/drag to scroll
 *   sfmap --png OUT.png GAMEDIR NAME [N [judge]]  whole ground, shrunk N times (default 8)
 *   sfmap --crop OUT.png GAMEDIR NAME X Y W H [judge]   1:1 region
 *
 * NAME is the map's base name, e.g. 3rd_1-1. Keys: arrows (Shift = fast),
 * O toggles objects, J toggles the walkability overlay, Esc quits. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blit.h"
#include "map.h"

static void draw_judge(sf_surface *s, const sf_map *m, int cam_x, int cam_y);

static int overview(const char *out, const sf_map *m, int n, int judge) {
    const sf_gnd *g = &m->gnd;
    int W = g->w * g->chip_w, H = g->h * g->chip_h;
    int ow = W / n, oh = H / n;
    SDL_Surface *s = SDL_CreateSurface(ow, oh, SDL_PIXELFORMAT_ARGB8888);
    if (!s) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    uint32_t *strip = malloc(sizeof(uint32_t) * (size_t)W * n);
    for (int oy = 0; oy < oh; oy++) {
        for (long i = 0; i < (long)W * n; i++) strip[i] = 0xFF000000;
        sf_surface st = { strip, W, n, W };
        sf_draw_ground(&st, m, 0, oy * n);
        sf_draw_objects(&st, m, 0, oy * n);
        if (judge) draw_judge(&st, m, 0, oy * n);
        uint32_t *row = (uint32_t *)((uint8_t *)s->pixels + (long)oy * s->pitch);
        for (int ox = 0; ox < ow; ox++) {
            unsigned r = 0, gg = 0, b = 0;
            for (int yy = 0; yy < n; yy++)
                for (int xx = 0; xx < n; xx++) {
                    uint32_t c = strip[yy * W + ox * n + xx];
                    r += (c >> 16) & 255; gg += (c >> 8) & 255; b += c & 255;
                }
            unsigned k = (unsigned)(n * n);
            row[ox] = 0xFF000000u | (r / k) << 16 | (gg / k) << 8 | (b / k);
        }
    }
    free(strip);
    int ok = SDL_SavePNG(s, out);
    printf("%dx%d chips (%dx%d px) -> %s (%dx%d)\n", g->w, g->h, W, H, ok ? out : SDL_GetError(), ow, oh);
    SDL_DestroySurface(s);
    return ok ? 0 : 1;
}

static void draw_judge(sf_surface *s, const sf_map *m, int cam_x, int cam_y) {
    const sf_gnd *g = &m->gnd;
    if (!g->judge) return;
    static const uint32_t tint[4] = { 0, 0xFF3030FF, 0xFFFF3030, 0xFFFFFF00 };
    for (int y = 0; y < s->h; y++)
        for (int x = 0; x < s->w; x++) {
            int jx, jy;
            sf_gnd_pixel_to_judge(g, cam_x + x, cam_y + y, &jx, &jy);
            jx -= g->judge_x0;
            jy -= g->judge_y0;
            if (jx < 0 || jy < 0 || jx >= g->judge_w || jy >= g->judge_h) continue;
            uint16_t v = g->judge[jy * g->judge_w + jx];
            if (!v) continue;
            uint32_t *p = &s->px[y * s->pitch + x];
            uint32_t t = v < 4 ? tint[v] : 0xFFFFFFFF;
            *p = 0xFF000000u | (((*p & 0xFEFEFE) >> 1) + ((t & 0xFEFEFE) >> 1));
        }
}

int main(int argc, char **argv) {
    sf_map m;
    if (argc >= 5 && !strcmp(argv[1], "--png")) {
        if (sf_map_load(&m, argv[3], argv[4]) || !m.has_gnd) { fprintf(stderr, "cannot load map\n"); return 1; }
        int rc = overview(argv[2], &m, argc > 5 ? atoi(argv[5]) : 8, argc > 6);
        sf_map_free(&m);
        return rc;
    }
    if (argc >= 9 && !strcmp(argv[1], "--crop")) {
        if (sf_map_load(&m, argv[3], argv[4]) || !m.has_gnd) { fprintf(stderr, "cannot load map\n"); return 1; }
        int w = atoi(argv[7]), h = atoi(argv[8]);
        SDL_Surface *s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ARGB8888);
        SDL_FillSurfaceRect(s, NULL, 0xFF000000);
        int cx = atoi(argv[5]), cy = atoi(argv[6]);
        sf_surface dst = { s->pixels, w, h, s->pitch / 4 };
        sf_draw_ground(&dst, &m, cx, cy);
        sf_draw_objects(&dst, &m, cx, cy);
        if (argc > 9) draw_judge(&dst, &m, cx, cy);
        int ok = SDL_SavePNG(s, argv[2]);
        SDL_DestroySurface(s);
        sf_map_free(&m);
        return ok ? 0 : 1;
    }
    if (argc < 3) {
        fprintf(stderr, "usage: sfmap GAMEDIR NAME | sfmap --png OUT.png GAMEDIR NAME [N]\n");
        return 2;
    }
    if (sf_map_load(&m, argv[1], argv[2]) || !m.has_gnd) { fprintf(stderr, "cannot load map\n"); return 1; }

    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    const int W = 640, H = 480;
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_CreateWindowAndRenderer("sfmap", W * 2, H * 2, SDL_WINDOW_RESIZABLE, &win, &ren);
    SDL_SetRenderLogicalPresentation(ren, W, H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    uint32_t *fb = malloc(sizeof(uint32_t) * W * H);

    const sf_gnd *g = &m.gnd;
    int cam_x = (g->w * g->chip_w - W) / 2, cam_y = (g->h * g->chip_h - H) / 2, objs = 1, judge = 0, drag = 0;
    for (;;) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) goto done;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) goto done;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_O) objs ^= 1;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_J) judge ^= 1;
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) drag = 1;
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) drag = 0;
            if (ev.type == SDL_EVENT_MOUSE_MOTION && drag) {
                float dx = ev.motion.xrel, dy = ev.motion.yrel;
                int ww, wh;
                SDL_GetWindowSize(win, &ww, &wh);
                cam_x -= (int)(dx * W / ww);
                cam_y -= (int)(dy * H / wh);
            }
        }
        const bool *k = SDL_GetKeyboardState(NULL);
        int sp = (k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT]) ? 32 : 8;
        if (k[SDL_SCANCODE_LEFT]) cam_x -= sp;
        if (k[SDL_SCANCODE_RIGHT]) cam_x += sp;
        if (k[SDL_SCANCODE_UP]) cam_y -= sp;
        if (k[SDL_SCANCODE_DOWN]) cam_y += sp;

        for (int i = 0; i < W * H; i++) fb[i] = 0xFF000000;
        sf_surface s = { fb, W, H, W };
        sf_draw_ground(&s, &m, cam_x, cam_y);
        if (objs) sf_draw_objects(&s, &m, cam_x, cam_y);
        if (judge) draw_judge(&s, &m, cam_x, cam_y);
        SDL_UpdateTexture(tex, NULL, fb, W * 4);
        char title[160];
        snprintf(title, sizeof title, "sfmap  %s  camera %d,%d%s%s", argv[2], cam_x, cam_y,
                 objs ? "" : "  [no-obj]", judge ? "  [judge]" : "");
        SDL_SetWindowTitle(win, title);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_Delay(16);
    }
done:
    free(fb);
    SDL_Quit();
    sf_map_free(&m);
    return 0;
}
