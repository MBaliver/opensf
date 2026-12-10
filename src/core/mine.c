#include "mine.h"

#include <math.h>

int sf_mine_pattern(int age) { return age >= SF_MINE_ARM_AGE; }

int sf_mine_beeps(int age) { return age >= SF_MINE_ARM_AGE && age % SF_MINE_BEEP_EVERY == 0; }

int sf_mine_window(int age, int start, int end) { return start != -1 && start <= age && (end == -1 || age <= end); }

int sf_mine_can_strike(int age) { return sf_mine_window(age, SF_MINE_STRIKE_AGE, -1); }

void sf_mine_tail_init(sf_mine_tail *t, int32_t x, int32_t y) {
    t->x = x;
    t->y = y;
    t->s = 1;
    t->dist = 0;
    t->vel = 0;
    for (int i = 0; i < SF_MINE_CHUNKS; i++) t->height[i] = t->trail[i] = 0;
}

/* The point `d` units from (x0, y0) along an angle, the engine's way
 * (0x4140a0): both offsets cut toward zero, up the screen is minus y. */
static void polar(int32_t x0, int32_t y0, double ang, int32_t d, int32_t *x, int32_t *y) {
    *x = x0 + (int32_t)(cos(ang) * d);
    *y = y0 - (int32_t)(sin(ang) * d);
}

int sf_mine_tail_tick(sf_mine_tail *t, int (*rnd)(void *), void *ctx, sf_mine_spawn out[SF_MINE_MAX_SPAWN],
                      int *n) {
    const double deg = 0.017453292519943295;
    *n = 0;
    int s = t->s;
    if (s >= 12 && s <= 40 && (s - 12) % 2 == 0) {
        t->dist += 50;
        for (int e = 1002; e <= 1003; e++) {
            double a = (rnd(ctx) % 360) * deg;
            sf_mine_spawn *o = &out[(*n)++];
            o->effect = e;
            polar(t->x, t->y, a, t->dist, &o->x, &o->y);
            o->speed = 0;
            o->heading = 0;
            o->life = 0;
            o->chunk = -1;
        }
    }
    if (s == 12) {
        t->vel = 1500;
        for (int i = 0; i < SF_MINE_CHUNKS; i++) {
            double a = (rnd(ctx) % 360) * deg;
            int32_t x, y;
            polar(t->x, t->y, a, 50, &x, &y);
            sf_mine_spawn *c = &out[(*n)++];
            c->effect = 1005 + i;
            c->x = x;
            c->y = y;
            c->speed = 20;
            c->heading = a;
            c->life = 60;
            c->chunk = i;
            sf_mine_spawn *k = &out[(*n)++];
            *k = *c;
            k->effect = 1004;
            k->chunk = 4 + i;
        }
    } else if (s > 12) {
        int dipped = 0;
        for (int i = 0; i < SF_MINE_CHUNKS; i++) {
            t->trail[i] = t->height[i];
            t->height[i] += t->vel / 10;
            if (t->height[i] < 0) dipped = 1;
        }
        if (dipped) t->vel = 400;
        else t->vel -= 100;
    }
    if (s == SF_MINE_TAIL_END) return 0;
    t->s++;
    return 1;
}
