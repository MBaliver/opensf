#include "cam.h"
#include "obl.h"

static void clamp_cam(sf_camera *c, int map_w, int map_h) {
    double max_x = map_w > c->view_w ? (double)(map_w - c->view_w) : 0.0;
    double max_y = map_h > c->view_h ? (double)(map_h - c->view_h) : 0.0;
    if (c->x < 0.0) c->x = 0.0;
    if (c->y < 0.0) c->y = 0.0;
    if (c->x > max_x) c->x = max_x;
    if (c->y > max_y) c->y = max_y;
}

void sf_cam_init(sf_camera *c, int view_w, int view_h, double smooth) {
    c->x = 0.0;
    c->y = 0.0;
    c->smooth = smooth;
    c->view_w = view_w;
    c->view_h = view_h;
    c->cx = view_w / 2;
    c->cy = SF_CAM_ORIG_CY;
}

void sf_cam_set_view(sf_camera *c, int mode, int win_w) {
    int free_w = c->view_w - win_w;
    if (mode == SF_VIEW_LEFT) c->cx = free_w / 2;
    else if (mode == SF_VIEW_RIGHT) c->cx = win_w + free_w / 2;
    else c->cx = c->view_w / 2;
}

void sf_cam_orig_aim(sf_camera *c, int32_t wx, int32_t wy) {
    int px, py;
    sf_obl_world_to_pixel(wx, wy, &px, &py);
    c->x = px - c->cx;
    c->y = py - c->cy;
}

void sf_cam_snap(sf_camera *c, double target_px, double target_py, int map_w, int map_h) {
    c->x = target_px - c->view_w * 0.5;
    c->y = target_py - c->view_h * 0.5;
    clamp_cam(c, map_w, map_h);
}

void sf_cam_follow(sf_camera *c, double target_px, double target_py,
                   int map_w, int map_h, double dt) {
    double tx = target_px - c->view_w * 0.5;
    double ty = target_py - c->view_h * 0.5;
    double max_x = map_w > c->view_w ? (double)(map_w - c->view_w) : 0.0;
    double max_y = map_h > c->view_h ? (double)(map_h - c->view_h) : 0.0;
    if (tx < 0.0) tx = 0.0;
    if (ty < 0.0) ty = 0.0;
    if (tx > max_x) tx = max_x;
    if (ty > max_y) ty = max_y;

    if (c->smooth <= 0.0 || dt <= 0.0) {
        c->x = tx;
        c->y = ty;
    } else {
        double k = c->smooth * dt;
        double a = k / (1.0 + k);
        c->x += (tx - c->x) * a;
        c->y += (ty - c->y) * a;
    }
    clamp_cam(c, map_w, map_h);
}

#include <stdio.h>

int sf_cam_selftest(void) {
    int bad = 0;
    sf_camera c;
    /* The 640 view: pixel = ((x - y) * 15 / 100, (x + y) * 10 / 100), truncating, minus (320, 240). */
    static const struct { int32_t wx, wy; int ex, ey; } T[] = {
        { 0, 0, -320, -240 },          /* the map's corner: no clamp, the scroll goes negative */
        { 1000, 400, 90 - 320, 140 - 240 },
        { 400, 1000, -90 - 320, 140 - 240 },
        { 7, 0, 1 - 320, 0 - 240 },    /* 7 * 15 / 100 = 1, 7 * 10 / 100 = 0 (truncation) */
        { 0, 7, -1 - 320, 0 - 240 },   /* -105 / 100 = -1 (toward zero, not a floor) */
        { 5000, 4000, 150 - 320, 900 - 240 },
    };
    sf_cam_init(&c, 640, 480, 12.0);
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) {
        sf_cam_orig_aim(&c, T[i].wx, T[i].wy);
        if ((int)c.x != T[i].ex || (int)c.y != T[i].ey) {
            fprintf(stderr, "camera: %d,%d gives %d,%d, wanted %d,%d\n", (int)T[i].wx, (int)T[i].wy,
                    (int)c.x, (int)c.y, T[i].ex, T[i].ey);
            bad++;
        }
    }
    /* A wider view centres on half its width; the height stays 240. */
    sf_cam_init(&c, 1280, 480, 12.0);
    sf_cam_orig_aim(&c, 1000, 400);
    if ((int)c.x != 90 - 640 || (int)c.y != 140 - 240) { fprintf(stderr, "camera: wide view %d,%d\n", (int)c.x, (int)c.y); bad++; }
    /* A window in the right half (mode 1): the player at 160 on 640 (the engine's -0xa0), the middle of the
     * free half on a wide view; in the left half (0x10): at 320 + 160 = 480. */
    sf_cam_init(&c, 640, 480, 12.0);
    sf_cam_set_view(&c, SF_VIEW_LEFT, 320);
    sf_cam_orig_aim(&c, 1000, 400);
    if ((int)c.x != 90 - 160) { fprintf(stderr, "camera: window right, 640: %d\n", (int)c.x); bad++; }
    sf_cam_set_view(&c, SF_VIEW_RIGHT, 320);
    sf_cam_orig_aim(&c, 1000, 400);
    if ((int)c.x != 90 - 480) { fprintf(stderr, "camera: window left, 640: %d\n", (int)c.x); bad++; }
    sf_cam_init(&c, 1280, 480, 12.0);
    sf_cam_set_view(&c, SF_VIEW_LEFT, 320);
    sf_cam_orig_aim(&c, 1000, 400);
    if ((int)c.x != 90 - 480) { fprintf(stderr, "camera: window right, 1280: %d\n", (int)c.x); bad++; }
    sf_cam_set_view(&c, SF_VIEW_RIGHT, 320);
    sf_cam_orig_aim(&c, 1000, 400);
    if ((int)c.x != 90 - 800) { fprintf(stderr, "camera: window left, 1280: %d\n", (int)c.x); bad++; }
    fprintf(stderr, "camera test: %d wrong\n", bad);
    return bad;
}
