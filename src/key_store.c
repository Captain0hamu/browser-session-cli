#include "bsess.h"
#include <gio/gio.h>
#include <limits.h>
#include <openssl/crypto.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/*
 * Google Chrome 158, revision 0cefb18236a23db1ebb6b2bc040fbbaf8cbe759e:
 * freedesktop_secret_key_provider.{h,cc}. Only the existing-item read path
 * is implemented here, not Chromium's creation, unlocking or fallback paths.
 * Search uses application=chrome, as the provider does; the creation schema
 * is chrome_libsecret_os_crypt_password_v2, but older entries need not have it.
 */
#define SECRET_SERVICE "org.freedesktop.secrets"
#define SECRET_ROOT "/org/freedesktop/secrets"
#define SECRET_API "org.freedesktop.Secret.Service"
#define COLLECTION_API "org.freedesktop.Secret.Collection"
#define ITEM_API "org.freedesktop.Secret.Item"
#define SESSION_API "org.freedesktop.Secret.Session"
#define PROPERTIES_API "org.freedesktop.DBus.Properties"
#define WALLET_API "org.kde.KWallet"
#define CHROME_APP "chrome"
#define KEY_CALLER BS_APP_NAME
#define CHROME_FOLDER "Chrome Keys"
#define CHROME_KEY "Chrome Safe Storage"

typedef struct {
    GDBusConnection *bus;
    GCancellable *cancel;
    GThread *timer;
    GMutex mutex;
    GCond cond;
    bool stopped;
    gint64 deadline;
    const char *provider, *status, *reason;
    const char *path;
    char *owner;
    bool authorization_verified;
    bs_error *error;
} key_context;

static bool key_fail(key_context *c, int code, const char *status, const char *reason)
{
    c->status = status;
    c->reason = reason;
    bs_fail(c->error, code, "Chrome key storage: %s", reason);
    return false;
}

static gpointer deadline_thread(gpointer data)
{
    key_context *c = data;
    g_mutex_lock(&c->mutex);
    while (!c->stopped) {
        if (!g_cond_wait_until(&c->cond, &c->mutex, c->deadline)) {
            g_mutex_unlock(&c->mutex);
            g_cancellable_cancel(c->cancel);
            return NULL;
        }
    }
    g_mutex_unlock(&c->mutex);
    return NULL;
}

static int remaining_ms(key_context *c)
{
    gint64 left = c->deadline - g_get_monotonic_time();
    if (left <= 0)
        return 0;
    gint64 ms = (left + 999) / 1000;
    return ms > INT_MAX ? INT_MAX : (int)ms;
}

/* Never include a GError message or an untrusted remote error name in output. */
static bool bus_failure(key_context *c, GError *error)
{
    char *remote = error ? g_dbus_error_get_remote_error(error) : NULL;
    bool timeout = !remaining_ms(c) ||
                   (error && (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED) ||
                              g_error_matches(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT) ||
                              g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_TIMEOUT) ||
                              g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_TIMED_OUT) ||
                              g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_NO_REPLY)));
    bool denied = error && (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED) ||
                            g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_ACCESS_DENIED) ||
                            g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_AUTH_FAILED));
    bool missing = error && (g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_SERVICE_UNKNOWN) ||
                             g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_NAME_HAS_NO_OWNER));
    bool disconnected =
        error && (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CLOSED) ||
                  g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_CONNECTED) ||
                  g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CONNECTION_REFUSED) ||
                  g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND) ||
                  g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_DISCONNECTED));
    bool locked = remote && !strcmp(remote, "org.freedesktop.Secret.Error.IsLocked");
    bool prompt = remote && (!strcmp(remote, "org.freedesktop.Secret.Error.PromptRequired") ||
                             !strcmp(remote, "org.freedesktop.Secret.Error.InteractionRequired"));
    bool item_missing = remote && (!strcmp(remote, "org.freedesktop.Secret.Error.NoSuchObject") ||
                                   !strcmp(remote, "org.freedesktop.DBus.Error.UnknownObject"));
    if (remote && (!strcmp(remote, "org.freedesktop.Secret.Error.PermissionDenied") ||
                   !strcmp(remote, "org.kde.KWallet.Error.AccessDenied") ||
                   !strcmp(remote, "org.freedesktop.Secret.Error.AccessDenied")))
        denied = true;
    g_free(remote);
    g_clear_error(&error);
    if (timeout)
        return key_fail(c, BS_BUSY, "timeout", "deadline-exceeded");
    if (locked)
        return key_fail(c, BS_PERMISSION, "locked", "manual-unlock-required");
    if (prompt)
        return key_fail(c, BS_PERMISSION, "permission-denied",
                        "interactive-authorization-required");
    if (denied)
        return key_fail(c, BS_PERMISSION, "permission-denied", "key-store-access-denied");
    if (missing || disconnected)
        return key_fail(c, BS_UNSUPPORTED, "unavailable", "session-bus-or-service-unavailable");
    if (item_missing)
        return key_fail(c, BS_SOURCE, "missing", "key-store-object-missing");
    return key_fail(c, BS_PROTOCOL, "protocol-error", "invalid-or-failed-key-store-reply");
}

static GVariant *key_call(key_context *c, const char *destination, const char *path,
                          const char *interface, const char *method, GVariant *parameters,
                          const GVariantType *reply_type)
{
    if (parameters)
        g_variant_ref_sink(parameters);
    int timeout = remaining_ms(c);
    GVariant *reply = NULL;
    if (!timeout) {
        key_fail(c, BS_BUSY, "timeout", "deadline-exceeded");
    } else {
        GError *error = NULL;
        reply = g_dbus_connection_call_sync(c->bus, destination, path, interface, method,
                                            parameters, reply_type, G_DBUS_CALL_FLAGS_NO_AUTO_START,
                                            timeout, c->cancel, &error);
        if (!reply)
            bus_failure(c, error);
    }
    if (parameters)
        g_variant_unref(parameters);
    return reply;
}

static GVariant *provider_call(key_context *c, const char *path, const char *interface,
                               const char *method, GVariant *parameters, const char *reply_type)
{
    return key_call(c, c->owner, path, interface, method, parameters, G_VARIANT_TYPE(reply_type));
}

/* GetNameOwner neither activates a service nor asks it to unlock anything. */
static bool find_owner(key_context *c, const char *service, char **owner)
{
    *owner = NULL;
    int timeout = remaining_ms(c);
    if (!timeout)
        return key_fail(c, BS_BUSY, "timeout", "deadline-exceeded");
    GError *error = NULL;
    GVariant *reply = g_dbus_connection_call_sync(
        c->bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "GetNameOwner", g_variant_new("(s)", service), G_VARIANT_TYPE("(s)"),
        G_DBUS_CALL_FLAGS_NO_AUTO_START, timeout, c->cancel, &error);
    if (!reply) {
        if (error && g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_NAME_HAS_NO_OWNER)) {
            g_error_free(error);
            return true;
        }
        return bus_failure(c, error);
    }
    const char *name;
    g_variant_get(reply, "(&s)", &name);
    bool valid = g_dbus_is_unique_name(name);
    if (valid)
        *owner = g_strdup(name);
    g_variant_unref(reply);
    if (!valid)
        return key_fail(c, BS_PROTOCOL, "protocol-error", "invalid-service-owner");
    return true;
}

static bool select_provider(key_context *c, const bs_options *o)
{
    const char *choice = o->key_store ? o->key_store : "auto";
    const char *kde = getenv("KDE_SESSION_VERSION");
    const char *services[] = {SECRET_SERVICE, "org.kde.kwalletd5", "org.kde.kwalletd6"};
    const char *paths[] = {SECRET_ROOT, "/modules/kwalletd5", "/modules/kwalletd6"};
    int selected = -1;
    bool automatic = !strcmp(choice, "auto");
    bool wallet = !strcmp(choice, "kwallet");
    if (!automatic && !wallet && strcmp(choice, "secret-service"))
        return key_fail(c, BS_USAGE, "invalid-option", "invalid-key-store-selection");

    /* An explicit provider does not query unrelated provider objects. */
    if (!automatic && !wallet)
        selected = 0;
    else if (kde && !strcmp(kde, "5"))
        selected = 1;
    else if (kde && !strcmp(kde, "6"))
        selected = 2;
    else if (automatic && kde && *kde)
        return key_fail(c, BS_UNSUPPORTED, "unavailable", "unsupported-kde-version-use-key-store");

    char *owners[3] = {NULL, NULL, NULL};
    bool ok = true;
    if (selected >= 0) {
        ok = find_owner(c, services[selected], &owners[selected]);
    } else {
        int count = 0;
        for (int i = wallet ? 1 : 0; i < 3 && ok; i++) {
            ok = find_owner(c, services[i], &owners[i]);
            if (owners[i]) {
                selected = i;
                count++;
            }
        }
        if (ok && count > 1)
            ok = key_fail(c, BS_UNSUPPORTED, "ambiguous", "multiple-services-use-key-store");
        /*
         * Without KDE selection, auto follows Chrome's Secret Service path.
         * A sole KWallet daemon is not evidence that Chrome used that daemon.
         */
        if (ok && automatic && selected > 0)
            ok = key_fail(c, BS_UNSUPPORTED, "unavailable",
                          "desktop-provider-unknown-use-key-store");
    }
    if (ok && (selected < 0 || !owners[selected]))
        ok = key_fail(c, BS_UNSUPPORTED, "unavailable", "selected-service-not-running");
    if (selected >= 0) {
        c->provider = selected == 0 ? "secret-service" : "kwallet";
        c->path = paths[selected];
    }
    if (ok) {
        c->owner = owners[selected];
        owners[selected] = NULL;
    }
    for (int i = 0; i < 3; i++)
        g_free(owners[i]);
    return ok;
}

static bool context_start(key_context *c, const bs_options *o)
{
    const char *address = getenv("DBUS_SESSION_BUS_ADDRESS");
    if (!address || !*address)
        return key_fail(c, BS_UNSUPPORTED, "unavailable", "session-bus-address-missing");
    /*
     * Do not use g_bus_get(), address discovery or autolaunch. Restrict the
     * supplied user-session address to local Unix sockets, including abstract
     * sockets; never send plain-session secrets over a remote transport.
     */
    if (!g_dbus_is_address(address))
        return key_fail(c, BS_UNSUPPORTED, "unavailable", "invalid-session-bus-address");
    for (const char *p = address; p && *p;) {
        if (strncmp(p, "unix:", 5))
            return key_fail(c, BS_UNSUPPORTED, "unavailable", "local-session-bus-required");
        p = strchr(p, ';');
        if (p)
            p++;
    }
    long timeout = o->timeout_ms > 0 ? o->timeout_ms : 10000;
    gint64 now = g_get_monotonic_time();
    c->deadline = timeout > (G_MAXINT64 - now) / 1000 ? G_MAXINT64 : now + timeout * 1000;
    c->cancel = g_cancellable_new();
    g_mutex_init(&c->mutex);
    g_cond_init(&c->cond);
    GError *error = NULL;
    c->timer = g_thread_try_new(BS_APP_NAME "-key-deadline", deadline_thread, c, &error);
    if (!c->timer) {
        g_clear_error(&error);
        return key_fail(c, BS_IO, "error", "cannot-start-deadline-timer");
    }
    c->bus =
        g_dbus_connection_new_for_address_sync(address,
                                               G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
                                                   G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
                                               NULL, c->cancel, &error);
    if (!c->bus)
        return bus_failure(c, error);
    g_dbus_connection_set_exit_on_close(c->bus, FALSE);
    return select_provider(c, o);
}

static void context_finish(key_context *c)
{
    if (c->timer) {
        g_mutex_lock(&c->mutex);
        c->stopped = true;
        g_cond_signal(&c->cond);
        g_mutex_unlock(&c->mutex);
        g_thread_join(c->timer);
    }
    if (c->cancel) {
        g_cond_clear(&c->cond);
        g_mutex_clear(&c->mutex);
        g_object_unref(c->cancel);
    }
    if (c->bus)
        g_object_unref(c->bus);
    g_free(c->owner);
}

static bool get_locked(key_context *c, const char *path, const char *interface, bool *locked)
{
    GVariant *reply = provider_call(c, path, PROPERTIES_API, "Get",
                                    g_variant_new("(ss)", interface, "Locked"), "(v)");
    if (!reply)
        return false;
    GVariant *boxed = g_variant_get_child_value(reply, 0);
    GVariant *value = g_variant_get_variant(boxed);
    bool valid = g_variant_is_of_type(value, G_VARIANT_TYPE_BOOLEAN);
    if (valid)
        *locked = g_variant_get_boolean(value);
    g_variant_unref(value);
    g_variant_unref(boxed);
    g_variant_unref(reply);
    if (!valid)
        return key_fail(c, BS_PROTOCOL, "protocol-error", "invalid-locked-property");
    return true;
}

/*
 * Cleanup stays inside the same deadline. If it has expired, enqueue a
 * no-reply Close as best effort; never extend the deadline to wait for cleanup.
 * An unsuccessful main operation keeps its original diagnostic.
 */
static bool close_resource(key_context *c, const char *path, const char *interface,
                           const char *method, GVariant *parameters, bool wallet, bool success)
{
    const char *status = c->status, *reason = c->reason;
    bs_error saved = {0};
    if (c->error)
        saved = *c->error;
    bool ok = false;
    if (remaining_ms(c)) {
        GVariant *reply =
            provider_call(c, path, interface, method, parameters, wallet ? "(i)" : "()");
        if (reply) {
            gint32 result = 0;
            if (wallet)
                g_variant_get(reply, "(i)", &result);
            g_variant_unref(reply);
            ok = result == 0;
            if (!ok)
                key_fail(c, BS_PROTOCOL, "protocol-error", "key-store-handle-close-failed");
        }
    } else {
        GDBusMessage *message = g_dbus_message_new_method_call(c->owner, path, interface, method);
        if (parameters)
            g_dbus_message_set_body(message, parameters);
        g_dbus_message_set_flags(message, G_DBUS_MESSAGE_FLAGS_NO_REPLY_EXPECTED);
        GError *ignored = NULL;
        g_dbus_connection_send_message(c->bus, message, G_DBUS_SEND_MESSAGE_FLAGS_NONE, NULL,
                                       &ignored);
        g_clear_error(&ignored);
        g_object_unref(message);
        key_fail(c, BS_BUSY, "timeout", "deadline-exceeded");
    }
    if (!success) {
        c->status = status;
        c->reason = reason;
        if (c->error)
            *c->error = saved;
    }
    return success && ok;
}

static bool copy_secret(key_context *c, bs_secret *secret, const void *data, size_t size)
{
    if (!size)
        return key_fail(c, BS_SOURCE, "missing", "chrome-secret-empty");
    if (size > BS_LIMIT)
        return key_fail(c, BS_PROTOCOL, "protocol-error", "chrome-secret-exceeds-limit");
    secret->data = malloc(size);
    if (!secret->data)
        return key_fail(c, BS_IO, "error", "cannot-allocate-secret");
    memcpy(secret->data, data, size);
    secret->size = size;
    c->authorization_verified = true;
    return true;
}

static bool secret_service(key_context *c, bs_secret *secret)
{
    char *collection = NULL, *item = NULL, *session = NULL;
    GVariant *reply = provider_call(c, SECRET_ROOT, SECRET_API, "ReadAlias",
                                    g_variant_new("(s)", "default"), "(o)");
    if (!reply)
        return false;
    g_variant_get(reply, "(o)", &collection);
    g_variant_unref(reply);
    bool ok = false, locked = false;
    if (!strcmp(collection, "/")) {
        key_fail(c, BS_SOURCE, "missing", "default-collection-missing");
        goto done;
    }
    if (!get_locked(c, collection, COLLECTION_API, &locked))
        goto done;
    if (locked) {
        key_fail(c, BS_PERMISSION, "locked", "collection-locked-manual-unlock-required");
        goto done;
    }
    GVariantBuilder attributes;
    g_variant_builder_init(&attributes, G_VARIANT_TYPE("a{ss}"));
    g_variant_builder_add(&attributes, "{ss}", "application", CHROME_APP);
    reply = provider_call(c, collection, COLLECTION_API, "SearchItems",
                          g_variant_new("(a{ss})", &attributes), "(ao)");
    if (!reply)
        goto done;
    GVariant *items = g_variant_get_child_value(reply, 0);
    gsize count = g_variant_n_children(items);
    if (count == 1)
        g_variant_get_child(items, 0, "o", &item);
    g_variant_unref(items);
    g_variant_unref(reply);
    if (!count) {
        key_fail(c, BS_SOURCE, "missing", "chrome-item-missing");
        goto done;
    }
    if (count != 1) {
        key_fail(c, BS_SOURCE, "ambiguous", "multiple-chrome-items");
        goto done;
    }
    if (!strcmp(item, "/") || !strcmp(item, collection)) {
        key_fail(c, BS_PROTOCOL, "protocol-error", "invalid-chrome-item");
        goto done;
    }
    if (!get_locked(c, item, ITEM_API, &locked))
        goto done;
    if (locked) {
        key_fail(c, BS_PERMISSION, "locked", "item-locked-manual-unlock-required");
        goto done;
    }
    if (!secret) {
        /* Metadata does not establish permission to retrieve the value. */
        c->status = "available";
        c->reason = "chrome-item-unlocked-authorization-not-verified";
        ok = true;
        goto done;
    }
    reply = provider_call(c, SECRET_ROOT, SECRET_API, "OpenSession",
                          g_variant_new("(sv)", "plain", g_variant_new_string("")), "(vo)");
    if (!reply)
        goto done;
    GVariant *output, *plain;
    g_variant_get(reply, "(@vo)", &output, &session);
    plain = g_variant_get_variant(output);
    bool valid_output =
        g_variant_is_of_type(plain, G_VARIANT_TYPE_STRING) && !*g_variant_get_string(plain, NULL);
    g_variant_unref(plain);
    g_variant_unref(output);
    g_variant_unref(reply);
    if (!strcmp(session, "/")) {
        g_clear_pointer(&session, g_free);
        key_fail(c, BS_PROTOCOL, "protocol-error", "invalid-secret-session");
        goto done;
    }
    if (!valid_output) {
        key_fail(c, BS_PROTOCOL, "protocol-error", "invalid-plain-session-output");
        goto done;
    }
    /*
     * Item.GetSecret reads only the unique application item, rather than
     * requesting any other application's secrets in a bulk operation.
     */
    reply =
        provider_call(c, item, ITEM_API, "GetSecret", g_variant_new("(o)", session), "((oayays))");
    if (!reply)
        goto done;
    GVariant *record = g_variant_get_child_value(reply, 0);
    GVariant *parameters, *value;
    const char *returned_session, *content_type;
    g_variant_get(record, "(&o@ay@ay&s)", &returned_session, &parameters, &value, &content_type);
    gsize size = 0;
    const void *bytes = g_variant_get_fixed_array(value, &size, sizeof(guint8));
    if (strcmp(returned_session, session) || g_variant_n_children(parameters)) {
        key_fail(c, BS_PROTOCOL, "protocol-error", "invalid-plain-secret-record");
    } else {
        /* MIME metadata never changes the secret bytes or implies a fallback. */
        (void)content_type;
        ok = copy_secret(c, secret, bytes, size);
    }
    g_variant_unref(value);
    g_variant_unref(parameters);
    g_variant_unref(record);
    g_variant_unref(reply);
    if (ok) {
        c->status = "ready";
        c->reason = "chrome-secret-read";
    }
done:
    if (session)
        ok = close_resource(c, session, SESSION_API, "Close", NULL, false, ok);
    g_free(session);
    g_free(item);
    g_free(collection);
    return ok;
}

static bool wallet_boolean(key_context *c, const char *method, GVariant *parameters, bool *value)
{
    GVariant *reply = provider_call(c, c->path, WALLET_API, method, parameters, "(b)");
    if (!reply)
        return false;
    gboolean result;
    g_variant_get(reply, "(b)", &result);
    *value = result;
    g_variant_unref(reply);
    return true;
}

static bool kwallet(key_context *c, bs_secret *secret)
{
    bool enabled, opened, exists;
    if (!wallet_boolean(c, "isEnabled", NULL, &enabled))
        return false;
    if (!enabled)
        return key_fail(c, BS_UNSUPPORTED, "unavailable", "kwallet-disabled");
    GVariant *reply = provider_call(c, c->path, WALLET_API, "networkWallet", NULL, "(s)");
    if (!reply)
        return false;
    char *wallet;
    g_variant_get(reply, "(s)", &wallet);
    g_variant_unref(reply);
    bool ok = false;
    gint32 handle = -1;
    if (!*wallet) {
        key_fail(c, BS_SOURCE, "missing", "network-wallet-missing");
        goto done;
    }
    if (!wallet_boolean(c, "isOpen", g_variant_new("(s)", wallet), &opened))
        goto done;
    if (!opened) {
        key_fail(c, BS_PERMISSION, "locked", "wallet-locked-manual-unlock-required");
        goto done;
    }
    if (!secret) {
        /*
         * Opening an already-unlocked wallet can still display an application
         * authorization dialog. There is no noninteractive handle acquisition
         * in this API, so probe must not open a handle, inspect entries or read.
         */
        c->status = "available";
        c->reason = "wallet-unlocked-item-and-authorization-not-verified";
        ok = true;
        goto done;
    }
    /*
     * Chrome's upstream product_name is "Chrome". This tool deliberately uses
     * its own canonical application identity, never Chrome's existing grant.
     * Only explicit extraction opens a handle on an already-open wallet.
     * The service may display its normal application authorization dialog;
     * the check/open race cannot be made atomic through this normal API.
     */
    reply = provider_call(c, c->path, WALLET_API, "open",
                          g_variant_new("(sxs)", wallet, (gint64)0, KEY_CALLER), "(i)");
    if (!reply)
        goto done;
    g_variant_get(reply, "(i)", &handle);
    g_variant_unref(reply);
    if (handle < 0) {
        key_fail(c, BS_PERMISSION, "permission-denied",
                 "kwallet-application-authorization-required");
        goto done;
    }
    if (!wallet_boolean(c, "hasFolder", g_variant_new("(iss)", handle, CHROME_FOLDER, KEY_CALLER),
                        &exists))
        goto done;
    if (!exists) {
        key_fail(c, BS_SOURCE, "missing", "chrome-folder-missing");
        goto done;
    }
    if (!wallet_boolean(c, "hasEntry",
                        g_variant_new("(isss)", handle, CHROME_FOLDER, CHROME_KEY, KEY_CALLER),
                        &exists))
        goto done;
    if (!exists) {
        key_fail(c, BS_SOURCE, "missing", "chrome-item-missing");
        goto done;
    }
    reply = provider_call(c, c->path, WALLET_API, "readPassword",
                          g_variant_new("(isss)", handle, CHROME_FOLDER, CHROME_KEY, KEY_CALLER),
                          "(s)");
    if (!reply)
        goto done;
    const char *password;
    g_variant_get(reply, "(&s)", &password);
    ok = copy_secret(c, secret, password, strlen(password));
    g_variant_unref(reply);
    if (ok) {
        c->status = "ready";
        c->reason = "chrome-secret-read";
    }
done:
    if (handle >= 0)
        ok = close_resource(c, c->path, WALLET_API, "close",
                            g_variant_new("(ibs)", handle, FALSE, KEY_CALLER), true, ok);
    g_free(wallet);
    return ok;
}

static json_t *key_diagnostic(const key_context *c)
{
    return json_pack("{s:s,s:s,s:s,s:b}", "status", c->status, "provider", c->provider, "reason",
                     c->reason, "authorization_verified", c->authorization_verified);
}

static bool key_run(const bs_options *o, bs_secret *secret, json_t **diagnostic, bs_error *e)
{
    key_context c = {
        .provider = "auto", .status = "unavailable", .reason = "key-store-not-checked", .error = e};
    if (e)
        memset(e, 0, sizeof *e);
    if (diagnostic)
        *diagnostic = NULL;
    if (secret) {
        secret->data = NULL;
        secret->size = 0;
    }
    bool ok = false;
    if (!o) {
        key_fail(&c, BS_USAGE, "invalid-option", "key-store-options-required");
    } else if (o->key_store && strcmp(o->key_store, "auto") &&
               strcmp(o->key_store, "secret-service") && strcmp(o->key_store, "kwallet")) {
        key_fail(&c, BS_USAGE, "invalid-option", "invalid-key-store-selection");
    } else {
        if (o->key_store && strcmp(o->key_store, "auto"))
            c.provider = !strcmp(o->key_store, "kwallet") ? "kwallet" : "secret-service";
        if (context_start(&c, o))
            ok = !strcmp(c.provider, "secret-service") ? secret_service(&c, secret)
                                                       : kwallet(&c, secret);
    }
    if (ok && !remaining_ms(&c))
        ok = key_fail(&c, BS_BUSY, "timeout", "deadline-exceeded");
    context_finish(&c);
    if (diagnostic) {
        *diagnostic = key_diagnostic(&c);
        if (!*diagnostic) {
            bs_fail(e, BS_IO, "Cannot allocate key storage diagnostic");
            ok = false;
        }
    }
    if (!ok && secret)
        bs_secret_clear(secret);
    return ok;
}

/*
 * Probe returns a diagnostic even for unavailable/locked stores, with the
 * corresponding bs_error category. It never reads a secret. The caller owns
 * the returned JSON. Read returns false plus diagnostic on every failure.
 */
json_t *bs_key_store_probe(const bs_options *o, bs_error *e)
{
    json_t *diagnostic = NULL;
    key_run(o, NULL, &diagnostic, e);
    return diagnostic;
}

bool bs_key_store_read(const bs_options *o, bs_secret *secret, json_t **diagnostic, bs_error *e)
{
    if (!secret) {
        if (diagnostic)
            *diagnostic = NULL;
        bs_fail(e, BS_USAGE, "Secret output is required");
        return false;
    }
    return key_run(o, secret, diagnostic, e);
}

void bs_secret_clear(bs_secret *secret)
{
    if (!secret)
        return;
    if (secret->data) {
        OPENSSL_cleanse(secret->data, secret->size);
        free(secret->data);
    }
    secret->data = NULL;
    secret->size = 0;
}
