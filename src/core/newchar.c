#include "newchar.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "econ.h"
#include "fs.h"
#include "pstat.h"
#include "ssv_write.h"

static int lcg_rand(void *user) {
    uint32_t *s = user;
    *s = *s * 1664525u + 1013904223u;
    return (int)((*s >> 16) & 0x7FFFu);
}

static int add_list_item(sf_ssv_list *list, int cap, const sf_pstat_start_item *si) {
    if (list->count >= cap) return -1;
    sf_ssv_item *it = &list->items[list->count];
    memset(it, 0, sizeof *it);
    it->cat = si->cat;
    it->id = si->id;
    it->identified = 1;
    it->gx = si->gx;
    it->gy = si->gy;
    it->data_len = 0;
    it->data = NULL;
    list->count++;
    return 0;
}

static int init_starter_equip(sf_ssv *out, int slot, int32_t cat, int32_t id,
                              const sf_ibn *ibn) {
    if (slot < 0 || slot >= SF_SSV_NEQUIP) return -1;

    const sf_item *rec = ibn ? sf_ibn_find(ibn, (sf_item_cat)cat, id) : NULL;
    sf_econ_kind kind = {
        cat,
        id,
        rec ? rec->rarity : 0,
        rec ? rec->price : 500,
        rec ? rec->price_fixed : 0,
        rec ? rec->durability : 100,
    };

    sf_econ_state st;
    if (rec) {
        uint32_t seed = 0x13572468u;
        sf_econ_state_roll(&st, &kind, rec->attr, rec->elem, lcg_rand, &seed);
        st.attr[SF_ECON_ATTR_FLAG] = rec->attr[SF_ECON_ATTR_FLAG][0];
    } else {
        sf_econ_state_init(&st, &kind);
    }
    st.identified = 1;

    int len = sf_econ_state_size(cat);
    if (len <= 0) return -1;
    uint8_t *buf = calloc(1, (size_t)len);
    if (!buf) return -1;
    if (sf_econ_state_encode(&st, cat, buf, len) != len) {
        free(buf);
        return -1;
    }

    sf_ssv_item *dst = &out->equip[slot];
    memset(dst, 0, sizeof *dst);
    dst->cat = cat;
    dst->id = id;
    dst->identified = st.identified;
    dst->gx = -1;
    dst->gy = -1;
    dst->data_len = len;
    dst->data = buf;
    out->has_equip[slot] = 1;
    return 0;
}

int sf_newchar_build(sf_ssv *out, const char *name, int sex,
                     const sf_tbd *tbd, const sf_ibn *ibn) {
    if (!out || !name || !name[0] || !tbd) return -1;
    sex = sex ? 1 : 0;

    sf_pstat ps;
    if (sf_pstat_new(&ps, tbd, sex) != 0) return -1;

    char safe_name[SF_SSV_NAME_LEN + 1];
    snprintf(safe_name, sizeof safe_name, "%.*s", SF_SSV_NAME_LEN, name);
    if (sf_ssv_new(out, safe_name) != 0) return -1;

    memcpy(out->stats, ps.stats, sizeof out->stats);
    for (int i = 0; i < out->nspells && i < SF_PSTAT_NSPELLS; i++) {
        out->spells[0][i] = ps.spell_flags[i];
        out->spells[1][i] = ps.spell_level[i];
        out->spells[2][i] = ps.spell_exp[i];
    }
    for (int i = 0; i < SF_SSV_NQUICK && i < SF_PSTAT_NQUICK; i++)
        out->quick[i] = ps.quick[i];
    for (int i = 0; i < out->nprofs && i < SF_PSTAT_NCOMPANIONS; i++) {
        out->prof_level[i] = ps.comp_level[i];
        out->prof_exp[i] = ps.comp_exp[i];
    }

    if (out->nvars[1] > 0 && out->vars[1])
        out->vars[1][0] = 1; /* WARP0 is always enabled on a new character */
    if (out->nstores >= 2 && out->store_vals) {
        out->store_vals[0] = 1; /* EXSTRG0 */
        out->store_vals[1] = 1; /* EXSTRG1 */
    }

    out->mines = ps.mines;
    out->run = 0;
    out->scenario_id = 0;
    out->spawn_id = 0;
    out->weapon_set = 0;
    memset(out->set_lock, 0, sizeof out->set_lock);

    const sf_pstat_start_item *kit = NULL;
    int nkit = sf_pstat_start_items(&kit);
    int cap0 = 0, cap1 = 0;
    for (int i = 0; i < nkit; i++) {
        if (kit[i].list == 1) cap0++;
        else if (kit[i].list == 2) cap1++;
    }
    if (cap0 > 0) {
        out->lists[0].items = calloc((size_t)cap0, sizeof *out->lists[0].items);
        if (!out->lists[0].items) { sf_ssv_free(out); return -1; }
    }
    if (cap1 > 0) {
        out->lists[1].items = calloc((size_t)cap1, sizeof *out->lists[1].items);
        if (!out->lists[1].items) { sf_ssv_free(out); return -1; }
    }

    for (int i = 0; i < nkit; i++) {
        const sf_pstat_start_item *si = &kit[i];
        int rc = 0;
        if (si->list == 0)
            rc = init_starter_equip(out, (int)si->gx, si->cat, si->id, ibn);
        else if (si->list == 1)
            rc = add_list_item(&out->lists[0], cap0, si);
        else if (si->list == 2)
            rc = add_list_item(&out->lists[1], cap1, si);
        if (rc != 0) {
            sf_ssv_free(out);
            return -1;
        }
    }
    return 0;
}

int sf_newchar_find_free_slot(const char *save_dir) {
    if (!save_dir || !save_dir[0]) return -1;
    for (int slot = 0; slot < SF_NEWCHAR_NSLOTS; slot++) {
        char fname[32], path[2048];
        snprintf(fname, sizeof fname, "%04d.Ssv", slot);
        if (!sf_path_ci(path, sizeof path, save_dir, fname))
            return slot;
        FILE *f = fopen(path, "rb");
        if (!f) return slot;
        fclose(f);
    }
    return -1;
}

int sf_newchar_write_file(const char *ssv_path, const char *name, int sex,
                          const sf_tbd *tbd, const sf_ibn *ibn) {
    if (!ssv_path || !ssv_path[0]) return -1;
    sf_ssv sv;
    if (sf_newchar_build(&sv, name, sex, tbd, ibn) != 0) return -1;
    int rc = sf_ssv_save(&sv, ssv_path);
    sf_ssv_free(&sv);
    return rc;
}
