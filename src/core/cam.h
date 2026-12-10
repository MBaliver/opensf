/* Sub-pixel camera with framerate-independent smooth follow. */
#ifndef SF_CAM_H
#define SF_CAM_H

typedef struct {
    double x, y;      /* top-left in map pixels (sub-pixel precision) */
    double smooth;    /* follow responsiveness (>0 smooth, <=0 instant snap) */
    int view_w, view_h;
} sf_camera;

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
