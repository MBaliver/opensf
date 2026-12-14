#include "scr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Safety nets only: the original has no limit (a self-calling routine overflows its stack, a
 * loop never ends). No shipped script gets near them: the worst case over all 36 files is 243
 * commands in one run and 7 nested sentences, with no recursion (`sfplay --test-script` bounds
 * it). They only keep a damaged or modded script from hanging or crashing OpenSF. */
enum {
    MAX_DEPTH = 64,
    MAX_STEPS = 200000,
};

/* Operand types (sf_scs_op.type). */
enum {
    OT_CONST = 0, OT_INT = 1, OT_MSG = 2, OT_ELIV = 3, OT_TEMP = 4, OT_NET = 5,
    OT_CPOSX = 6, OT_CPOSY = 7, OT_PLAYMODE = 8, OT_CCHECK = 9, OT_WARP = 10,
    OT_SAVE = 11, OT_QUEST = 12, OT_EXSTRG = 13,
};

/* The TEMP and NET tables are searched by bisection (0x4307d0, 0x430830, the enemy-alive table's
 * 0x430770): hi = n - 1, lo = 0, mid = (hi + lo) / 2. A table that is not in ascending order of id
 * can miss entries, exactly as in the original (the shipped ones are all ascending and unique). */
static sf_scs_flag *find_flag(sf_scs_flag *list, int n, int32_t id) {
    int hi = n - 1, lo = 0;
    while (lo <= hi) {
        int mid = (hi + lo) / 2;
        if (list[mid].id == id) return &list[mid];
        if (id < list[mid].id) hi = mid - 1;
        else lo = mid + 1;
    }
    return NULL;
}

static int32_t query(const sf_scr *vm, sf_scr_query q, int32_t a, int32_t b) {
    return vm->host.query ? vm->host.query(vm->host.user, q, a, b) : 0;
}

/* Reading an operand (0x4346b0): anything that finds nothing gives -1, not 0 (the common exit
 * is `or eax, -1`): a TEMP or NET id the script never declared, an ELIV of an enemy the map
 * lacks, a CPOSX/CPOSY of a character that does not exist, an unknown operand type. */
static int32_t eval(const sf_scr *vm, const sf_scs_op *op) {
    int32_t v = op->value, q;
    switch (op->type) {
    case OT_CONST: case OT_INT: case OT_MSG:
        return v;
    case OT_TEMP: {
        const sf_scs_flag *f = find_flag(vm->temp, vm->ntemp, v);
        return f ? f->init_val : -1;
    }
    case OT_NET: {
        const sf_scs_flag *f = find_flag(vm->net, vm->nnet, v);
        return f ? f->init_val : -1;
    }
    case OT_ELIV:     q = query(vm, SF_SCR_Q_ENEMY_ALIVE, v, 0); return q == 1 ? 1 : q == 0 ? 0 : -1;
    case OT_CPOSX:    q = query(vm, SF_SCR_Q_CHAR_X, v, 0); return q == SF_SCR_NO_VALUE ? -1 : q;
    case OT_CPOSY:    q = query(vm, SF_SCR_Q_CHAR_Y, v, 0); return q == SF_SCR_NO_VALUE ? -1 : q;
    case OT_PLAYMODE: return query(vm, SF_SCR_Q_PLAY_MODE, 0, 0);
    case OT_CCHECK:   return query(vm, SF_SCR_Q_CHAR_CHECK, v, 0);
    case OT_WARP:     return v >= 0 && v < SF_SCR_NWARP ? vm->g->warp[v] : 0;
    case OT_SAVE:     return v >= 0 && v < SF_SCR_NSAVE ? vm->g->save[v] : 0;
    case OT_QUEST:    return v >= 0 && v < SF_SCR_NQUEST ? vm->g->quest[v] : 0;
    case OT_EXSTRG:   return v >= 0 && v < SF_SCR_NEXSTRG ? vm->g->exstrg[v] : 0;
    default:          return -1;
    }
}

/* Like the engine, writing to anything that is not a variable does nothing
 * (QUESTn is only changed through SETQUESTFLAG). */
static void store(sf_scr *vm, const sf_scs_op *op, int32_t val) {
    int32_t v = op->value;
    sf_scs_flag *f;
    switch (op->type) {
    case OT_TEMP:
        if ((f = find_flag(vm->temp, vm->ntemp, v)) != NULL) f->init_val = val;
        break;
    case OT_NET:
        if ((f = find_flag(vm->net, vm->nnet, v)) != NULL) {
            /* 0x434920: the host tells the clients of the map what it is about to store */
            if (vm->host.net_store && query(vm, SF_SCR_Q_PLAY_MODE, 0, 0) == 1) vm->host.net_store(vm->host.user, v, val);
            f->init_val = val;
        }
        break;
    case OT_WARP:   if (v >= 0 && v < SF_SCR_NWARP) vm->g->warp[v] = val; break;
    case OT_SAVE:   if (v >= 0 && v < SF_SCR_NSAVE) vm->g->save[v] = val; break;
    case OT_EXSTRG: if (v >= 0 && v < SF_SCR_NEXSTRG) vm->g->exstrg[v] = val; break;
    default: break;
    }
}

/* GETRANDAM (0x430f80 case 0x27): lo + rand() % (hi - lo + 1) in 32-bit ints, one draw
 * from the C runtime's stream after both operands are read. A span of 0 divides by zero in
 * the original; here it gives `lo` (the draw is still taken); a negative span takes the
 * modulus of its magnitude, as C does for a positive dividend. */
static int32_t rand_between(sf_scr *vm, int32_t lo, int32_t hi) {
    int r;
    if (vm->host.rand) {
        r = vm->host.rand(vm->host.user);
    } else {
        vm->rng = vm->rng * 214013u + 2531011u;
        r = (int)((vm->rng >> 16) & 0x7fffu);
    }
    int32_t span = (int32_t)((uint32_t)hi - (uint32_t)lo + 1u);
    if (span == 0) return lo;
    return (int32_t)((uint32_t)lo + (uint32_t)(r % span));
}

static int run_sentence(sf_scr *vm, int32_t sent, int32_t target);

static void set_active(sf_scr *vm, int32_t ch, int32_t val) {
    /* SHOWn, EXSTn and MEANn: net flags at three fixed offsets. */
    for (int32_t k = 1; k <= 3; k++) {
        sf_scs_op op = { OT_NET, ch + k * 100000000 };
        store(vm, &op, val);
    }
}

static void host_command(sf_scr *vm, const sf_scs_cmd *cmd) {
    if (!vm->host.command) return;
    int32_t args[32];
    int n = cmd->nops < 32 ? cmd->nops : 32;
    for (int i = 0; i < n; i++) args[i] = eval(vm, &cmd->ops[i]);
    vm->host.command(vm->host.user, cmd->opcode, args, n);
}

static int run_routin(sf_scr *vm, int32_t id) {
    for (int i = 0; i < vm->scs->nstatus; i++) {
        const sf_scs_status *st = &vm->scs->status[i];
        if (st->type != SF_SCS_ST_ROUTIN || st->target != id) continue;
        return run_sentence(vm, st->sentence, id);
    }
    return 1;
}

/* Returns 0 to abort the whole run, 1 to go on. */
static int exec(sf_scr *vm, const sf_scs_cmd *cmd, int32_t target) {
    const sf_scs_op *o = cmd->ops;
    int n = cmd->nops;
    if (++vm->steps > MAX_STEPS) return 0;

    switch (cmd->opcode) {
    case SF_SCS_OP_IF: {
        if (n < 4) return 1;
        int32_t a = eval(vm, &o[0]), b = eval(vm, &o[2]);
        int yes = 0;
        switch (o[1].value) {
        case 0: yes = a == b; break;
        case 1: yes = a != b; break;
        case 2: yes = a > b; break;
        case 3: yes = a < b; break;
        default: break;
        }
        return yes ? run_sentence(vm, o[3].value, target) : 1;
    }
    case SF_SCS_OP_SETFLAG:
        if (n >= 2) store(vm, &o[0], eval(vm, &o[1]));
        return 1;
    case SF_SCS_OP_ADD: case SF_SCS_OP_SUB: case SF_SCS_OP_MUL:
    case SF_SCS_OP_DIV: case SF_SCS_OP_REM: {
        if (n < 2) return 1;
        /* Unsigned arithmetic wraps like the original's 32-bit ints. */
        uint32_t a = (uint32_t)eval(vm, &o[0]), b = (uint32_t)eval(vm, &o[1]);
        int32_t r = (int32_t)a;
        if (cmd->opcode == SF_SCS_OP_ADD) r = (int32_t)(a + b);
        else if (cmd->opcode == SF_SCS_OP_SUB) r = (int32_t)(a - b);
        else if (cmd->opcode == SF_SCS_OP_MUL) r = (int32_t)(a * b);
        else if ((int32_t)b != 0 && !((int32_t)a == INT32_MIN && (int32_t)b == -1))
            r = cmd->opcode == SF_SCS_OP_DIV ? (int32_t)a / (int32_t)b : (int32_t)a % (int32_t)b;
        store(vm, &o[0], r);
        return 1;
    }
    case SF_SCS_OP_TALK: {
        if (n < 6) return 1;
        sf_scr_talk t;
        t.msg_id = eval(vm, &o[0]);
        if (!sf_scs_string(vm->scs, t.msg_id)) return 1;
        int32_t who = eval(vm, &o[4]);
        t.speaker = who != -1 ? who : target;
        t.window = eval(vm, &o[2]);
        t.cancel_item = eval(vm, &o[3]);
        t.y_offset = eval(vm, &o[5]);
        t.status_of = -1;
        t.wants_result = o[1].type != OT_INT && o[1].type != OT_CONST;
        vm->talk_result = o[1];
        vm->talk_speaker = t.speaker;
        vm->talk_pending = 1;
        if (vm->host.talk) vm->host.talk(vm->host.user, &t);
        return 1;
    }
    case SF_SCS_OP_TALKPARTNERSTATUS: { /* companion, result: its sheet in the partner window */
        if (n < 2) return 1;
        sf_scr_talk t;
        t.msg_id = -1;
        t.status_of = eval(vm, &o[0]);
        t.speaker = target;
        t.window = 1;
        t.cancel_item = -1;
        t.y_offset = -65;
        t.wants_result = 0;
        vm->talk_result = o[1];
        vm->talk_speaker = target;
        vm->talk_pending = 1;
        if (vm->host.talk) vm->host.talk(vm->host.user, &t);
        return 1;
    }
    case SF_SCS_OP_SETACTIVE:
        if (n >= 1) set_active(vm, eval(vm, &o[0]), 1);
        host_command(vm, cmd);
        return 1;
    case SF_SCS_OP_SETINACTIVE:
        if (n >= 1) set_active(vm, eval(vm, &o[0]), 0);
        host_command(vm, cmd);
        return 1;
    case SF_SCS_OP_ROUTIN:
        return n >= 1 ? run_routin(vm, eval(vm, &o[0])) : 1;
    case SF_SCS_OP_ROUTINNET:
        /* 0x430f80 case 0x1d: 0x419050 sends the request (info 0x22, kind 6) to the host, and only when
         * PLAYMODE is 2; nothing runs on this machine (the host runs [ROUTIN n] for the sender). Off-line
         * and on the host the command does nothing. The host callback gets the evaluated operand. */
        if (n >= 1 && query(vm, SF_SCR_Q_PLAY_MODE, 0, 0) == 2) host_command(vm, cmd);
        return 1;
    case SF_SCS_OP_GETNEARPLAYERPOS: { /* character, min, max, player, x, y */
        /* The nearest living player whose distance to the character is
         * within min..max (-1 = no bound): its number and position, or
         * player -1 (x and y are then left alone). */
        if (n < 6) return 1;
        /* 0x430b30: the gap between the player's box and the character's (0x4143c0), b = 1 */
        int32_t d = query(vm, SF_SCR_Q_PLAYER_DIST, eval(vm, &o[0]), 1);
        if (d < 0) return 1; /* no such character: nothing is written */
        int32_t lo = eval(vm, &o[1]), hi = eval(vm, &o[2]);
        if (query(vm, SF_SCR_Q_PLAYER_LIFE, 0, 0) > 0 && (lo == -1 || d >= lo) &&
            (hi == -1 || d <= hi)) {
            store(vm, &o[3], query(vm, SF_SCR_Q_MY_PLAYER_NO, 0, 0));
            store(vm, &o[4], query(vm, SF_SCR_Q_CHAR_X, 0, 0));
            store(vm, &o[5], query(vm, SF_SCR_Q_CHAR_Y, 0, 0));
        } else {
            store(vm, &o[3], -1);
        }
        return 1;
    }
    case SF_SCS_OP_CALCANGLE: /* dx, dy, dst */
        if (n >= 3) store(vm, &o[2], query(vm, SF_SCR_Q_ANGLE, eval(vm, &o[0]), eval(vm, &o[1])));
        return 1;
    case SF_SCS_OP_GETPLAYERLIFE: /* current, maximum */
    case SF_SCS_OP_GETPLAYERMENTAL: {
        sf_scr_query q = cmd->opcode == SF_SCS_OP_GETPLAYERLIFE ? SF_SCR_Q_PLAYER_LIFE
                                                                : SF_SCR_Q_PLAYER_MENTAL;
        if (n >= 1) store(vm, &o[0], query(vm, q, 0, 0));
        if (n >= 2) store(vm, &o[1], query(vm, q, 1, 0));
        return 1;
    }
    case SF_SCS_OP_GETCHARTRANS: /* object, dst; anything but an object writes nothing */
        if (n >= 2) {
            int32_t v = query(vm, SF_SCR_Q_CHAR_TRANS, eval(vm, &o[0]), 0);
            if (v >= 0) store(vm, &o[1], v);
        }
        return 1;
    case SF_SCS_OP_CHECKMEMORIZEDMAGIC: /* spell, dst */
        if (n >= 2) store(vm, &o[1], query(vm, SF_SCR_Q_SPELL_KNOWN, eval(vm, &o[0]), 0) != 0);
        return 1;
    case SF_SCS_OP_GETCLASS: { /* dst; the engine leaves garbage for a class it does not list */
        int32_t c = query(vm, SF_SCR_Q_CLASS, 0, 0);
        if (n >= 1 && c >= 0) store(vm, &o[0], c);
        return 1;
    }
    case SF_SCS_OP_CHECKENEMYLIVE:
    case SF_SCS_OP_CHECKENEMYDEAD: { /* first, last, dst: the first one in that state, or -1 */
        if (n < 3) return 1;
        int32_t a = eval(vm, &o[0]), b = eval(vm, &o[1]), found = -1;
        int32_t want = cmd->opcode == SF_SCS_OP_CHECKENEMYLIVE;
        for (int64_t c = a; c <= b && c - a < 4096; c++)
            if (query(vm, SF_SCR_Q_ENEMY_ALIVE, (int32_t)(c - 14000000), 0) == want) {
                found = (int32_t)c;
                break;
            }
        store(vm, &o[2], found);
        return 1;
    }
    case SF_SCS_OP_CALCMYPLAYERDIST:
        if (n >= 2) store(vm, &o[1], query(vm, SF_SCR_Q_PLAYER_DIST, eval(vm, &o[0]), 0));
        return 1;
    case SF_SCS_OP_GETRANDAM:
        if (n >= 3) store(vm, &o[2], rand_between(vm, eval(vm, &o[0]), eval(vm, &o[1])));
        return 1;
    case SF_SCS_OP_GETENTRYPOINT:
        if (n >= 1) store(vm, &o[0], query(vm, SF_SCR_Q_ENTRY_POINT, 0, 0));
        return 1;
    case SF_SCS_OP_SETMSGDEFINE:
        for (int i = 0; i < SF_SCR_NMSGARG; i++) {
            vm->msg_args[i].type = i < n ? o[i].type : OT_INT;
            vm->msg_args[i].value = i < n ? o[i].value : -1;
        }
        return 1;
    case SF_SCS_OP_GETREPAIRPRICE:
        if (n >= 2) store(vm, &o[1], query(vm, SF_SCR_Q_REPAIR_PRICE, eval(vm, &o[0]), 0));
        return 1;
    case SF_SCS_OP_CHECKUNOPINIONITEM:
        if (n >= 1) store(vm, &o[0], query(vm, SF_SCR_Q_UNIDENTIFIED, 0, 0));
        return 1;
    case SF_SCS_OP_GETTOTALGOLD:
        if (n >= 1) store(vm, &o[0], query(vm, SF_SCR_Q_GOLD, 0, 0));
        return 1;
    case SF_SCS_OP_GETPARTNERKIND:
        if (n >= 1) store(vm, &o[0], query(vm, SF_SCR_Q_PARTNER_KIND, 0, 0));
        return 1;
    case SF_SCS_OP_GETPARTNERLIFE:
        { /* (-1, -1) while the companion's HP is below 1; nothing written without one (0x430f80 op 63) */
            int32_t cur = query(vm, SF_SCR_Q_PARTNER_LIFE, 0, 0);
            if (cur == SF_SCR_NO_VALUE) return 1;
            if (n >= 1) store(vm, &o[0], cur);
            if (n >= 2) store(vm, &o[1], cur < 1 ? -1 : query(vm, SF_SCR_Q_PARTNER_LIFE, 1, 0));
        }
        return 1;
    case SF_SCS_OP_GETCARDGAMERESULT:
        if (n >= 1) store(vm, &o[0], query(vm, SF_SCR_Q_CARD_RESULT, 0, 0));
        return 1;
    case SF_SCS_OP_GETPLAYERSEX:
        if (n >= 1) store(vm, &o[0], query(vm, SF_SCR_Q_PLAYER_SEX, 0, 0));
        return 1;
    case SF_SCS_OP_CHECKITEMEXIST:
        if (n >= 3)
            store(vm, &o[2], query(vm, SF_SCR_Q_ITEM_EXISTS, eval(vm, &o[0]), eval(vm, &o[1])));
        return 1;
    case SF_SCS_OP_GETPLAYERLEVEL:
        if (n >= 1) store(vm, &o[0], query(vm, SF_SCR_Q_PLAYER_LEVEL, 0, 0));
        return 1;
    case SF_SCS_OP_GETMYPLAYERNO:
        if (n >= 1) store(vm, &o[0], query(vm, SF_SCR_Q_MY_PLAYER_NO, 0, 0));
        return 1;
    case SF_SCS_OP_SETQUESTFLAG: {
        if (n < 2) return 1;
        int32_t q = eval(vm, &o[0]), v = eval(vm, &o[1]);
        if (q < 0 || q >= SF_SCR_NQUEST) return 1;
        if (v != 2) {
            vm->g->quest[q] = v;
        } else if (!vm->g->quest_done[q]) {
            /* A quest can only be completed once, and only if it was taken. */
            vm->g->quest_done[q] = 1;
            if (vm->g->quest[q] == 1) vm->g->quest[q] = 2;
            /* the host tells everyone (0x41be40 with map -1, who -1): the clients play the quest jingle */
            if (n >= 3 && eval(vm, &o[2]) != 0 && vm->host.net_store && query(vm, SF_SCR_Q_PLAY_MODE, 0, 0) == 1)
                vm->host.net_store(vm->host.user, -1, q);
        }
        host_command(vm, cmd);
        return 1;
    }
    default:
        host_command(vm, cmd);
        return 1;
    }
}

static int run_sentence(sf_scr *vm, int32_t sent, int32_t target) {
    if (sent < 0 || sent >= vm->scs->nsentences) return 1;
    if (vm->depth >= MAX_DEPTH) return 0;
    vm->depth++;
    const sf_scs_sent *s = &vm->scs->sentences[sent];
    int ok = 1;
    for (int i = 0; i < s->ncmds && ok; i++) ok = exec(vm, &s->cmds[i], target);
    vm->depth--;
    return ok;
}

int sf_scr_init(sf_scr *vm, const sf_scs *scs, sf_scr_globals *g, const sf_scr_host *host,
                uint32_t seed) {
    memset(vm, 0, sizeof *vm);
    vm->scs = scs;
    vm->g = g;
    if (host) vm->host = *host;
    vm->rng = seed;
    vm->ntemp = scs->ntemp_flags;
    vm->nnet = scs->nnet_flags;
    vm->temp = malloc((size_t)(vm->ntemp ? vm->ntemp : 1) * sizeof *vm->temp);
    vm->net = malloc((size_t)(vm->nnet ? vm->nnet : 1) * sizeof *vm->net);
    if (!vm->temp || !vm->net) { sf_scr_free(vm); return -1; }
    if (vm->ntemp) memcpy(vm->temp, scs->temp_flags, (size_t)vm->ntemp * sizeof *vm->temp);
    if (vm->nnet) memcpy(vm->net, scs->net_flags, (size_t)vm->nnet * sizeof *vm->net);
    for (int i = 0; i < SF_SCR_NMSGARG; i++) vm->msg_args[i] = (sf_scs_op){ OT_INT, -1 };
    return 0;
}

void sf_scr_free(sf_scr *vm) {
    free(vm->temp);
    free(vm->net);
    memset(vm, 0, sizeof *vm);
}

int sf_scr_add_net_flag(sf_scr *vm, int32_t id, int32_t value) {
    if (find_flag(vm->net, vm->nnet, id)) return 0;
    sf_scs_flag *grown = realloc(vm->net, (size_t)(vm->nnet + 1) * sizeof *grown);
    if (!grown) return -1;
    vm->net = grown;
    int at = vm->nnet; /* keep the table ascending so the bisection finds it */
    while (at > 0 && vm->net[at - 1].id > id) {
        vm->net[at] = vm->net[at - 1];
        at--;
    }
    vm->net[at].id = id;
    vm->net[at].init_val = value;
    vm->nnet++;
    return 0;
}

int sf_scr_has_block(const sf_scr *vm, int32_t type, int32_t target) {
    if (!vm->scs) return 0;
    for (int i = 0; i < vm->scs->nstatus; i++)
        if (vm->scs->status[i].type == type && vm->scs->status[i].target == target) return 1;
    return 0;
}

static int first_only(int32_t type) {
    return type == SF_SCS_ST_CHECK || type == SF_SCS_ST_TALKEND ||
           type == SF_SCS_ST_RECVNETFLAG || type == SF_SCS_ST_ENEMYDEAD ||
           type == SF_SCS_ST_ROUTIN;
}

int sf_scr_run(sf_scr *vm, int32_t type, int32_t target) {
    if (!vm->scs) return 0;
    int ran = 0;
    for (int i = 0; i < vm->scs->nstatus; i++) {
        const sf_scs_status *st = &vm->scs->status[i];
        if (st->type != type || st->target != target) continue;
        vm->steps = 0;
        vm->depth = 0;
        run_sentence(vm, st->sentence, target);
        ran++;
        /* STATUSBLOCK::Get(type, character) returns the first block in file
         * order for these types (0x10006940); a later block with the same
         * header is dead code. ONJUDGE, EXECFUNCTION, ENTRYSCENARIO and
         * ENDCARDGAME walk every block. */
        if (first_only(type)) break;
    }
    return ran;
}

int sf_scr_run_onjudge(sf_scr *vm, int (*hit)(void *user, int32_t ch), void *user) {
    if (!vm->scs) return 0;
    int ran = 0;
    for (int i = 0; i < vm->scs->nstatus; i++) {
        const sf_scs_status *st = &vm->scs->status[i];
        if (st->type != SF_SCS_ST_ONJUDGE || !hit(user, st->target)) continue;
        vm->steps = 0;
        vm->depth = 0;
        run_sentence(vm, st->sentence, st->target);
        ran++;
    }
    return ran;
}

void sf_scr_talk_end(sf_scr *vm, int32_t choice) {
    if (!vm->scs || !vm->talk_pending) return;
    vm->talk_pending = 0;
    /* The engine always writes: -1 after a plain message. Scripts pass a
     * constant as the operand when they do not want it (a no-op store). */
    /* 0x453220 -> 0x430940: the answer is written only when the speaker has a TALKEND block to run. */
    if (!sf_scr_has_block(vm, SF_SCS_ST_TALKEND, vm->talk_speaker)) return;
    store(vm, &vm->talk_result, choice);
    sf_scr_run(vm, SF_SCS_ST_TALKEND, vm->talk_speaker);
}

char *sf_scr_format(const sf_scr *vm, const char *text, char *dst, size_t dst_sz) {
    const char *src = text;
    size_t o = 0;
    int arg = 0;
    if (!dst_sz) return dst;
    if (!src) src = "";
    while (*src && o + 1 < dst_sz) {
        if (*src != '%') { dst[o++] = *src++; continue; }
        const char *p = src + 1;
        if (*p == '%') { dst[o++] = '%'; src = p + 1; continue; }
        int width = 0;
        while (*p >= '0' && *p <= '9' && width < 64) width = width * 10 + (*p++ - '0');
        if (*p != 'd' && *p != 's') { dst[o++] = *src++; continue; }
        char num[80] = "";
        if (arg < SF_SCR_NMSGARG) {
            const sf_scs_op *a = &vm->msg_args[arg++];
            if (*p == 's') {
                const char *s = a->type == OT_MSG ? sf_scs_string(vm->scs, a->value) : NULL;
                snprintf(num, sizeof num, "%*.60s", width, s ? s : "");
            } else {
                snprintf(num, sizeof num, "%*d", width, (int)eval(vm, a));
            }
        }
        for (const char *q = num; *q && o + 1 < dst_sz; q++) dst[o++] = *q;
        src = p + 1;
    }
    dst[o] = 0;
    return dst;
}

int sf_scr_recv_netflag(sf_scr *vm, int32_t id, int32_t value) {
    if (query(vm, SF_SCR_Q_PLAY_MODE, 0, 0) != 2) return 0;
    sf_scs_flag *f = find_flag(vm->net, vm->nnet, id);
    if (f) f->init_val = value;
    return sf_scr_run(vm, SF_SCS_ST_RECVNETFLAG, id);
}

int sf_scr_set_net_flag(sf_scr *vm, int32_t id, int32_t value) {
    sf_scs_flag *f = find_flag(vm->net, vm->nnet, id);
    if (f) f->init_val = value;
    return f != NULL;
}
int32_t sf_scr_block_param(const sf_scr *vm, int32_t type, int32_t target) {
    if (!vm->scs) return -1;
    for (int i = 0; i < vm->scs->nstatus; i++)
        if (vm->scs->status[i].type == type && vm->scs->status[i].target == target) return vm->scs->status[i].param;
    return -1;
}
int32_t sf_scr_net_flag(const sf_scr *vm, int32_t id, int32_t fallback) {
    const sf_scs_flag *f = find_flag(vm->net, vm->nnet, id);
    return f ? f->init_val : fallback;
}
