/*
 * companion_request.c: the request parser of companion_request.h.
 */
#include "companion_request.h"

#include <string.h>
#include <strings.h>

static bool is_ctl(unsigned char c)
{
    return c < 0x20 || c == 0x7f;
}

static const char *find_crlf(const char *p, size_t n)
{
    for (size_t i = 0; i + 1 < n; i++)
        if (p[i] == '\r' && p[i + 1] == '\n')
            return p + i;
    return NULL;
}

static const char *find_blank(const char *p, size_t n) /* "\r\n\r\n" */
{
    for (size_t i = 0; i + 3 < n; i++)
        if (p[i] == '\r' && p[i + 1] == '\n' && p[i + 2] == '\r' && p[i + 3] == '\n')
            return p + i;
    return NULL;
}

static bool request_line(const char *p, size_t n, struct request *r)
{
    const char *sp1 = memchr(p, ' ', n), *sp2;
    const char *target, *version;
    size_t i;

    for (i = 0; i < n; i++)
        if (is_ctl((unsigned char)p[i]))
            return false;
    if (sp1 == NULL || sp1 == p) /* a method is at least a letter */
        return false;
    target = sp1 + 1;
    sp2 = memchr(target, ' ', (size_t)(p + n - target));
    if (sp2 == NULL || sp2 == target || target[0] != '/')
        return false;
    version = sp2 + 1;
    if ((size_t)(p + n - version) != 8 || (memcmp(version, "HTTP/1.1", 8) != 0 && memcmp(version, "HTTP/1.0", 8) != 0))
        return false;
    r->get = sp1 - p == 3 && memcmp(p, "GET", 3) == 0;
    r->post = sp1 - p == 4 && memcmp(p, "POST", 4) == 0;
    r->content_length = -1;
    r->path = target;
    r->path_len = 0;
    while (target + r->path_len < sp2 && target[r->path_len] != '?' && target[r->path_len] != '#')
        r->path_len++;
    return true;
}

static bool token_char(unsigned char c)
{
    return c > 0x20 && c < 0x7f && c != ':';
}

static bool header_is(const char *p, size_t name_len, const char *lower)
{
    return strlen(lower) == name_len && strncasecmp(p, lower, name_len) == 0;
}

static bool header_line(const char *p, size_t n, struct request *r)
{
    const char *colon;
    size_t name, i;

    if (n == 0 || p[0] == ' ' || p[0] == '\t')
        return false; /* obsolete line folding */
    for (i = 0; i < n; i++)
        if (is_ctl((unsigned char)p[i]) && p[i] != '\t')
            return false;
    colon = memchr(p, ':', n);
    if (colon == NULL || colon == p)
        return false;
    name = (size_t)(colon - p);
    for (i = 0; i < name; i++)
        if (!token_char((unsigned char)p[i]))
            return false;
    if (name == 4 && (p[0] | 0x20) == 'h' && (p[1] | 0x20) == 'o' && (p[2] | 0x20) == 's' && (p[3] | 0x20) == 't') {
        const char *v = colon + 1, *end = p + n;

        while (v < end && (*v == ' ' || *v == '\t'))
            v++;
        while (end > v && (end[-1] == ' ' || end[-1] == '\t'))
            end--;
        r->host = v;
        r->host_len = (size_t)(end - v);
        r->hosts++;
    } else {
        const char *v = colon + 1, *end = p + n;

        while (v < end && (*v == ' ' || *v == '\t'))
            v++;
        while (end > v && (end[-1] == ' ' || end[-1] == '\t'))
            end--;
        if (header_is(p, name, "content-length")) {
            long len = 0;

            r->content_length = end == v || end - v > 9 ? -2 : 0;
            for (const char *d = v; r->content_length != -2 && d < end; d++) {
                if (*d < '0' || *d > '9') {
                    r->content_length = -2; /* not a number: refused later */
                    break;
                }
                len = len * 10 + (*d - '0');
            }
            if (r->content_length != -2)
                r->content_length = len;
        } else if (header_is(p, name, "origin")) {
            r->origin = v;
            r->origin_len = (size_t)(end - v);
            r->origins++;
        } else if (header_is(p, name, "x-companion-token")) {
            r->token = v;
            r->token_len = (size_t)(end - v);
        } else if (header_is(p, name, "content-type")) {
            static const char json[] = "application/json";

            r->json = (size_t)(end - v) >= sizeof json - 1 && strncasecmp(v, json, sizeof json - 1) == 0
                      && ((size_t)(end - v) == sizeof json - 1 || v[sizeof json - 1] == ';');
        }
    }
    return true;
}

/* buf holds len bytes of what the client sent so far. */
enum parse http_parse(const char *buf, size_t len, struct request *r)
{
    const char *eol, *blank, *p, *stop;

    memset(r, 0, sizeof *r);
    /* Garbage fails at once: a method is capitals up to the first space. */
    for (size_t i = 0; i < len; i++) {
        if (buf[i] == ' ')
            break;
        if (buf[i] < 'A' || buf[i] > 'Z' || i >= 16)
            return PARSE_BAD;
    }
    eol = find_crlf(buf, len);
    if (eol == NULL)
        return len >= LINE_MAX_BYTES + 2 ? PARSE_LINE : PARSE_MORE;
    if ((size_t)(eol - buf) > LINE_MAX_BYTES)
        return PARSE_LINE;
    blank = find_blank(eol, len - (size_t)(eol - buf));
    if (blank == NULL)
        return len >= HEADERS_MAX_BYTES ? PARSE_HEADERS : PARSE_MORE;
    if ((size_t)(blank - buf) + 4 > HEADERS_MAX_BYTES)
        return PARSE_HEADERS;
    if (!request_line(buf, (size_t)(eol - buf), r))
        return PARSE_BAD;
    stop = blank + 2; /* the CRLF that ends the last header line */
    for (p = eol + 2; p < stop;) {
        const char *le = find_crlf(p, (size_t)(stop - p));

        if (le == NULL || !header_line(p, (size_t)(le - p), r))
            return PARSE_BAD;
        p = le + 2;
    }
    r->head_len = (size_t)(blank - buf) + 4;
    return r->hosts > 1 || r->origins > 1 ? PARSE_BAD : PARSE_OK;
}

bool path_is(const char *p, size_t n, const char *lit)
{
    size_t k = strlen(lit);

    return n == k && memcmp(p, lit, k) == 0;
}

/* "/api/<word>/<digits>[s]": the digits are the id, a trailing 's' (front pictures only) asks for the shiny palette. */
static bool art_path(const char *p, size_t n, const char *prefix, unsigned *id, unsigned *shiny, bool allow_shiny)
{
    size_t k = strlen(prefix), end = n;

    if (n <= k || n > k + 7 || memcmp(p, prefix, k) != 0)
        return false;
    *shiny = 0;
    if (allow_shiny && p[end - 1] == 's') {
        *shiny = 1;
        end--;
    }
    if (end <= k || end - k > 6)
        return false;
    *id = 0;
    for (size_t i = k; i < end; i++) {
        if (p[i] < '0' || p[i] > '9')
            return false;
        *id = *id * 10u + (unsigned)(p[i] - '0');
    }
    return true;
}

bool resolve(const char *p, size_t n, struct target *t)
{
    static const struct {
        const char *prefix, *name;
        unsigned kind;
    } arts[] = {
        {"/api/frame/", "/api/frame", COMPANION_ART_FRAME},
        {"/api/front/", "/api/front", COMPANION_ART_FRONT},
        {"/api/item/", "/api/item", COMPANION_ART_ITEM},
        {"/api/trainer/", "/api/trainer", COMPANION_ART_TRAINER},
    };
    unsigned id, shiny;

    memset(t, 0, sizeof *t);
    for (unsigned i = 0; i < companion_asset_count; i++) {
        if (path_is(p, n, companion_assets[i].path)) {
            t->kind = T_ASSET;
            t->asset = &companion_assets[i];
            t->name = companion_assets[i].path;
            return true;
        }
    }
    if (path_is(p, n, "/api/state")) {
        t->kind = T_STATE;
        t->name = "/api/state";
        return true;
    }
    if (path_is(p, n, "/api/events")) {
        t->kind = T_EVENTS;
        t->name = "/api/events";
        return true;
    }
    if (path_is(p, n, "/api/region")) {
        t->kind = T_REGION;
        t->name = "/api/region";
        return true;
    }
    if (path_is(p, n, "/api/health")) {
        t->kind = T_HEALTH;
        t->name = "/api/health";
        return true;
    }
    if (art_path(p, n, "/api/icon/", &id, &shiny, false)) {
        t->kind = T_ICON;
        t->icon = id;
        t->name = "/api/icon";
        return true;
    }
    for (unsigned i = 0; i < sizeof arts / sizeof arts[0]; i++) {
        if (art_path(p, n, arts[i].prefix, &id, &shiny, arts[i].kind == COMPANION_ART_FRONT)) {
            t->kind = T_ART;
            t->art = arts[i].kind;
            t->icon = id;
            t->shiny = shiny;
            t->name = arts[i].name;
            return true;
        }
    }
    return false;
}

bool flat_parse(const char *p, size_t n, struct kv *kv, unsigned *count)
{
    size_t i = 0;

    *count = 0;
#define WS() while (i < n && (p[i] == ' ' || p[i] == '\t' || p[i] == '\r' || p[i] == '\n')) i++
    WS();
    if (i >= n || p[i++] != '{')
        return false;
    WS();
    if (i < n && p[i] == '}') {
        i++;
        WS();
        return i == n;
    }
    for (;;) {
        struct kv *e;
        size_t k = 0;

        if (*count >= 6)
            return false;
        e = &kv[*count];
        memset(e, 0, sizeof *e);
        WS();
        if (i >= n || p[i++] != '"')
            return false;
        while (i < n && p[i] >= 'a' && p[i] <= 'z' && k < 3)
            e->key[k++] = p[i++];
        if (k == 0 || i >= n || p[i++] != '"')
            return false;
        for (unsigned j = 0; j < *count; j++)
            if (strcmp(kv[j].key, e->key) == 0)
                return false;
        WS();
        if (i >= n || p[i++] != ':')
            return false;
        WS();
        if (i < n && p[i] == '"') {
            size_t len = 0;

            i++;
            while (i < n && p[i] != '"') {
                if (!((p[i] >= '0' && p[i] <= '9') || (p[i] >= 'a' && p[i] <= 'z') || (p[i] >= 'A' && p[i] <= 'Z')) || len >= sizeof e->str - 1)
                    return false;
                e->str[len++] = p[i++];
            }
            if (i >= n)
                return false;
            i++;
            e->is_str = true;
        } else {
            size_t digits = 0;

            while (i < n && p[i] >= '0' && p[i] <= '9' && digits < 9) {
                e->num = e->num * 10 + (p[i++] - '0');
                digits++;
            }
            if (digits == 0 || (i < n && p[i] >= '0' && p[i] <= '9'))
                return false;
        }
        (*count)++;
        WS();
        if (i < n && p[i] == ',') {
            i++;
            continue;
        }
        if (i < n && p[i] == '}') {
            i++;
            WS();
            return i == n;
        }
        return false;
    }
#undef WS
}

const struct kv *kv_get(const struct kv *kv, unsigned count, const char *key)
{
    for (unsigned i = 0; i < count; i++)
        if (strcmp(kv[i].key, key) == 0)
            return &kv[i];
    return NULL;
}
