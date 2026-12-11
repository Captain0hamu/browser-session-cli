#include "bsess_platform.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef __linux__
#error "Linux metadata adapter selected for a non-Linux target"
#endif

struct timespec bs_stat_mtime(const struct stat *st)
{
    return st->st_mtim;
}

struct timespec bs_stat_ctime(const struct stat *st)
{
    return st->st_ctim;
}

json_int_t bs_peak_rss_kib(long native_rss)
{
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
    const char *suffixes[] = {".mozilla/firefox", ".var/app/org.mozilla.firefox/.mozilla/firefox",
                              ".var/app/org.mozilla.firefox/config/mozilla/firefox",
                              "snap/firefox/common/.mozilla/firefox"};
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
