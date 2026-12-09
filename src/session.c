#include "bsess.h"
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#ifndef BSESS_DATA_DIR
#define BSESS_DATA_DIR "/usr/local/share/bsess"
#endif

static bool list_has(json_t *list, const char *name, bool fold)
{
    size_t i;
    json_t *v;
    json_array_foreach(list, i, v)
    {
        const char *s = json_string_value(v);
        if (s && !(fold ? strcasecmp(s, name) : strcmp(s, name)))
            return true;
    }
    return false;
}
static bool strings(json_t *list)
{
    if (!json_is_array(list) || json_array_size(list) > 512)
        return false;
    size_t i;
    json_t *v;
    json_array_foreach(list, i,
                       v) if (!json_is_string(v) || json_string_length(v) > 2048) return false;
    return true;
}
static json_t *rules_load(const bs_options *o, bs_error *e)
{
    char relative[PATH_MAX + 64], exe[PATH_MAX + 1];
    const char *path = o->patterns;
    if (!path)
        path = getenv("BSESS_PATTERNS");
    if (!path) {
        path = BSESS_DATA_DIR "/auth-patterns.json";
        ssize_t n = readlink("/proc/self/exe", exe, PATH_MAX);
        if (n > 0) {
            exe[n] = 0;
            char *slash = strrchr(exe, '/');
            if (slash) {
                *slash = 0;
                int length = snprintf(relative, sizeof relative,
                                      "%s/../share/bsess/auth-patterns.json", exe);
                if (length > 0 && (size_t)length < sizeof relative && !access(relative, R_OK))
                    path = relative;
            }
        }
#ifdef BSESS_BUILD_DATA_DIR
        if (access(path, R_OK))
            path = BSESS_BUILD_DATA_DIR "/auth-patterns.json";
#endif
    }
    json_t *rules = bs_read_json(path, e);
    if (!rules)
        return NULL;
    bool ok = json_integer_value(json_object_get(rules, "schema_version")) == 1 &&
              json_is_object(json_object_get(rules, "generic")) &&
              json_is_array(json_object_get(rules, "frameworks"));
    json_t *generic = json_object_get(rules, "generic"),
           *frameworks = json_object_get(rules, "frameworks"), *v;
    const char *key;
    if (ok)
        json_object_foreach(generic, key, v)
        {
            if (!strings(v) ||
                (strcmp(key, "session") && strcmp(key, "csrf") && strcmp(key, "access_token") &&
                 strcmp(key, "refresh_token") && strcmp(key, "id_token")))
                ok = false;
        }
    if (json_array_size(frameworks) > 128)
        ok = false;
    size_t i;
    if (ok)
        json_array_foreach(frameworks, i, v)
        {
            if (!*bs_str(v, "id") || !*bs_str(v, "source") ||
                !strings(json_object_get(v, "names")) ||
                !strings(json_object_get(v, "csrf_names")) ||
                !json_is_boolean(json_object_get(v, "chunked")) ||
                !(json_is_null(json_object_get(v, "csrf_hint")) ||
                  json_is_string(json_object_get(v, "csrf_hint"))))
                ok = false;
        }
    if (!ok) {
        json_decref(rules);
        bs_fail(e, BS_SOURCE, "Invalid auth-pattern schema");
        return NULL;
    }
    return rules;
}
static bool chunk_name(const char *name, json_t *rule, json_t *c)
{
    if (!json_is_true(json_object_get(rule, "chunked")))
        return false;
    const char *dot = strrchr(name, '.');
    if (!dot || !dot[1] || strlen(dot + 1) > 8)
        return false;
    for (const char *p = dot + 1; *p; p++)
        if (!isdigit((unsigned char)*p))
            return false;
    char *base = strndup(name, (size_t)(dot - name));
    bool ok = base && list_has(json_object_get(rule, "names"), base, false);
    if (ok) {
        json_object_set_new(c, "chunk_index", json_integer(strtol(dot + 1, NULL, 10)));
        json_object_set_new(c, "chunk_base", json_string(base));
    }
    free(base);
    return ok;
}
json_t *bs_session_bundles(json_t *cookies, const bs_options *o, bs_error *e)
{
    json_t *rules = rules_load(o, e);
    if (!rules)
        return NULL;
    json_t *bundles = json_array();
    if (!bundles) {
        json_decref(rules);
        bs_fail(e, BS_IO, "Out of memory");
        return NULL;
    }
    json_t *frameworks = json_object_get(rules, "frameworks"),
           *generic = json_object_get(rules, "generic");
    size_t i, j;
    json_t *c, *rule;
    json_array_foreach(cookies, i, c)
    {
        const char *name = bs_str(c, "name"), *role = "unclassified", *evidence = "none";
        json_t *hints = json_array();
        bool known = false;
        json_array_foreach(frameworks, j, rule)
        {
            bool auth =
                list_has(json_object_get(rule, "names"), name, false) || chunk_name(name, rule, c);
            bool csrf = list_has(json_object_get(rule, "csrf_names"), name, false);
            if (auth || csrf) {
                role = auth ? "session" : "csrf";
                evidence = "framework-default-name";
                known = true;
                json_t *hint = json_pack("{s:s,s:s,s:O}", "id", bs_str(rule, "id"), "source",
                                         bs_str(rule, "source"), "csrf_header_hint",
                                         json_object_get(rule, "csrf_hint"));
                json_array_append_new(hints, hint);
            }
        }
        if (!known) {
            const char *normal = name;
            if (!strncasecmp(normal, "__Host-", 7))
                normal += 7;
            else if (!strncasecmp(normal, "__Secure-", 9))
                normal += 9;
            const char *kind;
            json_t *names;
            json_object_foreach(generic, kind, names) if (list_has(names, normal, true))
            {
                role = kind;
                evidence = "generic-name-only";
                break;
            }
        }
        json_object_set_new(c, "role", json_string(role));
        json_object_set_new(c, "evidence", json_string(evidence));
        json_object_set_new(c, "rule_hints", hints);
        json_object_set_new(c, "applicability", json_string("unknown"));
        if (o->fetch && !strcmp(role, "unclassified"))
            continue;
        json_t *group = NULL, *g;
        size_t k;
        json_array_foreach(bundles, k, g)
        {
            if (json_equal(json_object_get(g, "context"), json_object_get(c, "context")) &&
                json_equal(json_object_get(g, "origin_attributes"),
                           json_object_get(c, "origin_attributes")) &&
                json_equal(json_object_get(g, "partition"), json_object_get(c, "partition"))) {
                group = g;
                break;
            }
        }
        if (!group) {
            group = json_pack(
                "{s:O,s:O,s:O,s:s,s:[],s:[],s:[],s:[]}", "context",
                json_object_get(c, "context") ? json_object_get(c, "context") : json_null(),
                "origin_attributes",
                json_object_get(c, "origin_attributes") ? json_object_get(c, "origin_attributes")
                                                        : json_null(),
                "partition",
                json_object_get(c, "partition") ? json_object_get(c, "partition") : json_null(),
                "validation",
                "not-tested; candidates are not a required or sufficient login combination",
                "authentication", "csrf", "unclassified", "warnings");
            json_array_append_new(bundles, group);
        }
        const char *bucket = !strcmp(role, "csrf")           ? "csrf"
                             : !strcmp(role, "unclassified") ? "unclassified"
                                                             : "authentication";
        json_array_append(json_object_get(group, bucket), c);
    }
    json_t *g;
    size_t k;
    json_array_foreach(bundles, k, g)
    {
        json_t *warnings = json_object_get(g, "warnings");
        json_array_append_new(warnings, json_string("SameSite/partition request eligibility and "
                                                    "server authentication are not validated."));
        json_t *all = json_array();
        for (int b = 0; b < 3; b++) {
            json_t *a = json_object_get(g, b == 0   ? "authentication"
                                           : b == 1 ? "csrf"
                                                    : "unclassified"),
                   *v;
            size_t n;
            json_array_foreach(a, n, v) json_array_append(all, v);
        }
        json_t *a, *b;
        size_t ai, bi;
        json_t *seen = json_object();
        bool duplicate = false;
        json_array_foreach(all, ai, a)
        {
            const char *name = bs_str(a, "name");
            if (json_object_get(seen, name))
                duplicate = true;
            json_object_set_new(seen, name, json_true());
        }
        json_decref(seen);
        if (duplicate)
            json_array_append_new(warnings,
                                  json_string("Duplicate names with distinct scope remain "
                                              "separate; no dictionary merge is performed."));
        /* Check numbering without allocating attacker-controlled index ranges. */
        json_array_foreach(all, ai, a) if (json_is_integer(json_object_get(a, "chunk_index")))
        {
            long index = (long)json_integer_value(json_object_get(a, "chunk_index"));
            bool previous = index == 0, base_present = false;
            json_array_foreach(all, bi, b)
            {
                if (!strcmp(bs_str(a, "domain"), bs_str(b, "domain")) &&
                    !strcmp(bs_str(a, "path"), bs_str(b, "path"))) {
                    if (!strcmp(bs_str(a, "chunk_base"), bs_str(b, "chunk_base")) &&
                        json_integer_value(json_object_get(b, "chunk_index")) == index - 1 &&
                        json_is_integer(json_object_get(b, "chunk_index")))
                        previous = true;
                    if (!strcmp(bs_str(a, "chunk_base"), bs_str(b, "name")))
                        base_present = true;
                }
            }
            if (!previous || base_present)
                json_array_append_new(warnings,
                                      json_string("Chunk gap or chunk/base conflict detected. "
                                                  "Chunks are never automatically assembled."));
        }
        json_decref(all);
        if (o->fetch)
            json_array_clear(json_object_get(g, "unclassified"));
    }
    json_decref(rules);
    return bundles;
}
