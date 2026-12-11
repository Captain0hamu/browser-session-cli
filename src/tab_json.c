#include "bsess.h"
#include <stdlib.h>

bool bs_tab_decode(const json_t *record, bs_tab_metadata *out, bs_error *e)
{
    bs_tab_metadata view = {0};
    const char *keys[] = {"id", "url", "context", "generation", "ref", "title"};
    const char **fields[] = {&view.id, &view.url, &view.context, &view.generation,
                            &view.ref, &view.title};
    if (!json_is_object(record))
        goto invalid;
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); ++i) {
        json_t *value = json_object_get(record, keys[i]);
        if (value && !json_is_null(value) && !json_is_string(value))
            goto invalid;
        *fields[i] = json_string_value(value);
    }
    *out = view;
    return true;
invalid:
    bs_fail(e, BS_SOURCE, "Invalid tab metadata");
    return false;
}

bool bs_tab_batch_decode(const json_t *records, bs_tab_batch *out, bs_error *e)
{
    bs_tab_batch batch = {0};
    if (!json_is_array(records)) {
        bs_fail(e, BS_SOURCE, "Invalid tab metadata");
        return false;
    }
    batch.count = json_array_size(records);
    if (batch.count) {
        batch.items = calloc(batch.count, sizeof(*batch.items));
        if (!batch.items) {
            bs_fail(e, BS_IO, "Out of memory");
            return false;
        }
    }
    for (size_t i = 0; i < batch.count; ++i)
        if (!bs_tab_decode(json_array_get(records, i), &batch.items[i], e)) {
            bs_tab_batch_free(&batch);
            return false;
        }
    *out = batch;
    return true;
}

bool bs_tab_cache_decode(const json_t *record, bs_tab_cache *out, bs_error *e)
{
    bs_tab_cache cache = {0};
    json_t *created = json_object_get(record, "created");
    json_t *scope = json_object_get(record, "context");
    json_t *version = json_object_get(record, "version");
    cache.profile = json_string_value(json_object_get(record, "profile"));
    if (!json_is_integer(version) || json_integer_value(version) != 1 ||
        !json_is_integer(created) || !cache.profile ||
        (!json_is_null(scope) && !json_is_string(scope)))
        goto invalid;
    cache.created = (int64_t)json_integer_value(created);
    cache.context = json_string_value(scope);
    if (!bs_tab_batch_decode(json_object_get(record, "entries"), &cache.entries, e))
        return false;
    for (size_t i = 0; i < cache.entries.count; ++i) {
        bs_tab_metadata *entry = &cache.entries.items[i];
        if (json_object_size(json_array_get(json_object_get(record, "entries"), i)) != 4 ||
            !entry->ref || !entry->id || !entry->context || !entry->generation) {
            bs_tab_batch_free(&cache.entries);
            goto invalid;
        }
    }
    *out = cache;
    return true;
invalid:
    bs_fail(e, BS_SOURCE, "Invalid tab ref cache; run " BS_APP_NAME " tabs again");
    return false;
}
