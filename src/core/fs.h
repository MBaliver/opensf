#ifndef SF_FS_H
#define SF_FS_H

#include <stddef.h>
#include <stdint.h>

/* Reads a whole file. Returns a malloc'd buffer (caller frees) or NULL. */
uint8_t *sf_read_file(const char *path, long *len);

/* Joins dir + "/" + name into out, matching `name` case-insensitively
 * against the directory's entries (the game was made for Windows, its data
 * refers to files with the wrong case). Falls back to the name as given.
 * Returns 1 if an existing file was found. */
int sf_path_ci(char *out, size_t outsz, const char *dir, const char *name);

#endif
