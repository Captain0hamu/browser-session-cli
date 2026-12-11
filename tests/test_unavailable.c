#include "bsess.h"
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* This harness links only the unavailable adapters: no network, DB or keyring library. */
void bs_fail(bs_error *e, int code, const char *fmt, ...)
{
    e->code = code;
    va_list args;
    va_start(args, fmt);
    vsnprintf(e->message, sizeof e->message, fmt, args);
    va_end(args);
}

static void rejected(const bs_error *e)
{
    assert(e->code == BS_UNSUPPORTED);
    assert(strstr(e->message, "Darwin"));
    assert(strstr(e->message, "not implemented"));
}

int main(void)
{
    bs_options o = {.browser = "chrome",
                    .profile = "/nonexistent/synthetic-profile",
                    .instance = "synthetic-instance",
                    .backend = "live"};
    bs_error e = {0};
    json_t *source = (json_t *)&o;
    assert(!bs_instance_browser(&o, &e));
    rejected(&e);
    assert(!bs_live_tabs(&o, &e));
    rejected(&e);
    assert(!bs_live_cookies(&o, "https://example.test/", &source, &e));
    assert(!source);
    rejected(&e);
    assert(!bs_live_doctor(&o, &e));
    rejected(&e);
    assert(!bs_browser_launch(&o, &e));
    rejected(&e);
    assert(!bs_browser_stop(&o, &e));
    rejected(&e);
    assert(!bs_chrome_offline_doctor(&o, &e));
    rejected(&e);
    assert(!bs_chrome_profiles(&e));
    rejected(&e);
    assert(!bs_chrome_profile(NULL, &e));
    rejected(&e);
    assert(!bs_chrome_profile(o.profile, &e));
    rejected(&e);
    source = (json_t *)&o;
    assert(!bs_chrome_offline_cookies(o.profile, &o, "https://example.test/", &source, &e));
    assert(!source);
    rejected(&e);
    assert(!bs_key_store_probe(&o, &e));
    rejected(&e);
    bs_secret secret = {0};
    source = (json_t *)&o;
    assert(!bs_key_store_read(&o, &secret, &source, &e));
    assert(!secret.data && !secret.size && !source);
    rejected(&e);
    secret.data = malloc(4);
    assert(secret.data);
    secret.size = 4;
    memset(secret.data, 0x7f, secret.size);
    bs_secret_clear(&secret);
    assert(!secret.data && !secret.size);
    bs_secret_clear(&secret);
    bs_secret_clear(NULL);
    return 0;
}
