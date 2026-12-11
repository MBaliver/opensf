#include "i18n.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"

static char *dup_str(const char *s) {
    size_t n = strlen(s);
    char *out = malloc(n + 1);
    if (out) memcpy(out, s, n + 1);
    return out;
}

static char *trim_span(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = 0;
    return s;
}

static void unescape_nl(char *s) {
    char *r = s, *w = s;
    while (*r) {
        if (r[0] == '\\' && r[1] == 'n') {
            *w++ = '\n';
            r += 2;
        } else {
            *w++ = *r++;
        }
    }
    *w = 0;
}

void sf_i18n_init(sf_i18n *db) {
    memset(db, 0, sizeof *db);
}

void sf_i18n_free(sf_i18n *db) {
    for (int i = 0; i < db->count; i++) {
        free(db->entries[i].key);
        free(db->entries[i].val);
    }
    free(db->entries);
    memset(db, 0, sizeof *db);
}

int sf_i18n_set(sf_i18n *db, const char *key, const char *val) {
    if (!key || !*key || !val) return -1;
    for (int i = 0; i < db->count; i++) {
        if (strcmp(db->entries[i].key, key) == 0) {
            char *nv = dup_str(val);
            if (!nv) return -1;
            free(db->entries[i].val);
            db->entries[i].val = nv;
            return 0;
        }
    }
    if (db->count == db->cap) {
        int ncap = db->cap ? db->cap * 2 : 32;
        sf_i18n_entry *tmp = realloc(db->entries, (size_t)ncap * sizeof *tmp);
        if (!tmp) return -1;
        db->entries = tmp;
        db->cap = ncap;
    }
    char *nk = dup_str(key);
    char *nv = dup_str(val);
    if (!nk || !nv) {
        free(nk);
        free(nv);
        return -1;
    }
    db->entries[db->count].key = nk;
    db->entries[db->count].val = nv;
    db->count++;
    return 0;
}

int sf_i18n_load_file(sf_i18n *db, const char *path) {
    long len;
    uint8_t *raw = sf_read_file(path, &len);
    if (!raw) return -1;
    raw[len] = 0;

    char *p = (char *)raw;
    while (*p) {
        char *eol = strchr(p, '\n');
        char *next = eol ? eol + 1 : p + strlen(p);
        if (eol) *eol = 0;
        char *line = trim_span(p);
        if (*line && *line != '#') {
            char *eq = strchr(line, '=');
            if (eq) {
                *eq = 0;
                char *k = trim_span(line);
                char *v = trim_span(eq + 1);
                unescape_nl(v);
                sf_i18n_set(db, k, v);
            }
        }
        p = next;
    }
    free(raw);
    return 0;
}

const char *sf_tr(const sf_i18n *db, const char *key, const char *fallback) {
    if (!key) return fallback ? fallback : "";
    for (int i = 0; i < db->count; i++)
        if (strcmp(db->entries[i].key, key) == 0) return db->entries[i].val;
    return fallback ? fallback : key;
}

int sf_sjis_lead_at(const char *s, int n) {
    int i = 0;
    if (n < 0) return 0;
    do {
        unsigned char c = (unsigned char)s[i];
        if (c >= 0x80 && (c <= 0x9f || c >= 0xe0)) {
            if (i == n) return 1;
            i++;
        }
        i++;
    } while (i <= n);
    return 0;
}

int sf_text_width_before(const char *s, int cur) {
    return (cur > 1 && sf_sjis_lead_at(s, cur - 2)) ? 2 : 1;
}

int sf_text_width_at(const char *s, int cur) {
    return sf_sjis_lead_at(s, cur) ? 2 : 1;
}
