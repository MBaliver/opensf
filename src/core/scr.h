/* Scenario script interpreter: runs the trigger blocks of a Scenario.Scs.
 *
 * The interpreter owns the script variables and control flow. Everything
 * that touches the game world goes through sf_scr_host, so the core stays
 * free of platform and gameplay code. */
#ifndef SF_SCR_H
#define SF_SCR_H

#include <stddef.h>
#include <stdint.h>

#include "scs.h"

enum {
    SF_SCR_NQUEST = 64,
    SF_SCR_NWARP = 64,
    SF_SCR_NSAVE = 1000,
    SF_SCR_NEXSTRG = 10,
    SF_SCR_NMSGARG = 20,
};

/* Variables that outlive a scenario; a save file stores exactly these. */
typedef struct {
    int32_t quest[SF_SCR_NQUEST];      /* QUESTn: 0 = not started, 1 = taken, 2 = done */
    int32_t quest_done[SF_SCR_NQUEST]; /* set the first time a quest is flagged done */
    int32_t warp[SF_SCR_NWARP];        /* WARPn */
    int32_t save[SF_SCR_NSAVE];        /* SAVEn */
    int32_t exstrg[SF_SCR_NEXSTRG];    /* EXSTRGn */
} sf_scr_globals;

/* A query answer meaning "nothing to report": the command leaves its operands as they are. */
#define SF_SCR_NO_VALUE INT32_MIN

/* Values the host reports through sf_scr_host.query. */
typedef enum {
    SF_SCR_Q_PLAYER_LEVEL,
    SF_SCR_Q_PLAYER_SEX,
    SF_SCR_Q_GOLD,
    SF_SCR_Q_ENTRY_POINT,   /* spawn id the scenario was entered at */
    SF_SCR_Q_PLAY_MODE,     /* 0 = single player */
    SF_SCR_Q_MY_PLAYER_NO,
    SF_SCR_Q_ITEM_EXISTS,   /* a = Item.Ibn category, b = id */
    SF_SCR_Q_CHAR_X,        /* a = character number; SF_SCR_NO_VALUE when it does not exist */
    SF_SCR_Q_CHAR_Y,
    SF_SCR_Q_CHAR_CHECK,    /* CCHECKn */
    SF_SCR_Q_ENEMY_ALIVE,   /* a = enemy n (character 14000000 + n): 1 alive, 0 dead, -1 no such enemy */
    SF_SCR_Q_REPAIR_PRICE,  /* a = GETREPAIRPRICE's slot operand */
    SF_SCR_Q_UNIDENTIFIED,  /* 1 if the player carries an unidentified item */
    SF_SCR_Q_PLAYER_DIST,   /* a = character: 0 inside its zone, else the distance (b = 1: box to box, 0x4143c0); -1 unknown */
    SF_SCR_Q_PARTNER_KIND,  /* row of table 60 */
    SF_SCR_Q_PARTNER_LIFE,  /* a = 0 current, 1 maximum; -1 while the companion is down, SF_SCR_NO_VALUE with none */
    SF_SCR_Q_CARD_RESULT,   /* last card game: 0 draw, 1 won, 2 lost */
    SF_SCR_Q_PLAYER_LIFE,   /* a = 0 current, 1 maximum */
    SF_SCR_Q_PLAYER_MENTAL, /* a = 0 current, 1 maximum */
    SF_SCR_Q_ANGLE,         /* CALCANGLE: a = dx, b = dy; whole degrees, 0 = east, 90 = north */
    SF_SCR_Q_CHAR_TRANS,    /* a = object: its opacity 0..1000, -1 if it is not an object */
    SF_SCR_Q_SPELL_KNOWN,   /* a = spell: 1 once memorized */
    SF_SCR_Q_CLASS,         /* GETCLASS: 0 novice, 1 warrior, 2 hunter, 3 wizard, -1 other */
} sf_scr_query;

/* A TALK command: the host shows the text and later calls sf_scr_talk_end. */
typedef struct {
    int32_t msg_id;       /* Scenario.Scs string id */
    int32_t speaker;      /* character number the talk belongs to */
    int32_t window;       /* 0 = normal, 1 = partner window */
    int32_t cancel_item;  /* menu item chosen when the player backs out, -1 = none */
    int32_t y_offset;     /* -1 = default */
    int32_t status_of;    /* TALKPARTNERSTATUS: the companion whose sheet is the text
                           * (msg_id is unused), -1 = an ordinary TALK */
    int wants_result;     /* the script reads the chosen menu item */
} sf_scr_talk;

typedef struct {
    void *user;
    int32_t (*query)(void *user, sf_scr_query q, int32_t a, int32_t b);
    void (*talk)(void *user, const sf_scr_talk *t);
    /* Every command the interpreter does not resolve by itself, with its
     * operands already evaluated (opcode numbers: SF_SCS_OP_*). */
    void (*command)(void *user, int32_t opcode, const int32_t *args, int nargs);
    /* The C runtime's rand() (0..32767) the game shares with its other rolls; GETRANDAM
     * draws from it. NULL: the interpreter keeps a stream of its own, the same generator
     * (a linear congruential one, seeded from sf_scr_init's `seed`). */
    int (*rand)(void *user);
    /* The host's own store into a NET flag the script declares, in play mode 1 only (0x434920 case 5:
     * the engine tells every client on the map, 0x41be40, before it stores). NULL: nothing. */
    void (*net_store)(void *user, int32_t id, int32_t value);
} sf_scr_host;

typedef struct {
    const sf_scs *scs;
    sf_scr_globals *g;
    sf_scr_host host;
    sf_scs_flag *temp, *net;       /* live copies of the script's flag lists */
    int ntemp, nnet;
    sf_scs_op msg_args[SF_SCR_NMSGARG];
    sf_scs_op talk_result;         /* where the pending talk's choice goes */
    int32_t talk_speaker;
    int talk_pending;
    uint32_t rng;
    long steps;                    /* commands executed in the current run */
    int depth;
} sf_scr;

/* Binds an interpreter to a parsed script (which must outlive it) and to the
 * persistent variables. Returns 0 on success, -1 on allocation failure. */
int sf_scr_init(sf_scr *vm, const sf_scs *scs, sf_scr_globals *g, const sf_scr_host *host,
                uint32_t seed);
void sf_scr_free(sf_scr *vm);

/* Declares one more net flag. The engine keeps each placed character's
 * SHOW/EXST/MEAN state in net flags the script file does not list; the host
 * adds them (see sf_scr_show_flag) before running anything. Returns 0, or -1
 * on allocation failure. An id already declared keeps its value. */
int sf_scr_add_net_flag(sf_scr *vm, int32_t id, int32_t value);
/* Net flag ids of a character's three state flags; SETACTIVE and SETINACTIVE
 * set all of them. */
static inline int32_t sf_scr_show_flag(int32_t ch) { return ch + 100000000; }
static inline int32_t sf_scr_exst_flag(int32_t ch) { return ch + 200000000; }
static inline int32_t sf_scr_mean_flag(int32_t ch) { return ch + 300000000; }

/* Whether the script has a block of `type` for `target`. */
int sf_scr_has_block(const sf_scr *vm, int32_t type, int32_t target);

/* Runs the blocks of `type` (SF_SCS_ST_*) bound to `target`: only the first one for
 * CHECK, TALKEND, RECVNETFLAG, ENEMYDEAD and ROUTIN (as the original), all for the rest. Returns the
 * number of blocks run. */
int sf_scr_run(sf_scr *vm, int32_t type, int32_t target);
/* Runs, in file order, every [ONJUDGE c] block whose character `hit(user, c)` reports as
 * touching the player (the exe's per-tick walk, 0x4305d0: it runs on every tick of the
 * overlap, with no entry latch, and goes on after a CHANGESCENARIO). Returns the number run. */
int sf_scr_run_onjudge(sf_scr *vm, int (*hit)(void *user, int32_t ch), void *user);
/* Reports the end of the talk the host was last handed: stores the chosen
 * menu item (ignored for plain messages) and runs the speaker's TALKEND
 * block, which may start the next talk. */
void sf_scr_talk_end(sf_scr *vm, int32_t choice);

/* Expands the printf directives (%d, %9d) of a message text with the
 * arguments set by SETMSGDEFINE. `text` is the script's own string or a
 * translation of it. Returns dst. */
char *sf_scr_format(const sf_scr *vm, const char *text, char *dst, size_t dst_sz);

/* A client's receipt of the host's NET flag message (0x430a40, play mode 2 only): stores the value if the
 * script declares the flag, then runs its [RECVNETFLAG id] block. Returns the blocks run (0 outside mode 2). */
int sf_scr_recv_netflag(sf_scr *vm, int32_t id, int32_t value);
/* Sets a declared NET flag without telling the host callback (the snapshot's table). Returns 1 if it exists. */
int sf_scr_set_net_flag(sf_scr *vm, int32_t id, int32_t value);
/* The parameter of the first block of `type` for `target`, -1 if there is none ([CHECK c] with param 1 is [CHECKNET]). */
int32_t sf_scr_block_param(const sf_scr *vm, int32_t type, int32_t target);
/* Reads a net flag. Returns `fallback` if it was never declared. */
int32_t sf_scr_net_flag(const sf_scr *vm, int32_t id, int32_t fallback);

#endif
