#include "fs.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>

uint8_t *sf_read_file(const char *path, long *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *buf = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long n = ftell(f);
        if (n >= 0 && fseek(f, 0, SEEK_SET) == 0) {
            buf = malloc((size_t)n + 1);
            if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
                free(buf);
                buf = NULL;
            } else if (buf) {
                *len = n;
            }
        }
    }
    fclose(f);
    return buf;
}

int sf_path_ci(char *out, size_t outsz, const char *dir, const char *name) {
    snprintf(out, outsz, "%s/%s", dir, name);
    FILE *f = fopen(out, "rb");
    if (f) { fclose(f); return 1; }
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    int found = 0;
    while ((e = readdir(d))) {
        if (!strcasecmp(e->d_name, name)) {
            snprintf(out, outsz, "%s/%s", dir, e->d_name);
            found = 1;
            break;
        }
    }
    closedir(d);
    return found;
}
