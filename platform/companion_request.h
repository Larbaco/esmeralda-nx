/*
 * companion_request.h: the server's request parser, in bytes and verdicts.
 * Pure: no socket, no clock, no allocation, no state; companion_net.c reads a
 * client's bytes with it and tests/companion/net/fuzz_parse.c feeds it hostile
 * ones. Three parts: the HTTP request (request line, headers), the route of a
 * path, and the flat JSON object of a POST body.
 */
#ifndef COMPANION_REQUEST_H
#define COMPANION_REQUEST_H

#include <stdbool.h>
#include <stddef.h>

#include "companion_auth.h"
#include "companion_net.h"

#define LINE_MAX_BYTES 1024u    /* request line */
#define HEADERS_MAX_BYTES 2048u /* the whole header block, final blank line included */

enum parse { PARSE_MORE, PARSE_OK, PARSE_BAD, PARSE_LINE, PARSE_HEADERS };

struct request {
    bool get;
    const char *path; /* the target up to '?' or '#' */
    size_t path_len;
    const char *host;
    size_t host_len;
    unsigned hosts; /* Host headers seen */
    bool post;
    long content_length; /* -1: no Content-Length header */
    const char *origin;
    size_t origin_len;
    unsigned origins;
    const char *token; /* X-Companion-Token */
    size_t token_len;
    bool json;         /* Content-Type: application/json */
    size_t head_len;   /* the request line and the headers, the blank line included */
};

/* buf holds len bytes of what the client sent so far. PARSE_OK fills *r; the
 * strings in it point into buf. */
enum parse http_parse(const char *buf, size_t len, struct request *r);

enum target_kind { T_ASSET, T_STATE, T_EVENTS, T_ICON, T_ART, T_HEALTH, T_REGION };

struct target {
    enum target_kind kind;
    const struct companion_asset *asset;
    unsigned icon;    /* the id of an icon or of an art picture */
    unsigned art;     /* enum companion_art_kind, for T_ART */
    unsigned shiny;   /* "<n>s": the shiny palette of a front picture */
    const char *name; /* a fixed path for the log, never the client's bytes */
};

/* Whether the n bytes at p are exactly lit. */
bool path_is(const char *p, size_t n, const char *lit);

/* The route of a path (up to '?' or '#'); false if it is none of the fixed routes. */
bool resolve(const char *p, size_t n, struct target *t);

struct kv {
    char key[4];
    bool is_str;
    long num;
    char str[AUTH_PIN_DIGITS + 12];
};

/* A flat JSON object: {"k":123,"s":"text"}: keys of 1-3 lower-case letters, whole numbers of at most nine digits,
 * strings of letters and digits; no escapes, no nesting, no duplicates, at most 6 keys. Anything else is refused. */
bool flat_parse(const char *p, size_t n, struct kv *kv, unsigned *count);

/* The pair with that key, or NULL. */
const struct kv *kv_get(const struct kv *kv, unsigned count, const char *key);

#endif /* COMPANION_REQUEST_H */
