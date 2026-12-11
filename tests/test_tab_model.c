#include "bsess.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef BS_TAB_WRAP_ALLOCATIONS
static bool fail_allocation;
void *__real_calloc(size_t count, size_t size);
void *__wrap_calloc(size_t count, size_t size)
{
    return fail_allocation ? NULL : __real_calloc(count, size);
}
#endif

static void selection(void)
{
    bs_tab_metadata tabs[] = {
        {.id = "opaque:1:2", .url = "https://example.test/?x=1#f", .context = "01",
         .generation = "instance", .title = "before"},
        {.id = "other", .url = "https://example.test/?x=1#f", .context = "1",
         .generation = "instance"}};
    bs_tab_query q = {.id = "opaque:1:2"};
    assert(bs_tab_select(tabs, 2, &q).status == BS_TAB_OK);
    q.id = "1:2";
    assert(bs_tab_select(tabs, 2, &q).status == BS_TAB_ABSENT);
    q = (bs_tab_query){.url = tabs[0].url};
    assert(bs_tab_select(tabs, 2, &q).status == BS_TAB_AMBIGUOUS);
    q.context = "01";
    assert(bs_tab_select(tabs, 2, &q).index == 0);
    q.context = "1";
    assert(bs_tab_select(tabs, 2, &q).index == 1);
    q.url = "https://example.test/?x=1";
    assert(bs_tab_select(tabs, 2, &q).status == BS_TAB_ABSENT);
    q.url = "https://example.test/?x=2#f";
    assert(bs_tab_select(tabs, 2, &q).status == BS_TAB_ABSENT);
    q = (bs_tab_query){.generation = "different"};
    assert(bs_tab_select(tabs, 2, &q).status == BS_TAB_ABSENT);
    bs_tab_metadata binding = tabs[0];
    tabs[0].title = "after";
    assert(bs_tab_revalidate(&binding, tabs, 2).status == BS_TAB_OK);
    tabs[0].generation = "new instance";
    assert(bs_tab_revalidate(&binding, tabs, 2).status == BS_TAB_CHANGED);
    tabs[0] = binding;
    tabs[0].context = NULL;
    assert(bs_tab_revalidate(&binding, tabs, 2).status == BS_TAB_CHANGED);
    binding.context = NULL;
    assert(bs_tab_revalidate(&binding, tabs, 2).status == BS_TAB_OK);
    tabs[0].context = "";
    assert(bs_tab_revalidate(&binding, tabs, 2).status == BS_TAB_CHANGED);
    binding.context = "";
    assert(bs_tab_revalidate(&binding, tabs, 2).status == BS_TAB_OK);
    tabs[1] = tabs[0];
    tabs[1].url = "https://other.test/";
    assert(bs_tab_select(tabs, 2, &(bs_tab_query){.id = binding.id}).status == BS_TAB_AMBIGUOUS);
    assert(bs_tab_select(tabs, 2, &(bs_tab_query){.id = binding.id, .url = binding.url}).status == BS_TAB_OK);
    assert(bs_tab_revalidate(&binding, tabs, 2).status == BS_TAB_AMBIGUOUS);
    binding.generation = NULL;
    assert(!bs_tab_binding_usable(&binding));
    assert(bs_tab_revalidate(&binding, tabs, 2).status == BS_TAB_CHANGED);
    assert(!bs_tab_string_equal(NULL, ""));
    assert(bs_tab_string_equal(NULL, NULL));
}

static void aliases(void)
{
    const char *valid[] = {"1:1", "123:456", "999999999999999999999999:999999999999999999999"};
    const char *invalid[] = {NULL, "", "0:1", "1:0", "01:1", "1:01", "-1:2", "+1:2",
                             " 1:2", "1:2 ", "1:2:3", "1:", "1", ":1", "1:+2"};
    for (size_t i = 0; i < sizeof(valid) / sizeof(*valid); ++i)
        assert(bs_tab_short_ref(valid[i]));
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i)
        assert(!bs_tab_short_ref(invalid[i]));
    bs_tab_metadata tab = {.id = "gen:with:colons:1:2", .generation = "gen:with:colons"};
    assert(!strcmp(bs_tab_offline_ref(&tab), "1:2"));
    tab.generation = "gen";
    assert(!bs_tab_offline_ref(&tab));
    tab.generation = "gen:with:colons:1:2:longer";
    assert(!bs_tab_offline_ref(&tab));
    tab.generation = "";
    assert(!bs_tab_offline_ref(&tab));
}

static void cache_policy(void)
{
    bs_tab_metadata tabs[] = {
        {.id = "g:1:1", .generation = "g", .context = "", .ref = "1:1"},
        {.id = "g:1:2", .generation = "g", .context = "1", .ref = "1:2"}};
    bs_tab_metadata entries[] = {tabs[0], tabs[1]};
    bs_tab_cache cache = {.created = 1000, .profile = "hash", .entries = {entries, 2}};
#define RESOLVE(now) bs_tab_cache_resolve(&cache, "hash", NULL, true, now, tabs, 2, "1:1")
    assert(RESOLVE(1299).status == BS_TAB_OK);
    assert(RESOLVE(1300).status == BS_TAB_OK);
    assert(RESOLVE(1301).status == BS_TAB_CHANGED);
    assert(RESOLVE(999).status == BS_TAB_CHANGED);
    assert(bs_tab_cache_resolve(&cache, "hash", NULL, false, 1000, tabs, 2, "1:1").status == BS_TAB_CHANGED);
    assert(bs_tab_cache_resolve(&cache, "other", NULL, true, 1000, tabs, 2, "1:1").status == BS_TAB_CHANGED);
    assert(bs_tab_cache_resolve(&cache, "hash", "", true, 1000, tabs, 2, "1:1").status == BS_TAB_CHANGED);
    cache.context = "";
    assert(RESOLVE(1000).status == BS_TAB_CHANGED);
    cache.context = NULL;
    tabs[0].url = "new URL";
    tabs[0].title = "new title";
    assert(RESOLVE(1000).status == BS_TAB_OK);
    tabs[0].context = NULL;
    assert(RESOLVE(1000).status == BS_TAB_CHANGED);
    tabs[0] = entries[0];
    tabs[1].generation = "different";
    assert(RESOLVE(1000).status == BS_TAB_CHANGED);
    tabs[1] = entries[1];
    tabs[1].context = "01";
    assert(RESOLVE(1000).status == BS_TAB_CHANGED);
    tabs[1] = entries[1];
    tabs[0] = entries[1];
    tabs[1] = entries[0];
    assert(RESOLVE(1000).status == BS_TAB_CHANGED);
    tabs[0] = entries[0];
    tabs[1] = entries[1];
    assert(bs_tab_cache_resolve(&cache, "hash", NULL, true, 1000, tabs, 1, "1:1").status == BS_TAB_CHANGED);
    cache.entries.count = 1;
    assert(RESOLVE(1000).status == BS_TAB_CHANGED); /* Addition, not just selected entry. */
    cache.entries.count = 2;
    tabs[1] = tabs[0];
    entries[1] = entries[0];
    assert(RESOLVE(1000).status == BS_TAB_AMBIGUOUS);
    cache.created = INT64_MIN;
    assert(RESOLVE(INT64_MAX).status == BS_TAB_CHANGED);
    assert(RESOLVE(INT64_MIN).status == BS_TAB_AMBIGUOUS);
    cache.created = INT64_MAX;
    assert(RESOLVE(INT64_MIN).status == BS_TAB_CHANGED);
#undef RESOLVE
}

static json_t *parse(const char *text)
{
    json_t *out = json_loads(text, JSON_REJECT_DUPLICATES, NULL);
    assert(out);
    return out;
}

static void boundaries(void)
{
    bs_error error = {0};
    json_t *records = parse("[{\"id\":\"a:b\",\"url\":null,\"title\":null,\"extra\":42},{}]");
    char *before = json_dumps(records, JSON_COMPACT);
    bs_tab_batch batch = {0};
    assert(bs_tab_batch_decode(records, &batch, &error));
    assert(batch.count == 2 && !batch.items[0].url && !batch.items[0].context);
    assert(!batch.items[1].id && !batch.items[1].title);
    assert(!bs_tab_binding_usable(&batch.items[0]));
    bs_tab_batch_free(&batch);
    char *after = json_dumps(records, JSON_COMPACT);
    assert(!strcmp(before, after));
    free(before);
    free(after);
    const char *keys[] = {"id", "url", "context", "generation", "ref", "title"};
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); ++i) {
        json_t *record = json_array_get(records, 0);
        bs_tab_metadata view = {.id = "unchanged"};
        json_object_set_new(record, keys[i], json_integer(7));
        assert(!bs_tab_decode(record, &view, &error));
        assert(!strcmp(view.id, "unchanged"));
        assert(!bs_tab_batch_decode(records, &batch, &error));
        assert(error.code == BS_SOURCE && !batch.items && !batch.count);
        json_object_set_new(record, keys[i], json_null());
        assert(bs_tab_batch_decode(records, &batch, &error));
        bs_tab_batch_free(&batch);
        json_object_set_new(record, keys[i], json_string(""));
        assert(bs_tab_batch_decode(records, &batch, &error));
        bs_tab_batch_free(&batch);
        json_object_del(record, keys[i]);
    }
    json_array_append_new(records, json_integer(1));
    assert(!bs_tab_batch_decode(records, &batch, &error));
    assert(!batch.items && !batch.count);
    json_array_remove(records, 2);
#ifdef BS_TAB_WRAP_ALLOCATIONS
    fail_allocation = true;
    assert(!bs_tab_batch_decode(records, &batch, &error));
    fail_allocation = false;
    assert(error.code == BS_IO && !batch.items && !batch.count);
#endif
    json_decref(records);
    json_t *wire = parse("{\"version\":1,\"created\":1000,\"profile\":\"hash\",\"context\":null,"
                         "\"entries\":[{\"ref\":\"1:1\",\"id\":\"g:1:1\",\"context\":\"\",\"generation\":\"g\"}],"
                         "\"ignored\":true}");
    bs_tab_cache cache = {0};
#ifdef BS_TAB_WRAP_ALLOCATIONS
    fail_allocation = true;
    assert(!bs_tab_cache_decode(wire, &cache, &error));
    fail_allocation = false;
    assert(error.code == BS_IO && !cache.entries.items && !cache.profile);
#endif
    assert(bs_tab_cache_decode(wire, &cache, &error));
    assert(cache.created == 1000 && !cache.context && cache.entries.count == 1);
    bs_tab_batch_free(&cache.entries);
    json_t *entry = json_array_get(json_object_get(wire, "entries"), 0);
    json_object_set_new(entry, "extra", json_true());
    assert(!bs_tab_cache_decode(wire, &cache, &error));
    assert(!cache.entries.items);
    json_object_del(entry, "extra");
    const char *required[] = {"ref", "id", "context", "generation"};
    for (size_t i = 0; i < sizeof(required) / sizeof(*required); ++i) {
        json_t *value = json_incref(json_object_get(entry, required[i]));
        json_object_set_new(entry, required[i], json_null());
        assert(!bs_tab_cache_decode(wire, &cache, &error));
        json_object_set_new(entry, required[i], json_integer(1));
        assert(!bs_tab_cache_decode(wire, &cache, &error));
        json_object_del(entry, required[i]);
        assert(!bs_tab_cache_decode(wire, &cache, &error));
        json_object_set_new(entry, required[i], value);
    }
    json_object_del(wire, "context");
    assert(!bs_tab_cache_decode(wire, &cache, &error));
    json_object_set_new(wire, "context", json_null());
    json_object_set_new(wire, "profile", json_null());
    assert(!bs_tab_cache_decode(wire, &cache, &error));
    json_object_set_new(wire, "profile", json_string("hash"));
    json_object_set_new(wire, "context", json_integer(1));
    assert(!bs_tab_cache_decode(wire, &cache, &error));
    json_object_set_new(wire, "context", json_null());
    json_object_set_new(wire, "created", json_real(1000));
    assert(!bs_tab_cache_decode(wire, &cache, &error));
    json_object_set_new(wire, "created", json_integer(1000));
    json_object_set_new(wire, "version", json_string("1"));
    assert(!bs_tab_cache_decode(wire, &cache, &error));
    json_decref(wire);
}

int main(void)
{
    selection();
    aliases();
    cache_policy();
    boundaries();
    return 0;
}
