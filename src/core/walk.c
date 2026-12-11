#include "walk.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void sf_walk_start(sf_walk *w, int32_t x, int32_t y) {
    w->slide = w->back = 0;
    w->start[0] = x;
    w->start[1] = y;
    w->carry[0] = w->carry[1] = 0.0;
}

static int ftol(double v) { return (int)v; } /* the engine truncates (control word 0xc00) */

static int sgn(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

/* One row of the entry rules: when the straight try did not go through, the first free neighbour
 * of the body in this order decides the direction to follow and the side of the wall. */
typedef struct { int8_t dx, dy, slide, back; } probe_t;

static const probe_t P_RD[4] = { { 1, 0, 4, 2 }, { 0, 1, 2, 4 }, { -1, 0, 3, 2 }, { 0, -1, 1, 4 } };
static const probe_t P_RU[4] = { { 1, 0, 4, 1 }, { 0, -1, 1, 4 }, { -1, 0, 3, 1 }, { 0, 1, 2, 4 } };
static const probe_t P_LD[4] = { { -1, 0, 3, 2 }, { 0, 1, 2, 3 }, { 1, 0, 4, 2 }, { 0, -1, 1, 3 } };
static const probe_t P_LU[4] = { { -1, 0, 3, 1 }, { 0, -1, 1, 3 }, { 1, 0, 4, 1 }, { 0, 1, 2, 3 } };
static const probe_t P_R[2] = { { 0, 1, 2, 4 }, { 0, -1, 1, 4 } };
static const probe_t P_L[2] = { { 0, 1, 2, 3 }, { 0, -1, 1, 3 } };
static const probe_t P_D[2] = { { 1, 0, 4, 2 }, { -1, 0, 3, 2 } };
static const probe_t P_U[2] = { { 1, 0, 4, 1 }, { -1, 0, 3, 1 } };

/* The free-area test for a neighbour of the body. A body the box already overlaps where the walker
 * stands does not count (the swept move ignores it too, 0x414990: otherwise two bodies that were
 * placed overlapping, as OpenSF places the companion at the player's side, would wall each other
 * in for good; the engine's probes would, but its bodies never start that way). */
static int free_at(const sf_walk_env *e, const int32_t cur[2], const int32_t box[4], int32_t x, int32_t y) {
    const int32_t p[2] = { x, y };
    sf_nav_rect keep[512];
    const sf_nav_rect *list = e->first;
    int n = e->nfirst;
    if (n > 0 && n <= 512 && !e->walls_only) {
        int m = 0;
        for (int i = 0; i < n; i++) {
            const sf_nav_rect *r = &e->first[i];
            int hit = !(cur[0] + box[2] < r->l || r->r < cur[0] + box[0] || cur[1] + box[3] < r->t || r->b < cur[1] + box[1]);
            if (!hit) keep[m++] = *r;
        }
        list = keep;
        n = m;
    }
    return sf_nav_area_free(e->nav, p, box, e->walls_only, list, n, e->mode);
}

static int walk_move(sf_walk *w, const sf_walk_env *env, const int32_t cur_in[2], const int32_t goal[2],
                     const int32_t aim[2], const int32_t box[4], double speed, int stop_at_pass,
                     int32_t out[2]) {
    int32_t cur[2] = { cur_in[0], cur_in[1] };
    out[0] = cur[0];
    out[1] = cur[1];
    if (cur[0] == goal[0] && cur[1] == goal[1]) return 0;

    if (w->slide == 0) {
        int dx = aim[0] - cur[0], dy = aim[1] - cur[1];
        int d = ftol(hypot((double)dx, (double)dy));
        if (d != 0) {
            double fx = (double)dx / (double)d * speed, fy = (double)dy / (double)d * speed;
            if (w->smooth) {
                fx += w->carry[0];
                fy += w->carry[1];
            }
            int32_t n[2] = { cur[0] + ftol(fx), cur[1] + ftol(fy) };
            if (dx > 0 && aim[0] < n[0]) n[0] = aim[0];
            if (dx < 0 && n[0] < aim[0]) n[0] = aim[0];
            if (dy > 0 && aim[1] < n[1]) n[1] = aim[1];
            if (dy < 0 && n[1] < aim[1]) n[1] = aim[1];
            int32_t o[2];
            int cut = sf_nav_move_slide(env->nav, cur, box, n, env->walls_only, env->first, env->nfirst,
                                        env->mode, 0, o);
            if (w->smooth) { /* the remainder survives only a step that went through whole */
                int whole = !cut && n[0] == cur[0] + ftol(fx) && n[1] == cur[1] + ftol(fy);
                w->carry[0] = whole ? fx - ftol(fx) : 0.0;
                w->carry[1] = whole ? fy - ftol(fy) : 0.0;
            }
            if (cut) {
                /* 0x454930 branches on the sign of the step it tried (the clamped, truncated point `n` against
                 * the body), not of the way to the aim: a step that truncated to 0 on an axis counts as level there */
                int sx = sgn(n[0] - cur[0]), sy = sgn(n[1] - cur[1]);
                int stuck = o[0] == cur[0] && o[1] == cur[1];
                int xsame = o[0] == cur[0], ysame = o[1] == cur[1];
                const probe_t *seq = NULL;
                int nseq = 0;
                int ms = 0, mb = 0; /* the rule for a move that went part of the way */
                if (sx > 0 && sy > 0)      { seq = P_RD; nseq = 4; if (xsame) { ms = 2; mb = 4; } else if (ysame) { ms = 4; mb = 2; } }
                else if (sx > 0 && sy < 0) { seq = P_RU; nseq = 4; if (xsame) { ms = 1; mb = 4; } else if (ysame) { ms = 4; mb = 1; } }
                else if (sx < 0 && sy > 0) { seq = P_LD; nseq = 4; if (xsame) { ms = 2; mb = 3; } else if (ysame) { ms = 3; mb = 2; } }
                else if (sx < 0 && sy < 0) { seq = P_LU; nseq = 4; if (xsame) { ms = 1; mb = 3; } else if (ysame) { ms = 3; mb = 1; } }
                else if (sx > 0)           { if (xsame) { seq = P_R; nseq = 2; } }
                else if (sx < 0)           { if (xsame) { seq = P_L; nseq = 2; } }
                else if (sy > 0)           { if (ysame) { seq = P_D; nseq = 2; } }
                else if (sy < 0)           { if (ysame) { seq = P_U; nseq = 2; } }
                if (stuck && seq) {
                    int k;
                    for (k = 0; k < nseq; k++)
                        if (free_at(env, cur, box, cur[0] + seq[k].dx, cur[1] + seq[k].dy)) {
                            w->slide = seq[k].slide;
                            w->back = seq[k].back;
                            break;
                        }
                    if (k == nseq) return 0; /* walled in on all four sides */
                } else if (!stuck && ms) {
                    w->slide = ms;
                    w->back = mb;
                }
            }
            cur[0] = o[0];
            cur[1] = o[1];
        }
        if (w->slide == 0) goto done;
    }

    {   /* following a wall */
        int dx = aim[0] - cur[0], dy = aim[1] - cur[1];
        int s = w->slide, b = w->back, clear;
        if (dy > 0) {
            if (dx > 0) clear = (s == 1 && b == 3) || (s == 3 && b == 1);
            else if (dx < 0) clear = (s == 1 && b == 4) || (s == 4 && b == 1);
            else clear = s == 1;
        } else if (dy < 0) {
            if (dx > 0) clear = (s == 2 && b == 3) || (s == 3 && b == 2);
            else if (dx < 0) clear = (s == 2 && b == 4) || (s == 4 && b == 2);
            else clear = s == 2;
        } else {
            clear = dx == 0 || (dx < 0 && s == 4) || (dx > 0 && s == 3);
        }
        if (clear) {
            w->slide = w->back = 0;
            out[0] = cur[0];
            out[1] = cur[1];
            return 0;
        }
        int mx = 0, my = 0;
        double along = speed + (w->smooth ? w->carry[0] : 0.0); /* the slide's own remainder (carry[0]) */
        if (s == 1) my = ftol(-along);
        else if (s == 2) my = ftol(along);
        else if (s == 3) mx = ftol(-along);
        else if (s == 4) mx = ftol(along);
        if (w->smooth) w->carry[0] = along - (double)abs(mx + my);
        const int32_t n[2] = { cur[0] + mx, cur[1] + my };
        int32_t o[2];
        /* following a wall every body blocks (mask 0xff), whatever the caller's mask */
        sf_nav_move_slide(env->nav, cur, box, n, 0, env->all, env->nall, 0, w->back, o);
        if (o[0] == cur[0] && o[1] == cur[1]) { /* it did not move: turn about */
            int nb = w->back == 1 ? 2 : w->back == 2 ? 1 : w->back == 3 ? 4 : w->back == 4 ? 3 : env->mode;
            int old = w->slide;
            w->slide = nb;
            w->back = old;
        }
        if ((mx == 0 && o[0] != cur[0]) || (my == 0 && o[1] != cur[1])) {
            /* the hint's nudge carried the box round a corner: head for the goal again when it
             * now lies that way */
            int ey = aim[1] - o[1], ex = aim[0] - o[0];
            int bk = w->back;
            int ns = 0, nb = 0;
            if (ey > 0) {
                if (ex > 0)      { if (bk == 3) { ns = 3; nb = 2; } else if (bk == 1) { ns = 1; nb = 4; } }
                else if (ex < 0) { if (bk == 4) { ns = 4; nb = 2; } else if (bk == 2) { ns = 2; nb = 3; } }
            } else if (ey < 0) {
                if (ex > 0)      { if (bk == 3) { ns = 3; nb = 1; } else if (bk == 1) { ns = 1; nb = 4; } }
                else if (ex < 0) { if (bk == 4) { ns = 4; nb = 1; } else if (bk == 2) { ns = 2; nb = 3; } }
            }
            w->slide = ns;
            w->back = nb;
        }
        cur[0] = o[0];
        cur[1] = o[1];
    }

done:
    out[0] = cur[0];
    out[1] = cur[1];
    if (!stop_at_pass && (w->start[0] - aim[0]) * (cur[0] - aim[0]) < 0 &&
        (cur[1] - aim[1]) * (w->start[1] - aim[1]) < 0)
        return 0;
    return 1;
}

int sf_walk_move(sf_walk *w, const sf_walk_env *env, const int32_t cur[2], const int32_t goal[2],
                 const int32_t aim[2], const int32_t box[4], double speed, int stop_at_pass,
                 int32_t out[2]) {
    int rc = walk_move(w, env, cur, goal, aim, box, speed, stop_at_pass, out);
    w->ended = !rc;
    return rc;
}
