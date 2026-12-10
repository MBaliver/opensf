/* sfplay: simplified gameplay mockup over OpenSF's map, scenario, nav, audio, and sprite core.
 *
 *   sfplay [OPTIONS] GAMEDIR [SCENARIO_OR_MAP]   (default: 00000001 = Near the Remote Town)
 *   Options:
 *     --config FILE     load config file (default: ./opensf.cfg if present)
 *     --lang FILE       load localization file (overrides config lang.file)
 *     --fps N           0 = VSync (default), >0 = explicit FPS cap (e.g. 120, 144)
 *     --save FILE       start from an original save (Save/NNNN.Ssv): its scenario and
 *                       spawn point (unless SCENARIO_OR_MAP is given), max HP and equipment
 *     --crop OUT.png    headless render and exit
 *     --crop-vol OUT.png headless render with Volume Menu open and exit
 *     --crop-inv OUT.png headless render with Inventory Panel open and exit
 *     --crop-magic OUT.png / --crop-special OUT.png  the same with those windows open
 *     --crop-dlg OUT.png headless render talking to the first NPC whose script says something
 *     --crop-npc NAME   with --crop-dlg: talk to this NPC instead
 *     --crop-pick LIST  with --crop-dlg: then answer each box in turn, e.g. "x,x,1"
 *                       (a number picks that menu item, anything else just advances)
 *     --crop-cmd LIST   headless: issue script commands to the world before the picture,
 *                       e.g. "DRAWQUESTNAME,3" ("TICK,n" runs n script ticks,
 *                       "KILL,n" fells scenario enemy n)
 *     --crop-missions OUT.png headless render with the Mission List open
 *     --crop-mission N  with --crop-missions: with mission N's text up
 *     --crop-help OUT.png N headless render with page N of the Help open
 *     --crop-staff OUT.png T headless render of the credits at tick T
 *     --crop-compass T  with a crop: the compass at tick T of its clock
 *                       (default: unfolded; -1 = gone)
 *
 * Controls:
 *   Left click / drag   Move to cursor (A* pathfinding), pick up loot, talk to NPCs, or use HUD
 *   Click / Space / Enter  Advance a dialogue box or pick a menu item (Up/Down move, Esc backs out)
 *   WASD / Arrows       Direct 8-way movement (or navigate Volume Menu when open)
 *   Right click / Space Attack (faces cursor on right click)
 *   Shift / R           Hold or toggle Run
 *   I / [INV]           Toggle Inventory & Equipment Panel
 *   S / M / X           STATUS, MAGIC (drag a spell onto a slot) and SPECIAL ITEM windows
 *   F1..F8 / F9         Pick the spell of that slot / the plain attack for the right click
 *   1..8                Use the item in that belt pocket
 *   P                   Increased-Power Mode, once enough enemies have fallen
 *   Q / H / ScrollLock  Mission List / Help / the credits
 *   Tab                 Cycle weapon layer (12..18)
 *   V / [VOL]           Toggle Volume Menu (BGM/SFX sliders + Mute)
 *   M / - / =           Mute audio / BGM volume down / BGM volume up
 *   B / N / P           Cycle BGM track / Next scenario / Previous scenario
 *   J / O / Esc         Walkability & path overlay / Map objects / Close window / ESC menu */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blit.h"
#include "caf.h"
#include "cam.h"
#include "cfg.h"
#include "combat.h"
#include "econ.h"
#include "fs.h"
#include "i18n.h"
#include "ibn.h"
#include "loot.h"
#include "map.h"
#include "mct.h"
#include "missile.h"
#include "spell.h"
#include "partner.h"
#include "card.h"
#include "msk.h"
#include "aid.h"
#include "nav.h"
#include "obl.h"
#include "pstat.h"
#include "scr.h"
#include "scs.h"
#include "sfcfg.h"
#include "ssv.h"
#include "ssv_write.h"
#include "tbd.h"
#include "ui_layout.h"
#include "upd.h"
#include "voc.h"

/* The picture is always 480 lines tall; its width follows the chosen aspect. */
static int SCREEN_W = 640;

enum {
    SCREEN_H = 480,
    MAX_PATH = 128,
    MAX_ENEMIES = 32,
    ICON_FILES = 14,
    HUD_H = 68,
    MAX_NPCS = 16,
    MAX_SOBJS = 256,
    MAX_LABELS = 16,
    MAX_SHOPS = 8,
    MAX_STOCK = SF_SHOP_MAX_ITEMS,
    MAX_DROPS = 32,
    PACK_W = 9, PACK_H = 4,          /* the backpack grid */
    BELT_W = 4, BELT_H = 2,          /* the quick-use belt */
    NSTORES = 10, STORE_W = 9, STORE_H = 10, /* the storage: ten tabs of 9 x 10 */
    STORE_LIST0 = 10,                /* sf_cell.list of storage tab 0 */
    WH_LIST = STORE_LIST0 + NSTORES, /* the warehouse the item window's transfer box fills */
    SPEC_LIST0 = 4, NSPEC = 4,       /* sf_cell.list of the four special-item lists */
    MAX_BAG = PACK_W * PACK_H + BELT_W * BELT_H + (NSTORES + 1) * STORE_W * STORE_H + NSPEC * PACK_W * 2,
    MAX_ITEM_MODELS = 12,
    MAX_CACHE = 12,
    MAX_PORTALS = 32,
    MAX_MISSILES = 64,
    MAX_OPT_CACHE = 40,
    DLG_COLS = 90,       /* widest dialogue line the 5x7 font fits in the default panel */
    DLG_MAX_LINES = 64,
    DLG_LINE_H = 11,     /* 7 px glyph + room for diacritics above and a cedilla below */
};

enum {
    P_ANIM_IDLE = 0,
    P_ANIM_WALK = 1,
    P_ANIM_RUN  = 2,
    P_ANIM_ATK  = 5,
    P_ANIM_CAST = 13,
};

enum {
    E_ANIM_IDLE = 0,
    E_ANIM_WALK = 1,
    E_ANIM_HIT  = 2,
    E_ANIM_DIE  = 3,
    E_ANIM_ATK  = 4,
};

/* World units within which the player can talk to an NPC. */
/* The player's body box, as the engine sets it. */
static const int32_t PLAYER_RECT[4] = { -80, -80, 79, 79 };

static const double TALK_RANGE = 300.0;
static const double TALK_RANGE_BLOCKED = 520.0;

typedef enum { ST_IDLE, ST_MOVE, ST_ATK, ST_HIT, ST_DEAD } actor_state;

typedef struct {
    sf_caf caf;
    sf_upd sprites;
    sf_upd shadow;
    int loaded;
    int has_shadow;
    int32_t char_id;
    int is_partner;
} char_assets;

typedef struct {
    int active;
    actor_state state;
    int32_t x, y;
    int dir;
    int anim;
    float anim_t;
    int hp, max_hp;
    float cooldown;
    float state_timer;
    int32_t home_x, home_y;
    int32_t goal_x, goal_y;
    int has_goal;
    int hit_done;
    int asset_idx;
    int mct_idx;         /* index in Scenario.Mct's enemy list, -1 = not from the scenario */
    int has_es;          /* es holds its real stat block */
    sf_enemy_stats es;
    int32_t dealt;       /* damage the player has dealt to it */
    const sf_aid_list *brain; /* Control.aid behaviour, NULL = the built-in fallback */
    sf_ai ai;
    int32_t rect[4];     /* body box around (x, y) */
    int slot;            /* melee slot of the attack playing */
    int moving;          /* its retreat or approach walk goes on */
    int missile_asset;   /* opt_cache entry of what its missile slot throws, -1 = none */
    int casting;         /* the attack playing is a spell slot's */
    char name[64];
} enemy_t;

enum { MS_SHOT, MS_FX };

/* Something in flight (MS_SHOT), or a spell effect playing on one spot
 * (MS_FX), which may hurt what stands within `half` of it once. */
typedef struct {
    int kind;
    sf_missile m;        /* MS_SHOT: its flight */
    int32_t x, y;        /* MS_FX: where it plays */
    int from_player;     /* else thrown or cast by enemies[shooter] */
    int shooter, slot;
    int asset;           /* opt_cache entry, -1 = nothing to draw */
    float anim_t;
    int life;            /* MS_FX: ticks left */
    int spell;           /* -1 = a bolt or a stone */
    int32_t attack, hit; /* a spell's power and hit rate, fixed at the cast */
    int32_t half;        /* box half side (shots) or reach (effects) */
    int strike_in;       /* MS_FX: ticks before it hurts, -1 = never */
    int impact_asset;    /* MS_SHOT: effect played where it lands, -1 = none */
    int trap;            /* a scenario trap's: `attack` against the defense, never misses */
    int strike_for;      /* MS_FX: ticks it keeps trying to strike after strike_in */
    int chart;           /* MS_FX: chart drawn and timed (8 = the shared one) */
    int has_box;         /* MS_FX: strikes within box (relative) instead of `half` */
    int mine;            /* 1: a mine lying armed, 2: its blast (never misses) */
    int32_t box[4];
} missile_t;

typedef struct {
    int active;
    int32_t x, y;
    int dir;
    float anim_t;
    int asset_idx;
    int mct_idx;         /* index in Scenario.Mct's NPC list, -1 = not from the scenario */
    int32_t mct_id;      /* Scenario.Mct NPC id: scripts target 12000000 + mct_id */
    char name[64];
    int stopped;         /* C_STOP: held for a talk until C_MOVABLE */
    int talking;         /* shows chart 2, the pose of a stopped NPC */
    int act;             /* C_ACTIONREQ: the chart playing, 0 = none */
    int act_loop;        /* it repeats: from frame act_at (-1 = the last) back to act_to */
    int32_t act_at, act_to;
    float pose_t;        /* frame clock of the pose or action, one frame per tick */
} npc_t;

/* A walk-in warp zone, resolved once per scenario load from Scenario.Scs. */
typedef struct {
    int32_t x, y;
    int32_t rect[4];
    char to_id[16];
    int32_t spawn_id;
} portal_t;

typedef struct {
    int open;
    char speaker[64];
    char text[2048];      /* Latin-1, printf directives expanded; "~item~" marks a menu choice */
    int nitems;           /* > 0: the message is a menu */
    int sel;              /* menu item chosen with the keyboard */
    int cancel_item;      /* menu item taken when backing out, -1 = none */
    int line0;            /* first wrapped line on screen */
    int anchored;         /* a speech balloon over (wx, wy) */
    int32_t wx, wy;       /* the speaker's world position */
    int gate;             /* the warp gate's list, drawn as its own window */
} sf_dlg;

typedef struct {
    int active;
    int32_t x, y;
    int32_t rect[4];
    char name[64];
    int is_anim;
    int anim_or_pat;
    float anim_t;
    int asset_idx;
    int32_t mct_id;      /* scripts target 10000000 + mct_id */
    int shown;           /* the object's SHOW flag */
    int usable;          /* clicking it runs a [CHECK] block */
    int32_t trans;       /* SETCHARTRANS opacity, 0..1000 */
    int floor;           /* floor-layer object: drawn under everything else */
    int light;           /* Dark.njp part light + 1 lit around it, -1 = none */
    int forced;          /* ABSOLUTEOBJECTFLAG: f_show / f_mean replace the net flags */
    int f_show, f_mean;
} sobj_t;

/* Floating text a script asks for with MESSAGEBOX; lives one script tick. */
typedef struct {
    int32_t x, y;        /* world position of the character it hangs on */
    int ox, oy;          /* pixel offset */
    char text[96];       /* UTF-8 */
    uint32_t rgb;
    int alpha;           /* 0..1000 */
} label_t;

typedef struct {
    int active;
    int32_t x, y;
    const sf_item *item;
    int32_t amount;      /* gold pieces, for the Gold item */
    sf_econ_state st;    /* this instance: rolled values, durability, identified */
    int model_idx;
    int is_anim;
    float anim_t;
} drop_t;

typedef struct {
    sf_ibn ibn;
    sf_tbd tbd;
    int32_t price_w[SF_ECON_NWEIGHT]; /* Table.Tbd 0x22: what each rolled value adds to the price */
    int has_price_w;
    sf_loot_rng roll_rng;             /* rolls new item instances */
    int has_ibn;
    int has_tbd;
    sf_aid aid;                       /* enemy behaviour (Control.aid) */
    sf_upd hud;                       /* System/Game/Pattern/Bar.njp */
    sf_upd icons[ICON_FILES];         /* Item%04d.njp, indexed by sf_item.icon_file */
    int has_hud, has_icons[ICON_FILES];
    sf_upd compass;                   /* Player/Common/compasses.Njp */
    sf_caf compass_caf;               /* ... and compasses.Caf: how it unfolds */
    int has_compass;
    sf_upd cursor;                    /* System/Common/Pattern/System.njp */
    int has_cursor;
    sf_upd status;                    /* Status.njp: the item window's art */
    int has_status;
    sf_upd dark;                      /* Dark.njp: the darkness and its lights */
    int has_dark;
    sf_upd magic_icon, magic_bar;     /* MagicIcon.njp (26 px) and MagicBarIcon.njp (16 px) */
    int has_magic;
    char_assets powerup, unlock;      /* Player/Common: engine animations 500 and 502 */
    char gamedir[1536];
    char_assets models[MAX_ITEM_MODELS];
    int model_state[MAX_ITEM_MODELS]; /* 0=unloaded, 1=ok, -1=err */
} sf_item_bank;

/* What one shop has for sale; INITTRADE fills it, TRADE opens it. */
typedef struct {
    const sf_item *stock[MAX_STOCK];
    sf_econ_state st[MAX_STOCK];
    int n;
} sf_shop;

/* Where a carried item sits, as a save stores it. */
typedef struct {
    int list;                /* 0 = backpack, 1 = belt, SPEC_LIST0 + n = special list n,
                                STORE_LIST0 + n = storage tab n, WH_LIST = the warehouse */
    int gx, gy;
} sf_cell;

typedef struct {
    const sf_item *eq[SF_PSTAT_NEQUIP];      /* SF_EQUIP_* slots, the save's order */
    sf_econ_state eq_st[SF_PSTAT_NEQUIP];
    const sf_item *bag[MAX_BAG];             /* backpack and belt; gold is kept apart */
    sf_econ_state bag_st[MAX_BAG];
    sf_cell bag_at[MAX_BAG];
    int bag_count;
    int scroll;              /* first bag row shown in the panel */
    int32_t level;           /* for the equip requirement */
    int open;
    int32_t gold;        /* shown in the panel; sf_game.gold is the live value */
    int32_t atk, def;    /* shown in the panel: the effective values */
    sf_shop *shop;       /* the shop window on screen, NULL = none */
    const int32_t *price_w; /* price weights, NULL = not loaded */
    int shop_scroll;
    const sf_item_bank *bank; /* for the window's art; NULL = the text list */
    int sheet_open;           /* the STATUS window, left half */
    const int32_t *eff;       /* its values: the character's effective block */
    const int32_t *aff;       /* the eight affinities (elemental levels) */
    sf_pstat *ps;             /* class, sex and mines carried */
    char hero[32];
    int exp_pm;               /* experience towards the next level, per mille */
    int store_open;           /* the storage window, left half */
    int store_tab;
    const int32_t *store_ok;  /* EXSTRGn: tab n is usable when non-zero */
    int magic_open;           /* the MAGIC window: the STATUS window's other tab */
    int magic_page;           /* six spells a page, four pages */
    int magic_drag;           /* spell on the cursor, -1 = none */
    int special_open;         /* the SPECIAL ITEM window, in the item window's place */
    int sel_spell;            /* what a right click casts, -1 = the plain attack */
    int power_ready, power_on, power_flash; /* Increased-Power Mode, for the bar */
    int running;              /* WALK vs RUN toggle for the bar's RUN/WALK buttons */
    int unlock_on;            /* SETUNLOCKSW: the lock animation plays on the player */
    int tick;                 /* 33 ms ticks, for blinking and the two animations */
    /* The item on the cursor: a left click lifts one and puts it down. */
    const sf_item *held;      /* NULL = the hand is empty */
    sf_econ_state held_st;
    sf_shop *held_shop;       /* lifted off this shop's shelf and not paid for yet */
    int store_wh;             /* the storage window shows the warehouse, not the tabs */
    int tip_rest, tip_tick, tip_mx, tip_my; /* ticks the cursor has rested on an item */
    uint64_t dbl_ms;          /* previous left click on an item slot for double-click */
    int dbl_x, dbl_y, dbl_src, dbl_a, dbl_b;
} sf_inv;

typedef struct {
    SDL_AudioDeviceID dev;
    SDL_AudioStream *bgm_stream;
    sf_voc bgm;
    int bgm_index;
    sf_voc sfx;
    SDL_AudioStream *sfx_streams[8];
    int sfx_next;
    int muted;
    float bgm_vol;
    float sfx_vol;
    int vol_open;
    int vol_sel;
    int vol_drag;
} sf_audio;

typedef struct {
    sf_map map;
    sf_nav nav;
    sf_mct mct;
    int has_mct;
    sf_scs scs;
    int has_scs;
    portal_t portals[MAX_PORTALS];
    int nportals;
    char scenario_id[32];
    char map_name[64];
    char area_name[128];

    char_assets enemy_cache[MAX_CACHE];
    int n_enemy_cache;
    char_assets npc_cache[MAX_CACHE];
    int n_npc_cache;
    char_assets obj_cache[MAX_CACHE];
    int n_obj_cache;
    char_assets opt_cache[MAX_OPT_CACHE]; /* Character/Option: missiles and effects */
    int n_opt_cache;
    missile_t missiles[MAX_MISSILES];
    int arrow_asset;     /* opt_cache entry of the player's bowgun bolt, -1 = none */

    enemy_t enemies[MAX_ENEMIES];
    npc_t npcs[MAX_NPCS];
    sobj_t sobjs[MAX_SOBJS];
    drop_t drops[MAX_DROPS];
    label_t labels[MAX_LABELS];
    int nlabels;
} sf_world;

/* The companion at the player's side. */
typedef struct {
    int active;
    int kind;            /* row of table 60 */
    char_assets ca;      /* Character/PARTNER/<folder> */
    sf_partner_look look;
    sf_partner_stats st;  /* its table values plus the player's gear */
    int32_t gear[9];      /* what the player's worn gear adds: HP, then the eight combat values */
    int32_t hp;           /* 0 = knocked out (save stat 77 set) */
    int32_t x, y;
    int dir, anim, hit_done, target;
    float anim_t;
    int passive;           /* SPACE: Inactive, picks no fights */
} partner_t;

/* What the scenario scripts see and change. */

/* One streak of SETTINGRAIN, in screen pixels. */
typedef struct {
    int age, x, speed, len, alpha;
    float dx, dy;             /* unit step along its fall */
} rain_t;
enum { MAX_RAIN = 2048 };

typedef struct {
    sf_world *w;
    sf_item_bank *items;
    sf_inv *inv;
    sf_dlg *dlg;
    const sf_i18n *i18n;
    unsigned *rng;
    sf_scr vm;
    int has_vm;
    sf_scr_globals globals;   /* quest/save/warp variables, kept across scenarios */
    int32_t gold, level, sex;
    int32_t entry_spawn;      /* spawn id the current scenario was entered at */
    int32_t px, py;           /* player position */
    int talk_serial;          /* counts the boxes the scripts have opened */
    int warp_pending;         /* a script asked for CHANGESCENARIO */
    int32_t warp_scen, warp_spawn;
    uint8_t *zone_muted;      /* per Scenario.Mct object: the player arrived inside its zone */
    int nzones;
    uint8_t *enemy_dead;      /* per Scenario.Mct enemy */
    int nenemy_dead;
    float tick_acc;           /* time owed to the script tick */
    int heal_pending;         /* a script asked for HEALLIFE */
    sf_audio *au;             /* for PLAYSOUND; NULL = silent */
    int gate_open;            /* the box on screen is the warp gate's list */
    int gate_row[DLG_MAX_LINES]; /* Table.Tbd 40 row of each entry listed */
    sf_shop shops[MAX_SHOPS];
    sf_combat_tables ct;      /* damage and experience curves (Table.Tbd) */
    sf_rng crng;              /* combat rolls */
    sf_pstat ps;              /* the character sheet: base values, as a save stores them */
    int32_t eff[SF_PSTAT_NSTATS]; /* base + worn gear; rebuilt by game_player_stats */
    int32_t aff[SF_PSTAT_NAFFINITY]; /* affinities, which are also the elemental levels by element */
    int32_t exp, kills;
    int level_up;             /* just levelled: the main loop refills HP */
    sf_loot_rng loot_rng;     /* the engine's generator, for stock and drops */
    int loot_seeded;
    int kill_by_spell;        /* the kill being counted was a spell's */
    int mine_cooldown;    /* ticks before another mine can be laid */
    /* Increased-Power Mode: kills charge it, P spends the charge. */
    int power_charge, power_ticks, power_flash;
    int walk_step, atk_step;  /* the character's speed steps (0..9) */
    int unlock_sw;            /* SETUNLOCKSW's value, good for one script tick */
    /* Spells that stay on (their cast level; 0 = off), all paid for with MP
     * and all dropped when MP reaches 0. */
    int buff_moon, buff_berserk, buff_eshield, buff_mshield, buff_counter;
    int32_t mp_drain_acc; /* MP drained, in 1/10000 of a point */
    int drain_tick;
    int kill_by_partner;   /* the blow being settled is the companion's */
    partner_t partner;
    /* SETTINGRAIN: a batch starts on the next tick, then falls off screen. */
    int rain_batch;
    uint8_t rain_rgb[3];
    int nrain;
    rain_t rain[MAX_RAIN];
    /* STARTVISUAL: a full-screen picture that holds the world still. */
    int vis_len;              /* ticks before input counts; -1 = none on screen */
    int vis_id, vis_tick, vis_page, vis_click, vis_loaded;
    float vis_acc;
    sf_upd vis_upd;
    /* STARTCARDGAME: blackjack against the house, holding the world too.
     * The fields follow the engine's: a 15-tick step per card. */
    int card_on, card_t, card_dealt, card_fly, card_pending, card_house_done, card_stood;
    int card_end, card_result, card_click, card_loaded;
    float card_acc;
    sf_card_table card;
    sf_upd card_upd;
    sf_upd wait_icon;         /* WaitIcon.njp: the pictures' "next" marker */
    int has_wait_icon;
    /* The automap (N): Scenario/<id>/Scenario.njp under the explored mask. */
    sf_msk mask;
    int32_t mask_scen;        /* scenario number of `mask`, -1 = none */
    int vanilla_masks;        /* started from the game's own save: its masks apply */
    sf_upd map_pic, map_icon;
    int has_map_pic, has_map_icon, map_open, map_sx, map_sy, map_tick;
    int map_persist;          /* the interactive game: masks are written back */
    float map_acc;
    int32_t map_last_x, map_last_y;
    const char *gamedir;      /* for effects loaded on first use */
    const int *php, *php_max; /* the player's HP, which the main loop keeps; NULL = full */
    int talk_window;          /* window of the last talk: 0 normal, 1 the partner's */
    int32_t gate_id;          /* WARPGATE's operand, for DELETEWARPGATE */
    /* DRAWQUESTNAME: a mission's name over the bar for quest_flash ticks. */
    int quest_flash;
    int32_t quest_shown;
} sf_game;

/* ---- Tiny 5x7 bitmap font for HUD and Volume Menu ---- */

static const uint8_t *glyph5x7(char ch) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    static const uint8_t sp[7] = {0};
    static const uint8_t digits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* 0 */
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* 1 */
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /* 2 */
        {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}, /* 3 */
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* 4 */
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* 5 */
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* 6 */
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* 7 */
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* 8 */
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* 9 */
    };
    static const uint8_t alpha[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /* A */
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* B */
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* C */
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /* D */
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* E */
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* F */
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* G */
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* H */
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* I */
        {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, /* J */
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* K */
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* L */
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* M */
        {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, /* N */
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* O */
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* P */
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* Q */
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* R */
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /* S */
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* T */
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* U */
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /* V */
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /* W */
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* X */
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, /* Y */
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* Z */
    };
    static const uint8_t sym[10][7] = {
        {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, /* - */
        {0x00,0x04,0x04,0x00,0x04,0x04,0x00}, /* : */
        {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, /* % */
        {0x01,0x02,0x02,0x04,0x08,0x08,0x10}, /* / */
        {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, /* [ */
        {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, /* ] */
        {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, /* . */
        {0x04,0x04,0x08,0x00,0x00,0x00,0x00}, /* ' */
        {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* + */
        {0x00,0x00,0x11,0x0A,0x04,0x00,0x00}, /* _ -> v */
    };
    static const uint8_t punct[7][7] = {
        {0x00,0x00,0x00,0x00,0x0C,0x04,0x08}, /* , */
        {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* ! */
        {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, /* ? */
        {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* ( */
        {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* ) */
        {0x0A,0x0A,0x0A,0x00,0x00,0x00,0x00}, /* " */
        {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, /* ; */
    };
    if (ch >= '0' && ch <= '9') return digits[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return alpha[ch - 'A'];
    switch (ch) {
    case '-': return sym[0];
    case ':': return sym[1];
    case '%': return sym[2];
    case '/': return sym[3];
    case '[': return sym[4];
    case ']': return sym[5];
    case '.': return sym[6];
    case '\'': return sym[7];
    case '+': return sym[8];
    case ',': return punct[0];
    case '!': return punct[1];
    case '?': return punct[2];
    case '(': return punct[3];
    case ')': return punct[4];
    case '"': return punct[5];
    case ';': return punct[6];
    default: return sp;
    }
}

/* Text is handled as Latin-1, one byte per glyph: UTF-8 input (config, lang
 * files) is decoded to it, and the font draws accented letters as the base
 * glyph plus a diacritic in the rows above (or below, for the cedilla). */
static unsigned char next_latin1(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    if (s[0] < 0x80) { *p += 1; return s[0]; }
    if ((s[0] == 0xC2 || s[0] == 0xC3) && s[1] >= 0x80 && s[1] < 0xC0) {
        *p += 2;
        return (unsigned char)(s[0] == 0xC2 ? s[1] : s[1] + 0x40);
    }
    if (s[0] == 0xE2 && s[1] == 0x80 && s[2] >= 0x80 && s[2] < 0xC0) {
        *p += 3;
        switch (s[2]) {
        case 0x98: case 0x99: return '\'';
        case 0x9C: case 0x9D: return '"';
        case 0x93: case 0x94: return '-';
        case 0xA6: return '.';
        default: return '?';
        }
    }
    (*p)++;
    while (((unsigned char)**p & 0xC0) == 0x80) (*p)++;
    return '?';
}

/* Splits a Latin-1 code into the glyph to draw and its diacritic:
 * '`' grave, '\'' acute, '^' circumflex, '~' tilde, ':' diaeresis, 'o' ring,
 * ',' cedilla, 0 none. */
static char latin1_base(unsigned char c, char *accent) {
    static const char base[33]  = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYPS";
    static const char marks[33] = "`'^~:o.,`'^:`'^:.~`'^~:..`'^:'..";
    *accent = 0;
    if (c < 0x80) return (char)c;
    if (c >= 0xC0) {
        int i = c & 0x1F;
        if (c == 0xF7) return '/';
        if (c == 0xFF) { *accent = ':'; return 'Y'; }
        if (marks[i] != '.') *accent = marks[i];
        return base[i];
    }
    switch (c) {
    case 0xA0: return ' ';
    case 0xA1: return '!';
    case 0xBF: return '?';
    case 0xAA: return 'A';
    case 0xBA: return 'O';
    case 0xAB: case 0xBB: return '"';
    default: return '?';
    }
}

static const uint8_t LOWER[26][7] = {
    {0,0,0x0E,0x01,0x0F,0x11,0x0F}, {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E},
    {0,0,0x0E,0x10,0x10,0x11,0x0E}, {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F},
    {0,0,0x0E,0x11,0x1F,0x10,0x0E}, {0x06,0x08,0x1E,0x08,0x08,0x08,0x08},
    {0x0F,0x11,0x11,0x11,0x0F,0x01,0x0E}, {0x10,0x10,0x1E,0x11,0x11,0x11,0x11},
    {0x04,0,0x0C,0x04,0x04,0x04,0x0E}, {0x02,0,0x06,0x02,0x02,0x12,0x0C},
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E},
    {0,0,0x1A,0x15,0x15,0x15,0x15}, {0,0,0x1E,0x11,0x11,0x11,0x11},
    {0,0,0x0E,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x1E,0x10,0x10},
    {0x0F,0x11,0x11,0x11,0x0F,0x01,0x01}, {0,0,0x16,0x19,0x10,0x10,0x10},
    {0,0,0x0F,0x10,0x0E,0x01,0x1E}, {0x08,0x08,0x1E,0x08,0x08,0x09,0x06},
    {0,0,0x11,0x11,0x11,0x13,0x0D}, {0,0,0x11,0x11,0x11,0x0A,0x04},
    {0,0,0x11,0x11,0x15,0x15,0x0A}, {0,0,0x11,0x0A,0x04,0x0A,0x11},
    {0x11,0x11,0x11,0x11,0x0F,0x01,0x0E}, {0,0,0x1F,0x02,0x04,0x08,0x1F},
};

static void draw_glyph(sf_surface *s, int x, int y, unsigned char code, uint32_t col) {
    char accent;
    const uint8_t *g = glyph5x7(latin1_base(code, &accent));
    uint8_t rows[11] = {0}; /* rows[0..1] above the glyph, [2..8] glyph, [9..10] below */
    int lower = (code >= 'a' && code <= 'z') || (code >= 0xE0 && code != 0xF7);
    int base = latin1_base(code, &accent) | 32;
    if (lower && base >= 'a' && base <= 'z') g = LOWER[base - 'a'];
    int drop = lower && (base == 'g' || base == 'p' || base == 'q' || base == 'y') ? 2 : 0;
    for (int r = 0; r < 7; r++) rows[2 + drop + r] = g[r];
    switch (accent) {
    case '`':  rows[0] = 0x08; rows[1] = 0x04; break;
    case '\'': rows[0] = 0x02; rows[1] = 0x04; break;
    case '^':  rows[0] = 0x04; rows[1] = 0x0A; break;
    case '~':  rows[0] = 0x0D; rows[1] = 0x16; break;
    case ':':  rows[1] = 0x0A; break;
    case 'o':  rows[0] = 0x0E; rows[1] = 0x0A; break;
    case ',':  rows[9] = 0x04; rows[10] = 0x08; break;
    default: break;
    }
    /* small letters leave two rows free at the top: bring the mark down */
    if (lower && accent && accent != ',') {
        rows[2] = rows[0]; rows[3] = rows[1];
        rows[0] = rows[1] = 0;
    }
    for (int r = 0; r < 11; r++) {
        /* accent rows sit at y-3, y-2 (one clear row above the caps); the
         * cedilla hangs directly under the baseline at y+7, y+8 */
        int yy = r < 2 ? y - 3 + r : y - 2 + r;
        if (yy < 0 || yy >= s->h || !rows[r]) continue;
        for (int c = 0; c < 5; c++) {
            if (!(rows[r] & (0x10 >> c))) continue;
            int xx = x + c;
            if (xx >= 0 && xx < s->w) s->px[yy * s->pitch + xx] = col;
        }
    }
}

static int text_px_width(const char *txt) {
    int count = 0;
    const char *p = txt;
    while (*p) {
        (void)next_latin1(&p);
        count++;
    }
    return count > 0 ? count * 6 - 1 : 0;
}

/* Draws UTF-8 text. */
static void draw_text(sf_surface *s, int x, int y, const char *txt, uint32_t col) {
    const char *p = txt;
    while (*p) {
        draw_glyph(s, x, y, next_latin1(&p), col);
        x += 6;
    }
}

/* ---- Audio helpers ---- */

static SDL_AudioSpec audio_spec_for_clip(const sf_voc_clip *c) {
    SDL_AudioSpec spec;
    spec.format = c->bits == 16 ? SDL_AUDIO_S16 : SDL_AUDIO_U8;
    spec.channels = (int)c->channels;
    spec.freq = (int)c->sample_rate;
    return spec;
}

static void audio_load_bgm(sf_audio *au, const char *gamedir, int idx) {
    if (!au->dev || idx < 0 || idx > 6) return;
    if (au->bgm_stream) {
        SDL_DestroyAudioStream(au->bgm_stream);
        au->bgm_stream = NULL;
    }
    sf_voc_free(&au->bgm);
    au->bgm_index = idx;

    char dir[1536], file[64], path[2048];
    snprintf(dir, sizeof dir, "%s/System/Game/Music", gamedir);
    snprintf(file, sizeof file, "BGM%02d.Voc", idx);
    if (!sf_path_ci(path, sizeof path, dir, file) || sf_voc_load(&au->bgm, path) != 0 || au->bgm.count <= 0)
        return;

    const sf_voc_clip *c = &au->bgm.clips[0];
    SDL_AudioSpec spec = audio_spec_for_clip(c);
    au->bgm_stream = SDL_CreateAudioStream(&spec, NULL);
    if (!au->bgm_stream) return;
    SDL_SetAudioStreamGain(au->bgm_stream, au->bgm_vol);
    SDL_BindAudioStream(au->dev, au->bgm_stream);
    SDL_PutAudioStreamData(au->bgm_stream, c->pcm, (int)c->size);
}

static void audio_init(sf_audio *au, float bgm_vol, float sfx_vol) {
    memset(au, 0, sizeof *au);
    au->bgm_vol = bgm_vol;
    au->sfx_vol = sfx_vol;
}

static void audio_open(sf_audio *au, const char *gamedir, int bgm_idx) {
    au->dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, NULL);
    if (!au->dev) return;

    char dir[1536], path[2048];
    snprintf(dir, sizeof dir, "%s/System/Game/Voice", gamedir);
    if (sf_path_ci(path, sizeof path, dir, "Voice00.Voc"))
        sf_voc_load(&au->sfx, path);
    audio_load_bgm(au, gamedir, bgm_idx);
}

static void audio_set_bgm_vol(sf_audio *au, float v) {
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    au->bgm_vol = v;
    if (au->bgm_stream) SDL_SetAudioStreamGain(au->bgm_stream, au->bgm_vol);
}

static void audio_set_sfx_vol(sf_audio *au, float v) {
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    au->sfx_vol = v;
}

static void audio_update_bgm(sf_audio *au) {
    if (!au->dev || au->muted || !au->bgm_stream || au->bgm.count <= 0) return;
    const sf_voc_clip *c = &au->bgm.clips[0];
    if (SDL_GetAudioStreamQueued(au->bgm_stream) < (int)(c->size / 2))
        SDL_PutAudioStreamData(au->bgm_stream, c->pcm, (int)c->size);
}

static void audio_play_sfx(sf_audio *au, int id, float gain) {
    if (!au->dev || au->muted || au->sfx_vol <= 0.001f || id < 0 || id >= au->sfx.count) return;
    const sf_voc_clip *c = &au->sfx.clips[id];
    if (!c->pcm || c->size == 0) return;

    int s = au->sfx_next;
    au->sfx_next = (au->sfx_next + 1) & 7;
    if (au->sfx_streams[s]) {
        SDL_DestroyAudioStream(au->sfx_streams[s]);
        au->sfx_streams[s] = NULL;
    }
    SDL_AudioSpec spec = audio_spec_for_clip(c);
    SDL_AudioStream *st = SDL_CreateAudioStream(&spec, NULL);
    if (!st) return;
    SDL_SetAudioStreamGain(st, gain * au->sfx_vol);
    SDL_BindAudioStream(au->dev, st);
    SDL_PutAudioStreamData(st, c->pcm, (int)c->size);
    SDL_FlushAudioStream(st);
    au->sfx_streams[s] = st;
}

static void audio_toggle_mute(sf_audio *au) {
    au->muted ^= 1;
    if (!au->dev) return;
    if (au->muted) SDL_PauseAudioDevice(au->dev);
    else SDL_ResumeAudioDevice(au->dev);
}

static void audio_free(sf_audio *au) {
    for (int i = 0; i < 8; i++)
        if (au->sfx_streams[i]) SDL_DestroyAudioStream(au->sfx_streams[i]);
    if (au->bgm_stream) SDL_DestroyAudioStream(au->bgm_stream);
    if (au->dev) SDL_CloseAudioDevice(au->dev);
    sf_voc_free(&au->bgm);
    sf_voc_free(&au->sfx);
    memset(au, 0, sizeof *au);
}

/* ---- Character asset loading ---- */

static int load_char(const char *dir, const char *base, char_assets *out) {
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

static void free_char(char_assets *a) {
    if (!a->loaded) return;
    sf_caf_free(&a->caf);
    sf_upd_free(&a->sprites);
    if (a->has_shadow) sf_upd_free(&a->shadow);
    memset(a, 0, sizeof *a);
}

static int get_enemy_asset(sf_world *w, const char *gamedir, int32_t char_id) {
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
static int get_opt_asset(sf_world *w, const char *gamedir, int32_t id) {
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

static void item_bank_init(sf_item_bank *b, const char *gamedir) {
    memset(b, 0, sizeof *b);
    snprintf(b->gamedir, sizeof b->gamedir, "%s", gamedir);
    char pdir[1600], path[2048];
    snprintf(pdir, sizeof pdir, "%s/System/Game/Parameter", gamedir);
    if (sf_path_ci(path, sizeof path, pdir, "Item.Ibn") && sf_ibn_load(&b->ibn, path) == 0)
        b->has_ibn = 1;
    if (sf_path_ci(path, sizeof path, pdir, "Table.Tbd") && sf_tbd_load(&b->tbd, path) == 0)
        b->has_tbd = 1;
    if (sf_path_ci(path, sizeof path, pdir, "Control.aid") && sf_aid_load(&b->aid, path) != 0)
        fprintf(stderr, "cannot read %s: enemies use the fallback behaviour\n", path);
    char gdir[1600];
    snprintf(gdir, sizeof gdir, "%s/System/Game/Pattern", gamedir);
    b->has_hud = sf_path_ci(path, sizeof path, gdir, "Bar.njp") && sf_upd_load(&b->hud, path) == 0;
    b->has_status = sf_path_ci(path, sizeof path, gdir, "Status.njp") &&
                    sf_upd_load(&b->status, path) == 0;
    b->has_dark = sf_path_ci(path, sizeof path, gdir, "Dark.njp") &&
                  sf_upd_load(&b->dark, path) == 0;
    char sdir[1600];
    snprintf(sdir, sizeof sdir, "%s/System/Common/Pattern", gamedir);
    b->has_cursor = sf_path_ci(path, sizeof path, sdir, "System.njp") &&
                    sf_upd_load(&b->cursor, path) == 0 && b->cursor.npatterns > 0;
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
    sf_loot_seed(&b->roll_rng, 0x5F0A17u);
}

static void item_bank_free(sf_item_bank *b) {
    for (int i = 0; i < MAX_ITEM_MODELS; i++) free_char(&b->models[i]);
    if (b->has_ibn) sf_ibn_free(&b->ibn);
    if (b->has_tbd) sf_tbd_free(&b->tbd);
    sf_aid_free(&b->aid);
    if (b->has_hud) sf_upd_free(&b->hud);
    if (b->has_status) sf_upd_free(&b->status);
    if (b->has_dark) sf_upd_free(&b->dark);
    if (b->has_cursor) sf_upd_free(&b->cursor);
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

static const sf_item *find_item_named(const sf_ibn *ibn, sf_item_cat cat, const char *name) {
    for (int i = 0; i < ibn->count; i++) {
        if (ibn->items[i].cat == cat && ibn->items[i].name && strcmp(ibn->items[i].name, name) == 0)
            return &ibn->items[i];
    }
    return NULL;
}

static const sf_item *pick_random_loot(const sf_item_bank *b, unsigned *rng) {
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
    *rng = *rng * 1664525u + 1013904223u;
    int pick = (int)((*rng >> 16) % (unsigned)matches);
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

/* ---- Item instances (src/core/econ.c does the arithmetic) ---- */

static sf_econ_kind item_kind(const sf_item *it) {
    return (sf_econ_kind){ (int32_t)it->cat, it->id, it->rarity, it->price, it->price_fixed,
                           it->durability };
}

static int roll_rand(void *user) { return sf_loot_rand(user); }

/* A new instance of `it`, rolled the way the engine creates one. */
static void item_roll(sf_item_bank *b, const sf_item *it, sf_econ_state *st) {
    sf_econ_kind k = item_kind(it);
    if (it->cat <= SF_ITEM_ACCESSORY) sf_econ_state_roll(st, &k, it->attr, it->elem, roll_rand, &b->roll_rng);
    else sf_econ_state_init(st, &k);
}

static int32_t item_buy_price(const sf_item *it, const sf_econ_state *st, const int32_t *w) {
    sf_econ_kind k = item_kind(it);
    int32_t v = sf_econ_buy_price(&k, st, w);
    return v > 0 ? v : 1;
}

static int32_t item_sell_price(const sf_item *it, const sf_econ_state *st, const int32_t *w) {
    sf_econ_kind k = item_kind(it);
    return sf_econ_can_sell(&k, st, w) ? sf_econ_sell_price(&k, st, w) : 0;
}

/* The name the player sees: an unidentified item goes by its base name. */
static const char *item_label(const sf_item *it, const sf_econ_state *st) {
    if (!it) return "-";
    if (st && !st->identified && it->base_name && it->base_name[0]) return it->base_name;
    return it->name ? it->name : "?";
}

/* ---- The backpack and belt grids ---- */

static int item_w(const sf_item *it) { return it->inv_w > 0 ? it->inv_w : 1; }
static int item_h(const sf_item *it) { return it->inv_h > 0 ? it->inv_h : 1; }

/* Gold lies in the backpack in piles of at most 10000, one cell each. */
static int gold_piles(int32_t gold) {
    return gold <= 0 ? 0 : (int)((gold - 1) / SF_ECON_GOLD_PILE) + 1;
}

/* Size of a list's grid. */
static void grid_dims(int list, int *w, int *h) {
    if (list >= STORE_LIST0) { *w = STORE_W; *h = STORE_H; }
    else if (list >= SPEC_LIST0) { *w = PACK_W; *h = list == SPEC_LIST0 || list == SPEC_LIST0 + 3 ? 2 : 1; }
    else if (list == 1) { *w = BELT_W; *h = BELT_H; }
    else { *w = PACK_W; *h = PACK_H; }
}

/* used[] is sized for the largest grid; only the list's own cells are set. */
static void inv_occupancy(const sf_inv *inv, int list, uint8_t used[STORE_H][PACK_W]) {
    int gw, gh;
    grid_dims(list, &gw, &gh);
    memset(used, 0, STORE_H * PACK_W);
    for (int i = 0; i < inv->bag_count; i++) {
        if (inv->bag_at[i].list != list) continue;
        for (int y = inv->bag_at[i].gy; y < inv->bag_at[i].gy + item_h(inv->bag[i]); y++)
            for (int x = inv->bag_at[i].gx; x < inv->bag_at[i].gx + item_w(inv->bag[i]); x++)
                if (x >= 0 && x < gw && y >= 0 && y < gh) used[y][x] = 1;
    }
}

/* First free w x h spot in a list's grid. Returns 1 and the spot. */
static int grid_find(const sf_inv *inv, int list, int w, int h, int *gx, int *gy) {
    uint8_t used[STORE_H][PACK_W];
    int gw, gh;
    grid_dims(list, &gw, &gh);
    inv_occupancy(inv, list, used);
    for (int y = 0; y + h <= gh; y++)
        for (int x = 0; x + w <= gw; x++) {
            int hit = 0;
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++) hit |= used[y + j][x + i];
            if (!hit) { *gx = x; *gy = y; return 1; }
        }
    return 0;
}

/* First free w x h spot in the backpack that still leaves `keep` free cells
 * for the gold. Returns 1 and the spot. */
static int pack_find(const sf_inv *inv, int w, int h, int keep, int *gx, int *gy) {
    uint8_t used[STORE_H][PACK_W];
    inv_occupancy(inv, 0, used);
    int nfree = 0;
    for (int y = 0; y < PACK_H; y++)
        for (int x = 0; x < PACK_W; x++) nfree += !used[y][x];
    if (nfree < w * h + keep) return 0;
    for (int x = 0; x + w <= PACK_W; x++) /* the engine fills the backpack column by column */
        for (int y = 0; y + h <= PACK_H; y++) {
            int hit = 0;
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++) hit |= used[y + j][x + i];
            if (!hit) { *gx = x; *gy = y; return 1; }
        }
    return 0;
}

/* Whether the backpack has cells for this much gold. */
static int pack_holds_gold(const sf_inv *inv, int32_t gold) {
    uint8_t used[STORE_H][PACK_W];
    inv_occupancy(inv, 0, used);
    int nfree = 0;
    for (int y = 0; y < PACK_H; y++)
        for (int x = 0; x < PACK_W; x++) nfree += !used[y][x];
    return gold_piles(gold) <= nfree;
}

static int inv_put(sf_inv *inv, const sf_item *it, const sf_econ_state *st, sf_cell at) {
    if (!it || inv->bag_count >= MAX_BAG) return 0;
    inv->bag[inv->bag_count] = it;
    inv->bag_st[inv->bag_count] = *st;
    inv->bag_at[inv->bag_count++] = at;
    return 1;
}

/* Puts an item in the first backpack spot it fits. A special item (Item.Ibn
 * names its list and cell) goes there instead; a second one of a kind is
 * taken and not kept (the engine's SETITEMDIRECT; a guess for pickups). */
static int inv_add(sf_inv *inv, const sf_item *it, const sf_econ_state *st) {
    sf_cell at = { 0, 0, 0 };
    if (it && it->key_slot >= 0 && it->key_slot < NSPEC) {
        at = (sf_cell){ SPEC_LIST0 + it->key_slot, it->key_x, it->key_y };
        for (int i = 0; i < inv->bag_count; i++)
            if (inv->bag[i] == it && inv->bag_at[i].list == at.list) return 1;
        return inv_put(inv, it, st, at);
    }
    if (!it || !pack_find(inv, item_w(it), item_h(it), gold_piles(inv->gold), &at.gx, &at.gy))
        return 0;
    return inv_put(inv, it, st, at);
}

static void inv_remove(sf_inv *inv, int idx) {
    if (idx < 0 || idx >= inv->bag_count) return;
    for (int i = idx; i + 1 < inv->bag_count; i++) {
        inv->bag[i] = inv->bag[i + 1];
        inv->bag_st[i] = inv->bag_st[i + 1];
        inv->bag_at[i] = inv->bag_at[i + 1];
    }
    inv->bag_count--;
}

/* The equipment slot an item goes to, or -1 if it is not worn. */
static int equip_slot_of(const sf_inv *inv, const sf_item *it) {
    if (it->cat == SF_ITEM_WEAPON) return SF_EQUIP_WEAPON;
    if (it->cat == SF_ITEM_ARMOR) {
        static const int by_subtype[4] = { SF_EQUIP_HEAD, SF_EQUIP_BODY, SF_EQUIP_SHIELD,
                                           SF_EQUIP_FEET };
        return it->subtype >= 0 && it->subtype < 4 ? by_subtype[it->subtype] : -1;
    }
    if (it->cat == SF_ITEM_ACCESSORY) {
        for (int i = SF_EQUIP_ACCESSORY; i < SF_EQUIP_ACCESSORY + 4; i++)
            if (!inv->eq[i]) return i;
        return SF_EQUIP_ACCESSORY;
    }
    return -1;
}

/* Wears bag entry i; what was in the slot goes back to the backpack. Returns 0
 * if it cannot be worn (unidentified, level too low, no room for the old one). */
static int inv_equip(sf_inv *inv, int i) {
    const sf_item *it = inv->bag[i];
    int slot = equip_slot_of(inv, it);
    if (slot < 0 || !inv->bag_st[i].identified || it->req_level > inv->level) return 0;
    sf_econ_state st = inv->bag_st[i], old_st = inv->eq_st[slot];
    sf_cell at = inv->bag_at[i];
    const sf_item *old = inv->eq[slot];
    inv_remove(inv, i);
    if (old && !inv_add(inv, old, &old_st)) {
        inv_put(inv, it, &st, at);
        return 0;
    }
    inv->eq[slot] = it;
    inv->eq_st[slot] = st;
    return 1;
}

static int inv_unequip(sf_inv *inv, int slot) {
    if (!inv->eq[slot] || !inv_add(inv, inv->eq[slot], &inv->eq_st[slot])) return 0;
    inv->eq[slot] = NULL;
    return 1;
}

/* A new, identified instance of a plain item. */
static void state_plain(const sf_item *it, sf_econ_state *st) {
    sf_econ_kind k = item_kind(it);
    sf_econ_state_init(st, &k);
    st->identified = 1;
}

static void inv_init(sf_inv *inv, const sf_item_bank *b) {
    /* What the engine hands a new character: a Leather Cloth worn, and four
     * each of the two basic potions in the backpack and again in the belt. */
    memset(inv, 0, sizeof *inv);
    inv->magic_drag = inv->sel_spell = -1;
    inv->price_w = b->has_price_w ? b->price_w : NULL;
    inv->level = 1;
    if (!b->has_ibn) return;
    inv->eq[SF_EQUIP_BODY] = sf_ibn_find(&b->ibn, SF_ITEM_ARMOR, 0);
    if (inv->eq[SF_EQUIP_BODY]) state_plain(inv->eq[SF_EQUIP_BODY], &inv->eq_st[SF_EQUIP_BODY]);
    static const int32_t potion[2] = { 0, 10000000 };
    for (int list = 0; list < 2; list++)
        for (int p = 0; p < 2; p++)
            for (int i = 0; i < 4; i++) {
                const sf_item *it = sf_ibn_find(&b->ibn, SF_ITEM_CONSUMABLE, potion[p]);
                if (!it) continue;
                sf_econ_state st;
                state_plain(it, &st);
                inv_put(inv, it, &st, list == 0 ? (sf_cell){ 0, p, i } : (sf_cell){ 1, i, p });
            }
}

/* The item bank entry of a save record, or NULL for one OpenSF keeps as is. */
static const sf_item *save_item(const sf_item_bank *b, const sf_ssv_item *e) {
    if (e->cat < SF_ITEM_WEAPON || e->cat > SF_ITEM_MISC) return NULL;
    return sf_ibn_find(&b->ibn, (sf_item_cat)e->cat, e->id);
}

static int is_gold(const sf_ssv_item *e) { return e->cat == SF_ITEM_MISC && e->id == 0; }

/* Replaces the starter kit with everything an original save carries. */
static void inv_from_save(sf_inv *inv, const sf_item_bank *b, const sf_ssv *sv) {
    int open = inv->open;
    memset(inv, 0, sizeof *inv);
    inv->open = open;
    inv->magic_drag = inv->sel_spell = -1;
    inv->price_w = b->has_price_w ? b->price_w : NULL;
    inv->level = sv->stats[SF_SSV_LEVEL];
    inv->gold = sf_ssv_gold(sv);
    if (!b->has_ibn) return;
    for (int i = 0; i < SF_SSV_NEQUIP && i < SF_PSTAT_NEQUIP; i++) {
        const sf_ssv_item *e = &sv->equip[i];
        const sf_item *it = sv->has_equip[i] ? save_item(b, e) : NULL;
        if (!it) continue;
        sf_econ_kind k = item_kind(it);
        sf_econ_state_decode(&inv->eq_st[i], &k, e->identified, e->data, e->data_len);
        inv->eq[i] = it;
    }
    for (int l = 0; l < 3; l++)
        for (int i = 0; i < sv->lists[l].count; i++) {
            const sf_ssv_item *e = &sv->lists[l].items[i];
            const sf_item *it = (l < 2 && is_gold(e)) ? NULL : save_item(b, e);
            if (!it) continue;
            sf_econ_kind k = item_kind(it);
            sf_econ_state st;
            sf_econ_state_decode(&st, &k, e->identified, e->data, e->data_len);
            inv_put(inv, it, &st, (sf_cell){ l == 2 ? WH_LIST : l, e->gx, e->gy });
        }
    for (int l = 0; l < NSPEC && l < SF_SSV_NSTORE_EXTRA; l++) /* the special-item lists */
        for (int i = 0; i < sv->extra[l].count; i++) {
            const sf_ssv_item *e = &sv->extra[l].items[i];
            const sf_item *it = is_gold(e) ? NULL : save_item(b, e);
            if (!it) continue;
            sf_econ_kind k = item_kind(it);
            sf_econ_state st;
            sf_econ_state_decode(&st, &k, e->identified, e->data, e->data_len);
            inv_put(inv, it, &st, (sf_cell){ SPEC_LIST0 + l, e->gx, e->gy });
        }
    /* The storage tabs; their gold stays in the save untouched. */
    for (int t = 0; t < sv->nstores && t < NSTORES && sv->stores; t++)
        for (int i = 0; i < sv->stores[t].count; i++) {
            const sf_ssv_item *e = &sv->stores[t].items[i];
            const sf_item *it = is_gold(e) ? NULL : save_item(b, e);
            if (!it) continue;
            sf_econ_kind k = item_kind(it);
            sf_econ_state st;
            sf_econ_state_decode(&st, &k, e->identified, e->data, e->data_len);
            inv_put(inv, it, &st, (sf_cell){ STORE_LIST0 + t, e->gx, e->gy });
        }
}

enum { PLAYER_NLAYERS = 32 };

/* 16-entry dye palette from the original's appearance-color table. */
static const int16_t EQUIP_DYE[16][3] = {
    {  800,  250,  250 }, {  950,  850,    0 }, {  550,  850,  250 }, { 1000, 1000, 1000 },
    { 1050,  600,  300 }, { 1050,  750,    0 }, {  400,  600,  400 }, {  750,  750,  750 },
    {  550, 1000,  900 }, {  250,  500,  850 }, {  850,  650, 1000 }, {  500,  500,  500 },
    {  250,  750,  650 }, {  400,  400,  600 }, { 1000,  400,  600 }, {  300,  300,  300 },
};

static void set_equip_layer_tint(int16_t dst[3], const sf_item *it, const sf_econ_state *st) {
    if (st && st->tag >= 0 && st->tag < 16) {
        for (int k = 0; k < 3; k++) dst[k] = EQUIP_DYE[st->tag][k];
    } else {
        for (int k = 0; k < 3; k++) dst[k] = (int16_t)it->equip_tint[k];
    }
}

static uint32_t player_layers(const sf_inv *inv, int panim, uint32_t fallback_wep,
                              int16_t layer_tint[PLAYER_NLAYERS][3]) {
    if (layer_tint) {
        for (int l = 0; l < PLAYER_NLAYERS; l++)
            layer_tint[l][0] = layer_tint[l][1] = layer_tint[l][2] = 1000;
    }
    uint32_t m = (1u << 0) | (1u << 1);
    const sf_item *arm = inv ? inv->eq[SF_EQUIP_BODY] : NULL;
    const sf_item *shd = inv ? inv->eq[SF_EQUIP_SHIELD] : NULL;
    const sf_item *wep = inv ? inv->eq[SF_EQUIP_WEAPON] : NULL;

    if (arm && arm->equip_layer >= 0 && arm->equip_layer < PLAYER_NLAYERS) {
        m |= 1u << arm->equip_layer;
        if (layer_tint)
            set_equip_layer_tint(layer_tint[arm->equip_layer], arm, &inv->eq_st[SF_EQUIP_BODY]);
    }
    int two_handed = wep && (wep->subtype == 1 || wep->subtype == 3 || wep->two_handed != 0);
    if (!two_handed && shd && shd->equip_layer >= 0 && shd->equip_layer < PLAYER_NLAYERS) {
        m |= 1u << shd->equip_layer;
        if (layer_tint)
            set_equip_layer_tint(layer_tint[shd->equip_layer], shd, &inv->eq_st[SF_EQUIP_SHIELD]);
    }
    if (wep) {
        if (wep->equip_layer >= 0 && wep->equip_layer < PLAYER_NLAYERS) {
            m |= 1u << wep->equip_layer;
            if (layer_tint)
                set_equip_layer_tint(layer_tint[wep->equip_layer], wep, &inv->eq_st[SF_EQUIP_WEAPON]);
        }
        if (wep->equip_layer2 >= 0 && wep->equip_layer2 < PLAYER_NLAYERS) {
            m |= 1u << wep->equip_layer2;
            if (layer_tint) {
                for (int k = 0; k < 3; k++)
                    layer_tint[wep->equip_layer2][k] = (int16_t)wep->equip_tint2[k];
            }
        }
    } else if (fallback_wep > 0 && fallback_wep < PLAYER_NLAYERS) {
        m |= 1u << fallback_wep;
    }
    if (panim == P_ANIM_ATK) {
        m |= 1u << 2;
        if (layer_tint && wep) {
            for (int k = 0; k < 3; k++) layer_tint[2][k] = (int16_t)wep->trail_tint[k];
        }
    }
    return m;
}

static void trim_name(char *dst, size_t dst_sz, const char *src) {
    while (*src == ' ') src++;
    size_t n = strlen(src);
    while (n && src[n - 1] == ' ') n--;
    if (n >= dst_sz) n = dst_sz - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

/* ---- Drawing & navigation helpers ---- */

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb) return 0;
        a++; b++;
    }
    return *a == *b;
}

static int ci_starts_with(const char *s, const char *prefix) {
    while (*prefix) {
        char cs = (*s >= 'A' && *s <= 'Z') ? (char)(*s + 32) : *s;
        char cp = (*prefix >= 'A' && *prefix <= 'Z') ? (char)(*prefix + 32) : *prefix;
        if (cs != cp) return 0;
        s++; prefix++;
    }
    return 1;
}

static void fill_rect(sf_surface *s, int x, int y, int w, int h, uint32_t col) {
    for (int yy = y; yy < y + h; yy++) {
        if (yy < 0 || yy >= s->h) continue;
        uint32_t *row = s->px + (long)yy * s->pitch;
        for (int xx = x; xx < x + w; xx++) {
            if (xx < 0 || xx >= s->w) continue;
            row[xx] = col;
        }
    }
}

static void stroke_rect(sf_surface *s, int x, int y, int w, int h, uint32_t col) {
    fill_rect(s, x, y, w, 1, col);
    fill_rect(s, x, y + h - 1, w, 1, col);
    fill_rect(s, x, y, 1, h, col);
    fill_rect(s, x + w - 1, y, 1, h, col);
}

static void draw_diamond(sf_surface *s, int cx, int cy, int r, uint32_t col) {
    for (int d = -r; d <= r; d++) {
        int off = r - (d < 0 ? -d : d);
        int y = cy + d;
        if (y < 0 || y >= s->h) continue;
        int x1 = cx - off, x2 = cx + off;
        if (x1 >= 0 && x1 < s->w) s->px[y * s->pitch + x1] = col;
        if (x2 >= 0 && x2 < s->w) s->px[y * s->pitch + x2] = col;
    }
}

static void draw_nav_overlay(sf_surface *s, const sf_map *m, const sf_nav *nav,
                             int cam_x, int cam_y) {
    const sf_gnd *g = &m->gnd;
    if (!g->judge) return;
    static const uint32_t tint[4] = { 0, 0xFF3030FF, 0xFFFF3030, 0xFFFFFF00 };
    for (int y = 0; y < s->h; y++)
        for (int x = 0; x < s->w; x++) {
            int jx, jy;
            sf_gnd_pixel_to_judge(g, cam_x + x, cam_y + y, &jx, &jy);
            int lx = jx - g->judge_x0, ly = jy - g->judge_y0;
            if (lx < 0 || ly < 0 || lx >= g->judge_w || ly >= g->judge_h) continue;
            uint16_t v = g->judge[ly * g->judge_w + lx];
            uint8_t blk = nav->blocked[ly * nav->w + lx];
            if (!v && !blk) continue;
            uint32_t *p = &s->px[y * s->pitch + x];
            uint32_t t = v == 0 ? 0xFF8020C0u : (v < 4 ? tint[v] : 0xFFFFFFFFu);
            *p = 0xFF000000u | (((*p & 0xFEFEFE) >> 1) + ((t & 0xFEFEFE) >> 1));
        }
}

static int step_toward(const sf_nav *nav, double *x, double *y,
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

static int caf_len(const sf_caf *caf, int anim, int dir) {
    if (!caf || anim < 0 || anim >= caf->nanims || dir < 0 || dir >= SF_CAF_CHARTS) return 1;
    int n = sf_caf_chart_length(&caf->anims[anim].charts[dir]);
    return n > 0 ? n : 1;
}

/* The engine lands a blow when the frame just played, or one it skipped
 * since the last check, has a layer-0 cell with status 0x40 (SF_CELL_EVENT);
 * a swing may hold several. Charts without one fall back to `fallback`. */
static int caf_blow(const sf_caf *caf, int anim, int dir, float t0, float t1, float fallback) {
    int from = t0 <= 0.0f ? -1 : (int)t0, to = (int)t1, any = 0, hit = 0;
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

static void spawn_random_bat(const sf_nav *nav, enemy_t *e, int32_t px, int32_t py, unsigned *rng) {
    memset(e, 0, sizeof *e);
    e->mct_idx = -1;
    int pjx, pjy;
    sf_nav_world_to_cell(nav, px, py, &pjx, &pjy);

    for (int tries = 0; tries < 200; tries++) {
        *rng = *rng * 1664525u + 1013904223u;
        int ox = (int)((*rng >> 16) % 15) - 7;
        *rng = *rng * 1664525u + 1013904223u;
        int oy = (int)((*rng >> 16) % 15) - 7;
        if (ox * ox + oy * oy < 9) continue;
        int jx = pjx + ox, jy = pjy + oy;
        if (!sf_nav_cell_walkable(nav, jx, jy)) continue;
        sf_nav_cell_center(nav, jx, jy, &e->x, &e->y);
        e->home_x = e->x;
        e->home_y = e->y;
        e->dir = (int)((*rng >> 20) & 7);
        e->hp = e->max_hp = 35;
        e->state = ST_IDLE;
        e->anim = E_ANIM_IDLE;
        e->active = 1;
        snprintf(e->name, sizeof e->name, "Bat");
        return;
    }
}

/* ---- Scenario & world loading ---- */

static const char *const SCENARIO_LIST[] = {
    "00000000", "00000001", "00000003", "00000004", "00000005", "00000006",
    "00010000", "00010001", "01000000", "01000001", "99000000",
};
enum { NUM_SCENARIOS = (int)(sizeof SCENARIO_LIST / sizeof SCENARIO_LIST[0]) };

static void world_free(sf_world *w) {
    for (int i = 0; i < w->n_enemy_cache; i++) free_char(&w->enemy_cache[i]);
    for (int i = 0; i < w->n_npc_cache; i++) free_char(&w->npc_cache[i]);
    for (int i = 0; i < w->n_obj_cache; i++) free_char(&w->obj_cache[i]);
    for (int i = 0; i < w->n_opt_cache; i++) free_char(&w->opt_cache[i]);
    if (w->has_mct) sf_mct_free(&w->mct);
    if (w->has_scs) sf_scs_free(&w->scs);
    sf_nav_free(&w->nav);
    sf_map_free(&w->map);
    memset(w, 0, sizeof *w);
}

static int world_spawn_drop(sf_world *w, sf_item_bank *ib, const sf_item *it,
                            int32_t x, int32_t y) {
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
        .model_idx = mid, .is_anim = is_anim, .anim_t = 0.0f,
    };
    if (ib) item_roll(ib, it, &w->drops[slot].st);
    else w->drops[slot].st.identified = 1;
    return slot;
}

static int world_load(sf_world *w, sf_item_bank *ib, const char *gamedir, const char *target,
                      int32_t spawn_id, int32_t *out_px, int32_t *out_py, int *out_pdir,
                      int *out_bgm, unsigned *rng) {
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

    /* Choose player spawn. */
    int spawned = 0;
    *out_pdir = 0;
    if (nw.has_mct && nw.mct.nspawns > 0) {
        int pick = 0;
        for (int i = 0; i < nw.mct.nspawns; i++) {
            if (nw.mct.spawns[i].id == spawn_id) { pick = i; break; }
        }
        int jx, jy;
        sf_nav_world_to_cell(&nw.nav, nw.mct.spawns[pick].x, nw.mct.spawns[pick].y, &jx, &jy);
        if (sf_nav_nearest_walkable(&nw.nav, jx, jy, 12, &jx, &jy)) {
            sf_nav_cell_center(&nw.nav, jx, jy, out_px, out_py);
            *out_pdir = nw.mct.spawns[pick].dir & 7;
            spawned = 1;
        }
    }
    if (!spawned) {
        int px_hint = nw.map.gnd.w * nw.map.gnd.chip_w / 2;
        int py_hint = nw.map.gnd.h * nw.map.gnd.chip_h / 2;
        if (ci_eq(nw.map_name, "3rd_1-1")) { px_hint = 2520; py_hint = 5840; }
        int32_t wx, wy;
        sf_obl_pixel_to_world(px_hint, py_hint, &wx, &wy);
        int jx, jy;
        sf_nav_world_to_cell(&nw.nav, wx, wy, &jx, &jy);
        if (sf_nav_nearest_walkable(&nw.nav, jx, jy, 150, &jx, &jy)) {
            sf_nav_cell_center(&nw.nav, jx, jy, out_px, out_py);
        } else {
            *out_px = wx; *out_py = wy;
        }
    }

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
                so->rect[0] = -40; so->rect[1] = -40;
                so->rect[2] = 39;  so->rect[3] = 39;
            }
            trim_name(so->name, sizeof so->name, src->name);
            so->is_anim = want_anim;
            so->anim_or_pat = idx;
            so->anim_t = (float)(i * 2);
            so->asset_idx = ai;
            so->mct_id = src->id;
            so->shown = src->visible != 0;
            so->trans = src->opacity;
            so->floor = src->hidden != 0;
            so->light = src->light;
        }

        int nc = 0;
        for (int i = 0; i < nw.mct.nnpcs && nc < MAX_NPCS; i++) {
            const sf_mct_char *src = &nw.mct.npcs[i];
            int ai = get_npc_asset(&nw, gamedir, src->char_id);
            if (ai < 0) continue;
            nw.npcs[nc] = (npc_t){
                .active = 1, .x = src->x, .y = src->y, .dir = src->dir & 7,
                .anim_t = (float)(i * 3), .asset_idx = ai, .mct_idx = i, .mct_id = src->id,
            };
            trim_name(nw.npcs[nc].name, sizeof nw.npcs[nc].name, src->name);
            nc++;
        }

        /* Select up to MAX_ENEMIES enemies closest to the player spawn. */
        int picked[MAX_ENEMIES];
        double best_d2[MAX_ENEMIES];
        int n_pick = 0;
        for (int i = 0; i < nw.mct.nenemies; i++) {
            const sf_mct_char *src = &nw.mct.enemies[i];
            if (get_enemy_asset(&nw, gamedir, src->char_id) < 0) continue;
            double dx = (double)src->x - *out_px, dy = (double)src->y - *out_py;
            double d2 = dx * dx + dy * dy;
            if (n_pick < MAX_ENEMIES) {
                picked[n_pick] = i;
                best_d2[n_pick] = d2;
                n_pick++;
            } else {
                int worst = 0;
                for (int k = 1; k < MAX_ENEMIES; k++)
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
            trim_name(nw.enemies[k].name, sizeof nw.enemies[k].name, src->name);
            nw.enemies[k].missile_asset = nw.enemies[k].es.missile_id >= 0
                ? get_opt_asset(&nw, gamedir, nw.enemies[k].es.missile_id) : -1;
        }

        *out_bgm = (nw.mct.bgm_id >= 0 && nw.mct.bgm_id <= 6) ? nw.mct.bgm_id : 1;
    } else {
        if (get_enemy_asset(&nw, gamedir, 0) >= 0) {
            for (int i = 0; i < 8; i++) {
                spawn_random_bat(&nw.nav, &nw.enemies[i], *out_px, *out_py, rng);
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

    /* Place 2 starter ground drops near spawn when item database is available. */
    if (ib && ib->has_ibn) {
        const sf_item *d1 = find_item_named(&ib->ibn, SF_ITEM_WEAPON, "Bastard Sword");
        const sf_item *d2 = sf_ibn_find(&ib->ibn, SF_ITEM_CONSUMABLE, 1);
        int32_t dx1 = *out_px + 180, dy1 = *out_py + 120;
        int32_t dx2 = *out_px - 160, dy2 = *out_py + 140;
        if (sf_nav_world_walkable(&nw.nav, dx1, dy1)) world_spawn_drop(&nw, ib, d1, dx1, dy1);
        if (sf_nav_world_walkable(&nw.nav, dx2, dy2)) world_spawn_drop(&nw, ib, d2, dx2, dy2);
    }

    nw.arrow_asset = get_opt_asset(&nw, gamedir, SF_MISSILE_OPT_ARROW);
    world_free(w);
    *w = nw;
    return 0;
}

/* ---- Volume Menu UI (driven by sf_ui_layout + sf_i18n) ---- */

static int pt_in(int x, int y, int rx, int ry, int rw, int rh) {
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

static void vol_panel_geom(const sf_ui_rect *pan, int *sld_x, int *sld_w,
                           int *bgm_y, int *sfx_y, int *mute_y) {
    *sld_x = pan->x + 56;
    *sld_w = pan->w > 110 ? pan->w - 94 : 60;
    *bgm_y = pan->y + 24;
    *sfx_y = pan->y + 44;
    *mute_y = pan->y + 64;
}

/* The game's own interface art is in use: its bar's MENU and ITEM replace the
 * text buttons. */
static int g_game_ui;

static void draw_volume_ui(sf_surface *s, const sf_audio *au, const sf_ui_layout *ui,
                           const sf_i18n *i18n) {
    const char *btn_lbl = sf_tr(i18n, "ui.vol_btn", "[VOL]");
    int bw = text_px_width(btn_lbl) + 8;
    sf_ui_rect btn = sf_ui_resolve(ui, "vol_button", s->w, s->h, bw, 14);
    if (btn.w < bw) btn.w = bw;

    if (!g_game_ui) {
        uint32_t btn_bg = au->vol_open ? 0xFF3A4458u : 0xFF1C2028u;
        fill_rect(s, btn.x, btn.y, btn.w, btn.h, btn_bg);
        stroke_rect(s, btn.x, btn.y, btn.w, btn.h, 0xFF8894A8u);
        draw_text(s, btn.x + 4, btn.y + 4, btn_lbl, au->muted ? 0xFFE05050u : 0xFFE8EEF8u);
    }

    if (!au->vol_open) return;

    sf_ui_rect pan = sf_ui_resolve(ui, "vol_panel", s->w, s->h, 188, 88);
    int sld_x, sld_w, bgm_y, sfx_y, mute_y;
    vol_panel_geom(&pan, &sld_x, &sld_w, &bgm_y, &sfx_y, &mute_y);

    fill_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFF181C24u);
    stroke_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFF8894A8u);
    draw_text(s, pan.x + 8, pan.y + 7, sf_tr(i18n, "ui.volume", "VOLUME"), 0xFFF0D880u);

    char buf[16];
    uint32_t c0 = au->vol_sel == 0 ? 0xFFFFE070u : 0xFFD0D8E4u;
    draw_text(s, pan.x + 8, bgm_y + 2, sf_tr(i18n, "ui.bgm", "BGM"), c0);
    fill_rect(s, sld_x, bgm_y, sld_w, 10, 0xFF0E1016u);
    fill_rect(s, sld_x + 1, bgm_y + 1, (int)((sld_w - 2) * au->bgm_vol), 8,
              au->muted ? 0xFF555560u : 0xFF3A96DDu);
    stroke_rect(s, sld_x, bgm_y, sld_w, 10, c0);
    snprintf(buf, sizeof buf, "%3d%%", (int)(au->bgm_vol * 100.0f + 0.5f));
    draw_text(s, sld_x + sld_w + 6, bgm_y + 2, buf, c0);

    uint32_t c1 = au->vol_sel == 1 ? 0xFFFFE070u : 0xFFD0D8E4u;
    draw_text(s, pan.x + 8, sfx_y + 2, sf_tr(i18n, "ui.sfx", "SFX"), c1);
    fill_rect(s, sld_x, sfx_y, sld_w, 10, 0xFF0E1016u);
    fill_rect(s, sld_x + 1, sfx_y + 1, (int)((sld_w - 2) * au->sfx_vol), 8,
              au->muted ? 0xFF555560u : 0xFF40B870u);
    stroke_rect(s, sld_x, sfx_y, sld_w, 10, c1);
    snprintf(buf, sizeof buf, "%3d%%", (int)(au->sfx_vol * 100.0f + 0.5f));
    draw_text(s, sld_x + sld_w + 6, sfx_y + 2, buf, c1);

    uint32_t c2 = au->vol_sel == 2 ? 0xFFFFE070u : 0xFFD0D8E4u;
    const char *m_lbl = au->muted ? sf_tr(i18n, "ui.on", "ON") : sf_tr(i18n, "ui.off", "OFF");
    draw_text(s, pan.x + 8, mute_y + 3, sf_tr(i18n, "ui.mute", "MUTE"), c2);
    fill_rect(s, sld_x, mute_y, 44, 13, au->muted ? 0xFFB03030u : 0xFF28303Cu);
    stroke_rect(s, sld_x, mute_y, 44, 13, c2);
    draw_text(s, sld_x + (44 - text_px_width(m_lbl)) / 2, mute_y + 3, m_lbl, 0xFFFFFFFFu);
}

static int handle_volume_click(sf_audio *au, const sf_ui_layout *ui, const sf_i18n *i18n,
                               int mx, int my) {
    int bw = text_px_width(sf_tr(i18n, "ui.vol_btn", "[VOL]")) + 8;
    sf_ui_rect btn = sf_ui_resolve(ui, "vol_button", SCREEN_W, SCREEN_H, bw, 14);
    if (btn.w < bw) btn.w = bw;
    if (g_game_ui) btn = (sf_ui_rect){ 0, 0, 0, 0 }; /* the bar's MENU opens the ESC menu */
    if (pt_in(mx, my, btn.x, btn.y, btn.w, btn.h)) {
        au->vol_open ^= 1;
        au->vol_drag = 0;
        return 1;
    }
    sf_ui_rect pan = sf_ui_resolve(ui, "vol_panel", SCREEN_W, SCREEN_H, 188, 88);
    if (!au->vol_open || !pt_in(mx, my, pan.x, pan.y, pan.w, pan.h))
        return 0;

    int sld_x, sld_w, bgm_y, sfx_y, mute_y;
    vol_panel_geom(&pan, &sld_x, &sld_w, &bgm_y, &sfx_y, &mute_y);

    if (pt_in(mx, my, sld_x - 4, bgm_y - 2, sld_w + 8, 14)) {
        au->vol_sel = 0;
        au->vol_drag = 1;
        audio_set_bgm_vol(au, (float)(mx - sld_x) / (float)sld_w);
    } else if (pt_in(mx, my, sld_x - 4, sfx_y - 2, sld_w + 8, 14)) {
        au->vol_sel = 1;
        au->vol_drag = 2;
        audio_set_sfx_vol(au, (float)(mx - sld_x) / (float)sld_w);
        audio_play_sfx(au, 0x37, 0.6f);
    } else if (pt_in(mx, my, sld_x, mute_y, 44, 13)) {
        au->vol_sel = 2;
        audio_toggle_mute(au);
    }
    return 1;
}

static const char *localized_area(const sf_world *w, const sf_i18n *i18n) {
    char key[160];
    if (w->has_mct) {
        snprintf(key, sizeof key, "area.%s", w->scenario_id);
        const char *by_id = sf_tr(i18n, key, NULL);
        if (by_id != key) return by_id;
    }
    snprintf(key, sizeof key, "area.%s", w->area_name);
    return sf_tr(i18n, key, w->area_name);
}

/* ---- Inventory & Equipment HUD (driven by sf_ui_layout + sf_i18n) ---- */

static void format_item_stat(const sf_item *it, char *buf, size_t sz, const sf_i18n *i18n) {
    if (!it) { buf[0] = 0; return; }
    if (it->cat == SF_ITEM_WEAPON)
        snprintf(buf, sz, "%s %d", sf_tr(i18n, "ui.atk", "ATK"), it->attack);
    else if (it->cat == SF_ITEM_ARMOR)
        snprintf(buf, sz, "%s %d", sf_tr(i18n, "ui.def", "DEF"), it->defense);
    else if (it->cat == SF_ITEM_CONSUMABLE && it->effect_type == 1 && it->effect_value > 0)
        snprintf(buf, sz, "%s +%d", sf_tr(i18n, "ui.hp", "HP"), it->effect_value);
    else
        buf[0] = 0;
}

static uint32_t item_cat_color(const sf_item *it) {
    if (!it) return 0xFF707888u;
    if (it->cat == SF_ITEM_WEAPON) return 0xFFE88848u;
    if (it->cat == SF_ITEM_ARMOR)  return 0xFF58A8E8u;
    if (it->cat == SF_ITEM_CONSUMABLE) return 0xFF50D070u;
    return 0xFFE0D060u;
}

/* ---- Shop window ---- */

/* ---- the game's trade window ----
 * Left half: Status.njp 7 and 8 are a 9x9 grid, 9 is the ITEM TRADE sign.
 * Stock is packed into it in order, over as many pages as it takes. */
static void hud_pattern(sf_surface *s, const sf_upd *u, int index, int x, int y);
static void draw_icon_ex(sf_surface *s, const sf_item_bank *b, const sf_item *it,
                         const sf_econ_state *st, int x, int y, int w, int h,
                         int alpha, int tick);

enum { TRADE_X = 16, TRADE_Y = 72, TRADE_N = 9, TRADE_CELL = 32 };
typedef struct { int page, x, y, w, h; } trade_slot;

static int trade_window(const sf_inv *inv) { return inv->bank && inv->bank->has_status; }

/* Fills at[] for the whole stock; returns the number of pages. */
static int trade_layout(const sf_shop *sh, trade_slot *at) {
    uint8_t used[TRADE_N][TRADE_N] = {{0}};
    int page = 0;
    for (int i = 0; i < sh->n; i++) {
        const sf_item *it = sh->stock[i];
        int w = it->inv_w > 0 && it->inv_w <= TRADE_N ? it->inv_w : 1;
        int h = it->inv_h > 0 && it->inv_h <= TRADE_N ? it->inv_h : 1;
        int placed = 0;
        while (!placed) {
            for (int x = 0; x + w <= TRADE_N && !placed; x++)
                for (int y = 0; y + h <= TRADE_N && !placed; y++) {
                    int free_here = 1;
                    for (int b = 0; b < h; b++)
                        for (int a = 0; a < w; a++) free_here &= !used[y + b][x + a];
                    if (!free_here) continue;
                    for (int b = 0; b < h; b++)
                        for (int a = 0; a < w; a++) used[y + b][x + a] = 1;
                    at[i] = (trade_slot){ page, TRADE_X + x * TRADE_CELL, TRADE_Y + y * TRADE_CELL,
                                          w * TRADE_CELL, h * TRADE_CELL };
                    placed = 1;
                }
            if (!placed) { /* page full */
                memset(used, 0, sizeof used);
                page++;
            }
        }
    }
    return page + 1;
}

static sf_ui_rect shop_panel(const sf_ui_layout *ui, int *rows) {
    sf_ui_rect pan = sf_ui_resolve(ui, "shop_panel", SCREEN_W, SCREEN_H, 250, 236);
    *rows = (pan.h - 36) / 13;
    if (*rows < 1) *rows = 1;
    return pan;
}

static void shop_scroll_by(sf_inv *inv, const sf_ui_layout *ui, int delta) {
    int rows;
    if (!inv->shop) return;
    shop_panel(ui, &rows);
    int max = inv->shop->n - rows;
    if (trade_window(inv)) { /* shop_scroll counts pages */
        trade_slot at[MAX_STOCK];
        max = trade_layout(inv->shop, at) - 1;
        delta = delta > 0 ? 1 : delta < 0 ? -1 : 0;
    }
    inv->shop_scroll += delta;
    if (inv->shop_scroll > max) inv->shop_scroll = max;
    if (inv->shop_scroll < 0) inv->shop_scroll = 0;
}

/* Buys stock entry `row` if the gold and the backpack allow it. */
static int shop_buy(sf_inv *inv, const sf_ui_layout *ui, int32_t *gold, int row) {
    sf_shop *sh = inv->shop;
    if (!sh || row < 0 || row >= sh->n) return 0;
    int32_t price = item_buy_price(sh->stock[row], &sh->st[row], inv->price_w);
    inv->gold = *gold;
    if (price > *gold || !inv_add(inv, sh->stock[row], &sh->st[row])) return 0;
    *gold = inv->gold = *gold - price;
    for (int k = row; k + 1 < sh->n; k++) { /* sold: off the shelf */
        sh->stock[k] = sh->stock[k + 1];
        sh->st[k] = sh->st[k + 1];
    }
    sh->n--;
    shop_scroll_by(inv, ui, 0);
    return 1;
}

/* Returns the stock index under the mouse, or -1. */
static int shop_row_at(const sf_inv *inv, const sf_ui_layout *ui, int mx, int my) {
    int rows;
    if (!inv->shop) return -1;
    if (trade_window(inv)) {
        trade_slot at[MAX_STOCK];
        trade_layout(inv->shop, at);
        for (int i = 0; i < inv->shop->n; i++)
            if (at[i].page == inv->shop_scroll &&
                pt_in(mx, my, at[i].x, at[i].y, at[i].w, at[i].h))
                return i;
        return -1;
    }
    sf_ui_rect pan = shop_panel(ui, &rows);
    for (int r = 0; r < rows; r++) {
        int i = inv->shop_scroll + r;
        if (i >= inv->shop->n) break;
        if (pt_in(mx, my, pan.x + 6, pan.y + 21 + r * 13, pan.w - 12, 12)) return i;
    }
    return -1;
}

static void draw_shop_ui(sf_surface *s, const sf_inv *inv, const sf_ui_layout *ui,
                         const sf_i18n *i18n, int mx, int my) {
    if (!inv->shop) return;
    if (trade_window(inv)) {
        const sf_item_bank *b = inv->bank;
        trade_slot at[MAX_STOCK];
        int pages = trade_layout(inv->shop, at);
        fill_rect(s, 8, 8, 304, 400, 0xFF0C0808u); /* behind the art's holes */
        hud_pattern(s, &b->status, 7, 0, 0);
        hud_pattern(s, &b->status, 8, 0, 200);
        hud_pattern(s, &b->status, 9, 88, 0);
        for (int i = 0; i < inv->shop->n; i++)
            if (at[i].page == inv->shop_scroll)
                draw_icon_ex(s, b, inv->shop->stock[i], &inv->shop->st[i],
                             at[i].x, at[i].y, at[i].w, at[i].h, 1000, inv->tick);
        char t[96];
        snprintf(t, sizeof t, "%d/%d", inv->shop_scroll + 1, pages);
        draw_text(s, 300 - text_px_width(t), 380, t, 0xFFF0D880u);
        return;
    }
    int rows;
    sf_ui_rect pan = shop_panel(ui, &rows);
    fill_rect(s, pan.x, pan.y, pan.w, pan.h, 0xEC161A22u);
    stroke_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFF8894A8u);
    draw_text(s, pan.x + 8, pan.y + 7, sf_tr(i18n, "ui.shop", "SHOP"), 0xFFF0D880u);
    char pos[24];
    int last = inv->shop_scroll + rows < inv->shop->n ? inv->shop_scroll + rows : inv->shop->n;
    snprintf(pos, sizeof pos, "%d-%d/%d", inv->shop->n ? inv->shop_scroll + 1 : 0, last,
             inv->shop->n);
    draw_text(s, pan.x + pan.w - text_px_width(pos) - 8, pan.y + 7, pos, 0xFF90A0B8u);
    int hot = shop_row_at(inv, ui, mx, my);
    for (int r = 0; r < rows; r++) {
        int i = inv->shop_scroll + r, ry = pan.y + 21 + r * 13;
        fill_rect(s, pan.x + 6, ry, pan.w - 12, 12, i == hot ? 0xFF344058u : 0xFF1A1F28u);
        if (i >= inv->shop->n) continue;
        const sf_item *it = inv->shop->stock[i];
        fill_rect(s, pan.x + 9, ry + 3, 5, 6, item_cat_color(it));
        const sf_econ_state *st = &inv->shop->st[i];
        int32_t price = item_buy_price(it, st, inv->price_w);
        char nm[28], pr[16];
        snprintf(nm, sizeof nm, "%.25s", item_label(it, st));
        draw_text(s, pan.x + 18, ry + 2, nm, st->identified ? 0xFFE8EEF6u : 0xFFB8A0E0u);
        snprintf(pr, sizeof pr, "%d", (int)price);
        draw_text(s, pan.x + pan.w - text_px_width(pr) - 10, ry + 2, pr,
                  price <= inv->gold ? 0xFFF0D880u : 0xFFD06060u);
    }
    draw_text(s, pan.x + 8, pan.y + pan.h - 11, sf_tr(i18n, "ui.shop_hint", "CLICK: BUY - BAG: SELL"),
              0xFF90A0B8u);
}

/* The panel's fixed rows: the equipment (the five body slots, then any
 * accessory worn). Below them the bag scrolls. */
static int inv_eq_rows(const sf_inv *inv, int slots[9]) {
    static const int body[5] = { SF_EQUIP_WEAPON, SF_EQUIP_SHIELD, SF_EQUIP_BODY, SF_EQUIP_HEAD,
                                 SF_EQUIP_FEET };
    int n = 0;
    for (int i = 0; i < 5; i++) slots[n++] = body[i];
    for (int i = SF_EQUIP_ACCESSORY; i < SF_EQUIP_ACCESSORY + 4; i++)
        if (inv->eq[i]) slots[n++] = i;
    return n;
}

static void inv_panel_geom(const sf_inv *inv, const sf_ui_rect *pan, int *bag_y, int *row_h,
                           int *rows) {
    int slots[9];
    *row_h = 13;
    *bag_y = pan->y + 21 + inv_eq_rows(inv, slots) * 13 + 5;
    *rows = (pan->y + pan->h - 4 - *bag_y) / 13;
    if (*rows < 1) *rows = 1;
}

static sf_ui_rect inv_panel(const sf_ui_layout *ui) {
    return sf_ui_resolve(ui, "inv_panel", SCREEN_W, SCREEN_H, 224, 320);
}

static void inv_scroll_by(sf_inv *inv, const sf_ui_layout *ui, int delta) {
    sf_ui_rect pan = inv_panel(ui);
    int bag_y, row_h, rows;
    inv_panel_geom(inv, &pan, &bag_y, &row_h, &rows);
    inv->scroll += delta;
    if (inv->scroll > inv->bag_count - rows) inv->scroll = inv->bag_count - rows;
    if (inv->scroll < 0) inv->scroll = 0;
}

static void hud_pattern(sf_surface *s, const sf_upd *u, int index, int x, int y) {
    if (index < 0 || index >= u->npatterns) return;
    sf_draw_pattern(s, u, index, x - u->patterns[index].rect[0], y - u->patterns[index].rect[1], -1);
}

static void draw_icon_ex(sf_surface *s, const sf_item_bank *b, const sf_item *it,
                         const sf_econ_state *st, int x, int y, int w, int h,
                         int alpha, int tick) {
    if (!b || !it) return;
    int f = it->icon_file;
    if (f < 0 || f >= ICON_FILES || !b->has_icons[f] || it->icon_pat < 0 ||
        it->icon_pat >= b->icons[f].npatterns)
        return;
    const int32_t *r = b->icons[f].patterns[it->icon_pat].rect;
    int dx = x + (w - r[2]) / 2, dy = y + (h - r[3]) / 2;
    if (alpha == 1000)
        hud_pattern(s, &b->icons[f], it->icon_pat, dx, dy);
    else
        sf_draw_pattern_alpha(s, &b->icons[f], it->icon_pat,
                              dx - b->icons[f].patterns[it->icon_pat].rect[0],
                              dy - b->icons[f].patterns[it->icon_pat].rect[1], -1, alpha);
    if (!st || !b->has_status) return;
    int bx = x + w - 16, by = y + h - 16;
    if (!st->identified && (it->rarity == 1 || it->rarity == 2)) {
        hud_pattern(s, &b->status, 17, bx, by);
        by -= 15;
    }
    if ((it->cat == SF_ITEM_WEAPON || it->cat == SF_ITEM_ARMOR) && it->durability > 0) {
        int low = st->durability == 0 ||
                  (st->durability * 100 / it->durability <= 9 && (tick & 15) < 8);
        if (low) hud_pattern(s, &b->status, 16, bx, by);
    }
}

static int list_item_at(const sf_inv *inv, int list, int gx, int gy);

/* ---- the game's item window ----
 * Right half of the screen. The boxes are the engine's own hit tests. */
#define WIN_X (SCREEN_W - 320) /* the item window hugs the right edge */
enum { WIN_W = 320, WIN_H = 416, CELL = 32, GRID_X = 16, GRID_Y = 264 };

static const struct { int slot, x, y, w, h; } EQ_BOX[] = {
    { 0, 160, 16, 64, 128 },  /* weapon: 2x4 cells */
    { 3, 160, 160, 64, 96 },  /* shield: 2x3 */
    { 1, 240, 16, 64, 64 },   /* helmet, body, boots: the right column */
    { 2, 240, 88, 64, 96 },
    { 4, 240, 192, 64, 64 },
    { 5, 80, 143, 32, 32 },   /* accessories: the four small squares, column by column */
    { 6, 80, 183, 32, 32 },
    { 7, 120, 143, 32, 32 },
    { 8, 120, 183, 32, 32 },
};
enum { NEQ_BOX = (int)(sizeof EQ_BOX / sizeof EQ_BOX[0]) };

static int has_window(const sf_inv *inv) { return inv->bank && inv->bank->has_status; }

/* Where the item and SPECIAL ITEM windows trade places (the engine's click box). */
enum { SPEC_BTN_X = 55, SPEC_BTN_Y = 393, SPEC_BTN_W = 68, SPEC_BTN_H = 10 };

/* Index of the bag item covering backpack cell (gx, gy), -1 = none. */
static int pack_item_at(const sf_inv *inv, int gx, int gy) {
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list == 0 && gx >= c->gx && gx < c->gx + item_w(inv->bag[i]) &&
            gy >= c->gy && gy < c->gy + item_h(inv->bag[i]))
            return i;
    }
    return -1;
}

static void pstat_item(sf_pstat_item *e, const sf_item *it, const sf_econ_state *st);
static void game_player_stats(sf_game *g, int32_t out[4]);

enum { DBL_NONE = 0, DBL_PACK, DBL_EQUIP, DBL_BELT, DBL_STORE, DBL_SHOP };

static int player_two_handed(const sf_inv *inv) {
    if (!inv || !inv->eq[SF_EQUIP_WEAPON]) return 0;
    sf_pstat_item w;
    pstat_item(&w, inv->eq[SF_EQUIP_WEAPON], &inv->eq_st[SF_EQUIP_WEAPON]);
    return sf_pstat_two_handed(&w);
}

static int item_move_sfx(const sf_item *it, int mode) {
    if (!it) return 0x37;
    if (it->cat == SF_ITEM_ACCESSORY) return 0x5d;
    if (mode == 3) return 0x31;
    if (it->cat == SF_ITEM_MISC && it->id == 0) return 0x55;
    if (mode == 2) return 0x0f;
    return it->weight < 60 ? 0x30 : 0x2f;
}

static void blend_rect_alpha(sf_surface *s, int x, int y, int w, int h, uint32_t col, int alpha) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > s->w ? s->w : x + w, y1 = y + h > s->h ? s->h : y + h;
    uint32_t inv_a = (uint32_t)(1000 - alpha);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &s->px[yy * s->pitch];
        for (int xx = x0; xx < x1; xx++) {
            uint32_t d = row[xx], o = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8)
                o |= ((((col >> sh) & 255u) * (uint32_t)alpha +
                       ((d >> sh) & 255u) * inv_a) / 1000u) << sh;
            row[xx] = o;
        }
    }
}

static void draw_shadow_text(sf_surface *s, int x, int y, const char *txt, uint32_t col) {
    draw_text(s, x + 1, y + 1, txt, 0xFF000000u);
    draw_text(s, x, y, txt, col);
}

/* Item hover tooltip (60%-alpha black fill, 50%-alpha 1px white border,
 * #E0E0E0 text with +1,+1 shadow, #E00000 for negative/warn values). */
static void draw_item_tooltip(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n,
                              const sf_item *it, const sf_econ_state *st, int is_shop,
                              int mx, int my) {
    if (!it || !st) return;
    typedef struct {
        int is_elem;
        char lbl[48];
        char val[24];
        int red;
        char elbl[4][16];
        char eval[4][12];
        int ered[4];
    } tip_line;
    tip_line lines[52];
    int n = 0;
    const int MAX_L = (int)(sizeof lines / sizeof lines[0]);

    memset(&lines[0], 0, sizeof lines[0]);
    snprintf(lines[n].lbl, sizeof lines[n].lbl, "%s", item_label(it, st));
    n++;

    #define TIP_KV(label_str, fmt_str, v, is_r) do { \
        if (n < MAX_L) { \
            memset(&lines[n], 0, sizeof lines[n]); \
            snprintf(lines[n].lbl, sizeof lines[n].lbl, "%s:", (label_str)); \
            snprintf(lines[n].val, sizeof lines[n].val, fmt_str, (v)); \
            lines[n].red = (is_r); \
            n++; \
        } \
    } while (0)

    if (it->cat == SF_ITEM_WEAPON || it->cat == SF_ITEM_ARMOR) {
        static const struct { const char *key, *def; } BASE_LBL[10] = {
            { "ui.tt_atk",  "Attack" },
            { "ui.tt_hit",  "Hit Rate" },
            { "ui.tt_def",  "Defense" },
            { "ui.tt_eva",  "Evasion Rate" },
            { "ui.tt_matk", "Magical Attack" },
            { "ui.tt_mhit", "Magical Hit Rate" },
            { "ui.tt_mdef", "Magical Defense" },
            { "ui.tt_meva", "Magical Evasion Rate" },
            { "ui.tt_aspd", "Speed of Attack" },
            { "ui.tt_wspd", "Walking Speed" },
        };
        for (int k = 0; k < 10; k++) {
            if (it->base[k] != 0)
                TIP_KV(sf_tr(i18n, BASE_LBL[k].key, BASE_LBL[k].def), "%d",
                       (int)it->base[k], it->base[k] < 0);
        }
        int dur_warn = it->durability > 0 && st->durability <= it->durability / 10;
        TIP_KV(sf_tr(i18n, "ui.tt_dur", "Durability"), "%d", (int)st->durability, dur_warn);
        TIP_KV(sf_tr(i18n, "ui.tt_weight", "Weight"), "%d", (int)it->weight, 0);
        TIP_KV(sf_tr(i18n, "ui.tt_req_lv", "Required Level"), "%d",
               (int)it->req_level, it->req_level > inv->level);
    } else if (it->cat == SF_ITEM_ACCESSORY) {
        TIP_KV(sf_tr(i18n, "ui.tt_weight", "Weight"), "%d", (int)it->weight, 0);
        TIP_KV(sf_tr(i18n, "ui.tt_req_lv", "Required Level"), "%d",
               (int)it->req_level, it->req_level > inv->level);
    }

    if (st->identified && it->cat <= SF_ITEM_ACCESSORY) {
        static const struct { int idx; const char *key, *def; int mode; } OPT_LBL[] = {
            { SF_OPT_ATTACK,       "ui.tt_atk",       "Attack",                     0 },
            { SF_OPT_DEFENSE,      "ui.tt_def",       "Defense",                    0 },
            { SF_OPT_HIT,          "ui.tt_hit",       "Hit Rate",                   0 },
            { SF_OPT_EVASION,      "ui.tt_eva",       "Evasion Rate",               0 },
            { SF_OPT_M_ATTACK,     "ui.tt_matk",      "Magical Attack",             0 },
            { SF_OPT_M_DEFENSE,    "ui.tt_mdef",      "Magical Defense",            0 },
            { SF_OPT_M_HIT,        "ui.tt_mhit",      "Magical Hit Rate",           0 },
            { SF_OPT_M_EVASION,    "ui.tt_meva",      "Magical Evasion Rate",       0 },
            { SF_OPT_ATTACK_SPEED, "ui.tt_aspd",      "Speed of Attack",            0 },
            { SF_OPT_WALK_SPEED,   "ui.tt_wspd",      "Walking Speed",              0 },
            { SF_OPT_HP_MAX,       "ui.tt_hp",        "Maximum HP",                 0 },
            { SF_OPT_MP_MAX,       "ui.tt_mp",        "Maximum MP",                 0 },
            { SF_OPT_STRENGTH,     "ui.tt_str",       "Strength",                   0 },
            { SF_OPT_SPELL_LEVEL,  "ui.tt_mlv",       "Magic Level",                0 },
            { 14,                  "ui.tt_stiff_p",   "Probability of Stiffness",   1 },
            { 15,                  "ui.tt_stiff_d",   "Duration of Stiffness",      0 },
            { SF_OPT_HP_REGEN,     "ui.tt_hp_rec",    "Life Recovery",              2 },
            { SF_OPT_MP_REGEN,     "ui.tt_mp_rec",    "Mental Recovery",            3 },
            { SF_OPT_MP_COST,      "ui.tt_mp_use",    "Mental Consumption",         4 },
            { 20,                  "ui.tt_ref_gen",   "Generation of Reflection",   1 },
            { 21,                  "ui.tt_ref_rate",  "Reflection Rate",            1 },
            { 22,                  "ui.tt_hp_med",    "Effect of Stamina Medicine", 1 },
            { 23,                  "ui.tt_mp_med",    "Effect of Mental Medicine",  1 },
            { 24,                  "ui.tt_abs_cnt",   "Incidents of Absorption",    1 },
            { 25,                  "ui.tt_abs_rate",  "Absorption Rate",            1 },
            { 26,                  "ui.tt_gold_pct",  "Amount of Gold",             1 },
            { SF_OPT_MINE_POWER,   "ui.tt_mine_eff",  "Effect of Mine",             0 },
            { SF_OPT_MINE_MAX,     "ui.tt_mine_num",  "Number of Mines",            0 },
            { SF_OPT_CAST_SPEED,   "ui.tt_chant_spd", "Speed of Chant",             0 },
            { 30,                  "ui.tt_comp_hp",   "Companion HP",               0 },
        };
        for (size_t k = 0; k < sizeof OPT_LBL / sizeof OPT_LBL[0] && n < MAX_L; k++) {
            int32_t v = st->attr[OPT_LBL[k].idx];
            if (v == 0) continue;
            memset(&lines[n], 0, sizeof lines[n]);
            if (OPT_LBL[k].mode == 0) {
                snprintf(lines[n].lbl, sizeof lines[n].lbl, "%s:", sf_tr(i18n, OPT_LBL[k].key, OPT_LBL[k].def));
                snprintf(lines[n].val, sizeof lines[n].val, "%+d", (int)v);
                lines[n].red = v < 0;
            } else if (OPT_LBL[k].mode == 1) {
                snprintf(lines[n].lbl, sizeof lines[n].lbl, "%s:", sf_tr(i18n, OPT_LBL[k].key, OPT_LBL[k].def));
                snprintf(lines[n].val, sizeof lines[n].val, "%+d%%", (int)v);
                lines[n].red = v < 0;
            } else if (OPT_LBL[k].mode == 2 || OPT_LBL[k].mode == 3) {
                const char *lbl = (OPT_LBL[k].mode == 3 && v < 0)
                    ? sf_tr(i18n, "ui.tt_mp_use", "Mental Consumption")
                    : sf_tr(i18n, OPT_LBL[k].key, OPT_LBL[k].def);
                int32_t av = v < 0 ? -v : v;
                snprintf(lines[n].lbl, sizeof lines[n].lbl, "%s:", lbl);
                snprintf(lines[n].val, sizeof lines[n].val, "%c%d.%d%%",
                         v < 0 ? '-' : '+', (int)(av / 10), (int)(av % 10));
                lines[n].red = v < 0;
            } else { /* MP cost: stored positive = reduction */
                snprintf(lines[n].lbl, sizeof lines[n].lbl, "%s:", sf_tr(i18n, OPT_LBL[k].key, OPT_LBL[k].def));
                snprintf(lines[n].val, sizeof lines[n].val, "%+d", (int)(-v));
                lines[n].red = v < 0;
            }
            n++;
        }

        static const struct { const char *key, *def; } EL_LBL[8] = {
            { "ui.tt_elem_fire",    "Fire" },
            { "ui.tt_elem_water",   "Water" },
            { "ui.tt_elem_earth",   "Earth" },
            { "ui.tt_elem_thunder", "Thunder" },
            { "ui.tt_elem_holy",    "Holy" },
            { "ui.tt_elem_dark",    "Dark" },
            { "ui.tt_elem_gel",     "Gel" },
            { "ui.tt_elem_metal",   "Metal" },
        };
        for (int row = 0; row < 2 && n < MAX_L; row++) {
            memset(&lines[n], 0, sizeof lines[n]);
            lines[n].is_elem = 1;
            for (int c = 0; c < 4; c++) {
                int idx = row * 4 + c;
                int32_t ev = (it->cat < SF_ITEM_ACCESSORY ? it->elem_base[idx] : 0) + st->elem[idx];
                snprintf(lines[n].elbl[c], sizeof lines[n].elbl[c], "%s:",
                         sf_tr(i18n, EL_LBL[idx].key, EL_LBL[idx].def));
                snprintf(lines[n].eval[c], sizeof lines[n].eval[c], "%d", (int)ev);
                lines[n].ered[c] = ev < 0;
            }
            n++;
        }
    }

    if (it->cat == SF_ITEM_MISC && it->id == 0) {
        TIP_KV(sf_tr(i18n, "ui.tt_price", "Price"), "%d", (int)st->amount, 0);
    } else if (is_shop) {
        int32_t bp = item_buy_price(it, st, inv->price_w);
        TIP_KV(sf_tr(i18n, "ui.tt_price", "Price"), "%d", (int)bp, bp > inv->gold);
    } else if (it->key_slot == -1) {
        int32_t sp = item_sell_price(it, st, inv->price_w);
        if (sp > 0) TIP_KV(sf_tr(i18n, "ui.tt_sale_price", "Sale Price"), "%d", (int)sp, 0);
    }
    #undef TIP_KV

    enum { PAD = 4, LINE_H = 12, COL_GAP = 10 };
    int max_lbl = 0, max_val = 0, max_line = text_px_width(lines[0].lbl);
    for (int i = 1; i < n; i++) {
        if (lines[i].is_elem) {
            int w = 0;
            for (int c = 0; c < 4; c++) {
                w += text_px_width(lines[i].elbl[c]) + 4 + text_px_width(lines[i].eval[c]);
                if (c < 3) w += 8;
            }
            if (w > max_line) max_line = w;
        } else {
            int lw = text_px_width(lines[i].lbl), vw = text_px_width(lines[i].val);
            if (lw > max_lbl) max_lbl = lw;
            if (vw > max_val) max_val = vw;
        }
    }
    int kv_w = max_lbl + (max_val > 0 ? COL_GAP + max_val : 0);
    if (kv_w > max_line) max_line = kv_w;

    int bw = max_line + PAD * 2, bh = n * LINE_H + PAD * 2;
    int bx = mx - bw / 2, by = my + 8;
    if (bx < 1) bx = 1;
    if (by < 1) by = 1;
    if (bx + bw > s->w) bx = s->w - bw;
    if (by + bh > s->h) by = s->h - bh;

    blend_rect_alpha(s, bx, by, bw, bh, 0xFF000000u, 600);
    blend_rect_alpha(s, bx - 1, by - 1, bw + 2, 1, 0xFFFFFFFFu, 500);
    blend_rect_alpha(s, bx - 1, by + bh, bw + 2, 1, 0xFFFFFFFFu, 500);
    blend_rect_alpha(s, bx - 1, by, 1, bh, 0xFFFFFFFFu, 500);
    blend_rect_alpha(s, bx + bw, by, 1, bh, 0xFFFFFFFFu, 500);

    for (int i = 0; i < n; i++) {
        int ty = by + PAD + i * LINE_H + 2;
        if (i == 0) {
            draw_shadow_text(s, bx + PAD, ty, lines[0].lbl, 0xFFE0E0E0u);
        } else if (lines[i].is_elem) {
            int ex = bx + PAD;
            for (int c = 0; c < 4; c++) {
                draw_shadow_text(s, ex, ty, lines[i].elbl[c], 0xFFE0E0E0u);
                ex += text_px_width(lines[i].elbl[c]) + 4;
                draw_shadow_text(s, ex, ty, lines[i].eval[c],
                                 lines[i].ered[c] ? 0xFFE00000u : 0xFFE0E0E0u);
                ex += text_px_width(lines[i].eval[c]) + 8;
            }
        } else {
            draw_shadow_text(s, bx + PAD, ty, lines[i].lbl, 0xFFE0E0E0u);
            if (lines[i].val[0]) {
                int vx = bx + bw - PAD - text_px_width(lines[i].val);
                draw_shadow_text(s, vx, ty, lines[i].val,
                                 lines[i].red ? 0xFFE00000u : 0xFFE0E0E0u);
            }
        }
    }
}

static void draw_window(sf_surface *s, const sf_inv *inv, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    fill_rect(s, WIN_X + 8, 8, WIN_W - 16, WIN_H - 16, 0xFF0C0808u); /* behind its holes */
    hud_pattern(s, &b->status, 2, WIN_X, 0);
    hud_pattern(s, &b->status, 3, WIN_X, 0);
    hud_pattern(s, &b->status, inv->ps && !inv->ps->stats[SF_PS_SEX] ? 1 : 0, WIN_X + 195, 42);
    if (inv->held && pt_in(mx, my, WIN_X + 16, 140, 56, 72))
        blend_rect_alpha(s, WIN_X + 16, 140, 56, 72, 0xFF4060A0u, 300);
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list != 0) continue;
        int x = WIN_X + GRID_X + c->gx * CELL, y = GRID_Y + c->gy * CELL;
        draw_icon_ex(s, b, inv->bag[i], &inv->bag_st[i], x, y,
                     item_w(inv->bag[i]) * CELL, item_h(inv->bag[i]) * CELL, 1000, inv->tick);
    }
    int two_hands = player_two_handed(inv);
    for (int i = 0; i < NEQ_BOX; i++) {
        const sf_item *it = inv->eq[EQ_BOX[i].slot];
        if (!it) continue;
        int alpha = (EQ_BOX[i].slot == SF_EQUIP_SHIELD && two_hands) ? 300 : 1000;
        draw_icon_ex(s, b, it, &inv->eq_st[EQ_BOX[i].slot],
                     WIN_X + EQ_BOX[i].x, EQ_BOX[i].y, EQ_BOX[i].w, EQ_BOX[i].h,
                     alpha, inv->tick);
    }
    char line[96];
    snprintf(line, sizeof line, "G:%d  ATK:%d  DEF:%d", (int)inv->gold, (int)inv->atk, (int)inv->def);
    draw_text(s, WIN_X + 20, 238, line, 0xFFF0D880u);
    if (inv->ps && inv->eff) { /* the LANDMINE box: power, and stock / most carried */
        snprintf(line, sizeof line, "%d",
                 (int)sf_pstat_mine_power(inv->eff, b->has_tbd ? &b->tbd : NULL));
        draw_text(s, WIN_X + 148 - text_px_width(line), 81, line, 0xFFFFFFFFu);
        snprintf(line, sizeof line, "%d/%d", (int)inv->ps->mines, (int)inv->eff[SF_PS_MINE_MAX]);
        draw_text(s, WIN_X + 148 - text_px_width(line), 109, line, 0xFFFFFFFFu);
    }
    if (!inv->shop) /* to the SPECIAL ITEM window; lit under the cursor */
        hud_pattern(s, &b->status, pt_in(mx, my, WIN_X + SPEC_BTN_X, SPEC_BTN_Y, SPEC_BTN_W, SPEC_BTN_H) ? 117 : 116,
                    WIN_X + 41, 393);
}

static void draw_inv_ui(sf_surface *s, const sf_inv *inv, const sf_ui_layout *ui,
                        const sf_i18n *i18n, int mx, int my) {
    const char *btn_lbl = sf_tr(i18n, "ui.inv_btn", "[INV]");
    int bw = text_px_width(btn_lbl) + 8;
    sf_ui_rect btn = sf_ui_resolve(ui, "inv_button", s->w, s->h, bw, 14);
    if (btn.w < bw) btn.w = bw;

    if (inv->open && has_window(inv)) draw_window(s, inv, mx, my);

    if (!g_game_ui) {
        uint32_t btn_bg = inv->open ? 0xFF3A4458u : 0xFF1C2028u;
        fill_rect(s, btn.x, btn.y, btn.w, btn.h, btn_bg);
        stroke_rect(s, btn.x, btn.y, btn.w, btn.h, 0xFF8894A8u);
        draw_text(s, btn.x + 4, btn.y + 4, btn_lbl, 0xFFE8EEF8u);
    }

    if (!inv->open || has_window(inv)) return; /* else: the plain list */

    sf_ui_rect pan = inv_panel(ui);
    fill_rect(s, pan.x, pan.y, pan.w, pan.h, 0xEC161A22u);
    stroke_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFF8894A8u);

    draw_text(s, pan.x + 8, pan.y + 7, sf_tr(i18n, "ui.inventory", "INVENTORY"), 0xFFF0D880u);
    char hdr[64];
    snprintf(hdr, sizeof hdr, "%s:%d %s:%d %s:%d",
             sf_tr(i18n, "ui.gold", "G"), (int)inv->gold,
             sf_tr(i18n, "ui.atk", "ATK"), (int)inv->atk,
             sf_tr(i18n, "ui.def", "DEF"), (int)inv->def);
    draw_text(s, pan.x + pan.w - text_px_width(hdr) - 8, pan.y + 7, hdr, 0xFF98E0A0u);

    int slots[9];
    int neq = inv_eq_rows(inv, slots);
    for (int r = 0; r < neq; r++) {
        int i = slots[r], ry = pan.y + 21 + r * 13;
        const sf_item *it = inv->eq[i];
        const char *lbl = i == SF_EQUIP_WEAPON ? sf_tr(i18n, "ui.weapon", "WEAPON")
                        : i == SF_EQUIP_SHIELD ? sf_tr(i18n, "ui.shield", "SHIELD")
                        : i == SF_EQUIP_BODY ? sf_tr(i18n, "ui.armor", "ARMOR")
                        : i == SF_EQUIP_HEAD ? sf_tr(i18n, "ui.helmet", "HELMET")
                        : i == SF_EQUIP_FEET ? sf_tr(i18n, "ui.boots", "BOOTS")
                        : sf_tr(i18n, "ui.accessory", "CHARM");
        int hov = it && !inv->shop && pt_in(mx, my, pan.x + 6, ry, pan.w - 12, 12);
        fill_rect(s, pan.x + 6, ry, pan.w - 12, 11, hov ? 0xFF344058u : 0xFF202632u);
        draw_text(s, pan.x + 10, ry + 2, lbl, 0xFF90A0B8u);
        char row[26];
        snprintf(row, sizeof row, "%.24s", item_label(it, &inv->eq_st[i]));
        draw_text(s, pan.x + 64, ry + 2, row, item_cat_color(it));
        if (it && it->durability > 0) { /* wear, red when nearly gone */
            char du[16];
            int cur = inv->eq_st[i].durability, max = it->durability;
            snprintf(du, sizeof du, "%d%%", cur * 100 / max);
            draw_text(s, pan.x + pan.w - text_px_width(du) - 10, ry + 2, du,
                      cur * 4 < max ? 0xFFE06060u : 0xFF90A0B8u);
        }
    }

    int bag_y, row_h, rows;
    inv_panel_geom(inv, &pan, &bag_y, &row_h, &rows);
    fill_rect(s, pan.x + 6, bag_y - 3, pan.w - 12, 1, 0xFF485266u);
    for (int r = 0; r < rows; r++) {
        int i = inv->scroll + r, ry = bag_y + r * row_h;
        int hov = i < inv->bag_count && pt_in(mx, my, pan.x + 6, ry, pan.w - 12, row_h - 1);
        fill_rect(s, pan.x + 6, ry, pan.w - 12, row_h - 1,
                  hov ? 0xFF344058u : 0xFF1A1F28u);
        if (i >= inv->bag_count) continue;
        const sf_item *it = inv->bag[i];
        if (inv->bag_at[i].list == 1) /* on the belt: hollow marker */
            stroke_rect(s, pan.x + 9, ry + 3, 5, 6, item_cat_color(it));
        else
            fill_rect(s, pan.x + 9, ry + 3, 5, 6, item_cat_color(it));
        char nm[24];
        snprintf(nm, sizeof nm, "%.21s", item_label(it, &inv->bag_st[i]));
        draw_text(s, pan.x + 18, ry + 2, nm,
                  inv->bag_st[i].identified ? 0xFFE8EEF6u : 0xFFB8A0E0u);
        char st[24];
        if (inv->shop) { /* trading: what the shop pays */
            int32_t sp = item_sell_price(it, &inv->bag_st[i], inv->price_w);
            if (sp > 0) snprintf(st, sizeof st, "%d", (int)sp);
            else st[0] = 0;
        } else if (!inv->bag_st[i].identified) {
            snprintf(st, sizeof st, "?");
        } else {
            format_item_stat(it, st, sizeof st, i18n);
        }
        if (st[0])
            draw_text(s, pan.x + pan.w - text_px_width(st) - 10, ry + 2, st, 0xFF98D8FFu);
    }
}

/* Returns an unpaid item lifted from a shop back to its shelf. */
static void shop_return_held(sf_inv *inv) {
    if (!inv || !inv->held || !inv->held_shop) return;
    sf_shop *sh = inv->held_shop;
    if (sh->n < MAX_STOCK) {
        sh->stock[sh->n] = inv->held;
        sh->st[sh->n] = inv->held_st;
        sh->n++;
    }
    inv->held = NULL;
    inv->held_shop = NULL;
}

/* Charges gold for inv->held if it came from a shop shelf. Returns 1 if free or paid. */
static int shop_pay_held(sf_inv *inv, int32_t *gold) {
    if (!inv->held_shop) return 1;
    int32_t price = item_buy_price(inv->held, &inv->held_st, inv->price_w);
    if (!gold || price > *gold) return 0;
    *gold -= price;
    inv->gold = *gold;
    inv->held_shop = NULL;
    return 1;
}

static int equip_slot_accepts(const sf_inv *inv, int slot, const sf_item *it,
                              const sf_econ_state *st) {
    if (!it || !st || !st->identified || it->req_level > inv->level) return 0;
    if (slot == SF_EQUIP_WEAPON) return it->cat == SF_ITEM_WEAPON;
    if (slot == SF_EQUIP_HEAD)   return it->cat == SF_ITEM_ARMOR && it->subtype == 0;
    if (slot == SF_EQUIP_BODY)   return it->cat == SF_ITEM_ARMOR && it->subtype == 1;
    if (slot == SF_EQUIP_SHIELD) return it->cat == SF_ITEM_ARMOR && it->subtype == 2 && !player_two_handed(inv);
    if (slot == SF_EQUIP_FEET)   return it->cat == SF_ITEM_ARMOR && it->subtype == 3;
    if (slot >= SF_EQUIP_ACCESSORY && slot < SF_EQUIP_ACCESSORY + 4)
        return it->cat == SF_ITEM_ACCESSORY && item_w(it) == 1;
    return 0;
}

static void record_dbl(sf_inv *inv, uint64_t now_ms, int mx, int my, int src, int a, int b) {
    inv->dbl_ms = now_ms;
    inv->dbl_x = mx;
    inv->dbl_y = my;
    inv->dbl_src = src;
    inv->dbl_a = a;
    inv->dbl_b = b;
}

static int is_dbl_click(const sf_inv *inv, uint64_t now_ms, int mx, int my, int src) {
    if (!inv->dbl_ms || inv->dbl_src != src) return 0;
    int dx = mx - inv->dbl_x, dy = my - inv->dbl_y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return now_ms - inv->dbl_ms <= 350 && dx <= 6 && dy <= 6;
}

/* Uses consumable item (it, st) if applicable. Returns 1 if spent. */
static int use_consumable(sf_inv *inv, sf_audio *au, int *php, int pmax_hp,
                          const sf_item *it, const sf_econ_state *st) {
    (void)st;
    if (!it || it->cat != SF_ITEM_CONSUMABLE) return 0;
    if (it->effect_type == 1) {
        int heal = it->effect_value > 0 ? it->effect_value : 25;
        *php += heal;
        if (*php > pmax_hp) *php = pmax_hp;
        audio_play_sfx(au, 0x38, 0.75f);
        return 1;
    }
    if (it->align_pole != -1 && inv->ps) {
        if (sf_pstat_align_shift(inv->ps->stats, it->align_pole, it->align_step)) {
            audio_play_sfx(au, 0x10, 0.7f);
            return 1;
        }
    }
    return 0;
}

/* A click on bag row i: sells it while trading, else wears or drinks it.
 * Returns 2 when it was sold. */
static int inv_use(sf_inv *inv, sf_audio *au, int *php, int pmax_hp, int i) {
    if (i < 0 || i >= inv->bag_count) return 1;
    const sf_item *it = inv->bag[i];
    if (inv->shop) {
        int32_t sp = item_sell_price(it, &inv->bag_st[i], inv->price_w);
        if (sp <= 0) return 1;
        sf_econ_state st = inv->bag_st[i];
        sf_cell at = inv->bag_at[i];
        inv_remove(inv, i);
        if (!pack_holds_gold(inv, inv->gold + sp)) { inv_put(inv, it, &st, at); return 1; }
        inv->gold += sp;
        audio_play_sfx(au, 0x55, 0.7f);
        return 2;
    }
    if (it->cat <= SF_ITEM_ACCESSORY) {
        if (inv_equip(inv, i)) audio_play_sfx(au, item_move_sfx(it, 3), 0.7f);
    } else if (use_consumable(inv, au, php, pmax_hp, it, &inv->bag_st[i])) {
        inv_remove(inv, i);
    }
    return 1;
}

/* Places inv->held at cell (gx, gy) of `list`, or swaps if it hits a single item
 * (merging gold piles up to 10000). Returns 1 if handled, 0 if blocked. */
static int list_place_or_swap(sf_inv *inv, sf_audio *au, int32_t *gold,
                              int list, int gx, int gy) {
    if (!inv->held) return 0;
    const sf_item *h = inv->held;
    int gw, gh;
    grid_dims(list, &gw, &gh);
    int w = item_w(h), h_cells = item_h(h);

    /* Gold into backpack goes straight to the purse. */
    if (list == 0 && h->cat == SF_ITEM_MISC && h->id == 0) {
        if (!gold || !pack_holds_gold(inv, *gold + inv->held_st.amount)) return 0;
        if (!shop_pay_held(inv, gold)) return 0;
        *gold += inv->held_st.amount;
        inv->gold = *gold;
        audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
        inv->held = NULL;
        return 1;
    }
    /* Landmine into backpack adds to the player's mine stock if below cap. */
    if (list == 0 && h->cat == SF_ITEM_MISC && h->id == 1 && inv->ps && inv->eff) {
        if (inv->ps->mines >= inv->eff[SF_PS_MINE_MAX]) return 0;
        if (!shop_pay_held(inv, gold)) return 0;
        inv->ps->mines++;
        audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
        inv->held = NULL;
        return 1;
    }
    /* Special items clicked onto backpack land in their dedicated special list. */
    if (list == 0 && h->key_slot >= 0 && h->key_slot < NSPEC) {
        int sl = SPEC_LIST0 + h->key_slot;
        if (list_item_at(inv, sl, h->key_x, h->key_y) >= 0) return 0;
        if (!shop_pay_held(inv, gold)) return 0;
        inv_put(inv, h, &inv->held_st, (sf_cell){ sl, h->key_x, h->key_y });
        audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
        inv->held = NULL;
        return 1;
    }
    if (list == 1 && h->cat != SF_ITEM_CONSUMABLE) return 0;
    if (gx < 0 || gy < 0 || gx + w > gw || gy + h_cells > gh) return 0;

    int first = -1, hits = 0;
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list != list) continue;
        int iw = item_w(inv->bag[i]), ih = item_h(inv->bag[i]);
        if (gx < c->gx + iw && gx + w > c->gx && gy < c->gy + ih && gy + h_cells > c->gy) {
            hits++;
            if (first < 0) first = i;
        }
    }
    if (hits >= 2) return 0;

    if (!shop_pay_held(inv, gold)) return 0;
    if (hits == 0) {
        inv_put(inv, h, &inv->held_st, (sf_cell){ list, gx, gy });
        audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
        inv->held = NULL;
        return 1;
    }
    /* Single overlap: merge gold piles or swap onto cursor. */
    if (h->cat == SF_ITEM_MISC && h->id == 0 &&
        inv->bag[first]->cat == SF_ITEM_MISC && inv->bag[first]->id == 0) {
        int32_t room = SF_ECON_GOLD_PILE - inv->bag_st[first].amount;
        if (inv->held_st.amount <= room) {
            inv->bag_st[first].amount += inv->held_st.amount;
            inv->held = NULL;
        } else {
            inv->bag_st[first].amount = SF_ECON_GOLD_PILE;
            inv->held_st.amount -= room;
        }
        audio_play_sfx(au, 0x55, 0.7f);
        return 1;
    }
    const sf_item *old = inv->bag[first];
    sf_econ_state old_st = inv->bag_st[first];
    sf_econ_state h_st = inv->held_st;
    inv_remove(inv, first);
    inv_put(inv, h, &h_st, (sf_cell){ list, gx, gy });
    inv->held = old;
    inv->held_st = old_st;
    inv->held_shop = NULL;
    audio_play_sfx(au, item_move_sfx(old, 0), 0.7f);
    return 1;
}

static int list_click_cell(sf_inv *inv, sf_audio *au, int32_t *gold,
                           int list, int gx0, int gy0, int mx, int my,
                           int src_tag, uint64_t now_ms) {
    if (!inv->held) {
        int gx = (mx - gx0) / CELL, gy = (my - gy0) / CELL;
        int gw, gh;
        grid_dims(list, &gw, &gh);
        if (gx < 0 || gy < 0 || gx >= gw || gy >= gh) return 0;
        int idx = list_item_at(inv, list, gx, gy);
        if (idx < 0) return 0;
        inv->held = inv->bag[idx];
        inv->held_st = inv->bag_st[idx];
        inv->held_shop = NULL;
        record_dbl(inv, now_ms, mx, my, src_tag, inv->bag_at[idx].gx, inv->bag_at[idx].gy);
        inv_remove(inv, idx);
        audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
        return 1;
    }
    int w = item_w(inv->held), h = item_h(inv->held);
    int hx = mx - (w * CELL) / 2 - gx0;
    int hy = my - (h * CELL) / 2 - gy0;
    int gx = hx < 0 ? -1 : hx / CELL;
    int gy = hy < 0 ? -1 : hy / CELL;
    return list_place_or_swap(inv, au, gold, list, gx, gy);
}

/* Drops/places a single item held from double-click back into its source if action refused. */
static void dbl_restore_cell(sf_inv *inv, int list, int gx, int gy) {
    if (!inv->held) return;
    inv_put(inv, inv->held, &inv->held_st, (sf_cell){ list, gx, gy });
    inv->held = NULL;
    inv->held_shop = NULL;
}

static int handle_inv_click(sf_inv *inv, const sf_ui_layout *ui, const sf_i18n *i18n,
                            sf_audio *au, int32_t *gold, int *php, int pmax_hp,
                            int mx, int my, int button, uint64_t now_ms) {
    int bw = text_px_width(sf_tr(i18n, "ui.inv_btn", "[INV]")) + 8;
    sf_ui_rect btn = sf_ui_resolve(ui, "inv_button", SCREEN_W, SCREEN_H, bw, 14);
    if (btn.w < bw) btn.w = bw;
    if (!g_game_ui && button == SDL_BUTTON_LEFT && pt_in(mx, my, btn.x, btn.y, btn.w, btn.h)) {
        inv->open ^= 1;
        return 1;
    }
    if (inv->open && has_window(inv)) {
        if (!pt_in(mx, my, WIN_X, 0, WIN_W, WIN_H)) return 0;
        if (button == SDL_BUTTON_LEFT && !inv->shop && !inv->held &&
            pt_in(mx, my, WIN_X + SPEC_BTN_X, SPEC_BTN_Y, SPEC_BTN_W, SPEC_BTN_H)) {
            inv->open = 0;
            inv->special_open = 1;
            audio_play_sfx(au, 0x3a, 0.7f);
            return 1;
        }
        /* Landmine box: WIN_X + 16..61, y 88..133 */
        if (button == SDL_BUTTON_LEFT && pt_in(mx, my, WIN_X + 16, 88, 46, 46)) {
            if (!inv->held && inv->ps && inv->ps->mines > 0 && inv->bank && inv->bank->has_ibn) {
                const sf_item *mine = sf_ibn_find(&inv->bank->ibn, SF_ITEM_MISC, 1);
                if (mine) {
                    state_plain(mine, &inv->held_st);
                    inv->held = mine;
                    inv->held_shop = NULL;
                    inv->ps->mines--;
                    audio_play_sfx(au, item_move_sfx(mine, 0), 0.7f);
                }
            } else if (inv->held && inv->held->cat == SF_ITEM_MISC && inv->held->id == 1 &&
                       inv->ps && inv->eff && inv->ps->mines < inv->eff[SF_PS_MINE_MAX] &&
                       shop_pay_held(inv, gold)) {
                audio_play_sfx(au, item_move_sfx(inv->held, 1), 0.7f);
                inv->ps->mines++;
                inv->held = NULL;
            }
            return 1;
        }
        /* Transfer box: WIN_X + 16..71, y 140..211 -> moves held to WH_LIST (or special list) */
        if (button == SDL_BUTTON_LEFT && inv->held && pt_in(mx, my, WIN_X + 16, 140, 56, 72)) {
            const sf_item *h = inv->held;
            if (h->key_slot >= 0 && h->key_slot < NSPEC) {
                int sl = SPEC_LIST0 + h->key_slot;
                if (list_item_at(inv, sl, h->key_x, h->key_y) < 0 && shop_pay_held(inv, gold)) {
                    inv_put(inv, h, &inv->held_st, (sf_cell){ sl, h->key_x, h->key_y });
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                }
            } else if (h->cat == SF_ITEM_MISC && h->id == 0) {
                if (shop_pay_held(inv, gold)) {
                    int32_t left = inv->held_st.amount;
                    for (int i = 0; i < inv->bag_count && left > 0; i++) {
                        if (inv->bag_at[i].list == WH_LIST &&
                            inv->bag[i]->cat == SF_ITEM_MISC && inv->bag[i]->id == 0 &&
                            inv->bag_st[i].amount < SF_ECON_GOLD_PILE) {
                            int32_t add = SF_ECON_GOLD_PILE - inv->bag_st[i].amount;
                            if (left < add) add = left;
                            inv->bag_st[i].amount += add;
                            left -= add;
                        }
                    }
                    int gx, gy;
                    while (left > 0 && grid_find(inv, WH_LIST, 1, 1, &gx, &gy)) {
                        sf_econ_state gst = inv->held_st;
                        gst.amount = left > SF_ECON_GOLD_PILE ? SF_ECON_GOLD_PILE : left;
                        inv_put(inv, h, &gst, (sf_cell){ WH_LIST, gx, gy });
                        left -= gst.amount;
                    }
                    audio_play_sfx(au, 0x55, 0.7f);
                    if (left <= 0) inv->held = NULL;
                    else inv->held_st.amount = left;
                }
            } else {
                int gx, gy;
                if (grid_find(inv, WH_LIST, item_w(h), item_h(h), &gx, &gy) &&
                    shop_pay_held(inv, gold)) {
                    inv_put(inv, h, &inv->held_st, (sf_cell){ WH_LIST, gx, gy });
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                }
            }
            return 1;
        }
        /* Equipment boxes 0..8 */
        for (int i = 0; i < NEQ_BOX; i++) {
            if (!pt_in(mx, my, WIN_X + EQ_BOX[i].x, EQ_BOX[i].y, EQ_BOX[i].w, EQ_BOX[i].h))
                continue;
            int slot = EQ_BOX[i].slot;
            if (button == SDL_BUTTON_RIGHT && !inv->held && !inv->shop) {
                if (inv_unequip(inv, slot)) audio_play_sfx(au, item_move_sfx(inv->eq[slot], 0), 0.7f);
                return 1;
            }
            if (button != SDL_BUTTON_LEFT) return 1;
            if (!inv->held) {
                if (!inv->eq[slot]) return 1;
                inv->held = inv->eq[slot];
                inv->held_st = inv->eq_st[slot];
                inv->held_shop = NULL;
                inv->eq[slot] = NULL;
                record_dbl(inv, now_ms, mx, my, DBL_EQUIP, slot, 0);
                audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
                return 1;
            }
            if (is_dbl_click(inv, now_ms, mx, my, DBL_EQUIP) && inv->dbl_a == slot && !inv->held_shop) {
                inv->dbl_ms = 0;
                const sf_item *h = inv->held;
                if (inv_add(inv, h, &inv->held_st)) {
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                } else {
                    inv->eq[slot] = h;
                    inv->eq_st[slot] = inv->held_st;
                    inv->held = NULL;
                }
                return 1;
            }
            if (!equip_slot_accepts(inv, slot, inv->held, &inv->held_st)) return 1;
            if (!shop_pay_held(inv, gold)) return 1;
            const sf_item *old = inv->eq[slot];
            sf_econ_state old_st = inv->eq_st[slot];
            inv->eq[slot] = inv->held;
            inv->eq_st[slot] = inv->held_st;
            audio_play_sfx(au, item_move_sfx(inv->held, 3), 0.7f);
            if (old) {
                inv->held = old;
                inv->held_st = old_st;
                inv->held_shop = NULL;
            } else {
                inv->held = NULL;
            }
            return 1;
        }
        /* Backpack 9x4 grid */
        if (mx >= WIN_X + GRID_X && my >= GRID_Y &&
            mx < WIN_X + GRID_X + PACK_W * CELL && my < GRID_Y + PACK_H * CELL) {
            int gx = (mx - WIN_X - GRID_X) / CELL, gy = (my - GRID_Y) / CELL;
            if (button == SDL_BUTTON_RIGHT && !inv->held) {
                int n = pack_item_at(inv, gx, gy);
                if (n >= 0) return inv_use(inv, au, php, pmax_hp, n);
                return 1;
            }
            if (button == SDL_BUTTON_LEFT) {
                if (inv->held && is_dbl_click(inv, now_ms, mx, my, DBL_PACK) && !inv->held_shop) {
                    inv->dbl_ms = 0;
                    const sf_item *h = inv->held;
                    sf_econ_state h_st = inv->held_st;
                    if (inv->shop) {
                        int32_t sp = item_sell_price(h, &h_st, inv->price_w);
                        if (sp > 0 && gold && pack_holds_gold(inv, *gold + sp)) {
                            *gold += sp;
                            inv->gold = *gold;
                            audio_play_sfx(au, 0x55, 0.7f);
                            inv->held = NULL;
                            return 2;
                        }
                        dbl_restore_cell(inv, 0, inv->dbl_a, inv->dbl_b);
                        return 1;
                    }
                    if (h->cat <= SF_ITEM_ACCESSORY) {
                        int slot = equip_slot_of(inv, h);
                        if (slot >= 0 && equip_slot_accepts(inv, slot, h, &h_st)) {
                            const sf_item *old = inv->eq[slot];
                            sf_econ_state old_st = inv->eq_st[slot];
                            inv->eq[slot] = h;
                            inv->eq_st[slot] = h_st;
                            inv->held = NULL;
                            if (old) {
                                int ok = inv_put(inv, old, &old_st, (sf_cell){ 0, inv->dbl_a, inv->dbl_b });
                                if (!ok && !inv_add(inv, old, &old_st)) {
                                    inv->eq[slot] = old;
                                    inv->eq_st[slot] = old_st;
                                    inv_put(inv, h, &h_st, (sf_cell){ 0, inv->dbl_a, inv->dbl_b });
                                    return 1;
                                }
                            }
                            audio_play_sfx(au, item_move_sfx(h, 3), 0.7f);
                            return 1;
                        }
                    } else if (use_consumable(inv, au, php, pmax_hp, h, &h_st)) {
                        inv->held = NULL;
                        return 1;
                    }
                    dbl_restore_cell(inv, 0, inv->dbl_a, inv->dbl_b);
                    return 1;
                }
                list_click_cell(inv, au, gold, 0, WIN_X + GRID_X, GRID_Y, mx, my, DBL_PACK, now_ms);
            }
            return 1;
        }
        /* Right-clicking empty background of item window closes it (outside trade). */
        if (button == SDL_BUTTON_RIGHT && !inv->shop && !inv->held) {
            inv->open = 0;
            return 1;
        }
        return 1;
    }
    if (button != SDL_BUTTON_LEFT) return 0;
    sf_ui_rect pan = inv_panel(ui);
    if (!inv->open || !pt_in(mx, my, pan.x, pan.y, pan.w, pan.h))
        return 0;

    int slots[9];
    int neq = inv_eq_rows(inv, slots);
    for (int r = 0; r < neq; r++) {
        if (!pt_in(mx, my, pan.x + 6, pan.y + 21 + r * 13, pan.w - 12, 12)) continue;
        if (!inv->shop && inv_unequip(inv, slots[r])) audio_play_sfx(au, 0x37, 0.7f);
        return 1;
    }
    int bag_y, row_h, rows;
    inv_panel_geom(inv, &pan, &bag_y, &row_h, &rows);
    for (int r = 0; r < rows; r++)
        if (pt_in(mx, my, pan.x + 6, bag_y + r * row_h, pan.w - 12, row_h - 1))
            return inv_use(inv, au, php, pmax_hp, inv->scroll + r);
    return 1;
}

/* ---- The storage & warehouse windows (Status.njp 14 and 15, left half) ----
 * Storage: ten tabs 24 wide from x 24 at y 41..64, CLOSE at 272..295 x 40..55.
 * Warehouse (store_wh == 1): single 9x10 grid without tabs (lists[2] / WH_LIST). */
enum { STORE_GX = 16, STORE_GY = 72, STORE_TAB_X = 24, STORE_TAB_Y = 41, STORE_TAB_W = 24 };

static int store_tab_ok(const sf_inv *inv, int t) {
    return t >= 0 && t < NSTORES && (t == 0 || (inv->store_ok && inv->store_ok[t] != 0));
}

/* Index of the bag entry covering cell (gx, gy) of a list, -1 = none. */
static int list_item_at(const sf_inv *inv, int list, int gx, int gy) {
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list == list && gx >= c->gx && gx < c->gx + item_w(inv->bag[i]) &&
            gy >= c->gy && gy < c->gy + item_h(inv->bag[i]))
            return i;
    }
    return -1;
}

static void draw_store_ui(sf_surface *s, const sf_inv *inv, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    if (!inv->store_open || !b || !b->has_status) return;
    fill_rect(s, 8, 8, 304, 400, 0xFF0C0808u);
    hud_pattern(s, &b->status, 14, 0, 0);
    hud_pattern(s, &b->status, 15, 0, 200);
    if (!inv->store_wh) {
        for (int t = 0; t < NSTORES; t++)
            hud_pattern(s, &b->status, !store_tab_ok(inv, t) ? 25 : t == inv->store_tab ? 23 : 22,
                        STORE_TAB_X + t * STORE_TAB_W, STORE_TAB_Y);
    }
    hud_pattern(s, &b->status, pt_in(mx, my, 272, 40, 24, 16) ? 28 : 27, 272, 40);
    int list = inv->store_wh ? WH_LIST : STORE_LIST0 + inv->store_tab;
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list != list) continue;
        int x = STORE_GX + c->gx * CELL, y = STORE_GY + c->gy * CELL;
        int w = item_w(inv->bag[i]) * CELL, h = item_h(inv->bag[i]) * CELL;
        draw_icon_ex(s, b, inv->bag[i], &inv->bag_st[i], x, y, w, h, 1000, inv->tick);
    }
}

/* Clicks while storage/warehouse is open. Returns 1 if handled. */
static int handle_store_click(sf_inv *inv, sf_audio *au, int32_t *gold, int *php, int pmax_hp,
                              int mx, int my, int button, uint64_t now_ms) {
    if (!inv->store_open) return 0;
    if (!pt_in(mx, my, 0, 0, 320, 412)) return 0;
    int list = inv->store_wh ? WH_LIST : STORE_LIST0 + inv->store_tab;
    if (button == SDL_BUTTON_LEFT && !inv->store_wh) {
        for (int t = 0; t < NSTORES; t++)
            if (pt_in(mx, my, STORE_TAB_X + t * STORE_TAB_W, STORE_TAB_Y, STORE_TAB_W, 24) &&
                store_tab_ok(inv, t)) {
                inv->store_tab = t;
                audio_play_sfx(au, 0x3a, 0.6f);
                return 1;
            }
    }
    if (button == SDL_BUTTON_LEFT && pt_in(mx, my, 272, 40, 24, 16)) {
        inv->store_open = 0;
        audio_play_sfx(au, 0x3a, 0.6f);
        return 1;
    }
    if (pt_in(mx, my, STORE_GX, STORE_GY, STORE_W * CELL, STORE_H * CELL)) {
        int gx = (mx - STORE_GX) / CELL, gy = (my - STORE_GY) / CELL;
        if (button == SDL_BUTTON_RIGHT && !inv->held) {
            int n = list_item_at(inv, list, gx, gy);
            if (n >= 0) {
                if (inv->bag[n]->cat == SF_ITEM_CONSUMABLE &&
                    use_consumable(inv, au, php, pmax_hp, inv->bag[n], &inv->bag_st[n])) {
                    inv_remove(inv, n);
                } else {
                    int bx, by;
                    if (inv->bag[n]->cat == SF_ITEM_MISC && inv->bag[n]->id == 0) {
                        if (gold && pack_holds_gold(inv, *gold + inv->bag_st[n].amount)) {
                            *gold += inv->bag_st[n].amount;
                            inv->gold = *gold;
                            audio_play_sfx(au, 0x55, 0.7f);
                            inv_remove(inv, n);
                        }
                    } else if (pack_find(inv, item_w(inv->bag[n]), item_h(inv->bag[n]),
                                         gold_piles(inv->gold), &bx, &by)) {
                        inv->bag_at[n] = (sf_cell){ 0, bx, by };
                        audio_play_sfx(au, item_move_sfx(inv->bag[n], 1), 0.7f);
                    }
                }
            }
            return 1;
        }
        if (button == SDL_BUTTON_LEFT) {
            if (inv->held && is_dbl_click(inv, now_ms, mx, my, DBL_STORE) && !inv->held_shop) {
                inv->dbl_ms = 0;
                const sf_item *h = inv->held;
                if (h->cat == SF_ITEM_MISC && h->id == 0) {
                    if (gold && pack_holds_gold(inv, *gold + inv->held_st.amount)) {
                        *gold += inv->held_st.amount;
                        inv->gold = *gold;
                        audio_play_sfx(au, 0x55, 0.7f);
                        inv->held = NULL;
                        return 1;
                    }
                } else if (inv_add(inv, h, &inv->held_st)) {
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                    return 1;
                }
                dbl_restore_cell(inv, list, inv->dbl_a, inv->dbl_b);
                return 1;
            }
            list_click_cell(inv, au, gold, list, STORE_GX, STORE_GY, mx, my, DBL_STORE, now_ms);
        }
        return 1;
    }
    if (button == SDL_BUTTON_RIGHT && !inv->held) {
        inv->store_open = 0;
        return 1;
    }
    return 1;
}

/* Handles mouse clicks on the shop window (left half / fallback panel). */
static int handle_shop_click(sf_inv *inv, const sf_ui_layout *ui, sf_audio *au, int32_t *gold,
                             int mx, int my, int button, uint64_t now_ms) {
    if (!inv->shop) return 0;
    int in_shop = trade_window(inv) ? pt_in(mx, my, 0, 0, 320, 412) : (shop_row_at(inv, ui, mx, my) >= 0);
    if (!in_shop) return 0;
    inv->gold = *gold;
    int row = shop_row_at(inv, ui, mx, my);
    if (button == SDL_BUTTON_RIGHT && !inv->held && row >= 0) {
        const sf_item *it = inv->shop->stock[row];
        if (it->cat == SF_ITEM_MISC && it->id == 1 && inv->ps && inv->eff &&
            inv->ps->mines < inv->eff[SF_PS_MINE_MAX]) {
            int32_t pr = item_buy_price(it, &inv->shop->st[row], inv->price_w);
            if (pr <= *gold) {
                *gold = inv->gold = *gold - pr;
                inv->ps->mines++;
                for (int k = row; k + 1 < inv->shop->n; k++) {
                    inv->shop->stock[k] = inv->shop->stock[k + 1];
                    inv->shop->st[k] = inv->shop->st[k + 1];
                }
                inv->shop->n--;
                shop_scroll_by(inv, ui, 0);
                audio_play_sfx(au, 0x37, 0.7f);
            }
        } else if (shop_buy(inv, ui, gold, row)) {
            audio_play_sfx(au, 0x37, 0.7f);
        }
        return 1;
    }
    if (button != SDL_BUTTON_LEFT) return 1;
    if (!inv->held) {
        if (row < 0) return 1;
        if (!trade_window(inv)) {
            if (shop_buy(inv, ui, gold, row)) audio_play_sfx(au, 0x37, 0.7f);
            return 1;
        }
        int32_t price = item_buy_price(inv->shop->stock[row], &inv->shop->st[row], inv->price_w);
        if (price > *gold) return 1;
        inv->held = inv->shop->stock[row];
        inv->held_st = inv->shop->st[row];
        inv->held_shop = inv->shop;
        for (int k = row; k + 1 < inv->shop->n; k++) {
            inv->shop->stock[k] = inv->shop->stock[k + 1];
            inv->shop->st[k] = inv->shop->st[k + 1];
        }
        inv->shop->n--;
        shop_scroll_by(inv, ui, 0);
        record_dbl(inv, now_ms, mx, my, DBL_SHOP, row, 0);
        audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
        return 1;
    }
    if (inv->held_shop) {
        if (is_dbl_click(inv, now_ms, mx, my, DBL_SHOP)) {
            inv->dbl_ms = 0;
            const sf_item *h = inv->held;
            sf_econ_state st = inv->held_st;
            int32_t price = item_buy_price(h, &st, inv->price_w);
            int bought = 0;
            if (price <= *gold) {
                if (h->cat == SF_ITEM_MISC && h->id == 1 && inv->ps && inv->eff &&
                    inv->ps->mines < inv->eff[SF_PS_MINE_MAX]) {
                    inv->ps->mines++;
                    bought = 1;
                } else if (h->cat == SF_ITEM_CONSUMABLE) {
                    int bx, by;
                    if (grid_find(inv, 1, 1, 1, &bx, &by)) {
                        inv_put(inv, h, &st, (sf_cell){ 1, bx, by });
                        bought = 1;
                    } else if (inv_add(inv, h, &st)) {
                        bought = 1;
                    }
                } else if (inv_add(inv, h, &st)) {
                    bought = 1;
                }
            }
            if (bought) {
                *gold = inv->gold = *gold - price;
                inv->held = NULL;
                inv->held_shop = NULL;
                audio_play_sfx(au, 0x37, 0.7f);
            } else {
                shop_return_held(inv);
            }
            return 1;
        }
        /* Single click back on shop shelf returns the unpaid item (or swaps if affordable). */
        const sf_item *pick = row >= 0 ? inv->shop->stock[row] : NULL;
        sf_econ_state pick_st = {0};
        if (pick) pick_st = inv->shop->st[row];
        int32_t pick_p = pick ? item_buy_price(pick, &pick_st, inv->price_w) : 0;
        if (pick && pick_p <= *gold) {
            inv->shop->stock[row] = inv->held;
            inv->shop->st[row] = inv->held_st;
            inv->held = pick;
            inv->held_st = pick_st;
            audio_play_sfx(au, item_move_sfx(pick, 0), 0.7f);
        } else {
            shop_return_held(inv);
            audio_play_sfx(au, 0x3a, 0.6f);
        }
        return 1;
    }
    /* Player is holding their own item -> sell it. */
    int32_t sp = item_sell_price(inv->held, &inv->held_st, inv->price_w);
    if (sp > 0 && pack_holds_gold(inv, *gold + sp)) {
        *gold = inv->gold = *gold + sp;
        inv->held = NULL;
        audio_play_sfx(au, 0x55, 0.7f);
    }
    return 1;
}

/* ---- Scenario scripts: dialogue box and host callbacks ---- */

/* Script text is CP932 with hard line breaks; only its ASCII part has glyphs. */
static void scs_text_to_ascii(char *dst, size_t sz, const char *src) {
    size_t o = 0;
    const unsigned char *p = (const unsigned char *)src;
    while (*p && o + 1 < sz) {
        unsigned char c = *p;
        if ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) {
            if (!p[1]) break;
            if (c == 0x81 && p[1] == 0x40) dst[o++] = ' ';      /* fullwidth space */
            else if (c == 0x81 && p[1] == 0x45) dst[o++] = '-'; /* menu bullet */
            else dst[o++] = '?';
            p += 2;
        } else if (c == '\r') {
            p++;
        } else {
            dst[o++] = c < 0x80 ? (char)c : '?';
            p++;
        }
    }
    dst[o] = 0;
}

/* Translations are UTF-8 on one line; "\n" in them is a line break. */
static void tr_text_to_latin1(char *dst, size_t sz, const char *src) {
    size_t o = 0;
    const char *p = src;
    while (*p && o + 1 < sz) {
        if (p[0] == '\\' && p[1] == 'n') { dst[o++] = '\n'; p += 2; continue; }
        dst[o++] = (char)next_latin1(&p);
    }
    dst[o] = 0;
}

static int line_is_blank(const char *l) {
    while (*l == ' ') l++;
    return *l == 0;
}

static int dlg_wrap(const char *txt, int cols, char lines[][DLG_COLS + 1], int max_lines) {
    int n = 0;
    const char *p = txt;
    if (cols > DLG_COLS) cols = DLG_COLS;
    if (cols < 8) cols = 8;
    while (*p && n < max_lines) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        do {
            size_t take = len;
            if (take > (size_t)cols) {
                take = (size_t)cols;
                while (take > 0 && p[take] != ' ') take--;
                if (take == 0) take = (size_t)cols;
            }
            memcpy(lines[n], p, take);
            lines[n][take] = 0;
            n++;
            p += take;
            len -= take;
            while (len > 0 && *p == ' ') { p++; len--; }
        } while (len > 0 && n < max_lines);
        p = eol ? eol + 1 : p + len;
    }
    while (n > 0 && line_is_blank(lines[n - 1])) n--;
    return n;
}

/* Wraps the message and places the panel. A menu drops its blank lines and
 * grows the panel upwards so that every choice is on screen at once. */
/* The game's framed window (Status.njp pattern 10, 640x415), NULL = flat box.
 * A box of any smaller size takes one corner of the art in each quadrant, so
 * the border stays whole however much text it has to hold. */
static const sf_upd *g_frame_art;
enum { FRAME_PAT = 10, FRAME_X = 24, FRAME_Y = 32 };

static void draw_frame(sf_surface *s, const sf_upd *u, int x, int y, int w, int h) {
    if (x < 0 || y < 0 || x + w > s->w || y + h > s->h || FRAME_PAT >= u->npatterns) return;
    const int32_t *r = u->patterns[FRAME_PAT].rect;
    for (int q = 0; q < 4; q++) {
        int right = q & 1, low = q >> 1;
        int x0 = x + (right ? w / 2 : 0), y0 = y + (low ? h / 2 : 0);
        sf_surface part = { s->px + y0 * s->pitch + x0, right ? w - w / 2 : w / 2,
                            low ? h - h / 2 : h / 2, s->pitch };
        int ax = (right ? x + w - r[2] : x) - x0, ay = (low ? y + h - r[3] : y) - y0;
        sf_draw_pattern(&part, u, FRAME_PAT, ax - r[0], ay - r[1], -1);
    }
}

/* Camera of the frame being shown, for balloons that follow their speaker. */
static int g_cam_x, g_cam_y;

enum { BALLOON_COLS = DLG_COLS < 66 ? DLG_COLS : 66, BALLOON_ROWS = 28 };

/* The speaker's feet on screen. */
static void balloon_anchor(const sf_dlg *d, int *x, int *y) {
    int sx, sy;
    sf_obl_world_to_pixel(d->wx, d->wy, &sx, &sy);
    *x = sx - g_cam_x;
    *y = sy - g_cam_y;
}

/* Drops blank lines, as menus do. */
static int dlg_squeeze(char lines[][DLG_COLS + 1], int n) {
    int k = 0;
    for (int i = 0; i < n; i++)
        if (!line_is_blank(lines[i])) {
            if (k != i) memcpy(lines[k], lines[i], sizeof lines[k]);
            k++;
        }
    return k;
}

static int balloon_layout(const sf_dlg *d, char lines[][DLG_COLS + 1],
                          sf_ui_rect *pan, int *rows) {
    int n = dlg_wrap(d->text, BALLOON_COLS, lines, DLG_MAX_LINES), widest = 1, x, y;
    if (d->nitems > 0) n = dlg_squeeze(lines, n);
    while (n > 0 && line_is_blank(lines[n - 1])) n--;
    for (int i = 0; i < n; i++) {
        int len = 0;
        for (const char *c = lines[i]; *c; c++) len += *c != '~';
        if (len > widest) widest = len;
    }
    *rows = n < 1 ? 1 : n < BALLOON_ROWS ? n : BALLOON_ROWS;
    pan->w = widest * 6 + 22;
    pan->h = *rows * DLG_LINE_H + 20;
    balloon_anchor(d, &x, &y);
    pan->x = x - pan->w / 2;
    pan->y = y - 80 - pan->h;
    if (pan->x > SCREEN_W - pan->w - 4) pan->x = SCREEN_W - pan->w - 4;
    if (pan->x < 4) pan->x = 4;
    if (pan->y < 4) pan->y = 4;
    return n;
}

/* White, black edged, rounded, with a tail down towards the speaker. */
static void draw_balloon(sf_surface *s, const sf_dlg *d, const sf_ui_rect *p) {
    enum { R = 5, TAIL = 13 };
    const uint32_t black = 0xFF000000u, white = 0xFFFFFFFFu;
    static const int cut[R] = { 5, 3, 2, 1, 1 };
    for (int r = 0; r < p->h; r++) {
        int e = r < p->h - 1 - r ? r : p->h - 1 - r;
        int in = e < R ? cut[e] : 0;
        fill_rect(s, p->x + in, p->y + r, p->w - 2 * in, 1, black);
        if (r > 0 && r < p->h - 1)
            fill_rect(s, p->x + in + 1, p->y + r, p->w - 2 * in - 2, 1, white);
    }
    int x, y;
    balloon_anchor(d, &x, &y);
    int bottom = p->y + p->h - 1;
    int bx = x + 4;
    if (bx > p->x + p->w - 24) bx = p->x + p->w - 24;
    if (bx < p->x + 12) bx = p->x + 12;
    for (int r = 0; r < TAIL; r++) {
        int w = 14 - r, left = bx - r / 3;
        fill_rect(s, left, bottom + r, w, 1, black);
        if (w > 2) fill_rect(s, left + 1, bottom + r, w - 2, 1, white);
    }
}

static int dlg_layout(const sf_dlg *d, const sf_ui_layout *ui, char lines[][DLG_COLS + 1],
                      sf_ui_rect *pan, int *rows) {
    if (d->anchored) return balloon_layout(d, lines, pan, rows);
    *pan = sf_ui_resolve(ui, "dlg_panel", SCREEN_W, SCREEN_H, 560, 96);
    int n = dlg_wrap(d->text, (pan->w - 16) / 6, lines, DLG_MAX_LINES);
    *rows = (pan->h - 38) / DLG_LINE_H;
    if (*rows < 1) *rows = 1;
    if (d->nitems > 0) {
        int k = 0;
        for (int i = 0; i < n; i++)
            if (!line_is_blank(lines[i])) {
                if (k != i) memcpy(lines[k], lines[i], sizeof lines[k]);
                k++;
            }
        n = k;
        int max_rows = (SCREEN_H - 8 - 38) / DLG_LINE_H;
        int want = n < max_rows ? n : max_rows;
        if (want > *rows) {
            int bottom = pan->y + pan->h;
            *rows = want;
            pan->h = 38 + want * DLG_LINE_H;
            pan->y = bottom - pan->h;
        }
    }
    /* Room for the frame around the text. */
    if (g_frame_art && pan->y + pan->h + FRAME_Y > SCREEN_H) pan->y = SCREEN_H - FRAME_Y - pan->h;
    return n;
}

/* ---- the warp gate's window ----
 * Status.njp pattern 13 on the left half, 11 and 12 its page arrows. The last
 * menu item ("stay here") sits between them. */
enum { GATE_PER = 15, GATE_ROW = 20, GATE_X = 40, GATE_Y = 54, GATE_W = 240,
       GATE_PREV = -2, GATE_NEXT = -3 };

static int gate_walk(sf_surface *s, const sf_dlg *d, int mx, int my, int hot) {
    int places = d->nitems - 1, hit = -1;
    int page = d->sel < places ? d->sel / GATE_PER : (places - 1) / GATE_PER;
    if (page < 0) page = 0;
    if (s) {
        fill_rect(s, 8, 8, 304, 400, 0xFF0C0808u);
        hud_pattern(s, g_frame_art, 13, 0, 0);
    }
    const char *line = d->text;
    for (int i = 0; i < d->nitems; i++) {
        const char *a = strchr(line, '~'), *b = a ? strchr(a + 1, '~') : NULL;
        if (!b) break;
        line = b + 1;
        char name[64];
        snprintf(name, sizeof name, "%.*s", (int)(b - a - 1), a + 1);
        int y;
        if (i == places) y = 370;
        else if (i / GATE_PER == page) y = GATE_Y + (i % GATE_PER) * GATE_ROW;
        else continue;
        int x = (320 - (int)strlen(name) * 6) / 2;
        if (pt_in(mx, my, i == places ? x - 8 : GATE_X, y,
                  i == places ? (int)strlen(name) * 6 + 16 : GATE_W, GATE_ROW))
            hit = i;
        if (s)
            for (int k = 0; name[k]; k++)
                draw_glyph(s, x + k * 6, y + 6, (unsigned char)name[k],
                           i == hot ? 0xFFFFE070u : 0xFFE8EEF6u);
    }
    if (places > GATE_PER) {
        if (page > 0) {
            if (pt_in(mx, my, 45, 368, 33, 16)) hit = GATE_PREV;
            if (s) hud_pattern(s, g_frame_art, 11, 45, 368);
        }
        if ((page + 1) * GATE_PER < places) {
            if (pt_in(mx, my, 243, 368, 32, 16)) hit = GATE_NEXT;
            if (s) hud_pattern(s, g_frame_art, 12, 243, 368);
        }
    }
    return hit;
}

/* Draws the box when `s` is given. Returns the menu item under (mx, my), or -1. */
static int dlg_walk(sf_surface *s, const sf_dlg *d, const sf_ui_layout *ui, const sf_i18n *i18n,
                    int mx, int my, int hot) {
    static char lines[DLG_MAX_LINES][DLG_COLS + 1];
    sf_ui_rect pan;
    int rows, hit = -1;
    if (!d->open) return -1;
    if (d->gate && g_frame_art) return gate_walk(s, d, mx, my, hot);
    int n = dlg_layout(d, ui, lines, &pan, &rows);

    if (s && d->anchored) {
        draw_balloon(s, d, &pan);
    } else if (s) {
        if (g_frame_art) {
            draw_frame(s, g_frame_art, pan.x - FRAME_X, pan.y - FRAME_Y,
                       pan.w + 2 * FRAME_X, pan.h + 2 * FRAME_Y);
        } else {
            fill_rect(s, pan.x, pan.y, pan.w, pan.h, 0xEC161A22u);
            stroke_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFFF0D060u);
        }
        if (d->speaker[0]) {
            char key[96];
            snprintf(key, sizeof key, "npc.%s", d->speaker);
            draw_text(s, pan.x + 8, pan.y + 7, sf_tr(i18n, key, d->speaker), 0xFFF0D880u);
        }
        fill_rect(s, pan.x + 6, pan.y + 17, pan.w - 12, 1, 0xFF485266u);
    }

    int item = 0;
    for (int r = 0; r < rows && d->line0 + r < n; r++) {
        int x = pan.x + (d->anchored ? 11 : 8), in_item = 0;
        int y = pan.y + (d->anchored ? 11 : 24) + r * DLG_LINE_H;
        for (const unsigned char *c = (const unsigned char *)lines[d->line0 + r]; *c; c++) {
            if (*c == '~') {
                if (in_item) item++;
                in_item = !in_item;
                continue;
            }
            if (in_item && mx >= x && mx < x + 6 && my >= y - 2 && my < y + DLG_LINE_H - 2)
                hit = item;
            if (s) {
                uint32_t col = 0xFFE8EEF6u;
                if (in_item) col = item == hot ? 0xFFFFE070u : 0xFF98D8FFu;
                if (d->anchored)
                    col = !in_item ? 0xFF000000u : item == hot ? 0xFFC01818u : 0xFF1840A0u;
                draw_glyph(s, x, y, *c, col);
            }
            x += 6;
        }
        if (in_item) item++;
    }

    if (s && d->nitems == 0 && !d->anchored) {
        const char *hint = sf_tr(i18n, "ui.dlg_next", "NEXT");
        draw_text(s, pan.x + pan.w - text_px_width(hint) - 8, pan.y + pan.h - 12, hint,
                  0xFF98E0A0u);
    }
    return hit;
}

static void draw_dialogue_ui(sf_surface *s, const sf_dlg *d, const sf_ui_layout *ui,
                             const sf_i18n *i18n, int mx, int my) {
    if (!d->open) return;
    int hover = dlg_walk(NULL, d, ui, i18n, mx, my, -1);
    dlg_walk(s, d, ui, i18n, mx, my, hover >= 0 ? hover : d->sel);
}

/* Character numbers: 0 = the player, 10000000 + object, 12000000 + NPC,
 * 14000000 + enemy (ids from Scenario.Mct). */
static int game_char_pos(const sf_game *g, int32_t ch, int32_t *x, int32_t *y) {
    const sf_world *w = g->w;
    if (ch == 0) { *x = g->px; *y = g->py; return 1; }
    if (!w->has_mct) return 0;
    if (ch >= 14000000 && ch < 16000000) {
        for (int i = 0; i < w->mct.nenemies; i++)
            if (w->mct.enemies[i].id == ch - 14000000) {
                *x = w->mct.enemies[i].x; *y = w->mct.enemies[i].y; return 1;
            }
    } else if (ch >= 12000000) {
        for (int i = 0; i < w->mct.nnpcs; i++)
            if (w->mct.npcs[i].id == ch - 12000000) {
                *x = w->mct.npcs[i].x; *y = w->mct.npcs[i].y; return 1;
            }
    } else if (ch >= 10000000) {
        for (int i = 0; i < w->mct.nobjs; i++)
            if (w->mct.objs[i].id == ch - 10000000) {
                *x = w->mct.objs[i].x; *y = w->mct.objs[i].y; return 1;
            }
    }
    return 0;
}

static npc_t *game_npc(sf_game *g, int32_t ch) {
    for (int i = 0; i < MAX_NPCS; i++)
        if (g->w->npcs[i].active && g->w->npcs[i].mct_id == ch - 12000000) return &g->w->npcs[i];
    return NULL;
}

/* The player's gear as the service commands want it: the eleven slots in
 * save order and the backpack (not the belt). Returns the backpack count. */
static int game_econ_items(sf_game *g, sf_econ_kind *kinds, sf_econ_item *eq, sf_econ_item *bag) {
    sf_inv *inv = g->inv;
    for (int i = 0; i < SF_ECON_NEQUIP; i++) {
        eq[i] = (sf_econ_item){ NULL, NULL };
        if (!inv->eq[i]) continue;
        kinds[i] = item_kind(inv->eq[i]);
        eq[i] = (sf_econ_item){ &kinds[i], &inv->eq_st[i] };
    }
    int n = 0;
    for (int i = 0; i < inv->bag_count; i++) {
        if (inv->bag_at[i].list != 0) continue;
        kinds[SF_ECON_NEQUIP + n] = item_kind(inv->bag[i]);
        bag[n] = (sf_econ_item){ &kinds[SF_ECON_NEQUIP + n], &inv->bag_st[i] };
        n++;
    }
    return n;
}

static void partner_setup(sf_game *g);
static void game_effect(sf_game *g, int32_t id, int32_t x, int32_t y, int dir);
static void game_trap(sf_game *g, const int32_t *a, int n);
static void game_mine_blast(sf_game *g, int32_t x, int32_t y, int32_t attack, sf_audio *au);
static void partner_place(sf_game *g, int32_t px, int32_t py);
static sobj_t *game_sobj(sf_game *g, int32_t ch);
static void game_player_stats(sf_game *g, int32_t out[4]);
static int32_t game_query(void *user, sf_scr_query q, int32_t a, int32_t b) {
    sf_game *g = user;
    int32_t x = 0, y = 0;
    switch (q) {
    case SF_SCR_Q_PLAYER_LEVEL: return g->level;
    case SF_SCR_Q_PLAYER_SEX:   return g->sex;
    case SF_SCR_Q_GOLD:         return g->gold;
    case SF_SCR_Q_PARTNER_KIND: return g->ps.stats[SF_PS_COMPANION];
    case SF_SCR_Q_CARD_RESULT: return g->card_result;
    case SF_SCR_Q_PARTNER_LIFE: return !g->partner.active ? 0 : a ? g->partner.st.hp_max : g->partner.hp;
    case SF_SCR_Q_ENTRY_POINT:  return g->entry_spawn;
    case SF_SCR_Q_ITEM_EXISTS: {
        const sf_inv *inv = g->inv;
        for (int i = 0; i < SF_PSTAT_NEQUIP; i++)
            if (inv->eq[i] && (int32_t)inv->eq[i]->cat == a && inv->eq[i]->id == b) return 1;
        for (int i = 0; i < inv->bag_count; i++)
            if (inv->bag_at[i].list < STORE_LIST0 && (int32_t)inv->bag[i]->cat == a &&
                inv->bag[i]->id == b)
                return 1;
        return 0;
    }
    case SF_SCR_Q_CHAR_X: game_char_pos(g, a, &x, &y); return x;
    case SF_SCR_Q_CHAR_Y: game_char_pos(g, a, &x, &y); return y;
    case SF_SCR_Q_ENEMY_ALIVE:
        for (int i = 0; g->w->has_mct && i < g->w->mct.nenemies; i++)
            if (g->w->mct.enemies[i].id == a)
                return !(g->enemy_dead && i < g->nenemy_dead && g->enemy_dead[i]);
        return -1;
    case SF_SCR_Q_REPAIR_PRICE:
    case SF_SCR_Q_UNIDENTIFIED: {
        sf_econ_kind kinds[SF_ECON_NEQUIP + MAX_BAG];
        sf_econ_item eq[SF_ECON_NEQUIP], bag[MAX_BAG];
        int nbag = game_econ_items(g, kinds, eq, bag);
        if (q == SF_SCR_Q_UNIDENTIFIED) return sf_econ_cmd_has_unidentified(eq, bag, nbag, NULL, 0);
        return sf_econ_cmd_repair_price(a, eq, bag, nbag, g->inv->price_w);
    }
    case SF_SCR_Q_PLAYER_LIFE: /* without a main loop (headless) the player is at full health */
        if (a) return g->php_max ? *g->php_max : g->eff[SF_PS_HP_MAX];
        return g->php ? *g->php : g->eff[SF_PS_HP_MAX] > 0 ? g->eff[SF_PS_HP_MAX] : 1;
    case SF_SCR_Q_PLAYER_MENTAL: return g->eff[a ? SF_PS_MP_MAX : SF_PS_MP];
    case SF_SCR_Q_ANGLE: /* whole degrees, 0 = east, 90 = north, truncated towards zero */
        return (int32_t)(atan2(-(double)b, (double)a) * 57.29579143313326);
    case SF_SCR_Q_CHAR_TRANS: {
        const sobj_t *so = game_sobj(g, a);
        return so ? so->trans : -1;
    }
    case SF_SCR_Q_SPELL_KNOWN:
        return a >= 0 && a < SF_PSTAT_NSPELLS && g->ps.spell_flags[a] == 3;
    case SF_SCR_Q_CLASS: /* of the class the status window offers (save stat 2) */
        switch (g->ps.stats[SF_PS_CLASS_OFFER]) {
        case SF_CLASS_NOVICE:  return 0;
        case SF_CLASS_WARRIOR: return 1;
        case SF_CLASS_HUNTER:  return 2;
        case SF_CLASS_WIZARD:  return 3;
        default:               return -1;
        }
    case SF_SCR_Q_PLAYER_DIST: {
        if (g->w->has_mct && (a == 0 || a >= 12000000)) { /* guess: these have no box here */
            if (!game_char_pos(g, a, &x, &y)) return -1;
            double d = sqrt(((double)g->px - x) * ((double)g->px - x) +
                            ((double)g->py - y) * ((double)g->py - y));
            return d > 2000000000.0 ? 2000000000 : (int32_t)d;
        }
        if (!g->w->has_mct || a < 10000000 || a >= 12000000) return -1;
        for (int i = 0; i < g->w->mct.nobjs; i++) {
            const sf_mct_obj *o = &g->w->mct.objs[i];
            if (o->id != a - 10000000) continue;
            int64_t dx = 0, dy = 0;
            if (g->px < o->x + o->rect[0]) dx = (int64_t)o->x + o->rect[0] - g->px;
            else if (g->px > o->x + o->rect[2]) dx = (int64_t)g->px - o->x - o->rect[2];
            if (g->py < o->y + o->rect[1]) dy = (int64_t)o->y + o->rect[1] - g->py;
            else if (g->py > o->y + o->rect[3]) dy = (int64_t)g->py - o->y - o->rect[3];
            double d = sqrt((double)dx * (double)dx + (double)dy * (double)dy);
            return d > 2000000000.0 ? 2000000000 : (int32_t)d;
        }
        return -1;
    }
    default: return 0; /* single player, player number 0 */
    }
}

static int game_char_pos(const sf_game *g, int32_t ch, int32_t *x, int32_t *y);

/* TALKPARTNERSTATUS: the sheet of companion `kind`, laid out as the engine
 * prints it. The numbers are its table values at the level it has reached
 * (no gear); level and experience are the active companion's, whoever is
 * asked about. The engine prints the defense once more under "M Evasion
 * Rate"; so does this. Returns 0 if there is no such companion. */
static int game_partner_sheet(sf_game *g, int kind, char *dst, size_t sz) {
    static const char *const elem[8] = { "Fire", "Water", "Earth", "Thunder",
                                         "Holy", "Dark", "Gel", "Metal" };
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    sf_partner_look look;
    sf_partner_stats st;
    if (kind < 0 || kind >= SF_PARTNER_COUNT || sf_partner_look_get(tbd, kind, &look) != 0) return 0;
    const int32_t *ps = g->ps.stats;
    int level = kind == ps[SF_PS_COMPANION] ? ps[SF_PS_COMPANION_LEVEL] : g->ps.comp_level[kind];
    sf_partner_stats_get(tbd, kind, level, &st);
    char name[64], key[32], exp[64];
    scs_text_to_ascii(name, sizeof name, look.name ? look.name : "");
    int cap = sf_pstat_companion_cap(ps[SF_PS_LEVEL]);
    if (ps[SF_PS_COMPANION_LEVEL] != cap)
        snprintf(exp, sizeof exp, "%-14s %5d", sf_tr(g->i18n, "ui.ps_exp", "Experience"),
                 (int)ps[SF_PS_COMPANION_EXP]);
    else if (cap == SF_PSTAT_COMPANION_LEVEL_MAX)
        snprintf(exp, sizeof exp, "%s", sf_tr(g->i18n, "ui.ps_exp_max", "Experience   Max"));
    else
        snprintf(exp, sizeof exp, "%s", sf_tr(g->i18n, "ui.ps_exp_limit", "Experience Limit"));
    int e = st.raw[13];
    snprintf(key, sizeof key, "ui.elem%d", e);
    char utf[1024];
    snprintf(utf, sizeof utf,
             "%s\n\n%-14s %5d\n%-14s %5d\n%-14s %5s\n"
             "%-14s %5d  %-14s %5d\n%-14s %5d  %-14s %5d\n"
             "%-14s %5d  %-14s %5d\n%-14s %5d  %-14s %5d\n%s",
             name,
             sf_tr(g->i18n, "ui.ps_level", "Level"), (int)ps[SF_PS_COMPANION_LEVEL],
             sf_tr(g->i18n, "ui.ps_hp", "HP"), (int)st.raw[3],
             sf_tr(g->i18n, "ui.ps_attribute", "Attribute"),
             e >= 0 && e < 8 ? sf_tr(g->i18n, key, elem[e]) : "?",
             sf_tr(g->i18n, "ui.ps_attack", "Attack"), (int)st.raw[5],
             sf_tr(g->i18n, "ui.ps_defense", "Defense"), (int)st.raw[7],
             sf_tr(g->i18n, "ui.ps_hit", "Hit Rate"), (int)st.raw[6],
             sf_tr(g->i18n, "ui.ps_evasion", "Evasion Rate"), (int)st.raw[8],
             sf_tr(g->i18n, "ui.ps_m_defense", "M Defense"), (int)st.raw[10],
             sf_tr(g->i18n, "ui.ps_m_evasion", "M Evasion Rate"), (int)st.raw[7],
             sf_tr(g->i18n, "ui.ps_attack_speed", "Attack Speed"), (int)st.raw[0],
             sf_tr(g->i18n, "ui.ps_walk_speed", "Walking Speed"), (int)st.raw[1], exp);
    tr_text_to_latin1(dst, sz, utf);
    return 1;
}

static void game_talk(void *user, const sf_scr_talk *t) {
    sf_game *g = user;
    sf_dlg *d = g->dlg;
    if (t->status_of >= 0) { /* the partner window, no menu */
        g->talk_window = 1;
        if (d->open) return;
        memset(d, 0, sizeof *d);
        if (!game_partner_sheet(g, t->status_of, d->text, sizeof d->text)) return;
        d->cancel_item = -1;
        const npc_t *n = game_npc(g, t->speaker);
        if (n) snprintf(d->speaker, sizeof d->speaker, "%s", n->name);
        d->anchored = game_char_pos(g, t->speaker, &d->wx, &d->wy);
        d->open = 1;
        g->talk_serial++;
        return;
    }
    const char *raw = sf_scs_string(&g->w->scs, t->msg_id);
    if (raw) g->talk_window = t->window; /* decides the pose of stopped NPCs */
    if (!raw || d->open) return; /* like the engine, a TALK is dropped while a box is up */
    char key[64], fmt[2048];
    snprintf(key, sizeof key, "dlg.%s.%d", g->w->scenario_id, (int)t->msg_id);
    const char *tr = sf_tr(g->i18n, key, raw);
    sf_scr_format(&g->vm, tr, fmt, sizeof fmt);

    memset(d, 0, sizeof *d);
    if (tr == raw) scs_text_to_ascii(d->text, sizeof d->text, fmt);
    else tr_text_to_latin1(d->text, sizeof d->text, fmt);
    int marks = 0;
    for (const char *c = d->text; *c; c++) marks += *c == '~';
    d->nitems = marks / 2;
    d->cancel_item = t->cancel_item;
    const npc_t *n = game_npc(g, t->speaker);
    if (n) snprintf(d->speaker, sizeof d->speaker, "%s", n->name);
    d->anchored = game_char_pos(g, t->speaker, &d->wx, &d->wy);
    d->open = 1;
    g->talk_serial++;
}

static int game_loot_ctx(sf_game *g, sf_loot_ctx *ctx) {
    if (!g->items->has_ibn || !g->items->has_tbd) return 0;
    if (!g->loot_seeded) {
        *g->rng = *g->rng * 1664525u + 1013904223u;
        sf_loot_seed(&g->loot_rng, *g->rng);
        g->loot_seeded = 1;
    }
    memset(ctx, 0, sizeof *ctx);
    ctx->tbd = &g->items->tbd;
    ctx->ibn = &g->items->ibn;
    return 1;
}

/* INITTRADE: stocks a shop from a row of the stock table (Table.Tbd 0x20). */
static void shop_fill(sf_game *g, int32_t shop, int32_t row) {
    sf_shop *sh = &g->shops[shop];
    sf_loot_ctx ctx;
    static sf_shop_slot slots[SF_SHOP_MAX_ITEMS];
    sh->n = 0;
    if (!game_loot_ctx(g, &ctx)) return;
    int n = sf_loot_shop(&ctx, row, &g->loot_rng, slots, SF_SHOP_MAX_ITEMS);
    for (int i = 0; i < n && sh->n < MAX_STOCK; i++)
        if (slots[i].item) {
            item_roll(g->items, slots[i].item, &sh->st[sh->n]);
            sh->stock[sh->n++] = slots[i].item;
        }
}

/* CREATEITEMTABLE: the drop table's items, spread on a ring like the engine does. */
static void game_drop_table(sf_game *g, int32_t table, int32_t x, int32_t y) {
    sf_loot_ctx ctx;
    sf_loot_drop drops[16];
    if (!game_loot_ctx(g, &ctx)) return;
    int n = sf_loot_drop_table(&ctx, table, 1, &g->loot_rng, drops, 16);
    for (int i = 0; i < n && i < 16; i++) {
        if (!drops[i].item) continue;
        double a = drops[i].ring_count > 0
                       ? 6.283185307179586 * drops[i].ring_index / drops[i].ring_count : 0.0;
        world_spawn_drop(g->w, g->items, drops[i].item,
                         x + (int32_t)(SF_LOOT_DROP_RING_RADIUS * cos(a)),
                         y - (int32_t)(SF_LOOT_DROP_RING_RADIUS * sin(a)));
    }
}

static sobj_t *game_sobj(sf_game *g, int32_t ch) {
    for (int i = 0; i < MAX_SOBJS; i++)
        if (g->w->sobjs[i].active && g->w->sobjs[i].mct_id == ch - 10000000) return &g->w->sobjs[i];
    return NULL;
}

/* MESSAGEBOX / MESSAGEBOXVALUE: text floating over a character for this tick. */
static void game_label(sf_game *g, int32_t ch, int32_t ox, int32_t oy, const char *text,
                       int32_t r, int32_t gr, int32_t b, int32_t alpha) {
    sf_world *w = g->w;
    int32_t x, y;
    if (w->nlabels >= MAX_LABELS || alpha <= 0 || !game_char_pos(g, ch, &x, &y)) return;
    label_t *l = &w->labels[w->nlabels++];
    l->x = x; l->y = y;
    l->ox = ox < -4000 ? -4000 : ox > 4000 ? 4000 : ox;
    l->oy = oy < -4000 ? -4000 : oy > 4000 ? 4000 : oy;
    snprintf(l->text, sizeof l->text, "%.*s", (int)sizeof l->text - 1, text);
    l->rgb = ((uint32_t)(r & 255) << 16) | ((uint32_t)(gr & 255) << 8) | (uint32_t)(b & 255);
    l->alpha = alpha > 1000 ? 1000 : alpha;
}

/* WARPGATE: lists the places whose WARPn is set. Row n of Table.Tbd 40 is
 * (label, scenario, spawn) for WARPn. The last entry closes the list. */
static void game_open_gate(sf_game *g) {
    sf_dlg *d = g->dlg;
    const sf_tbd_table *t = g->items->has_tbd ? sf_tbd_find(&g->items->tbd, 40) : NULL;
    if (!t || d->open || g->inv->shop) return;
    memset(d, 0, sizeof *d);
    size_t len = 0;
    for (int i = 0; i < t->rows && i < SF_SCR_NWARP && d->nitems < DLG_MAX_LINES - 2; i++) {
        const char *label = sf_tbd_get_str(t, i, 0);
        if (!g->globals.warp[i] || !label) continue;
        char key[48], name[96];
        snprintf(key, sizeof key, "warp.%d", i);
        const char *tr = sf_tr(g->i18n, key, label);
        if (tr == label) scs_text_to_ascii(name, sizeof name, label);
        else tr_text_to_latin1(name, sizeof name, tr);
        int n = snprintf(d->text + len, sizeof d->text - len, "~%s~\n", name);
        if (n < 0 || (size_t)n >= sizeof d->text - len) break;
        len += (size_t)n;
        g->gate_row[d->nitems++] = i;
    }
    char back[64];
    tr_text_to_latin1(back, sizeof back, sf_tr(g->i18n, "ui.gate_close", "(stay here)"));
    snprintf(d->text + len, sizeof d->text - len, "~%s~", back);
    d->nitems++;
    d->cancel_item = d->nitems - 1;
    tr_text_to_latin1(d->speaker, sizeof d->speaker, sf_tr(g->i18n, "ui.gate", "WARP GATE"));
    d->open = 1;
    d->gate = 1;
    g->gate_open = 1;
}

/* RESSURECT: a dead scenario enemy stands again at (x, y) with all its HP,
 * as it was placed. Nothing happens to one that is alive. */
static void game_resurrect(sf_game *g, int32_t ch, int32_t x, int32_t y, int32_t dir) {
    sf_world *w = g->w;
    int mi = -1, slot = -1;
    for (int i = 0; w->has_mct && i < w->mct.nenemies; i++)
        if (w->mct.enemies[i].id == ch - 14000000) { mi = i; break; }
    if (mi < 0) return;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &w->enemies[i];
        if (e->has_es && e->mct_idx == mi && (e->active || slot < 0)) slot = i;
    }
    if (slot >= 0 && w->enemies[slot].active && w->enemies[slot].state != ST_DEAD) return;
    if (slot < 0 && !(g->enemy_dead && mi < g->nenemy_dead && g->enemy_dead[mi])) return;
    for (int i = 0; slot < 0 && i < MAX_ENEMIES; i++)
        if (!w->enemies[i].active) slot = i;
    if (slot < 0) return; /* OpenSF keeps MAX_ENEMIES at once */
    const sf_mct_char *src = &w->mct.enemies[mi];
    int ai = get_enemy_asset(w, g->gamedir, src->char_id);
    if (ai < 0) return;
    enemy_t *e = &w->enemies[slot];
    *e = (enemy_t){
        .active = 1, .state = ST_IDLE, .x = x, .y = y, .dir = dir & 7, .anim = E_ANIM_IDLE,
        .hp = 35, .max_hp = 35, .home_x = x, .home_y = y, .asset_idx = ai, .mct_idx = mi,
        .has_es = 1,
    };
    sf_enemy_decode(&e->es, w->mct.enemy_tails[mi]);
    memcpy(e->rect, src->rect, sizeof src->rect);
    e->brain = sf_aid_find(&g->items->aid, e->es.ai_name);
    if (e->es.hp_max > 0) e->hp = e->max_hp = e->es.hp_max;
    trim_name(e->name, sizeof e->name, src->name);
    e->missile_asset = e->es.missile_id >= 0 ? get_opt_asset(w, g->gamedir, e->es.missile_id) : -1;
    if (g->enemy_dead && mi < g->nenemy_dead) g->enemy_dead[mi] = 0; /* ELIVn is 1 again */
}

/* NPC poses, one step per tick as in the engine: a stopped NPC goes to
 * chart 2 unless the last talk was in the partner's window; an action plays
 * its chart once, or keeps repeating a stretch of it. */
static void game_npcs_tick(sf_game *g) {
    for (int i = 0; i < MAX_NPCS; i++) {
        npc_t *n = &g->w->npcs[i];
        if (!n->active) continue;
        if (n->act) {
            const sf_caf *caf = &g->w->npc_cache[n->asset_idx].caf;
            int len = caf_len(caf, n->act, n->dir), f = (int)n->pose_t;
            if (!n->act_loop) {
                if (f >= len - 1) { n->act = 0; n->pose_t = 0.0f; continue; }
            } else if (f == (n->act_at == -1 ? len - 1 : n->act_at)) {
                n->pose_t = (float)(n->act_to == -1 ? -1 : n->act_to - 1);
            }
            n->pose_t += 1.0f;
        } else if (!n->stopped) {
            n->talking = 0;
        } else if (!n->talking && g->talk_window == 0) {
            n->talking = 1;
            n->pose_t = 0.0f;
        } else {
            n->pose_t += 1.0f;
        }
    }
}

/* What an NPC shows now: the action, the talking pose (held on its last
 * frame unless the chart loops) or the idle chart. */
static void npc_pose(const npc_t *n, const sf_caf *caf, int *anim, int *frame) {
    int t = (int)n->pose_t;
    if (t < 0) t = 0;
    if (n->act > 0 && n->act < caf->nanims && caf->anims[n->act].charts[n->dir].frames > 0) {
        int len = caf_len(caf, n->act, n->dir);
        *anim = n->act;
        *frame = t < len ? t : len - 1;
    } else if (n->talking && caf->nanims > 2 && caf->anims[2].charts[n->dir].frames > 0) {
        int len = caf_len(caf, 2, n->dir);
        *anim = 2;
        *frame = (caf->anims[2].status & 1) ? t % len : t < len ? t : len - 1;
    } else {
        *anim = 0;
        *frame = ((int)n->anim_t) % caf_len(caf, 0, n->dir);
    }
}

static void compass_show(const char *name);

static void game_command(void *user, int32_t opcode, const int32_t *args, int nargs) {
    sf_game *g = user;
    switch (opcode) {
    case SF_SCS_OP_HEALMENTAL:
        g->eff[SF_PS_MP] = g->eff[SF_PS_MP_MAX];
        break;
    case SF_SCS_OP_C_STOP: { /* NPC: stands still for a talk, whatever it was doing */
        npc_t *n = nargs >= 1 ? game_npc(g, args[0]) : NULL;
        if (n) { n->stopped = 1; n->act = 0; }
        break;
    }
    case SF_SCS_OP_C_MOVABLE: { /* NPC: free again, back to the idle chart */
        npc_t *n = nargs >= 1 ? game_npc(g, args[0]) : NULL;
        if (n) n->stopped = n->talking = n->act = 0;
        break;
    }
    case SF_SCS_OP_C_ACTIONREQ: { /* NPC, action, repeat (>0 = loop), back to frame, at frame */
        npc_t *n = nargs >= 5 ? game_npc(g, args[0]) : NULL;
        if (!n) break;
        /* Actions 1..3 are the engine's own states (stand, walk, talk pose);
         * from 4 on the action plays chart action - 1. */
        n->act = 0;
        if (args[1] == 1) n->talking = 0;
        else if (args[1] == 3) { n->talking = 1; n->pose_t = 0.0f; }
        if (args[1] < 4 || args[1] - 1 >= g->w->npc_cache[n->asset_idx].caf.nanims) break;
        n->act = args[1] - 1;
        n->act_loop = args[2] > 0;
        n->act_to = args[3];
        n->act_at = args[4];
        n->talking = 0;
        n->pose_t = 0.0f;
        break;
    }
    case SF_SCS_OP_RESSURECT: /* enemy, x, y, facing */
        if (nargs >= 4) game_resurrect(g, args[0], args[1], args[2], args[3]);
        break;
    case SF_SCS_OP_DELETEWARPGATE: /* closes the list WARPGATE opened with the same number */
        if (nargs >= 1 && g->gate_open && g->gate_id == args[0]) {
            g->gate_open = 0;
            g->dlg->open = 0;
            g->dlg->gate = 0;
        }
        break;
    case SF_SCS_OP_DRAWQUESTNAME: /* quest: its name (Table.Tbd 41) for 600 ticks */
        if (nargs >= 1) { g->quest_shown = args[0]; g->quest_flash = 600; }
        break;
    case SF_SCS_OP_SETCOMPASSES: { /* message: the area's name beside the compass */
        const char *raw = nargs >= 1 ? sf_scs_string(&g->w->scs, args[0]) : NULL;
        if (!raw) break;
        char key[64], text[128];
        snprintf(key, sizeof key, "dlg.%s.%d", g->w->scenario_id, (int)args[0]);
        const char *tr = sf_tr(g->i18n, key, raw), *area = localized_area(g->w, g->i18n);
        if (tr != raw) snprintf(text, sizeof text, "%s", tr);
        else if (area != g->w->area_name) snprintf(text, sizeof text, "%s", area);
        else scs_text_to_ascii(text, sizeof text, raw);
        compass_show(text);
        break;
    }
    case SF_SCS_OP_MEMORIZEMAGIC: /* spell: learned (flag 3), at the level it already has */
        if (nargs >= 1 && args[0] >= 0 && args[0] < SF_PSTAT_NSPELLS) {
            g->ps.spell_flags[args[0]] = 3;
            if (g->ps.spell_level[args[0]] < 1) g->ps.spell_level[args[0]] = 1; /* OpenSF's guard */
        }
        break;
    case SF_SCS_OP_GETEXPERIENCE: { /* percent of what this level asks for; at most one level */
        const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
        int lv = g->ps.stats[SF_PS_LEVEL];
        if (nargs < 1 || !tbd || lv < 1 || lv >= SF_PSTAT_LEVEL_MAX) break;
        int64_t gain = (int64_t)sf_pstat_exp_needed(tbd, lv) * args[0] / 100;
        sf_pstat_levelup lu;
        if (gain > INT32_MAX) gain = INT32_MAX;
        if (gain < INT32_MIN) gain = INT32_MIN;
        if (sf_pstat_add_exp(&g->ps, tbd, (int32_t)gain, &lu) && lu.leveled) {
            g->level_up = 1;
            game_player_stats(g, NULL);
        }
        g->level = g->ps.stats[SF_PS_LEVEL];
        g->exp = g->ps.stats[SF_PS_EXP];
        g->eff[SF_PS_EXP] = g->exp;
        break;
    }
    case SF_SCS_OP_ENABLECLASSCHANGE: { /* 1 warrior, 2 hunter, 3 wizard: the class offered */
        static const int32_t cls[4] = { 0, SF_CLASS_WARRIOR, SF_CLASS_HUNTER, SF_CLASS_WIZARD };
        if (nargs >= 1 && args[0] >= 1 && args[0] <= 3) g->ps.stats[SF_PS_CLASS_OFFER] = cls[args[0]];
        break;
    }
    case SF_SCS_OP_CHANGECOLOR: /* the dye window: not built yet */
        break;
    case SF_SCS_OP_MESSAGEBOX: { /* character, x, y, message, r, g, b, opacity */
        if (nargs < 8) break;
        const char *raw = sf_scs_string(&g->w->scs, args[3]);
        if (!raw) break;
        char key[64], fmt[512], txt[512];
        snprintf(key, sizeof key, "dlg.%s.%d", g->w->scenario_id, (int)args[3]);
        const char *tr = sf_tr(g->i18n, key, raw);
        sf_scr_format(&g->vm, tr, fmt, sizeof fmt);
        if (tr == raw) scs_text_to_ascii(txt, sizeof txt, fmt);
        else snprintf(txt, sizeof txt, "%s", fmt);
        game_label(g, args[0], args[1], args[2], txt, args[4], args[5], args[6], args[7]);
        break;
    }
    case SF_SCS_OP_MESSAGEBOXVALUE: { /* character, x, y, number, r, g, b */
        if (nargs < 7) break;
        char txt[16];
        snprintf(txt, sizeof txt, "%d", (int)args[3]);
        game_label(g, args[0], args[1], args[2], txt, args[4], args[5], args[6], 1000);
        break;
    }
    case SF_SCS_OP_REPAIR:
    case SF_SCS_OP_IDENTIFY: {
        sf_econ_kind kinds[SF_ECON_NEQUIP + MAX_BAG];
        sf_econ_item eq[SF_ECON_NEQUIP], bag[MAX_BAG];
        int nbag = game_econ_items(g, kinds, eq, bag);
        if (opcode == SF_SCS_OP_IDENTIFY) sf_econ_cmd_identify(eq, bag, nbag, NULL, 0);
        else if (nargs >= 1) sf_econ_cmd_repair(args[0], eq, bag, nbag);
        break;
    }
    case SF_SCS_OP_INITTRADE: /* shop, row of the stock table */
        if (nargs >= 2 && args[0] >= 0 && args[0] < MAX_SHOPS) shop_fill(g, args[0], args[1]);
        break;
    case SF_SCS_OP_TRADE: /* shop */
        if (nargs >= 1 && args[0] >= 0 && args[0] < MAX_SHOPS) {
            g->inv->shop = &g->shops[args[0]];
            g->inv->shop_scroll = 0;
            g->inv->open = 1;
        }
        break;
    case SF_SCS_OP_CREATEEFFECT: /* effect x y height dir a b */
        if (nargs >= 5) game_effect(g, args[0], args[1], args[2], args[4]);
        break;
    case SF_SCS_OP_CREATEEFFECTCHAR: { /* effect character */
        int32_t x = 0, y = 0;
        if (nargs >= 2 && game_char_pos(g, args[1], &x, &y)) game_effect(g, args[0], x, y, -1);
        break;
    }
    case SF_SCS_OP_CREATEOPTIONANGLE:
        game_trap(g, args, nargs);
        break;
    case SF_SCS_OP_CHANGEPARTNER: /* the new companion picks up its own parked progress */
        if (nargs >= 1 && args[0] >= 0 && args[0] < SF_PSTAT_NCOMPANIONS) {
            sf_pstat_set_companion(&g->ps, args[0]);
            partner_setup(g);
            if (g->partner.active) partner_place(g, g->px, g->py);
        }
        break;
    case SF_SCS_OP_STORAGE: /* 0 toggles the warehouse, else the 10-tab storage */
        if (nargs >= 1) {
            int wh = args[0] == 0;
            if (g->inv->store_open && g->inv->store_wh == wh) {
                g->inv->store_open = 0;
            } else {
                g->inv->store_wh = wh;
                g->inv->store_open = 1;
                g->inv->open = 1;
                g->inv->sheet_open = 0;
                g->inv->magic_open = 0;
                g->inv->special_open = 0;
            }
        }
        break;
    case SF_SCS_OP_HEALLIFE: /* the healer also brings a knocked-out companion back */
        g->heal_pending = 1;
        if (g->ps.stats[SF_PS_COMPANION_DOWN] || (g->partner.active && g->partner.hp < g->partner.st.hp_max)) {
            int was = g->partner.active;
            g->ps.stats[SF_PS_COMPANION_DOWN] = 0;
            partner_setup(g);
            g->partner.hp = g->partner.st.hp_max;
            if (!was && g->partner.active) partner_place(g, g->px, g->py);
        }
        break;
    case SF_SCS_OP_ABSOLUTEOBJECTFLAG: { /* character, show, mean, exst: a local override */
        sobj_t *so = nargs >= 4 ? game_sobj(g, args[0]) : NULL;
        if (so) { so->forced = 1; so->f_show = args[1] != 0; so->f_mean = args[2] != 0; }
        break;
    }
    case SF_SCS_OP_PLAYSOUND: { /* clip of Voice00.Voc, global, x, y */
        if (nargs < 4 || !g->au) break;
        double dx = (double)args[2] - g->px, dy = (double)args[3] - g->py;
        if (args[1] != 0 || args[2] == -1 || dx * dx + dy * dy <= 3000.0 * 3000.0)
            audio_play_sfx(g->au, args[0], 0.7f);
        break;
    }
    case SF_SCS_OP_WARPGATE: { /* gate number, which only DELETEWARPGATE reads */
        int was = g->gate_open;
        game_open_gate(g);
        if (!was && g->gate_open && nargs >= 1) g->gate_id = args[0];
        break;
    }
    case SF_SCS_OP_SETCHARTRANS: { /* character, opacity */
        sobj_t *so = nargs >= 2 ? game_sobj(g, args[0]) : NULL;
        if (so) so->trans = args[1] < 0 ? 0 : args[1] > 1000 ? 1000 : args[1];
        break;
    }
    case SF_SCS_OP_CREATEITEMTABLE: /* table, x, y */
        if (nargs >= 3) game_drop_table(g, args[0], args[1], args[2]);
        break;
    case SF_SCS_OP_CHANGESCENARIO:
        if (nargs >= 2) {
            g->warp_pending = 1;
            g->warp_scen = args[0];
            g->warp_spawn = args[1];
        }
        break;
    case SF_SCS_OP_CREATEITEM: { /* category, id, x, y, then the gold range */
        if (nargs < 6 || !g->items->has_ibn) break;
        if (args[0] < SF_ITEM_WEAPON || args[0] > SF_ITEM_MISC) break;
        const sf_item *it = sf_ibn_find(&g->items->ibn, (sf_item_cat)args[0], args[1]);
        int slot = world_spawn_drop(g->w, g->items, it, args[2], args[3]);
        if (slot >= 0 && args[0] == SF_ITEM_MISC && args[1] == 0) {
            int32_t lo = args[4], hi = args[5];
            *g->rng = *g->rng * 1664525u + 1013904223u;
            g->w->drops[slot].amount =
                hi > lo ? lo + (int32_t)((*g->rng >> 8) % (uint32_t)(hi - lo + 1)) : lo;
        }
        break;
    }
    case SF_SCS_OP_PAYGOLD:
        if (nargs >= 1) g->gold = g->gold > args[0] ? g->gold - args[0] : 0;
        break;
    case SF_SCS_OP_SETITEMDIRECT: { /* category, id: a special item, straight to its list */
        if (nargs < 2 || !g->items->has_ibn || args[0] < SF_ITEM_WEAPON || args[0] > SF_ITEM_MISC) break;
        const sf_item *it = sf_ibn_find(&g->items->ibn, (sf_item_cat)args[0], args[1]);
        sf_econ_state st;
        if (!it || it->key_slot < 0 || it->key_slot >= NSPEC) break;
        state_plain(it, &st);
        inv_add(g->inv, it, &st);
        break;
    }
    case SF_SCS_OP_SETUNLOCKSW: /* shown until the next script tick */
        if (nargs >= 1) g->unlock_sw = args[0];
        break;
    case SF_SCS_OP_DELETEITEM:
        for (int i = 0; nargs >= 2 && i < g->inv->bag_count; i++)
            if (g->inv->bag_at[i].list < STORE_LIST0 && (int32_t)g->inv->bag[i]->cat == args[0] &&
                g->inv->bag[i]->id == args[1]) {
                inv_remove(g->inv, i);
                break;
            }
        break;
    case SF_SCS_OP_SETTINGRAIN: /* r, g, b, drops */
        if (nargs < 4) break;
        for (int i = 0; i < 3; i++)
            g->rain_rgb[i] = (uint8_t)(args[i] < 0 ? 0 : args[i] > 255 ? 255 : args[i]);
        g->rain_batch = args[3] > 0 ? (args[3] < 64 ? args[3] : 64) : 0;
        break;
    case SF_SCS_OP_STARTVISUAL: /* picture; 0 = Waiting.njp, n = VisualNN.njp page by page */
        if (nargs < 1) break;
        if (g->vis_loaded) sf_upd_free(&g->vis_upd);
        g->vis_loaded = 0;
        g->vis_id = args[0];
        g->vis_len = 300;
        g->vis_tick = 0;
        g->vis_page = 0;
        g->vis_click = 0;
        g->vis_acc = 0.0f;
        break;
    case SF_SCS_OP_STARTCARDGAME: /* a second call while it runs only clears the flag */
        if (g->card_on) { g->card_on = 0; break; }
        memset(&g->card, 0, sizeof g->card);
        g->card_on = 1;
        g->card_t = g->card_dealt = g->card_fly = g->card_pending = 0;
        g->card_house_done = g->card_stood = g->card_end = g->card_click = 0;
        g->card_acc = 0.0f;
        break;
    case SF_SCS_OP_C_SETANGLETO: { /* character, character to face */
        int32_t x, y;
        npc_t *n = nargs >= 2 ? game_npc(g, args[0]) : NULL;
        if (n && game_char_pos(g, args[1], &x, &y) && (x != n->x || y != n->y))
            n->dir = sf_world_dir8(x - n->x, y - n->y);
        break;
    }
    default:
        break; /* shops, effects, sounds, partners...: not simulated yet */
    }
}

/* Ends the talk on screen and lets the script react; it may open the next one. */
static void dlg_finish(sf_game *g, int32_t choice) {
    g->dlg->open = 0;
    if (g->gate_open) { /* the warp gate goes straight to the place, no script involved */
        const sf_tbd_table *t = g->items->has_tbd ? sf_tbd_find(&g->items->tbd, 40) : NULL;
        g->gate_open = 0;
        if (t && choice >= 0 && choice < g->dlg->nitems - 1) {
            g->warp_pending = 1;
            g->warp_scen = sf_tbd_get_int(t, g->gate_row[choice], 1, 0);
            g->warp_spawn = sf_tbd_get_int(t, g->gate_row[choice], 2, 0);
        }
        return;
    }
    if (g->has_vm) sf_scr_talk_end(&g->vm, choice);
}

static void dlg_back_out(sf_game *g) {
    const sf_dlg *d = g->dlg;
    dlg_finish(g, d->nitems > 0 ? (d->cancel_item >= 0 ? d->cancel_item : d->nitems - 1) : -1);
}

/* Click, Space or Enter: `item` is the menu entry under the cursor, or -1. */
static void dlg_advance(sf_game *g, const sf_ui_layout *ui, int item) {
    sf_dlg *d = g->dlg;
    if (!d->open) return;
    if (d->nitems > 0) {
        if (item >= 0) dlg_finish(g, item);
        return;
    }
    static char lines[DLG_MAX_LINES][DLG_COLS + 1];
    sf_ui_rect pan;
    int rows;
    int n = dlg_layout(d, ui, lines, &pan, &rows);
    int next = d->line0 + rows;
    while (next < n && line_is_blank(lines[next])) next++;
    if (next < n) d->line0 = next;
    else dlg_finish(g, -1);
}

/* Gold goes to the purse, everything else to the bag. Returns 1 if taken. */
static int game_pickup(sf_game *g, drop_t *d) {
    if (!d->active || !d->item) return 0;
    g->inv->gold = g->gold;
    if (d->item->cat == SF_ITEM_MISC && d->item->id == 0) {
        if (!pack_holds_gold(g->inv, g->gold + d->amount)) return 0;
        g->gold = g->inv->gold = g->gold + d->amount;
    } else if (!inv_add(g->inv, d->item, &d->st)) {
        return 0;
    }
    d->active = 0;
    return 1;
}

/* The player addresses an NPC: runs its [CHECK] block. Returns 1 if it talks. */
static int game_check_npc(sf_game *g, int npc_idx) {
    if (!g->has_vm || npc_idx < 0 || npc_idx >= MAX_NPCS || !g->w->npcs[npc_idx].active)
        return 0;
    g->dlg->open = 0;
    sf_scr_run(&g->vm, SF_SCS_ST_CHECK, 12000000 + g->w->npcs[npc_idx].mct_id);
    return g->dlg->open;
}

static int zone_contains(const sf_mct_obj *o, int32_t x, int32_t y) {
    return x >= o->x + o->rect[0] && x <= o->x + o->rect[2] &&
           y >= o->y + o->rect[1] && y <= o->y + o->rect[3];
}

/* The player uses a scenario object (a chest, a lever): runs its [CHECK] block. */
static int game_check_obj(sf_game *g, int obj_idx) {
    if (!g->has_vm || obj_idx < 0 || obj_idx >= MAX_SOBJS) return 0;
    const sobj_t *so = &g->w->sobjs[obj_idx];
    if (!so->active || !so->usable) return 0;
    g->dlg->open = 0;
    return sf_scr_run(&g->vm, SF_SCS_ST_CHECK, 10000000 + so->mct_id) > 0;
}

/* Copies the objects' state flags out of the interpreter: SHOW draws the
 * object, MEAN lets the mouse pick it. */
static void game_sync_objects(sf_game *g) {
    if (!g->has_vm) return;
    for (int i = 0; i < MAX_SOBJS; i++) {
        sobj_t *so = &g->w->sobjs[i];
        if (!so->active) continue;
        int32_t ch = 10000000 + so->mct_id;
        int mean = sf_scr_net_flag(&g->vm, sf_scr_mean_flag(ch), 0) != 0;
        so->shown = sf_scr_net_flag(&g->vm, sf_scr_show_flag(ch), so->shown) != 0;
        if (so->forced) { so->shown = so->f_show; mean = so->f_mean; }
        so->usable = mean && sf_scr_has_block(&g->vm, SF_SCS_ST_CHECK, ch);
    }
}

/* One carried item as the character sheet wants it. */
static void pstat_item(sf_pstat_item *e, const sf_item *it, const sf_econ_state *st) {
    memset(e, 0, sizeof *e);
    e->present = 1;
    e->cat = (int32_t)it->cat;
    e->subtype = it->subtype;
    e->weight = it->weight;
    e->inv_w = it->inv_w;
    e->identified = st->identified;
    e->durability = st->durability;
    e->durability_max = it->durability;
    for (int k = 0; k < SF_PSTAT_NBASE; k++) e->base[k] = it->base[k];
    for (int k = 0; k < SF_PSTAT_NOPTS; k++) e->opt[k] = st->attr[k];
    for (int k = 0; k < SF_PSTAT_NAFFINITY; k++) {
        e->affinity_base[k] = it->elem_base[k];
        e->affinity[k] = st->elem[k];
    }
}

/* Rebuilds the effective sheet (g->eff) from the character's own values and
 * the worn gear, the way the engine does, and returns the four melee values
 * in out: attack, defense, hit, evasion. */
static void partner_stats(sf_game *g);
static void game_player_stats(sf_game *g, int32_t out[4]) {
    const sf_inv *inv = g->inv;
    static sf_pstat_item eq[SF_PSTAT_NEQUIP];
    memset(eq, 0, sizeof eq);
    for (int i = 0; i < SF_PSTAT_NEQUIP; i++)
        if (inv->eq[i]) pstat_item(&eq[i], inv->eq[i], &inv->eq_st[i]);
    sf_pstat_mods mods;
    memset(&mods, 0, sizeof mods);
    for (int i = 0; i < inv->bag_count; i++) { /* charms in the backpack */
        if (inv->bag_at[i].list != 0 || inv->bag[i]->cat != SF_ITEM_ACCESSORY) continue;
        sf_pstat_item it;
        pstat_item(&it, inv->bag[i], &inv->bag_st[i]);
        sf_pstat_bag_affinity(mods.bag_affinity, &it);
    }
    g->inv->level = g->ps.stats[SF_PS_LEVEL];
    mods.berserk_level = g->buff_berserk;
    sf_pstat_derive(g->eff, g->ps.stats, eq, &mods, g->items->has_tbd ? &g->items->tbd : NULL);
    sf_pstat_affinity(g->aff, g->ps.stats, eq, &mods);
    g->walk_step = sf_pstat_walk_step(g->eff, eq);
    g->atk_step = sf_pstat_attack_step(g->eff, eq, g->items->has_tbd ? &g->items->tbd : NULL);
    { /* the engine hands the companion the bonuses of the player's worn gear */
        static int32_t bare[SF_PSTAT_NSTATS];
        static const sf_pstat_item none[SF_PSTAT_NEQUIP];
        sf_pstat_derive(bare, g->ps.stats, none, &mods, g->items->has_tbd ? &g->items->tbd : NULL);
        g->partner.gear[0] = g->eff[SF_PS_HP_MAX] - bare[SF_PS_HP_MAX];
        for (int i = 0; i < 8; i++) g->partner.gear[1 + i] = g->eff[SF_PS_ATTACK + i] - bare[SF_PS_ATTACK + i];
        if (g->partner.active) partner_stats(g);
    }
    if (out)
        for (int i = 0; i < 4; i++) out[i] = g->eff[SF_PS_ATTACK + i];
    g->inv->atk = g->eff[SF_PS_ATTACK];
    g->inv->def = g->eff[SF_PS_DEFENSE];
}

/* The player's elemental level against an enemy: the level in the element
 * opposing the enemy's (attacking) or in its own (resisting). */
static int game_elem_vs(const sf_game *g, const enemy_t *e, int resist) {
    if (!e->has_es || e->es.element < 0 || e->es.element > 5) return 0;
    return g->aff[resist ? e->es.element : sf_combat_opposing(e->es.element)];
}

/* The player swings at an enemy. Returns the damage, 0 on a miss. */
static int game_hit_enemy(sf_game *g, enemy_t *e) {
    int32_t ps[4];
    game_player_stats(g, ps);
    if (!e->has_es) return ps[0] > 0 ? ps[0] : 1;
    if (!sf_combat_roll_hit(&g->crng, ps[2], e->es.evasion)) return 0;
    int dmg = sf_combat_player_hits_enemy(&g->ct, &g->crng, ps[0], game_elem_vs(g, e, 0), e->es.defense, 0);
    /* The weapon wears: 3 hits in 10 cost a point of durability. */
    if (g->inv->eq[SF_EQUIP_WEAPON] && g->inv->eq_st[SF_EQUIP_WEAPON].durability > 0 &&
        sf_rng_next(&g->crng) % 100 < 30)
        g->inv->eq_st[SF_EQUIP_WEAPON].durability--;
    return dmg;
}

/* A blow that landed on the player wears the armor: head and feet on 20 %
 * of the hits, body and shield (unless the weapon takes both hands) on
 * 30 %, one point each. Returns dmg. */
static int game_strike_dmg(sf_game *g, enemy_t *e, int dmg, double dx, double dy, double d);
static int32_t spell_tbl(const sf_game *g, int table, int spell, int lv) {
    const sf_tbd_table *t = g->items->has_tbd ? sf_tbd_find(&g->items->tbd, table) : NULL;
    return t && lv >= 1 ? sf_tbd_get_int(t, spell, lv - 1, 0) : 0;
}

/* MP spent by a shield at work; everything kept on drops at 0. */
static void game_buff_mp(sf_game *g, int32_t cost) {
    g->eff[SF_PS_MP] -= cost;
    if (g->eff[SF_PS_MP] <= 0) {
        g->eff[SF_PS_MP] = 0;
        g->buff_moon = g->buff_berserk = g->buff_eshield = g->buff_mshield = g->buff_counter = 0;
    }
}

/* The player's physical defense against a blow: Energy Shield scales it by
 * its T17 percentage (the engine's own rule). */
static int32_t game_blow_def(const sf_game *g, int32_t def) {
    if (g->power_ticks) def = def * 12 / 10; /* Increased-Power Mode */
    return g->buff_eshield ? def * spell_tbl(g, 17, 9, g->buff_eshield) / 100 : def;
}

/* What lands on the player after the shields. melee: an enemy's blow (from
 * e), else an OPTION object's (missile, spell, trap). */
static int game_player_struck(sf_game *g, int dmg, int melee, enemy_t *e) {
    if (dmg <= 0) return dmg;
    if (melee && g->buff_counter && e && e->has_es && e->state != ST_DEAD) { /* Counter Burst */
        int back = dmg * spell_tbl(g, 17, 19, g->buff_counter) / 100;
        if (e->es.rank == 100) back /= 2;
        if (back > 0) {
            double dx = (double)e->x - g->px, dy = (double)e->y - g->py;
            game_strike_dmg(g, e, back, dx, dy, sqrt(dx * dx + dy * dy));
        }
        game_buff_mp(g, spell_tbl(g, 16, 19, g->buff_counter));
    }
    if (melee && g->buff_eshield && g->eff[SF_PS_MP] > 0) { /* Energy Shield: MP instead of HP */
        game_buff_mp(g, dmg);
        return 0;
    }
    if (!melee && g->buff_mshield) { /* Magic Shield */
        dmg = dmg * (100 - spell_tbl(g, 17, 18, g->buff_mshield)) / 100;
        if (dmg < 1) dmg = 1;
        game_buff_mp(g, spell_tbl(g, 16, 18, g->buff_mshield));
    }
    static const struct { int slot, chance; } WEAR[] = {
        { SF_EQUIP_HEAD, 20 }, { SF_EQUIP_BODY, 30 }, { SF_EQUIP_SHIELD, 30 }, { SF_EQUIP_FEET, 20 },
    };
    sf_inv *inv = g->inv;
    int two_hands = 0;
    if (inv->eq[SF_EQUIP_WEAPON]) {
        sf_pstat_item w;
        pstat_item(&w, inv->eq[SF_EQUIP_WEAPON], &inv->eq_st[SF_EQUIP_WEAPON]);
        two_hands = sf_pstat_two_handed(&w);
    }
    for (size_t i = 0; i < sizeof WEAR / sizeof WEAR[0]; i++) {
        int s = WEAR[i].slot;
        if (!inv->eq[s] || sf_rng_next(&g->crng) % 100 >= WEAR[i].chance) continue;
        if (s == SF_EQUIP_SHIELD && two_hands) continue;
        if (inv->eq_st[s].durability > 0) inv->eq_st[s].durability--;
    }
    return dmg;
}

/* An enemy strikes the player. Returns the damage, 0 on a miss. */
static int game_enemy_hits(sf_game *g, enemy_t *e, int slot) {
    int32_t ps[4];
    game_player_stats(g, ps);
    if (!e->has_es) return ps[1] < 36 ? 10 - ps[1] / 4 : 1;
    if (!sf_combat_roll_hit(&g->crng, e->es.hit[slot], ps[3])) return 0;
    return game_player_struck(g, sf_combat_enemy_hits_player(&g->ct, &g->crng, e->es.attack[slot],
                                                             game_blow_def(g, ps[1]), game_elem_vs(g, e, 1)),
                              1, e);
}

/* ---- enemy behaviour ---- */

static void game_enemy_throw(sf_game *g, enemy_t *e, int32_t px, int32_t py);
static void game_enemy_cast(sf_game *g, enemy_t *e, int32_t px, int32_t py);

static void enemy_anim(enemy_t *e, actor_state state, int anim) {
    if (e->state != state || e->anim != anim) {
        e->state = state;
        e->anim = anim;
        e->anim_t = 0.0f;
    }
}

/* One step of a walk. Returns 0 when it cannot go on. */
static int enemy_step(sf_game *g, enemy_t *e, double tx, double ty, int speed) {
    double x = e->x, y = e->y;
    int rc = step_toward(&g->w->nav, &x, &y, tx, ty, speed, &e->dir);
    e->x = (int32_t)llround(x);
    e->y = (int32_t)llround(y);
    return rc == 0;
}

/* One 33 ms engine tick of an enemy that follows a Control.aid list.
 * Returns the damage it deals to the player on this tick. */
static int game_enemy_hits_partner(sf_game *g, enemy_t *e, int slot, sf_audio *au);

static int enemy_tick(sf_game *g, enemy_t *e, const sf_caf *caf, int32_t px, int32_t py,
                      sf_audio *au) {
    /* Guess: an enemy goes for whichever of the two is nearer, the player or
     * the companion. */
    int on_partner = 0;
    if (g->partner.active && g->partner.hp > 0) {
        double ax = (double)px - e->x, ay = (double)py - e->y;
        double bx = (double)g->partner.x - e->x, by = (double)g->partner.y - e->y;
        if (bx * bx + by * by < ax * ax + ay * ay) {
            px = g->partner.x;
            py = g->partner.y;
            on_partner = 1;
        }
    }
    double dx = (double)px - e->x, dy = (double)py - e->y;
    double far = sqrt(dx * dx + dy * dy);
    int32_t gap = sf_ai_gap(e->x, e->y, e->rect, px, py, PLAYER_RECT);
    int walk = (int)(sf_anim_speed_permille[e->es.walk_anim_speed >= 0 &&
                                            e->es.walk_anim_speed < 10
                                                ? e->es.walk_anim_speed : 4]);

    if (e->state == ST_HIT) { /* flinching */
        e->anim_t += 0.7f;
        e->state_timer -= 1.0f;
        if (e->state_timer <= 0.0f) {
            enemy_anim(e, ST_IDLE, E_ANIM_IDLE);
            sf_ai_stagger_end(&e->ai);
        }
        return 0;
    }

    if (e->state == ST_ATK) {
        int len = caf_len(caf, e->anim, e->dir), dmg = 0;
        int sp = e->casting ? e->es.spell_speed[e->slot] : e->es.attack_speed[e->slot];
        float t0 = e->anim_t;
        e->anim_t += (float)sf_anim_speed_permille[sp >= 0 && sp < 10 ? sp : 4] / 1000.0f;
        if (caf_blow(caf, e->anim, e->dir, t0, e->anim_t, len / 2.0f)) {
            e->hit_done = 1;
            if (e->casting) {
                game_enemy_cast(g, e, px, py);
                sf_ai_attack_landed(&e->ai);
            } else if (e->has_es && e->es.missile_id >= 0 && e->es.missile_slot == e->slot &&
                e->missile_asset >= 0) {
                game_enemy_throw(g, e, px, py); /* the blow is the throw */
                sf_ai_attack_landed(&e->ai);
            } else if (gap <= e->es.range[e->slot] && on_partner) {
                game_enemy_hits_partner(g, e, e->slot, au);
                sf_ai_attack_landed(&e->ai);
            } else if (gap <= e->es.range[e->slot]) {
                dmg = game_enemy_hits(g, e, e->slot);
                if (au) audio_play_sfx(au, 0x15, 0.7f);
                sf_ai_attack_landed(&e->ai);
            }
        }
        if ((int)e->anim_t >= len) {
            enemy_anim(e, ST_IDLE, E_ANIM_IDLE);
            sf_ai_attack_end(&e->ai);
        }
        return dmg;
    }

    if (far > SF_ENEMY_WAKE_DISTANCE) { /* nobody around: go home */
        double hx = (double)e->home_x - e->x, hy = (double)e->home_y - e->y;
        double home = sqrt(hx * hx + hy * hy);
        memset(&e->ai, 0, sizeof e->ai);
        if (home >= 1800.0) {
            e->x = e->home_x; e->y = e->home_y;
        } else if (home >= 300.0 &&
                   enemy_step(g, e, e->home_x, e->home_y,
                              (int)((int64_t)e->brain->walk_speed * e->es.move_speed / 1000))) {
            enemy_anim(e, ST_MOVE, E_ANIM_WALK);
            e->anim_t += walk / 1000.0f;
            return 0;
        }
        enemy_anim(e, ST_IDLE, E_ANIM_IDLE);
        e->anim_t += 0.5f;
        return 0;
    }

    unsigned allowed = 1u << SF_AI_WAIT | 1u << SF_AI_WANDER |
                       1u << SF_AI_RETREAT | 1u << SF_AI_APPROACH;
    for (int i = 0; i < SF_ENEMY_NATTACKS; i++) {
        if (e->es.attack[i] > 0) allowed |= 1u << (SF_AI_MELEE0 + i);
        if (e->es.spell_id[i] >= 0 && sf_spell_look_of(e->es.spell_id[i])->shape != SF_SPELL_NONE &&
            sf_spell_look_of(e->es.spell_id[i])->shape != SF_SPELL_SELF)
            allowed |= 1u << (SF_AI_SPELL0 + i);
    }

    int fresh;
    int hp = e->max_hp > 0 ? (int)((int64_t)e->hp * 100 / e->max_hp) : 100;
    const sf_aid_entry *a = sf_ai_think(&e->ai, e->brain, hp, gap, e->moving, allowed,
                                        &g->crng, &fresh);
    int speed = a ? (int)((int64_t)a->param[SF_AIP_SPEED] * e->es.move_speed / 1000) : 0;
    int walking = 0;

    if (a && a->action >= SF_AI_SPELL0 && a->action < SF_AI_SPELL0 + SF_ENEMY_NATTACKS) {
        if (fresh) {
            e->slot = a->action - SF_AI_SPELL0;
            e->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
            int anim = 7 + e->es.spell_anim[e->slot];
            if (anim < 0 || anim >= caf->nanims || caf_len(caf, anim, e->dir) <= 1) anim = E_ANIM_ATK;
            e->state = ST_ATK;
            e->casting = 1;
            e->anim = anim;
            e->anim_t = 0.0f;
            e->hit_done = 0;
            return 0;
        }
    } else if (a && a->action >= SF_AI_MELEE0 && a->action < SF_AI_MELEE0 + SF_ENEMY_NATTACKS) {
        if (fresh) {
            e->casting = 0;
            e->slot = a->action - SF_AI_MELEE0;
            e->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
            int anim = E_ANIM_ATK + e->es.attack_anim[e->slot];
            if (anim < 0 || anim >= caf->nanims) anim = E_ANIM_ATK;
            e->state = ST_ATK;
            e->anim = anim;
            e->anim_t = 0.0f;
            e->hit_done = 0;
            return 0;
        }
    } else if (a && a->action == SF_AI_APPROACH) {
        if (fresh) e->moving = 1;
        if (e->moving && gap > 0)
            walking = enemy_step(g, e, px, py, speed);
        e->moving = walking;
    } else if (a && a->action == SF_AI_RETREAT) {
        if (fresh) e->moving = 1;
        if (e->moving && far > 1.0)
            walking = enemy_step(g, e, e->x - dx / far * 1000.0, e->y - dy / far * 1000.0, speed);
        e->moving = walking;
    } else if (a && a->action == SF_AI_WANDER) {
        int pace = a->param[SF_AIP_WALK] + a->param[SF_AIP_PAUSE];
        int t = e->ai.ticks - 1;
        int phase = pace > 0 ? t % pace : t;
        if (phase == 0) {
            const int32_t *r = e->es.roam;
            int32_t w = r[2] - r[0] + 1, h = r[3] - r[1] + 1;
            e->goal_x = e->home_x + r[0] + (w > 0 ? sf_rng_next(&g->crng) % w : 0);
            e->goal_y = e->home_y + r[1] + (h > 0 ? sf_rng_next(&g->crng) % h : 0);
            e->has_goal = 1;
        }
        if (e->has_goal && (pace <= 0 || phase < a->param[SF_AIP_WALK])) {
            walking = enemy_step(g, e, e->goal_x, e->goal_y, speed);
            if (!walking) e->has_goal = 0;
        }
    }

    if (walking) {
        enemy_anim(e, ST_MOVE, E_ANIM_WALK);
        e->anim_t += walk / 1000.0f;
    } else {
        enemy_anim(e, ST_IDLE, E_ANIM_IDLE);
        e->anim_t += 0.5f;
    }
    return 0;
}

static void game_drop_table(sf_game *g, int32_t table, int32_t x, int32_t y);

/* Spoils of a kill: experience by the share of damage dealt, the enemy's
 * drop table and its gold. */
static void game_enemy_killed(sf_game *g, const enemy_t *e) {
    g->kills++;
    if (!g->kill_by_partner) g->power_charge++; /* towards Increased-Power Mode */
    if (!e->has_es) {
        world_spawn_drop(g->w, g->items, pick_random_loot(g->items, g->rng), e->x, e->y);
        return;
    }
    /* Experience, the kill counters that pick the class, and the level-up:
     * growth by class, maybe a spell, HP and MP refilled. */
    sf_pstat_levelup lu;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    if (!g->kill_by_partner)
        sf_pstat_count_kill(&g->ps, g->inv->eq[SF_EQUIP_WEAPON] ? g->inv->eq[SF_EQUIP_WEAPON]->subtype : 0,
                            g->kill_by_spell);
    /* Any kill with the companion alive trains it. */
    if (tbd && g->partner.active && sf_pstat_companion_kill(&g->ps, tbd) > 0) partner_stats(g);
    if (tbd && sf_pstat_add_exp(&g->ps, tbd, sf_combat_exp_gain(&g->ct, &e->es, e->dealt), &lu) &&
        lu.leveled)
        g->level_up = 1;
    g->level = g->ps.stats[SF_PS_LEVEL];
    g->exp = g->ps.stats[SF_PS_EXP];
    g->eff[SF_PS_EXP] = g->exp; /* the STATUS window reads the effective block */
    if (e->es.drop_table > 0) game_drop_table(g, e->es.drop_table, e->x, e->y);
    int gold = sf_combat_gold_drop(&g->crng, &e->es, 0);
    if (gold > 0 && g->items->has_ibn) {
        int slot = world_spawn_drop(g->w, g->items, sf_ibn_find(&g->items->ibn, SF_ITEM_MISC, 0),
                                    e->x + 60, e->y + 60);
        if (slot >= 0) g->w->drops[slot].amount = gold;
    }
}

/* Where the bar's EXP gauge stands. */
static int game_exp_pm(const sf_game *g) {
    if (g->level < 1 || g->level >= SF_LEVEL_MAX) return 0;
    int32_t need = g->ct.next_level[g->level - 1];
    return need > 0 && g->exp > 0 ? (int)((int64_t)g->exp * 1000 / need) : 0;
}

/* A scenario enemy died (or came back): ELIVn follows, and [ENEMYDEAD] runs. */
static void game_enemy_state(sf_game *g, const enemy_t *e, int dead) {
    if (e->mct_idx < 0 || e->mct_idx >= g->nenemy_dead || !g->enemy_dead) return;
    g->enemy_dead[e->mct_idx] = (uint8_t)dead;
    if (dead && g->has_vm)
        sf_scr_run(&g->vm, SF_SCS_ST_ENEMYDEAD, 14000000 + g->w->mct.enemies[e->mct_idx].id);
}

/* ---- strikes and missiles ---- */

/* The player's blow or bolt lands on an enemy (dx, dy from the player, d
 * long): damage, stagger and push, then death and spoils. Returns 1 if it
 * died. */
static int game_strike_dmg(sf_game *g, enemy_t *e, int dmg, double dx, double dy, double d) {
    if (e->has_es && !g->kill_by_partner) /* the player earns by its own share only */
        e->dealt += dmg < e->hp ? dmg : e->hp;
    e->hp -= dmg;
    /* Scenario enemies flinch and are pushed only when the stagger roll says
     * so; the stray bats always do. */
    sf_stagger st = { 1, 0, 1 };
    if (e->brain)
        st = dmg > 0 ? sf_combat_stagger_enemy(&g->ct, &g->crng, &e->es, dmg, -1, 0, -1, 0,
                                                 g->kill_by_partner ? 0 : game_elem_vs(g, e, 0), 0)
                     : (sf_stagger){ 0, 0, 0 };
    if (st.knockback && d > 1.0) {
        int32_t kx = e->x + (int32_t)(dx / d * 45.0);
        int32_t ky = e->y + (int32_t)(dy / d * 45.0);
        if (sf_nav_world_walkable(&g->w->nav, kx, ky)) { e->x = kx; e->y = ky; }
    }
    if (e->hp <= 0) {
        e->hp = 0;
        e->state = ST_DEAD;
        e->anim = E_ANIM_DIE;
        e->anim_t = 0.0f;
        e->state_timer = 5.0f;
        game_enemy_killed(g, e);
        game_enemy_state(g, e, 1);
        return 1;
    }
    if (st.staggered) {
        e->state = ST_HIT;
        e->anim = E_ANIM_HIT;
        e->anim_t = 0.0f;
        e->hit_done = 0;
        if (e->brain) {
            e->state_timer = (float)st.time;
            sf_ai_stagger_begin(&e->ai);
        }
    }
    return 0;
}

static int game_strike(sf_game *g, enemy_t *e, double dx, double dy, double d) {
    return game_strike_dmg(g, e, game_hit_enemy(g, e), dx, dy, d);
}

static int game_has_bowgun(const sf_game *g) {
    const sf_item *w = g->inv->eq[SF_EQUIP_WEAPON];
    return w && w->subtype == 5 && g->inv->eq_st[SF_EQUIP_WEAPON].durability > 0;
}

static int missile_live(const missile_t *b) {
    return b->kind == MS_FX ? b->life > 0 : b->m.active;
}

static missile_t *world_new_missile(sf_world *w) {
    for (int i = 0; i < MAX_MISSILES; i++)
        if (!missile_live(&w->missiles[i])) {
            memset(&w->missiles[i], 0, sizeof w->missiles[i]);
            return &w->missiles[i];
        }
    return NULL;
}

/* A spell effect on one spot; it hurts once after `strike_in` ticks if
 * strike_in >= 0. Returns it, or NULL. */
static missile_t *world_new_fx(sf_world *w, int asset, int32_t x, int32_t y) {
    missile_t *f = world_new_missile(w);
    if (!f) return NULL;
    f->kind = MS_FX;
    f->x = x;
    f->y = y;
    f->asset = asset;
    f->chart = 8;
    f->life = asset >= 0 && asset < w->n_opt_cache ? caf_len(&w->opt_cache[asset].caf, 0, 8) : 8;
    f->strike_in = -1;
    f->spell = -1;
    f->shooter = -1;
    f->impact_asset = -1;
    return f;
}

/* The bowgun's bolt: at the enemy aimed at, else straight ahead. */
static void game_fire_bolt(sf_game *g, int aim, int dir) {
    missile_t *b = g->w->arrow_asset >= 0 ? world_new_missile(g->w) : NULL;
    if (!b) return;
    int32_t tx = g->px, ty = g->py;
    if (aim >= 0 && aim < MAX_ENEMIES && g->w->enemies[aim].active &&
        g->w->enemies[aim].state != ST_DEAD) {
        tx = g->w->enemies[aim].x;
        ty = g->w->enemies[aim].y;
    }
    if (sf_missile_launch(&b->m, g->px, g->py, tx, ty, dir, SF_MISSILE_PLAYER_SPEED,
                          SF_MISSILE_RANGE) != 0)
        return;
    b->kind = MS_SHOT;
    b->from_player = 1;
    b->shooter = -1;
    b->slot = 0;
    b->asset = g->w->arrow_asset;
    b->anim_t = 0.0f;
    b->spell = -1;
    b->half = SF_MISSILE_HALF;
    b->impact_asset = -1;
}

/* An enemy's missile slot lets fly at the player. */
static void game_enemy_throw(sf_game *g, enemy_t *e, int32_t px, int32_t py) {
    missile_t *b = world_new_missile(g->w);
    if (!b) return;
    int32_t speed = e->es.missile_arg[0] > 0 ? e->es.missile_arg[0] : 250;
    int32_t range = e->es.range[e->slot] > 0 ? e->es.range[e->slot] : SF_MISSILE_RANGE;
    if (sf_missile_launch(&b->m, e->x, e->y, px, py, e->dir, speed, range + 200) != 0) return;
    b->kind = MS_SHOT;
    b->from_player = 0;
    b->shooter = (int)(e - g->w->enemies);
    b->slot = e->slot;
    b->asset = e->missile_asset;
    b->anim_t = 0.0f;
    b->spell = -1;
    b->half = SF_MISSILE_HALF;
    b->impact_asset = -1;
}

/* A spell of the player's lands on an enemy: magic hit against its magic
 * evasion, power + magic attack against its magic defense. */
static int game_spell_on_enemy(sf_game *g, enemy_t *e, const missile_t *b, int *kills, sf_audio *au) {
    double dx = (double)e->x - g->px, dy = (double)e->y - g->py;
    int dmg = 0;
    if (!e->has_es) dmg = b->attack > 0 ? b->attack : 1;
    else if (sf_combat_roll_hit(&g->crng, b->hit, e->es.m_evasion))
        dmg = sf_combat_player_hits_enemy(&g->ct, &g->crng, b->attack, game_elem_vs(g, e, 0), e->es.m_defense, 0);
    g->kill_by_spell = 1;
    int died = game_strike_dmg(g, e, dmg, dx, dy, sqrt(dx * dx + dy * dy));
    g->kill_by_spell = 0;
    if (died && kills) (*kills)++;
    if (au) audio_play_sfx(au, died ? 0x17 : 0x13, 0.75f);
    return died;
}

/* What an enemy's missile or spell does to the player. */
static int game_shot_on_player(sf_game *g, const missile_t *b) {
    if (b->trap) { /* guess: physical defense, and the engine's 9999 hit never misses */
        int32_t ps[4];
        game_player_stats(g, ps);
        return game_player_struck(g, sf_combat_enemy_hits_player(&g->ct, &g->crng, b->attack, ps[1], 0), 0, NULL);
    }
    if (b->shooter < 0 || b->shooter >= MAX_ENEMIES) return 0;
    const enemy_t *e = &g->w->enemies[b->shooter];
    if (!e->has_es) return 0;
    int32_t ps[4];
    game_player_stats(g, ps);
    if (b->spell >= 0) { /* spells: magic hit, magic power, magic defense */
        if (!sf_combat_roll_hit(&g->crng, b->hit, g->eff[SF_PS_M_EVASION])) return 0;
        return game_player_struck(g, sf_combat_enemy_hits_player(&g->ct, &g->crng, b->attack,
                                                                 g->eff[SF_PS_M_DEFENSE], game_elem_vs(g, e, 1)),
                                  0, NULL);
    }
    /* Projectiles are dodged with the magical evasion. */
    if (!sf_combat_roll_hit(&g->crng, e->es.hit[b->slot], g->eff[SF_PS_M_EVASION])) return 0;
    return game_player_struck(g, sf_combat_enemy_hits_player(&g->ct, &g->crng, e->es.attack[b->slot], ps[1],
                                                             game_elem_vs(g, e, 1)),
                              0, NULL);
}

/* An effect's one strike: every enemy (player's spell) or the player
 * (enemy's) within its reach. Returns the damage to the player. */
static int game_fx_strike(sf_game *g, const missile_t *f, int32_t px, int32_t py, int *kills,
                          sf_audio *au) {
    int64_t r2 = (int64_t)f->half * f->half;
    if (!f->from_player && f->has_box)
        return px + PLAYER_RECT[2] >= f->x + f->box[0] && px + PLAYER_RECT[0] <= f->x + f->box[2] &&
               py + PLAYER_RECT[3] >= f->y + f->box[1] && py + PLAYER_RECT[1] <= f->y + f->box[3]
                   ? game_shot_on_player(g, f) : 0;
    if (!f->from_player) {
        int64_t dx = (int64_t)px - f->x, dy = (int64_t)py - f->y;
        return dx * dx + dy * dy <= r2 ? game_shot_on_player(g, f) : 0;
    }
    for (int k = 0; k < MAX_ENEMIES; k++) {
        enemy_t *e = &g->w->enemies[k];
        if (!e->active || e->state == ST_DEAD) continue;
        int64_t dx = (int64_t)e->x - f->x, dy = (int64_t)e->y - f->y;
        if (f->mine == 2) { /* a blast: its box, physical defense, never misses */
            if (dx < f->box[0] || dx > f->box[2] || dy < f->box[1] || dy > f->box[3]) continue;
            int dmg = !e->has_es ? f->attack
                    : sf_combat_player_hits_enemy(&g->ct, &g->crng, f->attack, 0, e->es.defense, 0);
            double ddx = (double)e->x - g->px, ddy = (double)e->y - g->py;
            if (game_strike_dmg(g, e, dmg, ddx, ddy, sqrt(ddx * ddx + ddy * ddy)) && kills) (*kills)++;
            continue;
        }
        if (dx * dx + dy * dy <= r2) game_spell_on_enemy(g, e, f, kills, au);
    }
    return 0;
}

/* One 33 ms tick of everything in flight or playing. Bolts and spell
 * missiles stop at walls and at the first body they touch; effects strike
 * once. Returns the damage dealt to the player; *kills counts the enemies
 * killed. */
static int game_missiles_tick(sf_game *g, int32_t px, int32_t py, int *kills, sf_audio *au) {
    int hurt = 0;
    if (g->mine_cooldown > 0) g->mine_cooldown--;
    if (g->eff[SF_PS_MP] <= 0 && (g->buff_moon || g->buff_berserk || g->buff_eshield || g->buff_mshield ||
                                  g->buff_counter))
        game_buff_mp(g, 0); /* nothing stays on without MP */
    /* Moon and Berserker drain row 0 of tables 200 / 201 (negative) per
     * cent per cent of the maximum MP every third tick, as the engine does. */
    if ((g->buff_moon || g->buff_berserk) && ++g->drain_tick % 3 == 0) {
        int32_t pct = (g->buff_moon ? spell_tbl(g, 200, 0, g->buff_moon) : 0) +
                      (g->buff_berserk ? spell_tbl(g, 201, 0, g->buff_berserk) : 0);
        g->mp_drain_acc += -pct * g->eff[SF_PS_MP_MAX];
        if (g->mp_drain_acc >= 10000) {
            int32_t mp = g->mp_drain_acc / 10000;
            g->mp_drain_acc %= 10000;
            int moon = g->buff_moon;
            game_buff_mp(g, mp);
            if (moon && !g->buff_moon && g->partner.active) partner_stats(g);
        }
    }
    for (int i = 0; i < MAX_MISSILES; i++) {
        missile_t *b = &g->w->missiles[i];
        if (!missile_live(b)) continue;
        b->anim_t += 1.0f;
        if (b->kind == MS_FX && b->mine == 1) { /* armed: the first enemy over it, or time */
            int boom = b->life <= 1;
            for (int k = 0; k < MAX_ENEMIES && !boom; k++) {
                const enemy_t *e = &g->w->enemies[k];
                if (!e->active || e->state == ST_DEAD) continue;
                boom = e->x + e->rect[2] >= b->x - 150 && e->x + e->rect[0] <= b->x + 150 &&
                       e->y + e->rect[3] >= b->y - 150 && e->y + e->rect[1] <= b->y + 150;
            }
            b->life--;
            if (boom) {
                int32_t x = b->x, y = b->y, attack = b->attack;
                b->life = 0;
                game_mine_blast(g, x, y, attack, au);
            }
            continue;
        }
        if (b->kind == MS_FX) {
            if (b->strike_in > 0) {
                b->strike_in--;
            } else if (b->strike_in == 0) { /* once, or the first tick it touches */
                int d = game_fx_strike(g, b, px, py, kills, au);
                hurt += d;
                if (d > 0 || b->strike_for-- <= 0) b->strike_in = -1;
                if (d > 0 && au) audio_play_sfx(au, 0x15, 0.7f);
            }
            b->life--;
            continue;
        }
        if (!sf_missile_step(&b->m)) continue;
        int32_t x = sf_missile_x(&b->m), y = sf_missile_y(&b->m);
        int landed = !sf_nav_world_walkable(&g->w->nav, x, y);
        const int32_t box[4] = { -b->half, -b->half, b->half, b->half };
        if (!landed && b->from_player) {
            for (int k = 0; k < MAX_ENEMIES && !landed; k++) {
                enemy_t *e = &g->w->enemies[k];
                if (!e->active || e->state == ST_DEAD) continue;
                /* Both boxes: the missile's own and the body's. */
                int32_t r[4] = { e->rect[0] + box[0], e->rect[1] + box[1],
                                 e->rect[2] + box[2], e->rect[3] + box[3] };
                if (x < e->x + r[0] || x > e->x + r[2] || y < e->y + r[1] || y > e->y + r[3])
                    continue;
                landed = 1;
                if (b->spell >= 0) {
                    game_spell_on_enemy(g, e, b, kills, au);
                } else {
                    double dx = (double)e->x - px, dy = (double)e->y - py;
                    int died = game_strike(g, e, dx, dy, sqrt(dx * dx + dy * dy));
                    if (died && kills) (*kills)++;
                    if (au) audio_play_sfx(au, died ? 0x17 : 0x13, died ? 0.8f : 0.75f);
                }
            }
        } else if (!landed && x + b->half >= px + PLAYER_RECT[0] && x - b->half <= px + PLAYER_RECT[2] &&
                   y + b->half >= py + PLAYER_RECT[1] && y - b->half <= py + PLAYER_RECT[3]) {
            landed = 1;
            int dmg = game_shot_on_player(g, b);
            hurt += dmg;
            if (dmg && au) audio_play_sfx(au, 0x15, 0.7f);
        }
        if (landed) {
            b->m.active = 0;
            if (b->impact_asset >= 0) world_new_fx(g->w, b->impact_asset, x, y);
        }
    }
    return hurt;
}

/* ---- mines ---- */

enum { MINE_ARMED_TICKS = 300, MINE_TRIGGER = 150, MINE_BLAST = 600 };

/* The blast: OPTION 1001 over a 1200-wide square, then the debris 1002 and
 * 1003 thrown around it. */
static void game_mine_blast(sf_game *g, int32_t x, int32_t y, int32_t attack, sf_audio *au) {
    int asset = get_opt_asset(g->w, g->gamedir, 1001);
    missile_t *f = world_new_fx(g->w, asset, x, y);
    if (f) {
        f->from_player = 1;
        f->mine = 2;
        f->attack = attack;
        f->has_box = 1;
        f->box[0] = f->box[1] = -MINE_BLAST;
        f->box[2] = f->box[3] = MINE_BLAST;
        f->strike_in = 0;
    }
    for (int id = 1002; id <= 1003; id++) {
        int a = get_opt_asset(g->w, g->gamedir, id);
        uint32_t r = sf_rng_next(&g->crng);
        if (a >= 0) world_new_fx(g->w, a, x + (int32_t)(r % 201) - 100, y + (int32_t)(r / 201 % 201) - 100);
    }
    if (au) audio_play_sfx(au, 0x17, 1.0f);
}

/* Lays one of the carried mines at the player's feet. Returns 1 if laid. */
static int game_lay_mine(sf_game *g) {
    if (g->ps.mines <= 0 || g->mine_cooldown > 0) return 0;
    int asset = get_opt_asset(g->w, g->gamedir, 1000);
    missile_t *m = world_new_fx(g->w, asset, g->px, g->py);
    if (!m) return 0;
    m->mine = 1;
    m->from_player = 1;
    m->life = MINE_ARMED_TICKS;
    m->attack = sf_pstat_mine_power(g->eff, g->items->has_tbd ? &g->items->tbd : NULL);
    g->ps.mines--;
    g->mine_cooldown = 10;
    return 1;
}

/* ---- scenario effects and traps ---- */

/* The OPTION folder an effect id (20000+) plays, as the engine's switch
 * maps them; 0 for ids it handles some other way. */
static int32_t effect_folder(int32_t id) {
    static const int32_t map[][2] = {
        { 20000, 10000011 }, { 20001, 10000001 }, { 20005, 11000003 }, { 20006, 11000004 },
        { 20007, 11000005 }, { 20008, 11000006 }, { 20009, 11000007 }, { 20010, 11000008 },
        { 20011, 11000010 }, { 20014, 11000013 }, { 20015, 11000014 }, { 20016, 11000015 },
        { 20017, 11000016 }, { 20018, 10000020 }, { 21000, 11000000 },
    };
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
        if (map[i][0] == id) return map[i][1];
    return 0;
}

/* A purely visual effect on a spot, facing `dir` (-1 or 8: the shared chart). */
static void game_effect(sf_game *g, int32_t id, int32_t x, int32_t y, int dir) {
    int32_t folder = effect_folder(id);
    int asset = folder ? get_opt_asset(g->w, g->gamedir, folder) : -1;
    if (asset < 0) return;
    missile_t *f = world_new_fx(g->w, asset, x, y);
    if (!f) return;
    const sf_caf *caf = &g->w->opt_cache[asset].caf;
    if (dir >= 0 && dir < 8 && caf->nanims > 0 && caf->anims[0].charts[dir].frames > 0) {
        f->chart = dir;
        f->life = caf_len(caf, 0, dir);
    }
}

/* CREATEOPTIONANGLE x y kind angle a attack speed offset dir ...: kind 2 is
 * a jet standing on its spot, hurting a 360-long strip toward `dir` (1, 3,
 * 5, 7) for as long as its chart plays; the other kinds fly from `offset`
 * along `angle` (degrees, counter-clockwise from east, y down) at `speed`. */
static void game_trap(sf_game *g, const int32_t *a, int n) {
    if (n < 9) return;
    int32_t x = a[0], y = a[1], kind = a[2], attack = a[5], speed = a[6], off = a[7], dir = a[8];
    int asset = get_opt_asset(g->w, g->gamedir, kind);
    if (asset < 0) return;
    if (kind == 2) {
        static const int32_t strip[8][4] = {
            { 0 }, { 0, -60, 360, 60 }, { 0 }, { -60, -360, 60, 0 },
            { 0 }, { -360, -60, 0, 60 }, { 0 }, { -60, 0, 60, 360 },
        };
        if (dir < 0 || dir > 7 || !(dir & 1)) return;
        missile_t *f = world_new_fx(g->w, asset, x, y);
        if (!f) return;
        f->chart = dir;
        f->life = caf_len(&g->w->opt_cache[asset].caf, 0, dir);
        f->trap = 1;
        f->attack = attack;
        f->has_box = 1;
        memcpy(f->box, strip[dir], sizeof f->box);
        f->strike_in = 5;   /* guess: the engine's 5 and 30 */
        f->strike_for = 25;
        return;
    }
    double rad = a[3] * 3.14159265358979 / 180.0, c = cos(rad), s = -sin(rad);
    int32_t sx = x + (int32_t)lround(c * off), sy = y + (int32_t)lround(s * off);
    missile_t *b = world_new_missile(g->w);
    if (!b) return;
    if (sf_missile_launch(&b->m, sx, sy, sx + (int32_t)lround(c * 1000), sy + (int32_t)lround(s * 1000),
                          sf_world_dir8((int32_t)lround(c * 1000), (int32_t)lround(s * 1000)),
                          speed > 0 ? speed : 250, SF_MISSILE_RANGE) != 0)
        return;
    b->kind = MS_SHOT;
    b->trap = 1;
    b->shooter = -1;
    b->asset = asset;
    b->spell = -1;
    b->attack = attack;
    b->half = SF_MISSILE_HALF;
    b->impact_asset = -1;
}

/* ---- the companion ---- */

enum { PT_ANIM_IDLE = 0, PT_ANIM_WALK = 1, PT_ANIM_ATK = 5 };
enum { PARTNER_FOLLOW = 300, PARTNER_ENGAGE = 1000, PARTNER_REACH = 200 };

/* Table values at its level, plus the player's gear, each at least 1. */
static void partner_stats(sf_game *g) {
    partner_t *pt = &g->partner;
    if (!g->items->has_tbd) return;
    sf_partner_stats_get(&g->items->tbd, pt->kind, g->ps.stats[SF_PS_COMPANION_LEVEL], &pt->st);
    int32_t *v[9] = { &pt->st.hp_max, &pt->st.attack, &pt->st.defense, &pt->st.hit, &pt->st.evasion,
                      &pt->st.m_attack, &pt->st.m_defense, &pt->st.m_hit, &pt->st.m_evasion };
    for (int i = 0; i < 9; i++) {
        *v[i] += pt->gear[i];
        if (*v[i] < 1) *v[i] = 1;
    }
    if (g->buff_moon) { /* Moon: table 200 rows 1.. raise the companion by percent */
        const sf_tbd_table *t = sf_tbd_find(&g->items->tbd, 200);
        int32_t *w[13] = { &pt->st.attack_speed, &pt->st.walk_speed, &pt->st.raw[2], &pt->st.hp_max,
                           &pt->st.raw[4], &pt->st.attack, &pt->st.defense, &pt->st.hit, &pt->st.evasion,
                           &pt->st.m_attack, &pt->st.m_hit, &pt->st.m_defense, &pt->st.m_evasion };
        for (int r = 0; t && r < 13; r++)
            *w[r] += *w[r] * sf_tbd_get_int(t, r + 1, g->buff_moon - 1, 0) / 100;
    }
}

/* An enemy's blow on the companion: its hit against the companion's
 * evasion; (9..11) x attack / 10 - defense, the engine's formula for this
 * pair with neutral elements. At 0 HP it is knocked out (save stat 77) until
 * a healer (HEALLIFE) sees to it. Returns the damage. */
static int game_enemy_hits_partner(sf_game *g, enemy_t *e, int slot, sf_audio *au) {
    partner_t *pt = &g->partner;
    if (!pt->active || pt->hp <= 0 || !e->has_es) return 0;
    if (!sf_combat_roll_hit(&g->crng, e->es.hit[slot], pt->st.evasion)) return 0;
    int dmg = sf_combat_enemy_hits_player(&g->ct, &g->crng, e->es.attack[slot], pt->st.defense, 0);
    pt->hp -= dmg;
    if (au) audio_play_sfx(au, 0x15, 0.5f);
    if (pt->hp <= 0) {
        pt->hp = 0;
        pt->active = 0;
        g->ps.stats[SF_PS_COMPANION_DOWN] = 1;
    }
    return dmg;
}

/* (Re)builds the companion from the sheet: kind, level, art. */
static void partner_setup(sf_game *g) {
    partner_t *pt = &g->partner;
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    int kind = g->ps.stats[SF_PS_COMPANION];
    if (!tbd || g->ps.stats[SF_PS_COMPANION_DOWN] || kind < 0 || kind >= SF_PARTNER_COUNT) {
        pt->active = 0;
        return;
    }
    sf_partner_look look;
    if (sf_partner_look_get(tbd, kind, &look) != 0) { pt->active = 0; return; }
    if (!pt->ca.loaded || pt->look.folder != look.folder) {
        char dir[1536];
        free_char(&pt->ca);
        snprintf(dir, sizeof dir, "%s/Character/PARTNER/%08d", g->gamedir, (int)look.folder);
        if (load_char(dir, "Animation", &pt->ca) != 0) { pt->active = 0; return; }
    }
    pt->look = look;
    int fresh = !pt->active || pt->kind != kind;
    pt->kind = kind;
    pt->active = 1;
    partner_stats(g);
    if (fresh || pt->hp > pt->st.hp_max) pt->hp = pt->st.hp_max;
    pt->target = -1;
}

/* Next to the player, after a load or a warp. */
static void partner_place(sf_game *g, int32_t px, int32_t py) {
    partner_t *pt = &g->partner;
    pt->x = px + 150;
    pt->y = py + 150;
    if (!sf_nav_world_walkable(&g->w->nav, pt->x, pt->y)) { pt->x = px; pt->y = py; }
    pt->anim = PT_ANIM_IDLE;
    pt->anim_t = 0.0f;
    pt->target = -1;
}

static void partner_step(sf_game *g, int32_t tx, int32_t ty, int speed) {
    partner_t *pt = &g->partner;
    double x = pt->x, y = pt->y;
    step_toward(&g->w->nav, &x, &y, tx, ty, speed, &pt->dir);
    pt->x = (int32_t)llround(x);
    pt->y = (int32_t)llround(y);
    if (pt->anim != PT_ANIM_WALK) { pt->anim = PT_ANIM_WALK; pt->anim_t = 0.0f; }
    pt->anim_t += 1.0f;
}

/* One 33 ms tick: bite the enemy it is after, else pick the nearest one
 * near the player, else follow. Its kills feed its own experience. */
static void partner_tick(sf_game *g, int32_t px, int32_t py, int *kills, sf_audio *au) {
    partner_t *pt = &g->partner;
    if (!pt->active) return;
    double fdx = (double)px - pt->x, fdy = (double)py - pt->y;
    if (fdx * fdx + fdy * fdy > 2000.0 * 2000.0) partner_place(g, px, py);
    enemy_t *tg = pt->target >= 0 ? &g->w->enemies[pt->target] : NULL;
    if (tg && (!tg->active || tg->state == ST_DEAD)) { tg = NULL; pt->target = -1; }

    if (pt->anim == PT_ANIM_ATK) {
        int len = caf_len(&pt->ca.caf, PT_ANIM_ATK, pt->dir);
        float t0 = pt->anim_t;
        pt->anim_t += 1.0f;
        if (caf_blow(&pt->ca.caf, PT_ANIM_ATK, pt->dir, t0, pt->anim_t, len / 2.0f)) {
            pt->hit_done = 1;
            double dx = tg ? (double)tg->x - pt->x : 0, dy = tg ? (double)tg->y - pt->y : 0;
            if (tg && dx * dx + dy * dy <= (double)PARTNER_REACH * PARTNER_REACH * 2) {
                int dmg = !tg->has_es ? pt->st.attack
                        : sf_combat_roll_hit(&g->crng, pt->st.hit, tg->es.evasion)
                            ? sf_combat_player_hits_enemy(&g->ct, &g->crng, pt->st.attack, 0, tg->es.defense, 0)
                            : 0;
                g->kill_by_partner = 1;
                int died = game_strike_dmg(g, tg, dmg, dx, dy, sqrt(dx * dx + dy * dy));
                g->kill_by_partner = 0;
                if (dmg && au) audio_play_sfx(au, died ? 0x17 : 0x13, 0.6f);
                if (died && kills) (*kills)++;
            }
        }
        if ((int)pt->anim_t >= len) { pt->anim = PT_ANIM_IDLE; pt->anim_t = 0.0f; }
        return;
    }
    if (!tg && !pt->passive) { /* the nearest live enemy close to the player */
        double best = (double)PARTNER_ENGAGE * PARTNER_ENGAGE;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            const enemy_t *e = &g->w->enemies[i];
            if (!e->active || e->state == ST_DEAD) continue;
            double dx = (double)e->x - px, dy = (double)e->y - py, d2 = dx * dx + dy * dy;
            if (d2 < best) { best = d2; pt->target = i; }
        }
        tg = pt->target >= 0 ? &g->w->enemies[pt->target] : NULL;
    }
    int run = pt->st.walk_speed > 0 ? pt->st.walk_speed / 6 : 20; /* guess: units per tick */
    if (tg) {
        double dx = (double)tg->x - pt->x, dy = (double)tg->y - pt->y;
        if (dx * dx + dy * dy <= (double)PARTNER_REACH * PARTNER_REACH) {
            pt->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
            pt->anim = PT_ANIM_ATK;
            pt->anim_t = 0.0f;
            pt->hit_done = 0;
        } else {
            partner_step(g, tg->x, tg->y, run);
        }
        return;
    }
    if (fdx * fdx + fdy * fdy > (double)PARTNER_FOLLOW * PARTNER_FOLLOW) {
        partner_step(g, px, py, run);
        return;
    }
    if (pt->anim != PT_ANIM_IDLE) { pt->anim = PT_ANIM_IDLE; pt->anim_t = 0.0f; }
    pt->anim_t += 0.5f;
}

/* ---- casting ---- */

/* Starts `spell` from (x, y) at (tx, ty). attack and hit are the cast's
 * own power and hit rate. Returns 0 if something was spawned. */
static int game_cast(sf_game *g, int from_player, int shooter, int slot, int spell,
                     int32_t attack, int32_t hit, int32_t x, int32_t y, int32_t tx, int32_t ty,
                     int dir, const char *gamedir) {
    const sf_spell_look *look = sf_spell_look_of(spell);
    sf_world *w = g->w;
    int flash = look->flash >= 0 ? get_opt_asset(w, gamedir, look->flash) : -1;
    int impact = look->impact >= 0 ? get_opt_asset(w, gamedir, look->impact) : -1;
    if (flash >= 0) world_new_fx(w, flash, x, y);
    missile_t *b = NULL;
    switch (look->shape) {
    case SF_SPELL_SHOT: {
        int mis = get_opt_asset(w, gamedir, look->missile);
        b = world_new_missile(w);
        if (!b) return -1;
        /* The engine starts the missile 180 ahead of the caster. */
        int64_t dx = (int64_t)tx - x, dy = (int64_t)ty - y;
        uint32_t len = sf_isqrt64((uint64_t)(dx * dx + dy * dy));
        int32_t sx = x, sy = y;
        if (len > 180) { sx = x + (int32_t)(dx * 180 / len); sy = y + (int32_t)(dy * 180 / len); }
        int32_t speed = from_player && look->speed > 200 ? 200 : look->speed;
        if (sf_missile_launch(&b->m, sx, sy, tx, ty, dir, speed, SF_MISSILE_RANGE) != 0) return -1;
        b->kind = MS_SHOT;
        b->asset = mis;
        b->impact_asset = impact;
        break;
    }
    case SF_SPELL_STRIKE:
    case SF_SPELL_BURST: {
        int32_t fx = look->shape == SF_SPELL_BURST ? x : tx;
        int32_t fy = look->shape == SF_SPELL_BURST ? y : ty;
        b = world_new_fx(w, impact, fx, fy);
        if (!b) return -1;
        b->strike_in = b->life / 3; /* guess: the blow lands a third of the way in */
        break;
    }
    default:
        return -1;
    }
    b->from_player = from_player;
    b->shooter = shooter;
    b->slot = slot;
    b->spell = spell;
    b->attack = attack;
    b->hit = hit;
    if (look->half > 0) b->half = look->half;
    return 0;
}

/* A learned spell OpenSF knows how to cast. */
static int game_spell_ok(const sf_game *g, int spell) {
    return spell >= 0 && spell < SF_PSTAT_NSPELLS && g->ps.spell_flags[spell] != 0 &&
           sf_spell_look_of(spell)->shape != SF_SPELL_NONE;
}

/* The spell a right click casts at first: the first usable quick slot,
 * else the first usable spell learned. -1 if none. */
static int game_first_spell(const sf_game *g) {
    for (int i = 0; i < SF_PSTAT_NQUICK; i++)
        if (game_spell_ok(g, g->ps.quick[i])) return g->ps.quick[i];
    for (int i = 0; i < SF_PSTAT_NSPELLS; i++)
        if (game_spell_ok(g, i)) return i;
    return -1;
}

/* MP the spell costs now; -1 if it cannot be cast at all. */
static int game_spell_cost(const sf_game *g, int spell, int *level) {
    if (!game_spell_ok(g, spell)) return -1;
    int lv = sf_pstat_spell_cast_level(g->eff, g->ps.spell_level[spell], g->power_ticks > 0);
    sf_spell_params sp;
    sf_spell_params_get(g->items->has_tbd ? &g->items->tbd : NULL, spell, lv, &sp);
    if (level) *level = lv;
    return sp.mp > 0 ? sp.mp : 1;
}

/* Explosion: the companion leaps on the enemy nearest the player (within
 * 1000) and kicks everything within 300 of it. Damage (guess): its attack
 * doubled plus the spell's power, through the player's formula. */
static int game_explosion(sf_game *g, int32_t power) {
    partner_t *pt = &g->partner;
    if (!pt->active) return 0;
    enemy_t *best = NULL;
    double bd = 1000.0 * 1000.0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &g->w->enemies[i];
        if (!e->active || e->state == ST_DEAD) continue;
        double dx = (double)e->x - g->px, dy = (double)e->y - g->py;
        if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; best = e; }
    }
    if (!best) return 0;
    int32_t tx = best->x, ty = best->y;
    pt->x = tx - 100;
    pt->y = ty;
    pt->dir = sf_world_dir8(100, 0);
    pt->anim = PT_ANIM_ATK;
    pt->anim_t = 0.0f;
    pt->hit_done = 1;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &g->w->enemies[i];
        if (!e->active || e->state == ST_DEAD) continue;
        double dx = (double)e->x - tx, dy = (double)e->y - ty;
        if (dx * dx + dy * dy > 300.0 * 300.0) continue;
        int dmg = !e->has_es ? pt->st.attack * 2
                : sf_combat_player_hits_enemy(&g->ct, &g->crng, pt->st.attack * 2 + power, 0, e->es.defense, 0);
        g->kill_by_partner = 1;
        game_strike_dmg(g, e, dmg, dx, dy, sqrt(dx * dx + dy * dy));
        g->kill_by_partner = 0;
    }
    return 1;
}

/* The player's cast lands: MP spent, the spell spawned (or the heal
 * applied to *hp, up to max_hp), the spell's own experience counted.
 * Returns 1 if it went off. */
static int game_player_cast(sf_game *g, int spell, int32_t tx, int32_t ty, int dir,
                            int *hp, int max_hp) {
    int lv = 1, cost = game_spell_cost(g, spell, &lv);
    if (cost < 0 || g->eff[SF_PS_MP] < cost) return 0;
    if (spell == SF_SPELL_BERSERKER && g->power_ticks) return 0; /* the engine refuses the pair */
    const sf_tbd *tbd = g->items->has_tbd ? &g->items->tbd : NULL;
    sf_spell_params sp;
    sf_spell_params_get(tbd, spell, lv, &sp);
    const sf_spell_look *look = sf_spell_look_of(spell);
    int *toggle = spell == SF_SPELL_MOON ? &g->buff_moon : spell == SF_SPELL_BERSERKER ? &g->buff_berserk
                : spell == SF_SPELL_ENERGY_SHIELD ? &g->buff_eshield
                : spell == SF_SPELL_MAGIC_SHIELD ? &g->buff_mshield
                : spell == SF_SPELL_COUNTER_BURST ? &g->buff_counter : NULL;
    if (toggle) { /* casting again switches it off */
        *toggle = *toggle ? 0 : lv;
        game_player_stats(g, NULL);
        if (spell == SF_SPELL_MOON && g->partner.active) {
            partner_stats(g);
            if (g->buff_moon) g->partner.hp = g->partner.st.hp_max; /* "restores ... entirely" (guess: HP too) */
        }
    } else if (spell == SF_SPELL_EXPLOSION) {
        if (!game_explosion(g, sp.power)) return 0;
    } else if (spell == SF_SPELL_IDENTIFY) { /* as the IDENTIFY script command: everything carried */
        sf_econ_kind kinds[SF_ECON_NEQUIP + MAX_BAG];
        sf_econ_item eq[SF_ECON_NEQUIP], bag[MAX_BAG];
        int nbag = game_econ_items(g, kinds, eq, bag);
        sf_econ_cmd_identify(eq, bag, nbag, NULL, 0);
    } else if (look->shape == SF_SPELL_SELF) { /* Heal (guess: the power is a percentage) */
        *hp += max_hp * (sp.power > 0 ? sp.power : 10) / 100 + 1;
        if (*hp > max_hp) *hp = max_hp;
    } else if (game_cast(g, 1, -1, 0, spell, sp.power + g->eff[SF_PS_M_ATTACK],
                         sp.hit + g->eff[SF_PS_M_HIT], g->px, g->py, tx, ty, dir, g->gamedir) != 0) {
        return 0;
    }
    g->eff[SF_PS_MP] -= cost;
    if (tbd) sf_pstat_spell_use(&g->ps, tbd, spell);
    return 1;
}

/* An enemy's spell slot fires at the player. */
static void game_enemy_cast(sf_game *g, enemy_t *e, int32_t px, int32_t py) {
    int spell = e->es.spell_id[e->slot];
    sf_spell_params sp;
    sf_spell_params_get(g->items->has_tbd ? &g->items->tbd : NULL, spell, e->es.spell_level[e->slot], &sp);
    game_cast(g, 0, (int)(e - g->w->enemies), e->slot, spell, e->es.m_attack[e->slot],
              sp.hit + e->es.m_hit[e->slot], e->x, e->y, px, py, e->dir, g->gamedir);
}

/* One engine tick of the script: every [EXECFUNCTION] block, then [ONJUDGE]
 * for each zone the player stands in. Zones the player arrived inside stay
 * quiet until left, so a portal does not bounce back. */
/* Starts the batch SETTINGRAIN asked for and lets every streak fall: each
 * starts 30 px above the screen and moves (20..30 px) * its age a tick. */
static void game_rain_tick(sf_game *g) {
    for (int n = 0; n < g->rain_batch && g->nrain < MAX_RAIN; n++) {
        rain_t *r = &g->rain[g->nrain++];
        *g->rng = *g->rng * 1664525u + 1013904223u;
        uint32_t a = *g->rng >> 8;
        r->age = 0;
        r->x = (int)(a % (unsigned)(SCREEN_W + 360)) - 180;
        r->speed = 2000 + (int)((a >> 3) % 1000u);
        r->len = 5 + (int)((a >> 5) % 10u);
        r->alpha = 300 + (int)((a >> 7) % 700u);
        float t = 3.14159265f / (float)(10 + (int)((a >> 11) % 10u)); /* off the vertical */
        r->dx = -sinf(t);
        r->dy = cosf(t);
    }
    g->rain_batch = 0;
    int k = 0;
    for (int i = 0; i < g->nrain; i++) {
        rain_t *r = &g->rain[i];
        float d = (float)(r->speed * r->age) / 100.0f;
        if (-30 + (int)(r->dy * d) >= SCREEN_H - 1) continue;
        r->age++;
        g->rain[k++] = *r;
    }
    g->nrain = k;
}

static void blend_px(sf_surface *s, int x, int y, uint32_t rgb, int alpha) {
    if (x < 0 || y < 0 || x >= s->w || y >= s->h) return;
    uint32_t *p = s->px + (long)y * s->pitch + x, d = *p, o = 0;
    for (int sh = 0; sh < 24; sh += 8) {
        int dc = (int)(d >> sh & 255), sc = (int)(rgb >> sh & 255);
        o |= (uint32_t)(dc + (sc - dc) * alpha / 1000) << sh;
    }
    *p = 0xFF000000u | o;
}

static void draw_rain(sf_surface *s, const sf_game *g) {
    uint32_t rgb = (uint32_t)g->rain_rgb[0] << 16 | (uint32_t)g->rain_rgb[1] << 8 | g->rain_rgb[2];
    for (int i = 0; i < g->nrain; i++) {
        const rain_t *r = &g->rain[i];
        float d = (float)(r->speed * r->age) / 100.0f;
        float x = (float)r->x + r->dx * d, y = -30.0f + r->dy * d;
        for (int j = 0; j <= r->len; j++)
            blend_px(s, (int)(x + r->dx * (float)j), (int)(y + r->dy * (float)j), rgb, r->alpha);
    }
}

/* The STARTVISUAL clock, one call a 33 ms tick: each page fades in from black
 * over 120 ticks, input only counts after 300, then turns the page (VisualNN
 * has several) or closes (Waiting.njp shows its pattern 4 alone). */
static void game_visual_tick(sf_game *g) {
    if (g->vis_len < 0) return;
    if (g->vis_tick == 0 && !g->vis_loaded) {
        char dir[1600], path[1800], name[32];
        snprintf(dir, sizeof dir, "%s/System/Common/Pattern", g->gamedir ? g->gamedir : ".");
        if (g->vis_id == 0) snprintf(name, sizeof name, "Waiting.njp");
        else snprintf(name, sizeof name, "Visual%02d.njp", (int)g->vis_id);
        g->vis_loaded = sf_path_ci(path, sizeof path, dir, name) && sf_upd_load(&g->vis_upd, path) == 0;
        if (!g->has_wait_icon)
            g->has_wait_icon = sf_path_ci(path, sizeof path, dir, "WaitIcon.njp") &&
                               sf_upd_load(&g->wait_icon, path) == 0 && g->wait_icon.npatterns > 0;
        if (!g->vis_loaded) fprintf(stderr, "visual: cannot read %s\n", name);
    }
    if (!g->vis_loaded) { g->vis_len = -1; return; }
    if (++g->vis_tick < g->vis_len) { g->vis_click = 0; return; }
    if (!g->vis_click) return;
    g->vis_click = 0;
    if (g->vis_id != 0 && ++g->vis_page < g->vis_upd.npatterns) {
        g->vis_tick = 1;
        return;
    }
    sf_upd_free(&g->vis_upd);
    g->vis_loaded = 0;
    g->vis_len = -1;
}

static void draw_visual(sf_surface *s, const sf_game *g) {
    if (g->vis_len < 0 || !g->vis_loaded) return;
    int idx = g->vis_id == 0 ? 4 : g->vis_page;
    if (idx >= g->vis_upd.npatterns) return;
    int k = g->vis_tick < 120 ? g->vis_tick * 1000 / 120 : 1000;
    int16_t tint[3] = { (int16_t)k, (int16_t)k, (int16_t)k };
    int ox = (SCREEN_W - 640) / 2, oy = (SCREEN_H - 480) / 2;
    fill_rect(s, 0, 0, s->w, s->h, 0xFF000000u);
    sf_draw_pattern_tinted(s, &g->vis_upd, idx, ox - g->vis_upd.patterns[idx].rect[0],
                           oy - g->vis_upd.patterns[idx].rect[1], -1, 1000, tint);
    if (g->vis_tick >= g->vis_len && g->has_wait_icon) { /* WaitIcon bobs: input is taken */
        int b = g->vis_tick % 15;
        sf_draw_pattern_tinted(s, &g->wait_icon, 0, ox + 590 + (b < 5 ? 0 : b < 10 ? 8 : 16),
                               oy + 440, -1, 1000, tint);
    }
}

/* Card.Njp places (640x480 screen): the house's row at y 70, the player's at
 * y 210 shifted 24 px left; HIT and STAND under the table. */
enum { CARD_HIT_X = 230, CARD_STAND_X = 336, CARD_BTN_Y = 338, CARD_BTN_W = 98, CARD_BTN_H = 32 };

static void card_deal(sf_game *g, sf_card_hand *h, int down) {
    *g->rng = *g->rng * 1664525u + 1013904223u;
    sf_card_deal(&g->card, h, *g->rng >> 8, down);
}

/* One 33 ms tick of the table: the deal (house, player, house face down,
 * player), the player's hits, then the house draws to 17; 200 ticks show the
 * outcome before [ENDCARDGAME] runs. */
static void game_card_tick(sf_game *g) {
    if (!g->card_on) return;
    int click = g->card_click;
    g->card_click = 0;
    if (g->card_end > 0) {
        if (g->card_end == 200) g->card_result = sf_card_result(&g->card);
        if (--g->card_end == 0) {
            g->card_on = 0;
            if (g->has_vm) sf_scr_run(&g->vm, SF_SCS_ST_ENDCARDGAME, -1);
        }
        return;
    }
    if (!g->card_dealt) {
        int t = ++g->card_t;
        if (t == 15) { g->card_fly = 0; card_deal(g, &g->card.house, 0); }
        if (t == 30) { g->card_fly = 1; card_deal(g, &g->card.player, 0); }
        if (t == 45) { g->card_fly = 0; card_deal(g, &g->card.house, 1); }
        if (t == 60) {
            g->card_fly = 0;
            card_deal(g, &g->card.player, 0);
            g->card_dealt = 1;
            g->card_t = 0;
        }
        return;
    }
    if (click && g->card_fly == 0 && g->card_t % 15 == 0) {
        if (click == 1) {
            g->card_pending = 1;
            g->card_t++;
        } else {
            g->card_fly = 1;
            g->card_stood = 1;
            if (g->card_house_done) g->card_end = 200;
            g->card_t = 1;
            sf_card_reveal(&g->card.house);
        }
        return;
    }
    if (g->card_t % 15) g->card_t++;
    if (g->card_t % 15 == 0 && g->card_fly == 1) { /* the house's turn */
        sf_card_reveal(&g->card.house);
        if (!g->card_pending) {
            if (!g->card_house_done) {
                int v = sf_card_value(&g->card.house);
                if (v > 16) g->card_house_done = 1;
                if (v == -1) {
                    g->card_house_done = 1;
                    g->card_end = 200;
                } else if (g->card_house_done) {
                    g->card_end = 200;
                } else {
                    g->card_pending = 1;
                    g->card_t++;
                }
            }
        } else if (!g->card_house_done) {
            card_deal(g, &g->card.house, 0);
            g->card_pending = 0;
            g->card_t++;
        }
    }
    if (g->card_t % 15 == 0 && g->card_fly == 0 && g->card_pending) { /* a hit */
        card_deal(g, &g->card.player, 0);
        g->card_t++;
        if (sf_card_value(&g->card.player) == -1) {
            g->card_stood = 1;
            g->card_house_done = 1;
            g->card_end = 200;
            sf_card_reveal(&g->card.house);
        }
        g->card_pending = 0;
    }
}

static void card_pat(sf_surface *s, const sf_upd *u, int idx, int x, int y, int alpha) {
    if (idx < 0 || idx >= u->npatterns) return;
    sf_draw_pattern_alpha(s, u, idx, x - u->patterns[idx].rect[0], y - u->patterns[idx].rect[1],
                          -1, alpha);
}

static void draw_card_game(sf_surface *s, sf_game *g) {
    if (!g->card_on) return;
    if (!g->card_loaded) {
        char dir[1600], path[1800];
        snprintf(dir, sizeof dir, "%s/System/Game/Pattern", g->gamedir ? g->gamedir : ".");
        g->card_loaded = sf_path_ci(path, sizeof path, dir, "Card.Njp") &&
                         sf_upd_load(&g->card_upd, path) == 0 ? 1 : -1;
    }
    if (g->card_loaded < 0) return;
    const sf_upd *u = &g->card_upd;
    int ox = (SCREEN_W - 640) / 2, oy = (SCREEN_H - 480) / 2;
    if (g->items->has_status && g->items->status.npatterns > 119) /* the backdrop */
        sf_draw_pattern(s, &g->items->status, 119, ox, oy, -1);
    card_pat(s, u, 65, ox + 32, oy + 40, 1000);                      /* the table */
    for (int x = 562; x > 492; x -= 10) card_pat(s, u, 53, ox + x, oy + 60, 1000); /* the deck */
    card_pat(s, u, 55, ox + 80, oy + 120, 1000);
    card_pat(s, u, 56, ox + 80, oy + 120, 500);
    for (int row = 0; row < 2; row++) { /* 0 the house, 1 the player */
        const sf_card_hand *h = row ? &g->card.player : &g->card.house;
        int x0 = ox + 182 - 24 * row, y = oy + 70 + 140 * row;
        for (int i = 0; i < h->n; i++) {
            int x = h->n < 5 ? x0 + 80 * i
                  : i == h->n - 1 ? x0 + 240 : x0 + i * (240 / (h->n - 1));
            card_pat(s, u, 54, x - 3, y + 3, 500);
            card_pat(s, u, sf_card_pattern(h->c[i]), x, y, 1000);
        }
    }
    if (!g->card_stood) {
        card_pat(s, u, 63, ox + CARD_HIT_X - 3, oy + CARD_BTN_Y + 3, 500);
        card_pat(s, u, 59, ox + CARD_HIT_X, oy + CARD_BTN_Y, 1000);
        card_pat(s, u, 63, ox + CARD_STAND_X - 3, oy + CARD_BTN_Y + 3, 500);
        card_pat(s, u, 60, ox + CARD_STAND_X, oy + CARD_BTN_Y, 1000);
    }
    int k = g->card_t % 15; /* the next card on its way from the deck */
    if (k && (!g->card_dealt || g->card_pending)) {
        const sf_card_hand *h = g->card_fly ? &g->card.house : &g->card.player;
        int tx = h->n + 1 < 5 ? (h->n + 1) * 80 + 78 + 24 * g->card_fly : 398 + 24 * g->card_fly;
        int ty = g->card_fly ? 70 : 210;
        int x = 492 + (tx - 492) * k / 15, y = 60 + (ty - 60) * k / 15;
        card_pat(s, u, 54, ox + x - 3, oy + y + 3, 500);
        card_pat(s, u, 53, ox + x, oy + y, 1000);
    }
    if (g->card_end == 0) return;
    for (int row = 0; row < 2; row++) { /* BLACKJACK / BUST */
        const sf_card_hand *h = row ? &g->card.player : &g->card.house;
        int v = sf_card_value(h), p = v == -1 ? 58 : h->n == 2 && v == 21 ? 57 : -1;
        if (p >= 0) card_pat(s, u, p, ox + (row ? 196 : 220), oy + (row ? 242 : 102), 1000);
    }
    if (g->card_end == 200) return; /* the outcome is settled on the next tick */
    int ph = g->card_result == 1 ? 62 : g->card_result == 2 ? 61 : 66; /* house's label */
    int pp = g->card_result == 1 ? 61 : g->card_result == 2 ? 62 : 66;
    card_pat(s, u, 64, ox + 36, oy + 143, 500);
    card_pat(s, u, ph, ox + 39, oy + 140, 1000);
    card_pat(s, u, 64, ox + 483, oy + 203, 500);
    card_pat(s, u, pp, ox + 486, oy + 200, 1000);
}

static void game_script_tick(sf_game *g) {
    game_rain_tick(g);
    if (!g->has_vm) return;
    g->w->nlabels = 0;
    g->unlock_sw = 0;
    if (g->quest_flash > 0) g->quest_flash--;
    game_npcs_tick(g);
    sf_scr_run(&g->vm, SF_SCS_ST_EXECFUNCTION, -1);
    for (int i = 0; g->zone_muted && i < g->nzones && i < g->w->mct.nobjs; i++) {
        if (g->warp_pending) break;
        const sf_mct_obj *o = &g->w->mct.objs[i];
        if (!zone_contains(o, g->px, g->py)) g->zone_muted[i] = 0;
        else if (!g->zone_muted[i]) sf_scr_run(&g->vm, SF_SCS_ST_ONJUDGE, 10000000 + o->id);
    }
}

/* Advances the script clock: the engine's logic thread runs one tick every
 * 33 ms, talk box or not. */
static void game_update_scripts(sf_game *g, float dt) {
    if (!g->has_vm) return;
    g->tick_acc += dt;
    for (int n = 0; g->tick_acc >= 0.033f && n < 4; n++) {
        g->tick_acc -= 0.033f;
        game_script_tick(g);
        if (g->warp_pending) break;
    }
    if (g->tick_acc > 1.0f) g->tick_acc = 0.0f;
    game_sync_objects(g);
}

static void game_script_stop(sf_game *g) {
    if (g->has_vm) sf_scr_free(&g->vm);
    g->has_vm = 0;
    free(g->zone_muted);
    g->zone_muted = NULL;
    g->nzones = 0;
    free(g->enemy_dead);
    g->enemy_dead = NULL;
    g->nenemy_dead = 0;
    g->tick_acc = 0.0f;
    g->w->nlabels = 0;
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

static int save_gold_record(sf_ssv_item *e, int32_t amount, int gx, int gy) {
    memset(e, 0, sizeof *e);
    e->cat = SF_ITEM_MISC;
    e->identified = 1;
    e->gx = gx;
    e->gy = gy;
    e->data = malloc(4);
    if (!e->data) return -1;
    e->data_len = 4;
    for (int k = 0; k < 4; k++) e->data[k] = (uint8_t)((uint32_t)amount >> (8 * k));
    return 0;
}

/* Rebuilds backpack (0), belt (1), a special list (SPEC_LIST0 + n) or a
 * storage tab (STORE_LIST0 + n) from the game. Records the item bank does not know are carried over from the
 * base save, and so is the gold of a storage tab. Returns 0 on success. */
static int save_list(const sf_game *g, sf_ssv *sv, int l) {
    const sf_inv *inv = g->inv;
    sf_ssv_list *list = l == WH_LIST ? &sv->lists[2]
                      : l >= STORE_LIST0 ? &sv->stores[l - STORE_LIST0]
                      : l >= SPEC_LIST0 ? &sv->extra[l - SPEC_LIST0] : &sv->lists[l];
    int cap = list->count + inv->bag_count + PACK_W * PACK_H, n = 0, rc = 0;
    sf_ssv_item *items = calloc((size_t)cap, sizeof *items);
    if (!items) return -1;
    uint8_t used[STORE_H][PACK_W];
    inv_occupancy(inv, l, used);
    for (int i = 0; i < list->count; i++) {
        sf_ssv_item *e = &list->items[i];
        if ((is_gold(e) && l < STORE_LIST0) || (!is_gold(e) && save_item(g->items, e))) continue;
        items[n++] = *e;
        e->data = NULL;
        if (e->gx >= 0 && e->gx < PACK_W && e->gy >= 0 && e->gy < PACK_H) used[e->gy][e->gx] = 1;
    }
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == l)
            rc |= save_record(&items[n++], inv->bag[i], &inv->bag_st[i], inv->bag_at[i].gx,
                              inv->bag_at[i].gy);
    if (l == 0) { /* gold: the base save's pile cells first, then any free one */
        int32_t left = g->gold;
        for (int i = 0; i < list->count && left > 0; i++) {
            const sf_ssv_item *e = &list->items[i];
            if (!is_gold(e) || e->gx < 0 || e->gx >= PACK_W || e->gy < 0 || e->gy >= PACK_H ||
                used[e->gy][e->gx])
                continue;
            int32_t v = left > SF_ECON_GOLD_PILE ? SF_ECON_GOLD_PILE : left;
            used[e->gy][e->gx] = 1;
            rc |= save_gold_record(&items[n++], v, e->gx, e->gy);
            left -= v;
        }
        for (int y = 0; y < PACK_H && left > 0; y++)
            for (int x = 0; x < PACK_W && left > 0; x++) {
                if (used[y][x]) continue;
                int32_t v = left > SF_ECON_GOLD_PILE ? SF_ECON_GOLD_PILE : left;
                rc |= save_gold_record(&items[n++], v, x, y);
                left -= v;
            }
        if (left > 0) rc = -1; /* no cell for it: better no save than lost gold */
    }
    for (int i = 0; i < list->count; i++) free(list->items[i].data);
    free(list->items);
    list->items = items;
    list->count = n;
    return rc ? -1 : 0;
}

/* Writes the game to `out`: the save it was started from (`base`), brought up
 * to date with the carried items, gold, character sheet, script variables and
 * place. Returns 0 on success. */
static int game_save(const sf_game *g, const char *base, const char *out) {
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
    sv.unk_a = g->ps.mines;
    if (g->w->has_mct) {
        sv.scenario_id = atoi(g->w->scenario_id);
        sv.spawn_id = g->entry_spawn;
    }
    int rc = sf_ssv_save(&sv, out);
    sf_ssv_free(&sv);
    return rc;
}

/* Loads a scenario (or bare map) and starts its script. */
/* ---- The automap ----
 * The engine keeps, per scenario, a mask at 1/10 of the map's pixels and
 * opens the 68x46 block around the player's screen spot whenever it moves.
 * OpenSF writes its own Save/opensfM<id>00.msk and never the game's. */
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

static void game_map_leave(sf_game *g) {
    if (g->mask.seen && g->mask_scen >= 0 && g->gamedir && g->map_persist) {
        char path[1800];
        long len;
        uint8_t *bmp = sf_msk_write(&g->mask, &len);
        mask_path(path, sizeof path, g, g->mask_scen, 1);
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
    mask_path(path, sizeof path, g, scen, 1);
    if (sf_msk_load(&g->mask, path) != 0 && g->vanilla_masks) {
        mask_path(path, sizeof path, g, scen, 0);
        sf_msk_load(&g->mask, path);
    }
    snprintf(dir, sizeof dir, "%s/Scenario/%s", g->gamedir, g->w->scenario_id);
    g->has_map_pic = sf_path_ci(path, sizeof path, dir, "Scenario.njp") &&
                     sf_upd_load(&g->map_pic, path) == 0 && g->map_pic.npatterns > 0;
    if (!g->has_map_icon) {
        snprintf(dir, sizeof dir, "%s/System/Game/Pattern", g->gamedir);
        g->has_map_icon = sf_path_ci(path, sizeof path, dir, "MapIcon.njp") &&
                          sf_upd_load(&g->map_icon, path) == 0;
    }
    g->map_sx = g->map_sy = 0;
    g->map_last_x = g->map_last_y = INT32_MIN;
}

static void game_map_reveal(sf_game *g, int32_t px, int32_t py) {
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
static void draw_automap(sf_surface *s, sf_game *g, int32_t px, int32_t py) {
    if (!g->map_open) return;
    const sf_item_bank *ib = g->items;
    enum { CX = 32, CY = 40, CW = 288, CH = 336 };
    int sx, sy;
    sf_obl_world_to_pixel(px, py, &sx, &sy);
    int x0 = 160 - sx / 10 - g->map_sx, y0 = 210 - sy / 10 - g->map_sy; /* mask (0,0) */
    fill_rect(s, CX, CY, CW, CH, 0xFF000000u);
    if (s->h >= CY + CH && s->w >= CX + CW) {
        sf_surface clip = { s->px + (long)CY * s->pitch + CX, CW, CH, s->pitch };
        if (g->has_map_pic) sf_draw_pattern(&clip, &g->map_pic, 0, x0 - CX, y0 - CY, -1);
        for (int y = 0; y < CH; y++) { /* hidden ground stays black */
            int my = CY + y - y0;
            uint32_t *row = clip.px + (long)y * clip.pitch;
            for (int x = 0; x < CW; x++) {
                int mx = CX + x - x0;
                if (!g->mask.seen || mx < 0 || my < 0 || mx >= g->mask.w || my >= g->mask.h ||
                    !g->mask.seen[(long)my * g->mask.w + mx])
                    row[x] = 0xFF000000u;
            }
        }
        if (g->has_map_icon && g->map_tick % 20 < 15) { /* the player, blinking */
            sf_draw_pattern(&clip, &g->map_icon, 0, 160 - g->map_sx - CX, 210 - g->map_sy - CY, -1);
            sf_draw_pattern(&clip, &g->map_icon, 1, 160 - g->map_sx - CX, 210 - g->map_sy - CY, -1);
        }
    }
    if (ib->has_status && ib->status.npatterns > 118) {
        sf_draw_pattern(s, &ib->status, 71, 0, 0, -1);
        int t = g->map_tick % 60, k = t < 30 ? (t * 5 + 350) * 2 : (130 - t) * 10;
        int16_t tint[3] = { (int16_t)k, (int16_t)k, (int16_t)k };
        sf_draw_pattern_tinted(s, &ib->status, 118, 0, 0, -1, 1000, tint);
    }
}

static void compass_show(const char *name);

static int game_load_world(sf_game *g, const char *gamedir, const char *target, int32_t spawn_id,
                           int32_t *px, int32_t *py, int *pdir, int *bgm) {
    game_script_stop(g); /* the interpreter points into the world being replaced */
    game_map_leave(g);
    int rc = world_load(g->w, g->items, gamedir, target, spawn_id, px, py, pdir, bgm, g->rng);
    g->dlg->open = 0;
    g->warp_pending = 0;
    if (rc == 0) {
        compass_show(NULL); /* stand-in for the entry script's SETCOMPASSES, which names it */
        g->entry_spawn = spawn_id;
        g->px = *px;
        g->py = *py;
        partner_setup(g);
        if (g->partner.active) partner_place(g, g->px, g->py);
    }
    if (g->w->has_scs) { /* on failure this is still the old world */
        sf_scr_host host = { g, game_query, game_talk, game_command };
        *g->rng = *g->rng * 1664525u + 1013904223u;
        if (sf_scr_init(&g->vm, &g->w->scs, &g->globals, &host, *g->rng) == 0) {
            const sf_mct *m = &g->w->mct;
            g->has_vm = 1;
            g->nzones = m->nobjs;
            g->zone_muted = calloc((size_t)(g->nzones ? g->nzones : 1), 1);
            g->nenemy_dead = m->nenemies;
            g->enemy_dead = calloc((size_t)(m->nenemies ? m->nenemies : 1), 1);
            for (int i = 0; i < m->nobjs; i++) {
                const sf_mct_obj *o = &m->objs[i];
                int32_t ch = 10000000 + o->id;
                if (g->zone_muted) g->zone_muted[i] = (uint8_t)zone_contains(o, g->px, g->py);
                sf_scr_add_net_flag(&g->vm, sf_scr_show_flag(ch), o->visible);
                sf_scr_add_net_flag(&g->vm, sf_scr_mean_flag(ch), o->meaning);
                sf_scr_add_net_flag(&g->vm, sf_scr_exst_flag(ch), o->solid);
            }
            /* NPCs and enemies have the same three flags; their initial values
             * are not in the fields decoded so far, so assume they start on. */
            for (int i = 0; i < m->nnpcs + m->nenemies; i++) {
                int32_t ch = i < m->nnpcs ? 12000000 + m->npcs[i].id
                                          : 14000000 + m->enemies[i - m->nnpcs].id;
                sf_scr_add_net_flag(&g->vm, sf_scr_show_flag(ch), 1);
                sf_scr_add_net_flag(&g->vm, sf_scr_mean_flag(ch), 1);
                sf_scr_add_net_flag(&g->vm, sf_scr_exst_flag(ch), 1);
            }
            if (rc == 0) sf_scr_run(&g->vm, SF_SCS_ST_ENTRYSCENARIO, -1);
            game_sync_objects(g);
        }
    }
    game_map_enter(g); /* the new world's, or the old one's again on failure */
    return rc;
}

/* ---- Hover picking & scene rendering ---- */

/* The original's options. prio[kind] is the engine's rank of ENEMY, OBJ.,
 * ITEM, PEOPLE and COMPANION under the cursor (4 = first); range picks the
 * half-size of the engine's pick box around the cursor: 0, 12, 16, 24, 48. */
typedef struct { int objects, shadow, darkness, range, prio[5]; } play_opt;
static play_opt g_opt = { 1, 1, 1, 2, { 4, 2, 3, 1, 0 } };
enum { PK_ENEMY, PK_OBJ, PK_ITEM, PK_PEOPLE, PK_COMPANION };

static int opt_prio_ok(const int *p) {
    int seen = 0;
    for (int i = 0; i < 5; i++) {
        if (p[i] < 0 || p[i] > 4) return 0;
        seen |= 1 << p[i];
    }
    return seen == 31;
}

/* A click on the label in place `pos` (0 = first) sends that kind to the back. */
static void opt_prio_click(play_opt *o, int pos) {
    int k = 0;
    while (k < 5 && o->prio[k] != 4 - pos) k++;
    if (k == 5) return;
    for (int i = 0; i < 5; i++)
        if (o->prio[i] < o->prio[k]) o->prio[i]++;
    o->prio[k] = 0;
}

/* The pick: of what the cursor's box touches, the kind ranked first wins and,
 * within a kind, the nearest. OpenSF's own boxes stand for NORMAL; the other
 * ranges grow or shrink them by the difference of the engine's pick boxes. */
static void hover_try(int kind_rank, int d2, int kind, int idx, int *best_rank, int *best_d2,
                      int *out_kind, int *out_idx) {
    if (kind_rank < *best_rank || (kind_rank == *best_rank && d2 >= *best_d2)) return;
    *best_rank = kind_rank;
    *best_d2 = d2;
    *out_kind = kind;
    *out_idx = idx;
}

static void find_hover(const sf_world *w, int cam_x, int cam_y, int mx, int my,
                       int *out_kind, int *out_idx) {
    static const int PICK[5] = { 0, 12, 16, 24, 48 };
    *out_kind = 0;
    *out_idx = -1;
    int best_d2 = 999999, best_rank = -1;
    int gr = PICK[g_opt.range < 0 || g_opt.range > 4 ? 2 : g_opt.range] - 16;

    for (int i = 0; i < MAX_DROPS; i++) {
        const drop_t *d = &w->drops[i];
        if (!d->active || !d->item) continue;
        int px, py;
        sf_obl_world_to_pixel(d->x, d->y, &px, &py);
        int sx = px - cam_x, sy = py - cam_y;
        if (mx < sx - 18 - gr || mx > sx + 18 + gr || my < sy - 24 - gr || my > sy + 14 + gr)
            continue;
        int d2 = (mx - sx) * (mx - sx) + (my - (sy - 4)) * (my - (sy - 4));
        hover_try(g_opt.prio[PK_ITEM], d2, 4, i, &best_rank, &best_d2, out_kind, out_idx);
    }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &w->enemies[i];
        if (!e->active || e->state == ST_DEAD) continue;
        int px, py;
        sf_obl_world_to_pixel(e->x, e->y, &px, &py);
        int sx = px - cam_x, sy = py - cam_y;
        if (mx < sx - 26 - gr || mx > sx + 26 + gr || my < sy - 58 - gr || my > sy + 10 + gr)
            continue;
        int d2 = (mx - sx) * (mx - sx) + (my - (sy - 24)) * (my - (sy - 24));
        hover_try(g_opt.prio[PK_ENEMY], d2, 1, i, &best_rank, &best_d2, out_kind, out_idx);
    }
    for (int i = 0; i < MAX_NPCS; i++) {
        const npc_t *n = &w->npcs[i];
        if (!n->active || !n->name[0]) continue;
        int px, py;
        sf_obl_world_to_pixel(n->x, n->y, &px, &py);
        int sx = px - cam_x, sy = py - cam_y;
        if (mx < sx - 24 - gr || mx > sx + 24 + gr || my < sy - 58 - gr || my > sy + 10 + gr)
            continue;
        int d2 = (mx - sx) * (mx - sx) + (my - (sy - 24)) * (my - (sy - 24));
        hover_try(g_opt.prio[PK_PEOPLE], d2, 2, i, &best_rank, &best_d2, out_kind, out_idx);
    }
    for (int i = 0; i < MAX_SOBJS; i++) {
        const sobj_t *so = &w->sobjs[i];
        if (!so->active || !so->shown || (!so->name[0] && !so->usable)) continue;
        int px, py;
        sf_obl_world_to_pixel(so->x, so->y, &px, &py);
        int sx = px - cam_x, sy = py - cam_y;
        if (mx < sx - 32 - gr || mx > sx + 32 + gr || my < sy - 56 - gr || my > sy + 14 + gr)
            continue;
        int d2 = (mx - sx) * (mx - sx) + (my - (sy - 20)) * (my - (sy - 20));
        hover_try(g_opt.prio[PK_OBJ], d2, 3, i, &best_rank, &best_d2, out_kind, out_idx);
    }
}

/* ---- bottom bar ---- */

/* Quick-use slot i (0..7) inside the bar's 640x68 art: four over four. */
static void hud_belt_slot(int i, int *x, int *y) {
    *x = (i < 4 ? 361 : 409) + (i % 4) * 32;
    *y = i < 4 ? 6 : 38;
}

/* Index in the bag of the item on belt slot `slot`, -1 = empty. */
static int belt_item(const sf_inv *inv, int slot) {
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == 1 && inv->bag_at[i].gy * BELT_W + inv->bag_at[i].gx == slot)
            return i;
    return -1;
}

static int hud_belt_at(const sf_surface *s, int mx, int my) {
    for (int i = 0; i < BELT_W * BELT_H; i++) {
        int x, y;
        hud_belt_slot(i, &x, &y);
        if (pt_in(mx, my, (s->w - 640) / 2 + x, s->h - HUD_H + y, 24, 24)) return i;
    }
    return -1;
}

/* The game's own bar: HP and MP tubes, level and the eight belt slots. The
 * positions were measured on the art, not read from the engine. */
static void draw_hud(sf_surface *s, const sf_item_bank *ib, const sf_inv *inv,
                     int php, int pmax_hp) {
    int ox = (s->w - 640) / 2, oy = s->h - HUD_H;
    hud_pattern(s, &ib->hud, 7, ox, oy - 12);
    for (int i = 0; i < BELT_W * BELT_H; i++) { /* the art's slots are see-through */
        int x, y;
        hud_belt_slot(i, &x, &y);
        fill_rect(s, ox + x - 1, oy + y - 1, 26, 26, 0xFF0C0808u);
    }
    hud_pattern(s, &ib->hud, 8, ox, oy);
    if (ib->hud.npatterns > 11) /* pat 8 has both lit; pat 11 covers RUN, pat 10 covers WALK */
        sf_draw_pattern(s, &ib->hud, inv->running ? 10 : 11, ox, s->h - 480, -1);
    /* A shorter surface clips the fill to what is left. */
    sf_surface cut = *s;
    cut.w = ox + 81 + (pmax_hp > 0 && php > 0 ? 206 * php / pmax_hp : 0);
    if (cut.w > s->w) cut.w = s->w;
    hud_pattern(&cut, &ib->hud, 0, ox + 81, oy + 13);
    cut = *s;
    if (inv->eff && inv->eff[SF_PS_MP_MAX] > 0 && ib->hud.npatterns > 3) {
        const int32_t *r = ib->hud.patterns[3].rect;
        int32_t mp = inv->eff[SF_PS_MP] < 0 ? 0 : inv->eff[SF_PS_MP];
        if (mp > inv->eff[SF_PS_MP_MAX]) mp = inv->eff[SF_PS_MP_MAX];
        cut.w = ox + 106 + (int)((int64_t)(r[2] - r[0]) * mp / inv->eff[SF_PS_MP_MAX]);
        if (cut.w > s->w) cut.w = s->w;
    }
    hud_pattern(&cut, &ib->hud, 3, ox + 106, oy + 40);
    hud_pattern(s, &ib->hud, 15, ox + 515, oy - 19); /* EXP, over the MENU tab */
    cut = *s;
    cut.w = ox + 530 + 109 * (inv->exp_pm < 0 ? 0 : inv->exp_pm > 1000 ? 1000 : inv->exp_pm) / 1000;
    if (cut.w > s->w) cut.w = s->w;
    hud_pattern(&cut, &ib->hud, 14, ox + 530, oy - 17);
    if (inv->power_ready && ib->hud.npatterns > 13) { /* the power button, blinking */
        int16_t lit = (inv->tick & 3) > 1 ? 800 : 1000, tint[3] = { lit, lit, lit };
        sf_draw_pattern_tinted(s, &ib->hud, 12, ox, s->h - 480, -1, 1000, tint);
    } else if (inv->power_flash) { /* just pressed */
        hud_pattern(s, &ib->hud, 13, ox + 25, s->h - 72);
    }
    char lv[16];
    snprintf(lv, sizeof lv, "%d", inv->level > 0 ? inv->level : 1);
    draw_text(s, ox + 50, oy + 53, lv, 0xFFF0E0B0u);
    for (int i = 0; i < BELT_W * BELT_H; i++) {
        int n = belt_item(inv, i), x, y;
        if (n < 0) continue;
        hud_belt_slot(i, &x, &y);
        draw_icon_ex(s, ib, inv->bag[n], &inv->bag_st[n], ox + x, oy + y, 24, 24, 1000, inv->tick);
    }
}

/* ---- the game's STATUS window ----
 * Status.njp pattern 5 carries the labels; the values go at the right end of
 * each box (positions measured on the art): values, class, the eight
 * elemental levels and the alignment point on the compass. */
static void sheet_value(sf_surface *s, int right, int y, int32_t v) {
    char t[16];
    snprintf(t, sizeof t, "%d", (int)v);
    draw_text(s, right - text_px_width(t), y, t, 0xFFFFFFFFu);
}

static void draw_sheet(sf_surface *s, const sf_inv *inv, int php, int pmax_hp) {
    const sf_item_bank *b = inv->bank;
    const int32_t *v = inv->eff;
    char t[48];
    fill_rect(s, 8, 8, 304, 400, 0xFF0C0808u); /* behind the art's holes */
    hud_pattern(s, &b->status, 5, 0, 0);
    draw_text(s, 94, 45, inv->hero, 0xFFFFFFFFu);
    sheet_value(s, 300, 45, v[SF_PS_LEVEL]);
    const sf_tbd_table *need = b->has_tbd ? sf_tbd_find(&b->tbd, 13) : NULL;
    int lv = v[SF_PS_LEVEL];
    if (need && lv > 0 && lv <= need->rows)
        snprintf(t, sizeof t, "%d/%d", (int)v[SF_PS_EXP], (int)sf_tbd_get_int(need, lv - 1, 0, 0));
    else
        snprintf(t, sizeof t, "%d", (int)v[SF_PS_EXP]);
    draw_text(s, 300 - text_px_width(t), 69, t, 0xFFFFFFFFu);
    snprintf(t, sizeof t, "%d/%d", php, pmax_hp);
    draw_text(s, 124 - text_px_width(t), 93, t, 0xFFFFFFFFu);
    sheet_value(s, 92, 118, v[SF_PS_STRENGTH]);
    sheet_value(s, 196, 118, v[SF_PS_ATTACK]);
    sheet_value(s, 300, 118, v[SF_PS_DEFENSE]);
    sheet_value(s, 147, 142, v[SF_PS_HIT]);
    sheet_value(s, 300, 142, v[SF_PS_EVASION]);
    sheet_value(s, 147, 166, v[SF_PS_WALK_SPEED]);
    sheet_value(s, 300, 166, v[SF_PS_ATTACK_SPEED]);
    sheet_value(s, 124, 197, v[SF_PS_MP_MAX]);
    sheet_value(s, 147, 222, v[SF_PS_M_ATTACK]);
    sheet_value(s, 300, 222, v[SF_PS_M_DEFENSE]);
    sheet_value(s, 147, 246, v[SF_PS_M_HIT]);
    sheet_value(s, 300, 246, v[SF_PS_M_EVASION]);

    /* Class, by sex as the engine names them (its status text). */
    if (inv->ps) {
        int cls = inv->ps->stats[SF_PS_CLASS], female = inv->ps->stats[SF_PS_SEX] == 0;
        const char *name = cls == SF_CLASS_HUNTER ? "Hunter" : cls == SF_CLASS_WARRIOR ? "Warrior"
                         : cls == SF_CLASS_WIZARD ? (female ? "Witch" : "Wizard") : "Mercenary";
        draw_text(s, 48 - text_px_width(name) / 2, 45, name, 0xFFFFFFFFu);
    }
    if (!inv->aff) return;
    /* The eight elements: a bar for the level (-10..10, red below zero) and
     * the number; rows in the art's order, which is the affinities' order. */
    for (int i = 0; i < 8; i++) {
        int a = inv->aff[i], y = 266 + 16 * i;
        int w = (a < 0 ? -a : a) * 58 / 10;
        if (w > 0) fill_rect(s, 172, y + 2, w, 8, a < 0 ? 0xFFB03020u : 0xFF40A0E0u);
        snprintf(t, sizeof t, "%+d", a);
        if (a == 0) snprintf(t, sizeof t, "0");
        draw_text(s, 300 - text_px_width(t), y + 1, t, 0xFFFFFFFFu);
    }
    if (inv->ps) { /* the alignment point on the compass (poles 20000 out = 57 px) */
        int cx = 78, cy = 328;
        int dx = (int)((int64_t)inv->ps->stats[SF_PS_ALIGN_X] * 57 / 20000);
        int dy = (int)((int64_t)inv->ps->stats[SF_PS_ALIGN_Y] * 57 / 20000);
        fill_rect(s, cx + dx - 2, cy - dy - 2, 5, 5, 0xFFFFE060u);
    }
}

/* ---- The darkness ----
 * Every frame the engine fills an 8-bit sheet the size of the view with
 * Dark.njp part 0 (640x420, a soft ellipse: 251 in the middle, 0 from the rim
 * out), adds part 3 around each player and part light + 1 around each shown
 * scenario object that has a light, the sums stopping at 255, and multiplies
 * the picture of the world by it (x * v / 255 per channel). It does so on
 * every map, the towns too, under the name tags and the windows. The sheet
 * is laid with the player at (320, 240), where the engine's scroll keeps him;
 * here it follows him when the camera lags or stops at the map's edge.
 * Guess: on a view wider than 640 part 0 is stretched sideways to span it
 * (the lights keep their size); past its edges the edge value goes on. */
enum { DARK_W = 640, DARK_H = 420, DARK_PX = 320, DARK_PY = 240, DARK_PLAYER = 3,
       DARK_MAX_W = 1920 };

/* The engine's level, 1000 when it starts and never set again: below 1000
 * the sheet is scaled down (darker), above it pulled towards white, and
 * 2000 skips the pass. */
static int g_dark_level = 1000;

static void dark_light(uint8_t *buf, int bw, int bh, const sf_part *p, int cx, int cy) {
    if (p->bpp != 8 || !p->pixels) return;
    int x0 = cx - p->w / 2, y0 = cy - p->h / 2;
    for (int y = y0 < 0 ? -y0 : 0; y < p->h && y0 + y < bh; y++) {
        const uint8_t *src = p->pixels + (long)(p->h - 1 - y) * p->stride;
        uint8_t *dst = buf + (long)(y0 + y) * bw + x0;
        for (int x = x0 < 0 ? -x0 : 0; x < p->w && x0 + x < bw; x++) {
            int v = dst[x] + src[x];
            dst[x] = (uint8_t)(v > 255 ? 255 : v);
        }
    }
}

static void draw_darkness(sf_surface *s, const sf_upd *dk, const sf_world *w,
                          int32_t px, int32_t py, int cam_x, int cam_y) {
    static uint8_t buf[DARK_MAX_W * SCREEN_H];
    static int col[DARK_MAX_W];
    if (g_dark_level == 2000 || dk->nparts < 1 || s->w > DARK_MAX_W || s->h > SCREEN_H) return;
    const sf_part *amb = &dk->parts[0];
    if (amb->bpp != 8 || amb->w != DARK_W || amb->h != DARK_H || !amb->pixels) return;
    int psx, psy;
    sf_obl_world_to_pixel(px, py, &psx, &psy);
    psx -= cam_x;
    psy -= cam_y;
    int span = s->w > DARK_W ? s->w : DARK_W;
    for (int x = 0; x < s->w; x++) {
        long n = (long)(x - psx) * DARK_W + (long)DARK_PX * span;
        col[x] = n < 0 ? 0 : n / span >= DARK_W ? DARK_W - 1 : (int)(n / span);
    }
    for (int y = 0; y < s->h; y++) {
        int by = y - psy + DARK_PY;
        if (by < 0) by = 0;
        if (by >= DARK_H) by = DARK_H - 1;
        const uint8_t *src = amb->pixels + (long)(DARK_H - 1 - by) * amb->stride;
        uint8_t *dst = buf + (long)y * s->w;
        for (int x = 0; x < s->w; x++) dst[x] = src[col[x]];
    }
    if (dk->nparts > DARK_PLAYER) dark_light(buf, s->w, s->h, &dk->parts[DARK_PLAYER], psx, psy);
    for (int i = 0; i < MAX_SOBJS; i++) {
        const sobj_t *so = &w->sobjs[i];
        if (!so->active || !so->shown || so->light < 0 || so->light + 1 >= dk->nparts) continue;
        int lx, ly;
        sf_obl_world_to_pixel(so->x, so->y, &lx, &ly);
        dark_light(buf, s->w, s->h, &dk->parts[so->light + 1], lx - cam_x, ly - cam_y);
    }
    uint8_t lut[256]; /* the sheet's grey palette, bent by the level */
    for (int i = 0; i < 256; i++) {
        int d = g_dark_level - 1000;
        lut[i] = (uint8_t)(i + (d > 0 ? (255 - i) * d : i * d) / 1000);
    }
    for (int y = 0; y < s->h; y++) {
        uint32_t *row = s->px + (long)y * s->pitch;
        const uint8_t *b = buf + (long)y * s->w;
        for (int x = 0; x < s->w; x++) {
            uint32_t c = row[x], v = lut[b[x]];
            if (v == 255) continue;
            row[x] = (c & 0xFF000000u) | ((c >> 16 & 255) * v / 255) << 16 |
                     ((c >> 8 & 255) * v / 255) << 8 | (c & 255) * v / 255;
        }
    }
}

/* ---- the MAGIC window (Status.njp 6, the STATUS window's other tab) ----
 * From the engine's draw and click code: six spells a page from y 59, 48
 * apart, each a 32 px frame (pattern 32) at x 24 with the 26 px icon inside
 * and its name and numbers beside it; the page arrows (patterns 69 and 70)
 * below, then the eight quick slots, 32 px apart from x 29. A usable spell
 * (flag 3) is picked up with the left button, from the list or from a slot,
 * and dropped on a slot; another slot holding it is emptied. Flag 1 shows
 * the icon at 30 %. The engine prints in fixed 6 px columns from x 60; the
 * line pitch here is a guess. */
enum {
    MAGIC_PER = 6, MAGIC_PAGES = 4, MAGIC_Y0 = 59, MAGIC_ROW = 48, MAGIC_COL0 = 60,
    MAGIC_SLOT_X = 29, MAGIC_SLOT_Y = 356, MAGIC_ARROW_Y = 335,
};

static void magic_icon(sf_surface *s, const sf_item_bank *b, int pat, int x, int y, int alpha) {
    if (b->has_magic && pat >= 0 && pat < b->magic_icon.npatterns)
        sf_draw_pattern_alpha(s, &b->magic_icon, pat, x, y, -1, alpha);
}

/* Text with the engine's black shadow; right > 0 ends it at that column. */
static void magic_text(sf_surface *s, int col, int y, const char *t, uint32_t rgb, int right) {
    int x = MAGIC_COL0 + col * 6 - (right ? (text_px_width(t) + 1) : 0);
    draw_text(s, x + 1, y + 1, t, 0xFF000000u);
    draw_text(s, x, y, t, rgb);
}

static void draw_magic(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    const sf_pstat *ps = inv->ps;
    const sf_tbd *tbd = b->has_tbd ? &b->tbd : NULL;
    const uint32_t gold = 0xFFE0C080u, olive = 0xFFA0A040u, white = 0xFFE0E0E0u, red = 0xFFE04040u;
    char t[32];
    int tip = -1;
    fill_rect(s, 8, 8, 304, 400, 0xFF0C0808u); /* behind the art's holes */
    hud_pattern(s, &b->status, 6, 0, 0);
    for (int r = 0; r < MAGIC_PER; r++) {
        int sp = inv->magic_page * MAGIC_PER + r, y = MAGIC_Y0 + MAGIC_ROW * r;
        if (sp >= SF_PSTAT_NSPELLS) break;
        hud_pattern(s, &b->status, 32, 24, y - 3);
        int flag = ps->spell_flags[sp];
        if (!(flag & 1)) continue;
        magic_icon(s, b, sp + 2, 27, y, flag == 3 ? 1000 : 300);
        int base = ps->spell_level[sp];
        int lv = sf_pstat_spell_cast_level(inv->eff, base, inv->power_on);
        sf_spell_params par;
        sf_spell_params_get(tbd, sp, lv, &par);
        /* The name: the table's first line up to its " - <element>" tail
         * (the engine prints names of its own, which are just that). */
        const char *full = sf_spell_name(tbd, sp), *cut = full ? strstr(full, " - ") : NULL;
        char nm[40];
        snprintf(nm, sizeof nm, "%.*s", cut ? (int)(cut - full) : 39, full ? full : "?");
        draw_text(s, 59, y + 9, nm, 0xFF000000u);
        draw_text(s, 58, y + 8, nm, gold);
        /* line 1: the level (gold when raised, red when lowered) and its experience */
        magic_text(s, 22, y + 1, sf_tr(i18n, "ui.mg_lv", "Lv."), olive, 0);
        snprintf(t, sizeof t, "%d", lv);
        magic_text(s, 27, y + 1, t, base < lv ? gold : base > lv ? red : white, 1);
        magic_text(s, 29, y + 1, sf_tr(i18n, "ui.mg_exp", "Exp."), olive, 0);
        if (base >= SF_PSTAT_SPELL_LEVEL_MAX) {
            magic_text(s, 34, y + 1, sf_tr(i18n, "ui.mg_max", "Max"), gold, 0);
        } else {
            snprintf(t, sizeof t, "%d", (int)ps->spell_exp[sp]);
            magic_text(s, 36, y + 1, t, white, 1);
            magic_text(s, 36, y + 1, "/", olive, 0);
            snprintf(t, sizeof t, "%d", (int)sf_spell_exp_needed(tbd, sp, base));
            magic_text(s, 40, y + 1, t, white, 1);
        }
        /* line 2: the MP it costs and what it does at that level */
        magic_text(s, 22, y + 15, sf_tr(i18n, "ui.mg_mp", "MP."), olive, 0);
        snprintf(t, sizeof t, "%d", (int)par.mp);
        magic_text(s, 28, y + 15, t, white, 1);
        sf_spell_show show = sf_spell_show_of(sp);
        const char *lbl = show == SF_SPELL_SHOW_HEAL_PCT ? sf_tr(i18n, "ui.mg_heal", "Heal.")
                        : show == SF_SPELL_SHOW_DEF_PCT ? sf_tr(i18n, "ui.mg_def", "Def.")
                        : show == SF_SPELL_SHOW_SHIELD_PCT ? sf_tr(i18n, "ui.mg_shield", "Shield.")
                        : show == SF_SPELL_SHOW_REFLECT_PCT ? sf_tr(i18n, "ui.mg_refper", "RefPer.")
                        : sf_tr(i18n, "ui.mg_attack", "Attack.");
        if (show != SF_SPELL_SHOW_NONE) {
            magic_text(s, 29, y + 15, lbl, olive, 0);
            snprintf(t, sizeof t, "%d", (int)par.power);
            magic_text(s, show == SF_SPELL_SHOW_ATTACK ? 40 : 39, y + 15, t, white, 1);
            if (show != SF_SPELL_SHOW_ATTACK) magic_text(s, 39, y + 15, "%", olive, 0);
        }
        if (flag == 3 && mx > 60 && mx < 228 && my >= y + 7 && my < y + 19) tip = sp;
    }
    if (inv->magic_page > 0) hud_pattern(s, &b->status, 69, 17, 336);
    if (inv->magic_page < MAGIC_PAGES - 1) hud_pattern(s, &b->status, 70, 272, 336);
    for (int q = 0; q < SF_PSTAT_NQUICK; q++) {
        int sp = ps->quick[q];
        if (sp >= 0 && sp < SF_PSTAT_NSPELLS && ps->spell_flags[sp] == 3)
            magic_icon(s, b, sp + 2, MAGIC_SLOT_X + 3 + 32 * q, MAGIC_SLOT_Y + 3, 1000);
    }
    /* Over a spell's name: its description, the lines of table 600 + spell. */
    const sf_tbd_table *txt = tip >= 0 && tbd && inv->magic_drag < 0 ? sf_tbd_find(tbd, 600 + tip) : NULL;
    if (txt && txt->rows > 0) {
        int n = txt->rows > 30 ? 30 : txt->rows, w = 0;
        for (int i = 0; i < n; i++) {
            const char *ln = sf_tbd_get_str(txt, i, 0);
            int lw = ln ? text_px_width(ln) : 0;
            if (lw > w) w = lw;
        }
        int bw = w + 10, bh = n * 10 + 8, bx = mx - bw / 2, by = my + 10;
        if (bx + bw > s->w - 1) bx = s->w - 1 - bw;
        if (bx < 1) bx = 1;
        if (by + bh > s->h - 1) by = s->h - 1 - bh;
        fill_rect(s, bx, by, bw, bh, 0xE0000000u);
        stroke_rect(s, bx, by, bw, bh, 0xFFFFFFFFu);
        for (int i = 0; i < n; i++) {
            const char *ln = sf_tbd_get_str(txt, i, 0);
            if (ln) draw_text(s, bx + 5, by + 5 + 10 * i, ln, white);
        }
    }
}

/* A left press on the MAGIC window: the STATUS tab, a spell or a slot to
 * pick up, a page arrow. Returns 1 if the press was the window's. */
static int handle_magic_click(sf_inv *inv, sf_audio *au, int mx, int my) {
    const sf_pstat *ps = inv->ps;
    if (!inv->magic_open || inv->store_open || !has_window(inv) || !ps || mx >= 320 || my >= 412)
        return 0;
    if (my < 37 && mx < 160) { /* the other tab */
        inv->magic_open = 0;
        inv->sheet_open = 1;
        audio_play_sfx(au, 0x3a, 0.7f);
        return 1;
    }
    for (int r = 0; r < MAGIC_PER; r++) {
        int sp = inv->magic_page * MAGIC_PER + r;
        if (sp >= SF_PSTAT_NSPELLS) break;
        if (ps->spell_flags[sp] == 3 && pt_in(mx, my, 24, MAGIC_Y0 - 3 + MAGIC_ROW * r, 32, 32)) {
            inv->magic_drag = sp;
            audio_play_sfx(au, 0x39, 0.7f);
        }
    }
    int turn = pt_in(mx, my, 16, MAGIC_ARROW_Y, 33, 16) ? -1 : pt_in(mx, my, 271, MAGIC_ARROW_Y, 33, 16) ? 1 : 0;
    if (turn && inv->magic_page + turn >= 0 && inv->magic_page + turn < MAGIC_PAGES) {
        inv->magic_page += turn;
        audio_play_sfx(au, 0x3a, 0.7f);
    }
    for (int q = 0; q < SF_PSTAT_NQUICK; q++)
        if (ps->quick[q] != -1 && pt_in(mx, my, MAGIC_SLOT_X + 32 * q, MAGIC_SLOT_Y, 32, 32)) {
            inv->magic_drag = ps->quick[q];
            audio_play_sfx(au, 0x39, 0.7f);
        }
    return 1;
}

/* Spell `sp` into quick slot `q` (F1 + q); no spell sits in two slots. */
static void magic_assign(sf_pstat *ps, int q, int sp) {
    if (q < 0 || q >= SF_PSTAT_NQUICK || sp < 0 || sp >= SF_PSTAT_NSPELLS) return;
    for (int k = 0; k < SF_PSTAT_NQUICK; k++)
        if (ps->quick[k] == sp) ps->quick[k] = -1;
    ps->quick[q] = sp;
}

/* The left button comes up: the spell on the cursor lands on the slot under it. */
static void magic_drop(sf_inv *inv, sf_pstat *ps, sf_audio *au, int mx, int my) {
    int sp = inv->magic_drag;
    inv->magic_drag = -1;
    if (sp < 0 || !inv->magic_open) return;
    for (int q = 0; q < SF_PSTAT_NQUICK; q++)
        if (pt_in(mx, my, MAGIC_SLOT_X + 32 * q, MAGIC_SLOT_Y, 32, 32)) {
            magic_assign(ps, q, sp);
            audio_play_sfx(au, 0x3a, 0.7f);
        }
}

/* The STATUS window's MAGIC tab. */
static int handle_sheet_tab(sf_inv *inv, sf_audio *au, int mx, int my) {
    if (!inv->sheet_open || inv->store_open || !has_window(inv) || my >= 37 || mx < 160 || mx >= 320)
        return 0;
    inv->sheet_open = 0;
    inv->magic_open = 1;
    audio_play_sfx(au, 0x3a, 0.7f);
    return 1;
}

/* ---- the SPECIAL ITEM window (Status.njp 101, in the item window's place) ----
 * Four lists of 32 px cells, 9 wide, from x 16 (the engine's hit tests):
 * scenario items (2 rows from y 72), collector's items (1 row, y 168),
 * extra items (1 row, y 232) and attribute medicines (2 rows, y 296). An
 * item always sits in the cell Item.Ibn gives it. Only the medicines can be
 * used. The button at the bottom goes back to the item window. */
static const int SPEC_Y[NSPEC] = { 72, 168, 232, 296 };

static int special_item_at(const sf_inv *inv, int mx, int my) {
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list < SPEC_LIST0 || c->list >= SPEC_LIST0 + NSPEC) continue;
        if (pt_in(mx, my, WIN_X + GRID_X + c->gx * CELL, SPEC_Y[c->list - SPEC_LIST0] + c->gy * CELL,
                  item_w(inv->bag[i]) * CELL, item_h(inv->bag[i]) * CELL))
            return i;
    }
    return -1;
}

static void draw_special(sf_surface *s, const sf_inv *inv, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    fill_rect(s, WIN_X + 8, 8, WIN_W - 16, WIN_H - 16, 0xFF0C0808u);
    hud_pattern(s, &b->status, 101, WIN_X, 0);
    hud_pattern(s, &b->status, pt_in(mx, my, WIN_X + SPEC_BTN_X, SPEC_BTN_Y, SPEC_BTN_W, SPEC_BTN_H) ? 115 : 114,
                WIN_X + 41, 393);
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list < SPEC_LIST0 || c->list >= SPEC_LIST0 + NSPEC) continue;
        draw_icon_ex(s, b, inv->bag[i], &inv->bag_st[i], WIN_X + GRID_X + c->gx * CELL,
                     SPEC_Y[c->list - SPEC_LIST0] + c->gy * CELL, item_w(inv->bag[i]) * CELL,
                     item_h(inv->bag[i]) * CELL, 1000, inv->tick);
    }
}

/* The window's own button: back to the item window. */
static int handle_special_click(sf_inv *inv, sf_audio *au, int mx, int my) {
    if (!inv->special_open || inv->open || !has_window(inv) ||
        !pt_in(mx, my, WIN_X + SPEC_BTN_X, SPEC_BTN_Y, SPEC_BTN_W, SPEC_BTN_H))
        return 0;
    inv->special_open = 0;
    inv->open = 1;
    audio_play_sfx(au, 0x3a, 0.7f);
    return 1;
}

/* An attribute medicine: the alignment point moves a step towards the
 * medicine's pole (the white one: back to the centre). As in the engine it
 * is used up only when the point moved. Returns 1 if it was. */
static int game_use_drug(sf_game *g, int i) {
    sf_inv *inv = g->inv;
    if (i < 0 || i >= inv->bag_count || inv->bag[i]->cat != SF_ITEM_CONSUMABLE) return 0;
    if (!sf_pstat_align_shift(g->ps.stats, inv->bag[i]->align_pole, inv->bag[i]->align_step)) return 0;
    inv_remove(inv, i);
    game_player_stats(g, NULL);
    return 1;
}

/* ---- the bar's Magic/Attack menu ----
 * The engine's layout: the eight quick slots as 16 px icons at y 392, a
 * 4 px gap before each group of four; the slot picked for the right button
 * shows its 26 px icon from y 382 instead; then the attack icon the same
 * way. It starts at x 224, at 344 beside a window on the left and at 124
 * beside one on the right, and is hidden when both halves are covered
 * (OpenSF: kept between the two when a wide screen leaves room).
 * Draws the menu (s != NULL) and returns what (mx, my) is on: 0..7 a slot
 * with a usable spell, 8 the attack icon, -2 an empty slot, -1 nothing. */
static int magic_bar_walk(sf_surface *s, const sf_inv *inv, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    if (!b || !b->has_magic || !inv->ps || inv->shop) return -1;
    int left = inv->sheet_open || inv->magic_open || inv->store_open;
    int right = inv->open || inv->special_open;
    int x = left && right ? (WIN_X - 320 >= 184 ? 324 : -1) : left ? 344 : right ? WIN_X - 196
          : (SCREEN_W - 640) / 2 + 224;
    int hit = -1;
    if (x < 0) return -1;
    for (int q = 0; q < SF_PSTAT_NQUICK; q++) {
        int sp = inv->ps->quick[q], w = 16;
        if (q % 4 == 0) x += 4;
        if (sp < 0 || sp >= SF_PSTAT_NSPELLS || inv->ps->spell_flags[sp] != 3) {
            if (s) hud_pattern(s, &b->magic_bar, 3, x, 392);
            if (pt_in(mx, my, x, 392, 16, 16)) hit = -2;
        } else if (sp == inv->sel_spell) {
            w = 26;
            if (s) magic_icon(s, b, sp + 2, x, 382, 1000);
            if (pt_in(mx, my, x, 382, 26, 26)) hit = q;
        } else {
            if (s) hud_pattern(s, &b->magic_bar, sp + 4, x, 392);
            if (pt_in(mx, my, x, 392, 16, 16)) hit = q;
        }
        x += w;
    }
    if (inv->sel_spell < 0) {
        if (s) magic_icon(s, b, 0, x + 4, 382, 1000);
        if (pt_in(mx, my, x + 4, 382, 26, 26)) hit = 8;
    } else {
        if (s) hud_pattern(s, &b->magic_bar, 2, x + 4, 392);
        if (pt_in(mx, my, x + 4, 392, 16, 16)) hit = 8;
    }
    return hit;
}

/* ---- Increased-Power Mode ----
 * The engine counts the player's kills; at 50 (30 with the extra item
 * "Sprit Stone" carried) the bar's button blinks and P or a click on it
 * spends the count for 900 ticks of: walk and attack speed at their top
 * step, spells cast two levels higher, defense against blows 12/10, a hum
 * (clip 0x4c) every 15 ticks and animation 500 (Powerup.caf) on the
 * player. Berserker cannot be cast meanwhile. Not done here: a hunter's
 * one-in-three special attack. */
static int game_power_ready(const sf_game *g) {
    const sf_inv *inv = g->inv;
    int stone = 0;
    for (int i = 0; i < inv->bag_count; i++)
        stone |= inv->bag_at[i].list == SPEC_LIST0 + 2 && inv->bag[i]->cat == SF_ITEM_MISC &&
                 inv->bag[i]->id == SF_POWER_STONE_ID;
    return sf_pstat_power_ready(g->power_charge, stone);
}

static int game_power_on(sf_game *g) {
    if (!game_power_ready(g)) return 0;
    g->power_charge = 0;
    g->power_ticks = SF_POWER_TICKS;
    g->power_flash = 5;
    return 1;
}

static void game_power_tick(sf_game *g, sf_audio *au) {
    if (g->power_flash) g->power_flash--;
    if (!g->power_ticks) return;
    if (g->power_ticks % 15 == 0 && au) audio_play_sfx(au, 0x4c, 0.5f);
    g->power_ticks--;
}

/* What the bar and the windows show of the game's state. */
static void game_show(sf_game *g, int sel_spell, int idle) {
    sf_inv *inv = g->inv;
    inv->sel_spell = sel_spell;
    inv->power_ready = game_power_ready(g);
    inv->power_on = g->power_ticks > 0;
    inv->power_flash = g->power_flash;
    inv->unlock_on = g->unlock_sw != 0 && idle;
}

/* Key 1..8 or a click on the bar: uses the item in that belt pocket. As in
 * the engine, one of the same kind in the backpack is spent first, so the
 * pocket stays filled. Returns 1 if the pocket held something. */
static int belt_use(sf_inv *inv, sf_audio *au, int *php, int pmax_hp, int slot) {
    int n = belt_item(inv, slot);
    if (n < 0) return 0;
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == 0 && inv->bag[i] == inv->bag[n]) { n = i; break; }
    inv_use(inv, au, php, pmax_hp, n);
    return 1;
}

/* ---- The compass and the area's name ----
 * SETCOMPASSES names the area and starts a clock at 0; every scenario does it
 * on entry (and on its stairs). Each 33 ms tick the engine draws animation
 * 501 (compasses.Caf, chart 8, n = 8 frames) at (0, 0) on frame min(clock,
 * n - 1) and the name at (108, 32) in (224, 224, 224) over its shadow; the
 * cells are added to the screen at 400..1000 per mille of their own. Full
 * strength until tick n + 150, then gone over the next 30. Nothing after
 * that, except while the MENU is up: last frame and name at full strength.
 * Its layer is 16 and the windows' 14: drawn over them (guess: higher is later). */
enum { COMPASS_HOLD = 150, COMPASS_FADE = 30 };

static struct {
    int t;          /* the clock, -1 = not shown */
    int menu;       /* the MENU is open */
    char name[128]; /* what SETCOMPASSES named; "" = the map's own area name */
} g_compass = { .t = -1 };

/* SETCOMPASSES: `name` may be NULL (the map's area name). */
static void compass_show(const char *name) {
    snprintf(g_compass.name, sizeof g_compass.name, "%s", name ? name : "");
    g_compass.t = 0;
}

static void compass_tick(const sf_item_bank *ib) {
    int n = ib->has_compass ? caf_len(&ib->compass_caf, 0, 8) : 8;
    if (g_compass.t >= 0 && ++g_compass.t >= n + COMPASS_HOLD + COMPASS_FADE) g_compass.t = -1;
}

static void draw_compass(sf_surface *s, const sf_item_bank *ib, const char *area) {
    static uint32_t keep[13 * 6 * sizeof g_compass.name];
    int n = ib->has_compass ? caf_len(&ib->compass_caf, 0, 8) : 8;
    int t = g_compass.t, frame = t < 0 || t >= n ? n - 1 : t, alpha = 1000;
    if (t < 0 && !g_compass.menu) return;
    if (t >= n + COMPASS_HOLD) alpha = (n - t + COMPASS_HOLD + COMPASS_FADE) * 1000 / COMPASS_FADE;
    if (alpha <= 0) return;
    if (ib->has_compass) {
        const sf_caf_chart *ch = &ib->compass_caf.anims[0].charts[8];
        for (int l = 0; l < ch->nlayers; l++) {
            if (frame >= ch->layers[l].ncells) continue;
            const sf_caf_cell *c = &ch->layers[l].cells[frame];
            int a = c->trans * alpha / 1000; /* the cell's own share of the packet's */
            if (c->status & SF_CELL_ADD) sf_draw_pattern_add(s, &ib->compass, c->object, 0, 0, -1, a, NULL);
            else sf_draw_pattern_alpha(s, &ib->compass, c->object, 0, 0, -1, a);
        }
    }
    const char *txt = g_compass.name[0] ? g_compass.name : area;
    int tw = text_px_width(txt) + 1, x0 = 108, y0 = 31, th = 13; /* letters and marks: y 31..43 */
    if (tw > (int)(sizeof keep / sizeof *keep) / th) tw = (int)(sizeof keep / sizeof *keep) / th;
    if (x0 + tw > s->w) tw = s->w - x0;
    if (tw <= 0 || y0 + th > s->h) return;
    for (int y = 0; y < th; y++)
        memcpy(&keep[y * tw], &s->px[(long)(y0 + y) * s->pitch + x0], (size_t)tw * sizeof *keep);
    draw_text(s, 109, 35, txt, 0xFF000000u); /* +2: the 7 px letters in the engine's 12 px line */
    draw_text(s, 108, 34, txt, 0xFFE0E0E0u);
    if (alpha >= 1000) return;
    for (int y = 0; y < th; y++) /* the text packet carries the same opacity */
        for (int x = 0; x < tw; x++) {
            uint32_t *p = &s->px[(long)(y0 + y) * s->pitch + x0 + x], d = keep[y * tw + x], o = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8)
                o |= ((((*p >> sh) & 255) * (uint32_t)alpha +
                       ((d >> sh) & 255) * (uint32_t)(1000 - alpha)) / 1000) << sh;
            *p = o;
        }
}

static const sf_game *g_hud;

static int handle_belt_click(sf_inv *inv, const sf_surface *s, sf_audio *au, int32_t *gold,
                             int *php, int pmax_hp, int mx, int my, int button, uint64_t now_ms) {
    int slot = hud_belt_at(s, mx, my);
    if (slot < 0) return 0;
    if (button == SDL_BUTTON_RIGHT) {
        if (!inv->held) belt_use(inv, au, php, pmax_hp, slot);
        return 1;
    }
    if (button != SDL_BUTTON_LEFT) return 1;
    if (!inv->held) {
        int n = belt_item(inv, slot);
        if (n >= 0) {
            inv->held = inv->bag[n];
            inv->held_st = inv->bag_st[n];
            inv->held_shop = NULL;
            record_dbl(inv, now_ms, mx, my, DBL_BELT, slot % BELT_W, slot / BELT_W);
            inv_remove(inv, n);
            audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
        }
        return 1;
    }
    if (is_dbl_click(inv, now_ms, mx, my, DBL_BELT) && !inv->held_shop) {
        inv->dbl_ms = 0;
        if (use_consumable(inv, au, php, pmax_hp, inv->held, &inv->held_st))
            inv->held = NULL;
        else
            dbl_restore_cell(inv, 1, inv->dbl_a, inv->dbl_b);
        return 1;
    }
    list_place_or_swap(inv, au, gold, 1, slot % BELT_W, slot / BELT_W);
    return 1;
}

static const sf_item *ui_hovered_item(int sw, int sh, const sf_inv *inv, const sf_ui_layout *ui,
                                      int mx, int my, const sf_econ_state **out_st, int *out_shop) {
    if (out_st) *out_st = NULL;
    if (out_shop) *out_shop = 0;
    if (!inv || inv->held || mx < 0 || my < 0) return NULL;
    if (inv->shop) {
        int r = shop_row_at(inv, ui, mx, my);
        if (r >= 0) {
            if (out_st) *out_st = &inv->shop->st[r];
            if (out_shop) *out_shop = 1;
            return inv->shop->stock[r];
        }
    }
    if (inv->store_open && pt_in(mx, my, STORE_GX, STORE_GY, STORE_W * CELL, STORE_H * CELL)) {
        int list = inv->store_wh ? WH_LIST : STORE_LIST0 + inv->store_tab;
        int n = list_item_at(inv, list, (mx - STORE_GX) / CELL, (my - STORE_GY) / CELL);
        if (n >= 0) { if (out_st) *out_st = &inv->bag_st[n]; return inv->bag[n]; }
    }
    if (inv->open && has_window(inv)) {
        int wx = sw - 320;
        for (int i = 0; i < NEQ_BOX; i++)
            if (inv->eq[EQ_BOX[i].slot] &&
                pt_in(mx, my, wx + EQ_BOX[i].x, EQ_BOX[i].y, EQ_BOX[i].w, EQ_BOX[i].h)) {
                if (out_st) *out_st = &inv->eq_st[EQ_BOX[i].slot];
                return inv->eq[EQ_BOX[i].slot];
            }
        if (mx >= wx + GRID_X && my >= GRID_Y &&
            mx < wx + GRID_X + PACK_W * CELL && my < GRID_Y + PACK_H * CELL) {
            int n = pack_item_at(inv, (mx - wx - GRID_X) / CELL, (my - GRID_Y) / CELL);
            if (n >= 0) { if (out_st) *out_st = &inv->bag_st[n]; return inv->bag[n]; }
        }
    }
    if (inv->special_open && !inv->open && !inv->shop && has_window(inv)) {
        int n = special_item_at(inv, mx, my);
        if (n >= 0) { if (out_st) *out_st = &inv->bag_st[n]; return inv->bag[n]; }
    }
    if (inv->bank && inv->bank->has_hud) {
        for (int i = 0; i < BELT_W * BELT_H; i++) {
            int bx, by;
            hud_belt_slot(i, &bx, &by);
            if (pt_in(mx, my, (sw - 640) / 2 + bx, sh - HUD_H + by, 24, 24)) {
                int n = belt_item(inv, i);
                if (n >= 0) { if (out_st) *out_st = &inv->bag_st[n]; return inv->bag[n]; }
            }
        }
    }
    return NULL;
}

static void render_frame(sf_surface *s, const sf_world *w, const sf_item_bank *ib,
                         const char_assets *pl, const sf_inv *inv,
                         int32_t px, int32_t py, int pdir, int panim, int pframe,
                         uint32_t weapon_layer, int php, int pmax_hp,
                         const sf_wp *path, int path_n, int path_i,
                         int cam_x, int cam_y, int show_objs, int show_judge,
                         float pulse, const sf_audio *au, const sf_ui_layout *ui,
                         const sf_i18n *i18n, const sf_dlg *dlg,
                         int hover_kind, int hover_idx, int mx, int my, const partner_t *pt) {
    for (int i = 0; i < s->w * s->h; i++) s->px[i] = 0xFF000000u;

    sf_actor actors[2 + MAX_NPCS + MAX_ENEMIES + MAX_MISSILES + MAX_SOBJS + MAX_DROPS];
    int nactors = 0;

    int16_t ptint[PLAYER_NLAYERS][3];
    uint32_t pmask = player_layers(inv, panim, weapon_layer, ptint);
    actors[nactors++] = (sf_actor){
        .x = px, .y = py,
        .rect = { -80, -80, 79, 79 },
        .caf = &pl->caf,
        .sprites = &pl->sprites,
        .shadow = pl->has_shadow ? &pl->shadow : NULL,
        .anim = panim, .dir = pdir, .frame = pframe,
        .layer_mask = pmask,
        .is_player = 1,
        .layer_tint = ptint,
        .nlayer_tint = PLAYER_NLAYERS,
    };

    for (int i = 0; i < MAX_NPCS; i++) {
        const npc_t *n = &w->npcs[i];
        if (!n->active) continue;
        const char_assets *ca = &w->npc_cache[n->asset_idx];
        const sf_mct_char *mc = (n->mct_idx >= 0 && n->mct_idx < w->mct.nnpcs &&
                                 w->mct.npcs[n->mct_idx].has_layers)
                                ? &w->mct.npcs[n->mct_idx] : NULL;
        int nanim, nframe;
        npc_pose(n, &ca->caf, &nanim, &nframe);
        actors[nactors++] = (sf_actor){
            .x = n->x, .y = n->y,
            .rect = { -80, -80, 79, 79 },
            .caf = &ca->caf, .sprites = &ca->sprites,
            .shadow = ca->has_shadow ? &ca->shadow : NULL,
            .anim = nanim, .dir = n->dir, .frame = nframe,
            .layer_mask = mc ? mc->layer_mask : 0, .is_player = 0,
            .layer_tint = mc ? mc->layer_tint : NULL,
            .nlayer_tint = mc ? SF_MCT_NLAYERS : 0,
        };
    }

    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &w->enemies[i];
        if (!e->active) continue;
        const char_assets *ca = &w->enemy_cache[e->asset_idx];
        int len = caf_len(&ca->caf, e->anim, e->dir);
        int fr = (int)e->anim_t;
        if (e->state == ST_DEAD) {
            if (fr >= len) fr = len - 1;
        } else {
            fr %= len;
        }
        const sf_mct_char *mc = (e->mct_idx >= 0 && e->mct_idx < w->mct.nenemies &&
                                 w->mct.enemies[e->mct_idx].has_layers)
                                ? &w->mct.enemies[e->mct_idx] : NULL;
        actors[nactors++] = (sf_actor){
            .x = e->x, .y = e->y,
            .rect = { -80, -80, 79, 79 },
            .caf = &ca->caf, .sprites = &ca->sprites,
            .shadow = ca->has_shadow ? &ca->shadow : NULL,
            .anim = e->anim, .dir = e->dir, .frame = fr,
            .layer_mask = mc ? mc->layer_mask : 0, .is_player = 0,
            .layer_tint = mc ? mc->layer_tint : NULL,
            .nlayer_tint = mc ? SF_MCT_NLAYERS : 0,
        };
    }

    if (pt && pt->active && pt->ca.caf.nanims > 0) {
        int len = caf_len(&pt->ca.caf, pt->anim, pt->dir);
        actors[nactors++] = (sf_actor){
            .x = pt->x, .y = pt->y,
            .rect = { -60, -60, 59, 59 },
            .caf = &pt->ca.caf, .sprites = &pt->ca.sprites,
            .shadow = pt->ca.has_shadow ? &pt->ca.shadow : NULL,
            .anim = pt->anim, .dir = pt->dir, .frame = len > 0 ? ((int)pt->anim_t) % len : 0,
            .layer_mask = 0, .is_player = 0, .tint = pt->look.tint,
        };
    }

    for (int i = 0; i < MAX_MISSILES; i++) {
        const missile_t *b = &w->missiles[i];
        if (!missile_live(b) || b->asset < 0 || b->asset >= w->n_opt_cache) continue;
        const char_assets *ca = &w->opt_cache[b->asset];
        if (ca->caf.nanims < 1) continue;
        /* Bolts have a chart per facing; stones and balls one shared chart. */
        int mdir = b->kind == MS_SHOT ? b->m.dir : b->chart;
        int dir = ca->caf.anims[0].charts[mdir].frames > 0 ? mdir : 8;
        int len = caf_len(&ca->caf, 0, dir);
        actors[nactors++] = (sf_actor){
            .x = b->kind == MS_SHOT ? sf_missile_x(&b->m) : b->x,
            .y = b->kind == MS_SHOT ? sf_missile_y(&b->m) : b->y,
            .rect = { -SF_MISSILE_HALF, -SF_MISSILE_HALF, SF_MISSILE_HALF, SF_MISSILE_HALF },
            .caf = &ca->caf, .sprites = &ca->sprites,
            .shadow = ca->has_shadow ? &ca->shadow : NULL,
            .anim = 0, .dir = dir, .frame = len > 0 ? ((int)b->anim_t) % len : 0,
            .layer_mask = 0, .is_player = 0,
        };
    }

    for (int i = 0; i < MAX_SOBJS; i++) {
        const sobj_t *so = &w->sobjs[i];
        if (!so->active || !so->shown || so->trans < 500) continue;
        const char_assets *ca = &w->obj_cache[so->asset_idx];
        int fr = so->anim_or_pat;
        int anim = 0;
        if (so->is_anim) {
            anim = so->anim_or_pat;
            int len = caf_len(&ca->caf, anim, 0);
            fr = ((int)so->anim_t) % len;
        }
        actors[nactors++] = (sf_actor){
            .x = so->x, .y = so->y,
            .rect = { so->rect[0], so->rect[1], so->rect[2], so->rect[3] },
            .caf = so->is_anim ? &ca->caf : NULL,
            .sprites = &ca->sprites,
            .shadow = ca->has_shadow ? &ca->shadow : NULL,
            .anim = anim, .dir = 0, .frame = fr,
            .layer_mask = 0, .is_player = 0, .floor = so->floor,
        };
    }

    for (int i = 0; i < MAX_DROPS; i++) {
        const drop_t *d = &w->drops[i];
        if (!d->active || !d->item || d->model_idx < 0 || !ib) continue;
        const char_assets *ca = &ib->models[d->model_idx];
        if (!ca->loaded) continue;
        int anim = d->item->ground_pat;
        int dir = 0, fr = 0;
        if (d->is_anim) {
            if (anim < 0 || anim >= ca->caf.nanims) continue;
            dir = ca->caf.anims[anim].charts[0].frames > 0 ? 0 : 8;
            int len = caf_len(&ca->caf, anim, dir);
            fr = ((int)d->anim_t) % len;
        } else {
            if (anim < 0 || anim >= ca->sprites.npatterns) continue;
            fr = anim;
            anim = 0;
        }
        actors[nactors++] = (sf_actor){
            .x = d->x, .y = d->y,
            .rect = { -20, -20, 19, 19 },
            .caf = d->is_anim ? &ca->caf : NULL,
            .sprites = &ca->sprites,
            .shadow = ca->has_shadow ? &ca->shadow : NULL,
            .anim = anim, .dir = dir, .frame = fr,
            .layer_mask = 0, .is_player = 0,
        };
    }

    if (show_objs) {
        sf_draw_scene(s, &w->map, actors, nactors, cam_x, cam_y);
    } else {
        sf_draw_ground(s, &w->map, cam_x, cam_y);
        for (int i = 0; i < nactors; i++) {
            const sf_actor *a = &actors[i];
            int ax, ay;
            sf_obl_world_to_pixel(a->x, a->y, &ax, &ay);
            if (a->caf) {
                sf_draw_caf_frame_layers(s, a->caf, a->sprites, a->shadow, a->anim, a->dir,
                                         a->frame, ax - cam_x, ay - cam_y, a->layer_mask, -1,
                                         a->tint, a->layer_tint, a->nlayer_tint);
            } else {
                if (a->shadow) sf_draw_pattern(s, a->shadow, a->frame, ax - cam_x, ay - cam_y, 0);
                sf_draw_pattern_tinted(s, a->sprites, a->frame, ax - cam_x, ay - cam_y,
                                       -1, 1000, a->tint);
            }
        }
    }

    if (g_opt.darkness && ib->has_dark) draw_darkness(s, &ib->dark, w, px, py, cam_x, cam_y);

    /* Engine animations 500 and 502, played on the player's spot (chart 8). */
    for (int k = 0; k < 2; k++) {
        const char_assets *fx = k ? &ib->unlock : &ib->powerup;
        if (!fx->loaded || !(k ? inv->unlock_on : inv->power_on) || fx->caf.nanims < 1) continue;
        int ax, ay;
        sf_obl_world_to_pixel(px, py, &ax, &ay);
        sf_draw_caf_frame(s, &fx->caf, &fx->sprites, NULL, 0, 8, inv->tick % caf_len(&fx->caf, 0, 8),
                          ax - cam_x, ay - cam_y);
    }

    if (show_judge) {
        draw_nav_overlay(s, &w->map, &w->nav, cam_x, cam_y);
        for (int i = path_i; i < path_n; i++) {
            int wx, wy;
            sf_obl_world_to_pixel(path[i].x, path[i].y, &wx, &wy);
            fill_rect(s, wx - cam_x - 2, wy - cam_y - 2, 5, 5, 0xFF40FF60u);
        }
    }

    /* Portal markers at the centre of each warp zone. */
    {
        int prad = 6 + (int)(2.0f * (0.5f + 0.5f * sinf(pulse * 5.0f)));
        for (int i = 0; i < w->nportals; i++) {
            const portal_t *po = &w->portals[i];
            int ox, oy;
            sf_obl_world_to_pixel(po->x + (po->rect[0] + po->rect[2]) / 2,
                                  po->y + (po->rect[1] + po->rect[3]) / 2, &ox, &oy);
            draw_diamond(s, ox - cam_x, oy - cam_y, prad, 0xFF50E0FFu);
        }
    }

    /* Ground drop markers for visibility. */
    {
        int drad = 3 + (int)(1.5f * (0.5f + 0.5f * sinf(pulse * 6.0f)));
        for (int i = 0; i < MAX_DROPS; i++) {
            const drop_t *d = &w->drops[i];
            if (!d->active || !d->item) continue;
            int dx, dy;
            sf_obl_world_to_pixel(d->x, d->y, &dx, &dy);
            draw_diamond(s, dx - cam_x, dy - cam_y + 2, drad, item_cat_color(d->item));
        }
    }

    if (path_i < path_n) {
        int gx, gy;
        sf_obl_world_to_pixel(path[path_n - 1].x, path[path_n - 1].y, &gx, &gy);
        int rad = 4 + (int)(2.0f * (0.5f + 0.5f * sinf(pulse * 8.0f)));
        draw_diamond(s, gx - cam_x, gy - cam_y, rad, 0xFF80FF80u);
    }

    /* Enemy HP bars above damaged enemies. */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &w->enemies[i];
        if (!e->active || e->state == ST_DEAD || e->hp >= e->max_hp) continue;
        int ex, ey;
        sf_obl_world_to_pixel(e->x, e->y, &ex, &ey);
        int bx = ex - cam_x - 12, by = ey - cam_y - 44;
        int bw = 24 * e->hp / e->max_hp;
        fill_rect(s, bx - 1, by - 1, 26, 5, 0xFF101010u);
        fill_rect(s, bx, by, bw, 3, 0xFFE03030u);
    }

    /* Script labels (MESSAGEBOX). Opacity is approximated by dimming the text. */
    for (int i = 0; i < w->nlabels; i++) {
        const label_t *l = &w->labels[i];
        int lx, ly;
        sf_obl_world_to_pixel(l->x, l->y, &lx, &ly);
        uint32_t r = ((l->rgb >> 16) & 255) * (uint32_t)l->alpha / 1000;
        uint32_t gr = ((l->rgb >> 8) & 255) * (uint32_t)l->alpha / 1000;
        uint32_t b = (l->rgb & 255) * (uint32_t)l->alpha / 1000;
        int tw = text_px_width(l->text);
        int tx = lx - cam_x + l->ox - tw / 2, ty = ly - cam_y + l->oy;
        draw_text(s, tx + 1, ty + 1, l->text, 0xFF000000u);
        draw_text(s, tx, ty, l->text, 0xFF000000u | (r << 16) | (gr << 8) | b);
    }

    /* Player HP bar + Area name positioned via sf_ui_layout. */
    sf_ui_rect hpr = sf_ui_resolve(ui, "hp_bar", s->w, s->h, 124, 12);
    if (!ib->has_hud) fill_rect(s, hpr.x, hpr.y, hpr.w, hpr.h, 0xFF181414u);
    if (!ib->has_hud && hpr.w > 4 && hpr.h > 4)
        fill_rect(s, hpr.x + 2, hpr.y + 2, (hpr.w - 4) * php / pmax_hp, hpr.h - 4, 0xFFD82828u);

    const char *aname = localized_area(w, i18n);
    int aw = 8 + text_px_width(aname);
    sf_ui_rect ar = sf_ui_resolve(ui, "area_banner", s->w, s->h, aw, 11);
    if (ar.w < aw) ar.w = aw;
    if (!g_game_ui) { /* the game's own goes with its compass, over the windows */
        fill_rect(s, ar.x, ar.y, ar.w, ar.h, 0xB010141Cu);
        draw_text(s, ar.x + 4, ar.y + 2, aname, 0xFFE4E8F0u);
    }

    /* Hover tooltip for enemy / NPC / named scenario object / ground drop. */
    if (hover_kind != 0) {
        int32_t hx = 0, hy = 0;
        const char *raw_name = "";
        const char *prefix = "obj";
        char subline[48] = "";
        uint32_t border = 0xFF60D8F0u;
        int ehp = 0, emax = 0, y_lift = 60;
        if (hover_kind == 1 && hover_idx >= 0 && hover_idx < MAX_ENEMIES) {
            const enemy_t *e = &w->enemies[hover_idx];
            hx = e->x; hy = e->y; raw_name = e->name; prefix = "enemy";
            border = 0xFFE05050u; ehp = e->hp; emax = e->max_hp;
        } else if (hover_kind == 2 && hover_idx >= 0 && hover_idx < MAX_NPCS) {
            const npc_t *n = &w->npcs[hover_idx];
            hx = n->x; hy = n->y; raw_name = n->name; prefix = "npc";
            border = 0xFFF0D060u;
        } else if (hover_kind == 3 && hover_idx >= 0 && hover_idx < MAX_SOBJS) {
            const sobj_t *so = &w->sobjs[hover_idx];
            hx = so->x; hy = so->y; raw_name = so->name; prefix = "obj";
            border = 0xFF60D8F0u;
        } else if (hover_kind == 4 && hover_idx >= 0 && hover_idx < MAX_DROPS) {
            const drop_t *d = &w->drops[hover_idx];
            hx = d->x; hy = d->y;
            raw_name = (d->item && d->item->name) ? d->item->name : "";
            prefix = "item";
            border = item_cat_color(d->item);
            format_item_stat(d->item, subline, sizeof subline, i18n);
            if (d->amount > 0)
                snprintf(subline, sizeof subline, "%d %s", (int)d->amount,
                         sf_tr(i18n, "ui.gold", "G"));
            y_lift = 24;
        }
        if (g_game_ui && hover_kind == 1 && raw_name[0]) { /* enemy name tag */
            char key[96];
            int sx, sy;
            snprintf(key, sizeof key, "%s.%s", prefix, raw_name);
            const char *disp = sf_tr(i18n, key, raw_name);
            sf_obl_world_to_pixel(hx, hy, &sx, &sy);
            int tw = text_px_width(disp) + 24, tx = sx - cam_x - tw / 2, ty = sy - cam_y - 82;
            fill_rect(s, tx, ty, tw, 16, 0xFF000000u);
            fill_rect(s, tx + 1, ty + 1, tw - 2, 14, 0xFF701018u);
            fill_rect(s, tx + 6, ty + 5, 6, 6, 0xFFF04040u);
            fill_rect(s, tx + 5, ty + 6, 8, 4, 0xFFF04040u);
            draw_text(s, tx + 18, ty + 5, disp, 0xFFFFFFFFu);
            raw_name = "";
        }
        if (raw_name[0]) {
            char key[96];
            snprintf(key, sizeof key, "%s.%s", prefix, raw_name);
            const char *disp = sf_tr(i18n, key, raw_name);
            int w1 = text_px_width(disp);
            int w2 = subline[0] ? text_px_width(subline) : 0;
            int tw = (w1 > w2 ? w1 : w2) + 8;
            if (emax > 0 && tw < 52) tw = 52;
            int th = (emax > 0 || subline[0]) ? 20 : 13;
            int sx, sy;
            sf_obl_world_to_pixel(hx, hy, &sx, &sy);
            int bx = sx - cam_x - tw / 2;
            int by = sy - cam_y - y_lift - th;
            if (bx < 4) bx = 4;
            if (bx + tw > s->w - 4) bx = s->w - 4 - tw;
            if (by < 4) by = 4;
            fill_rect(s, bx, by, tw, th, 0xD8141820u);
            stroke_rect(s, bx, by, tw, th, border);
            draw_text(s, bx + (tw - w1) / 2, by + 3, disp, 0xFFF4F6FAu);
            if (subline[0])
                draw_text(s, bx + (tw - w2) / 2, by + 11, subline, 0xFF98D8FFu);
            if (emax > 0) {
                int bw = tw - 8;
                fill_rect(s, bx + 4, by + 13, bw, 3, 0xFF101010u);
                fill_rect(s, bx + 4, by + 13, bw * ehp / emax, 3, 0xFFE03030u);
            }
        }
    }

    if (ib->has_hud) {
        draw_hud(s, ib, inv, php, pmax_hp);
        magic_bar_walk(s, inv, -1, -1);
        if (inv->sheet_open && !inv->shop && ib->has_status && inv->eff)
            draw_sheet(s, inv, php, pmax_hp);
        else if (inv->magic_open && !inv->shop && ib->has_status && inv->eff && inv->ps)
            draw_magic(s, inv, i18n, mx, my);
    }
    /* DRAWQUESTNAME: the mission's name, right-aligned over the bar's buttons
     * (the engine's y 368 and its 24 pixel margin). */
    if (g_hud && g_hud->quest_flash > 0 && ib->has_tbd) {
        const sf_tbd_table *qt = sf_tbd_find(&ib->tbd, 41);
        const char *raw = qt ? sf_tbd_get_str(qt, g_hud->quest_shown, 0) : NULL;
        if (raw) {
            char key[32], name[96], line[100];
            snprintf(key, sizeof key, "quest.%d", (int)g_hud->quest_shown);
            const char *tr = sf_tr(i18n, key, raw);
            if (tr == raw) scs_text_to_ascii(name, sizeof name, raw);
            else snprintf(name, sizeof name, "%s", tr);
            snprintf(line, sizeof line, "\"%s\"", name);
            int qx = s->w - 28 - text_px_width(line), qy = s->h - 112;
            draw_text(s, qx + 1, qy + 1, line, 0xFF000000u);
            draw_text(s, qx, qy, line, 0xFFE0E0E0u);
        }
    }
    draw_inv_ui(s, inv, ui, i18n, mx, my);
    if (inv->special_open && !inv->open && !inv->shop && has_window(inv)) draw_special(s, inv, mx, my);
    draw_store_ui(s, inv, mx, my);
    draw_shop_ui(s, inv, ui, i18n, mx, my);
    draw_volume_ui(s, au, ui, i18n);
    if (inv->magic_drag >= 0 && inv->magic_open) magic_icon(s, ib, inv->magic_drag + 2, mx - 3, my - 3, 1000);
    if (!au->vol_open && !dlg->open) {
        if (inv->held) {
            int hw = item_w(inv->held) * CELL, hh = item_h(inv->held) * CELL;
            draw_icon_ex(s, ib, inv->held, &inv->held_st, mx - hw / 2, my - hh / 2, hw, hh,
                         1000, inv->tick);
        } else {
            const sf_econ_state *hst = NULL;
            int hshop = 0;
            const sf_item *hit = ui_hovered_item(s->w, s->h, inv, ui, mx, my, &hst, &hshop);
            if (hit && inv->tip_rest >= (hshop ? 2 : 3))
                draw_item_tooltip(s, inv, i18n, hit, hst, hshop, mx, my);
        }
    }
    g_cam_x = cam_x;
    g_cam_y = cam_y;
    draw_dialogue_ui(s, dlg, ui, i18n, mx, my);
}

/* ---- the game's Mission List (Q), Help (H) and Producers (ScrollLock) ----
 * The two windows are Status.njp 10, the whole 640x412 above the bar; text is
 * the engine's: black at +1,+1 under the colour. Positions are the engine's
 * own, in its 640 wide screen. */
enum {
    MIS_PER_PAGE = 24, MIS_PER_COL = 12, MIS_COL_W = 294, MIS_ROW_H = 27, MIS_X = 52, MIS_Y = 48,
    MIS_ROW_W = 294, WIN_BOTTOM = 412, HELP_PAGES = 2,
    STAFF_MAX = 40, STAFF_LEN = 64, STAFF_HOLD = 800, STAFF_FADE = 30, STAFF_END = 1400,
};

static struct {
    int missions, mis_page, mis_sel; /* mis_sel: the mission whose text is up, -1 = the list */
    int help, help_page, tick;
    float acc;                       /* time owed to the 33 ms tick */
    int staff_t;                     /* the credits' clock, -1 = not rolling */
    int staff_loaded, staff_n;
    char staff[STAFF_MAX][STAFF_LEN]; /* style digit + text; "" = a gap */
} g_win = { .mis_sel = -1, .staff_t = -1 };

static void win_text(sf_surface *s, int x, int y, const char *txt, uint32_t col) {
    draw_text(s, x + 1, y + 3, txt, 0xFF000000u); /* +2: the 7 px letters in the engine's 12 px line */
    draw_text(s, x, y + 2, txt, col);
}

/* A game string: its translation when the language file has `key`. */
static void win_game_text(sf_surface *s, const sf_i18n *i18n, const char *key, int x, int y,
                          const char *raw, const char *fmt, uint32_t col) {
    char plain[160], out[176];
    const char *tr = sf_tr(i18n, key, raw);
    if (tr == raw) scs_text_to_ascii(plain, sizeof plain, raw);
    else snprintf(plain, sizeof plain, "%s", tr);
    snprintf(out, sizeof out, fmt, plain);
    win_text(s, x, y, out, col);
}

static void blend_rect(sf_surface *s, int x, int y, int w, int h, uint32_t col, int alpha) {
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < s->h; yy++)
        for (int xx = x < 0 ? 0 : x; xx < x + w && xx < s->w; xx++) {
            uint32_t *p = &s->px[(long)yy * s->pitch + xx], d = *p, o = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8)
                o |= ((((col >> sh) & 255) * (uint32_t)alpha +
                       ((d >> sh) & 255) * (uint32_t)(1000 - alpha)) / 1000) << sh;
            *p = o;
        }
}

/* Closes every window, as the engine does before it opens one of these. */
static void win_close_others(sf_game *g) {
    g->inv->open = g->inv->sheet_open = g->inv->store_open = 0;
    g->map_open = 0;
    if (g->au) g->au->vol_open = g->au->vol_drag = 0;
    g_win.missions = g_win.help = 0;
}

static int win_blocked(const sf_game *g) {
    return g->dlg->open || g->inv->shop || g->vis_len >= 0 || g->card_on;
}

/* Q and the menu's "Mission List": opens the list, or closes it. */
static void missions_open(sf_game *g) {
    int was = g_win.missions;
    if (win_blocked(g)) return;
    win_close_others(g);
    g_win.missions = !was;
    g_win.mis_sel = -1;
}

/* H and the menu's "HELP": the same for the help. */
static void help_open(sf_game *g) {
    int was = g_win.help;
    if (win_blocked(g)) return;
    win_close_others(g);
    g_win.help = !was;
    g_win.help_page = 0;
}

/* Anything else that opened since takes their place. */
static void win_yield(const sf_game *g, int dead) {
    if (!g_win.missions && !g_win.help) return;
    if (win_blocked(g) || dead || g->inv->open || g->inv->sheet_open || g->inv->store_open ||
        g->map_open || (g->au && g->au->vol_open))
        g_win.missions = g_win.help = 0;
}

static const sf_tbd_table *mission_table(const sf_game *g, int no) {
    return g->items->has_tbd ? sf_tbd_find(&g->items->tbd, no) : NULL;
}

/* Row n of Table.Tbd 41 names QUESTn; 1 = taken, 2 = done, 0 = not listed. */
static int mission_state(const sf_game *g, int n) {
    int v = n >= 0 && n < SF_SCR_NQUEST ? g->globals.quest[n] : 0;
    return v == 1 || v == 2 ? v : 0;
}

/* The list: 24 to a page in two columns, the page picked by the I and II
 * buttons (Status.njp 110..113). A click on a mission puts its text
 * (Table.Tbd 700 + n, a line per row) on the panel, Status.njp 58 over 59. */
static void draw_missions(sf_surface *s, const sf_game *g) {
    const sf_item_bank *ib = g->items;
    const sf_tbd_table *t = mission_table(g, 41);
    int ox = (s->w - 640) / 2;
    if (!ib->has_status || ib->status.npatterns <= 113) return;
    sf_draw_pattern(s, &ib->status, 10, ox, 0, -1);
    sf_draw_pattern(s, &ib->status, g_win.mis_page == 0 ? 112 : 110, ox, 0, -1);
    sf_draw_pattern(s, &ib->status, g_win.mis_page == 1 ? 113 : 111, ox, 0, -1);
    if (!t) return;
    for (int n = g_win.mis_page * MIS_PER_PAGE; n < t->rows && n < (g_win.mis_page + 1) * MIS_PER_PAGE; n++) {
        int st = mission_state(g, n), k = n % MIS_PER_PAGE;
        const char *name = sf_tbd_get_str(t, n, 0);
        if (!st) continue;
        int x = ox + MIS_X + (k / MIS_PER_COL) * MIS_COL_W, y = MIS_Y + (k % MIS_PER_COL) * MIS_ROW_H;
        char key[32];
        sf_draw_pattern(s, &ib->status, st == 1 ? 25 : 26, x, y, -1);
        snprintf(key, sizeof key, "quest.%d", n);
        if (name) win_game_text(s, g->i18n, key, x + 27, y + 6, name, "%s", st == 1 ? 0xFFE0E0E0u : 0xFF808080u);
    }
    int sel = g_win.mis_sel;
    const sf_tbd_table *text = sel >= 0 ? mission_table(g, 700 + sel) : NULL;
    if (sel < 0) return;
    static const int16_t cool[3] = { 800, 1000, 1200 };
    char key[32];
    sf_draw_pattern_tinted(s, &ib->status, 59, ox, 0, -1, 1000, cool);
    sf_draw_pattern(s, &ib->status, 58, ox, 0, -1);
    if (!text) return;
    snprintf(key, sizeof key, "quest.%d", sel);
    if (sf_tbd_get_str(t, sel, 0))
        win_game_text(s, g->i18n, key, ox + 190, 96, sf_tbd_get_str(t, sel, 0), "[%s]", 0xFFE0C000u);
    for (int i = 0; i < text->rows; i++) {
        const char *line = sf_tbd_get_str(text, i, 0);
        snprintf(key, sizeof key, "quest.%d.%d", sel, i);
        if (line) win_game_text(s, g->i18n, key, ox + 190, 120 + 16 * i, line, "%s", 0xFFE0E0E0u);
    }
}

/* The help. Page 0 is laid out as the engine's only page (the mouse over
 * the keyboard, the player and the companion on Status.njp 66); the words
 * are OpenSF's, for the keys it has. Page 1 is OpenSF's own keys. */
typedef struct { const char *lbl, *key, *def; } help_row;

static void help_rows(sf_surface *s, const sf_i18n *i18n, const help_row *r, int n,
                      int x, int y, int desc_x, int pitch, int tr_lbl) {
    for (int i = 0; i < n; i++) {
        char key[40];
        snprintf(key, sizeof key, "%s.k", r[i].key);
        win_text(s, x, y + i * pitch, tr_lbl ? sf_tr(i18n, key, r[i].lbl) : r[i].lbl, 0xFF8BA9C9u);
        win_text(s, desc_x, y + i * pitch, sf_tr(i18n, r[i].key, r[i].def), 0xFFC0C0C0u);
    }
}

static void draw_help(sf_surface *s, const sf_game *g, const char_assets *pl, uint32_t weapon_layer) {
    static const help_row MOUSE[] = { /* what is done, then how */
        { "Walk, talk, pick up", "help.m_walk", "L-click" },
        { "Keep walking", "help.m_hold", "Hold L-button" },
        { "Attack", "help.m_attack", "L-click on Enemy" },
        { "Attack in place", "help.m_stand", "SHIFT+L-click" },
        { "Magic, or attack", "help.m_magic", "R-click" },
        { "Use a belt item", "help.m_belt", "L-click on Belt" },
        { "Close this window", "help.m_close", "R-click" },
    };
    static const help_row KEYS_L[] = {
        { "[F1]-[F8]", "help.k_spell", "Magic for R-clicking" },
        { "[F9]", "help.k_attack", "Attack with R-clicking" },
        { "[N]", "help.k_map", "Open the Map Window" },
        { "[B]", "help.k_mine", "Lay a Land Mine" },
        { "[CTRL]", "help.k_run", "Run" },
        { "[SHIFT]", "help.k_stand", "Attack without Moving" },
        { "[SPACE]", "help.k_partner", "Companion Active/Inactive" },
        { "[H]", "help.k_help", "Open Help Window" },
    };
    static const help_row KEYS_R[] = {
        { "[S]", "help.k_status", "Open Status Window" },
        { "[I]", "help.k_item", "Open Item Window" },
        { "[Q]", "help.k_mission", "Open Mission List Window" },
        { "[R]", "help.k_walk", "Switch Walk/Run" },
        { "[ScrollLock]", "help.k_staff", "Producers" },
        { "[ESC]", "help.k_menu", "Open the Settings Menu" },
    };
    static const help_row EXTRA_L[] = {
        { "[Arrows]", "help.x_arrows", "Walk, or scroll the Map" },
        { "[ENTER]", "help.x_enter", "Centre the Map on you" },
        { "[F12]", "help.x_save", "Save" },
        { "[V]", "help.x_vol", "Open the Volume Menu" },
        { "[F10]", "help.x_mute", "Sound On/Off" },
        { "[-] [+]","help.x_bgm", "Music Volume" },
        { "[F11]", "help.x_track", "Next Music" },
    };
    static const help_row EXTRA_R[] = {
        { "[PgUp][PgDn]", "help.x_scen", "Previous/Next Scenario" },
        { "[Home]", "help.x_weapon", "Weapon Layer (debug)" },
        { "[J]", "help.x_nav", "Walkable Ground (debug)" },
        { "[O]", "help.x_objs", "Map Objects On/Off" },
        { "[Left][Right]", "help.x_page", "Mission List: page" },
        { "[Up][Down]", "help.x_pick", "Dialogue: choose" },
    };
    const sf_item_bank *ib = g->items;
    const sf_i18n *i18n = g->i18n;
    int ox = (s->w - 640) / 2;
    if (!ib->has_status || ib->status.npatterns <= 66) return;
    sf_draw_pattern(s, &ib->status, 10, ox, 0, -1);
    const char *hint = sf_tr(i18n, "help.hint", "Click or any key: other page - ESC: close"); /* OpenSF's */
    win_text(s, ox + 320 - text_px_width(hint) / 2, 362, hint, 0xFF808080u);
    if (g_win.help_page == 1) {
        win_text(s, ox + 42, 48, sf_tr(i18n, "help.t_extra", "OPENSF  \" EXTRA KEYS \""), 0xFFE0E040u);
        help_rows(s, i18n, EXTRA_L, (int)(sizeof EXTRA_L / sizeof *EXTRA_L), ox + 58, 72, ox + 142, 14, 0);
        help_rows(s, i18n, EXTRA_R, (int)(sizeof EXTRA_R / sizeof *EXTRA_R), ox + 322, 72, ox + 406, 14, 0);
        return;
    }
    win_text(s, ox + 42, 48, sf_tr(i18n, "help.t_mouse", "SHADOW FLARE  \" MOUSE ACTION HELP \""), 0xFFE0E040u);
    sf_draw_pattern(s, &ib->status, 66, ox + 64, 70, -1);
    blend_rect(s, ox + 63, 69, 232, 1, 0xFFFFFFFFu, 500); /* a pale frame (guess: the engine's */
    blend_rect(s, ox + 63, 198, 232, 1, 0xFFFFFFFFu, 500); /* packet is a box at half strength) */
    blend_rect(s, ox + 63, 70, 1, 128, 0xFFFFFFFFu, 500);
    blend_rect(s, ox + 294, 70, 1, 128, 0xFFFFFFFFu, 500);
    if (pl && pl->loaded) { /* standing, facing 7, as the engine shows them */
        int16_t ptint[PLAYER_NLAYERS][3];
        uint32_t pmask = player_layers(g->inv, P_ANIM_IDLE, weapon_layer, ptint);
        sf_draw_caf_frame_layers(s, &pl->caf, &pl->sprites, pl->has_shadow ? &pl->shadow : NULL,
                                 P_ANIM_IDLE, 7, g_win.tick % caf_len(&pl->caf, P_ANIM_IDLE, 7),
                                 ox + 152, 148, pmask, -1, NULL, ptint, PLAYER_NLAYERS);
    }
    const partner_t *pt = &g->partner;
    if (pt->active && pt->ca.caf.nanims > 0)
        sf_draw_caf_frame_tinted(s, &pt->ca.caf, &pt->ca.sprites, pt->ca.has_shadow ? &pt->ca.shadow : NULL,
                                 0, 7, g_win.tick % caf_len(&pt->ca.caf, 0, 7), ox + 212, 158, 0, -1,
                                 pt->look.tint);
    help_rows(s, i18n, MOUSE, (int)(sizeof MOUSE / sizeof *MOUSE), ox + 310, 68, ox + 460, 20, 1);
    win_text(s, ox + 42, 211, sf_tr(i18n, "help.t_keys", "SHADOW FLARE  \" KEYBOARD HELP \""), 0xFFE0E040u);
    help_rows(s, i18n, KEYS_L, (int)(sizeof KEYS_L / sizeof *KEYS_L), ox + 58, 232, ox + 124, 14, 0);
    help_rows(s, i18n, KEYS_R, (int)(sizeof KEYS_R / sizeof *KEYS_R), ox + 322, 232, ox + 406, 14, 0);
}

static void draw_windows(sf_surface *s, const sf_game *g, const char_assets *pl, uint32_t weapon_layer) {
    if (g_win.missions) draw_missions(s, g);
    if (g_win.help) draw_help(s, g, pl, weapon_layer);
}

/* A click with one of the two open. Returns 1 when the window took it: the
 * bar below stays live. Right button: closes (the engine's routines that
 * close on a click above the bar; which button is a guess). */
static int win_click(sf_game *g, int mx, int my, int left) {
    int x = mx - (SCREEN_W - 640) / 2;
    if ((!g_win.missions && !g_win.help) || my >= WIN_BOTTOM) return 0;
    if (!left) {
        g_win.missions = g_win.help = 0;
        return 1;
    }
    if (g_win.help) {
        g_win.help_page = (g_win.help_page + 1) % HELP_PAGES;
        return 1;
    }
    if (g_win.mis_sel >= 0) { /* any click puts the text away */
        g_win.mis_sel = -1;
        return 1;
    }
    const sf_tbd_table *t = mission_table(g, 41);
    int page = my > 9 && my < 33 ? (x > 275 && x < 296 ? 0 : x > 343 && x < 364 ? 1 : -1) : -1;
    if (page >= 0) {
        g_win.mis_page = page;
        if (g->au) audio_play_sfx(g->au, 0x3a, 0.6f);
        return 1;
    }
    for (int k = 0; t && k < MIS_PER_PAGE; k++) {
        int n = g_win.mis_page * MIS_PER_PAGE + k;
        int rx = MIS_X + (k / MIS_PER_COL) * MIS_COL_W, ry = MIS_Y + (k % MIS_PER_COL) * MIS_ROW_H;
        if (n < t->rows && mission_state(g, n) && x >= rx && x < rx + MIS_ROW_W &&
            my >= ry && my < ry + MIS_ROW_H)
            g_win.mis_sel = n;
    }
    return 1;
}

/* A key with one of the two open: they take them all. */
static void win_key(sf_game *g, SDL_Keycode key) {
    if (key == SDLK_LSHIFT || key == SDLK_RSHIFT || key == SDLK_LCTRL || key == SDLK_RCTRL ||
        key == SDLK_LALT || key == SDLK_RALT || key == SDLK_LGUI || key == SDLK_RGUI)
        return;
    if (g_win.help) {
        if (key == SDLK_ESCAPE || key == SDLK_H) g_win.help = 0;
        else if (key == SDLK_Q) missions_open(g);
        else g_win.help_page = (g_win.help_page + 1) % HELP_PAGES;
        return;
    }
    if (key == SDLK_H) help_open(g);
    else if (key == SDLK_Q) g_win.missions = 0;
    else if (g_win.mis_sel >= 0) g_win.mis_sel = -1;
    else if (key == SDLK_ESCAPE) g_win.missions = 0;
    else if (key == SDLK_LEFT || key == SDLK_PAGEUP) g_win.mis_page = 0;
    else if (key == SDLK_RIGHT || key == SDLK_PAGEDOWN) g_win.mis_page = 1;
    else if (key == SDLK_TAB) g_win.mis_page ^= 1;
}

/* The credits are a table of strings in the game's ShadowFlare.exe, each led
 * by a style digit; the routine that rolls them lists them in its own order
 * (ORDER: 0 = the title line, n = the n-th string before it in the file, 22
 * = the one after it, -1 = a gap). Anything unexpected and nothing is shown. */
static int staff_line_ok(const unsigned char *p, long n) {
    if (n < 2 || n >= STAFF_LEN || p[0] < '0' || p[0] > '3') return 0;
    for (long i = 0; i < n; i++)
        if (p[i] < 0x20 || p[i] > 0x7e) return 0;
    return 1;
}

static void staff_load(const char *gamedir) {
    static const char ANCHOR[] = "SHADOW FLARE STAFF";
    static const signed char ORDER[] = {
        0, 1, 2, -1, 3, 22, -1, 4, 5, -1, 6, 7, -1, 8, 22, -1, 9, 10, -1, 11, 12, -1,
        13, 14, 15, 16, -1, 17, 18, 19, 20, -1, 21,
    };
    enum { BACK = 21, NSTR = BACK + 2, ALEN = (int)sizeof ANCHOR - 1 };
    char path[2048];
    long at[NSTR], len[NSTR], size = 0, hit = -1;
    unsigned char *buf = NULL;
    g_win.staff_loaded = 1;
    g_win.staff_n = 0;
    if (!gamedir || !sf_path_ci(path, sizeof path, gamedir, "ShadowFlare.exe")) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
    if (size > 4096 && size < (16L << 20) && fseek(f, 0, SEEK_SET) == 0 && (buf = malloc((size_t)size + 1))) {
        if (fread(buf, 1, (size_t)size, f) != (size_t)size) { free(buf); buf = NULL; }
    }
    fclose(f);
    if (!buf) return;
    buf[size] = 0;
    for (long i = 1; i + ALEN < size && hit < 0; i++)
        if (buf[i] == (unsigned char)ANCHOR[0] && !memcmp(buf + i, ANCHOR, ALEN)) hit = i;
    int ok = hit > 0;
    if (ok) { /* the title: back to its style digit, on to its end */
        long a = hit, e = hit;
        while (a > 0 && buf[a - 1] && hit - a < STAFF_LEN) a--;
        while (e < size && buf[e]) e++;
        at[0] = a;
        len[0] = e - a;
        ok = staff_line_ok(buf + a, e - a);
        long q = e; /* the one string after it, past the padding */
        while (q < size && !buf[q] && q - e <= 4) q++;
        long qe = q;
        while (qe < size && buf[qe] && qe - q < STAFF_LEN) qe++;
        at[NSTR - 1] = q;
        len[NSTR - 1] = qe - q;
        ok = ok && q > e && q - e <= 4 && staff_line_ok(buf + q, qe - q);
    }
    for (int k = 1; ok && k <= BACK; k++) { /* and the ones before it */
        long p = at[k - 1], e = p;
        while (e > 0 && !buf[e - 1] && p - e <= 4) e--;
        long a = e;
        while (a > 0 && buf[a - 1] && e - a < STAFF_LEN) a--;
        at[k] = a;
        len[k] = e - a;
        ok = e < p && p - e <= 4 && staff_line_ok(buf + a, e - a);
    }
    if (ok) {
        int n = (int)(sizeof ORDER / sizeof *ORDER);
        for (int i = 0; i < n && i < STAFF_MAX; i++) {
            g_win.staff[i][0] = 0;
            if (ORDER[i] < 0) continue;
            memcpy(g_win.staff[i], buf + at[ORDER[i]], (size_t)len[ORDER[i]]);
            g_win.staff[i][len[ORDER[i]]] = 0;
        }
        g_win.staff_n = n < STAFF_MAX ? n : STAFF_MAX;
    }
    free(buf);
}

/* ScrollLock: rolls the credits, unless they are rolling. */
static void staff_start(const char *gamedir) {
    if (!g_win.staff_loaded) staff_load(gamedir);
    if (g_win.staff_n > 0 && g_win.staff_t < 0) g_win.staff_t = 0;
}

/* One 33 ms tick of the windows' clocks. */
static void win_tick(void) {
    g_win.tick++;
    if (g_win.staff_t >= 0 && ++g_win.staff_t >= STAFF_END) g_win.staff_t = -1;
}

/* The credits: up the right side at 2 px a tick to y = 8, held there until
 * tick 800, gone in 30 more; the clock runs on to 1400 before ScrollLock
 * works again. Under the bar, as the engine's low layer is. */
static void draw_staff(sf_surface *s, int bar_h) {
    int t = g_win.staff_t;
    if (t < 0) return;
    int alpha = t < STAFF_HOLD ? 1000 : (STAFF_HOLD + STAFF_FADE - t) * 1000 / STAFF_FADE;
    int y = (240 - t) * 2 < 8 ? 8 : (240 - t) * 2, x = s->w - 220;
    sf_surface clip = { s->px, s->w, s->h - bar_h, s->pitch };
    if (alpha <= 0 || clip.h <= 0) return;
    for (int i = 0; i < g_win.staff_n; i++) {
        const char *ln = g_win.staff[i];
        if (!ln[0]) { y += 8; continue; }
        uint32_t col = ln[0] == '0' ? 0xFFC0C040u : ln[0] == '1' ? 0xFFC0C0C0u
                     : ln[0] == '2' ? 0xFFE0E040u : 0xFFB0B0B0u;
        uint32_t cell[12 * STAFF_LEN * 6]; /* the line by itself, to blend it */
        int w = (int)strlen(ln + 1) * 6 + 1;
        sf_surface ts = { cell, w, 12, w };
        memset(cell, 0, sizeof(uint32_t) * (size_t)w * 12);
        win_text(&ts, 0, 0, ln + 1, col);
        for (int yy = 0; yy < 12; yy++)
            for (int xx = 0; xx < w; xx++)
                if (cell[yy * w + xx])
                    blend_rect(&clip, x + xx, y + yy, 1, 1, cell[yy * w + xx], alpha);
        y += 13;
    }
}

/* Debug builds link AddressSanitizer, whose exit-time leak report is mostly
 * system libraries and reads like a crash to a player. ASAN_OPTIONS still
 * overrides this (detect_leaks=1 brings the report back). */
const char *__asan_default_options(void);
const char *__asan_default_options(void) { return "detect_leaks=0"; }

/* ---- ESC menu ----
 * After the game's own: a dark box, the chosen value white and the others
 * grey. OpenSF's video rows, then the original's: semi-transparent objects
 * and shadows, darkness, click range and click priority. */
typedef struct { int full, aspect, scale; } video_cfg;

static const int ASPECT_W[4] = { 640, 768, 854, 1138 };
static const char *const VIDEO_FILE = "opensf-video.cfg";

enum {
    MR_SCREEN, MR_ASPECT, MR_SIZE, MR_OBJECTS, MR_SHADOW, MR_DARK, MR_RANGE, MR_PRIO,
    MR_SFX, MR_BGM,
    MR_MISSIONS, MR_MAP, MR_HELP, MR_RESUME, MR_SAVE, MR_SAVE_EXIT, MR_EXIT, MR_ROWS,
    MENU_W = 360, MENU_ROW = 20, MENU_SLIDER_X = 120, MENU_SLIDER_W = 184,
};

static void video_load(video_cfg *v, float *sfx, float *bgm) {
    FILE *f = fopen(VIDEO_FILE, "r");
    if (!f) return;
    int full, aspect, scale, a, b;
    if (fscanf(f, "%d %d %d %d %d", &full, &aspect, &scale, &a, &b) == 5 &&
        aspect >= 0 && aspect < 4 && scale >= 1 && scale <= 3) {
        *v = (video_cfg){ full != 0, aspect, scale };
        *sfx = a < 0 ? 0 : a > 100 ? 1.0f : a / 100.0f;
        *bgm = b < 0 ? 0 : b > 100 ? 1.0f : b / 100.0f;
        play_opt o; /* second line: the original's options */
        if (fscanf(f, "%d %d %d %d %d %d %d %d %d", &o.objects, &o.shadow, &o.darkness, &o.range,
                   &o.prio[0], &o.prio[1], &o.prio[2], &o.prio[3], &o.prio[4]) == 9 &&
            o.range >= 0 && o.range <= 4 && opt_prio_ok(o.prio)) {
            o.objects = o.objects != 0;
            o.shadow = o.shadow != 0;
            o.darkness = o.darkness != 0;
            g_opt = o;
        }
    }
    fclose(f);
}

static void video_store(const video_cfg *v, float sfx, float bgm) {
    FILE *f = fopen(VIDEO_FILE, "w");
    if (!f) return;
    fprintf(f, "%d %d %d %d %d\n", v->full, v->aspect, v->scale, (int)(sfx * 100 + 0.5f),
            (int)(bgm * 100 + 0.5f));
    fprintf(f, "%d %d %d %d %d %d %d %d %d\n", g_opt.objects, g_opt.shadow, g_opt.darkness,
            g_opt.range, g_opt.prio[0], g_opt.prio[1], g_opt.prio[2], g_opt.prio[3], g_opt.prio[4]);
    fclose(f);
}

/* Draws the menu when `s` is given. Returns the row under (mx, my) or -1;
 * *value is the option index there, or a slider's position in percent. */
static int menu_walk(sf_surface *s, const sf_i18n *i18n, const video_cfg *v,
                     float sfx, float bgm, int mx, int my, int *value) {
    static const char *const keys[MR_ROWS][2] = {
        { "ui.m_screen", "Screen Mode" }, { "ui.m_aspect", "Aspect" },
        { "ui.m_size", "Window Size" },
        { "ui.m_objects", "Semi-transparent Objects" },
        { "ui.m_shadow", "Semi-transparent Shadow" },
        { "ui.m_dark", "Display Darkness" },
        { "ui.m_range", "Click Range" }, { "ui.m_prio", "Click Priority" },
        { "ui.m_sfx", "EFF.VOLUME" },
        { "ui.m_bgm", "BGM VOLUME" },
        { "ui.m_missions", "Mission List" }, { "ui.m_map", "MAP" }, { "ui.m_help", "HELP" },
        { "ui.m_resume", "Return to Game" },
        { "ui.m_save", "Save" }, { "ui.m_save_exit", "Save and Exit" },
        { "ui.m_exit", "Exit without Saving" },
    };
    const char *on = sf_tr(i18n, "ui.m_on", "ON"), *off = sf_tr(i18n, "ui.m_off", "OFF");
    const char *kinds[5] = {
        sf_tr(i18n, "ui.m_enemy", "ENEM"), sf_tr(i18n, "ui.m_obj", "OBJ."),
        sf_tr(i18n, "ui.m_item", "ITEM"), sf_tr(i18n, "ui.m_people", "PEOP"),
        sf_tr(i18n, "ui.m_comp", "COMP"),
    };
    const char *opts[MR_SFX][5] = {
        { sf_tr(i18n, "ui.m_window", "WINDOW"), sf_tr(i18n, "ui.m_full", "FULL") },
        { "4:3", "16:10", "16:9", "21:9" },
        { "1x", "2x", "3x" },
        { on, off }, { on, off }, { on, off },
        { sf_tr(i18n, "ui.m_mini", "MINI"), sf_tr(i18n, "ui.m_small", "SMAL"),
          sf_tr(i18n, "ui.m_norm", "NORM"), sf_tr(i18n, "ui.m_large", "LARG"),
          sf_tr(i18n, "ui.m_max", "MAX.") },
    };
    for (int k = 0; k < 5; k++) opts[MR_PRIO][4 - g_opt.prio[k]] = kinds[k]; /* first to last */
    const int nopts[MR_SFX] = { 2, 4, 3, 2, 2, 2, 5, 5 };
    const int chosen[MR_SFX] = { v->full, v->aspect, v->scale - 1, !g_opt.objects, !g_opt.shadow,
                                 !g_opt.darkness, g_opt.range, -1 };
    int h = MR_ROWS * MENU_ROW + 16;
    int x0 = (SCREEN_W - MENU_W) / 2, y0 = (SCREEN_H - h) / 2 - 20, hit = -1;
    if (s) { /* see-through dark red with a thin frame */
        for (int y = y0; y < y0 + h; y++)
            for (int x = x0; x < x0 + MENU_W; x++) {
                uint32_t *p = &s->px[y * s->pitch + x];
                *p = 0xFF000000u | (((*p & 0xFCFCFCu) >> 2) + 0x1C0804u);
            }
        stroke_rect(s, x0, y0, MENU_W, h, 0xFF8A8070u);
    }
    for (int r = 0; r < MR_ROWS; r++) {
        int y = y0 + 8 + r * MENU_ROW;
        const char *label = sf_tr(i18n, keys[r][0], keys[r][1]);
        int over = my >= y && my < y + MENU_ROW && mx >= x0 && mx < x0 + MENU_W;
        if (r >= MR_MISSIONS) {
            if (over) hit = r;
            if (s)
                draw_text(s, x0 + (MENU_W - text_px_width(label)) / 2, y + 7, label,
                          over ? 0xFFFFE070u : 0xFFFFFFFFu);
            continue;
        }
        if (s) draw_text(s, x0 + 12, y + 7, label, 0xFFFFFFFFu);
        if (r >= MR_SFX) { /* slider */
            int sx = x0 + MENU_SLIDER_X;
            if (over && mx >= sx - 6 && mx <= sx + MENU_SLIDER_W + 6) {
                int pc = (mx - sx) * 100 / MENU_SLIDER_W;
                *value = pc < 0 ? 0 : pc > 100 ? 100 : pc;
                hit = r;
            }
            if (s) {
                int knob = sx + (int)((r == MR_SFX ? sfx : bgm) * MENU_SLIDER_W);
                fill_rect(s, sx, y + 10, MENU_SLIDER_W, 1, 0xFF8A8070u);
                fill_rect(s, knob - 1, y + 4, 3, 13, 0xFFFFD8C0u);
                fill_rect(s, knob - 4, y + 10, 9, 1, 0xFFFFD8C0u);
            }
            continue;
        }
        int x = x0 + MENU_W - 12;
        for (int k = nopts[r] - 1; k >= 0; k--) { /* right aligned */
            x -= text_px_width(opts[r][k]);
            if (over && mx >= x - 4 && mx < x + text_px_width(opts[r][k]) + 4) {
                hit = r;
                *value = k;
            }
            if (s)
                draw_text(s, x, y + 7, opts[r][k],
                          k == chosen[r] || chosen[r] < 0 ? 0xFFFFFFFFu : 0xFF807870u);
            x -= 12;
        }
    }
    return hit;
}

static int ui_mouse_click(sf_game *g, sf_inv *inv, sf_audio *au, const sf_ui_layout *ui,
                          const sf_i18n *i18n, const sf_surface *screen, int has_hud,
                          int *php, int pmax_hp, int mx, int my, int button, uint64_t now_ms) {
    if (inv->shop) {
        if (handle_shop_click(inv, ui, au, &g->gold, mx, my, button, now_ms)) {
            game_player_stats(g, NULL);
            return 1;
        }
        int inv_hit = handle_inv_click(inv, ui, i18n, au, &g->gold, php, pmax_hp, mx, my, button, now_ms);
        if (!inv->open) {
            shop_return_held(inv);
            inv->shop = NULL;
        }
        if (inv_hit) {
            game_player_stats(g, NULL);
            return 1;
        }
        if (has_hud && my >= screen->h - HUD_H &&
            handle_belt_click(inv, screen, au, &g->gold, php, pmax_hp, mx, my, button, now_ms)) {
            game_player_stats(g, NULL);
            return 1;
        }
        /* Keep trade modal so unpaid shop items cannot be dropped on ground. */
        return 1;
    }
    if (button == SDL_BUTTON_LEFT &&
        (handle_magic_click(inv, au, mx, my) || handle_sheet_tab(inv, au, mx, my) ||
         handle_special_click(inv, au, mx, my))) {
        game_player_stats(g, NULL);
        return 1;
    }
    if (inv->special_open && !inv->open && has_window(inv) &&
        pt_in(mx, my, screen->w - 320, 0, 320, 412)) {
        int n = special_item_at(inv, mx, my);
        if (n >= 0 && inv->bag_at[n].list == SPEC_LIST0 + 3 && game_use_drug(g, n))
            audio_play_sfx(au, 0x10, 0.7f);
        else if (button == SDL_BUTTON_RIGHT && !inv->held)
            inv->special_open = 0;
        return 1;
    }
    if (handle_store_click(inv, au, &g->gold, php, pmax_hp, mx, my, button, now_ms)) {
        game_player_stats(g, NULL);
        return 1;
    }
    if (handle_inv_click(inv, ui, i18n, au, &g->gold, php, pmax_hp, mx, my, button, now_ms)) {
        game_player_stats(g, NULL);
        return 1;
    }
    if (has_hud && my >= screen->h - HUD_H &&
        handle_belt_click(inv, screen, au, &g->gold, php, pmax_hp, mx, my, button, now_ms)) {
        game_player_stats(g, NULL);
        return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    int crop_mode = 0, crop_vol = 0, crop_inv = 0, crop_dlg = 0, fps_override = -1;
    const char *crop_out = NULL, *cfg_path = NULL, *lang_override = NULL;
    const char *gamedir = NULL, *target = NULL, *save_path = NULL, *save_out = NULL;
    const char *crop_npc = NULL, *crop_pick = NULL, *crop_ops = NULL, *crop_cmd = NULL;
    int crop_mine = 0, new_sex = 1, crop_goto = -1, crop_use = -1, crop_ticks = 0, crop_vis = -1, crop_vis_ticks = 0, crop_card = 0, crop_card_hits = 0, crop_map = 0, crop_trap = 0, crop_shop = -1, crop_fight = 0;
    int crop_bolt = 0, arg_spawn = -1, crop_cast = -2, crop_store = 0, crop_wh = 0;
    int crop_sim = 0, crop_sheet = 0, crop_menu = 0, crop_width = 0, crop_gate = 0;
    int crop_magic = 0, crop_special = 0;
    int crop_missions = 0, crop_mission = -1, crop_help = -1, crop_staff = -1;
    int crop_compass = 8;
    int crop_mx = -1, crop_my = -1, crop_hold = 0, crop_dbl = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--crop") && i + 1 < argc) {
            crop_mode = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-vol") && i + 1 < argc) {
            crop_mode = 1; crop_vol = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-inv") && i + 1 < argc) {
            crop_mode = 1; crop_inv = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-dlg") && i + 1 < argc) {
            crop_mode = 1; crop_dlg = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-npc") && i + 1 < argc) {
            crop_npc = argv[++i];
        } else if (!strcmp(argv[i], "--crop-pick") && i + 1 < argc) {
            crop_pick = argv[++i];
        } else if (!strcmp(argv[i], "--crop-goto") && i + 1 < argc) {
            crop_goto = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-use") && i + 1 < argc) {
            crop_goto = crop_use = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--save-out") && i + 1 < argc) {
            save_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-ops") && i + 1 < argc) {
            crop_ops = argv[++i];
        } else if (!strcmp(argv[i], "--crop-fight") && i + 1 < argc) {
            crop_fight = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-sheet") && i + 1 < argc) {
            crop_mode = 1; crop_sheet = crop_inv = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-magic") && i + 1 < argc) {
            crop_mode = crop_magic = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-special") && i + 1 < argc) {
            crop_mode = crop_special = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-menu") && i + 1 < argc) {
            crop_mode = crop_menu = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-gate") && i + 1 < argc) {
            crop_mode = crop_gate = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-missions") && i + 1 < argc) {
            crop_mode = crop_missions = 1; crop_out = argv[++i];
        } else if (!strcmp(argv[i], "--crop-mission") && i + 1 < argc) {
            crop_mission = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-help") && i + 2 < argc) {
            crop_mode = 1; crop_out = argv[++i]; crop_help = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-compass") && i + 1 < argc) {
            crop_compass = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-staff") && i + 2 < argc) {
            crop_mode = 1; crop_out = argv[++i]; crop_staff = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--width") && i + 1 < argc) {
            crop_width = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-mine")) { /* --crop-sim lays a mine under the first enemy */
            crop_mine = 1;
        } else if (!strcmp(argv[i], "--female")) { /* a new game without --save */
            new_sex = 0;
        } else if (!strcmp(argv[i], "--crop-cmd") && i + 1 < argc) {
            crop_cmd = argv[++i];
        } else if (!strcmp(argv[i], "--crop-store")) {
            crop_store = 1;
        } else if (!strcmp(argv[i], "--crop-wh")) {
            crop_store = 1; crop_wh = 1;
        } else if (!strcmp(argv[i], "--crop-mx") && i + 1 < argc) {
            crop_mx = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-my") && i + 1 < argc) {
            crop_my = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-hold")) {
            crop_hold = 1;
        } else if (!strcmp(argv[i], "--crop-dbl")) {
            crop_dbl = 1;
        } else if (!strcmp(argv[i], "--crop-cast") && i + 1 < argc) {
            crop_cast = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--spawn") && i + 1 < argc) {
            arg_spawn = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-bolt") && i + 1 < argc) {
            crop_bolt = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-sim") && i + 1 < argc) {
            crop_sim = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-shop") && i + 1 < argc) {
            crop_shop = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-ticks") && i + 1 < argc) {
            crop_ticks = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-map")) {
            crop_map = 1;
        } else if (!strcmp(argv[i], "--crop-card") && i + 2 < argc) {
            crop_card = atoi(argv[++i]);
            crop_card_hits = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-visual") && i + 2 < argc) {
            crop_vis = atoi(argv[++i]);
            crop_vis_ticks = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--crop-trap") && i + 1 < argc) {
            crop_trap = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--config") && i + 1 < argc) {
            cfg_path = argv[++i];
        } else if (!strcmp(argv[i], "--lang") && i + 1 < argc) {
            lang_override = argv[++i];
        } else if (!strcmp(argv[i], "--fps") && i + 1 < argc) {
            fps_override = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--save") && i + 1 < argc) {
            save_path = argv[++i];
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            return 2;
        } else if (!gamedir) {
            gamedir = argv[i];
        } else {
            target = argv[i];
        }
    }
    if (!gamedir) {
        fprintf(stderr, "usage: sfplay [--config FILE] [--lang FILE] [--fps N] [--save FILE.Ssv] GAMEDIR [SCENARIO_OR_MAP]\n");
        return 2;
    }

    /* An original save picks the scenario, spawn point, max HP and gear. */
    sf_ssv save;
    int has_save = 0;
    int32_t start_spawn = 0;
    char save_target[16], who[64] = "";
    if (save_path) {
        if (sf_ssv_load(&save, save_path) != 0) {
            fprintf(stderr, "cannot read save %s\n", save_path);
            return 1;
        }
        has_save = 1;
        snprintf(who, sizeof who, "%s L%d  ", save.name, (int)save.stats[SF_SSV_LEVEL]);
        if (!target && save.scenario_id >= 0 && save.scenario_id <= 99999999) {
            snprintf(save_target, sizeof save_target, "%08d", (int)save.scenario_id);
            target = save_target;
            start_spawn = save.spawn_id;
        }
    }
    if (!target) target = "00000001";
    if (arg_spawn >= 0) start_spawn = arg_spawn;

    sf_cfg cfg;
    sf_cfg_defaults(&cfg);
    if (cfg_path) sf_cfg_load(&cfg, cfg_path);
    else sf_cfg_load(&cfg, "opensf.cfg");
    if (lang_override) snprintf(cfg.lang_file, sizeof cfg.lang_file, "%s", lang_override);
    if (fps_override >= 0) cfg.target_fps = fps_override;

    sf_i18n i18n;
    sf_i18n_init(&i18n);
    if (cfg.lang_file[0]) sf_i18n_load_file(&i18n, cfg.lang_file);

    char pdir_path[1536];
    /* The save's sex picks the sprites, as the engine does (1 male, 0 female). */
    const char *body = (has_save ? save.stats[SF_SSV_SEX] : new_sex) ? "Male" : "Female";
    snprintf(pdir_path, sizeof pdir_path, "%s/Player/%s", gamedir, body);
    char_assets pl;
    if (load_char(pdir_path, "Animation00", &pl) != 0) {
        fprintf(stderr, "cannot load Player/%s/Animation00\n", body);
        if (has_save) sf_ssv_free(&save);
        sf_i18n_free(&i18n);
        return 1;
    }

    sf_item_bank items;
    item_bank_init(&items, gamedir);
    g_frame_art = items.has_status ? &items.status : NULL;
    g_game_ui = items.has_hud;
    sf_inv inv;
    inv_init(&inv, &items);
    inv.bank = &items;
    inv.open = crop_inv;
    sf_world world;
    memset(&world, 0, sizeof world);
    sf_dlg dlg;
    memset(&dlg, 0, sizeof dlg);
    unsigned rng = 0x13572468u;

    static sf_game game;
    memset(&game, 0, sizeof game);
    game.w = &world;
    game.items = &items;
    game.inv = &inv;
    game.dlg = &dlg;
    game.i18n = &i18n;
    game.rng = &rng;
    game.gamedir = gamedir;
    game.vis_len = -1;
    game.mask_scen = -1;
    g_hud = &game;
    if (save_path) { /* the game's own saves bring their explored maps along */
        const char *b = strrchr(save_path, '/');
        game.vanilla_masks = strncmp(b ? b + 1 : save_path, "opensf", 6) != 0;
    }
    game.level = 1;
    game.globals.warp[0] = 1; /* the engine forces WARP0 on */
    /* Without a save: a new character (male unless --female), as the engine creates one. */
    if (!items.has_tbd || sf_pstat_new(&game.ps, &items.tbd, new_sex) != 0) {
        memset(&game.ps, 0, sizeof game.ps);
        game.ps.stats[SF_PS_SEX] = new_sex;
        game.ps.stats[SF_PS_LEVEL] = 1;
        game.ps.stats[SF_PS_HP_MAX] = 150;
        game.ps.stats[SF_PS_ATTACK] = game.ps.stats[SF_PS_DEFENSE] = 10;
        game.ps.stats[SF_PS_HIT] = game.ps.stats[SF_PS_EVASION] = 40;
    }
    if (!items.has_tbd || !sf_combat_tables_from_tbd(&game.ct, &items.tbd))
        sf_combat_tables_neutral(&game.ct);
    sf_rng_seed(&game.crng, rng);
    game.sex = new_sex;

    int save_hp_max = 0;
    if (has_save) {
        /* The save's three variable arrays are the scripts' QUEST, WARP and SAVE. */
        inv_from_save(&inv, &items, &save);
        snprintf(inv.hero, sizeof inv.hero, "%.31s", save.name);
        inv.bank = &items;
        save_hp_max = (int)save.stats[SF_SSV_HP_MAX];
        game.gold = sf_ssv_gold(&save);
        game.level = save.stats[SF_SSV_LEVEL];
        game.exp = save.stats[48];
        memcpy(game.ps.stats, save.stats, sizeof game.ps.stats);
        for (int i = 0; i < save.nspells && i < SF_PSTAT_NSPELLS; i++) {
            game.ps.spell_flags[i] = save.spells[0][i];
            game.ps.spell_level[i] = save.spells[1][i];
            game.ps.spell_exp[i] = save.spells[2][i];
        }
        for (int i = 0; i < SF_SSV_NQUICK && i < SF_PSTAT_NQUICK; i++) game.ps.quick[i] = save.quick[i];
        game.sex = save.stats[SF_SSV_SEX];
        game.ps.mines = save.unk_a; /* the mines carried */
        for (int i = 0; i < save.nvars[0] && i < SF_SCR_NQUEST; i++)
            game.globals.quest[i] = save.vars[0][i];
        for (int i = 0; i < save.nvars[1] && i < SF_SCR_NWARP; i++)
            game.globals.warp[i] = save.vars[1][i];
        for (int i = 0; i < save.nvars[2] && i < SF_SCR_NSAVE; i++)
            game.globals.save[i] = save.vars[2][i];
        for (int i = 0; i < save.nstores && i < SF_SCR_NEXSTRG; i++)
            game.globals.exstrg[i] = save.store_vals[i];
        sf_ssv_free(&save);
    }

    int32_t px = 0, py = 0;
    int pdir = 0, bgm_idx = 1;
    if (game_load_world(&game, gamedir, target, start_spawn, &px, &py, &pdir, &bgm_idx) != 0) {
        fprintf(stderr, "cannot load scenario or map %s\n", target);
        game_script_stop(&game);
        item_bank_free(&items);
        free_char(&pl);
        sf_i18n_free(&i18n);
        return 1;
    }

    int talk_npc_idx = -1, use_obj_idx = -1;
    if (crop_dlg) {
        /* Stand next to the NPC and run its script, answering as told. */
        int who = -1;
        for (int i = 0; i < MAX_NPCS && who < 0; i++) {
            if (!world.npcs[i].active) continue;
            if (crop_npc && !ci_eq(crop_npc, world.npcs[i].name)) continue;
            const npc_t *n = &world.npcs[i];
            int jx, jy;
            sf_nav_world_to_cell(&world.nav, n->x + 160, n->y + 160, &jx, &jy);
            if (sf_nav_nearest_walkable(&world.nav, jx, jy, 6, &jx, &jy))
                sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
            game.px = px;
            game.py = py;
            if (game_check_npc(&game, i)) who = i;
        }
        if (who < 0) {
            fprintf(stderr, "no NPC with dialogue in %s\n", target);
            game_script_stop(&game);
            world_free(&world);
            item_bank_free(&items);
            free_char(&pl);
            sf_i18n_free(&i18n);
            return 1;
        }
        const npc_t *n = &world.npcs[who];
        if (n->x != px || n->y != py) pdir = sf_world_dir8(n->x - px, n->y - py);
        for (const char *c = crop_pick; c && *c && dlg.open; ) {
            if (*c >= '0' && *c <= '9' && dlg.nitems > 0) {
                dlg_finish(&game, atoi(c));
            } else if (dlg.nitems > 0) {
                dlg_back_out(&game);
            } else { /* page through this box until the script moves on */
                int box = game.talk_serial;
                while (dlg.open && game.talk_serial == box) dlg_advance(&game, &cfg.ui, -1);
            }
            while (*c && *c != ',') c++;
            if (*c == ',') c++;
        }
    }
    if (crop_mode && world.has_mct) {
        /* Headless checks of the scripts: stand by an object (by its
         * Scenario.Mct id), let the script tick, then use the object. */
        for (int i = 0; crop_goto >= 0 && i < world.mct.nobjs; i++) {
            const sf_mct_obj *o = &world.mct.objs[i];
            if (o->id != crop_goto) continue;
            int jx, jy;
            sf_nav_world_to_cell(&world.nav, o->x, o->y, &jx, &jy);
            if (sf_nav_nearest_walkable(&world.nav, jx, jy, 12, &jx, &jy))
                sf_nav_cell_center(&world.nav, jx, jy, &px, &py);
            game.px = px;
            game.py = py;
            break;
        }
        for (int n = 0; n < crop_ticks && n < 100000 && !dlg.open; n++) game_script_tick(&game);
        if (crop_ticks > 0)
            fprintf(stderr, "rain: %d streaks, colour %d,%d,%d\n", game.nrain,
                    game.rain_rgb[0], game.rain_rgb[1], game.rain_rgb[2]);
        if (crop_card > 0) { /* N ticks of blackjack: HIT the given times, then STAND */
            game_command(&game, SF_SCS_OP_STARTCARDGAME, NULL, 0);
            int hits = 0;
            for (int n = 0; n < crop_card && game.card_on; n++) {
                if (game.card_dealt && !game.card_stood && !game.card_pending && game.card_t % 15 == 0)
                    game.card_click = hits++ < crop_card_hits ? 1 : 2;
                game_card_tick(&game);
            }
            for (int r = 0; r < 2; r++) {
                const sf_card_hand *h = r ? &game.card.player : &game.card.house;
                fprintf(stderr, "card: %s", r ? "player" : "house ");
                for (int i = 0; i < h->n; i++)
                    fprintf(stderr, " %d/%d%s", h->c[i] >> 16 & 15, h->c[i] & 0xffff,
                            h->c[i] & SF_CARD_DOWN ? "v" : "");
                fprintf(stderr, " = %d\n", sf_card_value(h));
            }
            fprintf(stderr, "card: %s, result %d, end %d\n", game.card_on ? "on" : "closed",
                    game.card_result, game.card_end);
        }
        if (crop_vis >= 0) { /* a click on every tick once input counts */
            int32_t a = crop_vis;
            game_command(&game, SF_SCS_OP_STARTVISUAL, &a, 1);
            for (int n = 0; n < crop_vis_ticks && game.vis_len >= 0; n++) {
                game.vis_click = n + 1 < crop_vis_ticks && n >= 300;
                game_visual_tick(&game);
            }
            fprintf(stderr, "visual %d: %s, page %d of %d, tick %d\n", crop_vis,
                    game.vis_len >= 0 ? "on screen" : "closed", game.vis_page,
                    game.vis_loaded ? game.vis_upd.npatterns : 0, game.vis_tick);
        }
        if (crop_trap > 0) { /* scripts and missiles; the player steps into the first jet */
            int jets = 0, shots = 0, hurt = 0, hits = 0, effects = 0, placed = 0;
            for (int n = 0; n < crop_trap && n < 100000; n++) {
                int before[MAX_MISSILES];
                for (int j = 0; j < MAX_MISSILES; j++) before[j] = missile_live(&world.missiles[j]);
                game_script_tick(&game);
                for (int j = 0; j < MAX_MISSILES; j++) {
                    const missile_t *b = &world.missiles[j];
                    if (before[j] || !missile_live(b)) continue;
                    if (b->trap && b->kind == MS_FX) {
                        jets++;
                        if (!placed) { /* the middle of its strip */
                            placed = 1;
                            game.px = px = b->x + (b->box[0] + b->box[2]) / 2;
                            game.py = py = b->y + (b->box[1] + b->box[3]) / 2;
                            fprintf(stderr, "trap: player put at %d,%d in a jet facing %d, life %d\n",
                                    (int)px, (int)py, b->chart, b->life);
                        }
                    } else if (b->trap) shots++;
                    else effects++;
                }
                int d = game_missiles_tick(&game, px, py, NULL, NULL);
                hurt += d;
                hits += d > 0;
            }
            fprintf(stderr, "trap: %d jets, %d shots, %d effects in %d ticks; %d hits, %d damage\n",
                    jets, shots, effects, crop_trap, hits, hurt);
        }
        if (crop_cmd && *crop_cmd) {
            game_player_stats(&game, NULL);
            game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX];
        }
        for (const char *c = crop_cmd; c && *c; ) { /* NAME,a,b,...;NAME,... */
            char name[32];
            int32_t a[16];
            int na = 0, nl = 0, op = -1;
            while (*c && *c != ',' && *c != ';' && nl < (int)sizeof name - 1) name[nl++] = *c++;
            name[nl] = 0;
            while (*c == ',' && na < 16) a[na++] = (int32_t)strtol(c + 1, (char **)&c, 10);
            while (*c && *c != ';') c++;
            if (*c == ';') c++;
            for (int k = 0; k < SF_SCS_NOPCODES; k++)
                if (!strcmp(name, sf_scs_opcode_name(k))) op = k;
            if (!strcmp(name, "TICK")) {
                for (int n = 0; n < (na ? a[0] : 1) && n < 100000; n++) game_script_tick(&game);
            } else if (!strcmp(name, "KILL")) { /* scenario enemy a[0] falls, as to a blow */
                for (int k = 0; na && k < MAX_ENEMIES; k++) {
                    enemy_t *e = &world.enemies[k];
                    if (!e->active || e->state == ST_DEAD || e->mct_idx < 0 ||
                        world.mct.enemies[e->mct_idx].id != a[0])
                        continue;
                    e->hp = 0;
                    e->state = ST_DEAD;
                    e->anim = E_ANIM_DIE;
                    game_enemy_state(&game, e, 1);
                }
            } else if (op >= 0) {
                game_command(&game, op, a, na);
            } else {
                fprintf(stderr, "--crop-cmd: no command %s\n", name);
            }
        }
        game_sync_objects(&game);
        for (int i = 0; crop_use >= 0 && i < MAX_SOBJS; i++)
            if (world.sobjs[i].active && world.sobjs[i].mct_id == crop_use) {
                if (!game_check_obj(&game, i))
                    fprintf(stderr, "object %d has nothing to run\n", crop_use);
                game_sync_objects(&game);
                break;
            }
    }
    /* Headless check of enemy behaviour: the player stands still next to the
     * first enemy and the others think for that many ticks. */
    for (int i = 0; crop_mode && crop_sim > 0 && i < MAX_ENEMIES; i++) {
        const enemy_t *first = &world.enemies[i];
        if (!first->active || !first->brain) continue;
        static const int32_t off[8][2] = { {500, 0}, {0, 500}, {-500, 0}, {0, -500},
                                           {350, 350}, {-350, -350}, {350, -350}, {0, 0} };
        for (int k = 0; k < 8; k++)
            if (sf_nav_world_walkable(&world.nav, first->x + off[k][0], first->y + off[k][1])) {
                px = first->x + off[k][0];
                py = first->y + off[k][1];
                break;
            }
        int swings[MAX_ENEMIES] = {0}, blows[MAX_ENEMIES] = {0}, hurt[MAX_ENEMIES] = {0};
        int shot_hurt = 0, shots = 0, pkills = 0, mkills = 0;
        if (crop_mine) {
            game_player_stats(&game, NULL);
            game.px = first->x;
            game.py = first->y;
            int32_t hp0 = first->hp, carried = game.ps.mines;
            int laid = game_lay_mine(&game);
            fprintf(stderr, "mine: carried %d, laid %d, power %d, %s hp %d\n", (int)carried, laid, (int)sf_pstat_mine_power(game.eff, items.has_tbd ? &items.tbd : NULL),
                    first->name, (int)hp0);
            for (int t = 0; t < 40; t++) game_missiles_tick(&game, px, py, &mkills, NULL);
            fprintf(stderr, "mine: %s hp %d after the blast, %d killed, %d mines left\n", first->name,
                    (int)first->hp, mkills, (int)game.ps.mines);
        }
        if (game.partner.active) partner_place(&game, px, py);
        for (int t = 0; t < crop_sim && t < 100000; t++) {
            shot_hurt += game_missiles_tick(&game, px, py, NULL, NULL);
            partner_tick(&game, px, py, &pkills, NULL);
            for (int j = 0; j < MAX_ENEMIES; j++) {
                enemy_t *e = &world.enemies[j];
                if (!e->active || !e->brain || e->state == ST_DEAD) continue;
                int was = e->state == ST_ATK, hit = e->hit_done;
                hurt[j] += enemy_tick(&game, e, &world.enemy_cache[e->asset_idx].caf, px, py, NULL);
                swings[j] += !was && e->state == ST_ATK;
                blows[j] += was && !hit && e->hit_done;
            }
            for (int j = 0; j < MAX_MISSILES; j++)
                shots += missile_live(&world.missiles[j]) && world.missiles[j].anim_t == 0.0f;
        }
        fprintf(stderr, "sim missiles: %d launched, %d damage to the player\n", shots, shot_hurt);
        if (game.partner.active)
            fprintf(stderr, "sim partner %s (kind %d, level %d, folder %d): %d kills, exp %d, at %d,%d anim %d, hp %d/%d\n",
                    game.partner.look.name ? game.partner.look.name : "?", game.partner.kind,
                    (int)game.ps.stats[SF_PS_COMPANION_LEVEL], (int)game.partner.look.folder, pkills,
                    (int)game.ps.stats[SF_PS_COMPANION_EXP], (int)game.partner.x, (int)game.partner.y,
                    game.partner.anim, (int)game.partner.hp, (int)game.partner.st.hp_max);
        else
            fprintf(stderr, "sim partner: none (companion %d, down %d, %d kills before)\n",
                    (int)game.ps.stats[SF_PS_COMPANION], (int)game.ps.stats[SF_PS_COMPANION_DOWN], pkills);
        for (int j = 0; j < MAX_MISSILES; j++)
            if (world.missiles[j].kind == MS_SHOT && world.missiles[j].m.active)
                fprintf(stderr, "sim missile in flight at %d,%d facing %d\n",
                        (int)sf_missile_x(&world.missiles[j].m), (int)sf_missile_y(&world.missiles[j].m),
                        world.missiles[j].m.dir);
        for (int j = 0; j < MAX_ENEMIES; j++) {
            const enemy_t *e = &world.enemies[j];
            if (e->active && e->brain && swings[j])
                fprintf(stderr, "sim %s%s: %d swings, %d reached the swing's middle, %d damage, gap %d\n",
                        e->name, e->es.missile_id >= 0 ? " (thrower)" : "", swings[j], blows[j], hurt[j],
                        (int)sf_ai_gap(e->x, e->y, e->rect, px, py, PLAYER_RECT));
        }
        break;
    }
    /* Headless check of the bowgun: shoot that many bolts at the nearest
     * enemy, 600 world units away, and let them fly. */
    for (int i = 0, best = -1; crop_mode && crop_bolt > 0 && i <= MAX_ENEMIES; i++) {
        if (i < MAX_ENEMIES) {
            const enemy_t *e = &world.enemies[i];
            if (e->active && e->state != ST_DEAD &&
                (best < 0 || llabs((long long)e->x - px) + llabs((long long)e->y - py) <
                             llabs((long long)world.enemies[best].x - px) +
                             llabs((long long)world.enemies[best].y - py)))
                best = i;
            continue;
        }
        if (best < 0) break;
        enemy_t *e = &world.enemies[best];
        game.px = e->x - 600;
        game.py = e->y;
        int hp0 = e->hp, k = 0, ticks = 0;
        for (int n = 0; n < crop_bolt && e->state != ST_DEAD; n++) {
            game_fire_bolt(&game, best, 2);
            for (int t = 0; t < 30; t++, ticks++) game_missiles_tick(&game, game.px, game.py, &k, NULL);
            if (e->state == ST_HIT) e->state = ST_IDLE;
        }
        fprintf(stderr, "bolt %s: hp %d -> %d after %d ticks, %d killed\n",
                e->name, hp0, e->hp, ticks, k);
        game.px = px;
        game.py = py;
    }
    /* Headless check of casting: spell N (-1 = the first usable one) at the
     * nearest enemy, 500 away, until MP runs out or it dies. */
    if (crop_mode && crop_cast >= -1) {
        game_player_stats(&game, NULL);
        game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX];
        int spell = crop_cast >= 0 ? crop_cast : game_first_spell(&game);
        if (spell >= 0 && spell < SF_PSTAT_NSPELLS && !game.ps.spell_flags[spell]) {
            game.ps.spell_flags[spell] = 3; /* the test teaches it at level 1 */
            if (game.ps.spell_level[spell] < 1) game.ps.spell_level[spell] = 1;
            fprintf(stderr, "cast: spell %d taught for the test\n", spell);
        }
        int best = -1;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            const enemy_t *e = &world.enemies[i];
            if (e->active && e->state != ST_DEAD &&
                (best < 0 || llabs((long long)e->x - px) + llabs((long long)e->y - py) <
                             llabs((long long)world.enemies[best].x - px) +
                             llabs((long long)world.enemies[best].y - py)))
                best = i;
        }
        fprintf(stderr, "cast: spell %d (%s) ok=%d cost=%d mp=%d/%d\n", spell,
                sf_spell_name(items.has_tbd ? &items.tbd : NULL, spell) ? sf_spell_name(&items.tbd, spell) : "?",
                game_spell_ok(&game, spell), game_spell_cost(&game, spell, NULL),
                (int)game.eff[SF_PS_MP], (int)game.eff[SF_PS_MP_MAX]);
        for (int i = 0; i < SF_PSTAT_NSPELLS; i++)
            if (game.ps.spell_flags[i])
                fprintf(stderr, "  knows %d %s lv %d\n", i, sf_spell_name(&items.tbd, i) ? sf_spell_name(&items.tbd, i) : "?",
                        (int)game.ps.spell_level[i]);
        if (best >= 0) {
            enemy_t *e = &world.enemies[best];
            game.px = e->x - 500;
            game.py = e->y;
            int hp0 = e->hp, casts = 0, k = 0, hp = 50;
            while (e->state != ST_DEAD && casts < 40 &&
                   !(casts > 0 && sf_spell_look_of(spell)->shape == SF_SPELL_SELF) && /* toggles: once */
                   game_player_cast(&game, spell, e->x, e->y, 2, &hp, 100)) {
                casts++;
                for (int t = 0; t < 60; t++) game_missiles_tick(&game, game.px, game.py, &k, NULL);
                if (e->state == ST_HIT) e->state = ST_IDLE;
            }
            fprintf(stderr, "cast %s: hp %d -> %d after %d casts, mp left %d, %d killed, magic kills %d\n",
                    e->name, hp0, e->hp, casts, (int)game.eff[SF_PS_MP], k,
                    (int)game.ps.stats[SF_PS_KILLS_MAGIC]);
        }
        game.px = px;
        game.py = py;
    }
    static sf_audio au_off; /* no device: inventory ops run silent */
    if (crop_mode && crop_fight > 0) {
        fprintf(stderr, "fight: durability before");
        for (int k = 0; k < SF_EQUIP_ACCESSORY; k++)
            fprintf(stderr, " [%d] %d/%d", k, inv.eq[k] ? (int)inv.eq_st[k].durability : -1,
                    inv.eq[k] ? (int)inv.eq[k]->durability : -1);
        fprintf(stderr, "\n");
    }
    for (int i = 0, n = 0; crop_mode && i < MAX_ENEMIES && n < crop_fight; i++) {
        /* Headless check of the combat rules: trade blows until it drops. */
        enemy_t *e = &world.enemies[i];
        if (!e->active || e->state == ST_DEAD) continue;
        int swings = 0, taken = 0;
        while (e->hp > 0 && swings < 10000) {
            int dmg = game_hit_enemy(&game, e);
            e->dealt += dmg < e->hp ? dmg : e->hp;
            e->hp -= dmg;
            taken += game_enemy_hits(&game, e, 0);
            swings++;
        }
        e->state = ST_DEAD;
        e->x = px + 100 + 40 * n; e->y = py + 100;
        game_enemy_killed(&game, e);
        game_enemy_state(&game, e, 1);
        fprintf(stderr, "fight %s hp=%d element %d (levels %d attacking, %d resisting): %d swings, took %d; "
                "level %d exp %d gold-on-hand %d; mp %d, buffs moon %d berserk %d eshield %d mshield %d counter %d\n",
                e->name, e->max_hp, e->has_es ? (int)e->es.element : -1, game_elem_vs(&game, e, 0),
                game_elem_vs(&game, e, 1), swings, taken, (int)game.level, (int)game.exp, (int)game.gold,
                (int)game.eff[SF_PS_MP], game.buff_moon, game.buff_berserk, game.buff_eshield, game.buff_mshield,
                game.buff_counter);
        n++;
    }
    if (crop_mode && crop_fight > 0) {
        fprintf(stderr, "fight: durability after ");
        for (int k = 0; k < SF_EQUIP_ACCESSORY; k++)
            fprintf(stderr, " [%d] %d/%d", k, inv.eq[k] ? (int)inv.eq_st[k].durability : -1,
                    inv.eq[k] ? (int)inv.eq[k]->durability : -1);
        fprintf(stderr, "\n");
    }
    /* Headless check of the inventory: b<n> buys stock entry n of shop 0,
     * s<n> sells bag entry n, e<n> uses (wears) it, u<slot> takes gear off,
     * g<id> hands over special item id (SETITEMDIRECT), d<id> takes that
     * attribute medicine, q<slot*100+spell> puts a spell on a quick slot,
     * t<slot> uses a belt pocket, p<kills> counts kills and tries the power mode. */
    for (const char *c = crop_mode ? crop_ops : NULL; c && *c; ) {
        int n = atoi(c + 1), ok = 0, hp = 1;
        inv.gold = game.gold;
        inv.shop = *c == 'b' || *c == 's' ? &game.shops[0] : NULL;
        if (*c == 'b') ok = shop_buy(&inv, &cfg.ui, &game.gold, n);
        else if (*c == 's') { ok = inv_use(&inv, &au_off, &hp, 100, n) == 2; game.gold = inv.gold; }
        else if (*c == 'e') { int before = inv.bag_count; inv_use(&inv, &au_off, &hp, 100, n); ok = before != inv.bag_count || hp != 1; }
        else if (*c == 'u' && n >= 0 && n < SF_PSTAT_NEQUIP) ok = inv_unequip(&inv, n);
        else if (*c == 'k' && n >= 0 && n < inv.bag_count && inv.bag_at[n].list == 0) {
            int gx, gy; /* k<n>: bag entry n into storage tab 0 */
            ok = grid_find(&inv, STORE_LIST0, item_w(inv.bag[n]), item_h(inv.bag[n]), &gx, &gy);
            if (ok) inv.bag_at[n] = (sf_cell){ STORE_LIST0, gx, gy };
        }
        else if (*c == 'g') {
            int32_t a[2] = { n >= 30000000 && n < 31000000 ? SF_ITEM_CONSUMABLE : SF_ITEM_MISC, n };
            int before = inv.bag_count;
            game_command(&game, SF_SCS_OP_SETITEMDIRECT, a, 2);
            ok = inv.bag_count > before;
        } else if (*c == 'd') {
            for (int i = 0; i < inv.bag_count && !ok; i++)
                if (inv.bag_at[i].list == SPEC_LIST0 + 3 && inv.bag[i]->id == n) ok = game_use_drug(&game, i);
            fprintf(stderr, "alignment %d,%d\n", (int)game.ps.stats[SF_PS_ALIGN_X], (int)game.ps.stats[SF_PS_ALIGN_Y]);
        } else if (*c == 'q') {
            magic_assign(&game.ps, n / 100, n % 100);
            ok = n / 100 < SF_PSTAT_NQUICK && game.ps.quick[n / 100] == n % 100;
        } else if (*c == 't') {
            int before = inv.bag_count, pocket = belt_item(&inv, n);
            hp = 1;
            ok = belt_use(&inv, &au_off, &hp, 100000, n);
            fprintf(stderr, "belt %d: bag %d -> %d, hp +%d, pocket %s\n", n, before, inv.bag_count, hp - 1,
                    pocket >= 0 && belt_item(&inv, n) >= 0 ? "still filled" : "empty");
        } else if (*c == 'p') {
            game_player_stats(&game, NULL);
            game.power_charge += n;
            int ready = game_power_ready(&game);
            ok = game_power_on(&game);
            fprintf(stderr, "power: ready %d, on for %d ticks, steps walk %d attack %d, fire ball level %d\n",
                    ready, game.power_ticks, game.walk_step, game.atk_step,
                    sf_pstat_spell_cast_level(game.eff, game.ps.spell_level[SF_SPELL_FIRE_BALL], game.power_ticks > 0));
        }
        inv.shop = NULL;
        game_player_stats(&game, NULL);
        fprintf(stderr, "op %c%d: %s  gold %d bag %d atk %d def %d\n", *c, n, ok ? "ok" : "refused",
                (int)game.gold, inv.bag_count, (int)inv.atk, (int)inv.def);
        while (*c && *c != ',') c++;
        if (*c == ',') c++;
    }
    if (crop_mode && save_out && game_save(&game, save_path, save_out) != 0)
        fprintf(stderr, "cannot write save %s\n", save_out);
    if (crop_mode && crop_shop >= 0 && crop_shop < MAX_SHOPS) {
        inv.shop = &game.shops[crop_shop];
        inv.open = 1;
    }
    if (crop_mode && crop_store) {
        inv.store_wh = crop_wh;
        inv.store_open = inv.open = 1;
        int stored = 0;
        for (int i = 0; i < inv.bag_count; i++) stored += inv.bag_at[i].list >= STORE_LIST0;
        fprintf(stderr, "storage: %d items\n", stored);
    }
    double px_f = (double)px, py_f = (double)py;

    int panim = P_ANIM_IDLE;
    int aim_enemy = -1; /* enemy the bowgun aims at, -1 = straight ahead */
    float panim_t = 0.0f;
    int php = 100, pmax_hp = 100, kills = 0;
    game.php = &php;
    game.php_max = &pmax_hp;
    (void)save_hp_max;
    inv.eff = game.eff;
    inv.aff = game.aff;
    inv.ps = &game.ps;
    inv.store_ok = game.globals.exstrg;
    if (!inv.hero[0]) snprintf(inv.hero, sizeof inv.hero, "Player");
    game_player_stats(&game, NULL);
    if (game.eff[SF_PS_HP_MAX] > 0) php = pmax_hp = game.eff[SF_PS_HP_MAX];
    game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX]; /* a load resumes at full MP */
    int sel_spell = game_first_spell(&game); /* what a right click casts */
    int32_t cast_tx = 0, cast_ty = 0;
    inv.sheet_open = crop_sheet;
    inv.magic_open = crop_magic;
    inv.special_open = crop_special;
    inv.magic_drag = -1;
    int patk_hit = 0;
    uint32_t weapon_layer = 0;
    float regen_t = 0.0f;
    float ai_acc = 0.0f; /* time owed to the enemy tick */
    int dead = 0, respawn = 0; /* the player fell: the world waits for a click */
    int menu_open = 0, video_dirty = 0;
    int want_save = 0;         /* 1 = save now, 2 = save and then quit */
    char own_save[1024] = "";  /* where F5 writes without --save-out */
    char saved_name[1024] = "";
    float saved_t = 0.0f;      /* the F5 notice stays this long */
    int saved_ok = 0;
    if (save_path) {
        const char *base = strrchr(save_path, '/');
        base = base ? base + 1 : save_path;
        if (!strncmp(base, "opensf", 6)) snprintf(own_save, sizeof own_save, "%s", save_path);
    }

    sf_audio au;
    audio_init(&au, cfg.bgm_vol, cfg.sfx_vol);
    game.au = &au;
    au.vol_open = crop_vol;

    sf_camera cam;
    video_cfg video = { 0, 0, 2 };
    { /* the original's own settings first; OpenSF's file, when there, overrides them */
        char cfgp[1024];
        sf_sfcfg sc;
        if (sf_path_ci(cfgp, sizeof cfgp, gamedir, "SFlare.Cfg") && sf_sfcfg_load(&sc, cfgp) == 0) {
            g_opt.objects = sc.fade_occluders;
            g_opt.shadow = sc.shadow_trans;
            g_opt.darkness = sc.darkness;
            g_opt.range = sc.click_range;
            if (opt_prio_ok(sc.click_priority))
                for (int i = 0; i < 5; i++) g_opt.prio[i] = sc.click_priority[i];
            if (!crop_mode) {
                au.sfx_vol = sf_sfcfg_gain(sc.sfx_volume);
                au.bgm_vol = sf_sfcfg_gain(sc.bgm_volume);
            }
        }
    }
    if (!crop_mode) video_load(&video, &au.sfx_vol, &au.bgm_vol);
    sf_blit_options(g_opt.shadow, g_opt.objects);
    SCREEN_W = crop_width >= 640 && crop_width <= 1920 ? crop_width : ASPECT_W[video.aspect];
    sf_cam_init(&cam, SCREEN_W, SCREEN_H, cfg.camera_smooth);
    int map_pw0 = world.map.gnd.w * world.map.gnd.chip_w;
    int map_ph0 = world.map.gnd.h * world.map.gnd.chip_h;
    sf_cam_snap(&cam, (px_f - py_f) * 0.15, (px_f + py_f) * 0.10, map_pw0, map_ph0);

    if (crop_mode) {
        uint32_t *fb = malloc(sizeof(uint32_t) * SCREEN_W * SCREEN_H);
        sf_surface s = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
        inv.gold = game.gold;
        inv.exp_pm = game_exp_pm(&game);
        if (crop_mx >= 0 && crop_my >= 0) {
            if (crop_hold) {
                ui_mouse_click(&game, &inv, &au_off, &cfg.ui, &i18n, &s, items.has_hud,
                               &php, pmax_hp, crop_mx, crop_my, SDL_BUTTON_LEFT, 100);
            } else if (crop_dbl) {
                ui_mouse_click(&game, &inv, &au_off, &cfg.ui, &i18n, &s, items.has_hud,
                               &php, pmax_hp, crop_mx, crop_my, SDL_BUTTON_LEFT, 100);
                ui_mouse_click(&game, &inv, &au_off, &cfg.ui, &i18n, &s, items.has_hud,
                               &php, pmax_hp, crop_mx, crop_my, SDL_BUTTON_LEFT, 150);
            }
            if (!inv.held) inv.tip_rest = 10;
        }
        game_show(&game, sel_spell, 1);
        if (crop_gate) {
            for (int i = 0; i < SF_SCR_NWARP; i++) game.globals.warp[i] = 1;
            game_open_gate(&game);
        }
        g_compass.t = crop_compass;
        g_compass.menu = crop_menu;
        render_frame(&s, &world, &items, &pl, &inv, px, py, pdir, panim, 0, weapon_layer, php, pmax_hp,
                     NULL, 0, 0, sf_cam_ix(&cam), sf_cam_iy(&cam), 1, 0, 0.0f,
                     &au, &cfg.ui, &i18n, &dlg, 0, -1, crop_mx, crop_my, &game.partner);
        if (crop_map) { /* the automap after revealing around the player */
            game_map_reveal(&game, px, py);
            game.map_open = 1;
            draw_automap(&s, &game, px, py);
            fprintf(stderr, "map: scenario %d, mask %dx%d, %s, picture %s\n", (int)game.mask_scen,
                    game.mask.w, game.mask.h, game.vanilla_masks ? "game masks" : "own masks",
                    game.has_map_pic ? "yes" : "no");
        }
        if (crop_staff >= 0) {
            staff_start(gamedir);
            if (g_win.staff_t >= 0) g_win.staff_t = crop_staff;
            fprintf(stderr, "staff: %d lines\n", g_win.staff_n);
            draw_staff(&s, items.has_hud ? HUD_H : 0);
        }
        if (crop_missions) {
            int shown = 0;
            missions_open(&game);
            g_win.mis_page = crop_mission >= MIS_PER_PAGE;
            if (mission_state(&game, crop_mission)) g_win.mis_sel = crop_mission;
            for (int i = 0; i < SF_SCR_NQUEST; i++) shown += mission_state(&game, i) != 0;
            fprintf(stderr, "missions: %d listed\n", shown);
        }
        if (crop_help >= 0) {
            help_open(&game);
            g_win.help_page = crop_help % HELP_PAGES;
        }
        draw_windows(&s, &game, &pl, weapon_layer);
        if (g_game_ui) draw_compass(&s, &items, localized_area(&world, &i18n));
        draw_rain(&s, &game);
        draw_card_game(&s, &game);
        draw_visual(&s, &game);
        if (crop_menu) {
            int val = 0;
            video_cfg v = { 0, 0, 2 };
            menu_walk(&s, &i18n, &v, au.sfx_vol, au.bgm_vol, -1, -1, &val);
        }
        SDL_Surface *surf = SDL_CreateSurfaceFrom(SCREEN_W, SCREEN_H, SDL_PIXELFORMAT_ARGB8888,
                                                  fb, SCREEN_W * 4);
        int ok = surf && SDL_SavePNG(surf, crop_out);
        SDL_DestroySurface(surf);
        free(fb);
        game_script_stop(&game);
        world_free(&world);
        item_bank_free(&items);
        free_char(&pl);
        sf_i18n_free(&i18n);
        return ok ? 0 : 1;
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            fprintf(stderr, "%s\n", SDL_GetError());
            game_script_stop(&game);
            world_free(&world);
            item_bank_free(&items);
            free_char(&pl);
            sf_i18n_free(&i18n);
            return 1;
        }
    }
    audio_open(&au, gamedir, bgm_idx);

    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_CreateWindowAndRenderer("sfplay", SCREEN_W * video.scale, SCREEN_H * video.scale,
                                SDL_WINDOW_RESIZABLE, &win, &ren);
    if (video.full) SDL_SetWindowFullscreen(win, true);
    SDL_SetRenderLogicalPresentation(ren, SCREEN_W, SCREEN_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(ren, cfg.target_fps == 0 ? 1 : 0);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    uint32_t *fb = malloc(sizeof(uint32_t) * SCREEN_W * SCREEN_H);

    sf_wp path[MAX_PATH];
    int path_n = 0, path_i = 0;
    int run_toggle = 0, show_objs = 1, show_judge = 0;
    int lmb_down = 0;
    int hover_kind = 0, hover_idx = -1, pickup_drop_idx = -1;
    float repath_cd = 0.0f, elapsed = 0.0f, fps_disp = 60.0f;

    int scen_idx = 1;
    for (int i = 0; i < NUM_SCENARIOS; i++)
        if (ci_eq(target, SCENARIO_LIST[i])) scen_idx = i;

    uint64_t prev_ns = SDL_GetTicksNS();
    game.map_persist = 1; /* past the headless paths: explored maps get saved */
    for (;;) {
        uint64_t now_ns = SDL_GetTicksNS();
        float dt = (float)(now_ns - prev_ns) / 1e9f;
        prev_ns = now_ns;
        if (dt > 0.0001f) {
            float inst_fps = 1.0f / dt;
            fps_disp += (inst_fps - fps_disp) * 0.08f;
        }
        if (dt > 0.05f) dt = 0.05f;
        elapsed += dt;
        if (repath_cd > 0.0f) repath_cd -= dt;

        int cam_x = sf_cam_ix(&cam), cam_y = sf_cam_iy(&cam);

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) goto done;
            if (game.vis_len >= 0) { /* a full-screen picture takes every input */
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                    (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat))
                    game.vis_click = 1;
                continue;
            }
            if (game.card_on) { /* HIT and STAND, the table's only controls */
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) {
                    float lx, ly;
                    SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                    int cx = (int)lx - (SCREEN_W - 640) / 2, cy = (int)ly - (SCREEN_H - 480) / 2;
                    if (cy > CARD_BTN_Y && cy < CARD_BTN_Y + CARD_BTN_H) {
                        if (cx > CARD_HIT_X && cx < CARD_HIT_X + CARD_BTN_W) game.card_click = 1;
                        if (cx > CARD_STAND_X && cx < CARD_STAND_X + CARD_BTN_W) game.card_click = 2;
                    }
                }
                continue;
            }
            if (menu_open) {
                if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) menu_open = 0;
                int down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                int drag = ev.type == SDL_EVENT_MOUSE_MOTION && (ev.motion.state & SDL_BUTTON_LMASK);
                if (!down && !drag) continue;
                float lx, ly;
                SDL_RenderCoordinatesFromWindow(ren, down ? ev.button.x : ev.motion.x,
                                                down ? ev.button.y : ev.motion.y, &lx, &ly);
                int val = 0;
                int row = menu_walk(NULL, &i18n, &video, au.sfx_vol, au.bgm_vol,
                                    (int)lx, (int)ly, &val);
                if (row == MR_SFX) audio_set_sfx_vol(&au, val / 100.0f);
                if (row == MR_BGM) audio_set_bgm_vol(&au, val / 100.0f);
                if (!down) continue;
                if (row == MR_SCREEN) { video.full = val; video_dirty = 1; }
                if (row == MR_ASPECT) { video.aspect = val; video_dirty = 1; }
                if (row == MR_SIZE) { video.scale = val + 1; video.full = 0; video_dirty = 1; }
                if (row == MR_OBJECTS) g_opt.objects = !val;
                if (row == MR_SHADOW) g_opt.shadow = !val;
                if (row == MR_DARK) g_opt.darkness = !val;
                if (row == MR_RANGE) g_opt.range = val;
                if (row == MR_PRIO) opt_prio_click(&g_opt, val);
                sf_blit_options(g_opt.shadow, g_opt.objects);
                if (row == MR_RESUME) menu_open = 0;
                if (row == MR_MISSIONS) { menu_open = 0; missions_open(&game); }
                if (row == MR_HELP) { menu_open = 0; help_open(&game); }
                if (row == MR_MAP) {
                    menu_open = 0;
                    game.map_open ^= 1;
                    if (game.map_open) inv.open = inv.sheet_open = 0;
                }
                if (row == MR_SAVE) { want_save = 1; menu_open = 0; }
                if (row == MR_SAVE_EXIT) want_save = 2;
                if (row == MR_EXIT) goto done;
                continue;
            }
            if (dead) {
                if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) goto done;
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                    (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat &&
                     (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_SPACE)))
                    respawn = 1;
                continue;
            }
            if (g_win.missions || g_win.help) { /* the two windows: every key, clicks above the bar */
                if (ev.type == SDL_EVENT_KEY_DOWN) {
                    if (!ev.key.repeat) win_key(&game, ev.key.key);
                    continue;
                }
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    float lx, ly;
                    SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                    if (win_click(&game, (int)lx, (int)ly, ev.button.button == SDL_BUTTON_LEFT))
                        continue;
                }
            }
            if (ev.type == SDL_EVENT_KEY_DOWN) {
                SDL_Keycode key = ev.key.key;
                if (key == SDLK_ESCAPE) {
                    if (dlg.open) { dlg_back_out(&game); continue; }
                    if (au.vol_open) { au.vol_open = 0; au.vol_drag = 0; continue; }
                    if (inv.shop) { shop_return_held(&inv); inv.shop = NULL; inv.open = 0; continue; }
                    if (inv.store_open) { inv.store_open = 0; continue; }
                    if (inv.open) { inv.open = 0; continue; }
                    if (inv.sheet_open) { inv.sheet_open = 0; continue; }
                    if (inv.magic_open) { inv.magic_open = 0; continue; }
                    if (inv.special_open) { inv.special_open = 0; continue; }
                    menu_open = 1;
                    continue;
                }
                if (dlg.open) {
                    if (dlg.nitems > 0 && (key == SDLK_UP || key == SDLK_W))
                        dlg.sel = (dlg.sel + dlg.nitems - 1) % dlg.nitems;
                    if (dlg.nitems > 0 && (key == SDLK_DOWN || key == SDLK_S))
                        dlg.sel = (dlg.sel + 1) % dlg.nitems;
                    if ((key == SDLK_SPACE || key == SDLK_RETURN || key == SDLK_KP_ENTER) &&
                        !ev.key.repeat)
                        dlg_advance(&game, &cfg.ui, dlg.nitems > 0 ? dlg.sel : -1);
                    continue;
                }
                if (inv.shop && (key == SDLK_UP || key == SDLK_DOWN)) {
                    shop_scroll_by(&inv, &cfg.ui, key == SDLK_UP ? -1 : 1);
                    continue;
                }
                if (inv.open && !inv.shop && (key == SDLK_PAGEUP || key == SDLK_PAGEDOWN)) {
                    inv_scroll_by(&inv, &cfg.ui, key == SDLK_PAGEUP ? -5 : 5);
                    continue;
                }
                if (key == SDLK_I && !ev.key.repeat && !inv.shop) inv.open ^= 1;
                if (key == SDLK_S && !ev.key.repeat) { /* the manual's keys */
                    inv.sheet_open ^= 1;
                    inv.magic_open = 0;
                }
                if (key == SDLK_M && !ev.key.repeat && !inv.shop) { /* STATUS's other tab */
                    inv.magic_open ^= 1;
                    inv.sheet_open = 0;
                    if (inv.magic_open) game.map_open = 0;
                }
                if (key == SDLK_X && !ev.key.repeat && !inv.shop) { /* in the item window's place */
                    inv.special_open ^= 1;
                    inv.open = 0;
                }
                if (key == SDLK_P && !ev.key.repeat) game_power_on(&game);
                for (int k = 0; k < BELT_W * BELT_H && !ev.key.repeat && !inv.shop; k++)
                    if (key == (SDL_Keycode)(SDLK_1 + k)) belt_use(&inv, &au, &php, pmax_hp, k);
                if (key == SDLK_N && !ev.key.repeat) {
                    game.map_open ^= 1;
                    if (game.map_open) inv.open = inv.sheet_open = inv.magic_open = inv.special_open = 0;
                }
                if (key == SDLK_Q && !ev.key.repeat) missions_open(&game);
                if (key == SDLK_H && !ev.key.repeat) help_open(&game);
                if (key == SDLK_SCROLLLOCK && !ev.key.repeat) staff_start(gamedir);
                if (game.map_open && (key == SDLK_RETURN || key == SDLK_KP_ENTER))
                    game.map_sx = game.map_sy = 0; /* back over the player */
                if (key == SDLK_V && !ev.key.repeat) { au.vol_open ^= 1; au.vol_drag = 0; }
                if (key == SDLK_F10 && !ev.key.repeat) audio_toggle_mute(&au); /* OpenSF extras: */
                if (key == SDLK_F12 && !ev.key.repeat) want_save = 1;
                /* F1..F8: the eight spell quick slots; F9: the plain attack. */
                static const SDL_Keycode QUICK_KEYS[SF_PSTAT_NQUICK] = {
                    SDLK_F1, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8 };
                if (key == SDLK_F9 && !ev.key.repeat) sel_spell = -1;
                for (int q = 0; q < SF_PSTAT_NQUICK && !ev.key.repeat; q++)
                    if (key == QUICK_KEYS[q] && game_spell_ok(&game, game.ps.quick[q]))
                        sel_spell = game.ps.quick[q]; /* the bar's bigger icon is all the engine shows */
                if (key == SDLK_MINUS) audio_set_bgm_vol(&au, au.bgm_vol - 0.05f);
                if (key == SDLK_EQUALS) audio_set_bgm_vol(&au, au.bgm_vol + 0.05f);

                if (au.vol_open) {
                    if (key == SDLK_UP) au.vol_sel = (au.vol_sel + 2) % 3;
                    if (key == SDLK_DOWN) au.vol_sel = (au.vol_sel + 1) % 3;
                    if (key == SDLK_LEFT) {
                        if (au.vol_sel == 0) audio_set_bgm_vol(&au, au.bgm_vol - 0.05f);
                        else if (au.vol_sel == 1) audio_set_sfx_vol(&au, au.sfx_vol - 0.05f);
                        else audio_toggle_mute(&au);
                    }
                    if (key == SDLK_RIGHT) {
                        if (au.vol_sel == 0) audio_set_bgm_vol(&au, au.bgm_vol + 0.05f);
                        else if (au.vol_sel == 1) {
                            audio_set_sfx_vol(&au, au.sfx_vol + 0.05f);
                            audio_play_sfx(&au, 0x37, 0.6f);
                        } else audio_toggle_mute(&au);
                    }
                    continue;
                }

                if (key == SDLK_J) show_judge ^= 1;
                if (key == SDLK_O) show_objs ^= 1;
                if (key == SDLK_R) run_toggle ^= 1;
                if (key == SDLK_F11 && !ev.key.repeat)
                    audio_load_bgm(&au, gamedir, (au.bgm_index + 1) % 7);
                if ((key == SDLK_PAGEDOWN || key == SDLK_PAGEUP) && !ev.key.repeat && !inv.open) {
                    int next = (scen_idx + (key == SDLK_PAGEDOWN ? 1 : NUM_SCENARIOS - 1)) %
                               NUM_SCENARIOS;
                    int nbgm = au.bgm_index;
                    if (game_load_world(&game, gamedir, SCENARIO_LIST[next], 0,
                                        &px, &py, &pdir, &nbgm) == 0) {
                        px_f = (double)px; py_f = (double)py;
                        scen_idx = next;
                        path_n = path_i = 0;
                        pickup_drop_idx = -1;
                        talk_npc_idx = -1;
                        use_obj_idx = -1;
                        if (nbgm != au.bgm_index) audio_load_bgm(&au, gamedir, nbgm);
                        sf_cam_snap(&cam, (px_f - py_f) * 0.15, (px_f + py_f) * 0.10,
                                    world.map.gnd.w * world.map.gnd.chip_w,
                                    world.map.gnd.h * world.map.gnd.chip_h);
                    }
                }
                if (key == SDLK_B && !ev.key.repeat) { /* lay a mine */
                    game.px = px;
                    game.py = py;
                    if (game_lay_mine(&game)) audio_play_sfx(&au, 0x37, 0.6f);
                }
                if (key == SDLK_HOME && !ev.key.repeat) { /* debug: cycle the weapon layer */
                    weapon_layer = weapon_layer >= 18 ? 0 : (weapon_layer < 12 ? 12 : weapon_layer + 1);
                    audio_play_sfx(&au, 0x37, 0.6f);
                }
                if (key == SDLK_SPACE && !ev.key.repeat) /* the companion's Active/Inactive */
                    game.partner.passive ^= 1;
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                float lx = ev.button.x, ly = ev.button.y;
                SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                int mx = (int)lx, my = (int)ly;
                if (dlg.open) {
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        int hit = dlg_walk(NULL, &dlg, &cfg.ui, &i18n, mx, my, -1);
                        if (hit == GATE_PREV || hit == GATE_NEXT) { /* turn the page */
                            int to = (dlg.sel / GATE_PER + (hit == GATE_NEXT ? 1 : -1)) * GATE_PER;
                            dlg.sel = to < 0 ? 0 : to >= dlg.nitems - 1 ? dlg.nitems - 2 : to;
                        } else {
                            dlg_advance(&game, &cfg.ui, hit);
                        }
                    }
                    continue;
                }
                if (inv.shop) { /* the shop window takes every click */
                    sf_surface screen = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
                    ui_mouse_click(&game, &inv, &au, &cfg.ui, &i18n, &screen, items.has_hud,
                                   &php, pmax_hp, mx, my, ev.button.button, SDL_GetTicks());
                    continue;
                }
                if (items.has_hud && ev.button.button == SDL_BUTTON_LEFT &&
                    pt_in(mx - (SCREEN_W - 640) / 2, my, 584, SCREEN_H - HUD_H - 14, 56, 20)) {
                    menu_open = 1; /* the bar's MENU */
                    continue;
                }
                if (items.has_hud && ev.button.button == SDL_BUTTON_LEFT) {
                    /* the bar's Magic/Attack menu, then its power button */
                    int pick = magic_bar_walk(NULL, &inv, mx, my);
                    if (pick >= 0) {
                        int to = pick == SF_PSTAT_NQUICK ? -1 : game.ps.quick[pick];
                        if (to != sel_spell) audio_play_sfx(&au, 0x3a, 0.7f);
                        sel_spell = inv.sel_spell = to;
                    }
                    if (pick != -1) continue;
                    if (pt_in(mx - (SCREEN_W - 640) / 2, my, 25, 408, 34, 23) && game_power_on(&game)) {
                        audio_play_sfx(&au, 0x3a, 0.7f);
                        continue;
                    }
                }
                if (ev.button.button == SDL_BUTTON_LEFT && handle_volume_click(&au, &cfg.ui, &i18n, mx, my))
                    continue;
                {
                    sf_surface screen = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
                    if (ui_mouse_click(&game, &inv, &au, &cfg.ui, &i18n, &screen, items.has_hud,
                                       &php, pmax_hp, mx, my, ev.button.button, SDL_GetTicks()))
                        continue;
                }
                if ((inv.sheet_open || inv.magic_open) && mx < 320 && my < 416) continue;
                if (game.map_open && mx < 320 && my < 416) continue;
                if (items.has_hud && my >= SCREEN_H - HUD_H) { /* the bar is not ground */
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        if (pt_in(mx - (SCREEN_W - 640) / 2, my, 590, SCREEN_H - HUD_H + 16, 46, 22)) {
                            inv.open ^= 1; /* the bar's ITEM */
                        } else if (pt_in(mx - (SCREEN_W - 640) / 2, my, 530, SCREEN_H - HUD_H + 2, 56, 18)) {
                            inv.sheet_open ^= 1; /* the bar's STATUS */
                            inv.magic_open = 0;
                        } else if (pt_in(mx - (SCREEN_W - 640) / 2, my, 360, SCREEN_H - 32, 32, 16)) {
                            run_toggle = 1;
                        } else if (pt_in(mx - (SCREEN_W - 640) / 2, my, 368, SCREEN_H - 16, 32, 16)) {
                            run_toggle = 0;
                        }
                    }
                    continue;
                }
                int32_t gx, gy;
                sf_obl_pixel_to_world(cam_x + mx, cam_y + my, &gx, &gy);
                if (inv.held) {
                    if (ev.button.button == SDL_BUTTON_LEFT && !inv.held_shop) {
                        static const int8_t DIR_STEP[8][2] = {
                            { 1, 1 }, { 1, 0 }, { 1, -1 }, { 0, -1 },
                            { -1, -1 }, { -1, 0 }, { -1, 1 }, { 0, 1 },
                        };
                        int d = (gx != px || gy != py) ? sf_world_dir8(gx - px, gy - py) : (pdir & 7);
                        int32_t dx = px + DIR_STEP[d][0] * 200;
                        int32_t dy = py + DIR_STEP[d][1] * 200;
                        int slot = world_spawn_drop(&world, &items, inv.held, dx, dy);
                        if (slot >= 0) {
                            world.drops[slot].st = inv.held_st;
                            if (inv.held->cat == SF_ITEM_MISC && inv.held->id == 0)
                                world.drops[slot].amount = inv.held_st.amount;
                            audio_play_sfx(&au, item_move_sfx(inv.held, 2), 0.7f);
                            inv.held = NULL;
                            inv.held_shop = NULL;
                        }
                    }
                    continue;
                }
                const bool *kst = SDL_GetKeyboardState(NULL);
                if (ev.button.button == SDL_BUTTON_LEFT && panim != P_ANIM_ATK &&
                    (kst[SDL_SCANCODE_LSHIFT] || kst[SDL_SCANCODE_RSHIFT])) {
                    /* SHIFT + left click: attack in place, toward the click */
                    if (gx != px || gy != py) pdir = sf_world_dir8(gx - px, gy - py);
                    aim_enemy = -1;
                    panim = P_ANIM_ATK;
                    panim_t = 0.0f;
                    patk_hit = 0;
                    path_n = path_i = 0;
                    audio_play_sfx(&au, 0x16, 0.7f);
                    continue;
                }
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    find_hover(&world, cam_x, cam_y, mx, my, &hover_kind, &hover_idx);
                    talk_npc_idx = -1;
                    use_obj_idx = -1;
                    if (hover_kind == 3 && hover_idx >= 0 && world.sobjs[hover_idx].usable) {
                        pickup_drop_idx = -1;
                        const sobj_t *ho = &world.sobjs[hover_idx];
                        double dx = (double)ho->x - px_f, dy = (double)ho->y - py_f;
                        if (dx * dx + dy * dy <= TALK_RANGE * TALK_RANGE) {
                            if (panim != P_ANIM_ATK && game_check_obj(&game, hover_idx)) {
                                if (ho->x != px || ho->y != py)
                                    pdir = sf_world_dir8(ho->x - px, ho->y - py);
                                path_n = path_i = 0;
                                audio_play_sfx(&au, 0x37, 0.6f);
                            }
                        } else if (panim != P_ANIM_ATK) {
                            use_obj_idx = hover_idx;
                            path_n = sf_nav_find_path(&world.nav, px, py, ho->x, ho->y, path, MAX_PATH);
                            path_i = 0;
                            repath_cd = 0.1f;
                        }
                    } else if (hover_kind == 2 && hover_idx >= 0) {
                        pickup_drop_idx = -1;
                        const npc_t *hn = &world.npcs[hover_idx];
                        double dx = (double)hn->x - px_f, dy = (double)hn->y - py_f;
                        if (dx * dx + dy * dy <= TALK_RANGE * TALK_RANGE) {
                            if (panim != P_ANIM_ATK && game_check_npc(&game, hover_idx)) {
                                if (hn->x != px || hn->y != py)
                                    pdir = sf_world_dir8(hn->x - px, hn->y - py);
                                path_n = path_i = 0;
                                audio_play_sfx(&au, 0x37, 0.6f);
                            }
                        } else if (panim != P_ANIM_ATK) {
                            talk_npc_idx = hover_idx;
                            path_n = sf_nav_find_path(&world.nav, px, py, hn->x, hn->y, path, MAX_PATH);
                            path_i = 0;
                            repath_cd = 0.1f;
                        }
                    } else if (hover_kind == 4 && hover_idx >= 0) {
                        drop_t *hd = &world.drops[hover_idx];
                        double dx = (double)hd->x - px_f, dy = (double)hd->y - py_f;
                        if (dx * dx + dy * dy <= 220.0 * 220.0) {
                            if (game_pickup(&game, hd)) audio_play_sfx(&au, 0x37, 0.7f);
                            pickup_drop_idx = -1;
                        } else if (panim != P_ANIM_ATK) {
                            pickup_drop_idx = hover_idx;
                            path_n = sf_nav_find_path(&world.nav, px, py, hd->x, hd->y, path, MAX_PATH);
                            path_i = 0;
                            repath_cd = 0.1f;
                        }
                    } else if (hover_kind == 1 && hover_idx >= 0) {
                        pickup_drop_idx = -1;
                        const enemy_t *he = &world.enemies[hover_idx];
                        double dx = (double)he->x - px_f, dy = (double)he->y - py_f;
                        double reach = game_has_bowgun(&game) ? SF_MISSILE_RANGE : 260.0;
                        if (dx * dx + dy * dy <= reach * reach && panim != P_ANIM_ATK) {
                            aim_enemy = hover_idx;
                            if (he->x != px || he->y != py)
                                pdir = sf_world_dir8(he->x - px, he->y - py);
                            panim = P_ANIM_ATK;
                            panim_t = 0.0f;
                            patk_hit = 0;
                            path_n = path_i = 0;
                            audio_play_sfx(&au, 0x16, 0.7f);
                        } else if (panim != P_ANIM_ATK) {
                            path_n = sf_nav_find_path(&world.nav, px, py, he->x, he->y, path, MAX_PATH);
                            path_i = 0;
                            repath_cd = 0.1f;
                        }
                    } else {
                        pickup_drop_idx = -1;
                        lmb_down = 1;
                        if (panim != P_ANIM_ATK) {
                            path_n = sf_nav_find_path(&world.nav, px, py, gx, gy, path, MAX_PATH);
                            path_i = 0;
                            repath_cd = 0.1f;
                        }
                    }
                } else if (ev.button.button == SDL_BUTTON_RIGHT && panim != P_ANIM_ATK &&
                           panim != P_ANIM_CAST && sel_spell >= 0) {
                    /* The selected spell, at the enemy under the cursor or the ground. */
                    int cost = game_spell_cost(&game, sel_spell, NULL);
                    find_hover(&world, cam_x, cam_y, mx, my, &hover_kind, &hover_idx);
                    cast_tx = gx;
                    cast_ty = gy;
                    if (hover_kind == 1 && hover_idx >= 0) {
                        cast_tx = world.enemies[hover_idx].x;
                        cast_ty = world.enemies[hover_idx].y;
                    }
                    if (cost < 0 || game.eff[SF_PS_MP] < cost || pl.caf.nanims <= P_ANIM_CAST) {
                        audio_play_sfx(&au, 0x37, 0.4f); /* not enough MP */
                    } else {
                        if (cast_tx != px || cast_ty != py)
                            pdir = sf_world_dir8(cast_tx - px, cast_ty - py);
                        panim = P_ANIM_CAST;
                        panim_t = 0.0f;
                        patk_hit = 0;
                        path_n = path_i = 0;
                    }
                } else if (ev.button.button == SDL_BUTTON_RIGHT && panim != P_ANIM_ATK) {
                    if (gx != px || gy != py) pdir = sf_world_dir8(gx - px, gy - py);
                    panim = P_ANIM_ATK;
                    panim_t = 0.0f;
                    patk_hit = 0;
                    path_n = path_i = 0;
                    audio_play_sfx(&au, 0x16, 0.7f);
                }
            }
            if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
                float wx, wy;
                SDL_RenderCoordinatesFromWindow(ren, ev.wheel.mouse_x, ev.wheel.mouse_y, &wx, &wy);
                if (inv.shop && wx < SCREEN_W / 2.0f)
                    shop_scroll_by(&inv, &cfg.ui, ev.wheel.y > 0 ? -3 : 3);
                else if (inv.open)
                    inv_scroll_by(&inv, &cfg.ui, ev.wheel.y > 0 ? -3 : 3);
            }
            if (ev.type == SDL_EVENT_MOUSE_MOTION && au.vol_drag) {
                float lx = ev.motion.x, ly = ev.motion.y;
                SDL_RenderCoordinatesFromWindow(ren, ev.motion.x, ev.motion.y, &lx, &ly);
                sf_ui_rect pan = sf_ui_resolve(&cfg.ui, "vol_panel", SCREEN_W, SCREEN_H, 188, 88);
                int sld_x, sld_w, bgm_y, sfx_y, mute_y;
                vol_panel_geom(&pan, &sld_x, &sld_w, &bgm_y, &sfx_y, &mute_y);
                float v = (lx - (float)sld_x) / (float)sld_w;
                if (au.vol_drag == 1) audio_set_bgm_vol(&au, v);
                else if (au.vol_drag == 2) audio_set_sfx_vol(&au, v);
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT) {
                float lx = ev.button.x, ly = ev.button.y;
                SDL_RenderCoordinatesFromWindow(ren, ev.button.x, ev.button.y, &lx, &ly);
                magic_drop(&inv, &game.ps, &au, (int)lx, (int)ly);
                lmb_down = 0;
                au.vol_drag = 0;
            }
        }
        if (inv.open) inv.special_open = 0; /* one window a side */
        if (!inv.magic_open) inv.magic_drag = -1;

        const bool *ks = SDL_GetKeyboardState(NULL);
        /* R switches walk/run; CTRL held runs while walking (the manual). */
        int running = run_toggle || ks[SDL_SCANCODE_LCTRL] || ks[SDL_SCANCODE_RCTRL];
        inv.running = running;

        if (want_save) {
            /* Only ever over our own files: the one this game was
             * started from or has already written, else a new name. */
            const char *out = save_out ? save_out : own_save;
            if (!out[0]) {
                for (int n = 1; n < 100; n++) {
                    if (n == 1) snprintf(own_save, sizeof own_save, "opensf.Ssv");
                    else snprintf(own_save, sizeof own_save, "opensf-%d.Ssv", n);
                    FILE *f = fopen(own_save, "rb");
                    if (!f) break;
                    fclose(f);
                    own_save[0] = '\0';
                }
            }
            saved_t = 2.5f;
            saved_ok = out[0] && game_save(&game, save_path, out) == 0;
            if (saved_ok) {
                snprintf(saved_name, sizeof saved_name, "%s", out);
                fprintf(stderr, "saved to %s\n", out);
                audio_play_sfx(&au, 0x37, 0.7f);
            } else {
                fprintf(stderr, "cannot write save %s\n", out);
            }
            if (want_save == 2 && saved_ok) goto done;
            want_save = 0;
        }
        if (video_dirty) {
            video_dirty = 0;
            int w = ASPECT_W[video.aspect];
            uint32_t *nfb = malloc(sizeof(uint32_t) * (size_t)w * SCREEN_H);
            SDL_Texture *ntex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                                  SDL_TEXTUREACCESS_STREAMING, w, SCREEN_H);
            if (nfb && ntex) {
                SDL_SetTextureScaleMode(ntex, SDL_SCALEMODE_NEAREST);
                free(fb);
                SDL_DestroyTexture(tex);
                fb = nfb;
                tex = ntex;
                SCREEN_W = w;
                SDL_SetRenderLogicalPresentation(ren, SCREEN_W, SCREEN_H,
                                                 SDL_LOGICAL_PRESENTATION_LETTERBOX);
                SDL_SetWindowFullscreen(win, video.full != 0);
                if (!video.full)
                    SDL_SetWindowSize(win, SCREEN_W * video.scale, SCREEN_H * video.scale);
                sf_cam_init(&cam, SCREEN_W, SCREEN_H, cfg.camera_smooth);
                sf_cam_snap(&cam, (px_f - py_f) * 0.15, (px_f + py_f) * 0.10,
                            world.map.gnd.w * world.map.gnd.chip_w,
                            world.map.gnd.h * world.map.gnd.chip_h);
            } else {
                free(nfb);
                if (ntex) SDL_DestroyTexture(ntex);
            }
        }

        /* Stand-in for the game's death sequence, which is not studied yet:
         * back to this scenario's entrance with full HP. */
        if (game.vis_len >= 0 || game.card_on) { /* pictures and cards: the world waits */
            game.vis_acc += dt;
            for (int n = 0; game.vis_acc >= 0.033f && n < 4; n++) {
                game.vis_acc -= 0.033f;
                if (game.vis_len >= 0) game_visual_tick(&game);
                else game_card_tick(&game);
            }
            dt = 0.0f;
            lmb_down = 0;
        }
        if (menu_open) { /* the world waits */
            dt = 0.0f;
            lmb_down = 0;
        }
        if (respawn) {
            char here[sizeof world.scenario_id];
            int nbgm = au.bgm_index;
            memcpy(here, world.scenario_id, sizeof here);
            respawn = 0;
            dead = 0;
            php = pmax_hp;
            if (game_load_world(&game, gamedir, here, 0, &px, &py, &pdir, &nbgm) == 0) {
                px_f = (double)px; py_f = (double)py;
                sf_cam_snap(&cam, (px_f - py_f) * 0.15, (px_f + py_f) * 0.10,
                            world.map.gnd.w * world.map.gnd.chip_w,
                            world.map.gnd.h * world.map.gnd.chip_h);
            }
            path_n = path_i = 0;
            pickup_drop_idx = -1;
            talk_npc_idx = -1;
            use_obj_idx = -1;
        }
        if (dead) {
            lmb_down = 0;
            path_n = path_i = 0;
            talk_npc_idx = use_obj_idx = pickup_drop_idx = -1;
            panim = P_ANIM_IDLE;
        }

        if (lmb_down && !au.vol_drag && repath_cd <= 0.0f && panim != P_ANIM_ATK) {
            float wx_m, wy_m, lx, ly;
            SDL_GetMouseState(&wx_m, &wy_m);
            SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
            int32_t gx, gy;
            sf_obl_pixel_to_world(cam_x + (int)lx, cam_y + (int)ly, &gx, &gy);
            path_n = sf_nav_find_path(&world.nav, px, py, gx, gy, path, MAX_PATH);
            path_i = 0;
            repath_cd = 0.1f;
        }

        float cur_mx = -1.0f, cur_my = -1.0f;
        {
            float wx_m, wy_m;
            SDL_GetMouseState(&wx_m, &wy_m);
            SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &cur_mx, &cur_my);
        }
        int sx_in = 0, sy_in = 0;
        win_yield(&game, dead);
        g_win.acc += dt;
        for (int n = 0; g_win.acc >= 0.033f && n < 4; n++) {
            g_win.acc -= 0.033f;
            win_tick();
            compass_tick(&items);
            int imx = (int)cur_mx, imy = (int)cur_my;
            const sf_item *hit = !inv.held && !au.vol_open && !dlg.open
                ? ui_hovered_item(SCREEN_W, SCREEN_H, &inv, &cfg.ui, imx, imy, NULL, NULL) : NULL;
            if (hit && imx == inv.tip_mx && imy == inv.tip_my) {
                inv.tip_rest++;
            } else {
                inv.tip_mx = imx;
                inv.tip_my = imy;
                inv.tip_rest = 0;
            }
        }
        game.map_acc += dt; /* the map window's clock: blink and scroll per 33 ms */
        for (int n = 0; game.map_acc >= 0.033f && n < 4; n++) {
            game.map_acc -= 0.033f;
            game.map_tick++;
            if (game.map_open) {
                game.map_sx += 16 * (ks[SDL_SCANCODE_RIGHT] - ks[SDL_SCANCODE_LEFT]);
                game.map_sy += 10 * (ks[SDL_SCANCODE_DOWN] - ks[SDL_SCANCODE_UP]);
            }
        }
        if (!au.vol_open && !dlg.open && !dead && !game.map_open) {
            sx_in = ks[SDL_SCANCODE_RIGHT] - ks[SDL_SCANCODE_LEFT]; /* OpenSF extra */
            sy_in = ks[SDL_SCANCODE_DOWN] - ks[SDL_SCANCODE_UP];
        }

        /* Increased-Power Mode puts walking and swinging on their top speed
         * step. OpenSF moves at one pace whatever the character's own steps
         * are, so the mode counts as the ratio between the two. */
        float pw_walk = 1.0f, pw_atk = 1.0f;
        if (game.power_ticks) {
            pw_walk = (float)sf_pstat_step_permille(0, SF_POWER_STEP) /
                      (float)sf_pstat_step_permille(0, game.walk_step);
            pw_atk = (float)sf_pstat_step_permille(1, SF_POWER_STEP) /
                     (float)sf_pstat_step_permille(1, game.atk_step);
        }
        if (panim == P_ANIM_CAST) {
            int cast_len = caf_len(&pl.caf, P_ANIM_CAST, pdir);
            float t0 = panim_t;
            panim_t += 24.0f * dt;
            if (!patk_hit && caf_blow(&pl.caf, P_ANIM_CAST, pdir, t0, panim_t, cast_len / 2.0f)) {
                patk_hit = 1;
                if (game_player_cast(&game, sel_spell, cast_tx, cast_ty, pdir, &php, pmax_hp))
                    audio_play_sfx(&au, 0x16, 0.6f);
            }
            if ((int)panim_t >= cast_len) {
                panim = P_ANIM_IDLE;
                panim_t = 0.0f;
            }
        } else if (panim == P_ANIM_ATK) {
            int atk_len = caf_len(&pl.caf, P_ANIM_ATK, pdir);
            float t0 = panim_t;
            panim_t += 24.0f * dt * pw_atk;
            if (caf_blow(&pl.caf, P_ANIM_ATK, pdir, t0, panim_t, 5.0f)) {
                patk_hit = 1;
                int hit_any = 0, killed_any = 0;
                if (game_has_bowgun(&game)) { /* the bowgun looses a bolt instead of sweeping */
                    game_fire_bolt(&game, aim_enemy, pdir);
                    audio_play_sfx(&au, 0x16, 0.6f);
                }
                for (int i = 0; i < MAX_ENEMIES && !game_has_bowgun(&game); i++) {
                    enemy_t *e = &world.enemies[i];
                    if (!e->active || e->state == ST_DEAD) continue;
                    double dx = (double)e->x - px_f, dy = (double)e->y - py_f;
                    double d = sqrt(dx * dx + dy * dy);
                    if (d <= 260.0) {
                        hit_any = 1;
                        if (game_strike(&game, e, dx, dy, d)) { kills++; killed_any = 1; }
                    }
                }
                if (hit_any) audio_play_sfx(&au, 0x13, 0.75f);
                if (killed_any) audio_play_sfx(&au, 0x17, 0.8f);
            }
            if ((int)panim_t >= atk_len) {
                panim = P_ANIM_IDLE;
                panim_t = 0.0f;
            }
        } else if (sx_in != 0 || sy_in != 0) {
            path_n = path_i = 0;
            talk_npc_idx = -1;
            use_obj_idx = -1;
            double wdx = sy_in * 150.0 + sx_in * 100.0;
            double wdy = sy_in * 150.0 - sx_in * 100.0;
            double spd = (running ? 720.0 : 420.0) * pw_walk;
            step_toward(&world.nav, &px_f, &py_f, px_f + wdx, py_f + wdy, spd * dt, &pdir);
            int next_anim = running ? P_ANIM_RUN : P_ANIM_WALK;
            if (panim != next_anim) { panim = next_anim; panim_t = 0.0f; }
            panim_t += (running ? 24.0f : 22.0f) * dt * pw_walk;
        } else if (path_i < path_n) {
            double spd = (running ? 720.0 : 420.0) * pw_walk;
            int rc = step_toward(&world.nav, &px_f, &py_f,
                                 (double)path[path_i].x, (double)path[path_i].y,
                                 spd * dt, &pdir);
            if (rc > 0) path_i++;
            else if (rc < 0) path_n = path_i = 0;
            int next_anim = running ? P_ANIM_RUN : P_ANIM_WALK;
            if (panim != next_anim) { panim = next_anim; panim_t = 0.0f; }
            panim_t += (running ? 24.0f : 22.0f) * dt * pw_walk;
        } else {
            if (panim != P_ANIM_IDLE) { panim = P_ANIM_IDLE; panim_t = 0.0f; }
            panim_t += 20.0f * dt;
        }
        px = (int32_t)llround(px_f);
        py = (int32_t)llround(py_f);

        if (pickup_drop_idx >= 0 && pickup_drop_idx < MAX_DROPS) {
            drop_t *td = &world.drops[pickup_drop_idx];
            if (!td->active) {
                pickup_drop_idx = -1;
            } else {
                double dx = (double)td->x - px_f, dy = (double)td->y - py_f;
                if (dx * dx + dy * dy <= 220.0 * 220.0) {
                    if (game_pickup(&game, td)) audio_play_sfx(&au, 0x37, 0.7f);
                    pickup_drop_idx = -1;
                    path_n = path_i = 0;
                }
            }
        }

        /* Walking up to an NPC: talk once in reach. NPCs often stand on blocked
         * cells (behind counters), so accept a wider reach when the path ends. */
        if (talk_npc_idx >= 0 && talk_npc_idx < MAX_NPCS) {
            const npc_t *tn = &world.npcs[talk_npc_idx];
            double dx = (double)tn->x - px_f, dy = (double)tn->y - py_f;
            double d2 = dx * dx + dy * dy;
            int arrived = path_i >= path_n;
            if (d2 <= TALK_RANGE * TALK_RANGE ||
                (arrived && d2 <= TALK_RANGE_BLOCKED * TALK_RANGE_BLOCKED)) {
                if (game_check_npc(&game, talk_npc_idx)) {
                    if (tn->x != px || tn->y != py)
                        pdir = sf_world_dir8(tn->x - px, tn->y - py);
                    audio_play_sfx(&au, 0x37, 0.6f);
                }
                path_n = path_i = 0;
                talk_npc_idx = -1;
                use_obj_idx = -1;
            } else if (arrived) {
                talk_npc_idx = -1;
                use_obj_idx = -1;
            }
        }

        /* Walking up to a chest or lever: same reach rules, objects are solid. */
        if (use_obj_idx >= 0 && use_obj_idx < MAX_SOBJS) {
            const sobj_t *to = &world.sobjs[use_obj_idx];
            double dx = (double)to->x - px_f, dy = (double)to->y - py_f;
            double d2 = dx * dx + dy * dy;
            int arrived = path_i >= path_n;
            if (d2 <= TALK_RANGE * TALK_RANGE ||
                (arrived && d2 <= TALK_RANGE_BLOCKED * TALK_RANGE_BLOCKED)) {
                if (game_check_obj(&game, use_obj_idx)) {
                    if (to->x != px || to->y != py)
                        pdir = sf_world_dir8(to->x - px, to->y - py);
                    audio_play_sfx(&au, 0x37, 0.6f);
                }
                path_n = path_i = 0;
                use_obj_idx = -1;
            } else if (arrived) {
                use_obj_idx = -1;
            }
        }

        int plen = caf_len(&pl.caf, panim, pdir);
        int pframe = ((int)panim_t) % plen;

        /* Scripts: zones the player walked into, then any scenario change they
         * (or a talk) asked for. Destinations the game does not ship are ignored. */
        game.px = px;
        game.py = py;
        game_update_scripts(&game, dt);
        game_player_stats(&game, NULL); /* gear may have changed */
        if (game.eff[SF_PS_HP_MAX] > 0) pmax_hp = game.eff[SF_PS_HP_MAX];
        if (php > pmax_hp) php = pmax_hp;
        if (game.level_up) { /* a new level refills HP */
            game.level_up = 0;
            php = pmax_hp;
            game.eff[SF_PS_MP] = game.eff[SF_PS_MP_MAX];
            audio_play_sfx(&au, 0x38, 0.8f);
        }
        if (game.heal_pending) {
            game.heal_pending = 0;
            php = pmax_hp;
        }
        if (game.warp_pending) {
            char to_id[16], ddir[1536], dmct[2048];
            int32_t to_spawn = game.warp_spawn;
            game.warp_pending = 0;
            snprintf(to_id, sizeof to_id, "%08d", (int)(game.warp_scen < 0 ? 0 : game.warp_scen));
            snprintf(ddir, sizeof ddir, "%s/Scenario/%s", gamedir, to_id);
            int nbgm = au.bgm_index;
            if (game.warp_scen >= 0 && game.warp_scen <= 99999999 &&
                sf_path_ci(dmct, sizeof dmct, ddir, "Scenario.Mct") &&
                game_load_world(&game, gamedir, to_id, to_spawn, &px, &py, &pdir, &nbgm) == 0) {
                px_f = (double)px; py_f = (double)py;
                for (int k = 0; k < NUM_SCENARIOS; k++)
                    if (ci_eq(to_id, SCENARIO_LIST[k])) scen_idx = k;
                path_n = path_i = 0;
                pickup_drop_idx = -1;
                talk_npc_idx = -1;
                use_obj_idx = -1;
                if (nbgm != au.bgm_index) audio_load_bgm(&au, gamedir, nbgm);
                sf_cam_snap(&cam, (px_f - py_f) * 0.15, (px_f + py_f) * 0.10,
                            world.map.gnd.w * world.map.gnd.chip_w,
                            world.map.gnd.h * world.map.gnd.chip_h);
            }
        }

        regen_t += dt;
        if (regen_t >= 1.5f && !dead) {
            regen_t = 0.0f;
            if (php < pmax_hp) php++;
            if (game.eff[SF_PS_MP] < game.eff[SF_PS_MP_MAX]) game.eff[SF_PS_MP]++;
        }

        for (int i = 0; i < MAX_NPCS; i++)
            if (world.npcs[i].active) world.npcs[i].anim_t += 16.0f * dt;
        for (int i = 0; i < MAX_SOBJS; i++)
            if (world.sobjs[i].active && world.sobjs[i].is_anim)
                world.sobjs[i].anim_t += 16.0f * dt;
        for (int i = 0; i < MAX_DROPS; i++)
            if (world.drops[i].active && world.drops[i].is_anim)
                world.drops[i].anim_t += 12.0f * dt;

        ai_acc += dt;
        int ai_ticks = (int)(ai_acc * 1000.0f / SF_AI_TICK_MS);
        ai_acc -= (float)ai_ticks * SF_AI_TICK_MS / 1000.0f;
        if (ai_ticks > 5) ai_ticks = 5;
        if (dead) { ai_ticks = 0; php = 0; }

        for (int t = 0; t < ai_ticks; t++) {
            game_power_tick(&game, &au);
            inv.tick++;
            int hurt = game_missiles_tick(&game, px, py, &kills, &au);
            partner_tick(&game, px, py, &kills, &au);
            if (!dead) php -= hurt;
            if (php <= 0) { php = 0; dead = 1; }
        }

        for (int i = 0; i < MAX_ENEMIES; i++) {
            enemy_t *e = &world.enemies[i];
            if (!e->active) continue;
            const char_assets *ca = &world.enemy_cache[e->asset_idx];
            if (e->brain && e->state != ST_DEAD) {
                for (int t = 0; t < ai_ticks; t++) {
                    int hurt = enemy_tick(&game, e, &ca->caf, px, py, &au);
                    if (!dead) php -= hurt;
                    if (php <= 0) { php = 0; dead = 1; }
                }
                continue;
            }
            if (e->cooldown > 0.0f) e->cooldown -= dt;
            double dx = px_f - e->x, dy = py_f - e->y;
            double dist = sqrt(dx * dx + dy * dy);

            if (e->state == ST_DEAD) {
                e->anim_t += 20.0f * dt;
                e->state_timer -= dt;
                if (e->state_timer <= 0.0f) {
                    if (e->has_es) {
                        e->active = 0; /* scenario enemies stay dead until the scenario reloads */
                    } else if (world.has_mct) {
                        game_enemy_state(&game, e, 0);
                        e->x = e->home_x; e->y = e->home_y;
                        e->hp = e->max_hp;
                        e->state = ST_IDLE;
                        e->anim = E_ANIM_IDLE;
                        e->anim_t = 0.0f;
                    } else {
                        spawn_random_bat(&world.nav, e, px, py, &rng);
                    }
                }
            } else if (e->state == ST_HIT) {
                e->anim_t += 22.0f * dt;
                if ((int)e->anim_t >= caf_len(&ca->caf, E_ANIM_HIT, e->dir)) {
                    e->state = ST_IDLE;
                    e->anim = E_ANIM_IDLE;
                    e->anim_t = 0.0f;
                }
            } else if (e->state == ST_ATK) {
                e->anim_t += 22.0f * dt;
                if (!e->hit_done && e->anim_t >= 12.0f) {
                    e->hit_done = 1;
                    if (dist <= 200.0) {
                        int edmg = game_enemy_hits(&game, e, 0);
                        php -= edmg;
                        audio_play_sfx(&au, 0x15, 0.7f);
                        if (php <= 0) { php = 0; dead = 1; }
                    }
                }
                if ((int)e->anim_t >= caf_len(&ca->caf, E_ANIM_ATK, e->dir)) {
                    e->state = ST_IDLE;
                    e->anim = E_ANIM_IDLE;
                    e->anim_t = 0.0f;
                }
            } else if (dist <= 170.0 && e->cooldown <= 0.0f) {
                e->dir = sf_world_dir8((int32_t)dx, (int32_t)dy);
                e->state = ST_ATK;
                e->anim = E_ANIM_ATK;
                e->anim_t = 0.0f;
                e->hit_done = 0;
                e->cooldown = 1.2f;
            } else if (dist <= 800.0 && dist > 150.0) {
                e->state = ST_MOVE;
                e->anim = E_ANIM_WALK;
                e->anim_t += 20.0f * dt;
                double ex_f = (double)e->x, ey_f = (double)e->y;
                step_toward(&world.nav, &ex_f, &ey_f, px_f, py_f, 260.0 * dt, &e->dir);
                e->x = (int32_t)llround(ex_f);
                e->y = (int32_t)llround(ey_f);
            } else {
                e->state = ST_IDLE;
                e->anim = E_ANIM_IDLE;
                e->anim_t += 16.0f * dt;
                e->state_timer -= dt;
                if (e->state_timer <= 0.0f) {
                    rng = rng * 1664525u + 1013904223u;
                    e->state_timer = 1.5f + (float)(rng & 255) / 128.0f;
                    int32_t wx = e->home_x + (int32_t)((rng >> 16) % 400) - 200;
                    rng = rng * 1664525u + 1013904223u;
                    int32_t wy = e->home_y + (int32_t)((rng >> 16) % 400) - 200;
                    if (sf_nav_world_walkable(&world.nav, wx, wy)) {
                        e->goal_x = wx; e->goal_y = wy; e->has_goal = 1;
                    }
                }
                if (e->has_goal) {
                    e->anim = E_ANIM_WALK;
                    double ex_f = (double)e->x, ey_f = (double)e->y;
                    int rc = step_toward(&world.nav, &ex_f, &ey_f,
                                         (double)e->goal_x, (double)e->goal_y,
                                         160.0 * dt, &e->dir);
                    e->x = (int32_t)llround(ex_f);
                    e->y = (int32_t)llround(ey_f);
                    if (rc != 0) e->has_goal = 0;
                }
            }
        }

        int map_pw = world.map.gnd.w * world.map.gnd.chip_w;
        int map_ph = world.map.gnd.h * world.map.gnd.chip_h;
        sf_cam_follow(&cam, (px_f - py_f) * 0.15, (px_f + py_f) * 0.10, map_pw, map_ph, dt);
        cam_x = sf_cam_ix(&cam);
        cam_y = sf_cam_iy(&cam);

        audio_update_bgm(&au);

        int cur_on_ui = au.vol_open || dlg.open || menu_open || inv.held != NULL ||
                        (inv.open && (int)cur_mx >= WIN_X && (int)cur_my < WIN_H) ||
                        (inv.special_open && (int)cur_mx >= WIN_X && (int)cur_my < WIN_H) ||
                        ((inv.shop || inv.store_open || inv.sheet_open || inv.magic_open || game.map_open) &&
                         (int)cur_mx < 320 && (int)cur_my < 416) ||
                        (items.has_hud && (int)cur_my >= SCREEN_H - HUD_H);
        if (!cur_on_ui) {
            find_hover(&world, cam_x, cam_y, (int)cur_mx, (int)cur_my, &hover_kind, &hover_idx);
        } else {
            hover_kind = 0;
            hover_idx = -1;
        }

        sf_surface s = { fb, SCREEN_W, SCREEN_H, SCREEN_W };
        inv.gold = game.gold;
        inv.exp_pm = game_exp_pm(&game);
        game_show(&game, sel_spell, panim == P_ANIM_IDLE);
        g_compass.menu = menu_open;
        render_frame(&s, &world, &items, &pl, &inv, px, py, pdir, panim, pframe,
                     weapon_layer, php, pmax_hp, path, path_n, path_i, cam_x, cam_y,
                     show_objs, show_judge, elapsed, &au, &cfg.ui, &i18n, &dlg,
                     hover_kind, hover_idx, (int)cur_mx, (int)cur_my, &game.partner);
        game_map_reveal(&game, px, py);
        draw_automap(&s, &game, px, py);
        draw_staff(&s, items.has_hud ? HUD_H : 0);
        draw_windows(&s, &game, &pl, weapon_layer);
        if (g_game_ui) draw_compass(&s, &items, localized_area(&world, &i18n));
        draw_rain(&s, &game);
        draw_card_game(&s, &game);
        draw_visual(&s, &game);
        if (dead) {
            const char *t1 = sf_tr(&i18n, "ui.fallen", "YOU HAVE FALLEN");
            const char *t2 = sf_tr(&i18n, "ui.fallen_hint", "CLICK OR PRESS ENTER");
            fill_rect(&s, 0, SCREEN_H / 2 - 24, SCREEN_W, 48, 0xFF180808u);
            draw_text(&s, (SCREEN_W - text_px_width(t1)) / 2, SCREEN_H / 2 - 14, t1, 0xFFE05050u);
            draw_text(&s, (SCREEN_W - text_px_width(t2)) / 2, SCREEN_H / 2 + 6, t2, 0xFFC0C0C0u);
        }
        if (saved_t > 0.0f) {
            char msg[1100];
            saved_t -= dt;
            if (saved_ok)
                snprintf(msg, sizeof msg, "%s: %s", sf_tr(&i18n, "ui.saved", "GAME SAVED"), saved_name);
            else
                snprintf(msg, sizeof msg, "%s", sf_tr(&i18n, "ui.save_failed", "COULD NOT SAVE"));
            /* The engine's only word on saving is "Now saving the data" while
             * it writes on the way out: bare text over its shadow, centred at
             * y 170 in (128, 128, 224). Ours goes there; red is OpenSF's own. */
            win_text(&s, (SCREEN_W - text_px_width(msg)) / 2, 170, msg,
                     saved_ok ? 0xFF8080E0u : 0xFFE05050u);
        }
        if (menu_open) {
            float wx_m, wy_m, lx, ly;
            int val = 0;
            SDL_GetMouseState(&wx_m, &wy_m);
            SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
            menu_walk(&s, &i18n, &video, au.sfx_vol, au.bgm_vol, (int)lx, (int)ly, &val);
        }
        if (items.has_cursor) { /* the game's own arrow, over everything */
            float wx_m, wy_m, lx, ly;
            SDL_GetMouseState(&wx_m, &wy_m);
            SDL_RenderCoordinatesFromWindow(ren, wx_m, wy_m, &lx, &ly);
            if (lx >= 0 && ly >= 0 && lx < SCREEN_W && ly < SCREEN_H) {
                hud_pattern(&s, &items.cursor, 0, (int)lx, (int)ly);
                SDL_HideCursor();
            } else {
                SDL_ShowCursor(); /* over the black bars */
            }
        }
        SDL_UpdateTexture(tex, NULL, fb, SCREEN_W * 4);

        const char *bgm_name = au.bgm.count > 0 ? au.bgm.clips[0].name : "none";
        const char *mode_lbl = running ? sf_tr(&i18n, "ui.run", "RUN")
                                       : sf_tr(&i18n, "ui.walk", "WALK");
        char title[512];
        snprintf(title, sizeof title,
                 "sfplay  %s%s (%s)  HP %d/%d  L%d exp %d  Kills %d  [%s]  %.0f FPS  bgm:%s%s%s%s",
                 who, localized_area(&world, &i18n), world.map_name, php, pmax_hp,
                 (int)game.level, (int)game.exp, kills,
                 mode_lbl, fps_disp, bgm_name,
                 au.muted ? " [MUTE]" : "", show_objs ? "" : " [no-obj]",
                 show_judge ? " [judge]" : "");
        SDL_SetWindowTitle(win, title);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        if (cfg.target_fps > 0) {
            uint64_t frame_ns = (uint64_t)(1000000000.0 / cfg.target_fps);
            uint64_t spent_ns = SDL_GetTicksNS() - now_ns;
            if (spent_ns < frame_ns) SDL_DelayNS(frame_ns - spent_ns);
        }
    }

done:
    game_map_leave(&game);
    video_store(&video, au.sfx_vol, au.bgm_vol);
    audio_free(&au);
    free(fb);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    game_script_stop(&game);
    world_free(&world);
    item_bank_free(&items);
    free_char(&pl);
    sf_i18n_free(&i18n);
    return 0;
}
