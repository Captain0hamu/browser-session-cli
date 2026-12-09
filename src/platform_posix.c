#include "bsess_platform.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef __linux__
#error "This adapter is verified for Linux only; add and validate a target adapter before porting"
#endif

struct timespec bs_stat_mtime(const struct stat *st)
{
    return st->st_mtim;
}

struct timespec bs_stat_ctime(const struct stat *st)
{
    return st->st_ctim;
}

bool bs_stat_times_equal(const struct stat *a, const struct stat *b)
{
    struct timespec am = bs_stat_mtime(a), bm = bs_stat_mtime(b);
    struct timespec ac = bs_stat_ctime(a), bc = bs_stat_ctime(b);
    return am.tv_sec == bm.tv_sec && am.tv_nsec == bm.tv_nsec && ac.tv_sec == bc.tv_sec &&
           ac.tv_nsec == bc.tv_nsec;
}

bool bs_stat_identity_equal(const struct stat *a, const struct stat *b)
{
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino && a->st_size == b->st_size &&
           bs_stat_times_equal(a, b);
}

json_int_t bs_peak_rss_kib(long native_rss)
{
    /* Linux getrusage reports KiB, not bytes. */
    return (json_int_t)native_rss;
}

ssize_t bs_executable_path(char *buffer, size_t capacity)
{
    if (capacity < 2) {
        errno = ENAMETOOLONG;
        return -1;
    }
    ssize_t length = readlink("/proc/self/exe", buffer, capacity - 1);
    if (length < 0)
        return -1;
    if ((size_t)length >= capacity - 1) {
        errno = ENAMETOOLONG;
        return -1;
    }
    buffer[length] = 0;
    return length;
}

json_t *bs_firefox_registry_roots(bs_error *e)
{
    const char *home = getenv("HOME"), *config = getenv("XDG_CONFIG_HOME");
    if (!home || !*home) {
        bs_fail(e, BS_SOURCE, "HOME is not set; specify a profile directory");
        return NULL;
    }
    json_t *roots = json_array();
    const char *suffixes[] = {".mozilla/firefox", ".var/app/org.mozilla.firefox/.mozilla/firefox"};
    for (size_t i = 0; roots && i < sizeof suffixes / sizeof suffixes[0]; i++) {
        char *path = NULL;
        if (asprintf(&path, "%s/%s", home, suffixes[i]) < 0 ||
            json_array_append_new(roots, path ? json_string(path) : NULL)) {
            free(path);
            json_decref(roots);
            roots = NULL;
            break;
        }
        free(path);
    }
    char *path = NULL;
    if (roots && ((config && *config ? asprintf(&path, "%s/mozilla/firefox", config)
                                     : asprintf(&path, "%s/.config/mozilla/firefox", home)) < 0 ||
                  json_array_append_new(roots, path ? json_string(path) : NULL))) {
        json_decref(roots);
        roots = NULL;
    }
    free(path);
    if (!roots)
        bs_fail(e, BS_IO, "Out of memory");
    return roots;
}

static bool private_directory(const struct stat *st)
{
    return S_ISDIR(st->st_mode) && st->st_uid == geteuid() && !(st->st_mode & 0077);
}

int bs_runtime_open(bool create, char **path, bs_error *e)
{
    if (path)
        *path = NULL;
    const char *base = getenv("XDG_RUNTIME_DIR");
    bool xdg = base && *base;
    const char *label = xdg ? "XDG_RUNTIME_DIR" : "TMPDIR";
    if (!xdg) {
        base = getenv("TMPDIR");
        if (!base || !*base)
            base = "/tmp";
    }
    if (*base != '/') {
        bs_fail(e, BS_PERMISSION, "%s must be an absolute directory", label);
        return -1;
    }
    char *normalized = strdup(base);
    if (!normalized) {
        bs_fail(e, BS_IO, "Out of memory");
        return -1;
    }
    size_t length = strlen(normalized);
    while (length > 1 && normalized[length - 1] == '/')
        normalized[--length] = 0;
    base = normalized;
    /* Reject final symlinks and pin both base and child by descriptor. For a
     * shared temporary base only an owned private child is ever used. */
    int parent = open(base, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    struct stat st;
    bool valid = parent >= 0 && !fstat(parent, &st);
    if (valid) {
        if (xdg)
            valid = private_directory(&st);
        else
            valid = S_ISDIR(st.st_mode) && (st.st_uid == geteuid() || st.st_uid == 0) &&
                    (!(st.st_mode & 0022) || (st.st_mode & S_ISVTX));
    }
    if (!valid) {
        if (parent >= 0)
            close(parent);
        bs_fail(e, BS_PERMISSION,
                "%s must be an owned directory or a trusted sticky temporary directory", label);
        free(normalized);
        return -1;
    }
    char name[64];
    if (xdg)
        strcpy(name, BS_RUNTIME_NAMESPACE);
    else
        snprintf(name, sizeof name, BS_RUNTIME_NAMESPACE "-%lu", (unsigned long)geteuid());
    if (create && mkdirat(parent, name, 0700) && errno != EEXIST) {
        close(parent);
        bs_fail(e, BS_IO, "Cannot create runtime directory");
        free(normalized);
        return -1;
    }
    int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    close(parent);
    if (fd < 0 || fstat(fd, &st) || !private_directory(&st)) {
        if (fd >= 0)
            close(fd);
        bs_fail(e, BS_PERMISSION, "Runtime directory is not owned and private");
        free(normalized);
        return -1;
    }
    if (path && asprintf(path, "%s/%s", base, name) < 0) {
        *path = NULL;
        close(fd);
        bs_fail(e, BS_IO, "Out of memory");
        free(normalized);
        return -1;
    }
    free(normalized);
    return fd;
}
