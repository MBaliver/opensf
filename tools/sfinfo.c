/* sfinfo: print what a ShadowFlare data file holds.
 * Usage: sfinfo [-v] file...   (-v lists every frame / animation / object / audio / scenario / item / table / script)
 * Understands .Njp, .Sdw, .Caf, .Obl, .Voc, .Mct, .Scs, .Ibn, .Tbd, .Ssv, .aid,
 * .Gnd, .Map (the whole map is loaded), .Lst and SFlare.Cfg files. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aid.h"
#include "caf.h"
#include "fs.h"
#include "gnd.h"
#include "map.h"
#include "sfcfg.h"
#include "ibn.h"
#include "mct.h"
#include "obl.h"
#include "scs.h"
#include "ssv.h"
#include "ssv_write.h"
#include "tbd.h"
#include "upd.h"
#include "voc.h"

static int info_aid(const char *path, const uint8_t *data, long len, int verbose) {
    sf_aid a;
    if (sf_aid_parse(&a, data, len) != 0) return -1;
    int total = 0;
    for (int i = 0; i < a.nlists; i++)
        for (int e = 0; e < SF_AID_NEVENTS; e++) total += a.lists[i].count[e];
    printf("ok   %s aid v%d lists=%d events=%d entries=%d%s\n", path, a.version, a.nlists,
           SF_AID_NEVENTS, total, a.truncated ? "  TRUNCATED" : "");
    for (int i = 0; verbose && i < a.nlists; i++) {
        const sf_aid_list *l = &a.lists[i];
        printf("  list %d \"%s\" walk=%d\n", i, l->name, (int)l->walk_speed);
        for (int e = 0; e < SF_AID_NEVENTS; e++)
            for (int k = 0; k < l->count[e]; k++) {
                const sf_aid_entry *x = &l->entries[e][k];
                printf("    ev %d act %d par", e, (int)x->action);
                for (int j = 0; j < SF_AID_NPARAMS; j++) printf(" %d", (int)x->param[j]);
                printf(" cond");
                for (int j = 0; j < SF_AID_NCONDS; j++) printf(" %d", (int)x->cond[j]);
                printf("\n");
            }
    }
    sf_aid_free(&a);
    return 0;
}

static int info_upd(const char *path, const uint8_t *data, long len, int verbose) {
    sf_upd u;
    if (sf_upd_parse(&u, data, len)) return -1;
    int b1 = 0, b4 = 0, b8 = 0;
    for (int k = 0; k < u.nparts; k++) {
        if (u.parts[k].bpp == 1) b1++;
        else if (u.parts[k].bpp == 4) b4++;
        else b8++;
    }
    printf("ok   %s pattern kind=%d v%d parts=%d (1bpp %d, 4bpp %d, 8bpp %d) patterns=%d palettes=%d\n",
           path, u.kind, u.version, u.nparts, b1, b4, b8, u.npatterns, u.npalettes);
    for (int k = 0; verbose && k < u.npatterns; k++) {
        sf_pattern *p = &u.patterns[k];
        printf("  pat %d \"%s\" rect=(%d,%d,%d,%d) pal=%d n=%d\n", k, p->name ? p->name : "",
               p->rect[0], p->rect[1], p->rect[2], p->rect[3], p->palette, p->nentries);
        for (int e = 0; e < p->nentries; e++) {
            sf_entry *en = &p->entries[e];
            int part = en->part;
            printf("    a=%d part=%d (%dx%d %dbpp) at %d,%d  b=%d c=%d d=%d\n", en->a, part,
                   part >= 0 ? u.parts[part].w : 0, part >= 0 ? u.parts[part].h : 0,
                   part >= 0 ? u.parts[part].bpp : 0, en->x, en->y, en->b, en->c, en->d);
        }
    }
    sf_upd_free(&u);
    return 0;
}

static int info_caf(const char *path, const uint8_t *data, long len, int verbose) {
    sf_caf c;
    int used = sf_caf_parse(&c, data, len);
    if (used < 0) return -1;
    printf("ok   %s caf v%d anims=%d extra=(%d,%d)%s\n", path, c.version, c.nanims, c.extra[0],
           c.extra[1], used != len ? "  TRAILING BYTES" : "");
    for (int a = 0; verbose && a < c.nanims; a++) {
        printf("  anim %d status=%d\n", a, c.anims[a].status);
        for (int ch = 0; ch < SF_CAF_CHARTS; ch++) {
            sf_caf_chart *chart = &c.anims[a].charts[ch];
            printf("    chart %d frames=%d layers=%d\n", ch, chart->frames, chart->nlayers);
            for (int l = 0; l < chart->nlayers; l++) {
                sf_caf_layer *ly = &chart->layers[l];
                printf("      layer %d:", l);
                for (int k = 0; k < ly->ncells; k++) {
                    sf_caf_cell *cl = &ly->cells[k];
                    printf(" [s%d t%d o%d p%d]", cl->status, cl->trans, cl->object, cl->priority);
                }
                printf("\n");
            }
        }
    }
    sf_caf_free(&c);
    return 0;
}

static int info_obl(const char *path, const uint8_t *data, long len, int verbose) {
    sf_obl o;
    int used = sf_obl_parse(&o, data, len);
    if (used < 0) return -1;
    int trailing = used != len;
    printf("ok   %s obl v%d count=%d%s\n", path, o.version, o.count,
           trailing ? "  TRAILING BYTES" : "");
    for (int i = 0; verbose && i < o.count; i++) {
        const sf_obj *ob = &o.objs[i];
        printf("  obj %d pos=(%d,%d) slot=%d pat=%d pal=%d trans=%d flags=0x%04x h=%d tint=(%d,%d,%d) rect=(%d,%d,%d,%d)\n",
               i, ob->x, ob->y, ob->slot, ob->pattern, ob->palette, ob->trans,
               ob->flags, ob->height, ob->tint[0], ob->tint[1], ob->tint[2],
               ob->rect[0], ob->rect[1], ob->rect[2], ob->rect[3]);
    }
    sf_obl_free(&o);
    return trailing ? -1 : 0;
}

static int info_voc(const char *path, const uint8_t *data, long len, int verbose) {
    sf_voc v;
    int used = sf_voc_parse(&v, data, len);
    if (used < 0) return -1;
    int trailing = used != len;
    printf("ok   %s voc v%d clips=%d extra=%d%s\n", path, v.version, v.count, v.extra,
           trailing ? "  TRAILING BYTES" : "");
    for (int i = 0; verbose && i < v.count; i++) {
        const sf_voc_clip *c = &v.clips[i];
        printf("  clip %d \"%s\" %u bytes (%u Hz, %u ch, %u-bit)\n",
               i, c->name, c->size, c->sample_rate, c->channels, c->bits);
    }
    sf_voc_free(&v);
    return trailing ? -1 : 0;
}

static int info_mct(const char *path, const uint8_t *data, long len, int verbose) {
    sf_mct m;
    int used = sf_mct_parse(&m, data, len);
    if (used < 0) return -1;
    int trailing = used != len;
    printf("ok   %s mct map=%s bgm=%d objs=%d npcs=%d enemies=%d items=%d spawns=%d area=\"%s\"%s\n",
           path, m.map_name, m.bgm_id, m.nobjs, m.nnpcs, m.nenemies, m.nitems, m.nspawns,
           m.area_name, trailing ? "  TRAILING BYTES" : "");
    if (verbose) {
        for (int i = 0; i < m.nspawns; i++)
            printf("  spawn %d id=%d pos=(%d,%d) dir=%d\n",
                   i, m.spawns[i].id, m.spawns[i].x, m.spawns[i].y, m.spawns[i].dir);
        for (int i = 0; i < m.nnpcs; i++)
            printf("  npc %d id=%d char=%d \"%s\" pos=(%d,%d) dir=%d\n",
                   i, m.npcs[i].id, m.npcs[i].char_id, m.npcs[i].name,
                   m.npcs[i].x, m.npcs[i].y, m.npcs[i].dir);
        for (int i = 0; i < m.nobjs; i++)
            printf("  obj %d id=%d model=%d \"%s\" pos=(%d,%d) rect=(%d,%d,%d,%d) "
                   "show=%d mean=%d exst=%d %s=%d raw=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                   i, m.objs[i].id, m.objs[i].model_id, m.objs[i].name,
                   m.objs[i].x, m.objs[i].y, m.objs[i].rect[0], m.objs[i].rect[1],
                   m.objs[i].rect[2], m.objs[i].rect[3], m.objs[i].visible, m.objs[i].meaning,
                   m.objs[i].solid, m.objs[i].use_pattern ? "pattern" : "anim",
                   m.objs[i].use_pattern ? m.objs[i].pattern_id : m.objs[i].anim_id,
                   m.objs[i].raw[0], m.objs[i].raw[1], m.objs[i].raw[2], m.objs[i].raw[3],
                   m.objs[i].raw[4], m.objs[i].raw[5], m.objs[i].raw[6], m.objs[i].raw[7],
                   m.objs[i].raw[8], m.objs[i].raw[9], m.objs[i].raw[10]);
        for (int i = 0; i < m.nenemies; i++)
            printf("  enemy %d id=%d char=%d \"%s\" pos=(%d,%d) dir=%d\n",
                   i, m.enemies[i].id, m.enemies[i].char_id, m.enemies[i].name,
                   m.enemies[i].x, m.enemies[i].y, m.enemies[i].dir);
        for (int i = 0; i < m.nitems; i++)
            printf("  item %d id=%d %d:%d gold=%d..%d pos=(%d,%d) show=%d mean=%d exst=%d\n",
                   i, m.items[i].id, m.items[i].kind, m.items[i].item, m.items[i].gold_min,
                   m.items[i].gold_max, m.items[i].x, m.items[i].y, m.items[i].show, m.items[i].mean, m.items[i].exst);
    }
    sf_mct_free(&m);
    return trailing ? -1 : 0;
}

static int info_ibn(const char *path, const uint8_t *data, long len, int verbose) {
    sf_ibn ibn;
    int used = sf_ibn_parse(&ibn, data, len);
    if (used < 0) return -1;
    int trailing = used != len;
    printf("ok   %s ibn items=%d (wep=%d arm=%d acc=%d con=%d misc=%d)%s\n",
           path, ibn.count, ibn.cat_count[0], ibn.cat_count[1], ibn.cat_count[2],
           ibn.cat_count[3], ibn.cat_count[4], trailing ? "  TRAILING BYTES" : "");
    for (int i = 0; verbose && i < ibn.count; i++) {
        const sf_item *it = &ibn.items[i];
        printf("  item %d cat=%d sub=%d id=%d lvl=%d atk=%d def=%d val=%d price=%d layer=%d \"%s\" (%s)\n",
               i, it->cat, it->subtype, it->id, it->level, it->attack, it->defense,
               it->effect_value, it->price, it->equip_layer,
               it->name ? it->name : "", it->base_name ? it->base_name : "");
        if (it->cat == SF_ITEM_WEAPON)
            printf("    hit_fx=%d bolt kind=%d pattern=%d range=%d arg=%d pierce=%d two_handed=%d\n",
                   it->hit_fx, it->bolt_kind, it->bolt_pattern, it->bolt_range, it->bolt_arg,
                   it->bolt_pierce, it->two_handed);
    }
    sf_ibn_free(&ibn);
    return trailing ? -1 : 0;
}

static int info_tbd(const char *path, const uint8_t *data, long len, int verbose) {
    sf_tbd tbd;
    int used = sf_tbd_parse(&tbd, data, len);
    if (used < 0) return -1;
    int trailing = used != len;
    printf("ok   %s tbd tables=%d%s\n", path, tbd.count, trailing ? "  TRAILING BYTES" : "");
    for (int i = 0; verbose && i < tbd.count; i++) {
        const sf_tbd_table *t = &tbd.tables[i];
        const char *s0 = NULL;
        int cells = t->rows * t->cols;
        for (int c = 0; c < cells && !s0; c++)
            if (t->strings[c] && t->strings[c][0]) s0 = t->strings[c];
        printf("  table %3d %dx%d v0=%d%s%s%s\n",
               t->table_no, t->rows, t->cols,
               cells > 0 ? t->values[0] : 0,
               s0 ? " \"" : "", s0 ? s0 : "", s0 ? "\"" : "");
    }
    sf_tbd_free(&tbd);
    return trailing ? -1 : 0;
}

static void print_scs_operand(const sf_scs_op *o) {
    printf(" %s%d", sf_scs_operand_name(o->type), o->value);
}

/* Prints a sentence the way the script source reads, IF bodies indented. */
static void print_scs_sentence(const sf_scs *scs, int32_t sent, int indent, int depth) {
    if (sent < 0 || sent >= scs->nsentences || depth > 64) return;
    const sf_scs_sent *s = &scs->sentences[sent];
    for (int c = 0; c < s->ncmds; c++) {
        const sf_scs_cmd *cmd = &s->cmds[c];
        printf("%*s", indent, "");
        if (cmd->opcode == SF_SCS_OP_IF && cmd->nops >= 4) {
            static const char *const cmp[4] = { "=", "!", ">", "<" };
            int32_t k = cmd->ops[1].value;
            printf("IF");
            print_scs_operand(&cmd->ops[0]);
            printf(" %s", k >= 0 && k < 4 ? cmp[k] : "?");
            print_scs_operand(&cmd->ops[2]);
            printf("\n");
            print_scs_sentence(scs, cmd->ops[3].value, indent + 2, depth + 1);
            printf("%*sEND\n", indent, "");
            continue;
        }
        const char *name = sf_scs_opcode_name(cmd->opcode);
        if (name) printf("%s", name);
        else printf("OP%d", cmd->opcode);
        for (int k = 0; k < cmd->nops; k++) print_scs_operand(&cmd->ops[k]);
        printf("\n");
    }
}

static int info_scs(const char *path, const uint8_t *data, long len, int verbose) {
    sf_scs scs;
    int used = sf_scs_parse(&scs, data, len);
    if (used < 0) return -1;
    int trailing = used != len;
    printf("ok   %s scs temp=%d net=%d strings=%d status=%d sentences=%d%s\n",
           path, scs.ntemp_flags, scs.nnet_flags, scs.nstrings, scs.nstatus,
           scs.nsentences, scs.truncated ? "  TRUNCATED" : trailing ? "  TRAILING BYTES" : "");
    if (verbose) {
        static const char *const stname[9] = {
            "CHECK", "TALKEND", "RECVNETFLAG", "ONJUDGE", "ENEMYDEAD", "EXECFUNCTION",
            "ROUTIN", "ENTRYSCENARIO", "ENDCARDGAME",
        };
        for (int i = 0; i < scs.ntemp_flags; i++)
            if (scs.temp_flags[i].init_val)
                printf("  TEMP%d = %d\n", scs.temp_flags[i].id, scs.temp_flags[i].init_val);
        for (int i = 0; i < scs.nnet_flags; i++)
            if (scs.net_flags[i].init_val)
                printf("  NET%d = %d\n", scs.net_flags[i].id, scs.net_flags[i].init_val);
        for (int i = 0; i < scs.nstrings; i++) {
            const char *txt = scs.strings[i].text ? scs.strings[i].text : "";
            char prev[64];
            int k = 0;
            while (txt[k] && k < 60) {
                prev[k] = (txt[k] == '\n' || txt[k] == '\r') ? ' ' : txt[k];
                k++;
            }
            prev[k] = 0;
            printf("  MSG%d \"%s%s\"\n", scs.strings[i].id, prev, txt[k] ? "..." : "");
        }
        for (int i = 0; i < scs.nstatus; i++) {
            const sf_scs_status *st = &scs.status[i];
            if (st->type >= 0 && st->type < 9)
                printf("  [%s%s", stname[st->type], st->param ? "NET" : "");
            else
                printf("  [TYPE%d", st->type);
            if (st->target != -1) printf(" %d", st->target);
            printf("]\n");
            print_scs_sentence(&scs, st->sentence, 4, 0);
        }
    }
    sf_scs_free(&scs);
    return trailing ? -1 : 0;
}

static void print_ssv_item(const char *where, int idx, const sf_ssv_item *it) {
    printf("  %s %d cat=%d id=%d ident=%d", where, idx, it->cat, it->id, it->identified);
    if (it->gx >= 0 || it->gy >= 0) printf(" cell=(%d,%d)", it->gx, it->gy);
    printf(" data=%d\n", it->data_len);
}

static int info_ssv(const char *path, const uint8_t *data, long len, int verbose) {
    sf_ssv sv;
    int used = sf_ssv_parse(&sv, data, len);
    if (used < 0) return -1;
    int trailing = used != len;
    int nequip = 0;
    for (int i = 0; i < SF_SSV_NEQUIP; i++) nequip += sv.has_equip[i];
    /* Writing back what was read must give the same plain body. */
    uint8_t *orig = NULL, *again = NULL;
    long orig_len = 0, again_len = 0;
    int same = sf_ssv_decode_body(data, len, &orig, &orig_len, NULL) == 0 &&
               sf_ssv_body(&sv, &again, &again_len) == 0 && orig_len == again_len &&
               memcmp(orig, again, (size_t)orig_len) == 0;
    free(orig);
    free(again);
    printf("ok   %s ssv name=\"%s\" level=%d hp=%d mp=%d prof=%d/L%d scenario=%08d:%d "
           "equip=%d bag=%d belt=%d gold=%d%s%s%s\n",
           path, sv.name, sv.stats[SF_SSV_LEVEL], sv.stats[SF_SSV_HP_MAX],
           sv.stats[SF_SSV_MP_MAX], sv.stats[SF_SSV_PROFESSION], sv.stats[SF_SSV_PROF_LEVEL],
           sv.scenario_id, sv.spawn_id, nequip, sv.lists[0].count, sv.lists[1].count,
           sf_ssv_gold(&sv), sv.header_matches ? "" : "  HEADER COPY DIFFERS",
           trailing ? "  TRAILING BYTES" : "", same ? "" : "  REWRITE DIFFERS");
    if (verbose) {
        printf("  stats");
        for (int i = 0; i < SF_SSV_NSTATS; i++) printf(" %d", sv.stats[i]);
        printf("\n");
        for (int i = 0; i < SF_SSV_NEQUIP; i++)
            if (sv.has_equip[i]) print_ssv_item("equip", i, &sv.equip[i]);
        static const char *const lname[3] = { "bag", "belt", "list2" };
        for (int l = 0; l < 3; l++)
            for (int i = 0; i < sv.lists[l].count; i++)
                print_ssv_item(lname[l], i, &sv.lists[l].items[i]);
        for (int v = 0; v < 3; v++) {
            int nz = 0;
            for (int i = 0; i < sv.nvars[v]; i++) nz += sv.vars[v][i] != 0;
            printf("  vars%d n=%d nonzero=%d\n", v, sv.nvars[v], nz);
        }
        for (int i = 0; i < sv.nspells; i++)
            if (sv.spells[0][i] || sv.spells[2][i])
                printf("  spell %d = %d %d %d\n", i, sv.spells[0][i], sv.spells[1][i],
                       sv.spells[2][i]);
        printf("  quick");
        for (int i = 0; i < SF_SSV_NQUICK; i++) printf(" %d", sv.quick[i]);
        printf("\n");
        for (int i = 0; i < sv.nprofs; i++)
            printf("  profession %d level=%d exp=%d\n", i, sv.prof_level[i], sv.prof_exp[i]);
        printf("  mines=%d run=%d weapon_set=%d locks=%d %d %d %d\n", sv.mines, sv.run,
               sv.weapon_set, sv.set_lock[0], sv.set_lock[1], sv.set_lock[2], sv.set_lock[3]);
        for (int i = 0; i < sv.nstores; i++)
            printf("  store %d val=%d items=%d\n", i, sv.store_vals[i], sv.stores[i].count);
        for (int i = 0; i < SF_SSV_NSTORE_EXTRA; i++)
            printf("  extra %d items=%d\n", i, sv.extra[i].count);
    }
    sf_ssv_free(&sv);
    return trailing || !same ? -1 : 0;
}

static int ends_with(const char *s, const char *tail) {
    size_t n = strlen(s), m = strlen(tail);
    if (n < m) return 0;
    for (size_t i = 0; i < m; i++) {
        char a = s[n - m + i], b = tail[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

static int info_gnd(const char *path, const uint8_t *data, long len) {
    sf_gnd g;
    if (sf_gnd_parse(&g, data, len) < 0) return -1;
    printf("ok   %s gnd %dx%d chips of %dx%d\n", path, g.w, g.h, g.chip_w, g.chip_h);
    sf_gnd_free(&g);
    return 0;
}

/* Map/<name>.Map: loads the whole map (patterns, objects, ground) the way
 * the game does, from the folder above Map/. */
static int info_map(const char *path) {
    char root[4096], name[256];
    const char *slash = strrchr(path, '/');
    if (!slash || (size_t)(slash - path) >= sizeof root) return -1;
    memcpy(root, path, (size_t)(slash - path));
    root[slash - path] = 0; /* .../Map */
    char *up = strrchr(root, '/');
    if (up) *up = 0; else strcpy(root, ".");
    snprintf(name, sizeof name, "%s", slash + 1);
    char *dot = strrchr(name, '.');
    if (dot) *dot = 0;
    sf_map m;
    if (sf_map_load(&m, root, name) || !m.has_gnd) return -1;
    int missing = 0;
    for (int i = 0; i < m.nslots; i++)
        if (m.slot_names[i] && !m.slots[i]) missing++;
    printf("ok   %s map %d pattern slots (%d missing), %d objects\n", path, m.nslots, missing,
           m.has_obl ? m.obl.count : 0);
    sf_map_free(&m);
    return 0;
}

static int info_lst(const char *path, const uint8_t *data, long len) {
    int lines = 0;
    for (long i = 0; i < len; i++) lines += data[i] == '\n';
    if (len > 0 && data[len - 1] != '\n') lines++;
    printf("ok   %s lst %d pattern slots\n", path, lines);
    return 0;
}

static int info_sfcfg(const char *path, const uint8_t *data, long len) {
    sf_sfcfg c;
    if (sf_sfcfg_parse(&c, data, len)) return -1;
    printf("ok   %s settings windowed=%d shadows=%d fade=%d range=%d priority=%d%d%d%d%d "
           "sfx=%d bgm=%d\n", path, c.windowed, c.shadow_trans, c.fade_occluders, c.click_range,
           c.click_priority[0], c.click_priority[1], c.click_priority[2], c.click_priority[3],
           c.click_priority[4], c.sfx_volume, c.bgm_volume);
    return 0;
}

int main(int argc, char **argv) {
    int verbose = 0, bad = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) { verbose = 1; continue; }
        long len;
        uint8_t *data = sf_read_file(argv[i], &len);
        int rc = -1;
        if (data && ends_with(argv[i], "sflare.cfg")) {
            rc = info_sfcfg(argv[i], data, len);
        } else if (data && ends_with(argv[i], ".lst")) {
            rc = info_lst(argv[i], data, len);
        } else if (data && len >= 16) {
            if (!memcmp(data, "RPGSCRN_GNDv", 12)) rc = info_gnd(argv[i], data, len);
            else if (!memcmp(data, "MAPED_FILE v", 12)) rc = info_map(argv[i]);
            else if (!memcmp(data, "CHRAnimation", 12)) rc = info_caf(argv[i], data, len, verbose);
            else if (!memcmp(data, "RPGSCRN_OBJv", 12)) rc = info_obl(argv[i], data, len, verbose);
            else if (!memcmp(data, "VoiceData  V", 12)) rc = info_voc(argv[i], data, len, verbose);
            else if (!memcmp(data, "MCED DATA v", 11)) rc = info_mct(argv[i], data, len, verbose);
            else if (!memcmp(data, "ScenaScriptV000", 15)) rc = info_scs(argv[i], data, len, verbose);
            else if (!memcmp(data, "ShadowFlare0005", 15)) rc = info_ssv(argv[i], data, len, verbose);
            else if (!memcmp(data, "SFItemDataV0000", 15)) rc = info_ibn(argv[i], data, len, verbose);
            else if (!memcmp(data, "TABLE DATA V000", 15)) rc = info_tbd(argv[i], data, len, verbose);
            else if (!memcmp(data, "RKC_AIDATA v", 12)) rc = info_aid(argv[i], data, len, verbose);
            else rc = info_upd(argv[i], data, len, verbose);
        }
        if (rc) { printf("FAIL %s\n", argv[i]); bad++; }
        free(data);
    }
    return bad ? 1 : 0;
}
