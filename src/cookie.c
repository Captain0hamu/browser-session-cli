#include "bsess_cookie.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static bool context_equal(const char *a, const char *b)
{
    if (!a || !b || !strcmp(a, b))
        return true;
    if (!isdigit((unsigned char)*a) || !isdigit((unsigned char)*b))
        return false;
    char *ae, *be;
    errno = 0;
    unsigned long long av = strtoull(a, &ae, 10);
    if (errno || *ae)
        return false;
    errno = 0;
    unsigned long long bv = strtoull(b, &be, 10);
    return !errno && !*be && av == bv;
}

bool bs_cookie_applies(const bs_cookie_metadata *c, const bs_cookie_query *q, double now)
{
    const bs_url *p = q->url;
    const char *domain = c->domain, *path = c->path;
    bool dot = *domain == '.';
    if (dot)
        domain++;
    size_t hl = strlen(p->host), dl = strlen(domain), pl = strlen(path);
    bool domain_ok = !strcasecmp(domain, p->host) ||
        ((dot || c->host_only == BS_COOKIE_FALSE) && hl > dl &&
         p->host[hl - dl - 1] == '.' && !strcasecmp(p->host + hl - dl, domain));
    bool path_ok = !*path || !strcmp(path, p->path) ||
        (!strncmp(path, p->path, pl) && (path[pl - 1] == '/' || p->path[pl] == '/'));
    return domain_ok && path_ok &&
        (c->secure != BS_COOKIE_TRUE || !strcmp(p->scheme, "https")) &&
        (c->session_only == BS_COOKIE_TRUE || !c->has_expiry || c->expiry > now) &&
        context_equal(q->context, c->context) &&
        (!q->exact_name || !strcmp(q->exact_name, c->name));
}
