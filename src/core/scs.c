#include "scs.h"

#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "rd.h"

/* How many of `n` records of `unit` bytes the buffer can still hold. A count that promises more
 * than that is a short file: what fits is read, the rest is lost (the original's ReadBinary
 * keeps what it had read when a read fails). */
static int32_t fit(const sf_rd *r, int32_t n, long unit) {
    long room = (r->len - r->pos) / unit;
    return n < 0 ? 0 : (long)n > room ? (int32_t)room : n;
}

static sf_scs_flag *rd_flags(sf_rd *r, int *out_n, int *cut) {
    int32_t n = sf_rd_i32(r), got = fit(r, n, 8);
    *out_n = 0;
    if (r->err) { *cut = 1; return NULL; }
    sf_scs_flag *arr = malloc((size_t)(got ? got : 1) * sizeof *arr);
    if (!arr) { r->err = 1; return NULL; }
    for (int32_t i = 0; i < got; i++) {
        arr[i].id = sf_rd_i32(r);
        arr[i].init_val = sf_rd_i32(r);
    }
    *out_n = (int)got;
    if (got < n) *cut = 1;
    return arr;
}

/* ReadBinary (RKC_RPG_SCRIPT.dll 0x10005590) as the game runs it: only the first 12 bytes of the
 * 16-byte header are compared ("ScenaScriptV", so any version number passes), no count or index
 * is checked, and a read that fails (a short file) keeps what was read so far (out->truncated).
 * What the original cannot do safely is refused: a negative size, or a record that runs past the
 * end of the buffer, ends the read there. */
int sf_scs_parse(sf_scs *out, const uint8_t *data, long len) {
    sf_rd r;
    int cut = 0;
    memset(out, 0, sizeof *out);
    if (!data || len < 16) return -1;
    sf_rd_init(&r, data, len);

    const uint8_t *magic = sf_rd_take(&r, 16);
    if (!magic || memcmp(magic, "ScenaScriptV", 12) != 0) return -1;

    out->temp_flags = rd_flags(&r, &out->ntemp_flags, &cut);
    if (!cut && !r.err) out->net_flags = rd_flags(&r, &out->nnet_flags, &cut);
    if (r.err && !cut) { sf_scs_free(out); return -1; } /* out of memory */

    int32_t ns = 0;
    if (!cut) {
        ns = sf_rd_i32(&r);
        if (r.err) cut = 1;
    }
    if (!cut) {
        int32_t cap = fit(&r, ns, 8); /* an id and a length at least */
        out->strings = calloc((size_t)(cap ? cap : 1), sizeof *out->strings);
        if (!out->strings) { sf_scs_free(out); return -1; }
        for (int32_t i = 0; i < ns && !cut; i++) {
            if (i >= cap) { cut = 1; break; }
            int32_t id = sf_rd_i32(&r), slen = sf_rd_i32(&r);
            const uint8_t *raw = r.err || slen < 0 ? NULL : sf_rd_take(&r, (long)slen);
            if (!raw && slen != 0) { cut = 1; break; }
            char *txt = malloc((size_t)slen + 1);
            if (!txt) { sf_scs_free(out); return -1; }
            for (int32_t k = 0; k < slen; k++) txt[k] = (char)(uint8_t)(~raw[k]);
            txt[slen] = 0;
            out->strings[i].id = id;
            out->strings[i].text = txt;
            out->nstrings = (int)i + 1;
        }
    }

    int32_t nst = 0;
    if (!cut) {
        nst = sf_rd_i32(&r);
        if (r.err) cut = 1;
    }
    if (!cut) {
        int32_t got = fit(&r, nst, 16);
        out->status = malloc((size_t)(got ? got : 1) * sizeof *out->status);
        if (!out->status) { sf_scs_free(out); return -1; }
        for (int32_t i = 0; i < got; i++) {
            out->status[i].param = sf_rd_i32(&r);
            out->status[i].type = sf_rd_i32(&r);
            out->status[i].target = sf_rd_i32(&r);
            out->status[i].sentence = sf_rd_i32(&r);
        }
        out->nstatus = (int)got;
        if (got < nst) cut = 1;
    }

    int32_t nsent = 0;
    if (!cut) {
        nsent = sf_rd_i32(&r);
        if (r.err) cut = 1;
    }
    if (!cut && nsent > 0) {
        int32_t cap = fit(&r, nsent, 4); /* the command count of each */
        out->sentences = calloc((size_t)(cap ? cap : 1), sizeof *out->sentences);
        if (!out->sentences) { sf_scs_free(out); return -1; }
        for (int32_t i = 0; i < nsent && !cut; i++) {
            if (i >= cap) { cut = 1; break; }
            int32_t nc = sf_rd_i32(&r);
            if (r.err) { cut = 1; break; }
            int32_t ncap = fit(&r, nc, 8); /* an opcode and an operand count at least */
            sf_scs_sent *sent = &out->sentences[i];
            sent->cmds = calloc((size_t)(ncap ? ncap : 1), sizeof *sent->cmds);
            if (!sent->cmds) { sf_scs_free(out); return -1; }
            out->nsentences = (int)i + 1;
            if (ncap < nc) cut = 1;
            for (int32_t c = 0; c < ncap && !cut; c++) {
                sf_scs_cmd *cmd = &sent->cmds[c];
                cmd->opcode = sf_rd_i32(&r);
                int32_t nop = sf_rd_i32(&r);
                int32_t ocap = fit(&r, nop, 8);
                if (r.err || nop < 0 || ocap < nop) { cut = 1; break; }
                cmd->ops = malloc((size_t)(nop ? nop : 1) * sizeof *cmd->ops);
                if (!cmd->ops) { sf_scs_free(out); return -1; }
                for (int32_t k = 0; k < nop; k++) {
                    cmd->ops[k].type = sf_rd_i32(&r);
                    cmd->ops[k].value = sf_rd_i32(&r);
                }
                cmd->nops = (int)nop;
                sent->ncmds = (int)c + 1;
            }
        }
    }

    out->truncated = cut;
    return (int)r.pos;
}

int sf_scs_load(sf_scs *out, const char *path) {
    long len;
    uint8_t *data = sf_read_file(path, &len);
    if (!data) return -1;
    int rc = sf_scs_parse(out, data, len);
    free(data);
    return rc < 0 ? -1 : 0;
}

void sf_scs_free(sf_scs *scs) {
    free(scs->temp_flags);
    free(scs->net_flags);
    for (int i = 0; i < scs->nstrings; i++) free(scs->strings[i].text);
    free(scs->strings);
    free(scs->status);
    for (int i = 0; i < scs->nsentences; i++) {
        for (int c = 0; c < scs->sentences[i].ncmds; c++)
            free(scs->sentences[i].cmds[c].ops);
        free(scs->sentences[i].cmds);
    }
    free(scs->sentences);
    memset(scs, 0, sizeof *scs);
}

const char *sf_scs_string(const sf_scs *scs, int32_t str_id) {
    if (!scs) return NULL;
    for (int i = 0; i < scs->nstrings; i++) {
        if (scs->strings[i].id == str_id) return scs->strings[i].text;
    }
    return NULL;
}

static void push_sent(int32_t s, int nsent, uint8_t *vis, int32_t *q, int *qt) {
    if (s < 0 || s >= nsent || vis[s]) return;
    vis[s] = 1;
    q[(*qt)++] = s;
}

int sf_scs_find_warp(const sf_scs *scs, int32_t mct_obj_id,
                     int32_t *out_scenario, int32_t *out_spawn) {
    if (!scs || scs->nsentences <= 0) return 0;
    uint8_t *vis = calloc((size_t)scs->nsentences, 1);
    int32_t *q = malloc((size_t)scs->nsentences * sizeof *q);
    if (!vis || !q) { free(vis); free(q); return 0; }

    int qh = 0, qt = 0;
    int32_t target = 10000000 + mct_obj_id;
    for (int i = 0; i < scs->nstatus; i++) {
        if (scs->status[i].type == SF_SCS_ST_ONJUDGE && scs->status[i].target == target)
            push_sent(scs->status[i].sentence, scs->nsentences, vis, q, &qt);
    }

    int found = 0;
    while (qh < qt && !found) {
        const sf_scs_sent *sent = &scs->sentences[q[qh++]];
        for (int c = 0; c < sent->ncmds; c++) {
            const sf_scs_cmd *cmd = &sent->cmds[c];
            if (cmd->opcode == SF_SCS_OP_CHANGESCENARIO && cmd->nops >= 2) {
                if (out_scenario) *out_scenario = cmd->ops[0].value;
                if (out_spawn) *out_spawn = cmd->ops[1].value;
                found = 1;
                break;
            }
            if (cmd->opcode == SF_SCS_OP_IF && cmd->nops >= 4 && cmd->ops[3].type == 0)
                push_sent(cmd->ops[3].value, scs->nsentences, vis, q, &qt);
        }
    }

    free(vis);
    free(q);
    return found;
}

const char *sf_scs_opcode_name(int32_t opcode) {
    static const char *const names[SF_SCS_NOPCODES] = {
        "IF", "SETFLAG", "TALK", "TALKPARTNERSTATUS", "IDENTIFY", "TRADE", "INITTRADE",
        "HEALLIFE", "HEALMENTAL", "REPAIR", "CREATEITEM", "ADD", "SUB", "MUL", "DIV", "REM",
        "PLAYSOUND", "CHANGESCENARIO", "C_STOP", "C_MOVABLE", "C_ACTIONREQ", "C_SETANGLETO",
        "SETACTIVE", "SETINACTIVE", "CREATEITEMTABLE", "RESSURECT", "MESSAGEBOXVALUE",
        "MESSAGEBOX", "ROUTIN", "ROUTINNET", "CREATEOPTIONANGLE", "CHECKENEMYLIVE",
        "CHECKENEMYDEAD", "GETNEARPLAYERPOS", "CALCMYPLAYERDIST", "CALCANGLE", "CREATEEFFECT",
        "WARPGATE", "DELETEWARPGATE", "GETRANDAM", "CREATEEFFECTCHAR", "STORAGE",
        "GETPLAYERLIFE", "GETPLAYERMENTAL", "GETPARTNERKIND", "CHANGEPARTNER", "SETCHARTRANS",
        "GETCHARTRANS", "DRAWQUESTNAME", "SETCOMPASSES", "GETENTRYPOINT", "SETMSGDEFINE",
        "GETREPAIRPRICE", "GETTOTALGOLD", "PAYGOLD", "CHECKUNOPINIONITEM",
        "ABSOLUTEOBJECTFLAG", "GETPLAYERSEX", "CHECKITEMEXIST", "DELETEITEM", "SETUNLOCKSW",
        "GETPLAYERLEVEL", "SETQUESTFLAG", "GETPARTNERLIFE", "STARTVISUAL", "SETTINGRAIN",
        "GETMYPLAYERNO", "MEMORIZEMAGIC", "GETEXPERIENCE", "CHECKMEMORIZEDMAGIC",
        "ENABLECLASSCHANGE", "GETCLASS", "CHANGECOLOR", "STARTCARDGAME", "GETCARDGAMERESULT",
        "SETITEMDIRECT",
    };
    return opcode >= 0 && opcode < SF_SCS_NOPCODES ? names[opcode] : NULL;
}

const char *sf_scs_operand_name(int32_t type) {
    static const char *const names[14] = {
        "", "", "MSG", "ELIV", "TEMP", "NET", "CPOSX", "CPOSY", "PLAYMODE", "CCHECK",
        "WARP", "SAVE", "QUEST", "EXSTRG",
    };
    return type >= 0 && type < 14 ? names[type] : "?";
}
