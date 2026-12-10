/* sfplay --test-script: headless checks of the script and AI rules against the
 * shipped files (no window, no audio). Prints PASS/FAIL lines, returns 1 when
 * any check fails. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aid.h"
#include "scr.h"
#include "scs.h"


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

int script_selftest(const char *gamedir) {
    st_fail = 0;
    test_first_block(gamedir);
    printf("%s: %d failure(s)\n", st_fail ? "FAIL" : "ALL PASS", st_fail);
    return st_fail ? 1 : 0;
}
