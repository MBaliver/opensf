/* sfanim: play a character's animations (.Caf + .Njp [+ .Sdw]).
 *
 *   sfanim CAF NJP [SDW]                        interactive
 *   sfanim --strip OUT.png ANIM CAF NJP [SDW]   every frame of ANIM, one row per facing
 *
 * Keys: Left/Right animation, Q/E or Up/Down facing, Space pause,
 *       ./, step frame while paused, +/- speed, Esc quit. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blit.h"
#include "caf.h"
#include "upd.h"

typedef struct {
    sf_caf caf;
    sf_upd spr, sdw;
    int have_sdw;
} character;

static int load(character *c, char **argv, int argc) {
    memset(c, 0, sizeof *c);
    if (sf_caf_load(&c->caf, argv[0])) { fprintf(stderr, "cannot read %s\n", argv[0]); return -1; }
    if (sf_upd_load(&c->spr, argv[1])) { fprintf(stderr, "cannot read %s\n", argv[1]); return -1; }
    if (argc > 2) c->have_sdw = sf_upd_load(&c->sdw, argv[2]) == 0;
    return 0;
}

static void unload(character *c) {
    sf_caf_free(&c->caf);
    sf_upd_free(&c->spr);
    if (c->have_sdw) sf_upd_free(&c->sdw);
}

static int strip(const char *out, int anim, character *c) {
    if (anim < 0 || anim >= c->caf.nanims) { fprintf(stderr, "no animation %d\n", anim); return 1; }
    const int CW = 160, CH = 160;
    int frames = 1;
    for (int d = 0; d < SF_CAF_CHARTS; d++) {
        int n = sf_caf_chart_length(&c->caf.anims[anim].charts[d]);
        if (n > frames) frames = n;
    }
    if (frames > 24) frames = 24;
    SDL_Surface *s = SDL_CreateSurface(frames * CW, 8 * CH, SDL_PIXELFORMAT_ARGB8888);
    SDL_FillSurfaceRect(s, NULL, 0xFF606070);
    sf_surface dst = { s->pixels, s->w, s->h, s->pitch / 4 };
    for (int d = 0; d < 8; d++)
        for (int f = 0; f < frames; f++) {
            sf_surface cell = { dst.px + d * CH * dst.pitch + f * CW, CW - 1, CH - 1, dst.pitch };
            sf_draw_caf_frame(&cell, &c->caf, &c->spr, c->have_sdw ? &c->sdw : NULL, anim, d, f,
                              CW / 2, CH * 3 / 4);
        }
    int ok = SDL_SavePNG(s, out);
    printf("anim %d: %d frames -> %s\n", anim, frames, ok ? out : SDL_GetError());
    SDL_DestroySurface(s);
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    character ch;
    if (argc >= 6 && !strcmp(argv[1], "--strip")) {
        if (load(&ch, argv + 4, argc - 4)) return 1;
        int rc = strip(argv[2], atoi(argv[3]), &ch);
        unload(&ch);
        return rc;
    }
    if (argc < 3) {
        fprintf(stderr, "usage: sfanim CAF NJP [SDW] | sfanim --strip OUT.png ANIM CAF NJP [SDW]\n");
        return 2;
    }
    if (load(&ch, argv + 1, argc - 1)) return 1;

    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    const int W = 320, H = 240;
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_CreateWindowAndRenderer("sfanim", W * 3, H * 3, SDL_WINDOW_RESIZABLE, &win, &ren);
    SDL_SetRenderLogicalPresentation(ren, W, H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    uint32_t *fb = malloc(sizeof(uint32_t) * W * H);

    int anim = 0, dir = 0, frame = 0, paused = 0, fps = 20;
    Uint64 next = SDL_GetTicks();
    for (;;) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) goto done;
            if (ev.type != SDL_EVENT_KEY_DOWN) continue;
            switch (ev.key.key) {
            case SDLK_ESCAPE: goto done;
            case SDLK_RIGHT: anim = (anim + 1) % ch.caf.nanims; frame = 0; break;
            case SDLK_LEFT: anim = (anim + ch.caf.nanims - 1) % ch.caf.nanims; frame = 0; break;
            case SDLK_E: case SDLK_DOWN: dir = (dir + 1) % 8; break;
            case SDLK_Q: case SDLK_UP: dir = (dir + 7) % 8; break;
            case SDLK_SPACE: paused ^= 1; break;
            case SDLK_PERIOD: frame++; break;
            case SDLK_COMMA: frame = frame > 0 ? frame - 1 : 0; break;
            case SDLK_EQUALS: case SDLK_KP_PLUS: if (fps < 60) fps++; break;
            case SDLK_MINUS: case SDLK_KP_MINUS: if (fps > 1) fps--; break;
            }
        }
        int len = sf_caf_chart_length(&ch.caf.anims[anim].charts[dir]);
        Uint64 now = SDL_GetTicks();
        if (!paused && now >= next) {
            frame++;
            next = now + 1000 / fps;
        }
        if (len) frame %= len;
        else frame = 0;

        for (int i = 0; i < W * H; i++) fb[i] = ((i / W / 16 + i % W / 16) & 1) ? 0xFF5A6650 : 0xFF525C48;
        sf_surface s = { fb, W, H, W };
        sf_draw_caf_frame(&s, &ch.caf, &ch.spr, ch.have_sdw ? &ch.sdw : NULL, anim, dir, frame, W / 2,
                          H * 2 / 3);
        SDL_UpdateTexture(tex, NULL, fb, W * 4);
        char title[160];
        snprintf(title, sizeof title, "sfanim  anim %d/%d  facing %d  frame %d/%d  %d fps%s", anim,
                 ch.caf.nanims - 1, dir, frame, len, fps, paused ? "  [paused]" : "");
        SDL_SetWindowTitle(win, title);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_Delay(5);
    }
done:
    free(fb);
    SDL_Quit();
    unload(&ch);
    return 0;
}
