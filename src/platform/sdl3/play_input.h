/* The player's mouse input as the engine takes it: read once per 33 ms tick (0x4562f0), as the
 * left and right buttons' down, edge and held-tick words, then acted on by the click routine
 * (0x441c00) in its own order. SDL events only feed this state (in_button_event, in_motion_event);
 * nothing acts on an event. The decision rules that need no world (the bow's hold-fire 0x4488c0,
 * the Warrior's two-button blow 0x448740, the hover list's walk 0x448690 / 0x448aa0) live here so
 * that --test-input can feed them timed input. */
#ifndef PLAY_INPUT_H
#define PLAY_INPUT_H

enum { IN_LEFT = 0, IN_RIGHT = 1 };

/* One key's 0x1c-byte entry of the input block: +8 down, +4 down a tick ago, +0xc changed,
 * +0x10 pressed (changed to down), +0x14 released, +0x18 ticks held (1 on the press tick). */
typedef struct {
    int down, prev, changed, pressed, released, held;
} in_btn;

typedef struct {
    int cx, cy, pcx, pcy;    /* the cursor on the screen as of the last poll, and the poll before */
    int raw_cx, raw_cy;      /* what the events last said */
    int raw_down[2];         /* the buttons as the events left them */
    int raw_press[2];        /* a press the events saw since the last poll (kept for one poll even if let go) */
    in_btn b[2];
} sf_input;

void in_init(sf_input *in, int cx, int cy);
void in_button_event(sf_input *in, int btn, int down);
void in_motion_event(sf_input *in, int x, int y);
/* 0x4562f0: the once-a-tick read. A mouse button reads as up with the cursor outside the w x h screen. */
void in_poll(sf_input *in, int w, int h);

/* What the player keeps between ticks for the click routine. */
typedef struct {
    int hold_flag;           /* +0x1620: set when a bow state starts, cleared while no button is held on */
    int walk_hold;           /* +0x370: the left button was held 10 ticks while walking: let go stops */
    int attack_mode;         /* +0x1288: the plain attack is chosen (1), not a spell or nothing (0) */
    int aim_set;             /* +0x1268 has been written by a click that began an attack or a cast */
    int aim_x, aim_y;        /* the world point that click pointed at (the engine stores the angle toward it) */
} sf_in_state;

/* The click that begins an attack, a cast or a hold-fire shot (0x441c00, 0x448740, 0x4488c0, 0x449a40) stores
 * the angle toward the cursor's world point in +0x1268; the bowgun's bolt flies that way when it has no
 * enemy to follow. Keeps the point; the caller hands it to the game. */
void in_aim(sf_in_state *s, int wx, int wy);

/* The weapon state the engine picks by the weapon's subtype (0x450630): 8, 10, 9 for subtypes 0, 1, 3,
 * 0x13 the bow (4), 0x14 the bowgun (5), 7 for anything else. subtype < 0 = no weapon. */
int in_weapon_state(int subtype);
int in_is_bow_state(int st); /* 0x13 or 0x14 */

/* 0x441c00's head: the hold flag survives only while a button has been held past its first tick
 * (the left one, or the right in plain-attack mode) and TAB is up. */
void in_head(sf_in_state *s, const sf_input *in, int tab);

/* 0x4488c0: the bow fires again this tick (1) when the flag is set, the left button is held past
 * its first tick (or the right in attack mode), TAB is up and the weapon's state is a bow's. */
int in_hold_fire(const sf_in_state *s, const sf_input *in, int tab, int wstate);

/* 0x448740: left held (this tick's press counts) and right pressed on a Warrior (class 6) with a
 * weapon of state 8, 9 or 10 starts the chain blow 0xb, 0xc or 0xd; anything else 0. */
int in_warrior_blow(const sf_input *in, int class6, int wstate);

/* The Warrior's own blow states for the plain ones (0x441c00 and 0x449a40: 8 -> 0xb, 9 -> 0xc, 10 -> 0xd). */
int in_warrior_map(int class6, int wstate);

/* The hover list: what is under the cursor, ordered as the engine's list, the top one LAST.
 * The walk starts at the top and stops at the first handler that takes the click (returns 1). */
typedef struct { int kind, idx; } in_hover;
typedef int (*in_hover_fn)(void *user, const in_hover *h);
/* 0x448690 (left) / 0x448aa0: only when the button was pressed this tick. Returns the list index of the object whose
 * handler took the click (the handlers act as they take, so only one ever does), -1 when none did. */
int in_hover_walk(const sf_input *in, int btn, const in_hover *list, int n, in_hover_fn fn, void *user);

/* --test-input: timed input into the rules above. Returns the failures. */
int in_selftest(void);

#endif
