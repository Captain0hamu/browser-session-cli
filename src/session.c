#include "bsess_session.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static bool names_have(const bs_session_names *names, const char *name, bool fold)
{
    for (size_t i = 0; i < names->count; i++)
        if (!(fold ? strcasecmp(names->items[i], name) : strcmp(names->items[i], name)))
            return true;
    return false;
}

static char *copy_string(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p)
        memcpy(p, s, n);
    return p;
}

static bool classify(const bs_session_rules *rules, const bs_session_cookie *cookie,
                     bs_session_classification *result)
{
    result->group = SIZE_MAX;
    result->has_chunk = cookie->has_chunk;
    result->chunk_index = cookie->chunk_index;
    result->chunk_base = copy_string(cookie->chunk_base);
    if (!result->chunk_base)
        return false;
    if (rules->framework_count) {
        result->hints = calloc(rules->framework_count, sizeof *result->hints);
        if (!result->hints)
            return false;
    }
    for (size_t i = 0; i < rules->framework_count; i++) {
        const bs_session_framework *rule = &rules->frameworks[i];
        bool auth = names_have(&rule->names, cookie->metadata.name, false);
        if (!auth && rule->chunked) {
            const char *dot = strrchr(cookie->metadata.name, '.');
            bool digits = dot && dot[1] && strlen(dot + 1) <= 8;
            if (digits)
                for (const char *p = dot + 1; *p; p++)
                    if (!isdigit((unsigned char)*p))
                        digits = false;
            if (digits) {
                size_t length = (size_t)(dot - cookie->metadata.name);
                for (size_t j = 0; j < rule->names.count; j++) {
                    const char *base = rule->names.items[j];
                    if (strlen(base) != length || strncmp(base, cookie->metadata.name, length))
                        continue;
                    char *copy = copy_string(base);
                    if (!copy)
                        return false;
                    free(result->chunk_base);
                    result->chunk_base = copy;
                    result->chunk_index = strtol(dot + 1, NULL, 10);
                    result->has_chunk = auth = true;
                    result->chunk_changed = true;
                    break;
                }
            }
        }
        bool csrf = names_have(&rule->csrf_names, cookie->metadata.name, false);
        if (auth || csrf) {
            result->role = auth ? BS_ROLE_SESSION : BS_ROLE_CSRF;
            result->evidence = BS_EVIDENCE_FRAMEWORK;
            result->hints[result->hint_count++] = i;
        }
    }
    if (result->hint_count)
        return true;
    const char *normal = cookie->metadata.name;
    if (!strncasecmp(normal, "__Host-", 7))
        normal += 7;
    else if (!strncasecmp(normal, "__Secure-", 9))
        normal += 9;
    for (size_t i = 0; i < rules->generic_count; i++)
        if (names_have(&rules->generic[i].names, normal, true)) {
            result->role = rules->generic[i].role;
            result->evidence = BS_EVIDENCE_GENERIC;
            break;
        }
    return true;
}

static bool scope_equal(const size_t a[3], const size_t b[3])
{
    for (size_t i = 0; i < 3; i++)
        if (b[i] == SIZE_MAX || a[i] != b[i])
            return false;
    return true;
}

static bool warn(bs_session_group *group, bs_session_warning warning)
{
    if (group->warning_count == SIZE_MAX / sizeof *group->warnings)
        return false;
    void *p = realloc(group->warnings, (group->warning_count + 1) * sizeof *group->warnings);
    if (!p)
        return false;
    group->warnings = p;
    group->warnings[group->warning_count++] = warning;
    return true;
}

static unsigned bucket(bs_session_role role)
{
    return role == BS_ROLE_CSRF ? 1u : role == BS_ROLE_UNCLASSIFIED ? 2u : 0u;
}

bool bs_session_classify(const bs_session_rules *rules, const bs_session_cookie *cookies,
                         size_t count, bool fetch, bs_session_model *out)
{
    bs_session_model model = {0};
    *out = model;
    if (!count)
        return true;
    if (count > SIZE_MAX / sizeof *model.cookies || count > SIZE_MAX / sizeof *model.groups)
        return false;
    model.cookies = calloc(count, sizeof *model.cookies);
    model.groups = calloc(count, sizeof *model.groups);
    if (!model.cookies || !model.groups)
        goto fail;
    model.cookie_count = count;
    for (size_t i = 0; i < count; i++) {
        bs_session_classification *c = &model.cookies[i];
        if (!classify(rules, &cookies[i], c))
            goto fail;
        if (fetch && c->role == BS_ROLE_UNCLASSIFIED)
            continue;
        size_t g = 0;
        while (g < model.group_count && !scope_equal(model.groups[g].scope, cookies[i].scope))
            g++;
        if (g == model.group_count) {
            bs_session_group *group = &model.groups[model.group_count++];
            group->representative = i;
            for (size_t s = 0; s < 3; s++)
                group->scope[s] = cookies[i].scope[s] == SIZE_MAX ? 0 : cookies[i].scope[s];
            if (!warn(group, BS_WARNING_ELIGIBILITY))
                goto fail;
        }
        c->group = g;
    }
    for (size_t g = 0; g < model.group_count; g++) {
        bool duplicate = false;
        for (size_t i = 0; i < count; i++) {
            if (model.cookies[i].group != g)
                continue;
            for (size_t j = 0; j < i; j++)
                if (model.cookies[j].group == g &&
                    !strcmp(cookies[i].metadata.name, cookies[j].metadata.name))
                    duplicate = true;
        }
        if (duplicate && !warn(&model.groups[g], BS_WARNING_DUPLICATE))
            goto fail;
        /* Preserve warning order: authentication, csrf, then unclassified. */
        for (unsigned b = 0; b < 3; b++)
            for (size_t i = 0; i < count; i++) {
                const bs_session_classification *a = &model.cookies[i];
                if (a->group != g || bucket(a->role) != b || !a->has_chunk)
                    continue;
                bool previous = a->chunk_index == 0, base_present = false;
                for (size_t j = 0; j < count; j++) {
                    const bs_session_classification *other = &model.cookies[j];
                    if (other->group != g ||
                        strcmp(cookies[i].metadata.domain, cookies[j].metadata.domain) ||
                        strcmp(cookies[i].metadata.path, cookies[j].metadata.path))
                        continue;
                    if (!strcmp(a->chunk_base, other->chunk_base) && other->has_chunk &&
                        a->chunk_index != INT64_MIN && other->chunk_index == a->chunk_index - 1)
                        previous = true;
                    if (!strcmp(a->chunk_base, cookies[j].metadata.name))
                        base_present = true;
                }
                if ((!previous || base_present) && !warn(&model.groups[g], BS_WARNING_CHUNK))
                    goto fail;
            }
    }
    *out = model;
    return true;
fail:
    bs_session_model_clear(&model);
    return false;
}

void bs_session_model_clear(bs_session_model *model)
{
    for (size_t i = 0; i < model->cookie_count; i++) {
        free(model->cookies[i].hints);
        free(model->cookies[i].chunk_base);
    }
    for (size_t i = 0; i < model->group_count; i++)
        free(model->groups[i].warnings);
    free(model->cookies);
    free(model->groups);
    *model = (bs_session_model){0};
}

static void names_clear(bs_session_names *names)
{
    for (size_t i = 0; i < names->count; i++)
        free(names->items[i]);
    free(names->items);
}

void bs_session_rules_clear(bs_session_rules *rules)
{
    for (size_t i = 0; i < rules->generic_count; i++)
        names_clear(&rules->generic[i].names);
    for (size_t i = 0; i < rules->framework_count; i++) {
        bs_session_framework *f = &rules->frameworks[i];
        free(f->id);
        free(f->source);
        free(f->csrf_hint);
        names_clear(&f->names);
        names_clear(&f->csrf_names);
    }
    free(rules->generic);
    free(rules->frameworks);
    *rules = (bs_session_rules){0};
}

const char *bs_session_role_name(bs_session_role role)
{
    static const char *const names[] = {"unclassified", "session", "csrf", "access_token",
                                        "refresh_token", "id_token"};
    return names[role];
}
const char *bs_session_evidence_name(bs_session_evidence evidence)
{
    static const char *const names[] = {"none", "framework-default-name", "generic-name-only"};
    return names[evidence];
}
const char *bs_session_warning_text(bs_session_warning warning)
{
    static const char *const text[] = {
        "SameSite/partition request eligibility and server authentication are not validated.",
        "Duplicate names with distinct scope remain separate; no dictionary merge is performed.",
        "Chunk gap or chunk/base conflict detected. Chunks are never automatically assembled."};
    return text[warning];
}
