/* Simple key -> value string table for UI and game-text localization.
 * External files use UTF-8 "key = value" lines (# starts a comment). */
#ifndef SF_I18N_H
#define SF_I18N_H

typedef struct {
    char *key;
    char *val;
} sf_i18n_entry;

typedef struct {
    sf_i18n_entry *entries;
    int count, cap;
} sf_i18n;

void sf_i18n_init(sf_i18n *db);
void sf_i18n_free(sf_i18n *db);
int sf_i18n_set(sf_i18n *db, const char *key, const char *val);
/* Loads key=value pairs from a text file (merging/overriding existing keys).
 * Returns 0 on success, -1 if file cannot be read. */
int sf_i18n_load_file(sf_i18n *db, const char *path);
/* Looks up `key`; returns `fallback` (or `key` if fallback is NULL) when absent. */
const char *sf_tr(const sf_i18n *db, const char *key, const char *fallback);

#endif
