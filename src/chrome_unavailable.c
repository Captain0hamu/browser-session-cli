#include "bsess.h"

static void unavailable(bs_error *e)
{
    bs_fail(e, BS_UNSUPPORTED,
            "Chrome offline is not implemented on experimental Darwin: "
            "macOS Keychain authorization and Chrome decryption require a native adapter; "
            "use Firefox offline");
}

json_t *bs_chrome_offline_doctor(const bs_options *o, bs_error *e)
{
    (void)o;
    unavailable(e);
    return NULL;
}

json_t *bs_chrome_profiles(bs_error *e)
{
    unavailable(e);
    return NULL;
}

char *bs_chrome_profile(const char *selection, bs_error *e)
{
    (void)selection;
    unavailable(e);
    return NULL;
}

json_t *bs_chrome_offline_cookies(const char *profile, const bs_options *o, const char *url,
                                  json_t **source, bs_error *e)
{
    (void)profile;
    (void)o;
    (void)url;
    if (source)
        *source = NULL;
    unavailable(e);
    return NULL;
}
