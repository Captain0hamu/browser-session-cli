#include "bsess_tab.h"
#include <stdlib.h>
#include <string.h>

bool bs_tab_string_equal(const char *a, const char *b)
{
    return a && b ? !strcmp(a, b) : a == b;
}

bool bs_tab_matches(const bs_tab_metadata *tab, const bs_tab_query *q)
{
    return (!q->id || bs_tab_string_equal(tab->id, q->id)) &&
           (!q->url || bs_tab_string_equal(tab->url, q->url)) &&
           (!q->context || bs_tab_string_equal(tab->context, q->context)) &&
           (!q->generation || bs_tab_string_equal(tab->generation, q->generation)) &&
           (!q->ref || bs_tab_string_equal(tab->ref, q->ref));
}

bs_tab_selection bs_tab_select(const bs_tab_metadata *tabs, size_t count, const bs_tab_query *q)
{
    bs_tab_selection result = {BS_TAB_ABSENT, 0};
    for (size_t i = 0; i < count; ++i) {
        if (!bs_tab_matches(&tabs[i], q))
            continue;
        if (result.status == BS_TAB_OK)
            return (bs_tab_selection){BS_TAB_AMBIGUOUS, 0};
        result = (bs_tab_selection){BS_TAB_OK, i};
    }
    return result;
}

bool bs_tab_binding_usable(const bs_tab_metadata *tab)
{
    return tab && tab->id && *tab->id && tab->url && tab->generation && *tab->generation;
}

bs_tab_selection bs_tab_revalidate(const bs_tab_metadata *before,
                                   const bs_tab_metadata *tabs, size_t count)
{
    if (!bs_tab_binding_usable(before))
        return (bs_tab_selection){BS_TAB_CHANGED, 0};
    bs_tab_selection found = bs_tab_select(tabs, count, &(bs_tab_query){.id = before->id});
    if (found.status != BS_TAB_OK)
        return found;
    const bs_tab_metadata *after = &tabs[found.index];
    if (!bs_tab_binding_usable(after) || !bs_tab_string_equal(before->url, after->url) ||
        !bs_tab_string_equal(before->context, after->context) ||
        !bs_tab_string_equal(before->generation, after->generation))
        return (bs_tab_selection){BS_TAB_CHANGED, 0};
    return found;
}

bool bs_tab_short_ref(const char *s)
{
    if (!s || *s < '1' || *s > '9')
        return false;
    while (*s >= '0' && *s <= '9')
        ++s;
    if (*s++ != ':' || *s < '1' || *s > '9')
        return false;
    while (*s >= '0' && *s <= '9')
        ++s;
    return !*s;
}

const char *bs_tab_offline_ref(const bs_tab_metadata *tab)
{
    if (!tab->id || !tab->generation || !*tab->generation)
        return NULL;
    size_t n = strlen(tab->generation);
    if (strncmp(tab->id, tab->generation, n) || tab->id[n] != ':' ||
        !bs_tab_short_ref(tab->id + n + 1))
        return NULL;
    return tab->id + n + 1;
}

void bs_tab_batch_free(bs_tab_batch *batch)
{
    free(batch->items);
    *batch = (bs_tab_batch){0};
}

bs_tab_selection bs_tab_cache_resolve(const bs_tab_cache *cache, const char *profile,
                                      const char *context, bool clock_available, int64_t now,
                                      const bs_tab_metadata *current, size_t count, const char *ref)
{
    bs_tab_selection invalid = {BS_TAB_CHANGED, 0};
    /* Unsigned subtraction avoids overflow even for hostile integer timestamps. */
    if (!clock_available || cache->created > now ||
        (uint64_t)now - (uint64_t)cache->created > 300 || !profile || !cache->profile ||
        !bs_tab_string_equal(profile, cache->profile) ||
        !bs_tab_string_equal(context, cache->context) || !bs_tab_short_ref(ref))
        return invalid;
    size_t projected = 0;
    for (size_t i = 0; i < count; ++i) {
        const bs_tab_metadata *tab = &current[i];
        const char *alias = bs_tab_offline_ref(tab);
        if (!alias)
            continue;
        if (!tab->context || projected >= cache->entries.count)
            return invalid;
        const bs_tab_metadata *saved = &cache->entries.items[projected++];
        if (!bs_tab_string_equal(alias, saved->ref) ||
            !bs_tab_string_equal(tab->id, saved->id) ||
            !bs_tab_string_equal(tab->context, saved->context) ||
            !bs_tab_string_equal(tab->generation, saved->generation))
            return invalid;
    }
    if (projected != cache->entries.count)
        return invalid;
    return bs_tab_select(cache->entries.items, cache->entries.count, &(bs_tab_query){.ref = ref});
}
