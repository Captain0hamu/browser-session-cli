#ifndef BSESS_PLATFORM_H
#define BSESS_PLATFORM_H

#include "bsess.h"
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

/* OS metadata units and paths are normalized at this boundary. */
struct timespec bs_stat_mtime(const struct stat *st);
struct timespec bs_stat_ctime(const struct stat *st);
bool bs_stat_times_equal(const struct stat *a, const struct stat *b);
bool bs_stat_identity_equal(const struct stat *a, const struct stat *b);
json_int_t bs_peak_rss_kib(long native_rss);
ssize_t bs_executable_path(char *buffer, size_t capacity);
json_t *bs_firefox_registry_roots(bs_error *e);

/* Creation and read-only discovery share one policy. read-only mode never
 * creates any path; callers own the returned descriptor and optional path. */
int bs_runtime_open(bool create, char **path, bs_error *e);

#endif
