/* Explored-map masks (Save/M<scenario:8><layer:2>.msk): a 1-bit Windows BMP
 * at 1/10 of the map's pixel size whose first pixel byte is a checksum. */
#ifndef SF_MSK_H
#define SF_MSK_H
#include <stdint.h>

typedef struct {
    int w, h;
    uint8_t *seen;   /* w*h, top row first: 1 = explored */
} sf_msk;

/* A fresh, fully hidden mask for a map of map_w x map_h pixels. */
int sf_msk_init(sf_msk *m, int map_w, int map_h);
/* Reads a file into a mask made by sf_msk_init. As the engine does, a file
 * of another size or with a bad checksum is ignored (-1, mask untouched). */
int sf_msk_parse(sf_msk *m, const uint8_t *data, long len);
int sf_msk_load(sf_msk *m, const char *path);
/* Serializes it the way the engine writes it; free() the result. */
uint8_t *sf_msk_write(const sf_msk *m, long *len);
/* Marks explored the w x h rectangle at (x, y), in mask pixels. */
void sf_msk_reveal(sf_msk *m, int x, int y, int w, int h);
void sf_msk_free(sf_msk *m);

#endif
