#include "bsess.h"
#include <ctype.h>
#include <curl/curl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

void bs_fail(bs_error *e, int code, const char *fmt, ...)
{
    if (!e)
        return;
    e->code = code;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->message, sizeof e->message, fmt, ap);
    va_end(ap);
}
double bs_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
const char *bs_str(const json_t *o, const char *key)
{
    const char *s = json_string_value(json_object_get(o, key));
    return s ? s : "";
}
bool bs_url_parse(const char *url, bs_url *p, bs_error *e)
{
    memset(p, 0, sizeof *p);
    CURLU *u = curl_url();
    if (!u) {
        bs_fail(e, BS_IO, "Cannot allocate URL parser");
        return false;
    }
    char *scheme = NULL, *host = NULL, *path = NULL, *user = NULL, *password = NULL;
    CURLUcode rc = curl_url_set(u, CURLUPART_URL, url, 0);
    if (!rc)
        rc = curl_url_get(u, CURLUPART_SCHEME, &scheme, 0);
    if (!rc)
        rc = curl_url_get(u, CURLUPART_HOST, &host, CURLU_PUNYCODE);
    if (!rc)
        rc = curl_url_get(u, CURLUPART_PATH, &path, 0);
    bool userinfo = curl_url_get(u, CURLUPART_USER, &user, 0) == CURLUE_OK ||
                    curl_url_get(u, CURLUPART_PASSWORD, &password, 0) == CURLUE_OK;
    bool ok =
        !rc && !userinfo && scheme && host && (!strcmp(scheme, "http") || !strcmp(scheme, "https"));
    if (ok) {
        p->scheme = strdup(scheme);
        p->host = strdup(host);
        p->path = strdup(path && *path ? path : "/");
        ok = p->scheme && p->host && p->path;
        if (p->host)
            for (char *c = p->host; *c; c++)
                *c = (char)tolower((unsigned char)*c);
    }
    curl_free(scheme);
    curl_free(host);
    curl_free(path);
    curl_free(user);
    curl_free(password);
    curl_url_cleanup(u);
    if (!ok) {
        bs_url_free(p);
        bs_fail(e, BS_USAGE, "Expected an absolute HTTP(S) URL without credentials");
    }
    return ok;
}
void bs_url_free(bs_url *p)
{
    free(p->scheme);
    free(p->host);
    free(p->path);
    memset(p, 0, sizeof *p);
}
bool bs_cookie_matches_parts(json_t *c, const bs_options *o, const bs_url *p)
{
    const char *domain = bs_str(c, "domain"), *path = bs_str(c, "path");
    bool dot = *domain == '.';
    if (dot)
        domain++;
    size_t hl = strlen(p->host), dl = strlen(domain), pl = strlen(path);
    bool domain_ok =
        !strcasecmp(domain, p->host) ||
        (dot && hl > dl && p->host[hl - dl - 1] == '.' && !strcasecmp(p->host + hl - dl, domain));
    json_t *host_only = json_object_get(c, "host_only");
    if (json_is_false(host_only) && !dot && hl > dl && p->host[hl - dl - 1] == '.' &&
        !strcasecmp(p->host + hl - dl, domain))
        domain_ok = true;
    bool path_ok = !*path || !strcmp(path, p->path) ||
                   (!strncmp(path, p->path, pl) && (path[pl - 1] == '/' || p->path[pl] == '/'));
    bool secure_ok = !json_is_true(json_object_get(c, "secure")) || !strcmp(p->scheme, "https");
    json_t *expiry = json_object_get(c, "expires");
    bool lifetime_ok = json_is_true(json_object_get(c, "session_only")) ||
                       !json_is_number(expiry) || json_number_value(expiry) > (double)time(NULL);
    json_t *context = json_object_get(c, "context");
    bool context_ok =
        !o->context || !json_is_string(context) || !strcmp(o->context, bs_str(c, "context"));
    if (!context_ok && isdigit((unsigned char)*o->context) &&
        isdigit((unsigned char)*bs_str(c, "context"))) {
        char *aend, *bend;
        errno = 0;
        unsigned long long a = strtoull(o->context, &aend, 10),
                           b = strtoull(bs_str(c, "context"), &bend, 10);
        if (!errno && !*aend && !*bend && a == b)
            context_ok = true;
    }
    return domain_ok && path_ok && secure_ok && lifetime_ok && context_ok;
}
bool bs_cookie_matches(json_t *c, const bs_options *o, const char *url)
{
    bs_url p;
    bs_error ignored = {0};
    if (!bs_url_parse(url, &p, &ignored))
        return false;
    bool matched = bs_cookie_matches_parts(c, o, &p);
    bs_url_free(&p);
    return matched;
}
json_t *bs_read_json(const char *path, bs_error *e)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        bs_fail(e, errno == EACCES ? BS_PERMISSION : BS_SOURCE, "Cannot open JSON input: %s",
                strerror(errno));
        return NULL;
    }
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        (unsigned long long)st.st_size > BS_LIMIT) {
        close(fd);
        bs_fail(e, BS_SOURCE, "JSON input is not a bounded regular file");
        return NULL;
    }
    size_t size = (size_t)st.st_size, used = 0;
    char *buffer = malloc(size + 1);
    if (!buffer) {
        close(fd);
        bs_fail(e, BS_IO, "Cannot allocate bounded JSON input");
        return NULL;
    }
    while (used < size) {
        ssize_t n = read(fd, buffer + used, size - used);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            free(buffer);
            close(fd);
            bs_fail(e, BS_BUSY, "JSON input changed or could not be read completely");
            return NULL;
        }
        used += (size_t)n;
    }
    struct stat after, current;
    bool stable =
        !fstat(fd, &after) && !lstat(path, &current) && st.st_dev == current.st_dev &&
        st.st_ino == current.st_ino && st.st_size == after.st_size &&
        st.st_mtim.tv_sec == after.st_mtim.tv_sec && st.st_mtim.tv_nsec == after.st_mtim.tv_nsec &&
        st.st_ctim.tv_sec == after.st_ctim.tv_sec && st.st_ctim.tv_nsec == after.st_ctim.tv_nsec;
    close(fd);
    if (!stable) {
        free(buffer);
        bs_fail(e, BS_BUSY, "JSON input changed while reading");
        return NULL;
    }
    json_error_t je;
    json_t *v = json_loadb(buffer, size, JSON_REJECT_DUPLICATES, &je);
    free(buffer);
    if (!v)
        bs_fail(e, BS_SOURCE, "Invalid JSON at line %d (content omitted)", je.line);
    return v;
}
bool bs_write_new(const char *path, const char *data, size_t n, bs_error *e)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) {
        bs_fail(e, errno == EACCES ? BS_PERMISSION : BS_IO, "Cannot create output: %s",
                strerror(errno));
        return false;
    }
    size_t off = 0;
    bool ok = true;
    while (off < n) {
        ssize_t w = write(fd, data + off, n - off);
        if (w < 0 && errno == EINTR)
            continue;
        if (w <= 0) {
            ok = false;
            break;
        }
        off += (size_t)w;
    }
    if (ok && fsync(fd))
        ok = false;
    if (close(fd))
        ok = false;
    if (!ok) {
        unlink(path);
        bs_fail(e, BS_IO, "Failed to write output");
    }
    return ok;
}
char *bs_runtime_root(bs_error *e)
{
    const char *base = getenv("XDG_RUNTIME_DIR");
    char *root = NULL;
    if (base && *base) {
        struct stat st;
        if (*base != '/' || lstat(base, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() ||
            (st.st_mode & 0077)) {
            bs_fail(e, BS_PERMISSION, "XDG_RUNTIME_DIR must be an owned private directory");
            return NULL;
        }
        if (asprintf(&root, "%s/bsess", base) < 0)
            root = NULL;
    } else {
        const char *tmp = access("/tmp/opencode", W_OK | X_OK) == 0 ? "/tmp/opencode" : "/tmp";
        if (asprintf(&root, "%s/bsess-%lu", tmp, (unsigned long)geteuid()) < 0)
            root = NULL;
    }
    if (!root) {
        bs_fail(e, BS_IO, "Out of memory");
        return NULL;
    }
    if (mkdir(root, 0700) && errno != EEXIST) {
        bs_fail(e, BS_IO, "Cannot create runtime directory");
        free(root);
        return NULL;
    }
    struct stat st;
    if (lstat(root, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 0077)) {
        bs_fail(e, BS_PERMISSION, "Runtime directory is not owned and private");
        free(root);
        return NULL;
    }
    return root;
}
