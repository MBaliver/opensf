/* The card game behind STARTCARDGAME: blackjack against the house. */
#ifndef SF_CARD_H
#define SF_CARD_H
#include <stdint.h>

#include "combat.h"

enum { SF_CARD_HAND_MAX = 16, SF_CARD_DOWN = (int32_t)0x80000000u, SF_CARD_BACK = 53 };

/* A card is suit << 16 | rank (suit 0..3, rank 1 = ace .. 13 = king),
 * SF_CARD_DOWN while it lies face down. */
typedef struct {
    int n;
    int32_t c[SF_CARD_HAND_MAX];
} sf_card_hand;

typedef struct {
    sf_card_hand house, player;
} sf_card_table;

/* Deals one card nobody holds yet to `h` (house or player of `t`) as 0x4035a0 does: rand() % 52
 * (% 53 with `joker`: index 52 is the joker, suit 4 rank 0), drawn again for as long as the card is
 * on the table. `rng` is the game's rand(). Returns 0 if the hand is full. */
int sf_card_deal(sf_card_table *t, sf_card_hand *h, sf_rng *rng, int face_down, int joker);
/* Turns every card of the hand face up. */
void sf_card_reveal(sf_card_hand *h);
/* Best total under 22 (aces 1 or 11, faces 10); -1 = bust. */
int sf_card_value(const sf_card_hand *h);
/* 1 = the player wins, 2 = the house wins, 0 = a draw. */
int sf_card_result(const sf_card_table *t);
/* Card.Njp pattern for a card (SF_CARD_BACK when face down). */
int sf_card_pattern(int32_t card);

#endif
