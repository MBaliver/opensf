/* Scenario scripts (Scenario/<id>/Scenario.Scs, "ScenaScriptV000").
 *
 * Holds temp/net flags, bitwise-inverted (~b) dialogue/UI strings keyed by
 * string ID, trigger blocks ("status": what starts a script) and sentences
 * (command lists; an IF's body is a sentence of its own). scr.h runs them. */
#ifndef SF_SCS_H
#define SF_SCS_H

#include <stdint.h>

/* Command opcodes, named as in the engine's script compiler. */
enum {
    SF_SCS_OP_IF = 0,
    SF_SCS_OP_SETFLAG = 1,
    SF_SCS_OP_TALK = 2,
    SF_SCS_OP_TALKPARTNERSTATUS = 3,
    SF_SCS_OP_IDENTIFY = 4,
    SF_SCS_OP_TRADE = 5,
    SF_SCS_OP_INITTRADE = 6,
    SF_SCS_OP_HEALLIFE = 7,
    SF_SCS_OP_HEALMENTAL = 8,
    SF_SCS_OP_REPAIR = 9,
    SF_SCS_OP_CREATEITEM = 10,
    SF_SCS_OP_ADD = 11,
    SF_SCS_OP_SUB = 12,
    SF_SCS_OP_MUL = 13,
    SF_SCS_OP_DIV = 14,
    SF_SCS_OP_REM = 15,
    SF_SCS_OP_PLAYSOUND = 16,
    SF_SCS_OP_CHANGESCENARIO = 17,
    SF_SCS_OP_C_STOP = 18,
    SF_SCS_OP_C_MOVABLE = 19,
    SF_SCS_OP_C_ACTIONREQ = 20,
    SF_SCS_OP_C_SETANGLETO = 21,
    SF_SCS_OP_SETACTIVE = 22,
    SF_SCS_OP_SETINACTIVE = 23,
    SF_SCS_OP_CREATEITEMTABLE = 24,
    SF_SCS_OP_RESSURECT = 25,
    SF_SCS_OP_MESSAGEBOXVALUE = 26,
    SF_SCS_OP_MESSAGEBOX = 27,
    SF_SCS_OP_ROUTIN = 28,
    SF_SCS_OP_ROUTINNET = 29,
    SF_SCS_OP_CREATEOPTIONANGLE = 30,
    SF_SCS_OP_CHECKENEMYLIVE = 31,
    SF_SCS_OP_CHECKENEMYDEAD = 32,
    SF_SCS_OP_GETNEARPLAYERPOS = 33,
    SF_SCS_OP_CALCMYPLAYERDIST = 34,
    SF_SCS_OP_CALCANGLE = 35,
    SF_SCS_OP_CREATEEFFECT = 36,
    SF_SCS_OP_WARPGATE = 37,
    SF_SCS_OP_DELETEWARPGATE = 38,
    SF_SCS_OP_GETRANDAM = 39,
    SF_SCS_OP_CREATEEFFECTCHAR = 40,
    SF_SCS_OP_STORAGE = 41,
    SF_SCS_OP_GETPLAYERLIFE = 42,
    SF_SCS_OP_GETPLAYERMENTAL = 43,
    SF_SCS_OP_GETPARTNERKIND = 44,
    SF_SCS_OP_CHANGEPARTNER = 45,
    SF_SCS_OP_SETCHARTRANS = 46,
    SF_SCS_OP_GETCHARTRANS = 47,
    SF_SCS_OP_DRAWQUESTNAME = 48,
    SF_SCS_OP_SETCOMPASSES = 49,
    SF_SCS_OP_GETENTRYPOINT = 50,
    SF_SCS_OP_SETMSGDEFINE = 51,
    SF_SCS_OP_GETREPAIRPRICE = 52,
    SF_SCS_OP_GETTOTALGOLD = 53,
    SF_SCS_OP_PAYGOLD = 54,
    SF_SCS_OP_CHECKUNOPINIONITEM = 55,
    SF_SCS_OP_ABSOLUTEOBJECTFLAG = 56,
    SF_SCS_OP_GETPLAYERSEX = 57,
    SF_SCS_OP_CHECKITEMEXIST = 58,
    SF_SCS_OP_DELETEITEM = 59,
    SF_SCS_OP_SETUNLOCKSW = 60,
    SF_SCS_OP_GETPLAYERLEVEL = 61,
    SF_SCS_OP_SETQUESTFLAG = 62,
    SF_SCS_OP_GETPARTNERLIFE = 63,
    SF_SCS_OP_STARTVISUAL = 64,
    SF_SCS_OP_SETTINGRAIN = 65,
    SF_SCS_OP_GETMYPLAYERNO = 66,
    SF_SCS_OP_MEMORIZEMAGIC = 67,
    SF_SCS_OP_GETEXPERIENCE = 68,
    SF_SCS_OP_CHECKMEMORIZEDMAGIC = 69,
    SF_SCS_OP_ENABLECLASSCHANGE = 70,
    SF_SCS_OP_GETCLASS = 71,
    SF_SCS_OP_CHANGECOLOR = 72,
    SF_SCS_OP_STARTCARDGAME = 73,
    SF_SCS_OP_GETCARDGAMERESULT = 74,
    SF_SCS_OP_SETITEMDIRECT = 75,
    SF_SCS_NOPCODES = 76,
};

/* Trigger block types (sf_scs_status.type), named after the source headers. */
enum {
    SF_SCS_ST_CHECK = 0,         /* [CHECK c] the player interacts with c; param 1 = [CHECKNET] */
    SF_SCS_ST_TALKEND = 1,       /* [TALKEND c] a talk started for c was dismissed */
    SF_SCS_ST_RECVNETFLAG = 2,   /* [RECVNETFLAG f] */
    SF_SCS_ST_ONJUDGE = 3,       /* [ONJUDGE c] the player walks into c's zone */
    SF_SCS_ST_ENEMYDEAD = 4,     /* [ENEMYDEAD c] */
    SF_SCS_ST_EXECFUNCTION = 5,  /* [EXECFUNCTION] periodic */
    SF_SCS_ST_ROUTIN = 6,        /* [ROUTIN n] subroutine for ROUTIN n */
    SF_SCS_ST_ENTRYSCENARIO = 7, /* [ENTRYSCENARIO] on load */
    SF_SCS_ST_ENDCARDGAME = 8,   /* [ENDCARDGAME] */
};

typedef struct {
    int32_t id;
    int32_t init_val;
} sf_scs_flag;

typedef struct {
    int32_t id;
    char *text;
} sf_scs_str;

typedef struct {
    int32_t param;
    int32_t type;     /* SF_SCS_ST_* */
    int32_t target;   /* 0 player, 10000000+obj, 12000000+npc, 14000000+enemy, 16000000+item */
    int32_t sentence;
} sf_scs_status;

typedef struct {
    int32_t type;     /* 0 operator or sentence index, 1 int, 2 MSG id, 3 ELIV, 4 TEMP,
                       * 5 NET, 6 CPOSX, 7 CPOSY, 8 PLAYMODE, 9 CCHECK, 10 WARP, 11 SAVE,
                       * 12 QUEST, 13 EXSTRG */
    int32_t value;
} sf_scs_op;

typedef struct {
    int32_t opcode;
    int nops;
    sf_scs_op *ops;
} sf_scs_cmd;

typedef struct {
    int ncmds;
    sf_scs_cmd *cmds;
} sf_scs_sent;

typedef struct {
    int ntemp_flags;
    sf_scs_flag *temp_flags;
    int nnet_flags;
    sf_scs_flag *net_flags;
    int nstrings;
    sf_scs_str *strings;
    int nstatus;
    sf_scs_status *status;
    int nsentences;
    sf_scs_sent *sentences;
    int truncated;    /* the file ended inside a record: everything read before it was kept */
} sf_scs;

/* Parses a Scenario.Scs buffer as the original's reader does (no limits on counts; a short file
 * keeps what it held, `truncated` set). Returns bytes consumed, or -1 when the header is wrong. */
int sf_scs_parse(sf_scs *out, const uint8_t *data, long len);
/* Loads and parses a Scenario.Scs file. Returns 0 on success, -1 on error. */
int sf_scs_load(sf_scs *out, const char *path);
void sf_scs_free(sf_scs *scs);

const char *sf_scs_string(const sf_scs *scs, int32_t str_id);
/* Resolves warp destination (scenario_id, spawn_id) for mct_obj_id.
 * Returns 1 if a warp command (op 17) is reachable, 0 otherwise. */
int sf_scs_find_warp(const sf_scs *scs, int32_t mct_obj_id,
                     int32_t *out_scenario, int32_t *out_spawn);
/* Source name of an opcode ("TALK", "SETFLAG", ...), or NULL if out of range. */
const char *sf_scs_opcode_name(int32_t opcode);
/* Source keyword of an operand type ("TEMP", "QUEST", ...); "" for plain values. */
const char *sf_scs_operand_name(int32_t type);

#endif
