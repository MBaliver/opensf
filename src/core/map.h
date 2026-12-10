/* A whole map as the engine loads it: Map/<name>.Map names which of four
 * layers exist; each lives in Map/<Layer>/<name>.<ext>:
 *   Pattern/<name>.Lst   pattern files used by the map, one slot per line
 *   Object/<name>.Obl    placed objects
 *   Animation/<name>.Anm animated objects
 *   Ground/<name>.Gnd    ground chips + walkability */
#ifndef SF_MAP_H
#define SF_MAP_H

#include "gnd.h"
#include "obl.h"
#include "upd.h"

typedef struct {
    int has[4];        /* Pattern, Object, Animation, Ground */
    int nslots;
    char **slot_names; /* as written in the .Lst, NULL for "?" */
    sf_upd **slots;    /* loaded pattern files, NULL if empty or missing */
    sf_gnd gnd;
    int has_gnd;
    sf_obl obl;
    int has_obl;
} sf_map;

/* root = the game folder (the one holding Map/). name = e.g. "3rd_1-1". */
int sf_map_load(sf_map *m, const char *root, const char *name);
void sf_map_free(sf_map *m);

static inline const sf_upd *sf_map_slot(const sf_map *m, int slot) {
    return (slot < 0 || slot >= m->nslots) ? 0 : m->slots[slot];
}

#endif
