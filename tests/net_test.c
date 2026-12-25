/* Unit tests of the network protocol core: packet layouts byte for byte (from the exe, see
 * docs/re/exe-netmsg.md), round trips, queue semantics, and the transport state machine against itself
 * and against the byte transcript the original's DLL produces (docs/re/dll-network-protocol.md). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "netpkt.h"
#include "netlink.h"
#include "netsess.h"

static int g_fail, g_run;
#define CHECK(c) do { g_run++; if (!(c)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
static void hex(const void *p, size_t n) {
    for (size_t k = 0; k < n; k++) fprintf(stderr, "%02x", ((const uint8_t *)p)[k]);
    fprintf(stderr, "\n");
}
#define CHECK_BYTES(got, want, n) do { g_run++; if (memcmp(got, want, n)) { g_fail++; \
    fprintf(stderr, "FAIL %s:%d: bytes differ (%s)\n", __FILE__, __LINE__, #got); hex(got, n); hex(want, n); } } while (0)

static void test_layouts(void) {
    uint8_t b[4096];
    /* info 7, 0x20 bytes (exe-netmsg 5.2): slot 1, map 10001, serial 3, x 100, y -200, kind 1, companion 1,
     * reset 0, spell3 -1, berserker 5, moon -6, facing 7, shields 1 2 */
    sf_np_pos pos = { 1, 10001, 3, 100, -200, 1, 1, 0, -1, 5, -6, 7, 1, 2, 0 };
    static const uint8_t pos_want[32] = {
        1, 0, 0, 0,  0x11, 0x27, 0, 0,  3, 0, 0, 0,  100, 0, 0, 0,  0x38, 0xff, 0xff, 0xff,
        1, 1, 0, 0xff,  5, 0,  0xfa, 0xff,  7, 1, 2, 0 };
    CHECK(sf_np_enc_pos(b, sizeof b, &pos) == 0x20);
    CHECK_BYTES(b, pos_want, 32);
    sf_np_pos pos2;
    CHECK(sf_np_dec_pos(pos_want, 32, &pos2) == 0 && !memcmp(&pos, &pos2, sizeof pos));
    CHECK(sf_np_dec_pos(pos_want, 31, &pos2) == -1);
    CHECK(sf_np_enc_pos(b, 31, &pos) == -1);

    /* info 8, 0x1c bytes */
    sf_np_walk wk = { 2, 5, 9, 1, 300, 400, 3, 1, 0 };
    static const uint8_t wk_want[28] = { 2,0,0,0, 5,0,0,0, 9,0,0,0, 1,0,0,0, 0x2c,1,0,0, 0x90,1,0,0, 3,1,0,0 };
    CHECK(sf_np_enc_walk(b, sizeof b, &wk) == 0x1c);
    CHECK_BYTES(b, wk_want, 28);
    sf_np_walk wk2;
    CHECK(sf_np_dec_walk(wk_want, 28, &wk2) == 0 && wk2.x == 300 && wk2.facing == 3 && wk2.unlock_flag == 1);

    /* info 9: strlen + 0x18 bytes, text at 0x14, colour bytes at 0x10..0x12 (C, B, A) */
    sf_np_chat ch = { 1, 1, 5, 0xe0, 0xc0, 0xd0, "hi" };
    static const uint8_t ch_want[26] = { 1,0,0,0, 1,0,0,0, 5,0,0,0, 2,0,0,0, 0xe0,0xc0,0xd0,0, 'h','i',0,0,0,0 };
    CHECK(sf_np_enc_chat(b, sizeof b, &ch) == 2 + 0x18);
    CHECK_BYTES(b, ch_want, 26);
    sf_np_chat ch2;
    CHECK(sf_np_dec_chat(ch_want, 26, &ch2) == 0 && !strcmp(ch2.text, "hi") && ch2.col_c == 0xe0 && ch2.channel == 1);
    CHECK(sf_np_dec_chat(ch_want, 25, &ch2) == -1); /* the receiver drops size != n + 0x18 */
    uint8_t bad[26];
    memcpy(bad, ch_want, 26);
    bad[12] = 3; /* claims 3 chars */
    CHECK(sf_np_dec_chat(bad, 26, &ch2) == -1);

    /* info 0xe, 9 dwords */
    sf_np_mapchg mc = { 1, 10001, 1, -1, 1, 5, 6, 1, -1 };
    uint8_t mcw[36] = { 1,0,0,0, 0x11,0x27,0,0, 1,0,0,0, 0xff,0xff,0xff,0xff, 1,0,0,0, 5,0,0,0, 6,0,0,0, 1,0,0,0, 0xff,0xff,0xff,0xff };
    CHECK(sf_np_enc_mapchg(b, sizeof b, &mc) == 0x24);
    CHECK_BYTES(b, mcw, 36);
    sf_np_mapchg mc2;
    CHECK(sf_np_dec_mapchg(mcw, 36, &mc2) == 0 && mc2.base == -1 && mc2.to_map == 1);

    /* info 0xc, 12 bytes; info 0, 5, 0xf: one dword */
    sf_np_pickup pu = { 3, 77, 2 };
    uint8_t puw[12] = { 3,0,0,0, 77,0,0,0, 2,0,0,0 };
    CHECK(sf_np_enc_pickup(b, sizeof b, &pu) == 12);
    CHECK_BYTES(b, puw, 12);
    CHECK(sf_np_enc_i32(b, sizeof b, -2) == 4 && b[0] == 0xfe && b[3] == 0xff);
    int32_t v;
    CHECK(sf_np_dec_i32(b, 4, &v) == 0 && v == -2);
    CHECK(sf_np_dec_i32(b, 5, &v) == -1);

    /* info 6: four of {active, owner, map, x, y}, 0x50 */
    sf_np_portal po[4];
    memset(po, 0, sizeof po);
    po[2] = (sf_np_portal){ 1, 2, 10001, 7, 8 };
    CHECK(sf_np_enc_portals(b, sizeof b, po) == 0x50);
    CHECK(b[40] == 1 && b[44] == 2 && b[48] == 0x11 && b[52] == 7 && b[56] == 8);
    sf_np_portal po2[4];
    CHECK(sf_np_dec_portals(b, 0x50, po2) == 0 && po2[2].map == 10001);

    /* info 0xa */
    sf_np_companion co = { 1, 16000001, 0, 5, 6, 3, 0, 1 };
    CHECK(sf_np_enc_companion(b, sizeof b, &co) == 0x20);
    sf_np_companion co2;
    CHECK(sf_np_dec_companion(b, 0x20, &co2) == 0 && co2.id == 16000001 && co2.toggle == 1 && co2.facing == 3);

    /* info 0xb: 0x20 + export by category on the wire (the original allocates 0x20 + export, fills 0x1c + export; captured
     * from the original: a category 3 drop is 32 bytes, category 1 is 232); the decoder takes both lengths */
    sf_np_drop dr;
    memset(&dr, 0, sizeof dr);
    dr.map = 1; dr.drop = -1; dr.x = 9; dr.y = 8; dr.category = 4; dr.item = 3; dr.identified = 1;
    dr.exp[0] = 0x55;
    CHECK(sf_np_enc_drop(b, sizeof b, &dr) == 0x20 + 4);
    CHECK(memcmp(b + 0x1c, "\x55\0\0\0\0\0\0\0", 8) == 0);
    sf_np_drop dr2;
    CHECK(sf_np_dec_drop(b, 0x20 + 4, &dr2) == 0 && dr2.exp[0] == 0x55 && dr2.drop == -1 && dr2.export_len == 4);
    CHECK(sf_np_dec_drop(b, 0x1c + 4, &dr2) == 0 && dr2.exp[0] == 0x55); /* an OpenSF milestone-2 peer */
    dr.category = 0;
    CHECK(sf_np_enc_drop(b, sizeof b, &dr) == 0x20 + 200);
    dr.category = 3;
    CHECK(sf_np_enc_drop(b, sizeof b, &dr) == 0x20);
    CHECK(sf_np_dec_drop(b, 0x20, &dr2) == 0 && sf_np_dec_drop(b, 0x1c, &dr2) == 0 && sf_np_dec_drop(b, 0x1c + 1, &dr2) == -1);
    dr.category = 5;
    CHECK(sf_np_enc_drop(b, sizeof b, &dr) == -1);

    /* the player record: offsets 0x1c (stats), 0x17c (equipment), 0x88c (spells) */
    static uint8_t pb[SF_NP_PLAYER_SZ + 8];
    sf_np_player pl;
    memset(&pl, 0, sizeof pl);
    pl.slot = 2; pl.scenario = 10001; pl.entry = 4; pl.serial = 9; pl.x = 11; pl.y = 12; pl.facing = 5;
    sf_np_set_name(&pl, "Hero");
    pl.stat[SF_NP_STAT_SZ - 1] = 0xab;
    pl.equip[0] = 0xcd;
    pl.equip[SF_NP_EQUIP_SZ - 1] = 0xef;
    pl.spells[0] = -2; pl.spells[21] = 9;
    CHECK(sf_np_enc_player(pb, sizeof pb, &pl) == SF_NP_PLAYER_SZ);
    CHECK(pb[0] == 2 && pb[4] == 0x11 && pb[8] == 4 && pb[12] == 9 && pb[16] == 11 && pb[20] == 12 && pb[24] == 5);
    CHECK(!memcmp(pb + 0x1c, "Hero", 5) && pb[0x1c + 0x15f] == 0xab);
    CHECK(pb[0x17c] == 0xcd && pb[0x17c + 0x70f] == 0xef);
    CHECK(pb[0x88c] == 0xfe && pb[0x88d] == 0xff && pb[0x88c + 42] == 9 && pb[0x88c + 43] == 0);
    sf_np_player pl2;
    CHECK(sf_np_dec_player(pb, SF_NP_PLAYER_SZ, &pl2) == 0 && !memcmp(&pl, &pl2, sizeof pl));
    CHECK(sf_np_dec_player(pb, SF_NP_PLAYER_SZ - 1, &pl2) == -1);
    char nm[25];
    sf_np_player_name(&pl2, nm);
    CHECK(!strcmp(nm, "Hero"));

    /* info 1: the build triple (2, 1, 0) then the record */
    static uint8_t jb[SF_NP_JOIN_SZ];
    sf_np_join jn = { SF_NET_BUILD_A, (uint32_t)sf_net_build_b, SF_NET_BUILD_C, pl };
    CHECK(sf_np_enc_join(jb, sizeof jb, &jn) == SF_NP_JOIN_SZ);
    CHECK(jb[0] == 2 && jb[4] == 1 && jb[8] == 0 && !memcmp(jb + 12, pb, SF_NP_PLAYER_SZ));
    sf_np_join jn2;
    CHECK(sf_np_dec_join(jb, SF_NP_JOIN_SZ, &jn2) == 0 && jn2.a == 2 && !memcmp(&jn2.rec, &pl, sizeof pl));

    /* info 2 / 0x14: records back to back */
    static uint8_t lb[2 * SF_NP_PLAYER_SZ];
    sf_np_player two[2] = { pl, pl };
    two[1].slot = 3;
    CHECK(sf_np_enc_player_list(lb, sizeof lb, two, 2) == 2 * SF_NP_PLAYER_SZ);
    sf_np_player out[4];
    CHECK(sf_np_dec_player_list(lb, sizeof lb, out, 4) == 2 && out[1].slot == 3);
    CHECK(sf_np_dec_player_list(lb, sizeof lb - 1, out, 4) == -1);
    CHECK(sf_np_dec_player_list(lb, 0, out, 4) == 0);

    /* the equipment record: slot, weapon id + 200, ... accessory ids at dword 0x100, exports at 0x104 */
    static uint8_t eb[SF_NP_EQUIP_SZ];
    sf_np_equip eq;
    sf_np_equip_empty(&eq, 2);
    eq.id[SF_NE_WEAPON] = 17; eq.data[SF_NE_WEAPON][0] = 0x11; eq.data[SF_NE_WEAPON][199] = 0x22;
    eq.id[SF_NE_BOOTS] = 4; eq.data[SF_NE_BOOTS][0] = 0x33;
    eq.id[SF_NE_ACC0 + 1] = 6; eq.data[SF_NE_ACC0 + 1][191] = 0x44;
    CHECK(sf_np_enc_equip(eb, sizeof eb, &eq) == SF_NP_EQUIP_SZ);
    CHECK(eb[0] == 2 && eb[4] == 17 && eb[8] == 0x11 && eb[8 + 199] == 0x22);
    CHECK(*(int32_t *)(eb + 4 * 0x34) == -1 && *(int32_t *)(eb + 4 * 0x67) == -1 && *(int32_t *)(eb + 4 * 0x9a) == -1);
    CHECK(eb[4 * 0xcd] == 4 && eb[4 * 0xce] == 0x33);
    CHECK(*(int32_t *)(eb + 4 * 0x100) == -1 && eb[4 * 0x101] == 6);
    CHECK(eb[4 * 0x104 + 0xc0 + 191] == 0x44);
    sf_np_equip eq2;
    CHECK(sf_np_dec_equip(eb, SF_NP_EQUIP_SZ, &eq2) == 0 && !memcmp(&eq, &eq2, sizeof eq));

    /* 0x10, 0x11 shapes */
    sf_np_action ac;
    for (int i = 0; i < 14; i++) ac.d[i] = i * 3 - 5;
    CHECK(sf_np_enc_action(b, sizeof b, &ac) == 0x38);
    sf_np_action ac2;
    CHECK(sf_np_dec_action(b, 0x38, &ac2) == 0 && !memcmp(&ac, &ac2, sizeof ac));
    sf_np_hurt hu = { 1, 2, 20000007, 1, 55, 0, 300, 400 };
    CHECK(sf_np_enc_hurt(b, sizeof b, &hu) == 0x20 && b[8] == 0x07 && b[11] == 0x01);
    sf_np_hurt hu2;
    CHECK(sf_np_dec_hurt(b, 0x20, &hu2) == 0 && hu2.damage == 55 && hu2.y == 400);
    sf_np_death de;
    for (int i = 0; i < 12; i++) de.d[i] = i;
    CHECK(sf_np_enc_death(b, sizeof b, &de) == 0x30);
    sf_np_netflag nf = { 1, 2, 3 };
    CHECK(sf_np_enc_netflag(b, sizeof b, &nf) == 12);
    sf_np_netflag nq = { -1, -1, 7 }, nq2; /* the quest-done notice (0x41be40): map -1, who -1, the quest */
    CHECK(sf_np_enc_netflag(b, sizeof b, &nq) == 12);
    CHECK(b[0] == 0xff && b[3] == 0xff && b[4] == 0xff && b[8] == 7 && b[9] == 0);
    CHECK(sf_np_dec_netflag(b, 12, &nq2) == 0 && nq2.map == -1 && nq2.who == -1 && nq2.value == 7);
    sf_np_scriptreq sr = { 1, 2, 6, 4 };
    CHECK(sf_np_enc_scriptreq(b, sizeof b, &sr) == 0x10);
    sf_np_revive rv = { 1, 2, 3, 4, 5, 6 };
    CHECK(sf_np_enc_revive(b, sizeof b, &rv) == 0x18);
    sf_np_revive rv2;
    CHECK(sf_np_dec_revive(b, 0x18, &rv2) == 0 && rv2.y == 6);

    /* snapshot parts */
    sf_np_snaprec sn[3] = { { 5, 100, 200, 0, 0 }, { 6, 101, 201, 0, 0 }, { 7, 102, 202, 0, 0 } };
    CHECK(sf_np_enc_snaplist(b, sizeof b, SF_NI_SNAP_OBJ0, sn, 3) == 4 + 36);
    CHECK(b[0] == 3 && b[4] == 5 && b[8] == 100);
    sf_np_snaprec sn2[8];
    CHECK(sf_np_dec_snaplist(b, 40, SF_NI_SNAP_OBJ0, sn2, 8) == 3 && sn2[2].c == 202);
    CHECK(sf_np_enc_snaplist(b, sizeof b, SF_NI_SNAP_ENEMIES, sn, 0) == 0); /* none: size 0 */
    CHECK(sf_np_dec_snaplist(b, 0, SF_NI_SNAP_ENEMIES, sn2, 8) == 0);
    CHECK(sf_np_enc_snaplist(b, sizeof b, SF_NI_SNAP_ENEMIES, sn, 2) == 4 + 40);
    CHECK(sf_np_enc_snaplist(b, sizeof b, SF_NI_SNAP_MINES, sn, 2) == 4 + 32);
    CHECK(sf_np_dec_snaplist(b, 4 + 32, SF_NI_SNAP_MINES, sn2, 8) == 2);
    CHECK(sf_np_dec_snaplist(b, 4 + 31, SF_NI_SNAP_MINES, sn2, 8) == -1);
    static const int item_sz[5] = { 0xe0, 0xdc, 0xd4, 0x10, 0x14 };
    static uint8_t ib[2 * 0xe0];
    for (int k = 0; k < 5; k++) {
        sf_np_snapitem it[2];
        memset(it, 0, sizeof it);
        for (int i = 0; i < 2; i++) {
            it[i].id = 30000001 + i; it[i].item = 4 + i; it[i].x = 10 * i; it[i].y = 20; it[i].identified = 1;
            it[i].export_len = k == 2 ? 192 : 200;
            it[i].exp[0] = 0x77;
        }
        int info = SF_NI_SNAP_ITEM0 + k;
        CHECK(sf_np_enc_snapitems(ib, sizeof ib, info, it, 2) == 2 * item_sz[k]);
        sf_np_snapitem it2[4];
        CHECK(sf_np_dec_snapitems(ib, 2 * (size_t)item_sz[k], info, it2, 4) == 2 && it2[1].id == 30000002 && it2[1].item == 5);
        CHECK(sf_np_dec_snapitems(ib, 2 * (size_t)item_sz[k] - 1, info, it2, 4) == -1);
    }
    /* kind 0 leaves its second dword zero and puts the item id third: {id, 0, item, x, y, identified} */
    {
        sf_np_snapitem it = { 9, 4, 5, 6, 1, 200, { 0 } };
        sf_np_enc_snapitems(ib, sizeof ib, SF_NI_SNAP_ITEM0, &it, 1);
        CHECK(ib[0] == 9 && ib[4] == 0 && ib[8] == 4 && ib[12] == 5 && ib[16] == 6 && ib[20] == 1);
    }
    CHECK(sf_np_snap_bit(0x14) == 1 && sf_np_snap_bit(0x1f) == 0x800 && sf_np_snap_bit(0x23) == 0x1000 && sf_np_snap_bit(0x20) == 0);
    int all = 0;
    for (int i = 0x14; i <= 0x1f; i++) all |= sf_np_snap_bit(i);
    all |= sf_np_snap_bit(0x23);
    CHECK(all == SF_NP_SNAP_ALL);
    CHECK(sf_np_line(SF_NI_POS) == 1 && sf_np_line(SF_NI_COMPANION) == 2 && sf_np_line(SF_NI_ITEM_DROP) == 0 &&
          sf_np_line(SF_NI_SNAP_ELIV) == 0 && sf_np_line(0x3) == -1);
}

static void test_queue(void) {
    sf_npq q = { 0 };
    uint8_t d = 1;
    sf_npq_push(&q, 0, 0, 5, &d, 1, -1, 0, 0);
    sf_npq_push(&q, 1, 1, 7, &d, 1, 42, 1, 0);
    sf_npq_push(&q, 1, 2, 8, &d, 1, 43, 1, 0);
    sf_npq_push(&q, 1, 3, 7, &d, 1, 42, 1, 0); /* replaces id 1 in place */
    CHECK(q.count == 3);
    CHECK(q.head->info == 5 && q.head->next->info == 7 && q.head->next->id == 3 && q.head->next->next->info == 8);
    sf_npq_push(&q, 1, 4, 9, &d, 1, -1, 0, 1); /* front */
    CHECK(q.head->info == 9);
    CHECK(sf_npq_find(&q, 1, -1) == q.head && sf_npq_find(&q, 0, 5)->info == 5 && !sf_npq_find(&q, 2, -1));
    sf_npq_remove(&q, q.tail);
    CHECK(q.count == 3 && q.tail->info == 7);
    /* replace with a lone match at the head and at the tail keeps the links */
    sf_npq_push(&q, 1, 5, 7, &d, 1, 42, 1, 0);
    CHECK(q.tail->id == 5 && q.count == 3);
    sf_npq_clear(&q);
    CHECK(q.count == 0 && !q.head && !q.tail);
}

/* ---- the transport against itself ---- */
typedef struct {
    sf_nsock c, h;
    uint8_t c2h[1 << 14], h2c[1 << 14];   /* the full transcript of each direction */
    size_t nc2h, nh2c;
} pair_t;

static int move_bytes(sf_nsock *from, sf_nsock *to, uint8_t *tr, size_t *ntr, size_t cap) {
    const uint8_t *p;
    size_t n;
    sf_nsock_pump(from);
    sf_nsock_out(from, &p, &n);
    if (!n) return 0;
    if (*ntr + n <= cap) { memcpy(tr + *ntr, p, n); *ntr += n; }
    sf_nsock_out_done(from, n);
    if (!to->dead) sf_nsock_feed(to, p, n);
    return 1;
}

static void run_pairs(pair_t *pr, int n) {
    for (int guard = 0; guard < 10000; guard++) {
        int moved = 0;
        for (int i = 0; i < n; i++) {
            if (pr[i].c.dead || pr[i].h.dead) continue;
            moved |= move_bytes(&pr[i].c, &pr[i].h, pr[i].c2h, &pr[i].nc2h, sizeof pr[i].c2h);
            moved |= move_bytes(&pr[i].h, &pr[i].c, pr[i].h2c, &pr[i].nh2c, sizeof pr[i].h2c);
        }
        if (!moved) return;
    }
    CHECK(!"transport did not settle");
}

static const uint8_t IP[4] = { 127, 0, 0, 1 };

/* One client connects: opens its six sockets one at a time against `h`. Returns the pairs. */
static void connect_client(sf_nhost *h, sf_nclient *c, pair_t *pr) {
    sf_nclient_start(c);
    memset(pr, 0, 6 * sizeof *pr);
    for (int i = 0; i < 6; i++) {
        int want = sf_nclient_want(c);
        CHECK(want == i);
        if (want != i) return;
        sf_nsock_init(&pr[i].c);
        sf_nsock_init(&pr[i].h);
        sf_nhost_accept(h, &pr[i].h, IP);
        sf_nclient_attach(c, i, &pr[i].c);
        run_pairs(pr, i + 1);
        if (pr[i].h.dead) return;
    }
}

static void test_transport(void) {
    sf_nhost h;
    sf_nclient c;
    static pair_t pr[6];
    sf_nhost_init(&h);
    sf_nclient_init(&c);
    connect_client(&h, &c, pr);
    CHECK(c.state == 2 && c.cid == 0);
    CHECK(h.conn[0].status == 2 && h.conn[0].id == 0 && h.next_id == 1);
    CHECK(h.conn[1].status == 0);
    /* socket 0: C>H index 0, cid -1, ack of the id; H>C ack, ack, id 0 (docs/re/dll-network-protocol.md 3) */
    static const uint8_t c2h0[12] = { 0,0,0,0, 0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff };
    static const uint8_t h2c0[12] = { 0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff, 0,0,0,0 };
    CHECK(pr[0].nc2h == 12 && !memcmp(pr[0].c2h, c2h0, 12));
    CHECK(pr[0].nh2c == 12 && !memcmp(pr[0].h2c, h2c0, 12));
    /* socket 3: index 3, cid 0; the host answers two acks and nothing else */
    static const uint8_t c2h3[8] = { 3,0,0,0, 0,0,0,0 };
    static const uint8_t h2c3[8] = { 0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff };
    CHECK(pr[3].nc2h == 8 && !memcmp(pr[3].c2h, c2h3, 8));
    CHECK(pr[3].nh2c == 8 && !memcmp(pr[3].h2c, h2c3, 8));

    /* host to client on line 1 (socket 2): one frame with two packets */
    sf_nconn *cn = &h.conn[0];
    uint8_t pl[3] = { 1, 2, 3 };
    uint32_t id0 = sf_nend_send(&cn->e, 1, SF_NI_POS, pl, 3, -1, 0, 0);
    uint32_t id1 = sf_nend_send(&cn->e, 1, SF_NI_WALK, pl, 1, -1, 0, 0);
    sf_nend_send(&cn->e, 0, SF_NI_PLAYER_LEFT, pl, 3, -1, 0, 0); /* line 0 goes on socket 0, not here */
    CHECK(id0 == 0 && id1 == 1 && h.serial == 3);
    size_t before = pr[2].nh2c;
    run_pairs(pr, 6);
    /* frame: len 12+3 + 12+1 = 28, then {id 0, size 3, info 7, 1 2 3}{id 1, size 1, info 8, 1} */
    static const uint8_t frame[4 + 28] = { 28,0,0,0,
        0,0,0,0, 3,0,0,0, 7,0,0,0, 1,2,3,
        1,0,0,0, 1,0,0,0, 8,0,0,0, 1 };
    CHECK(pr[2].nh2c - before == sizeof frame && !memcmp(pr[2].h2c + before, frame, sizeof frame));
    CHECK(!memcmp(pr[2].c2h + pr[2].nc2h - 8, (const uint8_t[8]){ 0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff }, 8));
    sf_npkt *p = sf_npq_find(&c.e.recvq, 1, SF_NI_POS);
    CHECK(p && p->size == 3 && p->id == 0 && !memcmp(p->data, pl, 3));
    CHECK(sf_npq_find(&c.e.recvq, 1, SF_NI_WALK) != NULL);
    CHECK(sf_npq_find(&c.e.recvq, 0, SF_NI_PLAYER_LEFT) != NULL); /* arrived on line 0 */
    CHECK(sf_npq_find(&c.e.recvq, 2, -1) == NULL);

    /* client to host on line 2 (socket 5) */
    sf_nend_send(&c.e, 2, SF_NI_COMPANION, pl, 3, 9, 1, 0);
    run_pairs(pr, 6);
    CHECK(sf_npq_find(&cn->e.recvq, 2, SF_NI_COMPANION) != NULL);
    CHECK(c.serial == 1);

    /* a failed socket tears the whole connection down on both sides' state */
    sf_nsock_fail(&pr[4].h);
    CHECK(cn->status == 0 && cn->id == -1 && pr[0].h.dead && pr[5].h.dead);
    for (int i = 0; i < 6; i++) { sf_nsock_destroy(&pr[i].c); sf_nsock_destroy(&pr[i].h); }
    sf_nclient_destroy(&c);
    sf_nhost_destroy(&h);
}

static void test_seats_and_ids(void) {
    sf_nhost h;
    sf_nhost_init(&h);
    static pair_t prs[4][6];
    sf_nclient cl[4];
    for (int k = 0; k < 4; k++) {
        sf_nclient_init(&cl[k]);
        connect_client(&h, &cl[k], prs[k]);
    }
    for (int k = 0; k < 3; k++) CHECK(cl[k].state == 2 && cl[k].cid == k);
    CHECK(cl[3].state != 2 && prs[3][0].h.dead); /* no seat: closed during the handshake */
    CHECK(h.next_id == 3);
    /* a client leaves; the slot is reusable with a NEW id */
    sf_nsock_fail(&prs[1][2].c);
    CHECK(cl[1].state == 3);
    sf_nconn_release(&h.conn[1]); /* the host saw the close */
    for (int i = 0; i < 6; i++) { sf_nsock_destroy(&prs[1][i].c); sf_nsock_destroy(&prs[1][i].h); }
    sf_nclient c2;
    sf_nclient_init(&c2);
    static pair_t pr2[6];
    connect_client(&h, &c2, pr2);
    CHECK(c2.state == 2 && c2.cid == 3 && h.conn[1].id == 3);
    for (int k = 0; k < 4; k++) {
        if (k == 1) continue;
        for (int i = 0; i < 6; i++) { sf_nsock_destroy(&prs[k][i].c); sf_nsock_destroy(&prs[k][i].h); }
        sf_nclient_destroy(&cl[k]);
    }
    for (int i = 0; i < 6; i++) { sf_nsock_destroy(&pr2[i].c); sf_nsock_destroy(&pr2[i].h); }
    sf_nclient_destroy(&c2);
    sf_nclient_destroy(&cl[1]);
    sf_nhost_destroy(&h);
}

static void test_bad_frames(void) {
    sf_nhost h;
    sf_nclient c;
    static pair_t pr[6];
    sf_nhost_init(&h);
    sf_nclient_init(&c);
    connect_client(&h, &c, pr);
    /* a raw frame whose record claims more payload than the frame holds, fed to the client's receiving socket */
    uint8_t bad[4 + 12] = { 12,0,0,0, 0,0,0,0, 99,0,0,0, 7,0,0,0 };
    sf_nsock_feed(&pr[2].c, bad, sizeof bad);
    CHECK(pr[2].c.dead && c.state == 3);
    for (int i = 0; i < 6; i++) { sf_nsock_destroy(&pr[i].c); sf_nsock_destroy(&pr[i].h); }
    sf_nclient_destroy(&c);
    sf_nhost_destroy(&h);
    /* an oversized length */
    sf_nhost_init(&h);
    sf_nclient_init(&c);
    connect_client(&h, &c, pr);
    uint8_t huge[4] = { 0xff, 0xff, 0xff, 0x7f };
    sf_nsock_feed(&pr[2].c, huge, 4);
    CHECK(pr[2].c.dead);
    for (int i = 0; i < 6; i++) { sf_nsock_destroy(&pr[i].c); sf_nsock_destroy(&pr[i].h); }
    sf_nclient_destroy(&c);
    sf_nhost_destroy(&h);
    /* a wrong ack kills the sender */
    sf_nhost_init(&h);
    sf_nclient_init(&c);
    connect_client(&h, &c, pr);
    uint8_t d = 1;
    sf_nend_send(&h.conn[0].e, 0, SF_NI_SLOT, &d, 1, -1, 0, 0);
    sf_nsock_pump(&pr[0].h);
    CHECK(pr[0].h.state != 0);
    uint8_t wrong[4] = { 0, 0, 0, 0 };
    sf_nsock_feed(&pr[0].h, wrong, 4);
    CHECK(pr[0].h.dead && h.conn[0].status == 0);
    for (int i = 0; i < 6; i++) { sf_nsock_destroy(&pr[i].c); sf_nsock_destroy(&pr[i].h); }
    sf_nclient_destroy(&c);
    sf_nhost_destroy(&h);
}


/* ---- sessions: a host and two clients over the in-memory transport ---- */
static sf_np_player make_rec(const char *name, int map, int x, int y) {
    sf_np_player r;
    memset(&r, 0, sizeof r);
    sf_np_set_name(&r, name);
    r.scenario = map; r.entry = 0; r.x = x; r.y = y; r.facing = 2;
    sf_np_equip eq;
    sf_np_equip_empty(&eq, 0);
    sf_np_enc_equip(r.equip, sizeof r.equip, &eq);
    return r;
}

typedef struct { sf_nclient c; pair_t pr[6]; sf_nsess s; int live; } cl_t;

static void settle(sf_nhost *h, sf_nsess *hs, cl_t *cl, int ncl) {
    for (int round = 0; round < 200; round++) {
        for (int k = 0; k < ncl; k++) if (cl[k].live) run_pairs(cl[k].pr, 6);
        sf_nsess_tick(hs);
        for (int k = 0; k < ncl; k++) if (cl[k].live) sf_nsess_tick(&cl[k].s);
    }
    (void)h;
}

static int has_event(sf_nsess *s, int kind, int slot) {
    sf_nsev e;
    int found = 0;
    while (sf_nsess_event(s, &e)) {
        if (e.kind == kind && (slot < 0 || e.slot == slot)) found = 1;
        sf_nsev_free(&e);
    }
    return found;
}

static void test_session(void) {
    sf_nhost h;
    sf_nhost_init(&h);
    sf_np_player hostrec = make_rec("Host", 1, 1000, 2000);
    sf_nsess hs;
    sf_nsess_host_init(&hs, &h, &hostrec);
    static cl_t cl[2];
    memset(cl, 0, sizeof cl);

    sf_np_player r1 = make_rec("Alice", 1, 1100, 2100);
    sf_nclient_init(&cl[0].c);
    sf_nsess_client_init(&cl[0].s, &cl[0].c, &r1);
    connect_client(&h, &cl[0].c, cl[0].pr);
    cl[0].live = 1;
    settle(&h, &hs, cl, 2);
    CHECK(cl[0].s.join_state == 5 && cl[0].s.local == 1);
    CHECK(hs.pl[1].in_use && !strcmp(hs.pl[1].name, "Alice") && hs.pl[1].x == 1100 && hs.pl[1].map == 1);
    CHECK(cl[0].s.pl[0].in_use && !strcmp(cl[0].s.pl[0].name, "Host") && cl[0].s.pl[0].x == 1000);
    CHECK(cl[0].s.snap_mask == SF_NP_SNAP_ALL);
    CHECK(has_event(&hs, SF_NSE_JOINED, 1));
    CHECK(has_event(&cl[0].s, SF_NSE_READY, 1));

    sf_np_player r2 = make_rec("Bob", 1, 1200, 2200);
    sf_nclient_init(&cl[1].c);
    sf_nsess_client_init(&cl[1].s, &cl[1].c, &r2);
    connect_client(&h, &cl[1].c, cl[1].pr);
    cl[1].live = 1;
    settle(&h, &hs, cl, 2);
    CHECK(cl[1].s.join_state == 5 && cl[1].s.local == 2);
    CHECK(cl[1].s.pl[0].in_use && cl[1].s.pl[1].in_use && !strcmp(cl[1].s.pl[1].name, "Alice")); /* the list and the snapshot */
    CHECK(cl[0].s.pl[2].in_use && !strcmp(cl[0].s.pl[2].name, "Bob")); /* info 4 */
    CHECK(has_event(&cl[0].s, SF_NSE_JOINED, 2));

    /* the host walks: info 8 reaches both clients */
    sf_nsess_local_tick(&hs, 1, 1, 1000, 2000, 3, 0, 1500, 2500);
    settle(&h, &hs, cl, 2);
    CHECK(cl[0].s.pl[0].move == 0 && cl[0].s.pl[0].tx == 1500 && cl[0].s.pl[0].ty == 2500 && cl[0].s.pl[0].facing == 3);
    CHECK(cl[1].s.pl[0].tx == 1500);
    /* Alice walks (info 8) and sends a soft position on tick 90 (info 7): the host applies, relays to Bob */
    sf_nsess_local_tick(&cl[0].s, 90, 1, 1150, 2150, 5, 1, 1900, 2900);
    settle(&h, &hs, cl, 2);
    CHECK(hs.pl[1].move == 1 && hs.pl[1].tx == 1900 && hs.pl[1].facing == 5);
    CHECK(cl[1].s.pl[1].move == 1 && cl[1].s.pl[1].tx == 1900 && cl[1].s.pl[1].ty == 2900);
    CHECK(cl[1].s.pl[1].updates > 1);
    /* a client speaking for another slot is ignored by the host */
    {
        sf_np_walk w = { 2, 1, 0, 0, 7, 7, 0, 0, 0 };
        uint8_t wb[SF_NP_WALK_SZ];
        sf_np_enc_walk(wb, sizeof wb, &w);
        unsigned bad = hs.bad_packets;
        sf_nend_send(&cl[0].c.e, 1, SF_NI_WALK, wb, SF_NP_WALK_SZ, 99, 1, 0);
        settle(&h, &hs, cl, 2);
        CHECK(hs.bad_packets == bad + 1 && hs.pl[2].tx != 7);
    }
    /* chat: Bob says something, host and Alice see it */
    sf_nsess_send_chat(&cl[1].s, 1, "[Bob] hello");
    settle(&h, &hs, cl, 2);
    sf_nsev e;
    int got_h = 0, got_a = 0;
    while (sf_nsess_event(&hs, &e)) if (e.kind == SF_NSE_CHAT && e.slot == 2 && !strcmp(e.text, "[Bob] hello")) got_h = 1;
    while (sf_nsess_event(&cl[0].s, &e)) if (e.kind == SF_NSE_CHAT && e.slot == 2 && e.channel == 1) got_a = 1;
    CHECK(got_h && got_a);

    /* ---- milestone 2: equipment, actions, map change, game messages ---- */
    {
        /* Alice wears a weapon (info 0xd, 0x710 bytes): the host and Bob keep it, the host relays with disc slot + 4 */
        sf_np_equip eq;
        sf_np_equip_empty(&eq, 1);
        eq.id[SF_NE_WEAPON] = 12;
        memset(eq.data[SF_NE_WEAPON], 0x5a, 200);
        eq.id[SF_NE_ARMOR] = 3;
        sf_nsess_send_equip(&cl[0].s, &eq);
        settle(&h, &hs, cl, 2);
        CHECK(hs.pl[1].eq_ok && hs.pl[1].eq.id[SF_NE_WEAPON] == 12 && hs.pl[1].eq.data[SF_NE_WEAPON][199] == 0x5a);
        CHECK(cl[1].s.pl[1].eq_ok && cl[1].s.pl[1].eq.id[SF_NE_ARMOR] == 3 && cl[1].s.pl[1].eq.id[SF_NE_HELMET] == -1);
        CHECK(!memcmp(hs.pl[1].rec.equip + 4, cl[1].s.pl[1].rec.equip + 4, 0x70c)); /* the snapshot keeps it too */
        /* a client may only speak for its own slot (OpenSF hardening) */
        sf_np_equip eq2 = eq;
        eq2.slot = 2;
        uint8_t eb[SF_NP_EQUIP_SZ];
        sf_np_enc_equip(eb, sizeof eb, &eq2);
        unsigned bad = hs.bad_packets;
        sf_nend_send(&cl[0].c.e, 1, SF_NI_EQUIP, eb, sizeof eb, 6, 1, 0);
        settle(&h, &hs, cl, 2);
        CHECK(hs.bad_packets == bad + 1 && hs.pl[2].eq.id[SF_NE_WEAPON] == -1 && cl[1].s.pl[2].eq.id[SF_NE_WEAPON] == -1);

        /* the action (info 0x10): a blow, state 8, with the sender's serial; relayed; applied only when on the same map */
        sf_np_action a;
        memset(&a, 0, sizeof a);
        a.d[0] = 1; a.d[1] = cl[0].s.pl[1].serial; a.d[2] = 1; a.d[3] = 8; a.d[5] = 4; a.d[11] = 1234; a.d[12] = 2345;
        sf_nsess_send_action(&cl[0].s, &a, 1);
        settle(&h, &hs, cl, 2);
        CHECK(hs.pl[1].act[3] == 8 && hs.pl[1].act[5] == 4 && hs.pl[1].act_updates == 1);
        CHECK(cl[1].s.pl[1].act[3] == 8 && cl[1].s.pl[1].act[11] == 1234 && cl[1].s.pl[1].act[12] == 2345);
        a.d[1] = 77; /* a stale serial */
        a.d[3] = 9;
        sf_nsess_send_action(&cl[0].s, &a, 1);
        settle(&h, &hs, cl, 2);
        CHECK(hs.pl[1].act[3] == 8 && cl[1].s.pl[1].act[3] == 8);
        /* explicit blocks (0x2c: a mine, 0x16: Transport) reach the game as messages */
        a.d[1] = cl[0].s.pl[1].serial; a.d[3] = 0x2c; a.d[8] = 5; a.d[9] = 10; a.d[10] = 20;
        sf_nsess_send_action(&cl[0].s, &a, 0);
        a.d[3] = 0x16; a.d[9] = 300; a.d[10] = 400;
        sf_nsess_send_action(&cl[0].s, &a, 0);
        settle(&h, &hs, cl, 2);
        int mines = 0, portals = 0;
        sf_nsev ev;
        while (sf_nsess_event(&cl[1].s, &ev)) {
            if (ev.kind == SF_NSE_MSG && ev.info == SF_NI_ACTION && ev.len == SF_NP_ACTION_SZ) {
                sf_np_action q;
                sf_np_dec_action(ev.data, ev.len, &q);
                if (q.d[3] == 0x2c && q.d[8] == 5) mines++;
                if (q.d[3] == 0x16 && q.d[9] == 300) portals++;
            }
            sf_nsev_free(&ev);
        }
        CHECK(mines == 1 && portals == 1);
        CHECK(cl[1].s.portals[1].active == 1 && cl[1].s.portals[1].x == 300 && cl[1].s.portals[1].map == 1);
        CHECK(hs.portals[1].active == 1);
        (void)has_event(&hs, SF_NSE_NONE, 0);

        /* a map change (info 0xe): the host gets a message, Alice the snapshot and three markers, Bob the relay */
        CHECK(!sf_nsess_waiting(&cl[0].s));
        sf_np_mapchg mc = { 1, 1, 2, 3, 0, 0, 0, 0, -1 };
        cl[0].s.snap_cb = NULL;
        sf_nsess_local_mapchange(&cl[0].s, &mc, 0, 500, 600, 1);
        CHECK(sf_nsess_waiting(&cl[0].s));
        sf_nsess_local_tick(&cl[0].s, 1, 2, 500, 600, 1, 2, 0, 0); /* no streams while waiting */
        CHECK(!cl[0].s.have_walk || cl[0].s.last_walk.map != 2);
        settle(&h, &hs, cl, 2);
        CHECK(!sf_nsess_waiting(&cl[0].s) && cl[0].s.barrier_bits == 7);
        CHECK(hs.pl[1].map == 2 && cl[1].s.pl[1].map == 2);
        int got_mc = 0, got_sync = 0;
        while (sf_nsess_event(&hs, &ev)) {
            if (ev.kind == SF_NSE_MSG && ev.info == SF_NI_MAPCHG) {
                sf_np_mapchg q;
                got_mc = sf_np_dec_mapchg(ev.data, ev.len, &q) == 0 && q.slot == 1 && q.to_map == 2 && q.entry == 3;
            }
            sf_nsev_free(&ev);
        }
        while (sf_nsess_event(&cl[0].s, &ev)) { if (ev.kind == SF_NSE_SYNCED) got_sync = 1; sf_nsev_free(&ev); }
        CHECK(got_mc && got_sync);
        /* the same map again: only the hard position, no wait; serial bumped by the reset flag on both ends */
        int ser = cl[0].s.pl[1].serial;
        sf_np_mapchg same = { 1, 2, 2, 0, 1, 0, 0, 0, -1 };
        sf_nsess_local_mapchange(&cl[0].s, &same, 1, 700, 800, 3);
        CHECK(!sf_nsess_waiting(&cl[0].s) && cl[0].s.pl[1].serial == ser + 1);
        settle(&h, &hs, cl, 2);
        CHECK(hs.pl[1].x == 700 && hs.pl[1].serial == ser + 1 && cl[1].s.pl[1].y == 800);
        /* walk back to map 1 for the rest of the test */
        sf_np_mapchg back = { 1, 2, 1, 0, 0, 0, 0, 0, -1 };
        sf_nsess_local_mapchange(&cl[0].s, &back, 0, 100, 100, 0);
        settle(&h, &hs, cl, 2);
        CHECK(!sf_nsess_waiting(&cl[0].s)); /* the barrier bits stay set (the original never clears them) */
        while (sf_nsess_event(&hs, &ev)) sf_nsev_free(&ev);

        /* game messages: the host applies a client's hurt packet, a client gets the host's death packet */
        sf_np_hurt hu = { 1, 1, 14000003, 0, 25, 0, 640, 480 };
        uint8_t hb[SF_NP_HURT_SZ];
        sf_np_enc_hurt(hb, sizeof hb, &hu);
        sf_nsess_send(&cl[0].s, -1, 0, SF_NI_HURT, hb, sizeof hb, -1, 0);
        sf_np_death dt;
        memset(&dt, 0, sizeof dt);
        dt.d[0] = 1; dt.d[1] = 1; dt.d[2] = 14000003; dt.d[5] = 25;
        uint8_t db[SF_NP_DEATH_SZ];
        sf_np_enc_death(db, sizeof db, &dt);
        sf_nsess_send(&hs, -1, 0, SF_NI_DEATH, db, sizeof db, -1, 0);
        sf_nsess_send_map(&hs, -1, 2, 0, SF_NI_REVIVE, db, SF_NP_REVIVE_SZ, -1, 0); /* nobody is on map 2 */
        settle(&h, &hs, cl, 2);
        int hurt_h = 0, death_c = 0, rev = 0;
        while (sf_nsess_event(&hs, &ev)) {
            sf_np_hurt q;
            if (ev.kind == SF_NSE_MSG && ev.info == SF_NI_HURT && ev.slot == 1 && sf_np_dec_hurt(ev.data, ev.len, &q) == 0)
                hurt_h = q.enemy == 14000003 && q.damage == 25;
            sf_nsev_free(&ev);
        }
        while (sf_nsess_event(&cl[0].s, &ev)) {
            if (ev.kind == SF_NSE_MSG && ev.info == SF_NI_DEATH) death_c = 1;
            if (ev.kind == SF_NSE_MSG && ev.info == SF_NI_REVIVE) rev = 1;
            sf_nsev_free(&ev);
        }
        CHECK(hurt_h && death_c && !rev);
        /* a client may not send what only the host sends (0x21, 0x24): counted, not delivered */
        bad = hs.bad_packets;
        sf_nend_send(&cl[0].c.e, 0, SF_NI_NETFLAG, hb, SF_NP_NETFLAG_SZ, -1, 0, 0);
        settle(&h, &hs, cl, 2);
        CHECK(hs.bad_packets == bad + 1);
    }

    /* Alice leaves: the host drops her and tells Bob */
    for (int i = 0; i < 6; i++) sf_nsock_fail(&cl[0].pr[i].c);
    for (int i = 0; i < 6; i++) sf_nsock_fail(&cl[0].pr[i].h);
    cl[0].live = 0;
    settle(&h, &hs, cl, 2);
    CHECK(!hs.pl[1].in_use && !cl[1].s.pl[1].in_use);
    CHECK(has_event(&hs, SF_NSE_LEFT, 1) && has_event(&cl[1].s, SF_NSE_LEFT, 1));
    sf_nsess_tick(&cl[0].s);
    CHECK(cl[0].s.failed);

    /* a build mismatch is refused */
    {
        sf_nclient bad;
        static pair_t bpr[6];
        sf_np_player r3 = make_rec("Eve", 1, 1, 1);
        sf_nsess bs;
        sf_nclient_init(&bad);
        sf_nsess_client_init(&bs, &bad, &r3);
        connect_client(&h, &bad, bpr);
        cl_t tmp = { 0 };
        (void)tmp;
        /* send info 1 by hand with a different triple */
        for (int round = 0; round < 60; round++) {
            run_pairs(bpr, 6);
            sf_nsess_tick(&hs);
            sf_npkt *pk = sf_npq_find(&bad.e.recvq, 0, SF_NI_SLOT);
            if (pk) {
                sf_np_join *jn = calloc(1, sizeof *jn);
                jn->a = 9; jn->b = 1; jn->c = 0; jn->rec = r3;
                uint8_t *jb = malloc(SF_NP_JOIN_SZ);
                sf_np_enc_join(jb, SF_NP_JOIN_SZ, jn);
                sf_nend_send(&bad.e, 0, SF_NI_JOIN, jb, SF_NP_JOIN_SZ, -1, 0, 0);
                free(jb); free(jn);
                sf_npq_remove(&bad.e.recvq, pk);
            }
        }
        CHECK(has_event(&hs, SF_NSE_REFUSED, -1));
        CHECK(!hs.pl[1].in_use && !hs.pl[3].in_use);
        for (int i = 0; i < 6; i++) { sf_nsock_destroy(&bpr[i].c); sf_nsock_destroy(&bpr[i].h); }
        sf_nclient_destroy(&bad);
    }
    /* the third number is the hard mods' hash: the same set joins, another one (or none against some) is refused */
    {
        const char *ab[] = { "auto_gold", "other" }, *ba[] = { "other", "auto_gold" };
        const uint32_t one = sf_net_mods_hash(ab, 1), two = sf_net_mods_hash(ab, 2);
        CHECK(sf_net_mods_hash(NULL, 0) == 0 && sf_net_build_c == SF_NET_BUILD_C);
        CHECK(one == 0xa034c559u); /* never changes: other builds compare it */
        CHECK(two && two != one && two == sf_net_mods_hash(ba, 2));
        const struct { uint32_t host, client; } T[] = { { 0, 0 }, { two, two }, { two, one }, { 0, one }, { one, 0 } };
        for (int t = 0; t < 5; t++) {
            static cl_t m;
            sf_np_player r4 = make_rec("Mia", 1, 1, 1);
            memset(&m, 0, sizeof m);
            sf_nclient_init(&m.c);
            sf_nsess_client_init(&m.s, &m.c, &r4);
            connect_client(&h, &m.c, m.pr);
            for (int round = 0; round < 60; round++) {
                run_pairs(m.pr, 6);
                sf_net_build_c = T[t].host;
                sf_nsess_tick(&hs);
                sf_net_build_c = T[t].client;
                sf_nsess_tick(&m.s);
            }
            const int same = T[t].host == T[t].client;
            CHECK(has_event(&hs, same ? SF_NSE_JOINED : SF_NSE_REFUSED, -1));
            CHECK(same ? m.s.join_state == 5 : m.s.join_state == 2);
            for (int i = 0; i < 6; i++) { sf_nsock_fail(&m.pr[i].c); sf_nsock_fail(&m.pr[i].h); }
            sf_nsess_tick(&hs);
            sf_nsess_tick(&m.s);
            CHECK(m.s.failed);
            for (int i = 0; i < 6; i++) { sf_nsock_destroy(&m.pr[i].c); sf_nsock_destroy(&m.pr[i].h); }
            sf_nsess_free(&m.s);
            sf_nclient_destroy(&m.c);
        }
        sf_net_build_c = SF_NET_BUILD_C;
    }
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 6; i++) { sf_nsock_destroy(&cl[k].pr[i].c); sf_nsock_destroy(&cl[k].pr[i].h); }
        sf_nclient_destroy(&cl[k].c);
    }
    sf_nhost_destroy(&h);
}

int main(void) {
    test_session();
    test_layouts();
    test_queue();
    test_transport();
    test_seats_and_ids();
    test_bad_frames();
    printf("net_test: %d checks, %d failed\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
