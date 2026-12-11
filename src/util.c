#include "bsess.h"
#include "bsess_platform.h"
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

const char *bs_env(const char *suffix)
{
    char key[128];
    int length = snprintf(key, sizeof key, BS_ENV_PREFIX "_%s", suffix);
    if (length < 0 || (size_t)length >= sizeof key)
        return NULL;
    const char *value = getenv(key);
    if (value)
        return value;
    length = snprintf(key, sizeof key, "BSESS_%s", suffix);
    return length >= 0 && (size_t)length < sizeof key ? getenv(key) : NULL;
}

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
    bool stable = !fstat(fd, &after) && !lstat(path, &current) && st.st_dev == current.st_dev &&
                  st.st_ino == current.st_ino && st.st_size == after.st_size &&
                  bs_stat_times_equal(&st, &after);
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
    char *root = NULL;
    int fd = bs_runtime_open(true, &root, e);
    if (fd < 0)
        return NULL;
    close(fd);
    return root;
}
