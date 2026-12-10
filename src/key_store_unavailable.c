#include "bsess.h"
#include <stdlib.h>

static void unavailable(bs_error *e)
{
    bs_fail(e, BS_UNSUPPORTED,
            "Key storage is not implemented on experimental Darwin: "
            "macOS Keychain requires a native authorization adapter; no fallback key is used");
}

json_t *bs_key_store_probe(const bs_options *o, bs_error *e)
{
    (void)o;
    unavailable(e);
    return NULL;
}

bool bs_key_store_read(const bs_options *o, bs_secret *secret, json_t **diagnostic, bs_error *e)
{
    (void)o;
    if (secret) {
        secret->data = NULL;
        secret->size = 0;
    }
    if (diagnostic)
        *diagnostic = NULL;
    unavailable(e);
    return false;
}

void bs_secret_clear(bs_secret *secret)
{
    if (!secret)
        return;
    if (secret->data) {
        volatile unsigned char *data = secret->data;
        for (size_t i = 0; i < secret->size; i++)
            data[i] = 0;
        free(secret->data);
    }
    secret->data = NULL;
    secret->size = 0;
}
