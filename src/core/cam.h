/* Sub-pixel camera with framerate-independent smooth follow. */
#ifndef SF_CAM_H
#define SF_CAM_H

#include <stdint.h>

typedef struct {
    double x, y;      /* top-left in map pixels (sub-pixel precision) */
    double smooth;    /* follow responsiveness (>0 smooth, <=0 instant snap) */
    int view_w, view_h;
    int cx, cy;       /* where the player stands on screen in the original's scroll (see sf_cam_orig_aim) */
} sf_camera;

/* The engine's own scroll (exe 0x41e9xx, r4-effects-tick.md 17): the player's pixel, `CalcRealPos` of his
 * world position (integers, truncating), minus the screen point he stands on. No clamp, no smoothing. */
enum { SF_CAM_ORIG_CY = 240 };
/* The screen point of the player: 320,240 on the original's 640 view; the centre of a wider view
 * (view_w / 2); with a window in one half (the engine's view mode 1: window on the right, 0x10: on the
 * left) the centre of the free half. */
enum { SF_VIEW_FULL = 0, SF_VIEW_LEFT = 1, SF_VIEW_RIGHT = 0x10, SF_VIEW_NONE = 0x11 };
void sf_cam_set_view(sf_camera *c, int mode, int win_w);
void sf_cam_orig_aim(sf_camera *c, int32_t wx, int32_t wy);
/* --test-camera: the scroll on made-up positions against hand-worked values; returns the wrong ones */
int sf_cam_selftest(void);

void sf_cam_init(sf_camera *c, int view_w, int view_h, double smooth);
void sf_cam_snap(sf_camera *c, double target_px, double target_py, int map_w, int map_h);
void sf_cam_follow(sf_camera *c, double target_px, double target_py,
                   int map_w, int map_h, double dt);

static inline int sf_cam_ix(const sf_camera *c) {
    return (int)(c->x >= 0.0 ? c->x + 0.5 : c->x - 0.5);
}
static inline int sf_cam_iy(const sf_camera *c) {
    return (int)(c->y >= 0.0 ? c->y + 0.5 : c->y - 0.5);
}

#endif
