#include "bsess.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <curl/curl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Only private, locally launched instances are accepted. No attach-by-URL API. */
typedef struct {
    char *root, *dir, *manifest;
    json_t *meta;
} instance;

typedef struct {
    int fd;
    CURL *curl;
    double deadline;
    unsigned next_id;
} wire;
typedef struct {
    char *data;
    size_t size;
    bool overflow;
} buffer;
static volatile sig_atomic_t cancelled;
static volatile sig_atomic_t guardian_stop;

/* Unlike the public convenience helper, protocol fields distinguish absent
 * strings from empty strings. All required fields are checked before use. */
static const char *protocol_string(const json_t *o, const char *key)
{
    return json_string_value(json_object_get(o, key));
}

static void cancel_handler(int sig)
{
    (void)sig;
    cancelled = 1;
}
static void guardian_handler(int sig)
{
    (void)sig;
    guardian_stop = 1;
}

typedef struct {
    struct sigaction intr, term;
} signals;
static void signals_begin(signals *old)
{
    struct sigaction sa = {0};
    sa.sa_handler = cancel_handler;
    sigemptyset(&sa.sa_mask);
    cancelled = 0;
    sigaction(SIGINT, &sa, &old->intr);
    sigaction(SIGTERM, &sa, &old->term);
}
static void signals_end(signals *old)
{
    sigaction(SIGINT, &old->intr, NULL);
    sigaction(SIGTERM, &old->term, NULL);
}

static double deadline_for(const bs_options *o)
{
    return bs_now() + (double)(o->timeout_ms > 0 ? o->timeout_ms : 15000) / 1000.0;
}

static bool wait_fd(int fd, short events, double deadline, bs_error *e)
{
    while (!cancelled) {
        double left = deadline - bs_now();
        if (left <= 0) {
            bs_fail(e, BS_BUSY, "Live protocol operation timed out");
            return false;
        }
        int ms = left > 0.2 ? 200 : (int)(left * 1000.0) + 1;
        struct pollfd p = {.fd = fd, .events = events};
        int n = poll(&p, 1, ms);
        if (n > 0 && (p.revents & events))
            return true;
        if (n > 0 && (p.revents & (POLLHUP | POLLERR | POLLNVAL))) {
            bs_fail(e, BS_PROTOCOL, "Live protocol connection closed");
            return false;
        }
        if (n < 0 && errno != EINTR)
            break;
    }
    bs_fail(e, cancelled ? BS_BUSY : BS_IO,
            cancelled ? "Live operation interrupted" : "Live socket polling failed");
    return false;
}

static bool random_bytes(void *data, size_t n)
{
    unsigned char *p = data;
    while (n) {
        ssize_t r = getrandom(p, n, 0);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return false;
        p += (size_t)r;
        n -= (size_t)r;
    }
    return true;
}

static char *join(const char *a, const char *b)
{
    char *p = NULL;
    if (asprintf(&p, "%s/%s", a, b) < 0)
        return NULL;
    return p;
}

static unsigned long long process_start(pid_t pid, pid_t *group)
{
    char path[64], buf[4096];
    snprintf(path, sizeof(path), "/proc/%ld/stat", (long)pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';
    char *p = strrchr(buf, ')');
    if (!p || p[1] != ' ')
        return 0;
    p += 2;
    char *save = NULL, *tok = strtok_r(p, " ", &save);
    for (int field = 3; tok; ++field, tok = strtok_r(NULL, " ", &save)) {
        if (field == 3 && (!strcmp(tok, "Z") || !strcmp(tok, "X")))
            return 0;
        if (field == 5 && group)
            *group = (pid_t)strtol(tok, NULL, 10);
        if (field == 22)
            return strtoull(tok, NULL, 10);
    }
    return 0;
}

static bool private_dir(const char *path)
{
    struct stat st;
    return lstat(path, &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == getuid() &&
           !(st.st_mode & 0077);
}

/* fd-relative removal never follows symlinks, including browser-created links. */
static void remove_contents(int fd)
{
    int copy = dup(fd);
    if (copy < 0)
        return;
    DIR *d = fdopendir(copy);
    if (!d) {
        close(copy);
        return;
    }
    struct dirent *ent;
    while ((ent = readdir(d))) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;
        struct stat st;
        if (fstatat(fd, ent->d_name, &st, AT_SYMLINK_NOFOLLOW))
            continue;
        if (S_ISDIR(st.st_mode)) {
            int sub = openat(fd, ent->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (sub >= 0) {
                remove_contents(sub);
                close(sub);
            }
            unlinkat(fd, ent->d_name, AT_REMOVEDIR);
        } else
            unlinkat(fd, ent->d_name, 0);
    }
    closedir(d);
}

static void remove_instance(const char *dir)
{
    if (!private_dir(dir))
        return;
    int fd = open(dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd >= 0) {
        remove_contents(fd);
        close(fd);
        rmdir(dir);
    }
    char *manifest = NULL;
    if (asprintf(&manifest, "%s.json", dir) >= 0) {
        unlink(manifest);
        free(manifest);
    }
}

static void instance_free(instance *i)
{
    free(i->root);
    free(i->dir);
    free(i->manifest);
    json_decref(i->meta);
    memset(i, 0, sizeof(*i));
}

static bool valid_id(const char *id)
{
    if (!id || strlen(id) != 32)
        return false;
    for (size_t n = 0; n < 32; ++n)
        if (!((id[n] >= '0' && id[n] <= '9') || (id[n] >= 'a' && id[n] <= 'f')))
            return false;
    return true;
}

static bool owned_process(json_t *m, const char *pid_key, const char *start_key, bool group_leader)
{
    json_int_t v = json_integer_value(json_object_get(m, pid_key));
    const char *start = protocol_string(m, start_key);
    if (v <= 1 || v > INT_MAX || !start || !*start)
        return false;
    pid_t group = 0;
    unsigned long long actual = process_start((pid_t)v, &group);
    return actual && actual == strtoull(start, NULL, 10) && (!group_leader || group == (pid_t)v);
}

static bool instance_load(const bs_options *o, instance *i, bs_error *e)
{
    memset(i, 0, sizeof(*i));
    if (!valid_id(o->instance)) {
        bs_fail(e, BS_USAGE, "An explicit managed --instance ID is required");
        return false;
    }
    i->root = bs_runtime_root(e);
    if (!i->root)
        return false;
    i->dir = join(i->root, o->instance);
    if (i->dir && asprintf(&i->manifest, "%s.json", i->dir) < 0)
        i->manifest = NULL;
    if (!i->manifest || !private_dir(i->dir)) {
        bs_fail(e, BS_SOURCE, "Managed instance is absent or not private");
        goto fail;
    }
    struct stat st;
    if (lstat(i->manifest, &st) || !S_ISREG(st.st_mode) || st.st_uid != getuid() ||
        (st.st_mode & 0077) || st.st_size > 65536) {
        bs_fail(e, BS_PERMISSION, "Managed instance manifest is not a private regular file");
        goto fail;
    }
    i->meta = bs_read_json(i->manifest, e);
    if (!i->meta)
        goto fail;
    const char *id = protocol_string(i->meta, "instance");
    const char *browser = protocol_string(i->meta, "browser");
    if (!id || strcmp(id, o->instance) || !browser ||
        (strcmp(browser, "chrome") && strcmp(browser, "firefox")) ||
        json_integer_value(json_object_get(i->meta, "uid")) != (json_int_t)getuid()) {
        bs_fail(e, BS_PERMISSION, "Managed manifest identity is invalid");
        goto fail;
    }
    if (o->browser && strcmp(o->browser, browser)) {
        bs_fail(e, BS_USAGE, "Browser does not match the managed instance");
        goto fail;
    }
    if (o->profile) {
        char *managed_profile = join(i->dir, "profile");
        if (!managed_profile) {
            bs_fail(e, BS_IO, "Cannot verify managed profile selection");
            goto fail;
        }
        bool match = !strcmp(o->profile, id) || !strcmp(o->profile, managed_profile);
        free(managed_profile);
        if (!match) {
            bs_fail(e, BS_USAGE,
                    "Profile does not match the explicit managed instance; use its ID or private "
                    "profile path");
            goto fail;
        }
    }
    if (!owned_process(i->meta, "owner_pid", "owner_start", true) ||
        !owned_process(i->meta, "pid", "process_start", false)) {
        bs_fail(e, BS_SOURCE, "Managed instance process identity is no longer live");
        goto fail;
    }
    return true;
fail:
    instance_free(i);
    return false;
}

static size_t http_write(char *data, size_t a, size_t b, void *userdata)
{
    buffer *out = userdata;
    if (a && b > SIZE_MAX / a)
        return 0;
    size_t n = a * b;
    if (n > BS_LIMIT - out->size) {
        out->overflow = true;
        return 0;
    }
    char *p = realloc(out->data, out->size + n + 1);
    if (!p)
        return 0;
    out->data = p;
    memcpy(p + out->size, data, n);
    out->size += n;
    p[out->size] = '\0';
    return n;
}
static int http_progress(void *unused, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d)
{
    (void)unused;
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    return cancelled != 0;
}

static bool loopback_url(const char *url, bool websocket, unsigned *port, const char **path)
{
    const char *prefix = websocket ? "ws://127.0.0.1:" : "http://127.0.0.1:";
    if (!url || strncmp(url, prefix, strlen(prefix)))
        return false;
    const char *p = url + strlen(prefix);
    if (*p < '1' || *p > '9')
        return false;
    char *end;
    unsigned long n = strtoul(p, &end, 10);
    if (n > 65535 || *end != '/')
        return false;
    for (const char *s = end; *s; ++s)
        if ((unsigned char)*s <= 32 || *s == 127)
            return false;
    *port = (unsigned)n;
    *path = end;
    return true;
}

static json_t *http_json(const char *url, const char *method, json_t *body, double deadline,
                         bs_error *e)
{
    unsigned port;
    const char *path;
    if (!loopback_url(url, false, &port, &path)) {
        bs_fail(e, BS_PERMISSION, "Only managed IPv4 loopback HTTP endpoints are permitted");
        return NULL;
    }
    (void)port;
    (void)path;
    double left = deadline - bs_now();
    if (left <= 0 || cancelled) {
        bs_fail(e, BS_BUSY, "Live operation timed out or interrupted");
        return NULL;
    }
    CURL *c = curl_easy_init();
    if (!c) {
        bs_fail(e, BS_IO, "Cannot initialize libcurl");
        return NULL;
    }
    buffer out = {0};
    char *data = body ? json_dumps(body, JSON_COMPACT) : NULL;
    struct curl_slist *headers = curl_slist_append(NULL, "Content-Type: application/json");
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_PROXY, "");
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, (long)(left * 1000.0) + 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, (long)(left * 1000.0) + 1L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, http_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &out);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, http_progress);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
    if (data)
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, data);
    CURLcode rc = curl_easy_perform(c);
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(c);
    curl_slist_free_all(headers);
    free(data);
    json_t *result = NULL;
    if (rc != CURLE_OK)
        bs_fail(e, cancelled ? BS_BUSY : BS_PROTOCOL,
                out.overflow ? "HTTP response exceeds BS_LIMIT" : "Managed HTTP request failed: %s",
                curl_easy_strerror(rc));
    else if (status < 200 || status >= 300)
        bs_fail(e, BS_PROTOCOL, "Managed HTTP endpoint returned status %ld", status);
    else {
        json_error_t je;
        result = json_loadb(out.data ? out.data : "", out.size, JSON_REJECT_DUPLICATES, &je);
        if (!json_is_object(result)) {
            json_decref(result);
            result = NULL;
            bs_fail(e, BS_PROTOCOL, "Managed HTTP endpoint returned invalid JSON");
        }
    }
    free(out.data);
    return result;
}

static void wire_close(wire *w)
{
    if (w->curl)
        curl_easy_cleanup(w->curl);
    w->curl = NULL;
    w->fd = -1;
}

static bool curl_has_websocket(void)
{
    const curl_version_info_data *cv = curl_version_info(CURLVERSION_NOW);
    if (cv && cv->protocols)
        for (const char *const *p = cv->protocols; *p; ++p)
            if (!strcmp(*p, "ws"))
                return true;
    return false;
}

typedef struct {
    char expected[32];
    bool upgrade, connection, accepted;
    unsigned accept_count;
} handshake;

static bool header_token(const char *text, size_t length, const char *wanted)
{
    while (length) {
        const char *end = memchr(text, ',', length);
        size_t n = end ? (size_t)(end - text) : length;
        size_t consume = n + (end ? 1u : 0u);
        while (n && isspace((unsigned char)*text)) {
            text++;
            n--;
        }
        while (n && isspace((unsigned char)text[n - 1]))
            n--;
        if (strlen(wanted) == n && !strncasecmp(text, wanted, n))
            return true;
        /* Advance relative to the original segment, including leading spaces. */
        if (!end)
            break;
        length -= consume;
        text = end + 1;
    }
    return false;
}

static size_t websocket_headers(char *line, size_t a, size_t b, void *opaque)
{
    handshake *h = opaque;
    if (a && b > SIZE_MAX / a)
        return 0;
    size_t n = a * b;
    if (n > 8192)
        return 0;
    if (n >= 5 && !strncasecmp(line, "HTTP/", 5)) {
        h->upgrade = h->connection = h->accepted = false;
        h->accept_count = 0;
        return n;
    }
    char *colon = memchr(line, ':', n);
    if (!colon)
        return n;
    size_t key_size = (size_t)(colon - line);
    const char *value = colon + 1;
    size_t length = n - key_size - 1;
    while (length && isspace((unsigned char)*value)) {
        value++;
        length--;
    }
    while (length && isspace((unsigned char)value[length - 1]))
        length--;
    if (key_size == 20 && !strncasecmp(line, "Sec-WebSocket-Accept", 20)) {
        h->accept_count++;
        h->accepted =
            length == strlen(h->expected) && CRYPTO_memcmp(value, h->expected, length) == 0;
    } else if (key_size == 7 && !strncasecmp(line, "Upgrade", 7)) {
        h->upgrade = header_token(value, length, "websocket");
    } else if (key_size == 10 && !strncasecmp(line, "Connection", 10)) {
        h->connection |= header_token(value, length, "Upgrade");
    }
    return n;
}

static bool wire_open(wire *w, const char *url, double deadline, bs_error *e)
{
    memset(w, 0, sizeof(*w));
    w->fd = -1;
    w->deadline = deadline;
    unsigned port;
    const char *path;
    if (!loopback_url(url, true, &port, &path)) {
        bs_fail(e, BS_PERMISSION, "Managed WebSocket must use 127.0.0.1 and a local port");
        return false;
    }
    (void)port;
    (void)path;
    if (!curl_has_websocket()) {
        bs_fail(e, BS_UNSUPPORTED,
                "libcurl lacks WebSocket support; use nix develop with curl.override { "
                "websocketSupport = true; }");
        return false;
    }
    /* curl's WebSocket transport is not an RFC6455 Accept verifier in every
     * supported build. Own the nonce and verify the complete HTTP upgrade. */
    unsigned char nonce[16], digest[EVP_MAX_MD_SIZE];
    unsigned digest_size = 0;
    unsigned char key[32];
    handshake h = {0};
    char challenge[128], key_header[80];
    if (!random_bytes(nonce, sizeof nonce) || EVP_EncodeBlock(key, nonce, 16) != 24) {
        bs_fail(e, BS_IO, "Cannot generate WebSocket handshake nonce");
        return false;
    }
    snprintf(challenge, sizeof challenge, "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key);
    if (EVP_Digest(challenge, strlen(challenge), digest, &digest_size, EVP_sha1(), NULL) != 1 ||
        digest_size != 20 || EVP_EncodeBlock((unsigned char *)h.expected, digest, 20) != 28) {
        bs_fail(e, BS_UNSUPPORTED, "RFC6455 handshake digest is unavailable");
        return false;
    }
    snprintf(key_header, sizeof key_header, "Sec-WebSocket-Key: %s", key);
    struct curl_slist *headers = curl_slist_append(NULL, key_header);
    if (!headers) {
        bs_fail(e, BS_IO, "Cannot allocate WebSocket headers");
        return false;
    }
    double left = deadline - bs_now();
    if (left <= 0 || cancelled) {
        bs_fail(e, BS_BUSY, "WebSocket connection timed out or interrupted");
        curl_slist_free_all(headers);
        return false;
    }
    w->curl = curl_easy_init();
    if (!w->curl) {
        bs_fail(e, BS_IO, "Cannot initialize libcurl WebSocket");
        curl_slist_free_all(headers);
        return false;
    }
    curl_easy_setopt(w->curl, CURLOPT_URL, url);
    curl_easy_setopt(w->curl, CURLOPT_PROXY, "");
    curl_easy_setopt(w->curl, CURLOPT_PROTOCOLS_STR, "ws");
    curl_easy_setopt(w->curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(w->curl, CURLOPT_CONNECT_ONLY, 2L);
    curl_easy_setopt(w->curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(w->curl, CURLOPT_TIMEOUT_MS, (long)(left * 1000.0) + 1L);
    curl_easy_setopt(w->curl, CURLOPT_XFERINFOFUNCTION, http_progress);
    curl_easy_setopt(w->curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(w->curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(w->curl, CURLOPT_HEADERFUNCTION, websocket_headers);
    curl_easy_setopt(w->curl, CURLOPT_HEADERDATA, &h);
    if (curl_easy_perform(w->curl) != CURLE_OK)
        goto failed;
    long status = 0;
    curl_easy_getinfo(w->curl, CURLINFO_RESPONSE_CODE, &status);
    if (status != 101 || !h.upgrade || !h.connection || !h.accepted || h.accept_count != 1) {
        bs_fail(e, BS_PROTOCOL, "Invalid RFC6455 WebSocket upgrade response");
        goto failed;
    }
    curl_easy_setopt(w->curl, CURLOPT_HTTPHEADER, NULL);
    curl_easy_setopt(w->curl, CURLOPT_HEADERFUNCTION, NULL);
    curl_easy_setopt(w->curl, CURLOPT_HEADERDATA, NULL);
    curl_slist_free_all(headers);
    headers = NULL;
    curl_socket_t fd = CURL_SOCKET_BAD;
    if (curl_easy_getinfo(w->curl, CURLINFO_ACTIVESOCKET, &fd) != CURLE_OK || fd == CURL_SOCKET_BAD)
        goto failed;
    w->fd = (int)fd;
    return true;
failed:
    curl_slist_free_all(headers);
    wire_close(w);
    if (!e->code)
        bs_fail(e, BS_PROTOCOL, "Managed WebSocket handshake failed");
    return false;
}

static bool wire_send(wire *w, unsigned opcode, const void *data, size_t n, bs_error *e)
{
    if (n > BS_LIMIT) {
        bs_fail(e, BS_PROTOCOL, "WebSocket payload exceeds BS_LIMIT");
        return false;
    }
    const unsigned char *p = data;
    for (size_t off = 0; off < n;) {
        if (cancelled || bs_now() >= w->deadline) {
            bs_fail(e, BS_BUSY, "WebSocket send interrupted or timed out");
            return false;
        }
        size_t sent = 0;
        CURLcode rc = curl_ws_send(w->curl, p + off, n - off, &sent, 0,
                                   opcode == 1 ? CURLWS_TEXT : CURLWS_PONG);
        off += sent;
        if (rc != CURLE_OK && rc != CURLE_AGAIN) {
            bs_fail(e, BS_PROTOCOL, "libcurl WebSocket send failed: %s", curl_easy_strerror(rc));
            return false;
        }
        if (rc == CURLE_AGAIN && !wait_fd(w->fd, POLLOUT, w->deadline, e))
            return false;
    }
    return true;
}

static json_t *wire_read(wire *w, bs_error *e)
{
    buffer message = {0};
    for (;;) {
        unsigned char chunk[16384];
        size_t n = 0;
        const struct curl_ws_frame *meta = NULL;
        if (cancelled || bs_now() >= w->deadline) {
            bs_fail(e, BS_BUSY, "WebSocket receive interrupted or timed out");
            goto fail;
        }
        CURLcode rc = curl_ws_recv(w->curl, chunk, sizeof(chunk), &n, &meta);
        if (rc == CURLE_AGAIN) {
            if (!wait_fd(w->fd, POLLIN, w->deadline, e))
                goto fail;
            continue;
        }
        if (rc != CURLE_OK || !meta) {
            bs_fail(e, BS_PROTOCOL, "libcurl WebSocket receive failed: %s", curl_easy_strerror(rc));
            goto fail;
        }
        if (meta->flags & CURLWS_CLOSE) {
            bs_fail(e, BS_PROTOCOL, "Managed WebSocket closed");
            goto fail;
        }
        /* libcurl automatically responds to ping; neither ping nor pong is JSON. */
        if (meta->flags & (CURLWS_PING | CURLWS_PONG))
            continue;
        if (!(meta->flags & CURLWS_TEXT) || n > BS_LIMIT - message.size || meta->bytesleft < 0 ||
            (uint64_t)meta->bytesleft > BS_LIMIT - message.size - n)
            goto invalid;
        char *p = realloc(message.data, message.size + n + 1);
        if (!p) {
            bs_fail(e, BS_IO, "Cannot allocate WebSocket message");
            goto fail;
        }
        message.data = p;
        memcpy(p + message.size, chunk, n);
        message.size += n;
        p[message.size] = '\0';
        if (!meta->bytesleft && !(meta->flags & CURLWS_CONT)) {
            json_error_t je;
            json_t *result = json_loadb(p, message.size, JSON_REJECT_DUPLICATES, &je);
            free(p);
            if (json_is_object(result))
                return result;
            json_decref(result);
            bs_fail(e, BS_PROTOCOL, "Invalid protocol JSON message");
            return NULL;
        }
    }
invalid:
    bs_fail(e, BS_PROTOCOL, "Invalid or oversized WebSocket frame");
fail:
    free(message.data);
    return NULL;
}

static json_t *rpc(wire *w, const char *method, json_t *params, const char *session, bs_error *e)
{
    unsigned id = ++w->next_id;
    json_t *request = json_pack("{s:i,s:s,s:O}", "id", (int)id, "method", method, "params", params);
    if (session)
        json_object_set_new(request, "sessionId", json_string(session));
    char *text = json_dumps(request, JSON_COMPACT);
    json_decref(request);
    if (!text) {
        bs_fail(e, BS_IO, "Cannot encode protocol request");
        return NULL;
    }
    bool ok = wire_send(w, 1, text, strlen(text), e);
    free(text);
    if (!ok)
        return NULL;
    for (unsigned events = 0; events < 100000; ++events) {
        json_t *reply = wire_read(w, e);
        if (!reply)
            return NULL;
        if (json_integer_value(json_object_get(reply, "id")) != (json_int_t)id) {
            json_decref(reply);
            continue;
        }
        const char *type = protocol_string(reply, "type");
        if (json_object_get(reply, "error") || (type && !strcmp(type, "error"))) {
            /* Do not print server messages, which may embed URLs or cookie values. */
            bs_fail(e, BS_PROTOCOL, "Managed browser rejected protocol method %s", method);
            json_decref(reply);
            return NULL;
        }
        json_t *result = json_object_get(reply, "result");
        if (!json_is_object(result)) {
            bs_fail(e, BS_PROTOCOL, "Protocol method %s returned no result object", method);
            json_decref(reply);
            return NULL;
        }
        json_incref(result);
        json_decref(reply);
        return result;
    }
    bs_fail(e, BS_PROTOCOL, "Excessive protocol events");
    return NULL;
}

static json_t *call(wire *w, const char *method, json_t *params, const char *session, bs_error *e)
{
    json_t *result = rpc(w, method, params, session, e);
    json_decref(params);
    return result;
}

static bool open_instance(instance *i, wire *w, const bs_options *o, bs_error *e)
{
    if (!instance_load(o, i, e))
        return false;
    if (!wire_open(w, protocol_string(i->meta, "websocket"), deadline_for(o), e)) {
        instance_free(i);
        return false;
    }
    if (!strcmp(protocol_string(i->meta, "browser"), "chrome")) {
        json_t *v = call(w, "Browser.getVersion", json_object(), NULL, e);
        if (!v) {
            wire_close(w);
            instance_free(i);
            return false;
        }
        const char *product = protocol_string(v, "product");
        if (!product || strncmp(product, "Chrome/", 7)) {
            bs_fail(e, BS_UNSUPPORTED, "Managed endpoint is not actual Google Chrome");
            json_decref(v);
            wire_close(w);
            instance_free(i);
            return false;
        }
        json_object_set(i->meta, "runtime_version", v);
        json_decref(v);
    }
    return true;
}

static json_t *tabs_on(instance *i, wire *w, bs_error *e)
{
    bool chrome = !strcmp(protocol_string(i->meta, "browser"), "chrome");
    json_t *r = call(w, chrome ? "Target.getTargets" : "browsingContext.getTree",
                     chrome ? json_object() : json_pack("{s:i}", "maxDepth", 0), NULL, e);
    if (!r)
        return NULL;
    json_t *rows = json_object_get(r, chrome ? "targetInfos" : "contexts");
    if (!json_is_array(rows)) {
        bs_fail(e, BS_PROTOCOL, "Browser returned no tab array");
        json_decref(r);
        return NULL;
    }
    json_t *out = json_array(), *row;
    size_t index;
    json_array_foreach(rows, index, row)
    {
        if (chrome &&
            (!protocol_string(row, "type") || strcmp(protocol_string(row, "type"), "page")))
            continue;
        const char *id = protocol_string(row, chrome ? "targetId" : "context");
        const char *url = protocol_string(row, "url"), *title = protocol_string(row, "title");
        const char *context = protocol_string(row, chrome ? "browserContextId" : "userContext");
        if (!id || !url) {
            bs_fail(e, BS_PROTOCOL, "Browser returned an incomplete tab");
            json_decref(out);
            out = NULL;
            break;
        }
        /* CDP omits browserContextId for the managed default context. */
        if (chrome && !context)
            context = "default";
        json_t *tab = json_pack("{s:s,s:s,s:s}", "id", id, "url", url, "generation",
                                protocol_string(i->meta, "instance"));
        json_object_set_new(tab, "title", title ? json_string(title) : json_null());
        json_object_set_new(tab, "context", context ? json_string(context) : json_null());
        json_array_append_new(out, tab);
    }
    json_decref(r);
    return out;
}

json_t *bs_live_tabs(const bs_options *o, bs_error *e)
{
    signals sig;
    signals_begin(&sig);
    instance i = {0};
    wire w = {.fd = -1};
    json_t *out = NULL;
    if (open_instance(&i, &w, o, e)) {
        out = tabs_on(&i, &w, e);
        if (out && o->context) {
            for (size_t n = json_array_size(out); n > 0; --n) {
                const char *c = protocol_string(json_array_get(out, n - 1), "context");
                if (!c || strcmp(c, o->context))
                    json_array_remove(out, n - 1);
            }
        }
        wire_close(&w);
        instance_free(&i);
    }
    signals_end(&sig);
    return out;
}

static void copy_field(json_t *out, const char *key, json_t *in, const char *from)
{
    json_t *v = json_object_get(in, from);
    json_object_set(out, key, v ? v : json_null());
}

static json_t *normalize_cookie(json_t *c, bool chrome, const char *context, json_t *partition)
{
    json_t *out = json_object();
    copy_field(out, "name", c, "name");
    copy_field(out, "domain", c, "domain");
    copy_field(out, "path", c, "path");
    copy_field(out, "secure", c, "secure");
    copy_field(out, "http_only", c, chrome ? "httpOnly" : "httpOnly");
    copy_field(out, "same_site", c, "sameSite");
    if (chrome)
        copy_field(out, "value", c, "value");
    else {
        json_t *value = json_object_get(c, "value");
        const char *kind = protocol_string(value, "type");
        if (kind && !strcmp(kind, "string"))
            copy_field(out, "value", value, "value");
        else
            json_object_set_new(out, "value", json_null());
        json_object_set(out, "protocol_value", value ? value : json_null());
        json_object_set_new(out, "value_encoding", kind ? json_string(kind) : json_null());
        json_object_set_new(out, "value_status",
                            json_string(kind && !strcmp(kind, "string")
                                            ? "available"
                                            : "unsupported-encoding; raw protocol value retained"));
    }
    const char *domain = protocol_string(c, "domain");
    /* Both CDP and BiDi use a leading dot to distinguish domain cookies. */
    json_object_set_new(out, "host_only", domain ? json_boolean(domain[0] != '.') : json_null());
    json_t *expiry = json_object_get(c, chrome ? "expires" : "expiry");
    if (chrome) {
        copy_field(out, "session_only", c, "session");
        json_object_set(out, "expires",
                        json_is_true(json_object_get(c, "session"))
                            ? json_null()
                            : (expiry ? expiry : json_null()));
    } else {
        json_object_set_new(out, "session_only",
                            expiry && !json_is_number(expiry) ? json_null()
                                                              : json_boolean(!expiry));
        json_object_set(out, "expires", expiry ? expiry : json_null());
    }
    json_object_set_new(out, "context", context ? json_string(context) : json_null());
    json_object_set_new(out, "origin_attributes", json_null());
    json_t *key = chrome ? json_object_get(c, "partitionKey") : partition;
    json_object_set(out, "partition", key ? key : json_null());
    copy_field(out, "partition_key_opaque", c, "partitionKeyOpaque");
    json_object_set_new(out, "applicability", json_string("unknown"));
    return out;
}

static json_t *source_for(instance *i)
{
    bool chrome = !strcmp(protocol_string(i->meta, "browser"), "chrome");
    json_t *s = json_pack("{s:s,s:s,s:s,s:b,s:b,s:s,s:s,s:s}", "backend", "live", "browser",
                          protocol_string(i->meta, "browser"), "protocol",
                          chrome ? "CDP" : "WebDriver BiDi", "live", 1, "stale", 0, "instance",
                          protocol_string(i->meta, "instance"), "websocket_transport", "libcurl-ws",
                          "validation", "not_performed");
    json_object_set_new(s, "curl_websocket_available", json_boolean(curl_has_websocket()));
    json_t *version = json_object_get(i->meta, chrome ? "runtime_version" : "capabilities");
    if (chrome) {
        json_t *public_version = json_object();
        const char *fields[] = {"protocolVersion", "product", "revision", "userAgent", "jsVersion"};
        for (size_t n = 0; n < sizeof(fields) / sizeof(*fields); n++)
            copy_field(public_version, fields[n], version, fields[n]);
        json_object_set_new(s, "runtime_version", public_version);
    } else {
        /* Do not disclose the bearer-like debugger URL or private profile path
         * merely to report a browser version/capability handshake. */
        json_t *public_version = json_object();
        static const char *const fields[] = {"browserName", "browserVersion", "platformName",
                                             "moz:geckodriverVersion"};
        for (size_t n = 0; n < sizeof(fields) / sizeof(fields[0]); ++n)
            copy_field(public_version, fields[n], version, fields[n]);
        json_object_set_new(s, "runtime_version", public_version);
    }
    json_object_set_new(s, "capabilities",
                        json_pack("{s:b,s:b,s:b,s:b}", "tabs", 1, "scoped_cookies", 1,
                                  "offline_profiles", 0, "server_validation", 0));
    json_object_set_new(s, "excluded_sources",
                        json_pack("[s,s,s]", "DOM", "web_storage", "authorization_headers"));
    json_object_set_new(
        s, "limitations",
        json_pack(
            "[s,s,s]", "Cookie candidates do not establish authenticated server state",
            "SameSite and partition applicability are not inferred from URL alone",
            "Loopback TCP is not per-user authenticated; shared hosts need network isolation"));
    return s;
}

static bool add_scope_string(json_t *array, const char *s, size_t length)
{
    size_t i;
    json_t *entry;
    json_array_foreach(array, i,
                       entry) if (json_string_length(entry) == length &&
                                  !memcmp(json_string_value(entry), s, length)) return true;
    return json_array_append_new(array, json_stringn(s, length)) == 0;
}

static int count_json_bytes(const char *data, size_t size, void *opaque)
{
    (void)data;
    size_t *used = opaque;
    if (size > BS_LIMIT - *used)
        return -1;
    *used += size;
    return 0;
}

/* BiDi filters compare stored fields exactly, not URL applicability. Enumerate
 * only domain/path pairs that can apply, so unrelated values never cross RPC.
 * https://w3c.github.io/webdriver-bidi/#command-storage-getCookies */
static json_t *firefox_scoped_cookies(wire *w, const char *context, const bs_url *url, bs_error *e)
{
    json_t *domains = json_array(), *paths = json_array(),
           *aggregate = json_pack("{s:[]}", "cookies");
    json_t *answer = NULL;
    size_t result_bytes = 0;
    unsigned char address[16];
    bool ip =
        inet_pton(AF_INET, url->host, address) == 1 || inet_pton(AF_INET6, url->host, address) == 1;
    if (!add_scope_string(domains, url->host, strlen(url->host)) ||
        !add_scope_string(paths, "/", 1) || !add_scope_string(paths, url->path, strlen(url->path)))
        goto memory;
    if (!ip) {
        const char *suffix = url->host;
        while (suffix && *suffix) {
            char *dotted = NULL;
            if (asprintf(&dotted, ".%s", suffix) < 0)
                goto memory;
            bool ok = add_scope_string(domains, dotted, strlen(dotted));
            free(dotted);
            if (!ok)
                goto memory;
            const char *dot = strchr(suffix, '.');
            suffix = dot ? dot + 1 : NULL;
        }
    }
    for (size_t i = 1; url->path[i]; i++)
        if (url->path[i] == '/') {
            if (!add_scope_string(paths, url->path, i) ||
                !add_scope_string(paths, url->path, i + 1))
                goto memory;
            if (json_array_size(paths) > 128)
                break;
        }
    if (json_array_size(domains) > 128 || json_array_size(paths) > 128 ||
        json_array_size(domains) * json_array_size(paths) > 256) {
        bs_fail(e, BS_USAGE,
                "URL requires too many exact BiDi scope filters; select a shorter URL path");
        goto done;
    }
    size_t di, pi;
    json_t *domain, *path;
    json_array_foreach(domains, di, domain) json_array_foreach(paths, pi, path)
    {
        json_t *r = call(w, "storage.getCookies",
                         json_pack("{s:{s:s,s:s},s:{s:O,s:O}}", "partition", "type", "context",
                                   "context", context, "filter", "domain", domain, "path", path),
                         NULL, e);
        if (!r)
            goto done;
        json_t *cookies = json_object_get(r, "cookies"),
               *partition = json_object_get(r, "partitionKey");
        if (!json_is_array(cookies) || !json_is_object(partition)) {
            json_decref(r);
            bs_fail(e, BS_PROTOCOL, "BiDi returned incomplete scoped storage data");
            goto done;
        }
        json_t *prior = json_object_get(aggregate, "partitionKey");
        if (prior && !json_equal(prior, partition)) {
            json_decref(r);
            bs_fail(e, BS_BUSY, "BiDi partition changed during scoped retrieval");
            goto done;
        }
        json_object_set(aggregate, "partitionKey", partition);
        size_t ci;
        json_t *cookie;
        json_array_foreach(cookies, ci, cookie)
        {
            if (strcmp(bs_str(cookie, "domain"), json_string_value(domain)) ||
                strcmp(bs_str(cookie, "path"), json_string_value(path))) {
                json_decref(r);
                bs_fail(e, BS_PROTOCOL, "BiDi endpoint did not enforce exact cookie scope filters");
                goto done;
            }
            if (json_array_size(json_object_get(aggregate, "cookies")) >= 65536 ||
                json_dump_callback(cookie, count_json_bytes, &result_bytes, JSON_COMPACT) != 0) {
                json_decref(r);
                bs_fail(e, BS_PROTOCOL, "Aggregated scoped cookie result exceeds limits");
                goto done;
            }
            if (json_array_append(json_object_get(aggregate, "cookies"), cookie)) {
                json_decref(r);
                goto memory;
            }
        }
        json_decref(r);
    }
    answer = aggregate;
    aggregate = NULL;
    goto done;
memory:
    bs_fail(e, BS_IO, "Cannot allocate BiDi scope filters");
done:
    json_decref(domains);
    json_decref(paths);
    json_decref(aggregate);
    return answer;
}

json_t *bs_live_cookies(const bs_options *o, const char *url, json_t **source, bs_error *e)
{
    if (source)
        *source = NULL;
    if (!url && !o->tab) {
        bs_fail(e, BS_USAGE, "Live cookies require --tab or --url");
        return NULL;
    }
    signals sig;
    signals_begin(&sig);
    instance i = {0};
    wire w = {.fd = -1};
    json_t *tabs = NULL, *out = NULL, *result = NULL, *selected = NULL;
    char *session = NULL;
    bs_url parsed = {0};
    if (!open_instance(&i, &w, o, e))
        goto done;
    bool chrome = !strcmp(protocol_string(i.meta, "browser"), "chrome");
    tabs = tabs_on(&i, &w, e);
    if (!tabs)
        goto done;
    size_t n;
    json_t *tab;
    json_array_foreach(tabs, n, tab)
    {
        const char *id = protocol_string(tab, "id"), *taburl = protocol_string(tab, "url"),
                   *context = protocol_string(tab, "context");
        if (o->tab && strcmp(o->tab, id))
            continue;
        if (o->context && (!context || strcmp(o->context, context)))
            continue;
        if (url && strcmp(url, taburl))
            continue;
        if (selected) {
            bs_fail(e, BS_USAGE, "Live URL matches multiple tabs; specify --tab");
            goto done;
        }
        selected = tab;
    }
    if (!selected) {
        bs_fail(e, BS_SOURCE, "No live tab matches the requested tab, URL and context");
        goto done;
    }
    const char *id = protocol_string(selected, "id"),
               *scope_url = url ? url : protocol_string(selected, "url");
    const char *context = protocol_string(selected, "context");
    if (!bs_url_parse(scope_url, &parsed, e))
        goto done;
    if (chrome) {
        json_t *attach = call(&w, "Target.attachToTarget",
                              json_pack("{s:s,s:b}", "targetId", id, "flatten", 1), NULL, e);
        if (!attach)
            goto done;
        const char *sid = protocol_string(attach, "sessionId");
        session = sid ? strdup(sid) : NULL;
        json_decref(attach);
        if (!session) {
            bs_fail(e, BS_PROTOCOL, "CDP returned no target session");
            goto done;
        }
        result =
            call(&w, "Network.getCookies", json_pack("{s:[s]}", "urls", scope_url), session, e);
    } else {
        result = firefox_scoped_cookies(&w, id, &parsed, e);
    }
    if (!result)
        goto done;
    json_t *cookies = json_object_get(result, "cookies");
    if (!json_is_array(cookies)) {
        bs_fail(e, BS_PROTOCOL, "Browser returned no cookies array");
        goto done;
    }
    out = json_array();
    json_t *c;
    json_array_foreach(cookies, n, c)
    {
        if (!protocol_string(c, "name") || !protocol_string(c, "domain") ||
            !protocol_string(c, "path")) {
            bs_fail(e, BS_PROTOCOL, "Browser returned an incomplete cookie");
            json_decref(out);
            out = NULL;
            goto done;
        }
        json_t *cookie =
            normalize_cookie(c, chrome, context, json_object_get(result, "partitionKey"));
        if (bs_cookie_matches_parts(cookie, o, &parsed))
            json_array_append(out, cookie);
        json_decref(cookie);
    }
    /* Revalidate scope after retrieval: navigation must not silently change a tab. */
    json_t *after = tabs_on(&i, &w, e);
    bool stable = false;
    if (after) {
        json_array_foreach(after, n, tab)
        {
            const char *ctx = protocol_string(tab, "context");
            if (!strcmp(protocol_string(tab, "id"), id) &&
                !strcmp(protocol_string(tab, "url"), scope_url) &&
                ((!ctx && !context) || (ctx && context && !strcmp(ctx, context))))
                stable = true;
        }
    }
    json_decref(after);
    if (!stable) {
        if (!e->code)
            bs_fail(e, BS_BUSY, "Live tab scope changed during cookie retrieval");
        json_decref(out);
        out = NULL;
        goto done;
    }
    if (source) {
        *source = source_for(&i);
        json_object_set_new(*source, "context", context ? json_string(context) : json_null());
        json_object_set_new(*source, "tab", json_string(id));
        json_object_set_new(*source, "url", json_string(scope_url));
    }
done:
    bs_url_free(&parsed);
    free(session);
    json_decref(result);
    json_decref(tabs);
    wire_close(&w);
    instance_free(&i);
    signals_end(&sig);
    return out;
}

json_t *bs_live_doctor(const bs_options *o, bs_error *e)
{
    if (!o->instance) {
        const curl_version_info_data *cv = curl_version_info(CURLVERSION_NOW);
        return json_pack(
            "{s:s,s:s,s:s,s:b,s:b,s:s,s:s}", "backend", "live", "status", "instance_required",
            "libcurl", cv ? cv->version : "unknown", "managed_only", 1, "curl_websocket_available",
            curl_has_websocket(), "websocket_transport", "libcurl-ws", "note",
            "Pass --instance from browser launch; existing profiles are never attached");
    }
    signals sig;
    signals_begin(&sig);
    instance i = {0};
    wire w = {.fd = -1};
    json_t *out = NULL;
    if (open_instance(&i, &w, o, e)) {
        json_t *tabs = tabs_on(&i, &w, e);
        if (tabs) {
            out = source_for(&i);
            json_object_set_new(out, "status", json_string("connected"));
            json_object_set_new(out, "tab_count", json_integer((json_int_t)json_array_size(tabs)));
            json_decref(tabs);
        }
        wire_close(&w);
        instance_free(&i);
    }
    signals_end(&sig);
    return out;
}

static unsigned free_port(bs_error *e)
{
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        goto fail;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = 0};
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a))) {
        close(fd);
        goto fail;
    }
    socklen_t len = sizeof(a);
    if (getsockname(fd, (struct sockaddr *)&a, &len)) {
        close(fd);
        goto fail;
    }
    close(fd);
    return ntohs(a.sin_port);
fail:
    bs_fail(e, BS_IO, "Cannot reserve a loopback driver port");
    return 0;
}

static pid_t process_parent(pid_t pid)
{
    char path[64], buf[4096];
    snprintf(path, sizeof(path), "/proc/%ld/stat", (long)pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';
    char *p = strrchr(buf, ')');
    long parent = 0;
    if (!p || sscanf(p + 1, " %*c %ld", &parent) != 1 || parent <= 0 || parent > INT_MAX)
        return 0;
    return (pid_t)parent;
}

static void reap_owned_descendants(void)
{
    /* Subreaping includes crash handlers that deliberately leave the original
     * process group. They are signalled only after becoming our direct child. */
    char path[96];
    snprintf(path, sizeof(path), "/proc/self/task/%ld/children", (long)getpid());
    double until = bs_now() + 3;
    while (bs_now() < until) {
        int status;
        pid_t r;
        do {
            r = waitpid(-1, &status, WNOHANG);
        } while (r > 0 || (r < 0 && errno == EINTR));
        if (r < 0 && errno == ECHILD)
            return;
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            char children[16384];
            ssize_t n = read(fd, children, sizeof(children) - 1);
            close(fd);
            if (n > 0) {
                children[n] = '\0';
                char *save = NULL;
                for (char *p = strtok_r(children, " \n", &save); p;
                     p = strtok_r(NULL, " \n", &save)) {
                    long pid = strtol(p, NULL, 10);
                    if (pid <= 1 || pid > INT_MAX)
                        continue;
                    int target = (int)syscall(SYS_pidfd_open, (pid_t)pid, 0);
                    if (target < 0)
                        continue;
                    if (process_parent((pid_t)pid) == getpid())
                        syscall(SYS_pidfd_send_signal, target, SIGKILL, NULL, 0);
                    close(target);
                }
            }
        }
        struct timespec t = {.tv_nsec = 20000000};
        nanosleep(&t, NULL);
    }
}

static void guardian(const char *dir, char *const argv[], int ready)
{
    guardian_stop = 0;
    struct sigaction sa = {0};
    sa.sa_handler = guardian_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);
    if (setsid() < 0)
        _exit(1);
    if (prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) < 0) {
        close(ready);
        remove_instance(dir);
        _exit(1);
    }
    int nullfd = open("/dev/null", O_RDWR);
    if (nullfd >= 0) {
        dup2(nullfd, STDIN_FILENO);
        dup2(nullfd, STDOUT_FILENO);
        dup2(nullfd, STDERR_FILENO);
        if (nullfd > 2)
            close(nullfd);
    }
    pid_t child = fork();
    if (child == 0) {
        close(ready);
        signal(SIGTERM, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
        signal(SIGPIPE, SIG_DFL);
        umask(0077);
        execvp(argv[0], argv);
        _exit(127);
    }
    if (child < 0) {
        close(ready);
        remove_instance(dir);
        _exit(1);
    }
    unsigned long long start = 0;
    for (int retry = 0; retry < 100 && !start; ++retry) {
        start = process_start(child, NULL);
        if (!start) {
            struct timespec t = {.tv_nsec = 1000000};
            nanosleep(&t, NULL);
        }
    }
    struct {
        pid_t pid;
        unsigned long long start;
    } info = {child, start};
    ssize_t wrote = write(ready, &info, sizeof(info));
    close(ready);
    if (wrote != (ssize_t)sizeof(info))
        guardian_stop = 1;
    int status = 0;
    pid_t browser_pid = 0;
    unsigned long long browser_start = 0;
    char *manifest = NULL;
    if (asprintf(&manifest, "%s.json", dir) < 0)
        manifest = NULL;
    while (!guardian_stop) {
        pid_t r = waitpid(child, &status, WNOHANG);
        if (r == child || (r < 0 && errno == ECHILD))
            break;
        /* geckodriver stays alive when the browser UI exits. Track the actual
         * Firefox process as well, once the public handshake supplied its PID. */
        if (!browser_pid && manifest) {
            bs_error ignored = {0};
            json_t *m = bs_read_json(manifest, &ignored);
            if (m) {
                json_int_t pid = json_integer_value(json_object_get(m, "browser_pid"));
                const char *recorded_start = protocol_string(m, "browser_start");
                if (pid > 1 && pid <= INT_MAX && recorded_start) {
                    browser_pid = (pid_t)pid;
                    browser_start = strtoull(recorded_start, NULL, 10);
                }
                json_decref(m);
            }
        }
        if (browser_pid && process_start(browser_pid, NULL) != browser_start)
            break;
        struct timespec t = {.tv_nsec = 100000000};
        nanosleep(&t, NULL);
    }
    free(manifest);
    /* This process created and still leads this group; never use name-based kill. */
    kill(-getpgrp(), SIGTERM);
    double until = bs_now() + 3;
    while (bs_now() < until) {
        pid_t r = waitpid(child, &status, WNOHANG);
        if (r == child || (r < 0 && errno == ECHILD))
            break;
        struct timespec t = {.tv_nsec = 50000000};
        nanosleep(&t, NULL);
    }
    reap_owned_descendants();
    remove_instance(dir);
    _exit(0);
}

static bool manifest_write(instance *i, bs_error *e)
{
    char *data = json_dumps(i->meta, JSON_COMPACT);
    if (!data) {
        bs_fail(e, BS_IO, "Cannot encode managed manifest");
        return false;
    }
    char *internal = join(i->dir, "state.json");
    bool ok = internal && bs_write_new(internal, data, strlen(data), e);
    /* Publish a second link only while the internal state still exists.
     * The supervisor removes the public link last, preventing exit/publication
     * races from leaving an orphan root manifest behind. */
    if (ok && link(internal, i->manifest)) {
        bs_fail(e, BS_IO, "Cannot publish managed instance manifest");
        ok = false;
    }
    free(internal);
    free(data);
    return ok;
}

static char *chrome_endpoint(const char *profile)
{
    char *path = join(profile, "DevToolsActivePort");
    if (!path)
        return NULL;
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    free(path);
    if (fd < 0)
        return NULL;
    char data[4096];
    ssize_t n = read(fd, data, sizeof(data) - 1);
    close(fd);
    if (n <= 0)
        return NULL;
    data[n] = '\0';
    char *end;
    unsigned long port = strtoul(data, &end, 10);
    if (port == 0 || port > 65535 || *end != '\n')
        return NULL;
    char *route = end + 1;
    end = strchr(route, '\n');
    if (end)
        *end = '\0';
    if (strncmp(route, "/devtools/browser/", 18))
        return NULL;
    char *url = NULL;
    if (asprintf(&url, "ws://127.0.0.1:%lu%s", port, route) < 0)
        return NULL;
    unsigned checked;
    const char *p;
    if (!loopback_url(url, true, &checked, &p)) {
        free(url);
        return NULL;
    }
    return url;
}

static bool sleep_start(double deadline)
{
    if (cancelled || bs_now() >= deadline)
        return false;
    struct timespec t = {.tv_nsec = 50000000};
    nanosleep(&t, NULL);
    return !cancelled;
}

static bool google_chrome_binary(const char *binary, double deadline, bs_error *e)
{
    int p[2];
    if (pipe2(p, O_CLOEXEC | O_NONBLOCK)) {
        bs_fail(e, BS_IO, "Cannot verify Google Chrome binary");
        return false;
    }
    pid_t child = fork();
    if (!child) {
        close(p[0]);
        int flags = fcntl(p[1], F_GETFL);
        if (flags >= 0)
            fcntl(p[1], F_SETFL, flags & ~O_NONBLOCK);
        dup2(p[1], STDOUT_FILENO);
        int nullfd = open("/dev/null", O_RDWR);
        if (nullfd >= 0) {
            dup2(nullfd, STDIN_FILENO);
            dup2(nullfd, STDERR_FILENO);
        }
        close(p[1]);
        execlp(binary, binary, "--version", (char *)NULL);
        _exit(127);
    }
    close(p[1]);
    if (child < 0) {
        close(p[0]);
        bs_fail(e, BS_IO, "Cannot inspect browser executable");
        return false;
    }
    char version[4096];
    size_t used = 0;
    int status = 0;
    bool exited = false;
    while (!cancelled && bs_now() < deadline) {
        ssize_t n = read(p[0], version + used, sizeof(version) - 1 - used);
        if (n > 0)
            used += (size_t)n;
        pid_t r = waitpid(child, &status, WNOHANG);
        if (r == child) {
            exited = true;
            break;
        }
        if (used == sizeof(version) - 1)
            break;
        struct timespec t = {.tv_nsec = 10000000};
        nanosleep(&t, NULL);
    }
    if (!exited) {
        kill(child, SIGKILL);
        while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
        }
    }
    /* Read any final buffered output after the direct child has exited. */
    if (used < sizeof(version) - 1) {
        ssize_t n = read(p[0], version + used, sizeof(version) - 1 - used);
        if (n > 0)
            used += (size_t)n;
    }
    close(p[0]);
    version[used] = '\0';
    if (!exited || !WIFEXITED(status) || WEXITSTATUS(status) ||
        strncmp(version, "Google Chrome ", 14)) {
        bs_fail(e, cancelled ? BS_BUSY : BS_UNSUPPORTED,
                "Expected an actual Google Chrome executable (--version); set --binary or "
                "BSESS_CHROME_BINARY, not Chromium");
        return false;
    }
    return true;
}

static char *executable_path(const char *binary)
{
    if (strchr(binary, '/')) {
        char *absolute = realpath(binary, NULL);
        if (absolute && access(absolute, X_OK) == 0)
            return absolute;
        free(absolute);
        return NULL;
    }
    const char *path = getenv("PATH");
    char *paths = strdup(path ? path : "/run/current-system/sw/bin:/usr/bin:/bin");
    if (!paths)
        return NULL;
    char *save = NULL, *found = NULL;
    for (char *dir = strtok_r(paths, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
        char *candidate = join(dir, binary);
        if (candidate && access(candidate, X_OK) == 0) {
            struct stat st;
            if (!stat(candidate, &st) && S_ISREG(st.st_mode))
                found = realpath(candidate, NULL);
        }
        free(candidate);
        if (found)
            break;
    }
    free(paths);
    return found;
}

json_t *bs_browser_launch(const bs_options *o, bs_error *e)
{
    if (!o->browser || (strcmp(o->browser, "chrome") && strcmp(o->browser, "firefox"))) {
        bs_fail(e, BS_USAGE, "browser launch requires chrome or firefox");
        return NULL;
    }
    if (o->profile || o->instance) {
        bs_fail(e, BS_USAGE,
                "Launch creates a new temporary managed profile; --profile/--instance are not "
                "accepted");
        return NULL;
    }
    bool chrome = !strcmp(o->browser, "chrome");
    const char *kde_version = getenv("KDE_SESSION_VERSION");
    if (chrome && o->key_store && !strcmp(o->key_store, "kwallet") &&
        (!kde_version || (strcmp(kde_version, "5") && strcmp(kde_version, "6")))) {
        bs_fail(e, BS_USAGE, "Chrome KWallet launch requires explicit KDE_SESSION_VERSION=5 or 6");
        return NULL;
    }
    if (!curl_has_websocket()) {
        bs_fail(e, BS_UNSUPPORTED,
                "libcurl lacks WebSocket support; use nix develop with curl.override { "
                "websocketSupport = true; }");
        return NULL;
    }
    const char *binary = o->binary;
    if (!binary || !*binary)
        binary = getenv(chrome ? "BSESS_CHROME_BINARY" : "BSESS_FIREFOX_BINARY");
    if (!binary || !*binary)
        binary = chrome ? "google-chrome-stable" : "firefox";
    if (o->url) {
        bs_url parsed = {0};
        if (strcmp(o->url, "about:blank") && !bs_url_parse(o->url, &parsed, e))
            return NULL;
        bs_url_free(&parsed);
    }
    signals sig;
    signals_begin(&sig);
    instance i = {0};
    char *profile = NULL, *arg_profile = NULL, *endpoint = NULL, *driver_base = NULL,
         *session_id = NULL;
    char *firefox_binary = NULL;
    pid_t owner = -1;
    json_t *answer = NULL;
    double deadline = deadline_for(o);
    double probe_until = bs_now() + 5;
    if (probe_until > deadline)
        probe_until = deadline;
    if (chrome && !google_chrome_binary(binary, probe_until, e))
        goto done;
    if (!chrome) {
        firefox_binary = executable_path(binary);
        if (!firefox_binary) {
            bs_fail(
                e, BS_SOURCE,
                "Cannot resolve executable Firefox binary; set --binary or BSESS_FIREFOX_BINARY");
            goto done;
        }
        binary = firefox_binary;
    }
    i.root = bs_runtime_root(e);
    if (!i.root)
        goto done;
    unsigned char random[16];
    char id[33];
    if (!random_bytes(random, sizeof(random))) {
        bs_fail(e, BS_IO, "Cannot generate managed instance ID");
        goto done;
    }
    for (size_t n = 0; n < 16; ++n)
        snprintf(id + n * 2, 3, "%02x", random[n]);
    i.dir = join(i.root, id);
    if (i.dir && asprintf(&i.manifest, "%s.json", i.dir) < 0)
        i.manifest = NULL;
    if (!i.manifest || mkdir(i.dir, 0700)) {
        bs_fail(e, BS_IO, "Cannot create private managed instance directory");
        goto done;
    }
    profile = join(i.dir, "profile");
    if (!profile || mkdir(profile, 0700)) {
        bs_fail(e, BS_IO, "Cannot create private managed profile");
        goto done;
    }
    char portstr[16];
    unsigned port = chrome ? 0 : free_port(e);
    if (!chrome && !port)
        goto done;
    snprintf(portstr, sizeof(portstr), "%u", port);
    if (asprintf(&arg_profile, "--user-data-dir=%s", profile) < 0)
        goto done;
    const char *driver = getenv("BSESS_GECKODRIVER_BINARY");
    if (!driver || !*driver)
        driver = "geckodriver";
    char *chrome_args[20];
    size_t argc = 0;
    chrome_args[argc++] = (char *)binary;
    chrome_args[argc++] = arg_profile;
    chrome_args[argc++] = "--remote-debugging-address=127.0.0.1";
    chrome_args[argc++] = "--remote-debugging-port=0";
    chrome_args[argc++] = "--no-first-run";
    chrome_args[argc++] = "--no-default-browser-check";
    if (o->key_store && !strcmp(o->key_store, "secret-service"))
        chrome_args[argc++] = "--password-store=gnome-libsecret";
    else if (o->key_store && !strcmp(o->key_store, "kwallet")) {
        chrome_args[argc++] =
            !strcmp(kde_version, "5") ? "--password-store=kwallet5" : "--password-store=kwallet6";
    }
    if (o->headless)
        chrome_args[argc++] = "--headless=new";
    chrome_args[argc++] = (char *)(o->url ? o->url : "about:blank");
    chrome_args[argc] = NULL;
    char *driver_args[] = {(char *)driver,     "--host", "127.0.0.1", "--port", portstr,
                           "--websocket-port", "0",      "--log",     "fatal",  NULL};
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC)) {
        bs_fail(e, BS_IO, "Cannot create launcher handshake pipe");
        goto done;
    }
    owner = fork();
    if (owner == 0) {
        close(pipefd[0]);
        guardian(i.dir, chrome ? chrome_args : driver_args, pipefd[1]);
    }
    close(pipefd[1]);
    if (owner < 0) {
        close(pipefd[0]);
        bs_fail(e, BS_IO, "Cannot start managed lifecycle supervisor");
        goto done;
    }
    struct {
        pid_t pid;
        unsigned long long start;
    } info = {0};
    size_t received = 0;
    while (received < sizeof(info) && wait_fd(pipefd[0], POLLIN, deadline, e)) {
        ssize_t n = read(pipefd[0], (char *)&info + received, sizeof(info) - received);
        if (n <= 0)
            break;
        received += (size_t)n;
    }
    close(pipefd[0]);
    if (received != sizeof(info) || !info.start) {
        if (!e->code)
            bs_fail(e, BS_IO, "Browser launcher failed before startup");
        goto done;
    }
    char process[32], owner_start[32];
    snprintf(process, sizeof(process), "%llu", info.start);
    snprintf(owner_start, sizeof(owner_start), "%llu", process_start(owner, NULL));
    i.meta = json_pack("{s:s,s:s,s:i,s:i,s:s,s:i,s:s,s:b,s:i,s:s}", "instance", id, "browser",
                       o->browser, "pid", (int)info.pid, "owner_pid", (int)owner, "owner_start",
                       owner_start, "pgid", (int)owner, "process_start", process, "temporary", 1,
                       "uid", (int)getuid(), "profile", "private-temporary");
    if (!i.meta) {
        bs_fail(e, BS_IO, "Cannot allocate managed manifest");
        goto done;
    }
    json_object_set_new(i.meta, "id", json_string(id));
    if (chrome) {
        while (!endpoint && !cancelled && bs_now() < deadline) {
            if (!owned_process(i.meta, "pid", "process_start", false))
                break;
            endpoint = chrome_endpoint(profile);
            if (!endpoint)
                sleep_start(deadline);
        }
        if (!endpoint) {
            bs_fail(e, cancelled ? BS_BUSY : BS_SOURCE,
                    "Chrome did not publish its private debugging endpoint; verify Google Chrome, "
                    "display/headless and sandbox support");
            goto done;
        }
        wire w = {.fd = -1};
        if (!wire_open(&w, endpoint, deadline, e))
            goto done;
        json_t *version = call(&w, "Browser.getVersion", json_object(), NULL, e);
        wire_close(&w);
        if (!version)
            goto done;
        const char *product = protocol_string(version, "product"),
                   *agent = protocol_string(version, "userAgent");
        if (!product || strncmp(product, "Chrome/", 7) || (agent && strstr(agent, "Chromium"))) {
            json_decref(version);
            bs_fail(e, BS_UNSUPPORTED,
                    "The configured browser is not Google Chrome; Chromium substitution is not "
                    "supported");
            goto done;
        }
        json_object_set_new(i.meta, "runtime_version", version);
    } else {
        if (asprintf(&driver_base, "http://127.0.0.1:%u", port) < 0)
            goto done;
        char *status_url = join(driver_base, "status");
        bool ready = false;
        while (!cancelled && bs_now() < deadline) {
            if (!owned_process(i.meta, "pid", "process_start", false))
                break;
            bs_error probe = {0};
            json_t *status = http_json(status_url, "GET", NULL, deadline, &probe);
            if (status) {
                ready = true;
                json_decref(status);
                break;
            }
            sleep_start(deadline);
        }
        free(status_url);
        if (!ready) {
            bs_fail(e, cancelled ? BS_BUSY : BS_SOURCE,
                    "geckodriver did not become ready; install geckodriver or set "
                    "BSESS_GECKODRIVER_BINARY");
            goto done;
        }
        json_t *args = json_pack("[s,s]", "-profile", profile);
        if (o->headless)
            json_array_append_new(args, json_string("-headless"));
        json_t *opts = json_pack("{s:s,s:o,s:{s:s,s:i,s:b}}", "binary", binary, "args", args,
                                 "prefs", "browser.startup.homepage", "about:blank",
                                 "browser.startup.page", 0, "browser.shell.checkDefaultBrowser", 0);
        json_t *request =
            json_pack("{s:{s:{s:s,s:b,s:o}}}", "capabilities", "alwaysMatch", "browserName",
                      "firefox", "webSocketUrl", 1, "moz:firefoxOptions", opts);
        char *session_url = join(driver_base, "session");
        json_t *response = http_json(session_url, "POST", request, deadline, e);
        free(session_url);
        json_decref(request);
        if (!response)
            goto done;
        json_t *value = json_object_get(response, "value"),
               *caps = json_object_get(value, "capabilities");
        const char *sid = protocol_string(value, "sessionId"),
                   *ws = protocol_string(caps, "webSocketUrl");
        session_id = sid ? strdup(sid) : NULL;
        /* geckodriver may spell the same loopback address as localhost. Normalize only that host.
         */
        if (ws && !strncmp(ws, "ws://localhost:", 15)) {
            if (asprintf(&endpoint, "ws://127.0.0.1:%s", ws + 15) < 0)
                endpoint = NULL;
        } else
            endpoint = ws ? strdup(ws) : NULL;
        json_object_set(i.meta, "capabilities", caps ? caps : json_null());
        json_int_t browser_pid = json_integer_value(json_object_get(caps, "moz:processID"));
        if (browser_pid > 1 && browser_pid <= INT_MAX) {
            unsigned long long start = process_start((pid_t)browser_pid, NULL);
            if (start) {
                char value_start[32];
                snprintf(value_start, sizeof(value_start), "%llu", start);
                json_object_set_new(i.meta, "browser_pid", json_integer(browser_pid));
                json_object_set_new(i.meta, "browser_start", json_string(value_start));
            }
        }
        json_decref(response);
        if (!json_object_get(i.meta, "browser_start")) {
            bs_fail(e, BS_UNSUPPORTED,
                    "Firefox/geckodriver did not provide a live moz:processID for managed "
                    "lifecycle verification");
            goto done;
        }
        if (!session_id || !endpoint) {
            bs_fail(e, BS_UNSUPPORTED,
                    "Firefox/geckodriver did not provide a public BiDi webSocketUrl");
            goto done;
        }
        json_object_set_new(i.meta, "webdriver_session", json_string(session_id));
        json_object_set_new(i.meta, "webdriver_http", json_string(driver_base));
        wire w = {.fd = -1};
        if (!wire_open(&w, endpoint, deadline, e))
            goto done;
        json_t *tree =
            call(&w, "browsingContext.getTree", json_pack("{s:i}", "maxDepth", 0), NULL, e);
        if (tree) {
            json_t *contexts = json_object_get(tree, "contexts"),
                   *first = json_array_get(contexts, 0);
            const char *context = protocol_string(first, "context");
            if (!context) {
                bs_fail(e, BS_PROTOCOL, "Firefox created no browsing context");
                json_decref(tree);
                tree = NULL;
            } else {
                json_t *nav = call(&w, "browsingContext.navigate",
                                   json_pack("{s:s,s:s,s:s}", "context", context, "url",
                                             o->url ? o->url : "about:blank", "wait", "complete"),
                                   NULL, e);
                if (!nav) {
                    json_decref(tree);
                    tree = NULL;
                }
                json_decref(nav);
            }
        }
        wire_close(&w);
        if (!tree)
            goto done;
        json_decref(tree);
    }
    json_object_set_new(i.meta, "websocket", json_string(endpoint));
    if (!owned_process(i.meta, "owner_pid", "owner_start", true) ||
        !owned_process(i.meta, "pid", "process_start", false)) {
        bs_fail(e, BS_SOURCE, "Managed browser exited during launch");
        goto done;
    }
    if (!manifest_write(&i, e))
        goto done;
    answer = json_pack(
        "{s:s,s:s,s:i,s:b,s:s,s:s}", "instance", id, "browser", o->browser, "pid", (int)info.pid,
        "temporary", 1, "status", "launched", "note",
        "Private temporary profile is removed on exit; browser UI may make network requests");
    if (answer)
        json_object_set_new(answer, "id", json_string(id));
done:
    if (!answer) {
        if (!e->code)
            bs_fail(e, BS_IO, "Cannot initialize managed instance");
        if (owner > 1) {
            /* owner is our unreaped direct child, so PID reuse cannot redirect this signal. */
            kill(owner, SIGTERM);
            int status;
            while (waitpid(owner, &status, 0) < 0 && errno == EINTR) {
            }
        }
        if (i.dir)
            remove_instance(i.dir);
    }
    free(profile);
    free(arg_profile);
    free(endpoint);
    free(driver_base);
    free(session_id);
    free(firefox_binary);
    instance_free(&i);
    signals_end(&sig);
    return answer;
}

json_t *bs_browser_stop(const bs_options *o, bs_error *e)
{
    instance i = {0};
    if (!instance_load(o, &i, e))
        return NULL;
    pid_t owner = (pid_t)json_integer_value(json_object_get(i.meta, "owner_pid"));
    /* Recheck immediately before signalling; the supervisor is the ownership anchor. */
    if (!owned_process(i.meta, "owner_pid", "owner_start", true) ||
        !owned_process(i.meta, "pid", "process_start", false)) {
        bs_fail(e, BS_SOURCE, "Owned process identity changed; refusing to stop");
        instance_free(&i);
        return NULL;
    }
    int pidfd = (int)syscall(SYS_pidfd_open, owner, 0);
    if (pidfd < 0 || !owned_process(i.meta, "owner_pid", "owner_start", true)) {
        if (pidfd >= 0)
            close(pidfd);
        bs_fail(e, BS_UNSUPPORTED,
                "Cannot acquire a verified Linux pidfd; refusing unsafe process signalling");
        instance_free(&i);
        return NULL;
    }
    int sent = (int)syscall(SYS_pidfd_send_signal, pidfd, SIGTERM, NULL, 0);
    close(pidfd);
    if (sent) {
        bs_fail(e, BS_IO, "Cannot signal owned lifecycle supervisor");
        instance_free(&i);
        return NULL;
    }
    double until = deadline_for(o);
    while (bs_now() < until) {
        struct stat st;
        if (lstat(i.dir, &st) < 0 && errno == ENOENT && lstat(i.manifest, &st) < 0 &&
            errno == ENOENT) {
            json_t *out = json_pack("{s:s,s:s,s:b}", "instance", o->instance, "status", "stopped",
                                    "temporary_data_removed", 1);
            instance_free(&i);
            return out;
        }
        struct timespec t = {.tv_nsec = 50000000};
        nanosleep(&t, NULL);
    }
    bs_fail(e, BS_BUSY, "Owned supervisor was signalled but private cleanup has not completed");
    instance_free(&i);
    return NULL;
}
