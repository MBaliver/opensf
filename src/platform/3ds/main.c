/* sf3ds: the first step of the 3DS front-end, a map viewer.
 *
 * The game folder goes on the SD card at sdmc:/3ds/opensf/ShadowFlare (the
 * one holding Map/). The top screen shows the map through the core's
 * software renderer; the bottom screen is a text console.
 * Circle pad / D-pad: pan (hold B to go faster). L / R: previous / next map.
 * Y: objects on/off. START: quit. */
#include <3ds.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "blit.h"
#include "map.h"

#define GAMEDIR "sdmc:/3ds/opensf/ShadowFlare"
enum { TOP_W = 400, TOP_H = 240, MAX_MAPS = 256 };

static char *names[MAX_MAPS];
static int nnames;

static int by_name(const void *a, const void *b) {
    return strcasecmp(*(char *const *)a, *(char *const *)b);
}

/* Every Map/<name>.Map, sorted. */
static void list_maps(void) {
    DIR *d = opendir(GAMEDIR "/Map");
    struct dirent *e;
    while (d && (e = readdir(d)) && nnames < MAX_MAPS) {
        size_t n = strlen(e->d_name);
        if (n > 4 && !strcasecmp(e->d_name + n - 4, ".map")) {
            names[nnames] = malloc(n - 3);
            if (!names[nnames]) break;
            memcpy(names[nnames], e->d_name, n - 4);
            names[nnames++][n - 4] = 0;
        }
    }
    if (d) closedir(d);
    qsort(names, (size_t)nnames, sizeof *names, by_name);
}

static int open_map(sf_map *m, int i, int *cam_x, int *cam_y) {
    printf("\x1b[2J\x1b[1;1Hsf3ds - OpenSF map viewer\n\n");
    printf("%d/%d  %s\n", i + 1, nnames, names[i]);
    if (sf_map_load(m, GAMEDIR, names[i]) || !m->has_gnd) {
        printf("cannot load this map\n");
        return 0;
    }
    *cam_x = (m->gnd.w * m->gnd.chip_w - TOP_W) / 2;
    *cam_y = (m->gnd.h * m->gnd.chip_h - TOP_H) / 2;
    printf("%d x %d chips\n\n", m->gnd.w, m->gnd.h);
    printf("Pad: pan (B: faster)\nL/R: map  Y: objects\nSTART: quit\n");
    return 1;
}

/* The top framebuffer is 240x400 BGR8, stored column by column from the
 * bottom of the screen up. */
static void present(const uint32_t *px) {
    uint8_t *fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    for (int x = 0; x < TOP_W; x++) {
        uint8_t *col = fb + x * TOP_H * 3;
        for (int y = 0; y < TOP_H; y++) {
            uint32_t c = px[y * TOP_W + x];
            uint8_t *p = col + (TOP_H - 1 - y) * 3;
            p[0] = (uint8_t)c;
            p[1] = (uint8_t)(c >> 8);
            p[2] = (uint8_t)(c >> 16);
        }
    }
}

int main(void) {
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, NULL);
    gfxSetDoubleBuffering(GFX_TOP, true);
    list_maps();
    uint32_t *px = malloc(sizeof(uint32_t) * TOP_W * TOP_H);
    sf_map m;
    memset(&m, 0, sizeof m);
    int cur = 0, loaded = 0, objs = 1, cam_x = 0, cam_y = 0;
    if (!nnames) printf("No maps in " GAMEDIR "/Map\nCopy the game folder there.\n\nSTART: quit\n");
    else loaded = open_map(&m, cur, &cam_x, &cam_y);

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        if (down & KEY_START) break;
        if (nnames && (down & (KEY_L | KEY_R))) {
            if (loaded) sf_map_free(&m);
            memset(&m, 0, sizeof m);
            cur = (cur + (down & KEY_R ? 1 : nnames - 1)) % nnames;
            loaded = open_map(&m, cur, &cam_x, &cam_y);
        }
        if (down & KEY_Y) objs ^= 1;
        circlePosition cp;
        hidCircleRead(&cp);
        int sp = held & KEY_B ? 4 : 1;
        cam_x += sp * (cp.dx / 16 + (held & KEY_DRIGHT ? 6 : 0) - (held & KEY_DLEFT ? 6 : 0));
        cam_y += sp * (-cp.dy / 16 + (held & KEY_DDOWN ? 6 : 0) - (held & KEY_DUP ? 6 : 0));

        for (int i = 0; i < TOP_W * TOP_H; i++) px[i] = 0xFF000000u;
        if (loaded) {
            sf_surface s = { px, TOP_W, TOP_H, TOP_W };
            sf_draw_ground(&s, &m, cam_x, cam_y);
            if (objs) sf_draw_objects(&s, &m, cam_x, cam_y);
        }
        present(px);
        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }
    if (loaded) sf_map_free(&m);
    free(px);
    for (int i = 0; i < nnames; i++) free(names[i]);
    gfxExit();
    return 0;
}
