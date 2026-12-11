#ifndef BSESS_TAB_H
#define BSESS_TAB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Every string is borrowed: NULL is unknown, "" is known empty. Views must
 * be discarded before their backing records are changed or released. */
typedef struct {
    const char *id, *url, *context, *generation, *ref, *title;
} bs_tab_metadata;
/* Owns only items, never the strings or the original records. */
typedef struct {
    bs_tab_metadata *items;
    size_t count;
} bs_tab_batch;
/* Query NULL disables that constraint; unlike metadata NULL it does not mean
 * "must remain unknown". Use bs_tab_revalidate() to pin a nullable binding. */
typedef struct {
    const char *id, *url, *context, *generation, *ref;
} bs_tab_query;
typedef enum { BS_TAB_OK, BS_TAB_ABSENT, BS_TAB_AMBIGUOUS, BS_TAB_CHANGED } bs_tab_status;
typedef struct {
    bs_tab_status status;
    size_t index; /* Valid only for BS_TAB_OK. */
} bs_tab_selection;

bool bs_tab_string_equal(const char *a, const char *b);
bool bs_tab_matches(const bs_tab_metadata *tab, const bs_tab_query *query);
bs_tab_selection bs_tab_select(const bs_tab_metadata *tabs, size_t count,
                               const bs_tab_query *query);
bool bs_tab_binding_usable(const bs_tab_metadata *tab);
bs_tab_selection bs_tab_revalidate(const bs_tab_metadata *before,
                                   const bs_tab_metadata *tabs, size_t count);
bool bs_tab_short_ref(const char *text);
const char *bs_tab_offline_ref(const bs_tab_metadata *tab);
void bs_tab_batch_free(bs_tab_batch *batch);

/* Cache entries are the ordered four-field projection, not full tab records.
 * Time availability is explicit; the inclusive TTL guards aliases only. */
typedef struct {
    int64_t created;
    const char *profile, *context;
    bs_tab_batch entries;
} bs_tab_cache;
/* On success result.index addresses cache->entries.items, not current. */
bs_tab_selection bs_tab_cache_resolve(const bs_tab_cache *cache, const char *profile,
                                      const char *context, bool clock_available, int64_t now,
                                      const bs_tab_metadata *current, size_t count,
                                      const char *ref);

#endif
