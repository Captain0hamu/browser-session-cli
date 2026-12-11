#include "bsess.h"
#include <errno.h>
#include <fcntl.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define REF_CACHE "tab-refs.json"

static char *owned_string(const char *s, bs_error *e)
{
    char *out = s ? strdup(s) : NULL;
    if (!out)
        bs_fail(e, BS_IO, "Out of memory");
    return out;
}

/* Hash canonical identity, never serialize the path. The inode also prevents
 * reuse after a profile directory is replaced at the same pathname. */
static bool profile_identity(const char *profile, const bs_options *o, char hex[65], bs_error *e)
{
    char *path = profile ? realpath(profile, NULL) : NULL;
    struct stat st;
    if (!path || stat(path, &st) || !S_ISDIR(st.st_mode)) {
        free(path);
        bs_fail(e, BS_SOURCE, "Cannot identify profile; run " BS_APP_NAME " tabs again");
        return false;
    }
    char numbers[128];
    snprintf(numbers, sizeof(numbers), "%ju:%ju", (uintmax_t)st.st_dev, (uintmax_t)st.st_ino);
    const char *browser = o && o->browser ? o->browser : "firefox";
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    bool ok = ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1 &&
              EVP_DigestUpdate(ctx, browser, strlen(browser) + 1) == 1 &&
              EVP_DigestUpdate(ctx, path, strlen(path) + 1) == 1 &&
              EVP_DigestUpdate(ctx, numbers, strlen(numbers)) == 1 &&
              EVP_DigestFinal_ex(ctx, digest, &length) == 1 && length == 32;
    EVP_MD_CTX_free(ctx);
    free(path);
    if (!ok) {
        bs_fail(e, BS_IO, "Cannot hash profile identity");
        return false;
    }
    for (size_t i = 0; i < 32; ++i)
        snprintf(hex + i * 2, 3, "%02x", (unsigned int)digest[i]);
    return true;
}

static int cache_directory(bs_error *e)
{
    char *root = bs_runtime_root(e);
    if (!root)
        return -1;
    int fd = open(root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    free(root);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() ||
        (st.st_mode & 0077)) {
        if (fd >= 0)
            close(fd);
        bs_fail(e, BS_PERMISSION, "Tab ref cache directory is not owned and private");
        return -1;
    }
    return fd;
}

static bool save_cache(json_t *cache, bs_error *e)
{
    char *data = json_dumps(cache, JSON_COMPACT);
    if (!data) {
        bs_fail(e, BS_IO, "Out of memory");
        return false;
    }
    int dir = cache_directory(e);
    if (dir < 0) {
        free(data);
        return false;
    }
    unsigned char random[16];
    char name[48] = ".tab-refs-";
    if (RAND_bytes(random, sizeof(random)) != 1) {
        close(dir);
        free(data);
        bs_fail(e, BS_IO, "Cannot create tab ref cache");
        return false;
    }
    for (size_t i = 0; i < sizeof(random); ++i)
        snprintf(name + 10 + i * 2, 3, "%02x", (unsigned int)random[i]);
    int fd = openat(dir, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    bool ok = fd >= 0;
    size_t length = strlen(data), off = 0;
    while (ok && off < length) {
        ssize_t n = write(fd, data + off, length - off);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            ok = false;
        else
            off += (size_t)n;
    }
    if (ok && fsync(fd))
        ok = false;
    if (fd >= 0 && close(fd))
        ok = false;
    if (ok && renameat(dir, name, dir, REF_CACHE))
        ok = false;
    if (ok && fsync(dir))
        ok = false;
    if (!ok) {
        if (fd >= 0)
            unlinkat(dir, name, 0);
        bs_fail(e, BS_IO, "Cannot save tab refs; run " BS_APP_NAME " tabs again");
    }
    close(dir);
    free(data);
    return ok;
}

/* Stage shallow object copies only where ref annotation is needed. Original
 * records and borrowed strings stay alive and unchanged until the final commit. */
static json_t *stage_refs(json_t *tabs, json_t **replacement, bs_error *e)
{
    if (!json_is_array(tabs)) {
        bs_fail(e, BS_SOURCE, "Invalid tab metadata");
        return NULL;
    }
    json_t *entries = json_array(), *staged = json_array(), *tab;
    if (!entries || !staged)
        goto oom;
    size_t i;
    json_array_foreach(tabs, i, tab)
    {
        bs_tab_metadata view;
        if (!bs_tab_decode(tab, &view, e))
            goto fail;
        const char *ref = bs_tab_offline_ref(&view);
        if (!ref) {
            if (json_array_append(staged, tab))
                goto oom;
            continue;
        }
        const char *context = view.context;
        if (!context) {
            bs_fail(e, BS_SOURCE, "Offline tab has no context");
            goto fail;
        }
        json_t *entry = json_pack("{s:s,s:s,s:s,s:s}", "ref", ref, "id", view.id,
                                  "context", context, "generation", view.generation);
        if (!entry || json_array_append_new(entries, entry))
            goto oom;
        json_t *copy = json_copy(tab);
        /* Jansson may return a partial shallow object on allocation failure. */
        if (!copy || json_object_size(copy) != json_object_size(tab)) {
            json_decref(copy);
            goto oom;
        }
        if (json_object_set_new(copy, "ref", json_string(ref))) {
            json_decref(copy);
            goto oom;
        }
        if (json_array_append_new(staged, copy))
            goto oom;
    }
    *replacement = staged;
    return entries;
oom:
    bs_fail(e, BS_IO, "Out of memory");
fail:
    json_decref(entries);
    json_decref(staged);
    return NULL;
}

bool bs_ux_refs(json_t *tabs, const char *profile, const bs_options *o, bool save, bs_error *e)
{
    json_t *staged = NULL;
    json_t *entries = stage_refs(tabs, &staged, e);
    if (!entries)
        return false;
    bool ok = false;
    if (!save)
        goto commit;
    char identity[65];
    if (!profile_identity(profile, o, identity, e)) {
        goto done;
    }
    time_t now = time(NULL);
    json_t *cache = now == (time_t)-1 ? NULL
                                      : json_pack("{s:i,s:I,s:s,s:s?,s:O}", "version", 1, "created",
                                                  (json_int_t)now, "profile", identity, "context",
                                                  o ? o->context : NULL, "entries", entries);
    if (!cache) {
        bs_fail(e, BS_IO, "Cannot construct tab ref cache");
        goto done;
    }
    ok = save_cache(cache, e);
    json_decref(cache);
    if (!ok)
        goto done;
commit:
    /* In-bounds replacement cannot allocate. Staging holds each new record
     * alive, including unchanged aliases, until every replacement is complete. */
    for (size_t i = 0; i < json_array_size(staged); ++i)
        json_array_set(tabs, i, json_array_get(staged, i));
    ok = true;
done:
    json_decref(entries);
    json_decref(staged);
    return ok;
}

static json_t *load_cache(bs_error *e)
{
    int dir = cache_directory(e);
    if (dir < 0)
        return NULL;
    int fd = openat(dir, REF_CACHE, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    close(dir);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
        (st.st_mode & 0077) || st.st_size < 0 || (uintmax_t)st.st_size > BS_LIMIT) {
        if (fd >= 0)
            close(fd);
        bs_fail(e, BS_SOURCE,
                "Tab ref cache unavailable or unsafe; run " BS_APP_NAME " tabs again");
        return NULL;
    }
    json_error_t je;
    json_t *cache = json_loadfd(fd, JSON_REJECT_DUPLICATES, &je);
    close(fd);
    if (!cache)
        bs_fail(e, BS_SOURCE, "Invalid tab ref cache; run " BS_APP_NAME " tabs again");
    return cache;
}

char *bs_ux_resolve(const char *ref, json_t *tabs, const char *profile, const bs_options *o,
                    bs_error *e)
{
    if (!ref || !*ref) {
        bs_fail(e, BS_USAGE, "Specify a tab ID; run " BS_APP_NAME " tabs first");
        return NULL;
    }
    if (!bs_tab_short_ref(ref))
        return owned_string(ref, e);
    json_t *cache = load_cache(e);
    if (!cache)
        return NULL;
    char identity[65];
    if (!profile_identity(profile, o, identity, e)) {
        json_decref(cache);
        return NULL;
    }
    bs_tab_cache saved = {0};
    bs_tab_batch current = {0};
    time_t now = time(NULL);
    bs_tab_selection selected = {BS_TAB_CHANGED, 0};
    if (bs_tab_cache_decode(cache, &saved, e) && bs_tab_batch_decode(tabs, &current, e))
        selected = bs_tab_cache_resolve(&saved, identity, o ? o->context : NULL,
                                        now != (time_t)-1, (int64_t)now,
                                        current.items, current.count, ref);
    char *out = selected.status == BS_TAB_OK
                    ? owned_string(saved.entries.items[selected.index].id, e) : NULL;
    if (selected.status != BS_TAB_OK && !e->code)
        bs_fail(e, BS_SOURCE,
                 "Tab ref expired or metadata changed; run " BS_APP_NAME " tabs again");
    bs_tab_batch_free(&current);
    bs_tab_batch_free(&saved.entries);
    json_decref(cache);
    return out;
}

/* Preserve valid Unicode, but never pass terminal controls or bidi overrides.
 * Limits are per metadata field and are explicitly marked, not silent. */
static void picker_text(const char *s)
{
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    size_t count = 0;
    while (*p && count < 240) {
        uint32_t cp = *p;
        size_t n = 1;
        if (*p >= 0xc2 && *p <= 0xf4) {
            n = *p < 0xe0 ? 2 : *p < 0xf0 ? 3 : 4;
            cp = (uint32_t)(*p & (n == 2 ? 0x1f : n == 3 ? 0x0f : 0x07));
            bool valid = true;
            for (size_t j = 1; j < n; ++j) {
                if (!p[j] || (p[j] & 0xc0) != 0x80) {
                    valid = false;
                    break;
                }
                cp = (cp << 6) | (uint32_t)(p[j] & 0x3f);
            }
            if (!valid || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) ||
                (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) {
                n = 1;
                cp = *p;
            }
        }
        if (cp < 0x20 || (cp >= 0x7f && cp <= 0x9f) || (n == 1 && cp >= 0x80))
            fprintf(stderr, "\\x%02x", (unsigned int)cp);
        else if (cp == 0x2028 || cp == 0x2029 || (cp >= 0x202a && cp <= 0x202e) ||
                 (cp >= 0x2066 && cp <= 0x2069))
            fprintf(stderr, "\\u%04x", (unsigned int)cp);
        else
            fwrite(p, 1, n, stderr);
        p += n;
        ++count;
    }
    if (*p)
        fputs("... [truncated]", stderr);
}

char *bs_ux_pick(json_t *records, bool profiles, bs_error *e)
{
    if (!isatty(STDIN_FILENO) || !isatty(STDERR_FILENO)) {
        bs_fail(e, BS_USAGE, "--pick requires TTY stdin and stderr; specify --profile or --tab");
        return NULL;
    }
    if (!json_is_array(records) || !json_array_size(records)) {
        bs_fail(e, BS_USAGE,
                profiles ? "No profiles available to pick" : "No tabs available to pick");
        return NULL;
    }
    fputs(profiles ? "Choose a profile (metadata only):\n" : "Choose a tab (metadata only):\n",
          stderr);
    size_t i;
    json_t *record;
    json_array_foreach(records, i, record)
    {
        fprintf(stderr, "  %zu) ", i + 1);
        if (profiles) {
            picker_text(bs_str(record, "name"));
            fputs(" | ", stderr);
            picker_text(bs_str(record, "path"));
            if (json_is_true(json_object_get(record, "default")))
                fputs(" [default]", stderr);
        } else {
            bs_tab_metadata tab;
            if (!bs_tab_decode(record, &tab, e))
                return NULL;
            picker_text(tab.ref && *tab.ref ? tab.ref : tab.id);
            fputs(" | context ", stderr);
            picker_text(tab.context);
            fputs(" | ", stderr);
            const char *title = tab.title;
            picker_text(title && *title ? title : "(untitled)");
            fputs(" | ", stderr);
            picker_text(tab.url);
        }
        fputc('\n', stderr);
    }
    fputs("Number (q or empty to cancel): ", stderr);
    if (fflush(stderr) || ferror(stderr)) {
        bs_fail(e, BS_IO, "Cannot display picker");
        return NULL;
    }
    char line[64];
    if (!fgets(line, sizeof(line), stdin) || !strchr(line, '\n')) {
        bs_fail(e, BS_USAGE, "Selection cancelled or invalid; no values read");
        return NULL;
    }
    char *p = line;
    while (*p == ' ' || *p == '\t')
        ++p;
    errno = 0;
    char *end;
    unsigned long long choice = strtoull(p, &end, 10);
    if (*p < '0' || *p > '9' || end == p || errno) {
        bs_fail(e, BS_USAGE, "Selection cancelled or invalid; no values read");
        return NULL;
    }
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')
        ++end;
    if (*end || !choice || choice > json_array_size(records)) {
        bs_fail(e, BS_USAGE, "Invalid selection; no values read");
        return NULL;
    }
    record = json_array_get(records, (size_t)(choice - 1));
    const char *id;
    if (profiles) {
        id = bs_str(record, "path");
    } else {
        bs_tab_batch tabs = {0};
        if (!bs_tab_batch_decode(records, &tabs, e))
            return NULL;
        id = tabs.items[(size_t)(choice - 1)].id;
        bs_tab_selection found = bs_tab_select(tabs.items, tabs.count, &(bs_tab_query){.id = id});
        bs_tab_batch_free(&tabs);
        if (!id || found.status != BS_TAB_OK) {
            bs_fail(e, BS_SOURCE, "Selected metadata has no unique identifier");
            return NULL;
        }
    }
    if (!id || !*id) {
        bs_fail(e, BS_SOURCE, "Selected metadata has no usable identifier");
        return NULL;
    }
    return owned_string(id, e);
}
