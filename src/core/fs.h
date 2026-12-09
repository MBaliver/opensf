#ifndef SF_FS_H
#define SF_FS_H

#include <stdint.h>

/* Reads a whole file. Returns a malloc'd buffer (caller frees) or NULL. */
uint8_t *sf_read_file(const char *path, long *len);

#endif
