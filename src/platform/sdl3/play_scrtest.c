/* sfplay --test-script: headless checks of the script and AI rules against the
 * shipped files (no window, no audio). Prints PASS/FAIL lines, returns 1 when
 * any check fails. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aid.h"
#include "scr.h"
#include "scs.h"
#include "play.h"


static int st_fail;

static void st_check(const char *what, long got, long want) {
    printf("%s %s: got %ld, want %ld\n", got == want ? "PASS" : "FAIL", what, got, want);
    if (got != want) st_fail++;
}

typedef struct {
    int sounds;     /* PLAYSOUND commands seen */
    int commands;
} st_host;

static void st_command(void *user, int32_t opcode, const int32_t *args, int nargs) {
    st_host *h = user;
    (void)args; (void)nargs;
    h->commands++;
    if (opcode == SF_SCS_OP_PLAYSOUND) h->sounds++;
}

static int st_open(const char *gamedir, const char *scen, sf_scs *scs) {
    char path[1024];
    snprintf(path, sizeof path, "%s/Scenario/%s/Scenario.Scs", gamedir, scen);
    if (sf_scs_load(scs, path) != 0) {
        printf("FAIL load %s\n", path);
        st_fail++;
        return -1;
    }
    return 0;
}

/* Item 1: only the first block per (type, character) runs for CHECK, TALKEND,
 * ENEMYDEAD and ROUTIN. */
static void test_first_block(const char *gamedir) {
    sf_scs scs;
    if (st_open(gamedir, "01020001", &scs)) return;
    sf_scr_globals g;
    memset(&g, 0, sizeof g);
    st_host h = { 0, 0 };
    sf_scr_host host = { &h, NULL, NULL, st_command };
    sf_scr vm;
    sf_scr_init(&vm, &scs, &g, &host, 1);
    static const int32_t objs[] = { 10040000, 10040001, 10040010 };
    for (int i = 0; i < 3; i++) {
        sf_scr_add_net_flag(&vm, sf_scr_show_flag(objs[i]), 7);
        sf_scr_add_net_flag(&vm, sf_scr_mean_flag(objs[i]), 7);
    }
    int ran = sf_scr_run(&vm, SF_SCS_ST_CHECK, 10040001);
    st_check("CHECKNET 10040001 blocks run", ran, 1);
    st_check("chest 10040000 shown", sf_scr_net_flag(&vm, sf_scr_show_flag(10040000), -1), 1);
    st_check("chest 10040010 untouched", sf_scr_net_flag(&vm, sf_scr_show_flag(10040010), -1), 7);
    st_check("closed chest 10040001 hidden", sf_scr_net_flag(&vm, sf_scr_show_flag(10040001), -1), 0);
    sf_scr_free(&vm);
    sf_scs_free(&scs);
}

static int hit_all(void *user, int32_t ch) { (void)user; (void)ch; return 1; }
static int hit_one;
static int hit_char(void *user, int32_t ch) { (void)user; return ch == hit_one; }

/* Item 3: [ONJUDGE] runs every block whose character reports a hit, on every call, in file
 * order; the hit is the player's 160 x 160 box overlapping the rect, closed intervals. */
static void test_onjudge(const char *gamedir) {
    sf_scs scs;
    if (st_open(gamedir, "01020001", &scs)) return;
    int total = 0, first = -1;
    for (int i = 0; i < scs.nstatus; i++)
        if (scs.status[i].type == SF_SCS_ST_ONJUDGE) {
            total++;
            if (first < 0) first = scs.status[i].target;
        }
    sf_scr_globals g;
    memset(&g, 0, sizeof g);
    st_host h = { 0, 0 };
    sf_scr_host host = { &h, NULL, NULL, st_command };
    sf_scr vm;
    sf_scr_init(&vm, &scs, &g, &host, 1);
    st_check("01020001 has ONJUDGE blocks", total > 0, 1);
    st_check("every ONJUDGE runs when all hit", sf_scr_run_onjudge(&vm, hit_all, NULL), total);
    st_check("and again on the next tick (no latch)", sf_scr_run_onjudge(&vm, hit_all, NULL), total);
    hit_one = first;
    int same = 0;
    for (int i = 0; i < scs.nstatus; i++)
        same += scs.status[i].type == SF_SCS_ST_ONJUDGE && scs.status[i].target == first;
    st_check("only the touched character's blocks", sf_scr_run_onjudge(&vm, hit_char, NULL), same);
    sf_scr_free(&vm);
    sf_scs_free(&scs);

    sf_mct_obj o;
    memset(&o, 0, sizeof o);
    o.x = 1000; o.y = 2000;
    o.rect[0] = 0; o.rect[1] = 0; o.rect[2] = 100; o.rect[3] = 100;
    st_check("box touches the min side (x + 79 >= 1000)", zone_contains(&o, 921, 2050), 1);
    st_check("box short of the min side", zone_contains(&o, 920, 2050), 0);
    st_check("box touches the max side (x - 80 <= 1100)", zone_contains(&o, 1180, 2050), 1);
    st_check("box past the max side", zone_contains(&o, 1181, 2050), 0);
    st_check("y min side", zone_contains(&o, 1050, 1921), 1);
    st_check("y past the min side", zone_contains(&o, 1050, 1920), 0);
    o.rect[2] = 0; o.rect[3] = 0;
    st_check("a zone of width 0 is not skipped", zone_contains(&o, 1000 + 79, 2000), 1);
}

int script_selftest(const char *gamedir) {
    st_fail = 0;
    test_first_block(gamedir);
    test_onjudge(gamedir);
    printf("%s: %d failure(s)\n", st_fail ? "FAIL" : "ALL PASS", st_fail);
    return st_fail ? 1 : 0;
}
