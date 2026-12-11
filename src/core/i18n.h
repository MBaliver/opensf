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

/* RK_CheckStringSJIS (RK_FUNCTION 0x10004e80): 1 when byte position n of s is the
 * lead byte of a double-byte pair (lead bytes 0x80..0x9f and 0xe0..0xff, walked from
 * the start of the string), else 0. */
int sf_sjis_lead_at(const char *s, int n);
/* Width in bytes of the character before / at the cursor: 2 when it is a pair. */
int sf_text_width_before(const char *s, int cur);
int sf_text_width_at(const char *s, int cur);

#endif
