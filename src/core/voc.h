/* Audio bank files (.Voc, "VoiceData  V003"): BGM tracks and SFX banks.
 *
 * Each file stores `count` uncompressed PCM clips (8-bit unsigned or 16-bit
 * signed little-endian, mono or stereo) with an embedded WAVEFORMATEX header. */
#ifndef SF_VOC_H
#define SF_VOC_H

#include <stdint.h>

typedef struct {
    char name[256];
    int32_t flags;       /* 0 in all shipped files */
    uint16_t format_tag; /* 1 = PCM */
    uint16_t channels;   /* 1 = mono, 2 = stereo */
    uint32_t sample_rate;
    uint16_t bits;       /* 8 (unsigned) or 16 (signed LE) */
    uint32_t size;       /* PCM payload size in bytes */
    uint8_t *pcm;        /* owned buffer of `size` bytes */
} sf_voc_clip;

typedef struct {
    int version;
    int count;
    int32_t extra;       /* copies beyond the first of every clip: 0 in BGM files, 4 in Voice00.Voc */
    sf_voc_clip *clips;
} sf_voc;

/* Parses a .Voc buffer. Returns bytes consumed, or -1 on error. */
int sf_voc_parse(sf_voc *v, const uint8_t *data, long len);
/* Loads and parses a .Voc file. Returns 0 on success, -1 on error. */
int sf_voc_load(sf_voc *v, const char *path);
void sf_voc_free(sf_voc *v);

#endif
