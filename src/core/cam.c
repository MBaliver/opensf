#include "cam.h"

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
