/* The engine's fixed 256-byte substitution table, shared by Item.Ibn (applied
 * to the compressed payload) and Save/NNNN.Ssv (applied to the save body). */
#ifndef SF_SBOX_H
#define SF_SBOX_H

#include <stdint.h>

extern const uint8_t sf_sbox[256];

#endif
