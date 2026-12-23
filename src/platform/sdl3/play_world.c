#include "play.h"
#include "play_net.h"

/* ---- Character asset loading ---- */

int load_char(const char *dir, const char *base, char_assets *out) {
    memset(out, 0, sizeof *out);
    char path[2048], name[256];
    snprintf(name, sizeof name, "%s.Caf", base);
    if (!sf_path_ci(path, sizeof path, dir, name) || sf_caf_load(&out->caf, path) != 0)
        return -1;
    snprintf(name, sizeof name, "%s.Njp", base);
    if (!sf_path_ci(path, sizeof path, dir, name) || sf_upd_load(&out->sprites, path) != 0) {
        sf_caf_free(&out->caf);
        return -1;
    }
    snprintf(name, sizeof name, "%s.Sdw", base);
    if (sf_path_ci(path, sizeof path, dir, name) && sf_upd_load(&out->shadow, path) == 0)
        out->has_shadow = 1;
    out->loaded = 1;
    return 0;
}

void free_char(char_assets *a) {
    if (!a->loaded) return;
    sf_caf_free(&a->caf);
    sf_upd_free(&a->sprites);
    if (a->has_shadow) sf_upd_free(&a->shadow);
    memset(a, 0, sizeof *a);
}

int get_enemy_asset(sf_world *w, const char *gamedir, int32_t char_id) {
    for (int i = 0; i < w->n_enemy_cache; i++)
        if (w->enemy_cache[i].char_id == char_id) return i;
    if (w->n_enemy_cache >= MAX_CACHE) return 0;
    char dir[1536];
    snprintf(dir, sizeof dir, "%s/Character/ENEMY/%08d", gamedir, char_id);
    char_assets *dst = &w->enemy_cache[w->n_enemy_cache];
    if (load_char(dir, "Animation", dst) != 0) return -1;
    dst->char_id = char_id;
    return w->n_enemy_cache++;
}

/* Character/Option/<id>: what missiles and spell effects are drawn with. */
int get_opt_asset(sf_world *w, const char *gamedir, int32_t id) {
    for (int i = 0; i < w->n_opt_cache; i++)
        if (w->opt_cache[i].char_id == id) return i;
    if (id < 0 || w->n_opt_cache >= MAX_OPT_CACHE) return -1;
    char dir[1536];
    snprintf(dir, sizeof dir, "%s/Character/OPTION/%08d", gamedir, (int)id);
    char_assets *dst = &w->opt_cache[w->n_opt_cache];
    if (load_char(dir, "Animation", dst) != 0) return -1;
    dst->char_id = id;
    return w->n_opt_cache++;
}

/* Puts the bodiless enemy `mi` of the scenario in slot `slot` (see enemy_t.hole). Its Control.aid
 * list only waits (the engine's AI picks from it every tick all the same: one draw a tick, see enemy_tick); it takes blows through its body box. */
void world_place_hole(sf_world *w, int slot, int mi) {
    const sf_mct_char *src = &w->mct.enemies[mi];
    enemy_t *e = &w->enemies[slot];
    *e = (enemy_t){
        .active = 1, .state = ST_IDLE, .x = src->x, .y = src->y, .dir = src->dir & 7,
        .hp = 35, .max_hp = 35, .home_x = src->x, .home_y = src->y,
        .asset_idx = -1, .mct_idx = mi, .has_es = 1, .hole = 1, .missile_asset = -1,
    };
    sf_enemy_decode(&e->es, w->mct.enemy_tails[mi]);
    memcpy(e->rect, src->rect, sizeof src->rect);
    if (e->es.hp_max > 0) e->hp = e->max_hp = e->es.hp_max;
    snprintf(e->name, sizeof e->name, "%s", src->name);
}

static int get_npc_asset(sf_world *w, const char *gamedir, int32_t char_id) {
    int is_partner = char_id >= 1000000;
    int32_t folder_id = is_partner ? char_id - 1000000 : char_id;
    for (int i = 0; i < w->n_npc_cache; i++)
        if (w->npc_cache[i].char_id == char_id) return i;
    if (w->n_npc_cache >= MAX_CACHE) return -1;
    char dir[1536];
    snprintf(dir, sizeof dir, "%s/Character/%s/%08d",
             gamedir, is_partner ? "PARTNER" : "PEOPLE", folder_id);
    char_assets *dst = &w->npc_cache[w->n_npc_cache];
    if (load_char(dir, "Animation", dst) != 0) return -1;
    dst->char_id = char_id;
    dst->is_partner = is_partner;
    return w->n_npc_cache++;
}

static int get_obj_asset(sf_world *w, const char *gamedir, int32_t model_id, int want_anim) {
    for (int i = 0; i < w->n_obj_cache; i++)
        if (w->obj_cache[i].char_id == model_id && w->obj_cache[i].is_partner == want_anim)
            return i;
    if (w->n_obj_cache >= MAX_CACHE) return -1;

    char dir[1536], path[2048];
    snprintf(dir, sizeof dir, "%s/Character/OBJECT/%08d", gamedir, model_id);
    char_assets *dst = &w->obj_cache[w->n_obj_cache];
    memset(dst, 0, sizeof *dst);
    if (want_anim) {
        if (load_char(dir, "Animation", dst) != 0) return -1;
    } else {
        if (!sf_path_ci(path, sizeof path, dir, "Pattern.Njp") ||
            sf_upd_load(&dst->sprites, path) != 0)
            return -1;
        if (sf_path_ci(path, sizeof path, dir, "Pattern.Sdw") &&
            sf_upd_load(&dst->shadow, path) == 0)
            dst->has_shadow = 1;
        dst->loaded = 1;
    }
    dst->char_id = model_id;
    dst->is_partner = want_anim;
    return w->n_obj_cache++;
}

void item_bank_init(sf_item_bank *b, const char *gamedir) {
    memset(b, 0, sizeof *b);
    snprintf(b->gamedir, sizeof b->gamedir, "%s", gamedir);
    char pdir[1600], path[2048];
    snprintf(pdir, sizeof pdir, "%s/System/Game/Parameter", gamedir);
    if (sf_path_ci(path, sizeof path, pdir, "Item.Ibn") && sf_ibn_load(&b->ibn, path) == 0)
        b->has_ibn = 1;
    if (sf_path_ci(path, sizeof path, pdir, "Table.Tbd") && sf_tbd_load(&b->tbd, path) == 0)
        b->has_tbd = 1;
    if (sf_path_ci(path, sizeof path, pdir, "Control.aid") && sf_aid_load(&b->aid, path) < 0)
        fprintf(stderr, "cannot read %s: enemies use the fallback behaviour\n", path);
    char gdir[1600];
    snprintf(gdir, sizeof gdir, "%s/System/Game/Pattern", gamedir);
    b->has_hud = sf_path_ci(path, sizeof path, gdir, "Bar.njp") && sf_upd_load(&b->hud, path) == 0;
    b->has_status = sf_path_ci(path, sizeof path, gdir, "Status.njp") &&
                    sf_upd_load(&b->status, path) == 0;
    b->has_status_icon = sf_path_ci(path, sizeof path, gdir, "StatusIcon.njp") &&
                         sf_upd_load(&b->status_icon, path) == 0 && b->status_icon.npatterns > 0;
    b->has_balloon = sf_path_ci(path, sizeof path, gdir, "Hukidasi.njp") &&
                     sf_upd_load(&b->balloon, path) == 0;
    if (b->has_balloon && b->balloon.npatterns < 6) {
        sf_upd_free(&b->balloon);
        b->has_balloon = 0;
    }
    char odir[1600]; /* Transport's standing pieces: patterns 0..3, not part of its animation */
    snprintf(odir, sizeof odir, "%s/Character/OPTION/10000020", gamedir);
    b->has_portal_pat = sf_path_ci(path, sizeof path, odir, "Pattern.njp") &&
                        sf_upd_load(&b->portal_pat, path) == 0;
    if (b->has_portal_pat && b->portal_pat.npatterns < 4) {
        sf_upd_free(&b->portal_pat);
        b->has_portal_pat = 0;
    }
    snprintf(odir, sizeof odir, "%s/Character/OPTION/00001000", gamedir);
    b->has_mine_pat = sf_path_ci(path, sizeof path, odir, "Pattern.njp") &&
                      sf_upd_load(&b->mine_pat, path) == 0;
    if (b->has_mine_pat && b->mine_pat.npatterns < 2) {
        sf_upd_free(&b->mine_pat);
        b->has_mine_pat = 0;
    }
    snprintf(odir, sizeof odir, "%s/Character/OPTION/11000011", gamedir);
    b->has_miss_pat = sf_path_ci(path, sizeof path, odir, "Pattern.njp") &&
                      sf_upd_load(&b->miss_pat, path) == 0;
    if (b->has_miss_pat && b->miss_pat.npatterns < 1) {
        sf_upd_free(&b->miss_pat);
        b->has_miss_pat = 0;
    }
    b->has_dark = sf_path_ci(path, sizeof path, gdir, "Dark.njp") &&
                  sf_upd_load(&b->dark, path) == 0;
    char sdir[1600];
    snprintf(sdir, sizeof sdir, "%s/System/Common/Pattern", gamedir);
    b->has_cursor = sf_path_ci(path, sizeof path, sdir, "System.njp") &&
                    sf_upd_load(&b->cursor, path) == 0 && b->cursor.npatterns > 0;
    /* Font 1, the one nearly all of the engine's text uses: pattern 0 holds
     * the single-byte glyphs, 6x12 cells in a 16x16 grid by code. */
    b->has_font = sf_path_ci(path, sizeof path, sdir, "Font01.njp") && sf_upd_load(&b->font, path) == 0;
    if (b->has_font) {
        const sf_pattern *fp = b->font.npatterns > 0 ? &b->font.patterns[0] : NULL;
        const sf_part *pt = fp && fp->nentries > 0 && fp->entries[0].part >= 0 &&
                            fp->entries[0].part < b->font.nparts ? &b->font.parts[fp->entries[0].part] : NULL;
        if (pt && pt->bpp == 8 && pt->w >= 96 && pt->h >= 192 && pt->pixels) {
            g_font = &b->font;
        } else {
            sf_upd_free(&b->font);
            b->has_font = 0;
        }
    }
    b->has_font0 = sf_path_ci(path, sizeof path, sdir, "Font00.njp") && sf_upd_load(&b->font0, path) == 0;
    if (b->has_font0) {
        const sf_pattern *fp = b->font0.npatterns > 0 ? &b->font0.patterns[0] : NULL;
        const sf_part *pt = fp && fp->nentries > 0 && fp->entries[0].part >= 0 &&
                            fp->entries[0].part < b->font0.nparts ? &b->font0.parts[fp->entries[0].part] : NULL;
        if (pt && pt->bpp == 8 && pt->w >= 96 && pt->h >= 192 && pt->pixels) {
            g_font0 = &b->font0;
        } else {
            sf_upd_free(&b->font0);
            b->has_font0 = 0;
        }
    }
    char cdir[1600];
    snprintf(cdir, sizeof cdir, "%s/Player/Common", gamedir);
    b->has_compass = sf_path_ci(path, sizeof path, cdir, "compasses.Njp") &&
                     sf_upd_load(&b->compass, path) == 0 && b->compass.npatterns > 0;
    if (b->has_compass && !(sf_path_ci(path, sizeof path, cdir, "compasses.Caf") &&
                            sf_caf_load(&b->compass_caf, path) == 0 && b->compass_caf.nanims > 0)) {
        sf_upd_free(&b->compass);
        b->has_compass = 0;
    }
    load_char(cdir, "Powerup", &b->powerup);
    load_char(cdir, "UnlockSW", &b->unlock);
    if (sf_path_ci(path, sizeof path, gdir, "MagicIcon.njp") &&
        sf_upd_load(&b->magic_icon, path) == 0) {
        if (sf_path_ci(path, sizeof path, gdir, "MagicBarIcon.njp") &&
            sf_upd_load(&b->magic_bar, path) == 0)
            b->has_magic = 1;
        else
            sf_upd_free(&b->magic_icon);
    }
    for (int i = 0; i < ICON_FILES; i++) {
        char name[24];
        snprintf(name, sizeof name, "Item%04d.njp", i);
        b->has_icons[i] = sf_path_ci(path, sizeof path, gdir, name) &&
                          sf_upd_load(&b->icons[i], path) == 0;
    }
    const sf_tbd_table *pw = b->has_tbd ? sf_tbd_find(&b->tbd, SF_ECON_WEIGHT_TABLE) : NULL;
    if (pw && pw->rows >= SF_ECON_NWEIGHT && pw->cols >= 1) {
        for (int i = 0; i < SF_ECON_NWEIGHT; i++) b->price_w[i] = sf_tbd_get_int(pw, i, 0, 0);
        b->has_price_w = 1;
    }
}

void item_bank_free(sf_item_bank *b) {
    for (int i = 0; i < MAX_ITEM_MODELS; i++) free_char(&b->models[i]);
    if (b->has_ibn) sf_ibn_free(&b->ibn);
    if (b->has_tbd) sf_tbd_free(&b->tbd);
    sf_aid_free(&b->aid);
    if (b->has_hud) sf_upd_free(&b->hud);
    if (b->has_status) sf_upd_free(&b->status);
    if (b->has_status_icon) sf_upd_free(&b->status_icon);
    if (b->has_balloon) sf_upd_free(&b->balloon);
    if (b->has_portal_pat) sf_upd_free(&b->portal_pat);
    if (b->has_mine_pat) sf_upd_free(&b->mine_pat);
    if (b->has_miss_pat) sf_upd_free(&b->miss_pat);
    if (b->has_dark) sf_upd_free(&b->dark);
    if (b->has_cursor) sf_upd_free(&b->cursor);
    if (b->has_font) {
        if (g_font == &b->font) g_font = NULL;
        sf_upd_free(&b->font);
    }
    if (b->has_font0) {
        if (g_font0 == &b->font0) g_font0 = NULL;
        sf_upd_free(&b->font0);
    }
    if (b->has_compass) { sf_upd_free(&b->compass); sf_caf_free(&b->compass_caf); }
    if (b->has_magic) { sf_upd_free(&b->magic_icon); sf_upd_free(&b->magic_bar); }
    free_char(&b->powerup);
    free_char(&b->unlock);
    for (int i = 0; i < ICON_FILES; i++)
        if (b->has_icons[i]) sf_upd_free(&b->icons[i]);
    memset(b, 0, sizeof *b);
}

static int item_bank_get_model(sf_item_bank *b, int32_t ground_file, int *out_is_anim) {
    if (ground_file < 0 || ground_file >= MAX_ITEM_MODELS) return -1;
    if (b->model_state[ground_file] == 1) {
        *out_is_anim = b->models[ground_file].is_partner;
        return ground_file;
    }
    if (b->model_state[ground_file] < 0) return -1;

    char dir[1600], path[2048];
    snprintf(dir, sizeof dir, "%s/Character/ITEM/%08d", b->gamedir, ground_file);
    char_assets *dst = &b->models[ground_file];
    if (load_char(dir, "Animation", dst) == 0) {
        dst->is_partner = 1;
        b->model_state[ground_file] = 1;
        *out_is_anim = 1;
        return ground_file;
    }
    memset(dst, 0, sizeof *dst);
    if (sf_path_ci(path, sizeof path, dir, "Pattern.Njp") && sf_upd_load(&dst->sprites, path) == 0) {
        if (sf_path_ci(path, sizeof path, dir, "Pattern.Sdw") && sf_upd_load(&dst->shadow, path) == 0)
            dst->has_shadow = 1;
        dst->loaded = 1;
        dst->is_partner = 0;
        b->model_state[ground_file] = 1;
        *out_is_anim = 0;
        return ground_file;
    }
    b->model_state[ground_file] = -1;
    return -1;
}

const sf_item *pick_random_loot(const sf_item_bank *b) {
    if (!b->has_ibn || b->ibn.count <= 0) return NULL;
    int matches = 0;
    for (int i = 0; i < b->ibn.count; i++) {
        const sf_item *it = &b->ibn.items[i];
        if (it->level < 1 || it->level > 15) continue;
        if (it->cat == SF_ITEM_WEAPON && it->subtype >= 0 && it->subtype <= 9 &&
            it->equip_layer >= 12 && it->equip_layer <= 18)
            matches++;
        else if (it->cat == SF_ITEM_ARMOR && (it->subtype == 1 || it->subtype == 2) &&
                 it->equip_layer >= 5 && it->equip_layer <= 11)
            matches++;
        else if (it->cat == SF_ITEM_CONSUMABLE && it->effect_type == 1 && it->effect_value > 0)
            matches++;
    }
    if (matches == 0) return NULL;
    int pick = sf_rng_next(&sf_crt) % matches;
    for (int i = 0; i < b->ibn.count; i++) {
        const sf_item *it = &b->ibn.items[i];
        if (it->level < 1 || it->level > 15) continue;
        int ok = (it->cat == SF_ITEM_WEAPON && it->subtype >= 0 && it->subtype <= 9 &&
                  it->equip_layer >= 12 && it->equip_layer <= 18) ||
                 (it->cat == SF_ITEM_ARMOR && (it->subtype == 1 || it->subtype == 2) &&
                  it->equip_layer >= 5 && it->equip_layer <= 11) ||
                 (it->cat == SF_ITEM_CONSUMABLE && it->effect_type == 1 && it->effect_value > 0);
        if (ok && pick-- == 0) return it;
    }
    return NULL;
}


int step_toward(const sf_nav *nav, double *x, double *y,
                       double tx, double ty, double dist, int *out_dir) {
    double dx = tx - *x;
    double dy = ty - *y;
    double d = sqrt(dx * dx + dy * dy);
    if (d <= 1.0) return 1;
    if (out_dir) *out_dir = sf_world_dir8((int32_t)llround(dx), (int32_t)llround(dy));

    double step = dist < d ? dist : d;
    double nx = *x + dx / d * step;
    double ny = *y + dy / d * step;
    int32_t inx = (int32_t)llround(nx), iny = (int32_t)llround(ny);
    int32_t ix = (int32_t)llround(*x), iy = (int32_t)llround(*y);
    if (sf_nav_world_walkable(nav, inx, iny)) {
        *x = nx; *y = ny;
    } else if (sf_nav_world_walkable(nav, inx, iy)) {
        *x = nx;
    } else if (sf_nav_world_walkable(nav, ix, iny)) {
        *y = ny;
    } else {
        return -1;
    }
    return d <= dist + 1.0 ? 1 : 0;
}

int caf_len(const sf_caf *caf, int anim, int dir) {
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS) return 1;
    int n = sf_caf_chart_length(&caf->anims[anim].charts[dir]);
    return n > 0 ? n : 1;
}

/* The engine lands a blow when the frame just played, or one it skipped
 * since the last check, has a layer-0 cell with status 0x40 (SF_CELL_EVENT);
 * a swing may hold several. Charts without one fall back to `fallback`. */
int caf_blow(const sf_caf *caf, int anim, int dir, float t0, float t1, float fallback) {
    int from = t0 < 0.0f ? -1 : (int)t0, to = (int)t1, any = 0, hit = 0;
    if (caf && anim >= 0 && anim < caf->nanims && dir >= 0 && dir < SF_CAF_CHARTS &&
        caf->anims[anim].charts[dir].nlayers > 0) {
        const sf_caf_layer *l = &caf->anims[anim].charts[dir].layers[0];
        for (int i = 0; i < l->ncells; i++) {
            if (!(l->cells[i].status & SF_CELL_EVENT)) continue;
            any = 1;
            if (i > from && i <= to) hit = 1;
        }
    }
    return any ? hit : t0 < fallback && t1 >= fallback;
}

/* The status bits 0x400, 0x800 and 0x1000 (sound 0, 1, 2 of the enemy sound
 * tables) of the layer-0 cells of the frames the animation reached since the
 * last check: frames (t0, t1], taken modulo the chart's length so that a
 * looping walk or idle passes its cell once a turn. t0 < 0 includes frame 0. */
int caf_cell_bits(const sf_caf *caf, int anim, int dir, float t0, float t1) {
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS ||
        caf->anims[anim].charts[dir].nlayers <= 0)
        return 0;
    const sf_caf_layer *l = &caf->anims[anim].charts[dir].layers[0];
    if (l->ncells <= 0) return 0;
    int from = t0 < 0.0f ? -1 : (int)t0, to = (int)t1, bits = 0;
    if (to - from > l->ncells) from = to - l->ncells;
    for (int f = from + 1; f <= to; f++)
        bits |= (uint16_t)l->cells[f % l->ncells].status & 0x1c00;
    return bits;
}

void spawn_random_bat(const sf_nav *nav, enemy_t *e, int32_t px, int32_t py) {
    memset(e, 0, sizeof *e);
    e->mct_idx = -1;
    int pjx, pjy;
    sf_nav_world_to_cell(nav, px, py, &pjx, &pjy);

    for (int tries = 0; tries < 200; tries++) {
        int ox = sf_rng_next(&sf_crt) % 15 - 7;
        int oy = sf_rng_next(&sf_crt) % 15 - 7;
        if (ox * ox + oy * oy < 9) continue;
        int jx = pjx + ox, jy = pjy + oy;
        if (!sf_nav_cell_walkable(nav, jx, jy)) continue;
        sf_nav_cell_center(nav, jx, jy, &e->x, &e->y);
        e->home_x = e->x;
        e->home_y = e->y;
        e->dir = sf_rng_next(&sf_crt) & 7;
        e->hp = e->max_hp = 35;
        e->state = ST_IDLE;
        e->anim = E_ANIM_IDLE;
        e->active = 1;
        snprintf(e->name, sizeof e->name, "Bat");
        return;
    }
}

/* ---- Scenario & world loading ---- */

/* Until the folder is read: the shipped game's first town and field. */
const char *SCENARIO_LIST[MAX_SCENARIOS] = { "00000000", "00000001" };
int NUM_SCENARIOS = 2;
static char scen_names[MAX_SCENARIOS][9];

static int scen_cmp(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static SDL_EnumerationResult SDLCALL scen_found(void *user, const char *dir, const char *name) {
    int *n = user;
    char path[1600], mct[1600];
    if (*n >= MAX_SCENARIOS || strlen(name) != 8 || strspn(name, "0123456789abcdefABCDEF") != 8)
        return SDL_ENUM_CONTINUE;
    size_t dl = strlen(dir);
    snprintf(path, sizeof path, "%s%s%s", dir, dl && (dir[dl - 1] == '/' || dir[dl - 1] == '\\') ? "" : "/", name);
    if (!sf_path_ci(mct, sizeof mct, path, "Scenario.Mct")) return SDL_ENUM_CONTINUE;
    memcpy(scen_names[*n], name, 9);
    (*n)++;
    return SDL_ENUM_CONTINUE;
}

void scenario_list_scan(const char *gamedir) {
    char dir[1600], sdir[1600];
    int n = 0;
    snprintf(sdir, sizeof sdir, "%s/Scenario", gamedir);
    if (!sf_path_ci(dir, sizeof dir, gamedir, "Scenario")) snprintf(dir, sizeof dir, "%s", sdir);
    if (!SDL_EnumerateDirectory(dir, scen_found, &n) || n == 0) return;
    for (int i = 0; i < n; i++) SCENARIO_LIST[i] = scen_names[i];
    qsort(SCENARIO_LIST, (size_t)n, sizeof *SCENARIO_LIST, scen_cmp);
    NUM_SCENARIOS = n;

    /* Which game this is: from its exe, or by the chapters the folder holds (scenarios 0N000000). */
    char exe[1600];
    long len = 0;
    uint8_t *d = sf_path_ci(exe, sizeof exe, gamedir, "ShadowFlare.exe") ? sf_read_file(exe, &len) : NULL;
    int b = sf_net_build_scan(d, len);
    free(d);
    for (int i = 0; b < 0 && i < n; i++)
        if (SCENARIO_LIST[i][0] == '0' && SCENARIO_LIST[i][1] > '1' && SCENARIO_LIST[i][1] <= '4') b = 4;
    sf_net_build_b = b < 0 ? 1 : b;
}

void world_free(sf_world *w) {
    for (int i = 0; i < w->n_enemy_cache; i++) free_char(&w->enemy_cache[i]);
    for (int i = 0; i < w->n_npc_cache; i++) free_char(&w->npc_cache[i]);
    for (int i = 0; i < w->n_obj_cache; i++) free_char(&w->obj_cache[i]);
    for (int i = 0; i < w->n_opt_cache; i++) free_char(&w->opt_cache[i]);
    if (w->has_mct) sf_mct_free(&w->mct);
    if (w->has_scs) sf_scs_free(&w->scs);
    sf_nav_free(&w->nav);
    sf_zoomed_reset(); /* it keeps pictures of the map */
    sf_map_free(&w->map);
    memset(w, 0, sizeof *w);
}

/* keep: an existing item instance dropped as it is (no state roll, so no draws), else a new one is rolled */
int world_spawn_drop_st(sf_world *w, sf_item_bank *ib, const sf_item *it,
                        int32_t x, int32_t y, const sf_econ_state *keep) {
    if (!it) return -1;
    int slot = -1;
    for (int i = 0; i < MAX_DROPS; i++) {
        if (!w->drops[i].active) { slot = i; break; }
    }
    if (slot < 0) return -1;
    int is_anim = 0;
    int mid = ib ? item_bank_get_model(ib, it->ground_file, &is_anim) : -1;
    w->drops[slot] = (drop_t){
        .active = 1, .x = x, .y = y, .item = it,
        .model_idx = mid, .is_anim = is_anim,
        .net_id = g_net_active ? -1 : 0, /* network play: the tick sends it (info 0xb) once its amount is set */
    };
    sf_drop_fall_init(&w->drops[slot].fall);
    w->drops[slot].halo = 0;
    if (keep) w->drops[slot].st = *keep;
    else if (ib) item_roll(ib, it, &w->drops[slot].st);
    else w->drops[slot].st.identified = 1;
    return slot;
}

int world_spawn_drop(sf_world *w, sf_item_bank *ib, const sf_item *it,
                            int32_t x, int32_t y) {
    return world_spawn_drop_st(w, ib, it, x, y, NULL);
}

static int world_bgm(const sf_world *w) {
    return w->mct.bgm_id >= 0 && w->mct.bgm_id <= 10 ? w->mct.bgm_id : 1;
}

/* Where entry `spawn_id` puts the player, and which way he faces. */
static void world_spawn_spot(const sf_world *w, int32_t spawn_id, int32_t *out_px, int32_t *out_py, int *out_pdir) {
    int spawned = 0;
    *out_pdir = 0;
    if (w->has_mct && w->mct.nspawns > 0) {
        /* Each entry has four points, one per player: the engine looks up
         * id = entry * 4 + player (0x426200). We are player 0. */
        int pick = 0;
        for (int i = 0; i < w->mct.nspawns; i++) {
            if (w->mct.spawns[i].id == spawn_id * 4 + g_spawn_slot) { pick = i; break; }
        }
        /* 0x426200 puts the player on the spawn's own x, y (+0x2e0, +0x2e4) and its direction
         * (+0x31c): no snapping to a walkable cell (confirmed by the differential harness: the
         * snap moved the whole scene by (-1, 14) px against the original) */
        *out_px = w->mct.spawns[pick].x;
        *out_py = w->mct.spawns[pick].y;
        *out_pdir = w->mct.spawns[pick].dir & 7;
        spawned = 1;
    }
    if (!spawned) {
        int px_hint = w->map.gnd.w * w->map.gnd.chip_w / 2;
        int py_hint = w->map.gnd.h * w->map.gnd.chip_h / 2;
        if (ci_eq(w->map_name, "3rd_1-1")) { px_hint = 2520; py_hint = 5840; }
        int32_t wx, wy;
        sf_obl_pixel_to_world(px_hint, py_hint, &wx, &wy);
        int jx, jy;
        sf_nav_world_to_cell(&w->nav, wx, wy, &jx, &jy);
        if (sf_nav_nearest_walkable(&w->nav, jx, jy, 150, &jx, &jy)) {
            sf_nav_cell_center(&w->nav, jx, jy, out_px, out_py);
        } else {
            *out_px = wx; *out_py = wy;
        }
    }
}

static int world_load(sf_world *w, int net_mode, sf_item_bank *ib, const char *gamedir, const char *target,
                      int32_t spawn_id, int32_t *out_px, int32_t *out_py, int *out_pdir,
                      int *out_bgm) {
    sf_world nw;
    memset(&nw, 0, sizeof nw);

    /* Try loading Scenario/<target>/Scenario.Mct first. */
    char sdir[1536], mct_path[2048];
    snprintf(sdir, sizeof sdir, "%s/Scenario/%s", gamedir, target);
    if (sf_path_ci(mct_path, sizeof mct_path, sdir, "Scenario.Mct") &&
        sf_mct_load(&nw.mct, mct_path) == 0) {
        nw.has_mct = 1;
        snprintf(nw.scenario_id, sizeof nw.scenario_id, "%s", target);
        snprintf(nw.map_name, sizeof nw.map_name, "%s", nw.mct.map_name);
        snprintf(nw.area_name, sizeof nw.area_name, "%s",
                 nw.mct.area_name[0] ? nw.mct.area_name : nw.mct.map_name);
    } else {
        snprintf(nw.map_name, sizeof nw.map_name, "%s", target);
        snprintf(nw.area_name, sizeof nw.area_name, "%s", target);
    }

    /* Scenario script: resolve walk-in warps once, keeping only those whose
     * destination scenario ships with the game. */
    char scs_path[2048];
    if (nw.has_mct && sf_path_ci(scs_path, sizeof scs_path, sdir, "Scenario.Scs") &&
        sf_scs_load(&nw.scs, scs_path) == 0)
        nw.has_scs = 1;
    for (int i = 0; nw.has_scs && i < nw.mct.nobjs && nw.nportals < MAX_PORTALS; i++) {
        const sf_mct_obj *o = &nw.mct.objs[i];
        int32_t to_scen = 0, to_spawn = 0;
        if (!sf_scs_find_warp(&nw.scs, o->id, &to_scen, &to_spawn)) continue;
        if (to_scen < 0 || to_scen > 99999999) continue;
        char ddir[1536], dmct[2048];
        snprintf(ddir, sizeof ddir, "%s/Scenario/%08d", gamedir, (int)to_scen);
        if (!sf_path_ci(dmct, sizeof dmct, ddir, "Scenario.Mct")) continue;
        portal_t *po = &nw.portals[nw.nportals++];
        po->x = o->x;
        po->y = o->y;
        memcpy(po->rect, o->rect, sizeof po->rect);
        snprintf(po->to_id, sizeof po->to_id, "%08d", (int)to_scen);
        po->spawn_id = to_spawn;
    }

    if (sf_map_load(&nw.map, gamedir, nw.map_name) != 0 || !nw.map.has_gnd) {
        world_free(&nw);
        return -1;
    }
    if (sf_nav_build(&nw.nav, &nw.map) != 0) {
        world_free(&nw);
        return -1;
    }

    world_spawn_spot(&nw, spawn_id, out_px, out_py, out_pdir);

    /* Load Scenario Objects, NPCs, and Enemies. */
    if (nw.has_mct) {
        int oc = 0;
        for (int i = 0; i < nw.mct.nobjs && oc < MAX_SOBJS; i++) {
            const sf_mct_obj *src = &nw.mct.objs[i];
            if (src->model_id < 0) continue; /* hidden ones too: scripts may show them later */
            int want_anim = (!src->use_pattern && src->anim_id >= 0);
            int idx = want_anim ? src->anim_id : src->pattern_id;
            if (idx < 0) continue;
            int ai = get_obj_asset(&nw, gamedir, src->model_id, want_anim);
            if (ai < 0) continue;
            sobj_t *so = &nw.sobjs[oc++];
            so->active = 1;
            so->x = src->x;
            so->y = src->y;
            if (src->rect[2] > src->rect[0] && src->rect[3] > src->rect[1]) {
                memcpy(so->rect, src->rect, sizeof so->rect);
            } else {
                so->rect_empty = 1;
                so->rect[0] = -40; so->rect[1] = -40;
                so->rect[2] = 39;  so->rect[3] = 39;
            }
            snprintf(so->name, sizeof so->name, "%s", src->name);
            so->is_anim = want_anim;
            so->anim_or_pat = idx;
            so->anim_t = 0.0f; /* every scenery object starts at frame 0 (0x45d5d0) */
            so->asset_idx = ai;
            so->mct_id = src->id;
            so->shown = src->visible != 0;
            so->mean = src->meaning != 0;
            so->link = src->linked_enemy;
            so->partner_use = src->partner_use == 1;
            so->solid = src->solid != 0;
            so->trans = src->opacity;
            so->blend = src->blend;
            so->floor = src->hidden != 0;
            so->light = src->light;
            so->height = src->height;
            so->dir = src->raw[0];
            so->pass_shots = src->pass_shots;
            for (int k = 0; k < 3; k++) so->tint[k] = (int16_t)src->tint[k];
            if (so->solid && so->rect[2] > so->rect[0] && so->rect[3] > so->rect[1])
                sf_nav_block_rect_shots(&nw.nav, so->x + so->rect[0], so->y + so->rect[1],
                                        so->x + so->rect[2], so->y + so->rect[3], so->pass_shots);
        }

        int nc = 0;
        for (int i = 0; i < nw.mct.nnpcs && nc < MAX_NPCS; i++) {
            const sf_mct_char *src = &nw.mct.npcs[i];
            int ai = get_npc_asset(&nw, gamedir, src->char_id);
            if (ai < 0) continue;
            nw.npcs[nc] = (npc_t){
                .active = 1, .x = src->x, .y = src->y, .dir = src->dir & 7,
                .asset_idx = ai, .mct_idx = i, .mct_id = src->id,
                .state = 1, .movable = 1, /* 0x45d020 / 0x45d5d0: idle, free, frame 0 */
                .shown = src->show != 0, .mean = src->mean != 0,
                .rect = { src->rect[0], src->rect[1], src->rect[2], src->rect[3] },
            };
            sf_mct_npc_tail tl;
            if (sf_mct_npc_tail_get(&nw.mct, i, &tl)) {
                memcpy(nw.npcs[nc].box, tl.box, sizeof tl.box);
                nw.npcs[nc].balloon_y = tl.balloon_y;
                /* the tail's t1..t3 and 1 - t10 and the box (the walk area, in world coordinates: the tail's
                 * box is relative to the NPC's place unless t4 says absolute, and sf_mct_npc_tail_get made it
                 * relative) become the object's +0xc4.. words (0x427b50); the walk is +0xd0 == 1 */
                nw.npcs[nc].wander = tl.t10 == 0;
                nw.npcs[nc].wspeed = tl.t1;
                nw.npcs[nc].wlimit = tl.t2;
                nw.npcs[nc].turn_to = tl.t9 == 1;
                nw.npcs[nc].widle = tl.t3;
                for (int k = 0; k < 4; k++) nw.npcs[nc].warea[k] = tl.box[k] + (k & 1 ? src->y : src->x);
            }
            snprintf(nw.npcs[nc].name, sizeof nw.npcs[nc].name, "%s", src->name);
            nc++;
        }

        /* The bodiless enemies (the "Enemy Hole" behind a piece of scenery) are always
         * placed, in the last slots. Every other enemy of the Scenario.Mct is placed too
         * (the shipped maps hold up to 127; until 2026-12-10 only the 32 nearest the
         * spawn existed, so a cleared entrance left the rest of the map empty). The
         * nearest-first cut only remains for a file that overflows MAX_ENEMIES. */
        int holes[MAX_ENEMIES], n_hole = 0;
        for (int i = 0; i < nw.mct.nenemies && n_hole < MAX_ENEMIES / 2; i++)
            if (sf_mct_char_bodiless(&nw.mct.enemies[i])) holes[n_hole++] = i;
        int picked[MAX_ENEMIES];
        double best_d2[MAX_ENEMIES];
        int n_pick = 0, cap = MAX_ENEMIES - n_hole;
        for (int i = 0; i < nw.mct.nenemies; i++) {
            const sf_mct_char *src = &nw.mct.enemies[i];
            if (sf_mct_char_bodiless(src)) continue;
            if (get_enemy_asset(&nw, gamedir, src->char_id) < 0) continue;
            double dx = (double)src->x - *out_px, dy = (double)src->y - *out_py;
            double d2 = dx * dx + dy * dy;
            if (n_pick < cap) {
                picked[n_pick] = i;
                best_d2[n_pick] = d2;
                n_pick++;
            } else {
                int worst = 0;
                for (int k = 1; k < cap; k++)
                    if (best_d2[k] > best_d2[worst]) worst = k;
                if (d2 < best_d2[worst]) {
                    picked[worst] = i;
                    best_d2[worst] = d2;
                }
            }
        }
        for (int k = 0; k < n_pick; k++) {
            const sf_mct_char *src = &nw.mct.enemies[picked[k]];
            int ai = get_enemy_asset(&nw, gamedir, src->char_id);
            nw.enemies[k] = (enemy_t){
                .active = 1, .state = ST_IDLE, .x = src->x, .y = src->y,
                .dir = src->dir & 7, .anim = E_ANIM_IDLE, .anim_t = (float)(k * 5),
                .hp = 35, .max_hp = 35, .home_x = src->x, .home_y = src->y,
                .asset_idx = ai, .mct_idx = picked[k], .has_es = 1,
            };
            sf_enemy_decode(&nw.enemies[k].es, nw.mct.enemy_tails[picked[k]]);
            memcpy(nw.enemies[k].rect, src->rect, sizeof src->rect);
            if (ib) nw.enemies[k].brain = sf_aid_find(&ib->aid, nw.enemies[k].es.ai_name);
            if (nw.enemies[k].es.hp_max > 0)
                nw.enemies[k].hp = nw.enemies[k].max_hp = nw.enemies[k].es.hp_max;
            snprintf(nw.enemies[k].name, sizeof nw.enemies[k].name, "%s", src->name);
            nw.enemies[k].missile_asset = nw.enemies[k].es.missile_id >= 0
                ? get_opt_asset(&nw, gamedir, enemy_missile_folder(nw.enemies[k].es.missile_id)) : -1;
        }
        for (int k = 0; k < n_hole; k++) {
            world_place_hole(&nw, MAX_ENEMIES - 1 - k, holes[k]);
            if (ib) nw.enemies[MAX_ENEMIES - 1 - k].brain = sf_aid_find(&ib->aid, nw.enemies[MAX_ENEMIES - 1 - k].es.ai_name);
        }
        fprintf(stderr, "enemies: %d of %d placed (%d bodiless)\n", n_pick + n_hole, nw.mct.nenemies, n_hole);

        *out_bgm = world_bgm(&nw);
    } else {
        if (get_enemy_asset(&nw, gamedir, 0) >= 0) {
            for (int i = 0; i < 8; i++) {
                spawn_random_bat(&nw.nav, &nw.enemies[i], *out_px, *out_py);
                nw.enemies[i].asset_idx = 0;
            }
        }
        int bgm_idx = 1;
        if (ci_starts_with(nw.map_name, "cave")) bgm_idx = 5;
        else if (ci_starts_with(nw.map_name, "ruin") || ci_starts_with(nw.map_name, "d0") ||
                 ci_starts_with(nw.map_name, "4th_d"))
            bgm_idx = 4;
        *out_bgm = bgm_idx;
    }

    /* The items the file lays on the ground (0x4292c8; none in chapter 1). A network client makes none
     * (0x482db0 == 2): the host sends them. */
    for (int i = 0; nw.has_mct && ib && ib->has_ibn && net_mode != 2 && i < nw.mct.nitems; i++) {
        const sf_mct_item *mi = &nw.mct.items[i];
        int slot = world_spawn_drop(&nw, ib, sf_ibn_find(&ib->ibn, mi->kind, mi->item), mi->x, mi->y);
        if (slot < 0) {
            fprintf(stderr, "ground item %d (%d:%d) not placed\n", (int)mi->id, (int)mi->kind, (int)mi->item);
            continue;
        }
        int32_t span = mi->gold_max - mi->gold_min + 1;
        if (mi->kind == SF_ITEM_MISC && mi->item == 0) /* gold: 0x429390 */
            nw.drops[slot].amount = mi->gold_min + (span > 0 ? sf_crt_rand() % span : 0);
        if (g_net_active) nw.drops[slot].net_id = 18000000 + mi->id; /* a client gets it with the map's snapshot */
    }

    nw.arrow_asset = get_opt_asset(&nw, gamedir, SF_MISSILE_OPT_ARROW);
    nw.bolt_asset = get_opt_asset(&nw, gamedir, SF_MISSILE_OPT_BOLT);
    nw.stone_asset = get_opt_asset(&nw, gamedir, SF_MISSILE_OPT_STONE);
    world_free(w);
    *w = nw;
    return 0;
}


/* Fills a save record from a carried item. Returns 0 on success. */
static int save_record(sf_ssv_item *e, const sf_item *it, const sf_econ_state *st, int gx, int gy) {
    memset(e, 0, sizeof *e);
    e->cat = (int32_t)it->cat;
    e->id = it->id;
    e->identified = st->identified;
    e->gx = gx;
    e->gy = gy;
    e->data_len = sf_econ_state_size(e->cat);
    if (e->data_len <= 0) return 0;
    e->data = calloc(1, (size_t)e->data_len);
    if (!e->data) return -1;
    return sf_econ_state_encode(st, e->cat, e->data, e->data_len) == e->data_len ? 0 : -1;
}

/* Rebuilds backpack (0), belt (1), a special list (SPEC_LIST0 + n) or a
 * storage tab (STORE_LIST0 + n) from the game. Records the item bank does not know are carried over from the
 * base save. Returns 0 on success. */
static int save_list(const sf_game *g, sf_ssv *sv, int l) {
    const sf_inv *inv = g->inv;
    sf_ssv_list *list = l == WH_LIST ? &sv->lists[2]
                      : l >= STORE_LIST0 ? &sv->stores[l - STORE_LIST0]
                      : l >= SPEC_LIST0 ? &sv->extra[l - SPEC_LIST0] : &sv->lists[l];
    int cap = list->count + inv->bag_count + PACK_W * PACK_H, n = 0, rc = 0;
    for (int i = 0; i < inv->bag_count; i++) cap += inv->bag_st[i].extra;
    sf_ssv_item *items = calloc((size_t)cap, sizeof *items);
    if (!items) return -1;
    uint8_t used[STORE_H][PACK_W];
    inv_occupancy(inv, l, used);
    for (int i = 0; i < list->count; i++) {
        sf_ssv_item *e = &list->items[i];
        if (save_item(g->items, e)) continue;
        items[n++] = *e;
        e->data = NULL;
        if (e->gx >= 0 && e->gx < PACK_W && e->gy >= 0 && e->gy < PACK_H) used[e->gy][e->gx] = 1;
    }
    for (int i = 0; i < inv->bag_count; i++)
        for (int k = 0; inv->bag_at[i].list == l && k <= inv->bag_st[i].extra; k++) /* a stack: that many on its cell */
            rc |= save_record(&items[n++], inv->bag[i], &inv->bag_st[i], inv->bag_at[i].gx,
                              inv->bag_at[i].gy);
    for (int i = 0; i < list->count; i++) free(list->items[i].data);
    free(list->items);
    list->items = items;
    list->count = n;
    return rc ? -1 : 0;
}

/* Writes the game to `out`: the save it was started from (`base`), brought up
 * to date with the carried items, gold, character sheet, script variables and
 * place. Returns 0 on success. */
int game_save(sf_game *g, const char *base, const char *out) {
    sf_ssv sv;
    if (!out || !g->items->has_ibn) return -1;
    if (base ? sf_ssv_load(&sv, base) != 0 : sf_ssv_new(&sv, "Player") != 0) return -1;
    int bad = save_list(g, &sv, 0) | save_list(g, &sv, 1) | save_list(g, &sv, WH_LIST);
    for (int l = 0; l < NSPEC && l < SF_SSV_NSTORE_EXTRA; l++) bad |= save_list(g, &sv, SPEC_LIST0 + l);
    for (int t = 0; t < sv.nstores && t < NSTORES && sv.stores; t++)
        bad |= save_list(g, &sv, STORE_LIST0 + t);
    for (int i = 0; i < SF_SSV_NEQUIP && i < SF_PSTAT_NEQUIP; i++) {
        /* a record the bank does not know stays where it is */
        if (!g->inv->eq[i] && sv.has_equip[i] && !save_item(g->items, &sv.equip[i])) continue;
        free(sv.equip[i].data);
        memset(&sv.equip[i], 0, sizeof sv.equip[i]);
        sv.has_equip[i] = g->inv->eq[i] != NULL;
        if (sv.has_equip[i])
            bad |= save_record(&sv.equip[i], g->inv->eq[i], &g->inv->eq_st[i], -1, -1);
    }
    if (bad) { sf_ssv_free(&sv); return -1; }
    for (int i = 0; i < sv.nvars[0] && i < SF_SCR_NQUEST; i++) sv.vars[0][i] = g->globals.quest[i];
    for (int i = 0; i < sv.nvars[1] && i < SF_SCR_NWARP; i++) sv.vars[1][i] = g->globals.warp[i];
    for (int i = 0; i < sv.nvars[2] && i < SF_SCR_NSAVE; i++) sv.vars[2][i] = g->globals.save[i];
    for (int i = 0; i < sv.nstores && i < SF_SCR_NEXSTRG; i++) sv.store_vals[i] = g->globals.exstrg[i];
    /* The whole sheet: level, experience, kill counters, grown values, spells. */
    memcpy(sv.stats, g->ps.stats, sizeof sv.stats);
    for (int i = 0; i < sv.nspells && i < SF_PSTAT_NSPELLS; i++) {
        sv.spells[0][i] = g->ps.spell_flags[i];
        sv.spells[1][i] = g->ps.spell_level[i];
        sv.spells[2][i] = g->ps.spell_exp[i];
    }
    for (int i = 0; i < SF_SSV_NQUICK && i < SF_PSTAT_NQUICK; i++) sv.quick[i] = g->ps.quick[i];
    sv.mines = g->ps.mines;
    sv.run = g->inv->run_mode ? 1 : 0;
    /* equip[] already holds the set in use in slots 0/3, the other in 9/10 */
    sv.weapon_set = g->inv->alt_set ? 1 : 0;
    for (int i = 0; i < SF_SSV_NSET_LOCK; i++) sv.set_lock[i] = g->inv->alt_lock[i];
    if (g->w->has_mct) {
        /* 0x44b580 stores the map's parent id (+0x60) and revive entry (+0x64), not the map itself:
         * a save resumes in the town the map belongs to (a town is its own parent only if its
         * Scenario.Mct says so; the starting maps hold 0, 0) */
        sv.scenario_id = g->w->mct.parent_id;
        sv.spawn_id = g->w->mct.revive_entry;
    }
    int rc = sf_ssv_save(&sv, out);
    sf_ssv_free(&sv);
    if (rc == 0 && (pet_store(g) | sf_osx_save_for(&g->side, out)) != 0) fprintf(stderr, "osx: cannot write the sidecar of %s\n", out);
    return rc;
}

/* The save of a map change (0x44b580). 0 = written, -1 = there is no file of the session's own to
 * write (a save given with --save is never overwritten), 1 = the write failed. */
int game_autosave(sf_game *g) {
    const char *out = g->save_out && g->save_out[0] ? g->save_out : g->own_save;
    if (!out || !out[0]) return -1;
    return game_save(g, g->save_base, out) == 0 ? 0 : 1;
}

/* Loads a scenario (or bare map) and starts its script. */
/* ---- The automap ----
 * The engine keeps, per scenario, a mask at 1/10 of the map's pixels and
 * opens the 68x46 block around the player's screen spot whenever it moves.
 * The original keeps them in Save/M<id>00.msk (shared by every slot). A session on a game slot
 * that is written back to (the Title Screen's) does the same; any other writes its own
 * Save/opensfM<id>00.msk and never touches the game's files. */
static int scen_number(const char *id) {
    int n = 0;
    if (!id[0]) return -1;
    for (const char *c = id; *c; c++) {
        if (*c < '0' || *c > '9') return -1;
        n = n * 10 + (*c - '0');
    }
    return n;
}

static void mask_path(char *out, size_t n, const sf_game *g, int scen, int ours) {
    snprintf(out, n, "%s/Save/%sM%08d00.msk", g->gamedir, ours ? "opensf" : "", scen);
}

void game_map_leave(sf_game *g) {
    if (g->mask.seen && g->mask_scen >= 0 && g->gamedir && g->map_persist) {
        char path[1800];
        long len;
        uint8_t *bmp = sf_msk_write(&g->mask, &len);
        mask_path(path, sizeof path, g, g->mask_scen, !g->write_vanilla_masks);
        FILE *f = bmp ? fopen(path, "wb") : NULL;
        if (f) {
            fwrite(bmp, 1, (size_t)len, f);
            fclose(f);
        }
        free(bmp);
    }
    sf_msk_free(&g->mask);
    g->mask_scen = -1;
    if (g->has_map_pic) sf_upd_free(&g->map_pic);
    g->has_map_pic = 0;
}

static void game_map_enter(sf_game *g) {
    const sf_gnd *gd = &g->w->map.gnd;
    int scen = scen_number(g->w->scenario_id);
    if (scen < 0 || !g->gamedir || sf_msk_init(&g->mask, gd->w * gd->chip_w, gd->h * gd->chip_h))
        return;
    g->mask_scen = scen;
    char path[1800], dir[1600];
    if (g->write_vanilla_masks) { /* the game's own file, as the original reads it */
        mask_path(path, sizeof path, g, scen, 0);
        sf_msk_load(&g->mask, path);
    } else {
        mask_path(path, sizeof path, g, scen, 1);
        if (sf_msk_load(&g->mask, path) != 0 && g->vanilla_masks) {
            mask_path(path, sizeof path, g, scen, 0);
            sf_msk_load(&g->mask, path);
        }
    }
    snprintf(dir, sizeof dir, "%s/Scenario/%s", g->gamedir, g->w->scenario_id);
    g->has_map_pic = sf_path_ci(path, sizeof path, dir, "Scenario.njp") &&
                     sf_upd_load(&g->map_pic, path) == 0 && g->map_pic.npatterns > 0;
    if (!g->has_map_icon) {
        snprintf(dir, sizeof dir, "%s/System/Game/Pattern", g->gamedir);
        g->has_map_icon = sf_path_ci(path, sizeof path, dir, "MapIcon.njp") &&
                          sf_upd_load(&g->map_icon, path) == 0;
    }
    /* the scroll (+0xa998 / +0xa99c) is reset only at a session start (0x41d3f0), not on a map change */
    g->map_last_x = g->map_last_y = INT32_MIN;
}

void game_map_reveal(sf_game *g, int32_t px, int32_t py) {
    int sx, sy;
    if (!g->mask.seen) return;
    sf_obl_world_to_pixel(px, py, &sx, &sy);
    if (sx == g->map_last_x && sy == g->map_last_y) return;
    g->map_last_x = sx;
    g->map_last_y = sy;
    sf_msk_reveal(&g->mask, (sx - 340) / 10, (sy - 230) / 10, 68, 46);
}

/* The map window: the left half, clipped to (32,40)-(319,375), the player's
 * spot at (160,210) less the scroll, Status.njp 71 as the frame. */
void draw_automap(sf_surface *s, sf_game *g, int32_t px, int32_t py) {
    if (!g->map_open) return;
    const sf_item_bank *ib = g->items;
    enum { CX = 32, CY = 40, CW = 288, CH = 336 };
    int sx, sy;
    sf_obl_world_to_pixel(px, py, &sx, &sy);
    int x0 = 160 - sx / 10 - g->map_sx, y0 = 210 - sy / 10 - g->map_sy; /* mask (0,0) */
    fill_rect(s, CX, CY, CW, CH, 0xFF000000u);
    if (s->h >= CY + CH && s->w >= CX + CW) {
        sf_surface clip = { s->px + (long)CY * s->pitch + CX, CW, CH, s->pitch };
        /* 0x40d4d0: the picture is a packet with flags 0x25 (colour key off: index 0 is painted like any other),
         * then the mask is a DIB packet with flags 0x1024 at the same spot, key 0 (RKC_DIB TransferToDIB,
         * 1 bit -> 24 bit: only index 1, the hidden pixels, is copied, in the mask file's palette 1 = black),
         * clipped to the window. It draws nothing where the mask DIB is not, so the picture shows there. */
        if (g->has_map_pic) sf_draw_pattern_nokey(&clip, &g->map_pic, 0, x0 - CX, y0 - CY, -1, 1000, NULL);
        for (int y = 0; y < CH; y++) { /* hidden ground stays black */
            int my = CY + y - y0;
            if (!g->mask.seen || my < 0 || my >= g->mask.h) continue;
            uint32_t *row = clip.px + (long)y * clip.pitch;
            for (int x = 0; x < CW; x++) {
                int mx = CX + x - x0;
                if (mx < 0 || mx >= g->mask.w) continue;
                if (!g->mask.seen[(long)my * g->mask.w + mx]) row[x] = 0xFF000000u;
            }
        }
        if (g->has_map_icon && g->map_tick % 20 < 15) { /* the player, blinking */
            sf_draw_pattern(&clip, &g->map_icon, 0, 160 - g->map_sx - CX, 210 - g->map_sy - CY, -1);
            sf_draw_pattern(&clip, &g->map_icon, 1, 160 - g->map_sx - CX, 210 - g->map_sy - CY, -1);
        }
    }
    if (ib->has_status && ib->status.npatterns > 118) {
        sf_draw_pattern_nokey(s, &ib->status, 71, 0, 0, -1, 1000, NULL);
        int t = g->map_flash, k = t < 30 ? (t * 5 + 350) * 2 : (130 - t) * 10;
        int16_t tint[3] = { (int16_t)k, (int16_t)k, (int16_t)k };
        sf_draw_pattern_tinted(s, &ib->status, 118, 0, 0, -1, 1000, tint);
    }    draw_map_title(s, localized_area(g->w, g->i18n));
}


/* The maps already visited in this session (0x425e00: one slot a map, filled once, 0x426000, and kept until the game is
 * quit). Leaving a map takes away only its effects and missiles (0x429d30 with 4), the companion and the scripts'
 * waits (0x42fb00): enemies, dead or hurt, items on the ground, people, scenery and NET flags stay as they are and stand
 * still until the player is back (osx_deathdrop). The pictures are let go here and read again, in the same order, so
 * every asset index holds. */
typedef struct stash {
    struct stash *next;
    sf_world w;
    int32_t enemy_ids[MAX_CACHE], npc_ids[MAX_CACHE], obj_ids[MAX_CACHE], opt_ids[MAX_OPT_CACHE];
    int obj_anim[MAX_CACHE];
    sf_scr vm;
    int has_vm;
    uint8_t *enemy_dead;
    int nenemy_dead;
    int *enemy_phase;
    int nenemy_phase;
} stash;
static stash *g_stash;

static void stash_free(stash *k) {
    world_free(&k->w);
    if (k->has_vm) sf_scr_free(&k->vm);
    free(k->enemy_dead);
    free(k->enemy_phase);
    free(k);
}

void game_stash_clear(void) {
    while (g_stash) {
        stash *k = g_stash;
        g_stash = k->next;
        stash_free(k);
    }
}

/* Takes the current map out of the game and keeps it. Returns 0, or -1 with the game untouched. */
static int stash_put(sf_game *g) {
    stash *k = calloc(1, sizeof *k);
    if (!k) return -1;
    sf_world *w = g->w;
    k->has_vm = g->has_vm;
    k->vm = g->vm;
    k->vm.talk_pending = 0;
    k->enemy_dead = g->enemy_dead;
    k->nenemy_dead = g->nenemy_dead;
    k->enemy_phase = g->enemy_phase;
    k->nenemy_phase = g->nenemy_phase;
    g->has_vm = 0;
    g->enemy_dead = NULL;
    g->enemy_phase = NULL;
    g->nenemy_dead = g->nenemy_phase = 0;
#define DROP(CACHE, N, IDS) do { for (int i = 0; i < w->N; i++) { k->IDS[i] = w->CACHE[i].char_id; free_char(&w->CACHE[i]); } } while (0)
    for (int i = 0; i < w->n_obj_cache; i++) k->obj_anim[i] = w->obj_cache[i].is_partner;
    DROP(enemy_cache, n_enemy_cache, enemy_ids);
    DROP(npc_cache, n_npc_cache, npc_ids);
    DROP(obj_cache, n_obj_cache, obj_ids);
    DROP(opt_cache, n_opt_cache, opt_ids);
#undef DROP
    sf_zoomed_reset(); /* it keeps pictures of the map */
    sf_map_free(&w->map);
    memset(&w->map, 0, sizeof w->map);
    memset(w->missiles, 0, sizeof w->missiles);
    memset(w->runs, 0, sizeof w->runs);
    memset(w->mruns, 0, sizeof w->mruns);
    memset(w->remote, 0, sizeof w->remote);
    memset(w->rpartner, 0, sizeof w->rpartner);
    memset(w->rportal, 0, sizeof w->rportal);
    memset(w->actor, 0, sizeof w->actor);
    w->nlabels = w->portal_shown = w->player_grey = 0;
    k->w = *w;
    memset(w, 0, sizeof *w);
    k->next = g_stash;
    g_stash = k;
    return 0;
}

/* Brings a visited map back. Returns 1, 0 when it was not visited, -1 when its pictures cannot be read again (it is
 * dropped then, and a fresh one can be loaded). */
static int stash_get(sf_game *g, const char *gamedir, const char *target) {
    stash **at = &g_stash;
    while (*at && !ci_eq((*at)->w.scenario_id, target)) at = &(*at)->next;
    stash *k = *at;
    if (!k) return 0;
    *at = k->next;
    sf_world *w = &k->w;
    int ne = w->n_enemy_cache, nn = w->n_npc_cache, no = w->n_obj_cache, np = w->n_opt_cache, ok = 1;
    w->n_enemy_cache = w->n_npc_cache = w->n_obj_cache = w->n_opt_cache = 0;
    if (sf_map_load(&w->map, gamedir, w->map_name) != 0 || !w->map.has_gnd) ok = 0;
    for (int i = 0; ok && i < ne; i++) ok = get_enemy_asset(w, gamedir, k->enemy_ids[i]) == i;
    for (int i = 0; ok && i < nn; i++) ok = get_npc_asset(w, gamedir, k->npc_ids[i]) == i;
    for (int i = 0; ok && i < no; i++) ok = get_obj_asset(w, gamedir, k->obj_ids[i], k->obj_anim[i]) == i;
    for (int i = 0; ok && i < np; i++) ok = get_opt_asset(w, gamedir, k->opt_ids[i]) == i;
    if (!ok) {
        fprintf(stderr, "map %s: cannot be read again, it starts anew\n", target);
        stash_free(k);
        return -1;
    }
    world_free(g->w);
    *g->w = *w;
    g->vm = k->vm;
    g->vm.scs = &g->w->scs; /* the game that takes it may not be the one that left it (a network host) */
    g->vm.host.user = g;
    g->vm.g = g->script_globals ? g->script_globals : &g->globals;
    g->has_vm = k->has_vm;
    g->enemy_dead = k->enemy_dead;
    g->nenemy_dead = k->nenemy_dead;
    g->enemy_phase = k->enemy_phase;
    g->nenemy_phase = k->nenemy_phase;
    free(k);
    return 1;
}

/* 0x458de0: every enemy object the map holds draws `rand() % 120` as it is built, in
 * Scenario.Mct order, bodiless or far away or not */
static void draw_enemy_phases(sf_game *g) {
    free(g->enemy_phase);
    g->nenemy_phase = g->w->mct.nenemies;
    g->enemy_phase = calloc((size_t)(g->nenemy_phase ? g->nenemy_phase : 1), sizeof *g->enemy_phase);
    for (int i = 0; g->w->has_mct && i < g->nenemy_phase; i++) g->enemy_phase[i] = sf_crt_rand() % 120;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &g->w->enemies[i];
        if (e->active && e->mct_idx >= 0 && e->mct_idx < g->nenemy_phase) e->phase = g->enemy_phase[e->mct_idx];
    }
}

/* The script runner of a map just read, with the flags of everything placed on it. Returns 1 when it has one. */
static int bind_script(sf_game *g) {
    sf_scr_host host = { g, game_query, game_talk, game_command, game_script_rand, game_net_store };
    if (sf_scr_init(&g->vm, &g->w->scs, g->script_globals ? g->script_globals : &g->globals, &host, 1u) != 0) return 0; /* host.rand is the one stream */
    const sf_mct *m = &g->w->mct;
    g->has_vm = 1;
    g->nenemy_dead = m->nenemies;
    g->enemy_dead = calloc((size_t)(m->nenemies ? m->nenemies : 1), 1);
    for (int i = 0; i < m->nobjs; i++) {
        const sf_mct_obj *o = &m->objs[i];
        int32_t ch = 10000000 + o->id;
        sf_scr_add_net_flag(&g->vm, sf_scr_show_flag(ch), o->visible);
        sf_scr_add_net_flag(&g->vm, sf_scr_mean_flag(ch), o->meaning);
        sf_scr_add_net_flag(&g->vm, sf_scr_exst_flag(ch), o->solid);
    }
    /* NPCs and enemies: the same three flags, from their headers */
    for (int i = 0; i < m->nnpcs + m->nenemies; i++) {
        const sf_mct_char *c = i < m->nnpcs ? &m->npcs[i] : &m->enemies[i - m->nnpcs];
        int32_t ch = (i < m->nnpcs ? 12000000 : 14000000) + c->id;
        sf_scr_add_net_flag(&g->vm, sf_scr_show_flag(ch), c->show);
        sf_scr_add_net_flag(&g->vm, sf_scr_mean_flag(ch), c->mean);
        sf_scr_add_net_flag(&g->vm, sf_scr_exst_flag(ch), c->exst);
    }
    return 1;
}

/* A map of the network host that only clients stand on: as it was left, else read from its files. Its entry scripts
 * do not run here (0x4304b0 is called for the local player only): each client runs them on its own machine. */
int game_load_foreign(sf_game *g, const char *gamedir, const char *target) {
    int32_t px = 0, py = 0;
    int pdir = 0, bgm = 0;
    if (stash_get(g, gamedir, target) <= 0) {
        if (world_load(g->w, g->net_mode, g->items, gamedir, target, 0, &px, &py, &pdir, &bgm) != 0 || !g->w->has_mct) return -1;
        draw_enemy_phases(g);
        if (g->w->has_scs) bind_script(g);
    }
    game_sync_objects(g);
    return 0;
}
void game_foreign_keep(sf_game *g) { stash_put(g); }

char g_game_dir[1024];
int game_load_world(sf_game *g, const char *gamedir, const char *target, int32_t spawn_id,
                           int32_t *px, int32_t *py, int *pdir, int *bgm) {
    snprintf(g_game_dir, sizeof g_game_dir, "%s", gamedir);
    game_map_leave(g); /* the explored mask of the map being left (0x4181d0) */
    /* 0x426200: moving to another map, with one loaded, rewrites the character's save, which
     * still describes the map being left; the first load and a jump to the same map do not */
    if (g->w->has_mct && !g->skip_autosave && scen_number(g->w->scenario_id) != scen_number(target)) {
        int rc = game_autosave(g);
        if (rc == 0) fprintf(stderr, "map change: saved\n");
        else if (rc > 0) fprintf(stderr, "map change: cannot write the save\n");
    }
    /* The map stays in memory. A network client takes its maps from the host's snapshot instead. */
    if (g->net_mode) pnet_release_map(target); /* the host joins its clients there: their map becomes its own */
    hover_tick_clear();
    int back = 0;
    char left[sizeof g->w->scenario_id] = "";
    if (g->net_mode != 2) {
        if (g->w->has_mct) {
            snprintf(left, sizeof left, "%s", g->w->scenario_id);
            if (stash_put(g) != 0) left[0] = 0;
        }
        back = stash_get(g, gamedir, target) > 0;
    }
    int rc = 0;
    if (back) {
        world_spawn_spot(g->w, spawn_id, px, py, pdir);
        *bgm = world_bgm(g->w);
    } else {
        game_script_stop(g); /* the interpreter points into the world being replaced */
        rc = world_load(g->w, g->net_mode, g->items, gamedir, target, spawn_id, px, py, pdir, bgm);
        if (rc != 0 && left[0] && stash_get(g, gamedir, left) > 0) { /* stay where we were */
            g->dlg->open = 0;
            g->warp_pending = 0;
            game_map_enter(g);
            return rc;
        }
    }
    g->dlg->open = 0;
    g->warp_pending = 0;
    if (rc == 0 && !back) draw_enemy_phases(g);
    if (rc == 0) {
        compass_show(NULL); /* stand-in for the entry script's SETCOMPASSES, which names it */
        g->entry_spawn = spawn_id;
        g->px = *px;
        g->py = *py;
        g->shake_t = -1;
        g->shake_x = g->shake_y = 0;
        partner_setup(g);
        /* the original's companion starts on the player's own spot with the player's facing after
         * the first load and after a warp alike (read from its memory, warp scenario) */
        if (g->partner.active) partner_place_on_player(g, g->px, g->py, *pdir);
    }
    if (back) {
        if (g->has_vm) sf_scr_run(&g->vm, SF_SCS_ST_ENTRYSCENARIO, -1);
        game_sync_objects(g);
    } else if (g->w->has_scs) {
        if (bind_script(g)) {
            /* a client runs the entry scripts when the host's barrier completes (0x418ea0), not at the load */
            if (rc == 0 && !(g->net_mode == 2 && g_pnet && g_pnet->ready))  sf_scr_run(&g->vm, SF_SCS_ST_ENTRYSCENARIO, -1);
            game_sync_objects(g);
        }
    }
    game_map_enter(g); /* the new world's, or the old one's again on failure */
    return rc;
}

