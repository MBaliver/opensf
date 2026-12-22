#include "aid.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static int32_t rd32(const uint8_t **p)
{
    const uint8_t *q = *p;
    *p += 4;
    return (int32_t)((uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 |
                     (uint32_t)q[3] << 24);
}

/* The original's atoi of the three version characters (RKC_RPG_AICONTROL::ReadFile 0x10001600:
 * leading blanks, a sign, then digits up to the first other byte). */
static int parse_version(const uint8_t *p)
{
    int i = 0, sign = 1, v = 0;
    while (i < 3 && (p[i] == ' ' || (p[i] >= 9 && p[i] <= 13))) i++;
    if (i < 3 && (p[i] == '-' || p[i] == '+')) sign = p[i++] == '-' ? -1 : 1;
    while (i < 3 && p[i] >= '0' && p[i] <= '9') v = v * 10 + (p[i++] - '0');
    return sign * v;
}

/* ReadFile as the game runs it: only the first 12 bytes of the magic are compared; the version
 * is an atoi; the counts are not checked (an event number past the 18 the list holds is skipped
 * without reading anything, so the rest of the file desynchronises, as in the original); there is
 * no limit on lists or entries; trailing bytes are ignored; and a read that fails keeps what was
 * read so far (a->truncated). Refused where the original would overrun its own buffer: a name of
 * 1024 bytes or more ends the read. Returns -1 only when there is no usable header. */
int sf_aid_parse(sf_aid *a, const uint8_t *data, long len)
{
    static const char magic[] = "RKC_AIDATA v";
    const uint8_t *p = data, *end;
    int32_t nlists, nevents;
    int cap = 0;

    memset(a, 0, sizeof *a);
    if (!data || len < 16 || memcmp(data, magic, sizeof magic - 1) != 0) return -1;
    end = data + len;
    a->version = parse_version(data + 12);
    p += 16;
    if (end - p < 8) { a->truncated = 1; return 0; }
    nlists = rd32(&p);
    nevents = rd32(&p);

    for (int i = 0; i < nlists; i++) {
        sf_aid_list *l;
        int32_t n;
        if (a->nlists == cap) { /* grows with the file, never with the promised count */
            int ncap = cap ? cap * 2 : 64;
            sf_aid_list *grown = realloc(a->lists, (size_t)ncap * sizeof *grown);
            if (!grown) { sf_aid_free(a); return -1; }
            a->lists = grown;
            cap = ncap;
        }
        l = &a->lists[a->nlists];
        memset(l, 0, sizeof *l);
        /* the AILIST constructor (0x10001dc0): name "No ActionList Name", walk speed 10; a version 0
         * file keeps the speed, and a read cut short before the name keeps both */
        strcpy(l->name, "No ActionList Name");
        l->walk_speed = 10;
        a->nlists++; /* the list exists from here on, as after Insert */
        if (end - p < 4) goto cut;
        n = rd32(&p);
        if (n < 0 || n >= 1024 || n > end - p) goto cut;
        memset(l->name, 0, sizeof l->name);
        memcpy(l->name, p, n < SF_AID_NAME_LEN ? (size_t)n : SF_AID_NAME_LEN);
        p += n;
        if (a->version > 0) {
            if (end - p < 4) goto cut;
            l->walk_speed = rd32(&p);
        }
        for (int e = 0; e < nevents && e < SF_AID_NEVENTS; e++) { /* e >= 18 reads nothing */
            const long rec = 4L * (1 + SF_AID_NPARAMS + SF_AID_NCONDS);
            if (end - p < 4) goto cut;
            n = rd32(&p);
            if (n <= 0) continue;
            long room = (end - p) / rec;
            int32_t got = (long)n > room ? (int32_t)room : n;
            if (got > 0) {
                l->entries[e] = calloc((size_t)got, sizeof **l->entries);
                if (!l->entries[e]) { sf_aid_free(a); return -1; }
                l->count[e] = got;
            }
            for (int k = 0; k < got; k++) {
                sf_aid_entry *x = &l->entries[e][k];
                x->action = rd32(&p);
                for (int j = 0; j < SF_AID_NPARAMS; j++) x->param[j] = rd32(&p);
                for (int j = 0; j < SF_AID_NCONDS; j++) x->cond[j] = rd32(&p);
            }
            if (got < n) goto cut;
        }
    }
    return 0;
cut:
    a->truncated = 1;
    return 0;
}

int sf_aid_load(sf_aid *a, const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf = NULL;
    long len;
    int rc = -1;

    memset(a, 0, sizeof *a);
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
        (buf = malloc((size_t)len)) != NULL && fread(buf, 1, (size_t)len, f) == (size_t)len)
        rc = sf_aid_parse(a, buf, len);
    free(buf);
    fclose(f);
    return rc;
}

void sf_aid_free(sf_aid *a)
{
    for (int i = 0; i < a->nlists; i++)
        for (int e = 0; e < SF_AID_NEVENTS; e++) free(a->lists[i].entries[e]);
    free(a->lists);
    memset(a, 0, sizeof *a);
}

const sf_aid_list *sf_aid_find(const sf_aid *a, const char *name)
{
    for (int i = 0; i < a->nlists; i++)
        if (!strcmp(a->lists[i].name, name)) return &a->lists[i];
    return NULL;
}

static int32_t isqrt64(uint64_t v)
{
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r > INT32_MAX ? INT32_MAX : (int32_t)r;
}

static int64_t axis_gap(int64_t a0, int64_t a1, int64_t b0, int64_t b1)
{
    if (b0 > a1) return b0 - a1;
    if (a0 > b1) return a0 - b1;
    return 0;
}

int32_t sf_ai_gap(int32_t ax, int32_t ay, const int32_t ar[4],
                  int32_t bx, int32_t by, const int32_t br[4])
{
    int64_t dx = axis_gap((int64_t)ax + ar[0], (int64_t)ax + ar[2],
                          (int64_t)bx + br[0], (int64_t)bx + br[2]);
    int64_t dy = axis_gap((int64_t)ay + ar[1], (int64_t)ay + ar[3],
                          (int64_t)by + br[1], (int64_t)by + br[3]);
    int32_t d = isqrt64((uint64_t)(dx * dx) + (uint64_t)(dy * dy));
    return d > 0 ? d - 1 : 0;
}

static int in_range(const int32_t *c, int32_t gap)
{
    return gap >= 0 && (c[4] == -1 || gap >= c[4]) && (c[5] == -1 || gap <= c[5]);
}

static int any_in_range(const int32_t *c, const sf_ai_sight *s)
{
    for (int i = 0; i < s->n; i++) if (in_range(c, s->gap[i])) return 1;
    for (int i = 0; i < s->cn; i++) if (in_range(c, s->cgap[i])) return 1;
    return 0;
}

static int applies(const sf_aid_entry *x, int hp, const sf_ai_sight *s)
{
    const int32_t *c = x->cond;
    /* 0x459500: the nearest living player inside [min, max], else the companion */
    if (c[3] == 1 && !any_in_range(c, s)) return 0;
    if (c[0] == 1 && ((c[1] != -1 && hp < c[1]) || (c[2] != -1 && hp > c[2]))) return 0;
    return 1;
}

static const sf_aid_entry *choose(const sf_aid_list *l, int event, int hp, const sf_ai_sight *s,
                                  sf_rng *rng)
{
    int first = -1, best = -1, count;
    long total = 0, roll, sum = 0;

    if (event < 0 || event >= SF_AID_NEVENTS) return NULL;
    count = l->count[event];
    /* As in the game: a higher priority drops what came before it, but lower ones listed
     * after it still join. So the candidates are the entries that apply from the last one that
     * raised the best priority onwards. */
    for (int i = 0; i < count; i++) {
        const sf_aid_entry *x = &l->entries[event][i];
        if (applies(x, hp, s) && x->param[SF_AIP_PRIORITY] > best) {
            first = i;
            best = x->param[SF_AIP_PRIORITY];
        }
    }
    if (first < 0) return NULL;
    /* 0x45c9f0 inserts every candidate at the head of its scratch list, so the roll walks
     * them in reverse file order. The weights are summed as they are (a zero or negative
     * one included); a sum of 0 rolls -1, which the first one walked (the last in the file)
     * beats, and takes no random number. */
    for (int i = first; i < count; i++) {
        const sf_aid_entry *x = &l->entries[event][i];
        if (applies(x, hp, s)) total += x->param[SF_AIP_WEIGHT];
    }
    roll = total != 0 ? (long)(sf_rng_next(rng) % total) : -1;
    for (int i = count - 1; i >= first; i--) {
        const sf_aid_entry *x = &l->entries[event][i];
        if (!applies(x, hp, s)) continue;
        sum += x->param[SF_AIP_WEIGHT];
        if (roll < sum) return x;
    }
    return NULL;
}

const sf_aid_entry *sf_ai_think(sf_ai *ai, const sf_aid_list *l, int hp_percent,
                                int32_t gap, int32_t cgap, int moving,
                                sf_rng *rng, int *fresh)
{
    const sf_ai_sight s = { gap >= 0, cgap >= 0, { gap }, { cgap } };
    return sf_ai_think_sight(ai, l, hp_percent, &s, moving, rng, fresh);
}

const sf_aid_entry *sf_ai_think_sight(sf_ai *ai, const sf_aid_list *l, int hp_percent, const sf_ai_sight *s, int moving,
                                      sf_rng *rng, int *fresh)
{
    const sf_aid_entry *x = choose(l, ai->event, hp_percent, s, rng);

    /* "Finished" events with nothing to offer fall back to the idle one. */
    if (!x && ((ai->event >= 1 && ai->event <= 10) || ai->event == SF_AI_EV_STAGGER_END ||
               ai->event == SF_AI_EV_ATTACK_LANDED))
        x = choose(l, SF_AI_WAIT, hp_percent, s, rng);

    *fresh = x != NULL;
    if (x) {
        ai->act = x;
        ai->ticks = 0;
    }
    x = ai->act;
    if (!x) return NULL;

    int running = ai->ticks < x->param[SF_AIP_TICKS];
    switch (x->action) {
    case SF_AI_WAIT:
        ai->event = running ? SF_AI_EV_WHILE_WAITING : SF_AI_WAIT;
        break;
    case SF_AI_WANDER:
        ai->event = running ? SF_AI_EV_WHILE_WANDERING : SF_AI_WANDER;
        break;
    case SF_AI_RETREAT:
    case SF_AI_APPROACH:
        if (s->n == 0 || (!*fresh && !moving) || !running)
            ai->event = x->action;
        else
            ai->event = x->action == SF_AI_RETREAT ? SF_AI_EV_WHILE_RETREATING
                                                   : SF_AI_EV_WHILE_APPROACHING;
        break;
    default: /* attacks run until the host reports their end */
        if (*fresh) ai->event = SF_AI_EV_NONE;
        break;
    }
    ai->ticks++;
    return x;
}

void sf_ai_attack_landed(sf_ai *ai)
{
    if (ai->event == SF_AI_EV_NONE) ai->event = SF_AI_EV_ATTACK_LANDED;
}

void sf_ai_attack_end(sf_ai *ai)
{
    if (ai->event == SF_AI_EV_NONE && ai->act) ai->event = ai->act->action;
}

/* 0x459690 leaves the event and the action alone: the AI is only skipped while the state runs (+0x254). */
void sf_ai_stagger_begin(sf_ai *ai) { (void)ai; }

/* 0x45bb20's last tick: event 16 only when none is pending (an attack's -1); the action in hand is kept, so an
 * approach resumes (and, no longer walking, raises its own end event on the next tick). */
void sf_ai_stagger_end(sf_ai *ai)
{
    if (ai->event == SF_AI_EV_NONE) ai->event = SF_AI_EV_STAGGER_END;
}

void sf_walker_start(sf_walker *w, int32_t x, int32_t y)
{
    w->tick = 0;
    w->gx = x;
    w->gy = y;
}

void sf_walker_goal(sf_walker *w, sf_rng *rng, int every, int chance_percent, int32_t x,
                    int32_t y, double tx, double ty)
{
    if (every == 0) every = 1;
    if (w->tick % every != 0 && !(w->gx == x && w->gy == y)) {
        /* keeps walking to its last goal */
    } else if ((int)(sf_rng_next(rng) % 100u) < chance_percent) {
        /* 0x414290: the angle of the (integer) way to the goal plus the turn, the length truncated to an integer
         * (0x414310: ftol of the hypotenuse), each coordinate truncated; the turn is rand % 2001 - 1000 times 0.00104719733... */
        int32_t ix = (int32_t)tx, iy = (int32_t)ty;
        double ang = atan2((double)(iy - y), (double)(ix - x));
        double d = (double)(int)hypot((double)(ix - x), (double)(iy - y));
        double th = (double)((int)(sf_rng_next(rng) % 2001u) - 1000) * 0.0010471973333333333;
        w->gx = (int32_t)(d * cos(ang + th)) + x;
        w->gy = (int32_t)(d * sin(ang + th)) + y;
    } else {
        w->gx = (int32_t)tx;
        w->gy = (int32_t)ty;
    }
    w->tick++;
}
