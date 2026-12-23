/* Builds a test save for the difftest scenarios from a seed save (kept: items, flags, scenario).
 *   mksave SEED.Ssv OUT.Ssv TABLE.Tbd CLASS LEVEL [options]
 * CLASS: 5 Hunter, 6 Warrior, 9 Magician, 16 Novice (levels 5.. are played in CLASS, the first four as Novice,
 * as the game does). Options:
 *   sex=N          1 male (default), 0 female
 *   weapon=ID      weapon id (Item.Ibn category 0) put in the weapon slot, the seed's instance data is kept
 *   noshield=1     drop the shield (a bowgun / two-hander wearer)
 *   spell=S:L,...  spell S learned (flag 3) at level L; all others forgotten
 *   quick=a,b,..   the eight quick slots (-1 empty)
 *   scen=ID:SPAWN  resume in scenario ID (decimal, 1 = 00000001) at that spawn
 *   hp=N           the current HP the save resumes with
 *   expleft=N      N experience points short of the next level (the first kill levels up)
 *   then=CLASS:N   N more levels as another class (a class change)
 *   exp=near       experience one point short of the next level (the next kill levels up)
 *   dur=N          the weapon's durability (instance word 47), e.g. 2 to break it in two hits
 *   scenario=ID:SPAWN  where the game resumes (e.g. 1:0 = 00000001, the road with enemies)
 *   gold=N         the bag's gold pile holds N <= 10000 (one pile; added at the first free cell, row by row, if there is none)
 *   fillbag=ID     every free cell of the 9x4 bag gets a consumable ID (category 3, 1x1); sizes from Item.Ibn
 *                  beside TABLE.Tbd; fillbag runs after gold=
 *   save=N:V       the scripts' SAVEn = V (e.g. save=102:1: Coloch dyes in 01000000)
 *   quest=N:V      the scripts' QUESTn = V (0 not started, 1 taken, 2 done; e.g. quest=10:2 with save=11:1: the finale)
 *   warps=N        the first N places of the warp list are known
 * Loader probes (records the game itself never writes; docs/formats.md "What the loader accepts"):
 *   consdata=N     the bag's first consumable record gets N data bytes (1, 2, .., N) instead of 0
 *   additem=CAT:ID:X:Y  one more bag record at cell X,Y, free or not (repeatable; misc/gold get a 4-byte 0)
 *   goldraw=N      gold= without the 10000 check (one pile of N)
 * Not game data; writes only OUT. Build: cc -O1 -Isrc/core -o mksave tools/difftest/mksave.c build/libsfcore.a -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pstat.h"
#include "ibn.h"
#include "ssv.h"
#include "ssv_write.h"
#include "tbd.h"

/* Marks the bag cells the items cover (Item.Ibn sizes); 1x1 when the item is not found. */
static void bag_cells(const sf_ssv *s, const sf_ibn *ibn, int used[4][9]) {
    memset(used, 0, sizeof(int[4][9]));
    for (int i = 0; i < s->lists[0].count; i++) {
        const sf_ssv_item *it = &s->lists[0].items[i];
        const sf_item *d = sf_ibn_find(ibn, (sf_item_cat)it->cat, it->id);
        int w = d ? d->inv_w : 1, h = d ? d->inv_h : 1;
        for (int y = it->gy; y < it->gy + h && y < 4; y++)
            for (int x = it->gx; x < it->gx + w && x < 9; x++)
                if (x >= 0 && y >= 0) used[y][x] = 1;
    }
}

static sf_ssv_item *bag_add(sf_ssv *s, int cat, int id, int x, int y) {
    sf_ssv_list *l = &s->lists[0];
    l->items = realloc(l->items, (size_t)(l->count + 1) * sizeof *l->items);
    if (!l->items) { fprintf(stderr, "out of memory\n"); exit(1); }
    sf_ssv_item *it = &l->items[l->count++];
    memset(it, 0, sizeof *it);
    it->cat = cat; it->id = id; it->identified = 1; it->gx = x; it->gy = y;
    return it;
}

static void level_to(sf_pstat *p, const sf_tbd *tbd, int cls, int target) {
    while (p->stats[SF_PS_LEVEL] < target) {
        p->stats[SF_PS_CLASS] = p->stats[SF_PS_LEVEL] < 4 ? SF_CLASS_NOVICE : cls;
        sf_pstat_level_up(p, tbd, NULL);
    }
    p->stats[SF_PS_CLASS] = cls;
}

int main(int argc, char **argv) {
    if (argc < 6) { fprintf(stderr, "usage: mksave SEED OUT TBD CLASS LEVEL [opt...]\n"); return 2; }
    sf_ssv s;
    sf_tbd tbd;
    if (sf_ssv_load(&s, argv[1]) || sf_tbd_load(&tbd, argv[3])) { fprintf(stderr, "load failed\n"); return 1; }
    int cls = atoi(argv[4]), level = atoi(argv[5]), sex = 1, thencls = 0, thenn = 0, scen = -1, spawn = 0, expnear = 0;
    long expleft = -1, hpset = -1, consdata = -1; int goldraw = 0; long weapon = -1, gold = -1, fill = -1; int noshield = 0, nspell = -1, dur = -1; int sp[22][2]; int quick[8]; int haveq = 0;
    for (int i = 6; i < argc; i++) {
        if (!strncmp(argv[i], "sex=", 4)) sex = atoi(argv[i] + 4);
        else if (!strncmp(argv[i], "scen=", 5)) sscanf(argv[i] + 5, "%d:%d", &scen, &spawn);
        else if (!strncmp(argv[i], "hp=", 3)) hpset = atol(argv[i] + 3);
        else if (!strncmp(argv[i], "expleft=", 8)) expleft = atol(argv[i] + 8);
        else if (!strncmp(argv[i], "weapon=", 7)) weapon = atol(argv[i] + 7);
        else if (!strncmp(argv[i], "dur=", 4)) dur = atoi(argv[i] + 4);
        else if (!strncmp(argv[i], "exp=", 4)) expnear = !strcmp(argv[i] + 4, "near");
        else if (!strncmp(argv[i], "scenario=", 9)) sscanf(argv[i] + 9, "%d:%d", &scen, &spawn);
        else if (!strncmp(argv[i], "gold=", 5)) gold = atol(argv[i] + 5);
        else if (!strncmp(argv[i], "goldraw=", 8)) { gold = atol(argv[i] + 8); goldraw = 1; }
        else if (!strncmp(argv[i], "consdata=", 9)) consdata = atol(argv[i] + 9);
        else if (!strncmp(argv[i], "additem=", 8)) {
            int c = 0, id = 0, x = 0, y = 0;
            if (sscanf(argv[i] + 8, "%d:%d:%d:%d", &c, &id, &x, &y) != 4) { fprintf(stderr, "bad %s\n", argv[i]); return 2; }
            sf_ssv_item *it = bag_add(&s, c, id, x, y);
            if (c == 4) { it->data_len = 4; it->data = calloc(1, 4); }
        }
        else if (!strncmp(argv[i], "save=", 5) || !strncmp(argv[i], "quest=", 6)) {
            int n = -1, v = 0, k = argv[i][0] == 's' ? 2 : 0;
            if (sscanf(strchr(argv[i], '=') + 1, "%d:%d", &n, &v) != 2 || n < 0 || n >= s.nvars[k]) { fprintf(stderr, "bad %s\n", argv[i]); return 2; }
            s.vars[k][n] = v;
        }
        else if (!strncmp(argv[i], "warps=", 6)) {
            for (int n = 0; n < s.nvars[1] && n < atoi(argv[i] + 6); n++) s.vars[1][n] = 1;
        }
        else if (!strncmp(argv[i], "fillbag=", 8)) fill = atol(argv[i] + 8);
        else if (!strncmp(argv[i], "noshield=", 9)) noshield = atoi(argv[i] + 9);
        else if (!strncmp(argv[i], "then=", 5)) sscanf(argv[i] + 5, "%d:%d", &thencls, &thenn);
        else if (!strncmp(argv[i], "quick=", 6)) {
            char *c = argv[i] + 6; haveq = 1;
            for (int k = 0; k < 8; k++) { quick[k] = (int)strtol(c, &c, 10); if (*c == ',') c++; }
        } else if (!strncmp(argv[i], "spell=", 6)) {
            char *c = argv[i] + 6; nspell = 0;
            while (*c && nspell < 22) { sp[nspell][0] = (int)strtol(c, &c, 10); if (*c == ':') c++; sp[nspell][1] = (int)strtol(c, &c, 10); if (*c == ',') c++; nspell++; }
        }
    }
    sf_pstat p;
    memset(&p, 0, sizeof p);
    if (sf_pstat_new(&p, &tbd, sex)) { fprintf(stderr, "pstat_new\n"); return 1; }
    level_to(&p, &tbd, cls, level);
    if (thenn) level_to(&p, &tbd, thencls, level + thenn);
    if (expleft >= 0) p.stats[SF_PS_EXP] = sf_pstat_exp_needed(&tbd, (int)p.stats[SF_PS_LEVEL]) - (int32_t)expleft; /* the next kill levels up */
    if (hpset >= 0) p.stats[SF_PS_HP] = (int32_t)hpset; /* the current HP the save resumes with */
    memcpy(s.stats, p.stats, sizeof s.stats);
    s.stats[SF_PS_SEX] = sex;
    if (expnear) s.stats[SF_PS_EXP] = sf_pstat_exp_needed(&tbd, (int)s.stats[SF_PS_LEVEL]) - 1;
    if (nspell >= 0) {
        for (int i = 0; i < 22; i++) s.spells[0][i] = s.spells[1][i] = s.spells[2][i] = 0;
        for (int i = 0; i < nspell; i++) { s.spells[0][sp[i][0]] = 3; s.spells[1][sp[i][0]] = sp[i][1]; }
    } else {
        for (int i = 0; i < 22; i++) { s.spells[0][i] = p.spell_flags[i]; s.spells[1][i] = p.spell_level[i]; s.spells[2][i] = p.spell_exp[i]; }
    }
    if (haveq) for (int k = 0; k < 8; k++) s.quick[k] = quick[k];
    if (scen >= 0) { s.scenario_id = scen; s.spawn_id = spawn; }
    if (weapon >= 0) s.equip[0].id = (int32_t)weapon;
    if (dur >= 0 && s.equip[0].data_len >= 192) ((int32_t *)s.equip[0].data)[47] = dur;
    if (noshield && s.has_equip[3]) { s.has_equip[3] = 0; free(s.equip[3].data); memset(&s.equip[3], 0, sizeof s.equip[3]); }
    if (gold >= 0 || fill >= 0) {
        char ibnpath[1024];
        const char *slash = strrchr(argv[3], '/');
        snprintf(ibnpath, sizeof ibnpath, "%.*sItem.Ibn", slash ? (int)(slash - argv[3] + 1) : 0, argv[3]);
        sf_ibn ibn;
        if (sf_ibn_load(&ibn, ibnpath)) { fprintf(stderr, "load %s failed\n", ibnpath); return 1; }
        int used[4][9];
        if (gold >= 0) {
            sf_ssv_item *g = NULL;
            for (int i = 0; i < s.lists[0].count && !g; i++)
                if (s.lists[0].items[i].cat == 4 && s.lists[0].items[i].id == 0 && s.lists[0].items[i].data_len == 4) g = &s.lists[0].items[i];
            bag_cells(&s, &ibn, used);
            for (int k = 0; k < 36 && !g; k++)
                if (!used[k / 9][k % 9]) { g = bag_add(&s, 4, 0, k % 9, k / 9); g->data_len = 4; g->data = calloc(1, 4); }
            if (!g || (gold > 10000 && !goldraw)) { fprintf(stderr, "gold: bag full or N > 10000 (one pile)\n"); return 1; }
            for (int b = 0; b < 4; b++) g->data[b] = (uint8_t)((unsigned long)gold >> (8 * b));
        }
        if (fill >= 0) {
            bag_cells(&s, &ibn, used);
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 9; x++)
                    if (!used[y][x]) bag_add(&s, 3, (int)fill, x, y);
        }
        sf_ibn_free(&ibn);
    }
    for (int i = 0; consdata >= 0 && i < s.lists[0].count; i++) {
        sf_ssv_item *it = &s.lists[0].items[i];
        if (it->cat != 3) continue;
        free(it->data);
        it->data_len = (int32_t)consdata; it->data = malloc((size_t)consdata + 1);
        for (long b = 0; b < consdata; b++) it->data[b] = (uint8_t)(b + 1);
        break;
    }
    if (sf_ssv_save(&s, argv[2])) { fprintf(stderr, "save failed\n"); return 1; }
    return 0;
}
