#include "play_input.h"

#include <stdio.h>
#include <string.h>

void in_init(sf_input *in, int cx, int cy) {
    memset(in, 0, sizeof *in);
    in->cx = in->pcx = in->raw_cx = cx;
    in->cy = in->pcy = in->raw_cy = cy;
}

void in_button_event(sf_input *in, int btn, int down) {
    if (btn < 0 || btn > 1) return;
    in->raw_down[btn] = down;
    if (down) in->raw_press[btn] = 1;
}

void in_motion_event(sf_input *in, int x, int y) {
    in->raw_cx = x;
    in->raw_cy = y;
}

void in_poll(sf_input *in, int w, int h) {
    in->pcx = in->cx;
    in->pcy = in->cy;
    in->cx = in->raw_cx;
    in->cy = in->raw_cy;
    int outside = in->cx < 0 || in->cx > w - 1 || in->cy < 0 || in->cy > h - 1;
    for (int i = 0; i < 2; i++) {
        in_btn *b = &in->b[i];
        b->prev = b->down;
        b->down = in->raw_down[i] || in->raw_press[i];
        in->raw_press[i] = 0;
        if (outside) b->down = 0;
        b->changed = b->down != b->prev;
        b->pressed = b->changed && b->down;
        b->released = b->changed && !b->down;
        b->held = b->down ? b->held + 1 : 0;
    }
}

int in_weapon_state(int subtype) {
    switch (subtype) {
    case 0: return 8;
    case 1: return 10;
    case 3: return 9;
    case 4: return 0x13;
    case 5: return 0x14;
    default: return 7;
    }
}

int in_is_bow_state(int st) { return st >= 0x13 && st <= 0x14; }

void in_aim(sf_in_state *s, int wx, int wy) {
    s->aim_set = 1;
    s->aim_x = wx;
    s->aim_y = wy;
}

void in_head(sf_in_state *s, const sf_input *in, int tab) {
    int l_held = in->b[IN_LEFT].down && !in->b[IN_LEFT].pressed;
    int r_held = in->b[IN_RIGHT].down && !in->b[IN_RIGHT].pressed && s->attack_mode;
    if ((!l_held && !r_held) || tab) s->hold_flag = 0;
}

int in_hold_fire(const sf_in_state *s, const sf_input *in, int tab, int wstate) {
    int l_held = in->b[IN_LEFT].down && !in->b[IN_LEFT].pressed;
    int r_held = in->b[IN_RIGHT].down && !in->b[IN_RIGHT].pressed && s->attack_mode;
    if (!s->hold_flag || (!l_held && !r_held) || tab) return 0;
    return in_is_bow_state(wstate);
}

int in_warrior_map(int class6, int wstate) {
    if (!class6) return wstate;
    return wstate == 8 ? 0xb : wstate == 9 ? 0xc : wstate == 10 ? 0xd : wstate;
}

int in_warrior_blow(const sf_input *in, int class6, int wstate) {
    if (!in->b[IN_LEFT].down || !in->b[IN_RIGHT].pressed || !class6) return 0;
    if (wstate != 8 && wstate != 9 && wstate != 10) return 0;
    return in_warrior_map(1, wstate);
}

int in_hover_walk(const sf_input *in, int btn, const in_hover *list, int n, in_hover_fn fn, void *user) {
    if (!in->b[btn].pressed) return -1;
    for (int i = n - 1; i >= 0; i--)
        if (fn(user, &list[i])) return i;
    return -1;
}

/* ---- --test-input ---- */

static int g_fail;
#define CHECK(c, ...) do { if (!(c)) { g_fail++; fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); } } while (0)

/* one tick: the events of the tick (the buttons' state), then the poll */
static void tick_in(sf_input *in, int l, int r, int cx, int cy) {
    in_motion_event(in, cx, cy);
    in_button_event(in, IN_LEFT, l);
    in_button_event(in, IN_RIGHT, r);
    in_poll(in, 640, 480);
}

typedef struct { int calls, order[8], take_kind; } walk_log;
static int walk_fn(void *u, const in_hover *h) {
    walk_log *w = u;
    w->order[w->calls++ & 7] = h->idx;
    return h->kind == w->take_kind;
}

int in_selftest(void) {
    g_fail = 0;
    sf_input in;
    sf_in_state st = { 0 };

    /* the poll: edges, held count, the screen's edge */
    in_init(&in, 100, 100);
    tick_in(&in, 0, 0, 100, 100);
    CHECK(!in.b[0].down && !in.b[0].pressed && in.b[0].held == 0, "idle poll");
    tick_in(&in, 1, 0, 100, 100);
    CHECK(in.b[0].pressed && in.b[0].down && in.b[0].held == 1, "press tick: pressed, held 1");
    tick_in(&in, 1, 0, 100, 100);
    CHECK(!in.b[0].pressed && in.b[0].down && in.b[0].held == 2, "second tick: held, not pressed (held %d)", in.b[0].held);
    tick_in(&in, 0, 0, 100, 100);
    CHECK(in.b[0].released && !in.b[0].down && in.b[0].held == 0, "release edge");
    /* a click let go inside one tick still reads as a press for that tick */
    in_button_event(&in, IN_LEFT, 1);
    in_button_event(&in, IN_LEFT, 0);
    in_poll(&in, 640, 480);
    CHECK(in.b[0].pressed, "a quick click is kept for one poll");
    in_poll(&in, 640, 480);
    CHECK(in.b[0].released, "and released on the next");
    /* outside the screen the button reads as up */
    tick_in(&in, 1, 0, 640, 100);
    CHECK(!in.b[0].down, "cursor at x 640 (outside 0..639): button up");
    tick_in(&in, 1, 0, 639, 479);
    CHECK(in.b[0].pressed, "cursor at 639,479: the press shows (%d)", in.b[0].pressed);
    tick_in(&in, 0, 0, 100, 100);

    /* the stored aim (+0x1268): the point of the click that began the attack */
    memset(&st, 0, sizeof st);
    CHECK(!st.aim_set, "no aim before a click");
    in_aim(&st, 1234, -567);
    CHECK(st.aim_set && st.aim_x == 1234 && st.aim_y == -567, "the aim keeps the click's world point");

    /* hold-fire (0x4488c0): the flag is set by the first bow state, the left button held on fires every tick */
    in_init(&in, 100, 100);
    memset(&st, 0, sizeof st);
    st.attack_mode = 1;
    int bow = in_weapon_state(5);
    CHECK(bow == 0x14 && in_weapon_state(4) == 0x13 && in_weapon_state(0) == 8 && in_weapon_state(1) == 10 &&
          in_weapon_state(3) == 9 && in_weapon_state(-1) == 7, "weapon states");
    int shots = 0, fires = 0;
    for (int t = 0; t < 12; t++) {
        tick_in(&in, t >= 1 && t <= 8, 0, 100, 100); /* left held ticks 1..8 */
        in_head(&st, &in, 0);
        int f = in_hold_fire(&st, &in, 0, bow);
        if (!f && in.b[0].pressed) { shots++; st.hold_flag = 1; } /* the click's own shot enters the bow state */
        else if (f) fires++;
        else if (!in.b[0].down) st.hold_flag = 0;
    }
    CHECK(shots == 1, "one click shot (%d)", shots);
    CHECK(fires == 7, "held ticks 2..8 fire again each tick (%d)", fires);
    CHECK(!st.hold_flag, "flag cleared after the release");
    /* held without a bow state ever entered (ground click): nothing fires */
    in_init(&in, 100, 100);
    memset(&st, 0, sizeof st);
    st.attack_mode = 1;
    fires = 0;
    for (int t = 0; t < 6; t++) {
        tick_in(&in, t >= 1, 0, 100, 100);
        in_head(&st, &in, 0);
        fires += in_hold_fire(&st, &in, 0, bow);
    }
    CHECK(fires == 0, "no flag: no hold-fire (%d)", fires);
    /* TAB clears it */
    in_init(&in, 100, 100);
    memset(&st, 0, sizeof st);
    st.attack_mode = 1;
    st.hold_flag = 1;
    tick_in(&in, 1, 0, 100, 100);
    tick_in(&in, 1, 0, 100, 100);
    in_head(&st, &in, 1);
    CHECK(!st.hold_flag && !in_hold_fire(&st, &in, 1, bow), "TAB clears the flag");
    /* the right button held fires only in plain-attack mode, and not on a sword */
    in_init(&in, 100, 100);
    memset(&st, 0, sizeof st);
    st.attack_mode = 1;
    st.hold_flag = 1;
    tick_in(&in, 0, 1, 100, 100);
    tick_in(&in, 0, 1, 100, 100);
    in_head(&st, &in, 0);
    CHECK(in_hold_fire(&st, &in, 0, bow), "right held in attack mode fires");
    CHECK(!in_hold_fire(&st, &in, 0, in_weapon_state(0)), "a sword does not hold-fire");
    st.attack_mode = 0;
    in_head(&st, &in, 0);
    CHECK(!st.hold_flag && !in_hold_fire(&st, &in, 0, bow), "right held in magic mode: flag cleared, no fire");

    /* the Warrior's two-button blow (0x448740) */
    in_init(&in, 100, 100);
    tick_in(&in, 1, 0, 100, 100);
    CHECK(in_warrior_blow(&in, 1, 8) == 0, "no right press: nothing");
    tick_in(&in, 1, 1, 100, 100);
    CHECK(in_warrior_blow(&in, 1, 8) == 0xb && in_warrior_blow(&in, 1, 9) == 0xc && in_warrior_blow(&in, 1, 10) == 0xd,
          "left held + right pressed: 0xb / 0xc / 0xd");
    CHECK(in_warrior_blow(&in, 0, 8) == 0, "not a Warrior");
    CHECK(in_warrior_blow(&in, 1, 7) == 0 && in_warrior_blow(&in, 1, 0x14) == 0, "no weapon / bowgun: no blow");
    tick_in(&in, 1, 1, 100, 100);
    CHECK(in_warrior_blow(&in, 1, 8) == 0, "right held, not pressed");
    tick_in(&in, 0, 1, 100, 100);
    tick_in(&in, 0, 0, 100, 100);
    tick_in(&in, 0, 1, 100, 100);
    CHECK(in_warrior_blow(&in, 1, 8) == 0, "left up: the right click is the plain one");
    CHECK(in_warrior_map(1, 8) == 0xb && in_warrior_map(0, 8) == 8 && in_warrior_map(1, 0x13) == 0x13, "warrior map");

    /* the hover list's walk: top first, on until a handler takes it, only on the press tick */
    in_hover list[3] = { { 1, 10 }, { 2, 20 }, { 3, 30 } }; /* [2] is the top */
    walk_log w;
    in_init(&in, 100, 100);
    tick_in(&in, 0, 0, 100, 100);
    memset(&w, 0, sizeof w);
    w.take_kind = 1;
    CHECK(in_hover_walk(&in, IN_LEFT, list, 3, walk_fn, &w) == -1 && w.calls == 0, "no press: no walk");
    tick_in(&in, 1, 0, 100, 100);
    int took = in_hover_walk(&in, IN_LEFT, list, 3, walk_fn, &w);
    CHECK(took == 0 && w.calls == 3 && w.order[0] == 30 && w.order[1] == 20 && w.order[2] == 10,
          "left press: 30, 20, 10 in turn, the last takes it (calls %d)", w.calls);
    memset(&w, 0, sizeof w);
    w.take_kind = 2;
    took = in_hover_walk(&in, IN_LEFT, list, 3, walk_fn, &w);
    CHECK(took == 1 && w.calls == 2, "the walk stops at the one that took it (%d)", w.calls);
    memset(&w, 0, sizeof w);
    w.take_kind = 9;
    took = in_hover_walk(&in, IN_LEFT, list, 3, walk_fn, &w);
    CHECK(took == -1 && w.calls == 3, "nobody takes it: the whole list (%d)", w.calls);
    memset(&w, 0, sizeof w);
    w.take_kind = 1;
    CHECK(in_hover_walk(&in, IN_RIGHT, list, 3, walk_fn, &w) == -1 && w.calls == 0, "the right button was not pressed");
    tick_in(&in, 1, 1, 100, 100);
    CHECK(in_hover_walk(&in, IN_LEFT, list, 3, walk_fn, &w) == -1, "left held: no walk");
    CHECK(in_hover_walk(&in, IN_RIGHT, list, 3, walk_fn, &w) == 0 && w.calls == 3, "right press walks the whole list down to its first");

    fprintf(stderr, g_fail ? "test-input: %d failure(s)\n" : "test-input: ALL PASS\n", g_fail);
    return g_fail;
}
