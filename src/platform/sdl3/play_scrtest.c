/* sfplay --test-script: headless checks of the script and AI rules against the
 * shipped files (no window, no audio). Prints PASS/FAIL lines, returns 1 when
 * any check fails. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aid.h"
#include "scr.h"
#include "scs.h"
#include "loot.h"
#include "play.h"
#include "spell.h"
#include <dirent.h>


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
    sf_scr_host host = { &h, NULL, NULL, st_command, NULL };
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

static sf_loot_rng st_loot;
static int st_rand(void *user) { (void)user; return sf_loot_rand(&st_loot); }

/* Item 7: GETRANDAM is lo + rand() % (hi - lo + 1) on the C runtime's stream. */
static void test_getrandam(void) {
    sf_scs_op ops[3] = { { 1, 0 }, { 1, 0 }, { 5, 1 } };
    sf_scs_cmd cmd = { SF_SCS_OP_GETRANDAM, 3, ops };
    sf_scs_sent sent = { 1, &cmd };
    sf_scs_status stt = { 0, SF_SCS_ST_ROUTIN, 0, 0 };
    sf_scs scs;
    memset(&scs, 0, sizeof scs);
    scs.nstatus = 1; scs.status = &stt;
    scs.nsentences = 1; scs.sentences = &sent;
    sf_scr_globals g;
    memset(&g, 0, sizeof g);
    static const int32_t cases[][2] = { { 1, 6 }, { -10, 10 }, { 5, 5 }, { 100, 1000 }, { 7, 3 }, { 4, 3 } };
    for (int c = 0; c < 6; c++) {
        sf_scr_host host = { NULL, NULL, NULL, NULL, st_rand };
        sf_scr vm;
        sf_scr_init(&vm, &scs, &g, &host, 1);
        sf_scr_add_net_flag(&vm, 1, -7777);
        sf_loot_rng ref;
        sf_loot_seed(&ref, 4242);
        st_loot = ref;
        int32_t lo = cases[c][0], hi = cases[c][1], span = hi - lo + 1;
        int32_t draw = sf_loot_rand(&ref);
        int32_t want = span == 0 ? lo : lo + draw % span;
        ops[0].value = lo;
        ops[1].value = hi;
        sf_scr_run(&vm, SF_SCS_ST_ROUTIN, 0);
        char what[64];
        snprintf(what, sizeof what, "GETRANDAM %d %d", (int)lo, (int)hi);
        st_check(what, sf_scr_net_flag(&vm, 1, -1), want);
        st_check("  took exactly one draw", st_loot.state, ref.state);
        sf_scr_free(&vm);
    }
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
    sf_scr_host host = { &h, NULL, NULL, st_command, NULL };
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

/* The first seed whose next roll mod `m` is `want`. */
static uint32_t seed_for(long m, long want) {
    for (uint32_t sd = 1;; sd++) {
        sf_rng r;
        sf_rng_seed(&r, sd);
        if (sf_rng_next(&r) % m == want) return sd;
    }
}

static const sf_aid_entry *think_gap(const sf_aid_list *l, int32_t gap, int32_t cgap) {
    sf_ai ai;
    sf_rng r;
    int fresh;
    memset(&ai, 0, sizeof ai);
    ai.event = SF_AI_WAIT;
    sf_rng_seed(&r, 1);
    return sf_ai_think(&ai, l, 100, gap, cgap, 0, &r, &fresh);
}

static const sf_aid_entry *think(const sf_aid_list *l, uint32_t seed, uint32_t *after) {
    sf_ai ai;
    sf_rng r;
    int fresh;
    memset(&ai, 0, sizeof ai);
    ai.event = SF_AI_WAIT;
    sf_rng_seed(&r, seed);
    const sf_aid_entry *x = sf_ai_think(&ai, l, 100, -1, -1, 0, &r, &fresh);
    if (after) *after = r.state;
    return x;
}

/* Item 4: the roll walks the candidates in reverse file order; a weight sum of 0 picks the
 * last one listed and takes no random number. */
static void test_chooser(const char *gamedir) {
    sf_aid_entry e[2];
    memset(e, 0, sizeof e);
    e[0].action = SF_AI_WAIT;    e[0].param[SF_AIP_WEIGHT] = 100; e[0].param[SF_AIP_TICKS] = 5;
    e[1].action = SF_AI_WANDER;  e[1].param[SF_AIP_WEIGHT] = 50;  e[1].param[SF_AIP_TICKS] = 5;
    sf_aid_list l;
    memset(&l, 0, sizeof l);
    l.entries[SF_AI_WAIT] = e;
    l.count[SF_AI_WAIT] = 2;
    const sf_aid_entry *x = think(&l, seed_for(150, 10), NULL);
    st_check("roll 10 of 150 picks B (listed second, walked first)", x ? x->action : -1, SF_AI_WANDER);
    x = think(&l, seed_for(150, 49), NULL);
    st_check("roll 49 picks B", x ? x->action : -1, SF_AI_WANDER);
    x = think(&l, seed_for(150, 50), NULL);
    st_check("roll 50 picks A", x ? x->action : -1, SF_AI_WAIT);
    x = think(&l, seed_for(150, 149), NULL);
    st_check("roll 149 picks A", x ? x->action : -1, SF_AI_WAIT);
    e[0].param[SF_AIP_WEIGHT] = 0;
    e[1].param[SF_AIP_WEIGHT] = 0;
    uint32_t after;
    x = think(&l, 12345, &after);
    st_check("weight sum 0 picks the last listed", x ? x->action : -1, SF_AI_WANDER);
    st_check("and takes no random number", after, 12345);

    /* Item 5: "use distance" (300..900) also passes on the companion when no player is in range */
    sf_aid_entry far_e;
    memset(&far_e, 0, sizeof far_e);
    far_e.action = SF_AI_MELEE0;
    far_e.param[SF_AIP_WEIGHT] = 10;
    far_e.cond[3] = 1; far_e.cond[4] = 300; far_e.cond[5] = 900;
    sf_aid_list fl;
    memset(&fl, 0, sizeof fl);
    fl.entries[SF_AI_WAIT] = &far_e;
    fl.count[SF_AI_WAIT] = 1;
    st_check("player in range", think_gap(&fl, 500, -1) != NULL, 1);
    st_check("player out of range, no companion", think_gap(&fl, 100, -1) != NULL, 0);
    st_check("player out of range, companion in range", think_gap(&fl, 100, 500) != NULL, 1);
    st_check("both out of range", think_gap(&fl, 100, 1000) != NULL, 0);
    st_check("no player at all, companion in range", think_gap(&fl, -1, 899) != NULL, 1);
    st_check("range edges are inclusive", think_gap(&fl, 300, -1) != NULL && think_gap(&fl, -1, 900) != NULL, 1);

    /* the shipped lists: every weight is positive, so the walk above is the only change */
    char path[1024];
    snprintf(path, sizeof path, "%s/System/Game/Parameter/Control.aid", gamedir);
    sf_aid a;
    if (sf_aid_load(&a, path) != 0) { printf("FAIL load %s\n", path); st_fail++; return; }
    long nonpos = 0, entries = 0;
    for (int i = 0; i < a.nlists; i++)
        for (int ev = 0; ev < SF_AID_NEVENTS; ev++)
            for (int k = 0; k < a.lists[i].count[ev]; k++) {
                entries++;
                nonpos += a.lists[i].entries[ev][k].param[SF_AIP_WEIGHT] <= 0;
            }
    st_check("shipped entries with a weight <= 0", nonpos, 0);
    printf("     (%ld entries in %d lists)\n", entries, a.nlists);
    sf_aid_free(&a);
}

/* Item 6 survey: does a shipped list name an attack or spell slot its enemy lacks? Counts, over
 * every enemy of every scenario, the entries that OpenSF's old `allowed` mask would have dropped. */
static void survey_slots(const char *gamedir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/System/Game/Parameter/Control.aid", gamedir);
    sf_aid a;
    if (sf_aid_load(&a, path) != 0) { printf("FAIL load %s\n", path); st_fail++; return; }
    snprintf(path, sizeof path, "%s/Scenario", gamedir);
    DIR *d = opendir(path);
    struct dirent *de;
    long enemies = 0, nolist = 0, melee_lack = 0, spell_lack = 0, spell_noshape = 0;
    static sf_enemy_rec recs[512];
    while (d && (de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        snprintf(path, sizeof path, "%s/Scenario/%s/Scenario.Mct", gamedir, de->d_name);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long len = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *buf = malloc((size_t)len);
        if (buf && fread(buf, 1, (size_t)len, f) == (size_t)len) {
            int n = sf_enemy_scan_mct(buf, len, recs, 512);
            for (int i = 0; i < n && i < 512; i++) {
                const sf_enemy_stats *es = &recs[i].stats;
                const sf_aid_list *l = sf_aid_find(&a, es->ai_name);
                enemies++;
                if (!l) { nolist++; continue; }
                for (int ev = 0; ev < SF_AID_NEVENTS; ev++)
                    for (int k = 0; k < l->count[ev]; k++) {
                        int act = l->entries[ev][k].action;
                        if (act >= SF_AI_MELEE0 && act < SF_AI_MELEE0 + SF_ENEMY_NATTACKS &&
                            es->attack[act - SF_AI_MELEE0] <= 0) {
                            melee_lack++;
                            printf("     %s enemy %d '%s' list '%s' event %d: melee slot %d, attack %d\n", de->d_name,
                                   (int)recs[i].id, recs[i].name, es->ai_name, ev, act - SF_AI_MELEE0,
                                   (int)es->attack[act - SF_AI_MELEE0]);
                        }
                        if (act >= SF_AI_SPELL0 && act < SF_AI_SPELL0 + SF_ENEMY_NATTACKS) {
                            int sp = es->spell_id[act - SF_AI_SPELL0];
                            if (sp < 0) {
                                spell_lack++;
                                printf("     %s enemy %d '%s' list '%s' event %d: spell slot %d, spell %d\n", de->d_name,
                                       (int)recs[i].id, recs[i].name, es->ai_name, ev, act - SF_AI_SPELL0, sp);
                            } else if (sf_spell_look_of(sp)->shape == SF_SPELL_NONE ||
                                       sf_spell_look_of(sp)->shape == SF_SPELL_SELF) {
                                spell_noshape++;
                            }
                        }
                    }
            }
        }
        free(buf);
        fclose(f);
    }
    if (d) closedir(d);
    printf("     survey: %ld enemies, %ld without a list, entries on a melee slot with no attack: %ld, on a spell slot with no spell: %ld, on a spell with no shape/self: %ld\n",
           enemies, nolist, melee_lack, spell_lack, spell_noshape);
    sf_aid_free(&a);
}

int script_selftest(const char *gamedir) {
    st_fail = 0;
    test_first_block(gamedir);
    test_onjudge(gamedir);
    test_getrandam();
    test_chooser(gamedir);
    survey_slots(gamedir);
    printf("%s: %d failure(s)\n", st_fail ? "FAIL" : "ALL PASS", st_fail);
    return st_fail ? 1 : 0;
}
