#include "crt_rand.h"

void sf_rng_seed(sf_rng *r, uint32_t seed) {
    r->state = seed;
    r->draws = 0;
}

sf_rng sf_crt = { 1u, 0 };
void (*sf_crt_trace_hook)(void);

int sf_rng_next(sf_rng *r) {
    if (sf_crt_trace_hook && r == &sf_crt) sf_crt_trace_hook();
    r->state = r->state * 214013u + 2531011u;
    r->draws++;
    return (int)((r->state >> 16) & 0x7fffu);
}


void sf_crt_srand(uint32_t seed) { sf_rng_seed(&sf_crt, seed); }
int sf_crt_rand(void) { return sf_rng_next(&sf_crt); }
int sf_crt_rand_cb(void *unused) { (void)unused; return sf_rng_next(&sf_crt); }
