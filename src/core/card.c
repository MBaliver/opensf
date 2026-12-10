#include "card.h"

static int holds(const sf_card_hand *h, int32_t card) {
    for (int i = 0; i < h->n; i++)
        if ((h->c[i] & ~SF_CARD_DOWN) == card) return 1;
    return 0;
}

int sf_card_deal(sf_card_table *t, sf_card_hand *h, uint32_t roll, int face_down) {
    if (h->n >= SF_CARD_HAND_MAX) return 0;
    /* The engine rerolls until it finds a free card; walking on from the roll
     * gives the same set of outcomes without looping. */
    for (int k = 0; k < 52; k++) {
        int idx = (int)((roll + (uint32_t)k) % 52u);
        int32_t card = (int32_t)(idx / 13) << 16 | (idx % 13 + 1);
        if (holds(&t->house, card) || holds(&t->player, card)) continue;
        h->c[h->n++] = card | (face_down ? SF_CARD_DOWN : 0);
        return 1;
    }
    return 0;
}

void sf_card_reveal(sf_card_hand *h) {
    for (int i = 0; i < h->n; i++) h->c[i] &= ~SF_CARD_DOWN;
}

int sf_card_value(const sf_card_hand *h) {
    int sum = 0, aces = 0;
    for (int i = 0; i < h->n; i++) {
        int rank = h->c[i] & 0xffff;
        if (rank == 1) aces++;
        else sum += rank > 10 ? 10 : rank;
    }
    /* An ace counts 11 while the aces after it still fit as 1s. */
    for (; aces > 0; aces--) sum += 21 - sum >= aces + 10 ? 11 : 1;
    return sum > 21 ? -1 : sum;
}

int sf_card_result(const sf_card_table *t) {
    int house = sf_card_value(&t->house), you = sf_card_value(&t->player);
    if (house < you) return 1;
    if (you < house) return 2;
    if (you == 21) { /* two-card 21 beats a longer 21 */
        if (t->house.n == 2 && t->player.n != 2) return 2;
        if (t->house.n != 2 && t->player.n == 2) return 1;
    }
    return 0;
}

int sf_card_pattern(int32_t card) {
    if (card & SF_CARD_DOWN) return SF_CARD_BACK;
    return (card >> 16 & 15) * 13 + (card & 0xffff) - 1;
}
