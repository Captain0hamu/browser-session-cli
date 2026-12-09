#define _POSIX_C_SOURCE 200809L
#include "bsess.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Validate whole UTF-8 sequences before distinguishing C1 from continuation bytes. */
static void escape_bytes(FILE *f, const char *s, size_t n)
{
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7f) {
            if (c == '\n')
                fputs("\\n", f);
            else if (c == '\r')
                fputs("\\r", f);
            else if (c == '\t')
                fputs("\\t", f);
            else
                fprintf(f, "\\x%02x", (unsigned)c);
            ++i;
            continue;
        }
        if (c < 0x80) {
            fputc(c, f);
            ++i;
            continue;
        }
        size_t width = c >= 0xc2 && c <= 0xdf   ? 2
                       : c >= 0xe0 && c <= 0xef ? 3
                       : c >= 0xf0 && c <= 0xf4 ? 4
                                                : 0;
        uint32_t code = width ? (uint32_t)(c & (0x7fu >> width)) : 0;
        bool valid = width && width <= n - i;
        for (size_t j = 1; valid && j < width; ++j) {
            unsigned char next = (unsigned char)s[i + j];
            valid = (next & 0xc0) == 0x80;
            code = (code << 6) | (uint32_t)(next & 0x3f);
        }
        valid = valid && !(width == 3 && code < 0x800) && !(width == 4 && code < 0x10000) &&
                code <= 0x10ffff && !(code >= 0xd800 && code <= 0xdfff);
        if (!valid) {
            fprintf(f, "\\x%02x", (unsigned)c);
            ++i;
        } else if ((code >= 0x80 && code <= 0x9f) || code == 0x2028 || code == 0x2029 ||
                   (code >= 0x202a && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069)) {
            fprintf(f, "\\u%04x", (unsigned)code);
            i += width;
        } else {
            fwrite(s + i, 1, width, f);
            i += width;
        }
    }
}

void bs_ux_escape(FILE *f, const char *s)
{
    if (s)
        escape_bytes(f, s, strlen(s));
}

bool bs_ux_color(const bs_options *o, int fd)
{
    if (!o || o->output || (o->format && strcmp(o->format, "text")) ||
        (o->command && !strcmp(o->command, "urls")))
        return false;
    if (o->color && !strcmp(o->color, "always"))
        return true;
    if (o->color && !strcmp(o->color, "never"))
        return false;
    const char *no_color = getenv("NO_COLOR"), *term = getenv("TERM");
    return isatty(fd) && !(no_color && *no_color) && !(term && !strcmp(term, "dumb"));
}

/* Structured scope fields are encoded on one line, never used as a recursive UI. */
static void value(FILE *f, json_t *v)
{
    if (!v || json_is_null(v))
        fputs("unknown", f);
    else if (json_is_string(v)) {
        if (!json_string_length(v))
            fputs("\"\" (empty)", f);
        else
            escape_bytes(f, json_string_value(v), json_string_length(v));
    } else if (json_is_true(v))
        fputs("yes", f);
    else if (json_is_false(v))
        fputs("no", f);
    else {
        char *s = json_dumps(v, JSON_COMPACT | JSON_ENCODE_ANY);
        bs_ux_escape(f, s ? s : "unknown");
        free(s);
    }
}

static void field(FILE *f, const char *label, json_t *record, const char *key)
{
    fprintf(f, "  %s: ", label);
    value(f, json_object_get(record, key));
    fputc('\n', f);
}

static void optional(FILE *f, const char *label, json_t *record, const char *key)
{
    if (json_object_get(record, key))
        field(f, label, record, key);
}

static void heading(FILE *f, const char *text, bool color)
{
    if (color)
        fputs("\033[1;36m", f);
    fputs(text, f);
    if (color)
        fputs("\033[0m", f);
}

static void messages(FILE *f, const char *label, json_t *items)
{
    if (json_is_array(items)) {
        size_t i;
        json_t *item;
        json_array_foreach(items, i, item)
        {
            fprintf(f, "  %s: ", label);
            value(f, item);
            fputc('\n', f);
        }
    } else if (items) {
        fprintf(f, "  %s: ", label);
        value(f, items);
        fputc('\n', f);
    }
}

static void scope(FILE *f, json_t *record)
{
    field(f, "Context/container", record, "context");
    field(f, "Origin attributes", record, "origin_attributes");
    field(f, "Partition", record, "partition");
    optional(f, "Partition key opaque", record, "partition_key_opaque");
}

static void expiry(FILE *f, json_t *cookie)
{
    json_t *v = json_object_get(cookie, "expires");
    fputs("  Expiry (UTC): ", f);
    if (json_is_number(v)) {
        double seconds = json_number_value(v);
        /* Bound conversion before casting; leave unsupported dates explicitly unknown. */
        if (seconds >= 0 && seconds <= 253402300799.0) {
            time_t t = (time_t)seconds;
            struct tm utc;
            char text[64];
            if (gmtime_r(&t, &utc) && strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", &utc)) {
                fputs(text, f);
                if ((double)t != seconds) {
                    fputs(" (fractional epoch seconds: ", f);
                    value(f, v);
                    fputc(')', f);
                }
                fputc('\n', f);
                return;
            }
        }
        fputs("unknown (reported epoch: ", f);
        value(f, v);
        fputs(")\n", f);
    } else {
        value(f, v);
        fputc('\n', f);
    }
}

static void cookie(FILE *f, json_t *c, bool color)
{
    heading(f, "Cookie", color);
    fputc('\n', f);
    field(f, "Name", c, "name");
    field(f, "Value", c, "value");
    optional(f, "Value status", c, "value_status");
    optional(f, "Value encoding", c, "value_encoding");
    field(f, "Domain", c, "domain");
    field(f, "Path", c, "path");
    expiry(f, c);
    field(f, "Secure", c, "secure");
    field(f, "HttpOnly", c, "http_only");
    field(f, "SameSite", c, "same_site");
    field(f, "Session-only lifetime", c, "session_only");
    field(f, "Host-only", c, "host_only");
    optional(f, "Host-only basis", c, "host_only_basis");
    scope(f, c);
    field(f, "Request applicability", c, "applicability");
    optional(f, "Role", c, "role");
    optional(f, "Evidence", c, "evidence");
    optional(f, "Chunk base (not assembled)", c, "chunk_base");
    optional(f, "Chunk index", c, "chunk_index");
    size_t i;
    json_t *hint;
    json_array_foreach(json_object_get(c, "rule_hints"), i, hint)
    {
        fputs("  Rule hint\n", f);
        field(f, "Framework", hint, "id");
        field(f, "Evidence source", hint, "source");
        field(f, "CSRF header hint (not verified)", hint, "csrf_header_hint");
    }
    messages(f, "Warning", json_object_get(c, "warnings"));
    fputc('\n', f);
}

static void source(FILE *f, json_t *s)
{
    if (!json_is_object(s)) {
        fputs("  Source: ", f);
        value(f, s);
        fputc('\n', f);
        return;
    }
    field(f, "Source", s, "source");
    optional(f, "Source backend", s, "backend");
    optional(f, "Protocol", s, "protocol");
    optional(f, "Live source", s, "live");
    optional(f, "Snapshot generation", s, "generation");
    optional(f, "Persisted records only", s, "persisted_only");
    optional(f, "Potentially stale", s, "stale");
    messages(f, "Source limitation", json_object_get(s, "limitations"));
}

static void tabs(FILE *f, json_t *data, const bs_options *o, bool color)
{
    heading(f, "Tabs", color);
    fprintf(f, " (%zu)\n", json_array_size(data));
    size_t i;
    json_t *tab;
    json_array_foreach(data, i, tab)
    {
        fputc('\n', f);
        field(f, "Ref", tab, "ref");
        field(f, "ID", tab, "id");
        field(f, "Context/container", tab, "context");
        field(f, "Title", tab, "title");
        field(f, "URL", tab, "url");
        optional(f, "Source", tab, "source");
        optional(f, "Snapshot generation", tab, "generation");
        if (json_is_true(json_object_get(tab, "persisted_only")))
            fputs("  State: saved snapshot; may be stale, not current live browser state\n", f);
        else if (o && (o->instance || (o->backend && !strcmp(o->backend, "live"))))
            fputs("  State: live metadata; may change after listing\n", f);
        else {
            optional(f, "Persisted records only", tab, "persisted_only");
            optional(f, "Potentially stale", tab, "stale");
        }
    }
    if (!json_array_size(data))
        fputs("  No tabs in the selected scope.\n", f);
}

static void sessions(FILE *f, json_t *bundles, bool color)
{
    heading(f, "Session candidate bundles", color);
    if (!json_is_array(bundles)) {
        fputs(" (unavailable)\n", f);
        return;
    }
    fprintf(f, " (%zu)\n", json_array_size(bundles));
    if (!json_array_size(bundles))
        fputs("  No session candidates in the selected scope; this is not a login test.\n", f);
    size_t i;
    json_t *bundle;
    json_array_foreach(bundles, i, bundle)
    {
        fprintf(f, "\nBundle %zu\n", i + 1);
        scope(f, bundle);
        field(f, "Validation", bundle, "validation");
        messages(f, "Warning", json_object_get(bundle, "warnings"));
        const char *keys[] = {"authentication", "csrf", "unclassified"};
        const char *labels[] = {"Authentication candidates", "CSRF candidates", "Unclassified"};
        for (size_t k = 0; k < 3; ++k) {
            json_t *records = json_object_get(bundle, keys[k]), *c;
            size_t j;
            heading(f, labels[k], color);
            if (!json_is_array(records)) {
                fputs(" (unavailable)\n", f);
                continue;
            }
            fprintf(f, " (%zu)\n", json_array_size(records));
            json_array_foreach(records, j, c) cookie(f, c, color);
        }
    }
}

void bs_ux_render(FILE *f, json_t *data, const bs_options *o)
{
    const char *cmd = o && o->command ? o->command : "extract";
    /* emit() renders to a memory stream: color follows the final stdout destination. */
    bool color = bs_ux_color(o, f == stderr ? STDERR_FILENO : STDOUT_FILENO);
    if (!strcmp(cmd, "urls")) {
        size_t i;
        json_t *url;
        json_array_foreach(data, i, url)
        {
            if (!json_is_string(url))
                continue;
            escape_bytes(f, json_string_value(url), json_string_length(url));
            fputc('\n', f);
        }
        return;
    }
    if (!strcmp(cmd, "tabs")) {
        tabs(f, data, o, color);
        return;
    }
    if (!strcmp(cmd, "profiles")) {
        heading(f, "Profiles / managed instances", color);
        fprintf(f, " (%zu)\n", json_array_size(data));
        size_t i;
        json_t *p;
        json_array_foreach(data, i, p)
        {
            fputc('\n', f);
            field(f, "ID", p, "id");
            optional(f, "Name", p, "name");
            optional(f, "Path", p, "path");
            optional(f, "Default", p, "default");
            optional(f, "Browser", p, "browser");
            optional(f, "Backend", p, "backend");
            optional(f, "Source", p, "source");
        }
        return;
    }
    if (json_object_get(data, "cookies") || json_object_get(data, "sessions") ||
        !strcmp(cmd, "cookies") || !strcmp(cmd, "session")) {
        heading(f, "Selected scope", color);
        fputc('\n', f);
        field(f, "Target URL", data, "url");
        field(f, "Browser", data, "browser");
        field(f, "Backend", data, "backend");
        field(f, "Profile", data, "profile");
        field(f, "Context/container", data, "context");
        field(f, "Top-level site", data, "top_level_site");
        source(f, json_object_get(data, "source"));
        field(f, "Validation", data, "validation");
        fputs("  Candidates only; extraction does not authenticate or send HTTP requests.\n", f);
        json_t *records = json_object_get(data, "cookies");
        if (records || !strcmp(cmd, "cookies")) {
            heading(f, "Cookies", color);
            if (!json_is_array(records))
                fputs(" (unavailable)\n", f);
            else {
                fprintf(f, " (%zu)\n", json_array_size(records));
                if (!json_array_size(records))
                    fputs("  No Cookie records in the selected scope.\n", f);
                size_t i;
                json_t *c;
                json_array_foreach(records, i, c) cookie(f, c, color);
            }
        }
        if (json_object_get(data, "sessions") || !strcmp(cmd, "session"))
            sessions(f, json_object_get(data, "sessions"), color);
        messages(f, "Limitation", json_object_get(data, "limitations"));
        messages(f, "Warning", json_object_get(data, "warnings"));
        return;
    }
    /* Lifecycle and doctor have a bounded, intentional summary, not an object dump. */
    heading(f, "Browser status", color);
    fputc('\n', f);
    static const struct {
        const char *key, *label;
    } fields[] = {{"instance", "Instance"},
                  {"status", "Status"},
                  {"browser", "Browser"},
                  {"backend", "Backend"},
                  {"profile", "Profile"},
                  {"protocol", "Protocol"},
                  {"live", "Live"},
                  {"persisted_only", "Persisted records only"},
                  {"tab_control", "Tab control"},
                  {"tab_count", "Tab count"},
                  {"cookie_database_present", "Cookie database present"},
                  {"validation", "Validation"},
                  {"temporary", "Temporary profile"},
                  {"capabilities", "Capabilities"},
                  {"unsupported_reason", "Unsupported reason"}};
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; ++i)
        optional(f, fields[i].label, data, fields[i].key);
    messages(f, "Limitation", json_object_get(data, "limitations"));
    messages(f, "Warning", json_object_get(data, "warnings"));
}
