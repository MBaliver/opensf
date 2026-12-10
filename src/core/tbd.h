/* Parameter lookup tables (System/Game/Parameter/Table.Tbd, "TABLE DATA V000").
 *
 * Holds numeric and bitwise-inverted (~b) string tables keyed by `table_no`
 * (area costs/maps, quest descriptions, spell tooltips, companion names, etc.). */
#ifndef SF_TBD_H
#define SF_TBD_H

#include <stdint.h>

typedef struct {
    int32_t table_no;
    int32_t rows, cols;
    int32_t *values; /* rows * cols ints, row-major */
    char **strings;  /* rows * cols strings (NULL when empty), row-major */
} sf_tbd_table;

typedef struct {
    sf_tbd_table *tables;
    int count;
} sf_tbd;

/* Parses a Table.Tbd buffer. Returns bytes consumed, or -1 on error. */
int sf_tbd_parse(sf_tbd *out, const uint8_t *data, long len);
/* Loads and parses a Table.Tbd file. Returns 0 on success, -1 on error. */
int sf_tbd_load(sf_tbd *out, const char *path);
void sf_tbd_free(sf_tbd *tbd);

const sf_tbd_table *sf_tbd_find(const sf_tbd *tbd, int32_t table_no);
int32_t sf_tbd_get_int(const sf_tbd_table *t, int row, int col, int32_t fallback);
const char *sf_tbd_get_str(const sf_tbd_table *t, int row, int col);

#endif
