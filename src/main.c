#include "bsess.h"
#include <ctype.h>
#include <curl/curl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void help(FILE *f)
{
    fputs("bsess " BSESS_VERSION " - scoped browser session inspection\n"
          "Usage: bsess -b firefox|chrome (--tab ID|--url URL) (-f|-a) [-c] [-s] [options]\n"
          "       bsess profiles|tabs|doctor -b firefox|chrome [options]\n"
          "       bsess browser launch firefox|chrome --temporary [--headless]\n"
          "       bsess browser stop --instance ID [-b firefox|chrome]\n"
          "       bsess completion bash|zsh|fish\n\n"
          "fetch extracts candidates; it never sends authenticated requests.\n"
          "all is limited to the selected URL/context and supported source.\n"
          "Offline tab IDs contain a snapshot generation; obtain IDs with tabs.\n\n",
          f);
    size_t n;
    const bs_optdef *defs = bs_option_registry(&n);
    for (size_t i = 0; i < n; i++) {
        if (defs[i].short_name)
            fprintf(f, "  -%c, ", defs[i].short_name);
        else
            fputs("      ", f);
        fprintf(f, "--%-17s %s%s\n", defs[i].name, defs[i].argument ? "VALUE  " : "", defs[i].help);
    }
    fputs("\nExit codes: 0 success (including zero matches), 2 usage, 3 source, "
          "4 unsupported, 5 permission, 6 contention, 7 IO, 8 protocol.\n",
          f);
}
static bool enum_ok(const char *s, const char *a, const char *b, const char *c)
{
    return s && (!strcmp(s, a) || (b && !strcmp(s, b)) || (c && !strcmp(s, c)));
}
static bool parse(int argc, char **argv, bs_options *o, int *pos, bs_error *e)
{
    size_t n;
    const bs_optdef *d = bs_option_registry(&n);
    struct option *opts = calloc(n + 1, sizeof *opts);
    char shorts[128] = "";
    if (!opts) {
        bs_fail(e, BS_IO, "Out of memory");
        return false;
    }
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        opts[i] = (struct option){d[i].name, d[i].argument ? required_argument : no_argument, NULL,
                                  d[i].short_name ? d[i].short_name : (int)(1000 + i)};
        if (d[i].short_name) {
            shorts[k++] = (char)d[i].short_name;
            if (d[i].argument)
                shorts[k++] = ':';
        }
    }
    shorts[k] = 0;
    opterr = 0;
    int c;
    while ((c = getopt_long(argc, argv, shorts, opts, NULL)) != -1) {
        const char *name = NULL;
        for (size_t i = 0; i < n; i++)
            if (c == opts[i].val) {
                name = d[i].name;
                break;
            }
        if (!name) {
            bs_fail(e, BS_USAGE, "Unknown option or missing option argument; use --help");
            free(opts);
            return false;
        }
#define VAL(N, F)                                                                                  \
    if (!strcmp(name, N))                                                                          \
    o->F = optarg
#define FLAG(N, F)                                                                                 \
    if (!strcmp(name, N))                                                                          \
    o->F = true
        VAL("browser", browser);
        else VAL("profile", profile);
        else VAL("tab", tab);
        else VAL("url", url);
        else VAL("context", context);
        else VAL("top-level-site", top_level_site);
        else VAL("instance", instance);
        else VAL("backend", backend);
        else VAL("format", format);
        else VAL("output", output);
        else VAL("binary", binary);
        else VAL("patterns", patterns);
        else VAL("key-store", key_store);
        else FLAG("fetch", fetch);
        else FLAG("all", all);
        else FLAG("cookie", cookies);
        else FLAG("session", session);
        else FLAG("redact", redact);
        else FLAG("headless", headless);
        else FLAG("temporary", temporary);
        else if (!strcmp(name, "help"))
        {
            help(stdout);
            free(opts);
            *pos = -1;
            return true;
        }
        else if (!strcmp(name, "version"))
        {
            puts("bsess " BSESS_VERSION);
            free(opts);
            *pos = -1;
            return true;
        }
        else if (!strcmp(name, "timeout-ms"))
        {
            char *end;
            errno = 0;
            long x = strtol(optarg, &end, 10);
            if (errno || !*optarg || *end || x < 1 || x > 120000) {
                bs_fail(e, BS_USAGE, "timeout-ms must be between 1 and 120000");
                free(opts);
                return false;
            }
            o->timeout_ms = x;
        }
#undef VAL
#undef FLAG
    }
    free(opts);
    *pos = optind;
    if (o->browser && !enum_ok(o->browser, "firefox", "chrome", NULL))
        bs_fail(e, BS_USAGE, "Unknown browser");
    else if (!enum_ok(o->backend, "auto", "offline", "live"))
        bs_fail(e, BS_USAGE, "Unknown backend");
    else if (!enum_ok(o->format, "text", "json", "ndjson"))
        bs_fail(e, BS_USAGE, "Unknown format");
    else if (o->key_store && !enum_ok(o->key_store, "auto", "secret-service", "kwallet"))
        bs_fail(e, BS_USAGE, "Unknown key store");
    else if (o->all && o->fetch)
        bs_fail(e, BS_USAGE, "--all and --fetch are mutually exclusive");
    else if (o->instance && !strcmp(o->backend, "offline"))
        bs_fail(e, BS_USAGE, "--instance conflicts with --backend offline");
    if (o->url) {
        bs_url u;
        if (!bs_url_parse(o->url, &u, e))
            return false;
        bs_url_free(&u);
    }
    if (o->top_level_site) {
        bs_url u;
        if (!bs_url_parse(o->top_level_site, &u, e))
            return false;
        bs_url_free(&u);
    }
    return !e->code;
}
static void redact_tree(json_t *v)
{
    if (json_is_array(v)) {
        size_t i;
        json_t *a;
        json_array_foreach(v, i, a) redact_tree(a);
        return;
    }
    if (!json_is_object(v))
        return;
    const char *key;
    json_t *a;
    json_object_foreach(v, key, a)
    {
        bool private_field =
            !strcmp(key, "value") || !strcmp(key, "url") || !strcmp(key, "title") ||
            !strcmp(key, "profile") || !strcmp(key, "profile_path") || !strcmp(key, "path") ||
            !strcmp(key, "origin_attributes") || !strcmp(key, "top_level_site") ||
            !strcmp(key, "partition") || !strcmp(key, "endpoint") || !strcmp(key, "webSocketUrl");
        const char *s = json_string_value(a);
        if ((private_field || (s && (s[0] == '/' || strstr(s, "://")))) && !json_is_null(a))
            json_object_set_new(v, key, json_string("[redacted]"));
        else
            redact_tree(a);
    }
}
static void text_render(FILE *f, json_t *v, int depth)
{
    if (depth > 24) {
        fputs("[nested data]\n", f);
        return;
    }
    if (json_is_object(v)) {
        const char *key;
        json_t *a;
        json_object_foreach(v, key, a)
        {
            json_t *key_value = json_string(key);
            char *label =
                key_value ? json_dumps(key_value, JSON_ENCODE_ANY | JSON_ENSURE_ASCII) : NULL;
            fprintf(f, "%*s%s:", depth * 2, "", label ? label : "\"?\"");
            free(label);
            json_decref(key_value);
            if (json_is_object(a) || json_is_array(a)) {
                fputc('\n', f);
                text_render(f, a, depth + 1);
            } else {
                char *s = json_dumps(a, JSON_ENCODE_ANY | JSON_ENSURE_ASCII);
                fprintf(f, " %s\n", s ? s : "null");
                free(s);
            }
        }
    } else if (json_is_array(v)) {
        size_t i;
        json_t *a;
        if (!json_array_size(v))
            fprintf(f, "%*s(none)\n", depth * 2, "");
        json_array_foreach(v, i, a)
        {
            fprintf(f, "%*s[%zu]\n", depth * 2, "", i + 1);
            text_render(f, a, depth + 1);
        }
    } else {
        char *s = json_dumps(v, JSON_ENCODE_ANY | JSON_ENSURE_ASCII);
        fprintf(f, "%*s%s\n", depth * 2, "", s ? s : "null");
        free(s);
    }
}
static bool emit(json_t *data, const bs_options *o, bs_error *e)
{
    if (o->redact)
        redact_tree(data);
    char *buffer = NULL;
    size_t size = 0;
    FILE *f = open_memstream(&buffer, &size);
    if (!f) {
        bs_fail(e, BS_IO, "Cannot allocate output buffer");
        return false;
    }
    if (!strcmp(o->format, "text"))
        text_render(f, data, 0);
    else if (!strcmp(o->format, "ndjson")) {
        /* One complete, versioned result envelope per line; no partial records. */
        char *s = json_dumps(data, JSON_COMPACT | JSON_ENSURE_ASCII);
        if (s) {
            fprintf(f, "%s\n", s);
            free(s);
        } else {
            fclose(f);
            free(buffer);
            bs_fail(e, BS_IO, "JSON encoding failed");
            return false;
        }
    } else {
        char *s = json_dumps(data, JSON_INDENT(2) | JSON_ENSURE_ASCII);
        if (s) {
            fprintf(f, "%s\n", s);
            free(s);
        } else {
            fclose(f);
            free(buffer);
            bs_fail(e, BS_IO, "JSON encoding failed");
            return false;
        }
    }
    if (fclose(f)) {
        free(buffer);
        bs_fail(e, BS_IO, "Output rendering failed");
        return false;
    }
    bool ok;
    if (o->output)
        ok = bs_write_new(o->output, buffer, size, e);
    else {
        ok = fwrite(buffer, 1, size, stdout) == size && fflush(stdout) == 0;
        if (!ok)
            bs_fail(e, BS_IO, "Output stream failed");
    }
    free(buffer);
    return ok;
}
static void cache_ids(const char *kind, json_t *records)
{
    bs_error ignored = {0};
    char *root = bs_runtime_root(&ignored);
    if (!root)
        return;
    char *path = NULL, *temporary = NULL;
    if (asprintf(&path, "%s/metadata-cache.json", root) < 0)
        path = NULL;
    if (asprintf(&temporary, "%s/cache-XXXXXX", root) < 0)
        temporary = NULL;
    free(root);
    if (!path || !temporary) {
        free(path);
        free(temporary);
        return;
    }
    json_t *old = bs_read_json(path, &ignored), *cache = json_object();
    const char *kinds[] = {"profiles", "tabs", "instances"};
    for (size_t k = 0; k < 3; k++) {
        json_t *ids = json_array(), *a = json_object_get(old, kinds[k]), *value;
        size_t i;
        if (!strcmp(kind, kinds[k]))
            a = records;
        json_array_foreach(a, i, value)
        {
            const char *id = json_is_string(value) ? json_string_value(value) : bs_str(value, "id");
            if (!*id || strlen(id) > 256)
                continue;
            bool safe = true;
            for (const unsigned char *p = (const unsigned char *)id; *p; p++)
                if (!isalnum(*p) && !strchr("_.:-", *p)) {
                    safe = false;
                    break;
                }
            if (safe)
                json_array_append_new(ids, json_string(id));
            if (json_array_size(ids) >= 4096)
                break;
        }
        json_object_set_new(cache, kinds[k], ids);
    }
    json_object_set_new(cache, "schema_version", json_integer(1));
    json_object_set_new(cache, "updated_at", json_integer((json_int_t)time(NULL)));
    int fd = mkstemp(temporary);
    if (fd >= 0) {
        bool ok = !fchmod(fd, 0600) && json_dumpfd(cache, fd, JSON_COMPACT) == 0;
        if (close(fd))
            ok = false;
        if (ok && rename(temporary, path))
            ok = false;
        if (!ok)
            unlink(temporary);
    }
    json_decref(cache);
    json_decref(old);
    free(path);
    free(temporary);
}
static json_t *managed_profiles(const bs_options *o, bs_error *e)
{
    char *root = bs_runtime_root(e);
    if (!root)
        return NULL;
    DIR *d = opendir(root);
    if (!d) {
        free(root);
        bs_fail(e, BS_IO, "Cannot enumerate managed instances");
        return NULL;
    }
    json_t *a = json_array();
    struct dirent *ent;
    while ((ent = readdir(d))) {
        size_t n = strlen(ent->d_name);
        if (n < 6 || strcmp(ent->d_name + n - 5, ".json"))
            continue;
        char *p = NULL;
        if (asprintf(&p, "%s/%s", root, ent->d_name) < 0)
            continue;
        bs_error ignored = {0};
        json_t *state = bs_read_json(p, &ignored);
        free(p);
        if (!state)
            continue;
        const char *browser = bs_str(state, "browser");
        if (!strcmp(browser, o->browser)) {
            json_t *item = json_pack("{s:s,s:s,s:s}", "id", bs_str(state, "id"), "browser", browser,
                                     "source", "managed-instance");
            json_array_append_new(a, item);
        }
        json_decref(state);
    }
    closedir(d);
    free(root);
    return a;
}
static bool live_backend(const bs_options *o)
{
    return !strcmp(o->backend, "live") || (!strcmp(o->backend, "auto") && o->instance);
}
int main(int argc, char **argv)
{
    signal(SIGPIPE, SIG_IGN);
    if (curl_global_init(CURL_GLOBAL_DEFAULT)) {
        fputs("bsess: curl initialization failed\n", stderr);
        return BS_IO;
    }
    bs_error e = {0};
    bs_options o = {.backend = "auto", .format = "text", .timeout_ms = 10000};
    json_t *result = NULL, *tabs = NULL, *cookies = NULL, *source = NULL, *bundles = NULL;
    char *profile = NULL, *selected_url = NULL, *selected_context = NULL;
    double start = bs_now(), profile_ms = 0, tabs_ms = 0, cookies_ms = 0, classify_ms = 0;
    int pos = 0, rc = 0;
    if (argc == 1) {
        help(stdout);
        goto done;
    }
    if (!strcmp(argv[1], "__complete")) {
        rc = bs_complete_words(argc - 2, argv + 2, stdout, &e);
        goto done;
    }
    if (!parse(argc, argv, &o, &pos, &e))
        goto error;
    if (pos < 0)
        goto done;
    const char *cmd = pos < argc ? argv[pos++] : "extract";
    if (!strcmp(cmd, "completion")) {
        if (pos + 1 != argc) {
            bs_fail(&e, BS_USAGE, "completion requires bash, zsh or fish");
            goto error;
        }
        rc = bs_completion(argv[pos], stdout, &e);
        if (e.code)
            goto error;
        goto done;
    }
    if (!strcmp(cmd, "browser")) {
        if (pos >= argc) {
            bs_fail(&e, BS_USAGE, "browser requires launch or stop");
            goto error;
        }
        const char *action = argv[pos++];
        if (!strcmp(action, "launch")) {
            if (pos < argc) {
                if (o.browser && strcmp(o.browser, argv[pos])) {
                    bs_fail(&e, BS_USAGE, "Conflicting browser selections");
                    goto error;
                }
                o.browser = argv[pos++];
            }
            if (!o.browser || !enum_ok(o.browser, "firefox", "chrome", NULL) || pos != argc) {
                bs_fail(&e, BS_USAGE, "browser launch requires firefox or chrome");
                goto error;
            }
            result = bs_browser_launch(&o, &e);
        } else if (!strcmp(action, "stop") && pos == argc)
            result = bs_browser_stop(&o, &e);
        else {
            bs_fail(&e, BS_USAGE, "Unknown browser action or extra argument");
            goto error;
        }
        if (!result)
            goto error;
        if (!emit(result, &o, &e)) {
            if (!strcmp(action, "launch")) {
                bs_options cleanup = o;
                cleanup.instance = bs_str(result, "instance");
                cleanup.timeout_ms = 10000;
                bs_error cleanup_error = {0};
                json_t *stopped = bs_browser_stop(&cleanup, &cleanup_error);
                if (!stopped)
                    fprintf(stderr,
                            "bsess: cleanup also failed; stop managed instance %s explicitly\n",
                            cleanup.instance);
                json_decref(stopped);
            }
            goto error;
        }
        if (!strcmp(action, "launch")) {
            json_t *ids = json_array();
            json_array_append(ids, result);
            cache_ids("instances", ids);
            json_decref(ids);
        }
        goto done;
    }
    if (pos != argc) {
        bs_fail(&e, BS_USAGE, "Unexpected positional argument");
        goto error;
    }
    if (!o.browser) {
        bs_fail(&e, BS_USAGE, "--browser is required");
        goto error;
    }
    bool live = live_backend(&o);
    if (!strcmp(cmd, "profiles")) {
        result = (!strcmp(o.browser, "firefox") && !live) ? bs_ff_profiles(&e)
                                                          : managed_profiles(&o, &e);
        if (!result)
            goto error;
        cache_ids(live || !strcmp(o.browser, "chrome") ? "instances" : "profiles", result);
        if (!emit(result, &o, &e))
            goto error;
        goto done;
    }
    if (strcmp(cmd, "tabs") && strcmp(cmd, "doctor") && strcmp(cmd, "extract")) {
        bs_fail(&e, BS_USAGE, "Unknown command");
        goto error;
    }
    if (!strcmp(cmd, "extract") && (!o.fetch && !o.all)) {
        bs_fail(&e, BS_USAGE, "Extraction requires --fetch or --all");
        goto error;
    }
    if (!strcmp(cmd, "extract") && !o.tab && !o.url) {
        bs_fail(&e, BS_USAGE, "Extraction requires --tab or --url");
        goto error;
    }
    if (!o.cookies && !o.session)
        o.session = true;
    if (!live && !strcmp(o.browser, "chrome")) {
        if (!strcmp(cmd, "doctor")) {
            result = bs_chrome_offline_doctor(&o, &e);
            if (!result)
                goto error;
            o.redact = true;
            if (!emit(result, &o, &e))
                goto error;
            goto done;
        }
        if (strcmp(cmd, "extract") || o.tab) {
            bs_fail(&e, BS_UNSUPPORTED,
                    "Chrome offline requires an explicit --url; saved tabs are unsupported");
            goto error;
        }
        if (!o.profile) {
            bs_fail(&e, BS_USAGE, "Chrome offline requires an explicit --profile directory");
            goto error;
        }
        if (o.context && strcmp(o.context, "default")) {
            bs_fail(&e, BS_USAGE,
                    "Chrome offline context is the explicitly selected profile (default)");
            goto error;
        }
        o.context = "default";
    }
    double stage = bs_now();
    if (!live && !strcmp(o.browser, "firefox")) {
        profile = bs_ff_profile(o.profile, &e);
        if (!profile)
            goto error;
    }
    profile_ms = (bs_now() - stage) * 1000;
    if (!strcmp(cmd, "doctor")) {
        result = live ? bs_live_doctor(&o, &e) : bs_ff_doctor(profile, &e);
        if (!result)
            goto error;
        o.redact = true;
        if (!emit(result, &o, &e))
            goto error;
        goto done;
    }
    stage = bs_now();
    if (!strcmp(cmd, "tabs") || o.tab) {
        tabs = live ? bs_live_tabs(&o, &e) : bs_ff_tabs(profile, &e);
        if (!tabs)
            goto error;
        tabs_ms = (bs_now() - stage) * 1000;
        if (!strcmp(cmd, "tabs")) {
            cache_ids("tabs", tabs);
            result = tabs;
            tabs = NULL;
            if (!emit(result, &o, &e))
                goto error;
            goto done;
        }
        size_t i;
        json_t *tab, *found = NULL;
        json_array_foreach(tabs, i, tab) if (!strcmp(bs_str(tab, "id"), o.tab))
        {
            if (found) {
                bs_fail(&e, BS_SOURCE, "Ambiguous tab ID");
                goto error;
            }
            found = tab;
        }
        if (!found) {
            bs_fail(&e, BS_SOURCE, "Tab ID is absent or stale; run tabs again");
            goto error;
        }
        const char *url = bs_str(found, "url"), *context = bs_str(found, "context");
        if (o.url && strcmp(o.url, url)) {
            bs_fail(&e, BS_SOURCE, "Tab URL changed or does not match --url");
            goto error;
        }
        if (o.context && strcmp(o.context, context)) {
            bs_fail(&e, BS_SOURCE, "Tab context does not match --context");
            goto error;
        }
        selected_url = strdup(url);
        selected_context = strdup(context);
        if (!selected_url || !selected_context) {
            bs_fail(&e, BS_IO, "Out of memory");
            goto error;
        }
        o.url = selected_url;
        if (*selected_context)
            o.context = selected_context;
        bs_url p;
        if (!bs_url_parse(o.url, &p, &e))
            goto error;
        bs_url_free(&p);
    }
    if (!live && !o.context)
        o.context = "0";
    stage = bs_now();
    cookies = live ? bs_live_cookies(&o, o.url, &source, &e)
              : !strcmp(o.browser, "chrome")
                  ? bs_chrome_offline_cookies(o.profile, &o, o.url, &source, &e)
                  : bs_ff_cookies(profile, &o, o.url, &source, &e);
    if (!cookies)
        goto error;
    cookies_ms = (bs_now() - stage) * 1000;
    bs_url scope_url;
    if (!bs_url_parse(o.url, &scope_url, &e))
        goto error;
    for (size_t i = json_array_size(cookies); i > 0; i--)
        if (!bs_cookie_matches_parts(json_array_get(cookies, i - 1), &o, &scope_url))
            json_array_remove(cookies, i - 1);
    bs_url_free(&scope_url);
    stage = bs_now();
    bundles = (o.fetch || o.session) ? bs_session_bundles(cookies, &o, &e) : json_array();
    if (!bundles)
        goto error;
    classify_ms = (bs_now() - stage) * 1000;
    if (o.fetch)
        for (size_t i = json_array_size(cookies); i > 0; i--)
            if (!strcmp(bs_str(json_array_get(cookies, i - 1), "role"), "unclassified"))
                json_array_remove(cookies, i - 1);
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    result = json_pack("{s:i,s:s,s:s,s:s,s:s,s:s,s:s,s:s,s:O,s:s,s:i,s:O,s:[]}", "schema_version",
                       1, "tool_version", BSESS_VERSION, "browser", o.browser, "backend",
                       live ? "live" : "offline", "url", o.url, "context",
                       o.context ? o.context : "unknown", "profile",
                       profile     ? profile
                       : o.profile ? o.profile
                                   : "managed",
                       "mode", o.fetch ? "fetch" : "all", "source", source ? source : json_null(),
                       "validation", "not-tested; candidates only", "count",
                       (int)json_array_size(cookies), "top_level_site", json_null(), "limitations");
    if (!result) {
        bs_fail(&e, BS_IO, "Cannot allocate result");
        goto error;
    }
    if (o.top_level_site)
        json_object_set_new(result, "top_level_site", json_string(o.top_level_site));
    json_t *limits = json_object_get(result, "limitations");
    json_array_append_new(limits,
                          json_string("No authenticated requests, token refresh, DOM, browser "
                                      "storage or Authorization headers are collected."));
    json_array_append_new(
        limits,
        json_string("SameSite/request eligibility and server acceptance are not validated."));
    if (!live && !strcmp(o.browser, "firefox"))
        json_array_append_new(
            limits,
            json_string(
                "Only disk-persisted Firefox records; memory-only/private cookies may be absent."));
    if (!live && !strcmp(o.browser, "chrome"))
        json_array_append_new(
            limits, json_string("Only disk-persisted Chrome records; unflushed, memory-only and "
                                "private cookies may be absent; offline state may be stale."));
    if (o.cookies)
        json_object_set(result, "cookies", cookies);
    if (o.session)
        json_object_set(result, "sessions", bundles);
    json_object_set_new(result, "timings_ms",
                        json_pack("{s:f,s:f,s:f,s:f,s:f}", "profile", profile_ms, "tabs", tabs_ms,
                                  "cookie_acquisition", cookies_ms, "classification", classify_ms,
                                  "before_render", (bs_now() - start) * 1000));
    json_object_set_new(
        result, "process_usage",
        json_pack("{s:I,s:f,s:f}", "peak_rss_kib", (json_int_t)usage.ru_maxrss, "cpu_user_ms",
                  (double)usage.ru_utime.tv_sec * 1000 + (double)usage.ru_utime.tv_usec / 1000,
                  "cpu_system_ms",
                  (double)usage.ru_stime.tv_sec * 1000 + (double)usage.ru_stime.tv_usec / 1000));
    if (!emit(result, &o, &e))
        goto error;
    goto done;
error:
    rc = e.code ? e.code : BS_IO;
    fprintf(stderr, "bsess: %s\n", *e.message ? e.message : "operation failed");
done:
    if (e.code && rc == 0) {
        rc = e.code;
        fprintf(stderr, "bsess: %s\n", e.message);
    }
    json_decref(result);
    json_decref(tabs);
    json_decref(cookies);
    json_decref(source);
    json_decref(bundles);
    free(profile);
    free(selected_url);
    free(selected_context);
    curl_global_cleanup();
    return rc;
}
