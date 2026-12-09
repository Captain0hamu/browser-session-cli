#ifndef BSESS_H
#define BSESS_H

#include <jansson.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define BSESS_VERSION "0.1.0"
#define BS_LIMIT (64u * 1024u * 1024u)
enum {
    BS_USAGE = 2,
    BS_SOURCE = 3,
    BS_UNSUPPORTED = 4,
    BS_PERMISSION = 5,
    BS_BUSY = 6,
    BS_IO = 7,
    BS_PROTOCOL = 8
};

typedef struct {
    int code;
    char message[512];
} bs_error;
typedef struct {
    const char *browser, *profile, *tab, *url, *context, *top_level_site;
    const char *instance, *backend, *format, *output, *binary, *patterns;
    bool fetch, all, cookies, session, redact, headless, temporary;
    long timeout_ms;
} bs_options;
typedef struct {
    char *scheme, *host, *path;
} bs_url;
typedef struct {
    const char *name;
    int short_name;
    bool argument;
    const char *choices;
    const char *help;
} bs_optdef;

void bs_fail(bs_error *e, int code, const char *fmt, ...);
double bs_now(void);
bool bs_url_parse(const char *url, bs_url *parts, bs_error *e);
void bs_url_free(bs_url *parts);
bool bs_cookie_matches(json_t *cookie, const bs_options *o, const char *url);
bool bs_cookie_matches_parts(json_t *cookie, const bs_options *o, const bs_url *url);
json_t *bs_read_json(const char *path, bs_error *e);
bool bs_write_new(const char *path, const char *data, size_t size, bs_error *e);
char *bs_runtime_root(bs_error *e);
const char *bs_str(const json_t *o, const char *key);

/* All returned JSON and strings belong to the caller. Error returns are NULL.
 * Cookie keys: name,value,domain,host_only,path,expires,secure,http_only,
 * same_site,session_only,context,origin_attributes,partition,applicability.
 * Unavailable fields must be JSON null, not guessed false/empty values.
 * Tabs: id,url,title,context,generation; live IDs are protocol target/context IDs.
 */
json_t *bs_ff_profiles(bs_error *e);
char *bs_ff_profile(const char *selection, bs_error *e);
json_t *bs_ff_tabs(const char *profile, bs_error *e);
json_t *bs_ff_cookies(const char *profile, const bs_options *o, const char *url, json_t **source,
                      bs_error *e);
json_t *bs_ff_doctor(const char *profile, bs_error *e);
json_t *bs_chrome_offline_doctor(const char *profile, bs_error *e);

json_t *bs_live_tabs(const bs_options *o, bs_error *e);
json_t *bs_live_cookies(const bs_options *o, const char *url, json_t **source, bs_error *e);
json_t *bs_live_doctor(const bs_options *o, bs_error *e);
json_t *bs_browser_launch(const bs_options *o, bs_error *e);
json_t *bs_browser_stop(const bs_options *o, bs_error *e);

const bs_optdef *bs_option_registry(size_t *count);
int bs_completion(const char *shell, FILE *out, bs_error *e);
int bs_complete_words(int argc, char **argv, FILE *out, bs_error *e);
json_t *bs_session_bundles(json_t *cookies, const bs_options *o, bs_error *e);

#endif
