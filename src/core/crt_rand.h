/* The C runtime's rand(), the one random stream of the original (0x467c6e).
 *
 * ShadowFlare.exe never calls srand and the DLLs never call rand, so every roll of the game
 * (combat, loot, GETRANDAM, the bar sparks, map-load phases, ...) draws from this single
 * stream of the main thread, which the runtime starts at seed 1 (_initptd, 0x469110):
 *   seed = seed * 214013 + 2531011; return (seed >> 16) & 0x7fff;
 * sf_crt is that stream. Sites call sf_rng_next(&sf_crt) in the order the original draws. */
#ifndef SF_CRT_RAND_H
#define SF_CRT_RAND_H

#include <stdint.h>

typedef struct {
    uint32_t state;
    uint64_t draws; /* calls since the last seed: the difftest harness compares it with the original's */
} sf_rng;

/* A stand-alone generator of the same recurrence (tests, tools). */
void sf_rng_seed(sf_rng *r, uint32_t seed);
int sf_rng_next(sf_rng *r); /* 0..32767 */

/* The game's stream, initially seed 1 like a process that never calls srand. */
extern sf_rng sf_crt;
void sf_crt_srand(uint32_t seed);
int sf_crt_rand(void);
int sf_crt_rand_cb(void *unused); /* as a host `int (*)(void *)` callback */

/* Debug: called before every draw of sf_crt when set (tools/difftest: who draws, per tick). */
extern void (*sf_crt_trace_hook)(void);

#endif
