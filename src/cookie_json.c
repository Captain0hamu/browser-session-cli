#include "bsess.h"

static bs_cookie_flag flag(const json_t *record, const char *key)
{
    json_t *v = json_object_get(record, key);
    return json_is_true(v) ? BS_COOKIE_TRUE : json_is_false(v) ? BS_COOKIE_FALSE : BS_COOKIE_UNKNOWN;
}

bs_cookie_metadata bs_cookie_decode(const json_t *record)
{
    json_t *expiry = json_object_get(record, "expires");
    return (bs_cookie_metadata){
        .name = bs_str(record, "name"), .domain = bs_str(record, "domain"),
        .path = bs_str(record, "path"),
        .context = json_string_value(json_object_get(record, "context")),
        .host_only = flag(record, "host_only"), .secure = flag(record, "secure"),
        .session_only = flag(record, "session_only"),
        .has_expiry = json_is_number(expiry), .expiry = json_number_value(expiry)};
}

json_t *bs_cookie_select(const json_t *records, const bs_cookie_query *query, double now, bs_error *e)
{
    if (!json_is_array(records)) {
        bs_fail(e, BS_SOURCE, "Invalid cookie records: expected an array of objects");
        return NULL;
    }
    json_t *selected = json_array(), *record;
    if (!selected)
        goto oom;
    size_t i;
    json_array_foreach(records, i, record) {
        if (!json_is_object(record)) {
            bs_fail(e, BS_SOURCE, "Invalid cookie records: expected an array of objects");
            json_decref(selected);
            return NULL;
        }
        bs_cookie_metadata view = bs_cookie_decode(record);
        if (bs_cookie_applies(&view, query, now) && json_array_append(selected, record)) {
            json_decref(selected);
            goto oom;
        }
    }
    return selected;
oom:
    bs_fail(e, BS_IO, "Out of memory");
    return NULL;
}
