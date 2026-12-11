#ifndef BSESS_SESSION_H
#define BSESS_SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "bsess_cookie.h"

typedef enum {
    BS_ROLE_UNCLASSIFIED, BS_ROLE_SESSION, BS_ROLE_CSRF, BS_ROLE_ACCESS_TOKEN,
    BS_ROLE_REFRESH_TOKEN, BS_ROLE_ID_TOKEN
} bs_session_role;
typedef enum { BS_EVIDENCE_NONE, BS_EVIDENCE_FRAMEWORK, BS_EVIDENCE_GENERIC } bs_session_evidence;
typedef enum { BS_WARNING_ELIGIBILITY, BS_WARNING_DUPLICATE, BS_WARNING_CHUNK } bs_session_warning;
typedef struct { char **items; size_t count; } bs_session_names;
typedef struct { bs_session_role role; bs_session_names names; } bs_session_generic;
typedef struct {
    char *id, *source, *csrf_hint; /* NULL is an explicit unknown hint. */
    bs_session_names names, csrf_names;
    bool chunked;
} bs_session_framework;
/* Owned, schema-validated by the JSON adapter; generic order is significant. */
typedef struct {
    bs_session_generic *generic;
    size_t generic_count;
    bs_session_framework *frameworks;
    size_t framework_count;
} bs_session_rules;

/* Borrowed views. Scope IDs are adapter-interned by structural equality:
 * 0 = JSON null, SIZE_MAX = missing (never equal, including to missing).
 * Other IDs are meaningful only within one decode batch, not context strings.
 * No JSON enters the core. */
typedef struct {
    bs_cookie_metadata metadata;
    const char *chunk_base;
    size_t scope[3];
    bool has_chunk;
    int64_t chunk_index;
} bs_session_cookie;
typedef struct {
    bs_session_role role;
    bs_session_evidence evidence;
    size_t *hints, hint_count, group; /* SIZE_MAX group = filtered out. */
    char *chunk_base;
    int64_t chunk_index;
    bool has_chunk, chunk_changed;
} bs_session_classification;
typedef struct {
    size_t scope[3], representative;
    bs_session_warning *warnings;
    size_t warning_count;
} bs_session_group;
typedef struct {
    bs_session_classification *cookies;
    size_t cookie_count;
    bs_session_group *groups;
    size_t group_count;
} bs_session_model;

/* Pure core. Rules must satisfy the adapter's schema; cookie metadata name,
 * domain, path and chunk_base must be non-NULL (unknown strings use "").
 * Metadata context may be NULL. Clear a live output before reuse.
 * Inputs are borrowed and never modified. On allocation failure,
 * returns false with a zeroed output. Clear functions accept partial/zero state.
 * Models own all arrays/strings; hint indices refer to the caller's rules. */
bool bs_session_classify(const bs_session_rules *rules, const bs_session_cookie *cookies,
                         size_t count, bool fetch, bs_session_model *out);
void bs_session_model_clear(bs_session_model *model);
void bs_session_rules_clear(bs_session_rules *rules);
const char *bs_session_role_name(bs_session_role role);
const char *bs_session_evidence_name(bs_session_evidence evidence);
const char *bs_session_warning_text(bs_session_warning warning);

/* JSON migration boundary: backend records remain JSON. The public
 * bs_session_bundles API stages copies and replaces array entries only after
 * every allocation succeeds; successful bundles share those replacement
 * records. Existing aliases to individual input objects are not rewritten.
 * Errors leave the input unchanged. No allocation is required during commit.
 * The adapter accepts arrays of objects; invalid containers/records are source
 * errors. Missing or scalar cookie fields retain the legacy unknown behavior. */
#endif
