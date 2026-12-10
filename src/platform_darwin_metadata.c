#include "bsess_platform.h"
#include <errno.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef __APPLE__
#error "This metadata adapter requires the Darwin SDK"
#endif

struct timespec bs_stat_mtime(const struct stat *st)
{
    return st->st_mtimespec;
}

struct timespec bs_stat_ctime(const struct stat *st)
{
    return st->st_ctimespec;
}

json_int_t bs_peak_rss_kib(long native_rss)
{
    /* XNU assigns task_basic_info.resident_size_max (bytes) to ru_maxrss. */
    return (json_int_t)(native_rss / 1024);
}

ssize_t bs_executable_path(char *buffer, size_t capacity)
{
    if (!buffer || capacity < 2 || capacity > UINT32_MAX) {
        errno = !buffer ? EINVAL : ENAMETOOLONG;
        return -1;
    }
    uint32_t size = (uint32_t)capacity;
    if (_NSGetExecutablePath(buffer, &size)) {
        buffer[0] = 0;
        errno = ENAMETOOLONG;
        return -1;
    }
    /* dyld documents a possibly relative or symlink path, not a real path. */
    char *resolved = realpath(buffer, NULL);
    if (!resolved) {
        buffer[0] = 0;
        return -1;
    }
    size_t length = strlen(resolved);
    if (length >= capacity || length > (size_t)SSIZE_MAX) {
        free(resolved);
        buffer[0] = 0;
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(buffer, resolved, length + 1);
    free(resolved);
    return (ssize_t)length;
}

json_t *bs_firefox_registry_roots(bs_error *e)
{
    const char *home = getenv("HOME");
    if (!home || !*home) {
        bs_fail(e, BS_SOURCE, "HOME is not set; specify a profile directory");
        return NULL;
    }
    char *path = NULL;
    json_t *roots = json_array();
    if (!roots || asprintf(&path, "%s/Library/Application Support/Firefox", home) < 0 ||
        json_array_append_new(roots, path ? json_string(path) : NULL)) {
        free(path);
        json_decref(roots);
        bs_fail(e, BS_IO, "Out of memory");
        return NULL;
    }
    free(path);
    return roots;
}
