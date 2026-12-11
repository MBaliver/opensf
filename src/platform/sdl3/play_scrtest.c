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
#include "mct.h"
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
    sf_scr_host host = { &h, NULL, NULL, st_command, NULL, NULL };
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
        sf_scr_host host = { NULL, NULL, NULL, NULL, st_rand, NULL };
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

/* Reads that find nothing give -1 (0x4346b0). */
static int32_t nothing_query(void *user, sf_scr_query q, int32_t a, int32_t b) {
    (void)user; (void)b;
    if (q == SF_SCR_Q_ENEMY_ALIVE) return a == 1 ? 1 : a == 2 ? 0 : -1;
    if (q == SF_SCR_Q_CHAR_X) return a == 0 ? 123 : SF_SCR_NO_VALUE;
    return 0;
}

static void test_missing_reads(void) {
    /* SETFLAG NET1 <operand> for each kind of operand that can find nothing */
    static const sf_scs_op reads[][1] = {
        { { 4, 99 } }, { { 5, 99 } }, { { 3, 1 } }, { { 3, 2 } }, { { 3, 3 } }, { { 6, 0 } }, { { 6, 10099000 } },
        { { 77, 0 } }, { { 1, 5 } },
    };
    static const int32_t want[] = { -1, -1, 1, 0, -1, 123, -1, -1, 5 };
    static const char *const names[] = { "undeclared TEMP", "undeclared NET", "ELIV of a live enemy", "ELIV of a dead one",
                                         "ELIV of a missing one", "CPOSX of the player", "CPOSX of a missing character",
                                         "an unknown operand type", "a number" };
    for (int i = 0; i < 9; i++) {
        sf_scs_op ops[2] = { { 5, 1 }, reads[i][0] };
        sf_scs_cmd cmd = { SF_SCS_OP_SETFLAG, 2, ops };
        sf_scs_sent sent = { 1, &cmd };
        sf_scs_status stt = { 0, SF_SCS_ST_ROUTIN, 0, 0 };
        sf_scs scs;
        memset(&scs, 0, sizeof scs);
        scs.nstatus = 1; scs.status = &stt;
        scs.nsentences = 1; scs.sentences = &sent;
        sf_scr_globals g;
        memset(&g, 0, sizeof g);
        sf_scr_host host = { NULL, nothing_query, NULL, NULL, NULL, NULL };
        sf_scr vm;
        sf_scr_init(&vm, &scs, &g, &host, 1);
        sf_scr_add_net_flag(&vm, 1, 777);
        sf_scr_run(&vm, SF_SCS_ST_ROUTIN, 0);
        st_check(names[i], sf_scr_net_flag(&vm, 1, -9), want[i]);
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
    sf_scr_host host = { &h, NULL, NULL, st_command, NULL, NULL };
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

/* Item 8: the runner's depth and step caps are safety nets. For every shipped scenario this
 * bounds, over all the sentences a block can start, the deepest nesting and the most commands one
 * run can execute if every IF is taken and every ROUTIN (a variable operand counts as any of
 * them) is called. An acyclic call graph with both bounds under the caps proves no run reaches
 * them. */
enum { SCR_MAX_DEPTH = 64, SCR_MAX_STEPS = 200000 };

typedef struct {
    const sf_scs *scs;
    int *state;       /* 0 new, 1 on the stack, 2 done */
    long *steps;      /* worst case commands of the sentence and everything it can start */
    int *depth;       /* worst case nesting below and including it */
    int cyclic;
} bound_t;

static void bound_sentence(bound_t *b, int s);

static void bound_child(bound_t *b, int child, long *steps, int *depth) {
    if (child < 0 || child >= b->scs->nsentences) return;
    bound_sentence(b, child);
    *steps += b->steps[child];
    if (b->depth[child] > *depth) *depth = b->depth[child];
}

static void bound_sentence(bound_t *b, int s) {
    if (b->state[s] == 2) return;
    if (b->state[s] == 1) { b->cyclic = 1; return; }
    b->state[s] = 1;
    long steps = 0;
    int deepest = 0;
    const sf_scs_sent *sent = &b->scs->sentences[s];
    for (int i = 0; i < sent->ncmds; i++) {
        const sf_scs_cmd *c = &sent->cmds[i];
        steps++;
        if (c->opcode == SF_SCS_OP_IF && c->nops >= 4) {
            bound_child(b, c->ops[3].value, &steps, &deepest);
        } else if ((c->opcode == SF_SCS_OP_ROUTIN || c->opcode == SF_SCS_OP_ROUTINNET) && c->nops >= 1) {
            int constant = c->ops[0].type == 0 || c->ops[0].type == 1;
            long best_steps = 0;
            int best_depth = 0;
            for (int k = 0; k < b->scs->nstatus; k++) {
                const sf_scs_status *st = &b->scs->status[k];
                long cs = 0;
                int cd = 0;
                if (st->type != SF_SCS_ST_ROUTIN || (constant && st->target != c->ops[0].value)) continue;
                bound_child(b, st->sentence, &cs, &cd);
                if (cs > best_steps) best_steps = cs;
                if (cd > best_depth) best_depth = cd;
                if (constant) break; /* the first block with that id is the one that runs */
            }
            steps += best_steps; /* one routine runs, whichever the variable names */
            if (best_depth > deepest) deepest = best_depth;
        }
    }
    b->steps[s] = steps;
    b->depth[s] = deepest + 1;
    b->state[s] = 2;
}

static void check_limits(const char *gamedir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/Scenario", gamedir);
    DIR *d = opendir(path);
    struct dirent *de;
    int files = 0, cyclic = 0;
    long worst_steps = 0;
    int worst_depth = 0;
    char worst_at[300] = "";
    while (d && (de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        sf_scs scs;
        snprintf(path, sizeof path, "%s/Scenario/%s/Scenario.Scs", gamedir, de->d_name);
        if (sf_scs_load(&scs, path) != 0) continue;
        files++;
        bound_t b = { &scs, calloc((size_t)scs.nsentences + 1, sizeof(int)),
                      calloc((size_t)scs.nsentences + 1, sizeof(long)),
                      calloc((size_t)scs.nsentences + 1, sizeof(int)), 0 };
        for (int k = 0; k < scs.nstatus; k++) {
            int s = scs.status[k].sentence;
            if (s < 0 || s >= scs.nsentences) continue;
            bound_sentence(&b, s);
            if (b.steps[s] > worst_steps) { worst_steps = b.steps[s]; snprintf(worst_at, sizeof worst_at, "%s", de->d_name); }
            if (b.depth[s] > worst_depth) worst_depth = b.depth[s];
        }
        cyclic += b.cyclic;
        free(b.state); free(b.steps); free(b.depth);
        sf_scs_free(&scs);
    }
    if (d) closedir(d);
    printf("     %d scripts, worst run %ld commands (%s), deepest nesting %d\n", files, worst_steps, worst_at, worst_depth);
    st_check("shipped scripts with a recursive ROUTIN or IF", cyclic, 0);
    st_check("worst-case commands per run below the cap (200000)", worst_steps < SCR_MAX_STEPS, 1);
    st_check("deepest nesting below the cap (64)", worst_depth < SCR_MAX_DEPTH, 1);
}

/* Item 8: the loaders are as lax as the originals and never read out of bounds (run under
 * ASan/UBSan: every prefix of a shipped file, and files with wild counts, must parse). */
static uint8_t *slurp(const char *path, long *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)*len + 1);
    if (buf && fread(buf, 1, (size_t)*len, f) != (size_t)*len) { free(buf); buf = NULL; }
    fclose(f);
    return buf;
}

static void put32(uint8_t *p, int32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)((uint32_t)v >> (8 * i));
}

static void test_loaders(const char *gamedir) {
    char path[1024];
    long len;
    snprintf(path, sizeof path, "%s/System/Game/Parameter/Control.aid", gamedir);
    uint8_t *aid = slurp(path, &len);
    if (!aid) { printf("FAIL read %s\n", path); st_fail++; return; }
    sf_aid a;
    st_check("Control.aid parses whole", sf_aid_parse(&a, aid, len), 0);
    st_check("  not truncated", a.truncated, 0);
    int lists = a.nlists;
    sf_aid_free(&a);
    int ok = 1, cuts = 0, kept = 0;
    for (long n = 0; n < len; n += (n < 4096 ? 1 : 97)) { /* every prefix at the start, then a stride */
        int rc = sf_aid_parse(&a, aid, n);
        if (rc == 0 && a.truncated) { cuts++; kept += a.nlists > 0; }
        if (rc != 0 && n >= 16) ok = 0;
        sf_aid_free(&a);
    }
    st_check("every prefix from the header on parses", ok, 1);
    printf("     (%d truncated prefixes, %d of them kept at least one list)\n", cuts, kept);
    /* trailing bytes, a version other than 001, a bigger version, an event count of 40 */
    uint8_t *big = malloc((size_t)len + 64);
    memcpy(big, aid, (size_t)len);
    memset(big + len, 0xAB, 64);
    st_check("trailing bytes are ignored", sf_aid_parse(&a, big, len + 64) == 0 && a.nlists == lists && !a.truncated, 1);
    sf_aid_free(&a);
    memcpy(big + 12, "007", 3);
    st_check("a version number of 007 parses", sf_aid_parse(&a, big, len) == 0 && a.version == 7, 1);
    sf_aid_free(&a);
    put32(big + 20, 40); /* 40 events: those past 17 read nothing, so the file desynchronises */
    st_check("an event count of 40 parses without a fault", sf_aid_parse(&a, big, len), 0);
    sf_aid_free(&a);
    put32(big + 16, 2000000000); /* two billion lists */
    st_check("two billion lists parse without a fault", sf_aid_parse(&a, big, len), 0);
    st_check("  and keep what the file held", a.truncated && a.nlists > 0 && a.nlists < 100000, 1);
    sf_aid_free(&a);
    put32(big + 16, -5);
    st_check("a negative list count reads no list", sf_aid_parse(&a, big, len) == 0 && a.nlists == 0, 1);
    sf_aid_free(&a);
    memcpy(big, "NOT_AIDATA v", 12);
    st_check("a wrong header is refused", sf_aid_parse(&a, big, len), -1);
    free(big);
    free(aid);

    snprintf(path, sizeof path, "%s/Scenario/01020001/Scenario.Scs", gamedir);
    uint8_t *scs_buf = slurp(path, &len);
    if (!scs_buf) { printf("FAIL read %s\n", path); st_fail++; return; }
    sf_scs scs;
    st_check("Scenario.Scs parses whole", sf_scs_parse(&scs, scs_buf, len), (int)len);
    st_check("  not truncated", scs.truncated, 0);
    int nsent = scs.nsentences;
    sf_scs_free(&scs);
    ok = 1;
    cuts = 0;
    for (long n = 0; n < len; n += (n < 4096 ? 1 : 53)) {
        int rc = sf_scs_parse(&scs, scs_buf, n);
        if (rc >= 0 && scs.truncated) cuts++;
        if (rc < 0 && n >= 16) ok = 0;
        sf_scs_free(&scs);
    }
    st_check("every prefix from the header on parses", ok, 1);
    printf("     (%d truncated prefixes)\n", cuts);
    uint8_t *sb = malloc((size_t)len + 16);
    memcpy(sb, scs_buf, (size_t)len);
    memcpy(sb + 12, "123", 3);
    st_check("a version number other than 000 parses", sf_scs_parse(&scs, sb, len) == len && scs.nsentences == nsent, 1);
    sf_scs_free(&scs);
    put32(sb + 16, 2000000000); /* two billion TEMP flags */
    st_check("two billion flags parse without a fault", sf_scs_parse(&scs, sb, len) > 0 && scs.truncated, 1);
    sf_scs_free(&scs);
    memcpy(sb, "ScenaScriptX", 12);
    st_check("a wrong header is refused", sf_scs_parse(&scs, sb, len), -1);
    free(sb);
    free(scs_buf);
}

/* The operand reader answers -1 for a TEMP or NET id that was never declared, an ELIV of an
 * enemy the map lacks and a CPOSX/CPOSY of a missing character (0x4346b0). Does any shipped
 * script read one? The ids the host declares itself (SHOW/EXST/MEAN of every Mct character) count
 * as declared. */
static int declared(const sf_scs_flag *f, int n, int32_t id) {
    for (int i = 0; i < n; i++)
        if (f[i].id == id) return 1;
    return 0;
}

static int mct_has(const sf_mct *m, int32_t ch) {
    if (ch == 0) return 1;
    if (ch >= 14000000 && ch < 16000000) {
        for (int i = 0; i < m->nenemies; i++) if (m->enemies[i].id == ch - 14000000) return 1;
    } else if (ch >= 12000000 && ch < 14000000) {
        for (int i = 0; i < m->nnpcs; i++) if (m->npcs[i].id == ch - 12000000) return 1;
    } else if (ch >= 10000000 && ch < 12000000) {
        for (int i = 0; i < m->nobjs; i++) if (m->objs[i].id == ch - 10000000) return 1;
    }
    return 0;
}

static void survey_reads(const char *gamedir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/Scenario", gamedir);
    DIR *d = opendir(path);
    struct dirent *de;
    long operands = 0, temp_miss = 0, net_miss = 0, eliv_miss = 0, cpos_miss = 0;
    while (d && (de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        sf_scs scs;
        sf_mct mct;
        snprintf(path, sizeof path, "%s/Scenario/%s/Scenario.Scs", gamedir, de->d_name);
        if (sf_scs_load(&scs, path) != 0) continue;
        snprintf(path, sizeof path, "%s/Scenario/%s/Scenario.Mct", gamedir, de->d_name);
        if (sf_mct_load(&mct, path) != 0) { sf_scs_free(&scs); continue; }
        for (int s = 0; s < scs.nsentences; s++)
            for (int c = 0; c < scs.sentences[s].ncmds; c++) {
                const sf_scs_cmd *cmd = &scs.sentences[s].cmds[c];
                for (int k = 0; k < cmd->nops; k++) {
                    int32_t t = cmd->ops[k].type, v = cmd->ops[k].value;
                    if (cmd->opcode == SF_SCS_OP_IF && (k == 1 || k == 3)) continue; /* operator, body */
                    operands++;
                    if (t == 4 && !declared(scs.temp_flags, scs.ntemp_flags, v)) {
                        temp_miss++;
                        if (temp_miss < 4) printf("     %s TEMP%d undeclared\n", de->d_name, (int)v);
                    } else if (t == 5 && !declared(scs.net_flags, scs.nnet_flags, v) &&
                               !(v >= 100000000 && mct_has(&mct, v % 100000000)) &&
                               !mct_has(&mct, v)) {
                        net_miss++;
                        if (net_miss < 4) printf("     %s NET%d undeclared\n", de->d_name, (int)v);
                    } else if (t == 3 && !mct_has(&mct, 14000000 + v)) {
                        eliv_miss++;
                        if (eliv_miss < 4) printf("     %s ELIV%d: no such enemy\n", de->d_name, (int)v);
                    } else if ((t == 6 || t == 7) && !mct_has(&mct, v)) {
                        cpos_miss++;
                        if (cpos_miss < 4) printf("     %s CPOS %d: no such character\n", de->d_name, (int)v);
                    }
                }
            }
        sf_mct_free(&mct);
        sf_scs_free(&scs);
    }
    if (d) closedir(d);
    printf("     %ld operands: %ld undeclared TEMP, %ld undeclared NET, %ld ELIV without an enemy, %ld CPOS without a character\n",
           operands, temp_miss, net_miss, eliv_miss, cpos_miss);
}

int script_selftest(const char *gamedir) {
    st_fail = 0;
    test_first_block(gamedir);
    test_onjudge(gamedir);
    test_getrandam();
    test_missing_reads();
    test_chooser(gamedir);
    survey_slots(gamedir);
    check_limits(gamedir);
    test_loaders(gamedir);
    survey_reads(gamedir);
    printf("%s: %d failure(s)\n", st_fail ? "FAIL" : "ALL PASS", st_fail);
    return st_fail ? 1 : 0;
}
