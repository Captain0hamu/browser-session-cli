#include "bsess.h"
#include <errno.h>
#include <fcntl.h>
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool identity_equal(const struct stat *a, const struct stat *b)
{
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino && a->st_size == b->st_size &&
           a->st_mtim.tv_sec == b->st_mtim.tv_sec && a->st_mtim.tv_nsec == b->st_mtim.tv_nsec &&
           a->st_ctim.tv_sec == b->st_ctim.tv_sec && a->st_ctim.tv_nsec == b->st_ctim.tv_nsec;
}

/* 1 = safe in-memory image, 0 = WAL/journal requires an unsupported provider,
 * -1 = error. SQLite never opens the original profile, even read-only. */
static int schema_snapshot(const char *path, sqlite3 **db, unsigned char **image, bs_error *e)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        bs_fail(e, BS_SOURCE, "Cannot read Chrome database header");
        return -1;
    }
    struct stat before, after, current;
    unsigned char header[20];
    int result = -1;
    if (fstat(fd, &before) || !S_ISREG(before.st_mode) || before.st_size < 20 ||
        before.st_size > BS_LIMIT) {
        bs_fail(e, BS_SOURCE,
                "Chrome metadata image exceeds limits or is not a regular SQLite file");
        goto done;
    }
    if (pread(fd, header, sizeof header, 0) != (ssize_t)sizeof header ||
        memcmp(header, "SQLite format 3\0", 16)) {
        bs_fail(e, BS_SOURCE, "Invalid Chrome SQLite header");
        goto done;
    }
    if (header[18] == 2 || header[19] == 2) {
        result = 0;
        goto done;
    }
    const char *suffixes[] = {"-wal", "-journal"};
    for (size_t i = 0; i < 2; i++) {
        char *sidecar = NULL;
        if (asprintf(&sidecar, "%s%s", path, suffixes[i]) < 0) {
            bs_fail(e, BS_IO, "Out of memory");
            goto done;
        }
        struct stat st;
        bool active = !lstat(sidecar, &st) && (!S_ISREG(st.st_mode) || st.st_size > 0);
        free(sidecar);
        if (active) {
            result = 0;
            goto done;
        }
    }
    *image = sqlite3_malloc64((sqlite3_uint64)before.st_size);
    if (!*image) {
        bs_fail(e, BS_IO, "Cannot allocate bounded metadata snapshot");
        goto done;
    }
    size_t used = 0;
    while (used < (size_t)before.st_size) {
        ssize_t n = read(fd, *image + used, (size_t)before.st_size - used);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            bs_fail(e, BS_BUSY, "Chrome metadata changed while reading");
            goto done;
        }
        used += (size_t)n;
    }
    if (fstat(fd, &after) || lstat(path, &current) || !identity_equal(&before, &after) ||
        !identity_equal(&before, &current)) {
        bs_fail(e, BS_BUSY, "Chrome metadata changed while reading");
        goto done;
    }
    for (size_t i = 0; i < 2; i++) {
        char *sidecar = NULL;
        if (asprintf(&sidecar, "%s%s", path, suffixes[i]) < 0) {
            bs_fail(e, BS_IO, "Out of memory");
            goto done;
        }
        struct stat st;
        bool active = !lstat(sidecar, &st) && (!S_ISREG(st.st_mode) || st.st_size > 0);
        free(sidecar);
        if (active) {
            result = 0;
            goto done;
        }
    }
    if ((*image)[18] == 2 || (*image)[19] == 2) {
        result = 0;
        goto done;
    }
    if (sqlite3_open(":memory:", db) != SQLITE_OK ||
        sqlite3_deserialize(*db, "main", *image, before.st_size, before.st_size,
                            SQLITE_DESERIALIZE_READONLY) != SQLITE_OK) {
        bs_fail(e, BS_SOURCE, "Cannot open Chrome metadata snapshot");
        goto done;
    }
    result = 1;
done:
    close(fd);
    if (result != 1) {
        sqlite3_close(*db);
        *db = NULL;
        sqlite3_free(*image);
        *image = NULL;
    }
    return result;
}

/* This capability probe reads schema/counts, never encrypted_value contents.
 * It does not implement a key-storage provider or cookie decryption. */
json_t *bs_chrome_offline_doctor(const char *profile, bs_error *e)
{
    json_t *report = json_pack(
        "{s:s,s:s,s:b,s:s,s:s,s:s}", "browser", "chrome", "backend", "offline", "cookie_extraction",
        0, "status", "unsupported", "key_storage_provider", "not-implemented", "reason",
        "Use managed live Chrome; default-profile protection is not bypassed.");
    if (!profile) {
        json_object_set_new(report, "schema_probe",
                            json_string("not-requested; supply --profile to inspect metadata"));
        return report;
    }
    const char *suffixes[] = {"/Network/Cookies", "/Cookies", "/Default/Network/Cookies",
                              "/Default/Cookies"};
    char *path = NULL;
    for (size_t i = 0; i < sizeof suffixes / sizeof *suffixes; i++) {
        char *candidate = NULL;
        if (asprintf(&candidate, "%s%s", profile, suffixes[i]) < 0) {
            json_decref(report);
            bs_fail(e, BS_IO, "Out of memory");
            return NULL;
        }
        struct stat st;
        if (!lstat(candidate, &st) && S_ISREG(st.st_mode)) {
            path = candidate;
            break;
        }
        free(candidate);
    }
    if (!path) {
        json_decref(report);
        bs_fail(e, BS_SOURCE, "No Chrome Cookie DB in the selected profile");
        return NULL;
    }
    sqlite3 *db = NULL;
    unsigned char *image = NULL;
    int snapshot = schema_snapshot(path, &db, &image, e);
    free(path);
    if (snapshot == 0) {
        json_object_set_new(report, "schema_probe",
                            json_string("deferred: WAL/rollback state requires a consistent "
                                        "snapshot; original SQLite is never opened"));
        json_object_set_new(report, "encrypted_value_column", json_null());
        json_object_set_new(report, "records", json_null());
        return report;
    }
    if (snapshot < 0) {
        json_decref(report);
        return NULL;
    }
    sqlite3_busy_timeout(db, 100);
    sqlite3_exec(db, "PRAGMA query_only=ON; BEGIN", NULL, NULL, NULL);
    sqlite3_stmt *s = NULL;
    int rc = sqlite3_prepare_v2(db, "PRAGMA table_info(cookies)", -1, &s, NULL);
    bool encrypted = false, value = false, host = false;
    int fields = 0;
    if (rc == SQLITE_OK)
        while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
            const char *name = (const char *)sqlite3_column_text(s, 1);
            if (!name)
                continue;
            encrypted |= !strcmp(name, "encrypted_value");
            value |= !strcmp(name, "value");
            host |= !strcmp(name, "host_key");
            fields++;
        }
    sqlite3_finalize(s);
    s = NULL;
    if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED) {
        sqlite3_close(db);
        sqlite3_free(image);
        json_decref(report);
        bs_fail(e, BS_BUSY,
                "Chrome schema is locked; close that profile normally or use managed live");
        return NULL;
    }
    if (rc != SQLITE_DONE || !fields || !host) {
        sqlite3_close(db);
        sqlite3_free(image);
        json_decref(report);
        bs_fail(e, BS_SOURCE, "Unrecognized Chrome Cookie schema");
        return NULL;
    }
    json_object_set_new(report, "schema_fields", json_integer(fields));
    json_object_set_new(report, "encrypted_value_column", json_boolean(encrypted));
    json_object_set_new(report, "plaintext_value_column", json_boolean(value));
    if (encrypted) {
        rc = sqlite3_prepare_v2(
            db, "SELECT count(*),coalesce(sum(length(encrypted_value)>0),0) FROM cookies", -1, &s,
            NULL);
        if (rc == SQLITE_OK && sqlite3_step(s) == SQLITE_ROW) {
            json_object_set_new(report, "records", json_integer(sqlite3_column_int64(s, 0)));
            json_object_set_new(report, "encrypted_records",
                                json_integer(sqlite3_column_int64(s, 1)));
        }
        sqlite3_finalize(s);
    }
    sqlite3_close(db);
    sqlite3_free(image);
    json_object_set_new(report, "schema_probe",
                        json_string("read-only in-memory metadata; no keys or values selected; "
                                    "stable metadata is not atomic snapshot proof"));
    json_object_set_new(report, "secret_service_state",
                        json_string(getenv("DBUS_SESSION_BUS_ADDRESS")
                                        ? "session-bus-present; authorization/unlock not probed"
                                        : "session-bus-not-advertised"));
    return report;
}
