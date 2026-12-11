#include "bsess.h"
#include "bsess_session.h"
#include "default_patterns.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static bool strings(const json_t *list)
{
    if (!json_is_array(list) || json_array_size(list) > 512)
        return false;
    size_t i;
    json_t *v;
    json_array_foreach(list, i, v)
        if (!json_is_string(v) || json_string_length(v) > 2048)
            return false;
    return true;
}

static bool role_parse(const char *name, bs_session_role *role)
{
    for (int r = BS_ROLE_SESSION; r <= BS_ROLE_ID_TOKEN; r++)
        if (!strcmp(name, bs_session_role_name((bs_session_role)r))) {
            *role = (bs_session_role)r;
            return true;
        }
    return false;
}

static bool schema_valid(const json_t *rules)
{
    json_t *generic = json_object_get(rules, "generic");
    json_t *frameworks = json_object_get(rules, "frameworks"), *v;
    if (json_integer_value(json_object_get(rules, "schema_version")) != 1 ||
        !json_is_object(generic) || !json_is_array(frameworks) ||
        json_array_size(frameworks) > 128)
        return false;
    const char *key;
    bs_session_role role;
    json_object_foreach(generic, key, v)
        if (!role_parse(key, &role) || !strings(v))
            return false;
    size_t i;
    json_array_foreach(frameworks, i, v)
        if (!*bs_str(v, "id") || !*bs_str(v, "source") ||
            !strings(json_object_get(v, "names")) || !strings(json_object_get(v, "csrf_names")) ||
            !json_is_boolean(json_object_get(v, "chunked")) ||
            !(json_is_null(json_object_get(v, "csrf_hint")) ||
              json_is_string(json_object_get(v, "csrf_hint"))))
            return false;
    return true;
}

static bool names_decode(const json_t *array, bs_session_names *out)
{
    size_t n = json_array_size(array);
    if (!n)
        return true;
    out->items = calloc(n, sizeof *out->items);
    if (!out->items)
        return false;
    out->count = n;
    for (size_t i = 0; i < n; i++) {
        out->items[i] = strdup(json_string_value(json_array_get(array, i)));
        if (!out->items[i])
            return false;
    }
    return true;
}

static bool rules_decode(const json_t *json, bs_session_rules *out)
{
    json_t *generic = json_object_get(json, "generic");
    json_t *frameworks = json_object_get(json, "frameworks");
    size_t n = json_object_size(generic), m = json_array_size(frameworks);
    if (n) {
        out->generic = calloc(n, sizeof *out->generic);
        if (!out->generic)
            return false;
        out->generic_count = n;
    }
    if (m) {
        out->frameworks = calloc(m, sizeof *out->frameworks);
        if (!out->frameworks)
            return false;
        out->framework_count = m;
    }
    size_t i = 0;
    const char *key;
    json_t *v;
    json_object_foreach(generic, key, v) {
        bs_session_generic *g = &out->generic[i++];
        if (!role_parse(key, &g->role) || !names_decode(v, &g->names))
            return false;
    }
    json_array_foreach(frameworks, i, v) {
        bs_session_framework *f = &out->frameworks[i];
        f->id = strdup(bs_str(v, "id"));
        f->source = strdup(bs_str(v, "source"));
        json_t *hint = json_object_get(v, "csrf_hint");
        if (json_is_string(hint))
            f->csrf_hint = strdup(json_string_value(hint));
        f->chunked = json_is_true(json_object_get(v, "chunked"));
        if (!f->id || !f->source || (json_is_string(hint) && !f->csrf_hint) ||
            !names_decode(json_object_get(v, "names"), &f->names) ||
            !names_decode(json_object_get(v, "csrf_names"), &f->csrf_names))
            return false;
    }
    return true;
}

static bool rules_load(const bs_options *o, bs_session_rules *out, bs_error *e)
{
    const char *path = o->patterns ? o->patterns : bs_env("PATTERNS");
    json_t *json = path ? bs_read_json(path, e)
                        : json_loadb((const char *)bs_default_patterns, sizeof bs_default_patterns,
                                     JSON_REJECT_DUPLICATES, NULL);
    if (!json) {
        if (!path)
            bs_fail(e, BS_SOURCE, "Invalid embedded auth-pattern data");
        return false;
    }
    bool valid = schema_valid(json);
    bool ok = valid && rules_decode(json, out);
    json_decref(json);
    if (!ok)
        bs_fail(e, valid ? BS_IO : BS_SOURCE,
                valid ? "Out of memory" : "Invalid auth-pattern schema");
    return ok;
}

static const char *const scope_keys[] = {"context", "origin_attributes", "partition"};

/* Intern by Jansson equality, not by serialized spelling: object key order and
 * equivalent real numbers must not split a scope. Missing remains distinct.
 * The core normalizes a new group's missing fields to null, just as before. */
static void cookies_decode(json_t *cookies, bs_session_cookie *out)
{
    size_t i;
    json_t *record;
    json_array_foreach(cookies, i, record) {
        bs_session_cookie *c = &out[i];
        c->metadata = bs_cookie_decode(record);
        c->chunk_base = bs_str(record, "chunk_base");
        json_t *index = json_object_get(record, "chunk_index");
        c->has_chunk = json_is_integer(index);
        c->chunk_index = (int64_t)json_integer_value(index);
        for (size_t s = 0; s < 3; s++) {
            json_t *value = json_object_get(record, scope_keys[s]);
            c->scope[s] = !value ? SIZE_MAX : json_is_null(value) ? 0 : i + 1;
            if (!value || json_is_null(value))
                continue;
            for (size_t j = 0; j < i; j++)
                if (json_equal(value, json_object_get(json_array_get(cookies, j), scope_keys[s]))) {
                    c->scope[s] = out[j].scope[s];
                    break;
                }
        }
    }
}

static bool annotate(json_t *record, const bs_session_classification *c,
                     const bs_session_rules *rules)
{
    json_t *hints = json_array();
    if (!hints)
        return false;
    for (size_t i = 0; i < c->hint_count; i++) {
        const bs_session_framework *f = &rules->frameworks[c->hints[i]];
        json_t *hint = json_pack("{s:s,s:s,s:o}", "id", f->id, "source", f->source,
                                  "csrf_header_hint", f->csrf_hint ? json_string(f->csrf_hint)
                                                                  : json_null());
        if (!hint || json_array_append_new(hints, hint)) {
            json_decref(hints);
            return false;
        }
    }
    /* Preserve the historical field insertion order as well as the schema. */
    if ((c->chunk_changed &&
         (json_object_set_new(record, "chunk_index", json_integer(c->chunk_index)) ||
          json_object_set_new(record, "chunk_base", json_string(c->chunk_base)))) ||
        json_object_set_new(record, "role", json_string(bs_session_role_name(c->role))) ||
        json_object_set_new(record, "evidence", json_string(bs_session_evidence_name(c->evidence)))) {
        json_decref(hints);
        return false;
    }
    /* _set_new consumes the value even on failure. */
    return !json_object_set_new(record, "rule_hints", hints) &&
           !json_object_set_new(record, "applicability", json_string("unknown"));
}

static json_t *bundles_encode(json_t *records, const bs_session_model *model)
{
    json_t *bundles = json_array();
    if (!bundles)
        return NULL;
    for (size_t g = 0; g < model->group_count; g++) {
        const bs_session_group *group = &model->groups[g];
        json_t *record = json_array_get(records, group->representative);
        json_t *bundle = json_pack("{s:O,s:O,s:O,s:s,s:[],s:[],s:[],s:[]}",
            "context", json_object_get(record, "context") ? json_object_get(record, "context") : json_null(),
            "origin_attributes", json_object_get(record, "origin_attributes") ? json_object_get(record, "origin_attributes") : json_null(),
            "partition", json_object_get(record, "partition") ? json_object_get(record, "partition") : json_null(),
            "validation", "not-tested; candidates are not a required or sufficient login combination",
            "authentication", "csrf", "unclassified", "warnings");
        if (!bundle || json_array_append_new(bundles, bundle))
            goto fail;
        for (size_t i = 0; i < model->cookie_count; i++) {
            const bs_session_classification *c = &model->cookies[i];
            if (c->group != g)
                continue;
            const char *bucket = c->role == BS_ROLE_CSRF ? "csrf"
                                 : c->role == BS_ROLE_UNCLASSIFIED ? "unclassified"
                                                                  : "authentication";
            if (json_array_append(json_object_get(bundle, bucket), json_array_get(records, i)))
                goto fail;
        }
        for (size_t i = 0; i < group->warning_count; i++)
            if (json_array_append_new(json_object_get(bundle, "warnings"),
                                      json_string(bs_session_warning_text(group->warnings[i]))))
                goto fail;
    }
    return bundles;
fail:
    json_decref(bundles);
    return NULL;
}

static json_t *session_stage(json_t *cookies, json_t **selection, const bs_options *o, bs_error *e)
{
    if (!json_is_array(cookies)) {
        bs_fail(e, BS_SOURCE, "Invalid session cookie records: expected an array of objects");
        return NULL;
    }
    size_t index;
    json_t *record;
    json_array_foreach(cookies, index, record)
        if (!json_is_object(record)) {
            bs_fail(e, BS_SOURCE, "Invalid session cookie records: expected an array of objects");
            return NULL;
        }
    bs_session_rules rules = {0};
    bs_session_model model = {0};
    bs_session_cookie *views = NULL;
    json_t *records = NULL, *bundles = NULL, *selected = NULL;
    if (!rules_load(o, &rules, e))
        goto done;
    size_t count = json_array_size(cookies);
    if (count) {
        views = calloc(count, sizeof *views);
        if (!views)
            goto oom;
        cookies_decode(cookies, views);
    }
    if (!bs_session_classify(&rules, views, count, o->fetch, &model))
        goto oom;
    records = json_array();
    if (!records)
        goto oom;
    for (size_t i = 0; i < count; i++) {
        json_t *copy = json_deep_copy(json_array_get(cookies, i));
        if (!copy)
            goto oom;
        if (!annotate(copy, &model.cookies[i], &rules)) {
            json_decref(copy);
            goto oom;
        }
        if (json_array_append_new(records, copy))
            goto oom;
    }
    bundles = bundles_encode(records, &model);
    if (!bundles)
        goto oom;
    if (selection) {
        selected = json_array();
        if (!selected)
            goto oom;
        for (size_t i = 0; i < count; i++)
            if ((!o->fetch || model.cookies[i].role != BS_ROLE_UNCLASSIFIED) &&
                json_array_append(selected, json_array_get(records, i)))
                goto oom;
        /* No borrowed view is consulted after replacing the original records. */
        json_decref(*selection);
        *selection = selected;
        selected = NULL;
        goto done;
    }
    /* In-bounds array replacement only adjusts references; it cannot allocate. */
    for (size_t i = 0; i < count; i++)
        json_array_set(cookies, i, json_array_get(records, i));
    goto done;
oom:
    json_decref(bundles);
    bundles = NULL;
    bs_fail(e, BS_IO, "Out of memory");
done:
    json_decref(selected);
    json_decref(records);
    free(views);
    bs_session_model_clear(&model);
    bs_session_rules_clear(&rules);
    return bundles;
}

json_t *bs_session_bundles(json_t *cookies, const bs_options *o, bs_error *e)
{
    return session_stage(cookies, NULL, o, e);
}

json_t *bs_session_select(json_t **cookies, const bs_options *o, bs_error *e)
{
    return session_stage(*cookies, cookies, o, e);
}
