/*
 * companion_net.c: the server thread (companion_net.h). One thread and one
 * poll() set; every socket is non-blocking, so a client that connects and
 * says nothing, or reads slowly, costs its own slot and nothing else. It only
 * moves bytes: the mailbox's text, the embedded bundle and the icon callback.
 *
 * A connection is a `struct client` that walks a short life:
 *
 *   HEADERS --routed--> SEND                       one answer, then lingers
 *      \--/api/state or /api/events, game not sampling--> HOLD --fresh--> SEND | STREAM
 *
 * A finished answer leaves its slot for the small `lingering` table: the
 * write side is shut and the peer's leftovers are read and dropped for a
 * moment. Without that, closing with unread request bytes (a POST body, a
 * pipelined request) resets the connection and the peer can lose the answer.
 */
#include "companion_net.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#include "companion_auth.h"
#include "companion_control.h"
#include "companion_mailbox.h"
#include "companion_os.h"

/* Horizon raises no signals, and libnx would hand the flag to bsd:u as is. */
#if defined(__SWITCH__) || !defined(MSG_NOSIGNAL)
#undef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define POLL_IDLE_MS 250u   /* the longest sleep: companion_net_request_stop is noticed within it */
#define POLL_STREAM_MS 100u /* an event stream is open: the latency a new snapshot waits for the loop */
#define POLL_HOLD_MS 10u    /* a request waits for the game's next sample */
#define IDLE_SLEEP_MS 250u  /* no listener: nothing to poll */
#define ADDRESS_MS 1000u    /* the console's address and the applet are looked at this often */
#define REBUILD_MS 250u     /* after an error, the new listener waits this long */
#define BIND_RETRY_MS 1000u /* every port busy: try again */
#define HEADER_MS 2000u     /* a client must finish its headers within this of connecting */
#define FRESH_MS 300u       /* a sample this recent answers at once */
#define HOLD_MAX_MS 400u    /* a held request waits at most this for a sample */
#define PING_MS 15000u
#define STALL_MS 10000u     /* a write that moves no byte for this long drops the client */
#define LINGER_MS 1000u
#define STATS_MS 60000u
#define LOG_FIRST 20u       /* lines of one kind written freely, then one a minute */
#define LOG_EVERY_MS 60000u

#define LINE_MAX_BYTES 1024u    /* request line */
#define HEADERS_MAX_BYTES 2048u /* the whole header block, final blank line included */
#define REQ_CAP 3072u
#define HEAD_MAX 512u
#define OUT_CAP (COMPANION_JSON_MAX + 768u)
#define LINGER_SLOTS COMPANION_LINGER_SLOTS /* see companion_net.h: the console's socket budget */
#define ACCEPT_BURST 32u
#define LISTEN_BACKLOG 8 /* a page opens three or four connections at once; the loop empties the queue each pass */
#define NONE_SEQ UINT32_MAX /* a stream that has sent nothing */

_Static_assert(HEAD_MAX + 16 + 32 + COMPANION_JSON_MAX + 2 <= OUT_CAP, "a stream's first write must fit");
_Static_assert(OUT_CAP - HEAD_MAX >= 2080, "a front picture is 32 + 2048 bytes");

enum phase { PH_FREE, PH_HEADERS, PH_HOLD, PH_SEND, PH_STREAM, PH_BODY, PH_CMD };

struct client {
    int fd;
    enum phase phase;
    bool want_stream; /* HOLD: /api/events, else /api/state */
    bool logged;      /* a "connect" line was written, so a "closed" line is owed */
    bool pinging;     /* the write in flight is a ping */
    uint32_t peer_be;
    uint32_t last_seq;
    uint64_t born_ms, asked_ms, progress_ms, ping_ms;
    uint64_t served, bytes;
    /* v2, phone control (POST /api/pair and /api/do): what the headers said, kept while the body arrives */
    uint8_t post;        /* enum post_kind */
    size_t head_len, body_need;
    char token[AUTH_TOKEN_CHARS + 1];
    bool has_token;
    uint32_t ticket, cmd_n;
    uint64_t cmd_ms;
    size_t req_len, out_len, out_off, body_len, body_off;
    const uint8_t *body; /* sent after out: an embedded file, never copied */
    char req[REQ_CAP];
    uint8_t out[OUT_CAP];
};

struct lingering {
    int fd;
    uint64_t until_ms;
};

struct log_gate {
    unsigned left;
    uint64_t next_ms;
};

struct view { /* what a new request or event carries: the mailbox's newest text, or the built-in one */
    uint32_t seq;
    const char *json;
    size_t size;
};

enum rebuild_note { NOTE_NONE, NOTE_ERROR, NOTE_ADDRESS }; /* the line owed once a new listener is bound */

/* Server thread only: companion_net_main clears it on entry. */
static struct {
    const struct companion_net_cfg *cfg;
    int listen_fd;
    bool addr_seen, have_ip, ever_listened;
    uint32_t ip_be, mask_be;
    char ip_text[16];
    enum rebuild_note note;
    const char *note_op;
    int note_errno;
    uint64_t started_ms, next_addr_ms, next_open_ms, next_stats_ms;
    uint64_t stats_requests, stats_events, stats_accepts;
    unsigned stats_peak; /* the most sockets open in this server at once since the last stats line */
    bool control_was;    /* phone control was on at the last pass */
    uint32_t ticket;     /* the last command ticket handed to the game thread */
    uint64_t sampled_ms; /* the game's last sample, read before the view so the view is at least that new */
    struct view view;
    struct log_gate plain, stream, reject, fault, bind;
    struct client client[COMPANION_MAX_CLIENTS];
    struct lingering lingering[LINGER_SLOTS];
} s;

/* Read from any thread. */
static struct {
    atomic_int state;
    atomic_uint_least32_t ip_be;
    atomic_uint port, clients;
    atomic_uint_least64_t requests, events, errors, rebuilds;
    atomic_bool stop;
} pub;

#define BUMP(field) atomic_fetch_add_explicit(&pub.field, 1, memory_order_relaxed)
#define LOAD(field) atomic_load_explicit(&pub.field, memory_order_relaxed)

static const char builtin_json[] = "{\"v\":1,\"seq\":0,\"lang\":\"en\",\"scene\":\"title\"}";

/* ---- log ----------------------------------------------------------------- */

static void log_line(const char *line)
{
    if (s.cfg->log != NULL)
        s.cfg->log(line);
}

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
    char line[200];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    log_line(line);
}

/* A phone that polls once a second must not fill the SD card: the first
 * LOG_FIRST lines of a kind are written, then one a minute. */
static bool gate_open(struct log_gate *g, uint64_t now)
{
    if (g->left > 0) {
        g->left--;
        return true;
    }
    if (g->next_ms == 0) /* the first line held back starts the minute */
        g->next_ms = now + LOG_EVERY_MS;
    if (now < g->next_ms)
        return false;
    g->next_ms = now + LOG_EVERY_MS;
    return true;
}

static void peer_text(uint32_t be, char out[16])
{
    const uint8_t *b = (const uint8_t *)&be;

    snprintf(out, 16, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
}

static uint64_t now_ms(void)
{
    return companion_os_now_ns() / 1000000u;
}

/* ---- the request: a pure parser ------------------------------------------ */

enum parse { PARSE_MORE, PARSE_OK, PARSE_BAD, PARSE_LINE, PARSE_HEADERS };

struct request {
    bool get;
    const char *path; /* the target up to '?' */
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
static enum parse http_parse(const char *buf, size_t len, struct request *r)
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

/* ---- routes and refusals -------------------------------------------------- */

enum target_kind { T_ASSET, T_STATE, T_EVENTS, T_ICON, T_ART, T_HEALTH, T_REGION };

struct target {
    enum target_kind kind;
    const struct companion_asset *asset;
    unsigned icon;    /* the id of an icon or of an art picture */
    unsigned art;     /* enum companion_art_kind, for T_ART */
    unsigned shiny;   /* "<n>s": the shiny palette of a front picture */
    const char *name; /* a fixed path for the log, never the client's bytes */
};

static bool path_is(const char *p, size_t n, const char *lit)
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

static bool resolve(const char *p, size_t n, struct target *t)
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

/* The console's address, "localhost" and 127.0.0.1, each with an optional :port. */
static bool host_allowed(const struct request *r)
{
    size_t n = r->host_len, colon = n;

    for (size_t i = 0; i < n; i++) {
        if (r->host[i] == ':') {
            colon = i;
            break;
        }
    }
    for (size_t i = colon + 1; i < n; i++)
        if (r->host[i] < '0' || r->host[i] > '9')
            return false;
    if (colon + 1 < n && n - colon - 1 > 5)
        return false;
    if (colon == strlen(s.ip_text) && memcmp(r->host, s.ip_text, colon) == 0)
        return true;
    if (colon == 9 && strncasecmp(r->host, "localhost", 9) == 0)
        return true;
    return colon == 9 && memcmp(r->host, "127.0.0.1", 9) == 0;
}

/* Loopback is exactly 127.0.0.1; everyone else must share the console's subnet. */
static bool peer_trusted(uint32_t peer_be)
{
    return peer_be == htonl(INADDR_LOOPBACK) || (peer_be & s.mask_be) == (s.ip_be & s.mask_be);
}

/* ---- answers ------------------------------------------------------------- */

#define F_CSP 1u
#define F_ALLOW_GET 2u
#define F_STREAM 4u
#define F_RETRY(seconds) ((unsigned)(seconds) << 8) /* Retry-After: the seconds a locked-out phone must wait */

static const char *reason_phrase(int code)
{
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 411: return "Length Required";
    case 413: return "Payload Too Large";
    case 415: return "Unsupported Media Type";
    case 429: return "Too Many Requests";
    case 414: return "URI Too Long";
    case 431: return "Request Header Fields Too Large";
    default: return "Service Unavailable"; /* 503 */
    }
}

/* Every answer closes the connection (no keep-alive); an event stream has no
 * length and ends when it closes. */
static size_t head_format(char *out, size_t cap, int code, const char *type, size_t length, unsigned flags)
{
    char clen[48] = "", retry[32] = "";

    if (!(flags & F_STREAM))
        snprintf(clen, sizeof clen, "Content-Length: %zu\r\n", length);
    if (flags >> 8)
        snprintf(retry, sizeof retry, "Retry-After: %u\r\n", flags >> 8);
    int n = snprintf(out, cap,
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\n%sCache-Control: no-store\r\n"
                     "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n%s%s%s"
                     "Connection: close\r\n\r\n",
                     code, reason_phrase(code), type, clen,
                     (flags & F_CSP) ? "Content-Security-Policy: default-src 'self'; img-src 'self' data: blob:; frame-ancestors 'none'\r\n" : "",
                     (flags & F_ALLOW_GET) ? "Allow: GET\r\n" : "", retry);

    return n < 0 ? 0 : (size_t)n >= cap ? cap - 1 : (size_t)n; /* every head is about 350 bytes: the clamp is a seat belt */
}

/* A whole error answer into out (cap at least HEAD_MAX + 40). */
static size_t error_format(char *out, size_t cap, int code, unsigned flags)
{
    char body[48];
    size_t n = (size_t)snprintf(body, sizeof body, "%d %s\n", code, reason_phrase(code));
    size_t h = head_format(out, cap, code, "text/plain; charset=utf-8", n, flags);

    memcpy(out + h, body, n);
    return h + n;
}

static void queue_reset(struct client *c)
{
    c->out_len = c->out_off = c->body_len = c->body_off = 0;
    c->body = NULL;
}

static bool pending(const struct client *c)
{
    return c->out_off < c->out_len || c->body_off < c->body_len;
}

static void queue_whole(struct client *c, int code, const char *type, const void *body, size_t n, unsigned flags)
{
    size_t h = head_format((char *)c->out, HEAD_MAX, code, type, n, flags);

    queue_reset(c);
    memcpy(c->out + h, body, n);
    c->out_len = h + n;
}

/* "id: SEQ\ndata: JSON\n\n". A newline inside the text would end the event
 * early, so it becomes a space (a JSON writer escapes them: this is a guard). */
static void append_event(struct client *c, const struct view *v)
{
    char *p = (char *)c->out + c->out_len;
    size_t i;

    p += snprintf(p, OUT_CAP - c->out_len, "id: %u\ndata: ", (unsigned)v->seq);
    memcpy(p, v->json, v->size);
    for (i = 0; i < v->size; i++)
        if (p[i] == '\n' || p[i] == '\r')
            p[i] = ' ';
    p += v->size;
    *p++ = '\n';
    *p++ = '\n';
    c->out_len = (size_t)((uint8_t *)p - c->out);
}

static struct view current_view(void)
{
    const struct companion_doc *d = companion_mailbox_latest(0);

    if (d == NULL)
        return (struct view){0, builtin_json, sizeof builtin_json - 1};
    return (struct view){d->seq, d->json, d->size > COMPANION_JSON_MAX ? COMPANION_JSON_MAX : d->size};
}

/* ---- connections ---------------------------------------------------------- */

static unsigned client_count(void)
{
    unsigned n = 0;

    for (unsigned i = 0; i < COMPANION_MAX_CLIENTS; i++)
        n += s.client[i].phase != PH_FREE;
    return n;
}

static bool would_block(int e)
{
    return e == EAGAIN || e == EWOULDBLOCK || e == EINTR;
}

/* A connection that cannot be written any more: shut our side and read what
 * the peer still sends until it closes, for a moment. */
static void linger_add(int fd, uint64_t now)
{
    shutdown(fd, SHUT_WR);
    for (unsigned i = 0; i < LINGER_SLOTS; i++) {
        if (s.lingering[i].fd < 0) {
            s.lingering[i] = (struct lingering){fd, now + LINGER_MS};
            return;
        }
    }
    close(fd);
}

static void release(struct client *c)
{
    c->fd = -1;
    c->phase = PH_FREE;
}

static void drop(struct client *c, const char *reason)
{
    if (c->logged)
        say("client closed reason=%s served=%llu bytes=%llu", reason, (unsigned long long)c->served,
            (unsigned long long)c->bytes);
    close(c->fd);
    release(c);
}

/* A socket error on one client: it alone goes. */
static void fault(struct client *c, const char *op, int err, const char *reason, uint64_t now)
{
    char peer[16];

    BUMP(errors);
    if (gate_open(&s.fault, now)) {
        peer_text(c->peer_be, peer);
        say("error op=%s errno=%d; client %s dropped", op, err, peer);
    }
    drop(c, reason);
}

static void finish(struct client *c, uint64_t now)
{
    linger_add(c->fd, now);
    release(c);
}

/* Sends what is queued, as much as the socket takes. */
static void flush(struct client *c, uint64_t now)
{
    while (c->fd >= 0 && pending(c)) {
        const uint8_t *p = c->out_off < c->out_len ? c->out + c->out_off : c->body + c->body_off;
        size_t n = c->out_off < c->out_len ? c->out_len - c->out_off : c->body_len - c->body_off;
        ssize_t w = send(c->fd, p, n, MSG_NOSIGNAL);

        if (w > 0) {
            if (c->out_off < c->out_len)
                c->out_off += (size_t)w;
            else
                c->body_off += (size_t)w;
            c->bytes += (uint64_t)w;
            c->progress_ms = now;
            continue;
        }
        if (w < 0 && would_block(errno))
            return;
        fault(c, "send", w < 0 ? errno : 0, c->pinging ? "ping" : "error", now);
        return;
    }
    if (c->fd >= 0 && c->phase == PH_SEND && !pending(c))
        finish(c, now);
}

/* The answer is queued: send it, then the connection ends. */
static void begin_send(struct client *c, uint64_t now)
{
    c->phase = PH_SEND;
    c->progress_ms = now;
    c->served++;
    BUMP(requests);
    flush(c, now);
}

/* What a client asked for, as a log word: printable ASCII only, at most 40 characters, so a hostile target cannot
 * forge a line or fill the card. */
static void log_word(char *out, size_t cap, const char *p, size_t n)
{
    size_t i = 0;

    for (; i < n && i + 1 < cap && i < 40; i++)
        out[i] = (p[i] > ' ' && p[i] < 0x7f && p[i] != '"') ? p[i] : '?';
    out[i] = '\0';
}

/* Refuses a request that has a client slot. The reason is logged unless the
 * gate says it was said often enough; `what`, when there is one, is the path that was refused (a 404 the log
 * could not tell apart from the next one, on the owner's first console test of the page). */
static void reject_what(struct client *c, int code, const char *reason, const char *what, unsigned flags, uint64_t now)
{
    size_t h;

    if (gate_open(&s.reject, now)) {
        char peer[16];

        peer_text(c->peer_be, peer);
        if (what != NULL)
            say("reject %s reason=%s path=%s", peer, reason, what);
        else
            say("reject %s reason=%s", peer, reason);
    }
    queue_reset(c);
    h = error_format((char *)c->out, HEAD_MAX + 64, code, flags);
    c->out_len = h;
    c->logged = false;
    begin_send(c, now);
}

static void reject(struct client *c, int code, const char *reason, unsigned flags, uint64_t now)
{
    reject_what(c, code, reason, NULL, flags, now);
}

/* A peer that never got a slot (not on the subnet, or the server is full). */
static void refuse(int fd, uint32_t peer_be, int code, const char *reason, uint64_t now)
{
    char buf[HEAD_MAX + 64], peer[16];
    size_t n = error_format(buf, sizeof buf, code, 0);

    if (gate_open(&s.reject, now)) {
        peer_text(peer_be, peer);
        say("reject %s reason=%s", peer, reason);
    }
    (void)send(fd, buf, n, MSG_NOSIGNAL); /* small; a full socket just loses it */
    linger_add(fd, now);
}

/* The game's sample is new enough to answer with, or waiting longer does not help. */
static bool fresh(const struct client *c, uint64_t now)
{
    return s.sampled_ms + FRESH_MS >= now || s.sampled_ms >= c->asked_ms || now - c->asked_ms >= HOLD_MAX_MS;
}

static void answer_state(struct client *c, uint64_t now)
{
    queue_whole(c, 200, "application/json", s.view.json, s.view.size, 0);
    begin_send(c, now);
}

static void answer_events(struct client *c, uint64_t now)
{
    static const char retry[] = "retry: 2000\n\n";

    queue_reset(c);
    c->out_len = head_format((char *)c->out, HEAD_MAX, 200, "text/event-stream", 0, F_STREAM);
    memcpy(c->out + c->out_len, retry, sizeof retry - 1);
    c->out_len += sizeof retry - 1;
    append_event(c, &s.view);
    c->phase = PH_STREAM;
    c->last_seq = s.view.seq;
    c->ping_ms = now + PING_MS;
    c->progress_ms = now;
    c->pinging = false;
    c->served++;
    BUMP(requests);
    BUMP(events);
    flush(c, now);
}

static void answer_picture(struct client *c, size_t n, const struct target *t, uint64_t now)
{
    uint8_t *body = c->out + HEAD_MAX;
    size_t h;

    if (n == 0 || n > OUT_CAP - HEAD_MAX) { /* a route the server has, an id it has no picture for */
        char what[48];

        snprintf(what, sizeof what, "%s/%u%s", t->name, t->icon, t->shiny ? "s" : "");
        reject_what(c, 404, "path", what, 0, now);
        return;
    }
    h = head_format((char *)c->out, HEAD_MAX, 200, "application/octet-stream", n, 0);
    memmove(c->out + h, body, n);
    queue_reset(c);
    c->out_len = h + n;
    begin_send(c, now);
}

static void answer_icon(struct client *c, const struct target *t, uint64_t now)
{
    uint8_t *body = c->out + HEAD_MAX;

    answer_picture(c, s.cfg->icon != NULL ? s.cfg->icon(t->icon, body, OUT_CAP - HEAD_MAX) : 0, t, now);
}

static void answer_art(struct client *c, const struct target *t, uint64_t now)
{
    uint8_t *body = c->out + HEAD_MAX;

    answer_picture(c, s.cfg->art != NULL ? s.cfg->art(t->art, t->icon, t->shiny, body, OUT_CAP - HEAD_MAX) : 0, t, now);
}

static void answer_health(struct client *c, uint64_t now)
{
    char body[48];
    int n = snprintf(body, sizeof body, "{\"v\":1,\"up\":%llu}", (unsigned long long)((now - s.started_ms) / 1000u));

    queue_whole(c, 200, "application/json", body, (size_t)n, 0);
    begin_send(c, now);
}

static void answer_asset(struct client *c, const struct companion_asset *a, uint64_t now)
{
    queue_reset(c);
    c->out_len = head_format((char *)c->out, HEAD_MAX, 200, a->type, a->size, F_CSP);
    c->body = a->data;
    c->body_len = a->size;
    begin_send(c, now);
}

/* The Hoenn map (v2): a buffer the callback keeps for ever, sent as the body, so a 16 KB answer needs no copy. */
static void answer_region(struct client *c, uint64_t now)
{
    const uint8_t *data = NULL;
    size_t n = s.cfg->region != NULL ? s.cfg->region(&data) : 0;

    if (n == 0 || data == NULL) {
        reject(c, 404, "path", 0, now);
        return;
    }
    queue_reset(c);
    c->out_len = head_format((char *)c->out, HEAD_MAX, 200, "application/octet-stream", n, 0);
    c->body = data;
    c->body_len = n;
    begin_send(c, now);
}

/* A request that passed the checks: log it, then answer it or hold it. */
static void serve(struct client *c, const struct target *t, uint64_t now)
{
    struct log_gate *gate = t->kind == T_EVENTS ? &s.stream : &s.plain;

    c->asked_ms = now;
    if (gate_open(gate, now)) {
        char peer[16];

        peer_text(c->peer_be, peer);
        say("client %s connect path=%s clients=%u/%u", peer, t->name, client_count(), COMPANION_MAX_CLIENTS);
        c->logged = true;
    }
    switch (t->kind) {
    case T_ASSET: answer_asset(c, t->asset, now); break;
    case T_HEALTH: answer_health(c, now); break;
    case T_ICON: answer_icon(c, t, now); break;
    case T_ART: answer_art(c, t, now); break;
    case T_REGION: answer_region(c, now); break;
    case T_STATE:
    case T_EVENTS:
        companion_mailbox_note_demand(now);
        c->want_stream = t->kind == T_EVENTS;
        c->phase = PH_HOLD;
        if (fresh(c, now)) {
            if (c->want_stream)
                answer_events(c, now);
            else
                answer_state(c, now);
        }
        break;
    }
}


/* ---- v2: phone control (docs/COMPANION.md; present only while companion_control_enabled()) ------------------- */

enum post_kind { POST_NONE, POST_PAIR, POST_DO, POST_UNPAIR };

#define BODY_MAX 160u
#define CMD_WAIT_MS 500u /* the game answers within a frame; this long without an answer the phone is told "timeout" */
#define POLL_CMD_MS 3u

struct kv {
    char key[4];
    bool is_str;
    long num;
    char str[AUTH_PIN_DIGITS + 12];
};

/* A flat JSON object: {"k":123,"s":"text"}: keys of 1-3 lower-case letters, whole numbers of at most nine digits,
 * strings of letters and digits; no escapes, no nesting, no duplicates, at most 6 keys. Anything else is refused. */
static bool flat_parse(const char *p, size_t n, struct kv *kv, unsigned *count)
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

static const struct kv *kv_get(const struct kv *kv, unsigned count, const char *key)
{
    for (unsigned i = 0; i < count; i++)
        if (strcmp(kv[i].key, key) == 0)
            return &kv[i];
    return NULL;
}

static void reply_json(struct client *c, int code, unsigned flags, uint64_t now, const char *fmt, ...) __attribute__((format(printf, 5, 6)));
static void reply_json(struct client *c, int code, unsigned flags, uint64_t now, const char *fmt, ...)
{
    char body[200];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    queue_whole(c, code, "application/json", body, n < 0 ? 0 : (size_t)n >= sizeof body ? sizeof body - 1 : (size_t)n, flags);
    begin_send(c, now);
}

static const char *act_from_name(const char *name, uint8_t *act)
{
    static const struct { const char *name; uint8_t act; } names[] = {
        {"fight", ACT_FIGHT}, {"bag", ACT_BAG}, {"mon", ACT_MON}, {"run", ACT_RUN},
        {"move", ACT_MOVE}, {"target", ACT_TARGET}, {"back", ACT_BACK},
    };

    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (strcmp(names[i].name, name) == 0) {
            *act = names[i].act;
            return names[i].name;
        }
    }
    return NULL;
}

static void post_pair(struct client *c, const char *body, size_t n, uint64_t now)
{
    struct kv kv[6];
    unsigned count;
    const struct kv *pin;
    struct auth_pair_out out;
    char peer[16];
    enum auth_pair r;

    peer_text(c->peer_be, peer);
    if (!flat_parse(body, n, kv, &count) || count != 1 || (pin = kv_get(kv, count, "pin")) == NULL || !pin->is_str) {
        reply_json(c, 400, 0, now, "{\"v\":2,\"e\":\"json\"}");
        return;
    }
    r = auth_pair(c->peer_be, pin->str, strlen(pin->str), now, &out);
    switch (r) {
    case AUTH_PAIR_OK:
        companion_control_forget(out.slot);
        say("pair ok peer=%s token=#%u live=%u", peer, out.slot, auth_live_tokens());
        reply_json(c, 200, 0, now, "{\"v\":2,\"tok\":\"%s\",\"ttl\":%u}", out.token, (unsigned)out.ttl_s);
        break;
    case AUTH_PAIR_WRONG:
    case AUTH_PAIR_BAD:
        say("pair wrong peer=%s total=%u left=%u", peer, auth_wrong_total(), out.left);
        reply_json(c, 401, 0, now, "{\"v\":2,\"e\":\"pin\",\"left\":%u}", out.left);
        break;
    case AUTH_PAIR_LOCKED:
    case AUTH_PAIR_GLOBAL:
        say("pair %s peer=%s wait=%us total=%u", r == AUTH_PAIR_GLOBAL ? "global-lock" : "peer-lock", peer, out.wait_s, auth_wrong_total());
        reply_json(c, 429, F_RETRY(out.wait_s), now, "{\"v\":2,\"e\":\"locked\",\"wait\":%u}", out.wait_s);
        break;
    case AUTH_PAIR_KILLED:
        say("pair killed peer=%s total=%u; phone control is off until the owner turns it on again", peer, auth_wrong_total());
        companion_control_kill();
        auth_revoke_all();
        reply_json(c, 403, 0, now, "{\"v\":2,\"e\":\"off\"}");
        break;
    case AUTH_PAIR_NOPIN:
        say("pair refused peer=%s: the console has no PIN", peer);
        reply_json(c, 403, 0, now, "{\"v\":2,\"e\":\"off\"}");
        break;
    case AUTH_PAIR_NORNG:
        say("error op=random; no token made");
        reply_json(c, 503, 0, now, "{\"v\":2,\"e\":\"random\"}");
        break;
    }
}

static void post_do(struct client *c, const char *body, size_t n, uint64_t now)
{
    struct kv kv[6];
    unsigned count;
    const struct kv *kn, *kq, *ka, *km, *kt;
    struct companion_cmd cmd;
    uint8_t act = 0;
    int slot;

    slot = c->has_token ? auth_token(c->token, AUTH_TOKEN_CHARS, now) : -1;
    if (slot < 0) {
        reply_json(c, 401, 0, now, "{\"v\":2,\"e\":\"token\"}");
        return;
    }
    if (!auth_command_ok((unsigned)slot, now)) {
        reply_json(c, 429, 0, now, "{\"v\":2,\"e\":\"rate\"}");
        return;
    }
    if (!flat_parse(body, n, kv, &count) || (kn = kv_get(kv, count, "n")) == NULL || (kq = kv_get(kv, count, "q")) == NULL
        || (ka = kv_get(kv, count, "a")) == NULL || kn->is_str || kq->is_str || !ka->is_str || kn->num <= 0
        || kq->num > 65535 || act_from_name(ka->str, &act) == NULL) {
        reply_json(c, 400, 0, now, "{\"v\":2,\"e\":\"json\"}");
        return;
    }
    km = kv_get(kv, count, "m");
    kt = kv_get(kv, count, "t");
    for (unsigned i = 0; i < count; i++) { /* only these keys, and the argument only where the action takes one */
        const char *k = kv[i].key;

        if (strcmp(k, "n") && strcmp(k, "q") && strcmp(k, "a") && strcmp(k, "m") && strcmp(k, "t")) {
            reply_json(c, 400, 0, now, "{\"v\":2,\"e\":\"json\"}");
            return;
        }
    }
    if ((km != NULL && (km->is_str || km->num > 3 || act != ACT_MOVE)) || (kt != NULL && (kt->is_str || kt->num > 3 || act != ACT_TARGET))
        || (act == ACT_MOVE && km == NULL) || (act == ACT_TARGET && kt == NULL)) {
        reply_json(c, 400, 0, now, "{\"v\":2,\"e\":\"json\"}");
        return;
    }
    cmd.ticket = ++s.ticket;
    cmd.n = (uint32_t)kn->num;
    cmd.q = (uint16_t)kq->num;
    cmd.slot = (uint8_t)slot;
    cmd.born_ms = (uint32_t)now;
    cmd.act = act;
    cmd.arg = act == ACT_MOVE ? (uint8_t)km->num : act == ACT_TARGET ? (uint8_t)kt->num : 0;
    if (!companion_ctl_submit(&cmd)) {
        reply_json(c, 503, 0, now, "{\"v\":2,\"e\":\"busy\"}");
        return;
    }
    c->phase = PH_CMD;
    c->ticket = cmd.ticket;
    c->cmd_n = cmd.n;
    c->cmd_ms = now;
}

/* "Forget this phone": the token that asks is revoked, the others stay. */
static void post_unpair(struct client *c, const char *body, size_t n, uint64_t now)
{
    struct kv kv[6];
    unsigned count;
    int slot = c->has_token ? auth_token(c->token, AUTH_TOKEN_CHARS, now) : -1;
    char peer[16];

    if (slot < 0) {
        reply_json(c, 401, 0, now, "{\"v\":2,\"e\":\"token\"}");
        return;
    }
    if (!flat_parse(body, n, kv, &count) || count != 0) {
        reply_json(c, 400, 0, now, "{\"v\":2,\"e\":\"json\"}");
        return;
    }
    auth_revoke((unsigned)slot);
    peer_text(c->peer_be, peer);
    say("unpair peer=%s token=#%d live=%u", peer, slot, auth_live_tokens());
    reply_json(c, 200, 0, now, "{\"v\":2}");
}

/* The whole body is here: pair, command or unpair. */
static void exec_post(struct client *c, uint64_t now)
{
    const char *body = c->req + c->head_len;

    if (c->post == POST_PAIR)
        post_pair(c, body, c->body_need, now);
    else if (c->post == POST_UNPAIR)
        post_unpair(c, body, c->body_need, now);
    else
        post_do(c, body, c->body_need, now);
}

/* A POST to one of the two routes, headers parsed: the checks that need no body, then wait for the body. */
static void begin_post(struct client *c, const struct request *r, enum post_kind kind, uint64_t now)
{
    static const char scheme[] = "http://";

    if (r->origin != NULL) { /* a page of another origin (CSRF): the page of this server sends none or its own */
        if (r->origin_len != sizeof scheme - 1 + r->host_len || memcmp(r->origin, scheme, sizeof scheme - 1) != 0
            || memcmp(r->origin + sizeof scheme - 1, r->host, r->host_len) != 0) {
            reject(c, 403, "origin", 0, now);
            return;
        }
    }
    if (!r->json) {
        reject(c, 415, "bad-request", 0, now);
        return;
    }
    if (r->content_length < 0) {
        reject(c, 411, "bad-request", 0, now);
        return;
    }
    if ((size_t)r->content_length > BODY_MAX || r->head_len + (size_t)r->content_length > REQ_CAP) {
        reject(c, 413, "bad-request", 0, now);
        return;
    }
    c->post = (uint8_t)kind;
    c->head_len = r->head_len;
    c->body_need = (size_t)r->content_length;
    c->has_token = r->token != NULL && r->token_len == AUTH_TOKEN_CHARS;
    if (c->has_token) {
        memcpy(c->token, r->token, AUTH_TOKEN_CHARS);
        c->token[AUTH_TOKEN_CHARS] = '\0';
    }
    c->asked_ms = now;
    if (c->req_len >= c->head_len + c->body_need)
        exec_post(c, now);
    else
        c->phase = PH_BODY;
}

/* Answers held for the game thread. */
static void reap_results(uint64_t now)
{
    struct companion_res res;
    static const char *const names[] = {"?", "ok", "dup", "stale", "busy", "bad"};

    while (companion_ctl_reap(&res)) {
        for (unsigned i = 0; i < COMPANION_MAX_CLIENTS; i++) {
            struct client *c = &s.client[i];

            if (c->phase == PH_CMD && c->ticket == res.ticket) {
                reply_json(c, 200, 0, now, "{\"v\":2,\"n\":%u,\"r\":\"%s\"}", (unsigned)c->cmd_n,
                           res.code < sizeof names / sizeof names[0] ? names[res.code] : "?");
                break;
            }
        }
    }
}

static void route(struct client *c, const struct request *r, uint64_t now)
{
    struct target t;

    if (r->hosts == 0)
        reject(c, 400, "bad-request", 0, now);
    else if (!host_allowed(r))
        reject(c, 403, "host", 0, now);
    else if (!r->get && r->post && companion_control_enabled() && path_is(r->path, r->path_len, "/api/pair"))
        begin_post(c, r, POST_PAIR, now);
    else if (!r->get && r->post && companion_control_enabled() && path_is(r->path, r->path_len, "/api/do"))
        begin_post(c, r, POST_DO, now);
    else if (!r->get && r->post && companion_control_enabled() && path_is(r->path, r->path_len, "/api/unpair"))
        begin_post(c, r, POST_UNPAIR, now);
    else if (!r->get)
        reject(c, 405, "method", F_ALLOW_GET, now);
    else if (!resolve(r->path, r->path_len, &t)) {
        char what[48];

        log_word(what, sizeof what, r->path, r->path_len);
        reject_what(c, 404, "path", what, 0, now);
    }
    else
        serve(c, &t, now);
}

static void read_headers(struct client *c, uint64_t now)
{
    struct request r;
    ssize_t n = recv(c->fd, c->req + c->req_len, REQ_CAP - c->req_len, 0);

    if (n == 0) { /* gave up before asking */
        drop(c, "eof");
        return;
    }
    if (n < 0) {
        if (!would_block(errno))
            fault(c, "recv", errno, "error", now);
        return;
    }
    c->req_len += (size_t)n;
    switch (http_parse(c->req, c->req_len, &r)) {
    case PARSE_MORE: break;
    case PARSE_OK: route(c, &r, now); break;
    case PARSE_LINE: reject(c, 414, "bad-request", 0, now); break;
    case PARSE_HEADERS: reject(c, 431, "bad-request", 0, now); break;
    case PARSE_BAD: reject(c, 400, "bad-request", 0, now); break;
    }
}

static void read_body(struct client *c, uint64_t now)
{
    ssize_t n = recv(c->fd, c->req + c->req_len, REQ_CAP - c->req_len, 0);

    if (n == 0) {
        drop(c, "eof");
        return;
    }
    if (n < 0) {
        if (!would_block(errno))
            fault(c, "recv", errno, "error", now);
        return;
    }
    c->req_len += (size_t)n;
    if (c->req_len >= c->head_len + c->body_need)
        exec_post(c, now);
}

/* The page sends nothing after its request; an event stream reads only to
 * notice the peer leaving. */
static void read_stream(struct client *c, uint64_t now)
{
    uint8_t scratch[512];
    ssize_t n = recv(c->fd, scratch, sizeof scratch, 0);

    if (n == 0)
        drop(c, "eof");
    else if (n < 0 && !would_block(errno))
        fault(c, "recv", errno, "error", now);
}

static void stream_pump(struct client *c, uint64_t now)
{
    if (!pending(c)) {
        if (s.view.seq != c->last_seq) { /* a slow client skips versions: only the newest is ever queued */
            queue_reset(c);
            append_event(c, &s.view);
            c->last_seq = s.view.seq;
            c->pinging = false;
            c->progress_ms = now;
            c->ping_ms = now + PING_MS;
            c->served++;
            BUMP(events);
        } else if (now >= c->ping_ms) {
            /* A comment line (the test client and dead-peer detection see a ping) in the same block as a named
             * event, so the page sees a heartbeat too: EventSource ignores comments, not "hb". */
            static const char ping[] = ": ping\nevent: hb\ndata: 1\n\n";

            queue_reset(c);
            memcpy(c->out, ping, sizeof ping - 1);
            c->out_len = sizeof ping - 1;
            c->pinging = true;
            c->progress_ms = now;
            c->ping_ms = now + PING_MS;
        }
    }
    if (pending(c))
        flush(c, now);
}

static void client_event(struct client *c, short rev, uint64_t now)
{
    switch (c->phase) {
    case PH_HEADERS:
        read_headers(c, now);
        break;
    case PH_HOLD:
    case PH_CMD:
        if (rev & (POLLERR | POLLHUP | POLLNVAL))
            drop(c, (rev & POLLERR) ? "error" : "eof");
        break;
    case PH_BODY:
        read_body(c, now);
        break;
    case PH_SEND:
        flush(c, now);
        break;
    case PH_STREAM:
        if (rev & (POLLIN | POLLERR | POLLHUP | POLLNVAL))
            read_stream(c, now);
        if (c->fd >= 0 && (rev & POLLOUT))
            flush(c, now);
        break;
    case PH_FREE:
        break;
    }
}

/* What does not wait for a socket event: deadlines, held requests, pushes. */
static void client_tick(struct client *c, uint64_t now)
{
    switch (c->phase) {
    case PH_HEADERS:
        if (now - c->born_ms >= HEADER_MS)
            reject(c, 408, "timeout", 0, now);
        break;
    case PH_HOLD:
        if (fresh(c, now)) {
            if (c->want_stream)
                answer_events(c, now);
            else
                answer_state(c, now);
        }
        break;
    case PH_STREAM:
        stream_pump(c, now);
        break;
    case PH_BODY:
        if (now - c->born_ms >= HEADER_MS)
            reject(c, 408, "timeout", 0, now);
        break;
    case PH_CMD:
        if (now - c->cmd_ms >= CMD_WAIT_MS) /* the game did not answer: the phone may resend the same n and learn */
            reply_json(c, 200, 0, now, "{\"v\":2,\"n\":%u,\"r\":\"timeout\"}", (unsigned)c->cmd_n);
        break;
    case PH_SEND:
    case PH_FREE:
        break;
    }
    if (c->fd >= 0 && (c->phase == PH_SEND || c->phase == PH_STREAM) && pending(c) && now - c->progress_ms >= STALL_MS)
        drop(c, "stalled");
}

static void intake(int fd, uint32_t peer_be, uint64_t now)
{
    int one = 1;
    struct client *c = NULL;

    if (fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK) < 0) {
        BUMP(errors);
        close(fd);
        return;
    }
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); /* small events: no waiting for an ACK */
    if (!peer_trusted(peer_be)) {
        refuse(fd, peer_be, 403, "subnet", now);
        return;
    }
    for (unsigned i = 0; i < COMPANION_MAX_CLIENTS && c == NULL; i++)
        if (s.client[i].phase == PH_FREE)
            c = &s.client[i];
    if (c == NULL) {
        refuse(fd, peer_be, 503, "full", now);
        return;
    }
    memset(c, 0, offsetof(struct client, req));
    c->fd = fd;
    c->phase = PH_HEADERS;
    c->peer_be = peer_be;
    c->born_ms = now;
    c->last_seq = NONE_SEQ;
}

static void drain_lingering(struct lingering *l, uint64_t now)
{
    uint8_t scratch[2048];

    for (unsigned i = 0; i < 4; i++) {
        ssize_t n = recv(l->fd, scratch, sizeof scratch, 0);

        if (n > 0)
            continue;
        if (n < 0 && would_block(errno))
            break;
        l->until_ms = now; /* EOF or an error: the peer is done */
        break;
    }
}

static void close_connections(const char *reason)
{
    for (unsigned i = 0; i < COMPANION_MAX_CLIENTS; i++)
        if (s.client[i].phase != PH_FREE)
            drop(&s.client[i], reason);
    for (unsigned i = 0; i < LINGER_SLOTS; i++) {
        if (s.lingering[i].fd >= 0)
            close(s.lingering[i].fd);
        s.lingering[i].fd = -1;
    }
}

/* ---- the listener and the console's address -------------------------------- */

static void close_listener(void)
{
    if (s.listen_fd >= 0)
        close(s.listen_fd);
    s.listen_fd = -1;
}

static int bind_port(unsigned port, int *err)
{
    struct sockaddr_in addr;
    int one = 1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd < 0) {
        *err = errno;
        return -1;
    }
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(fd, LISTEN_BACKLOG) < 0 ||
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK) < 0) {
        *err = errno;
        close(fd);
        return -1;
    }
    return fd;
}

/* Port, port+1, ... (port 0: whatever the system picks). */
static bool open_listener(uint64_t now)
{
    const unsigned first = s.cfg->port;
    const unsigned tries = first == 0 || s.cfg->port_tries == 0 ? 1u : s.cfg->port_tries;
    struct sockaddr_in addr;
    socklen_t size = sizeof addr;
    int err = 0, fd = -1;
    unsigned i;

    for (i = 0; i < tries && first + i <= 65535u && fd < 0; i++)
        fd = bind_port(first + i, &err);
    if (fd < 0) {
        BUMP(errors);
        if (gate_open(&s.bind, now))
            say("error op=bind errno=%d; no port to listen on from %u, retrying", err, first);
        return false;
    }
    if (getsockname(fd, (struct sockaddr *)&addr, &size) < 0) {
        BUMP(errors);
        say("error op=getsockname errno=%d; retrying", errno);
        close(fd);
        return false;
    }
    s.listen_fd = fd;
    atomic_store_explicit(&pub.port, ntohs(addr.sin_port), memory_order_relaxed);
    say("listening 0.0.0.0:%u", (unsigned)ntohs(addr.sin_port));
    return true;
}

/* An error on the listener: nothing can be trusted, so every connection goes
 * and a new listener is bound after a short pause. */
static void fail_listener(const char *op, int err, uint64_t now)
{
    BUMP(errors);
    close_connections("server");
    close_listener();
    s.note = NOTE_ERROR;
    s.note_op = op;
    s.note_errno = err;
    s.next_open_ms = now + REBUILD_MS;
}

static void listener_step(uint64_t now)
{
    if (s.listen_fd >= 0 || !s.have_ip || now < s.next_open_ms)
        return;
    if (!open_listener(now)) {
        s.next_open_ms = now + BIND_RETRY_MS;
        return;
    }
    if (s.ever_listened) {
        uint64_t n = BUMP(rebuilds) + 1;

        if (s.note == NOTE_ADDRESS)
            say("address changed; listener rebuilt");
        else
            say("error op=%s errno=%d; listener rebuilt (n=%llu)", s.note_op, s.note_errno, (unsigned long long)n);
    }
    s.note = NOTE_NONE;
    s.ever_listened = true;
}

static unsigned prefix_length(uint32_t mask_be)
{
    uint32_t m = ntohl(mask_be);
    unsigned n = 0;

    for (; m & 0x80000000u; m <<= 1)
        n++;
    return n;
}

/* Polled every ADDRESS_MS; the applet's state is logged on the way. */
static void address_step(uint64_t now)
{
    uint32_t ip = 0, mask = 0;
    bool have;

    if (now < s.next_addr_ms)
        return;
    s.next_addr_ms = now + ADDRESS_MS;
    companion_os_watch(log_line);
    have = companion_os_address(&ip, &mask) == 0 && ip != 0;
    if (!have)
        ip = mask = 0;
    if (s.addr_seen && have == s.have_ip && ip == s.ip_be && mask == s.mask_be)
        return;
    {
        const bool moved = !s.addr_seen || have != s.have_ip || ip != s.ip_be;

        s.addr_seen = true;
        s.have_ip = have;
        s.ip_be = ip;
        s.mask_be = mask;
        if (have) {
            peer_text(ip, s.ip_text);
            say("address %s/%u", s.ip_text, prefix_length(mask));
        } else {
            s.ip_text[0] = '\0';
            say("address none");
        }
        atomic_store_explicit(&pub.ip_be, ip, memory_order_relaxed);
        if (!moved)
            return; /* only the mask: the listener and its clients stay */
    }
    close_connections("server");
    close_listener();
    s.note = NOTE_ADDRESS;
    s.next_open_ms = 0;
}

/* ---- the loop -------------------------------------------------------------- */

enum ref_kind { REF_LISTEN, REF_CLIENT, REF_LINGER };

static void publish_status(void)
{
    enum companion_net_state st = !s.have_ip ? COMPANION_NET_NO_NETWORK
                                  : s.listen_fd >= 0 ? COMPANION_NET_LISTENING
                                                     : COMPANION_NET_STARTING;

    if (st != COMPANION_NET_LISTENING)
        atomic_store_explicit(&pub.port, 0, memory_order_relaxed);
    atomic_store_explicit(&pub.clients, client_count(), memory_order_relaxed);
    atomic_store_explicit(&pub.state, st, memory_order_relaxed);
}

/* Sockets this server has open now: the listener, its clients, the finished connections that linger. */
static unsigned open_sockets(void)
{
    unsigned n = s.listen_fd >= 0 ? 1u : 0u;

    for (unsigned i = 0; i < COMPANION_MAX_CLIENTS; i++)
        n += s.client[i].phase != PH_FREE;
    for (unsigned i = 0; i < LINGER_SLOTS; i++)
        n += s.lingering[i].fd >= 0;
    return n;
}

static void note_peak(void)
{
    unsigned n = open_sockets();

    if (n > s.stats_peak)
        s.stats_peak = n;
}

static void stats_step(uint64_t now)
{
    uint64_t requests, events;
    int percent = 0;
    bool charging = false;

    if (now < s.next_stats_ms)
        return;
    s.next_stats_ms = now + STATS_MS;
    requests = LOAD(requests);
    events = LOAD(events);
    if (companion_os_battery(&percent, &charging) == 0)
        say("stats 60s: requests=%llu events=%llu accepts=%llu clients=%u peak_sockets=%u/%u build_us_max=%u battery=%d%% charging=%d",
            (unsigned long long)(requests - s.stats_requests), (unsigned long long)(events - s.stats_events),
            (unsigned long long)s.stats_accepts, client_count(), s.stats_peak, COMPANION_SOCKET_BUDGET,
            (unsigned)companion_mailbox_take_build_max(), percent, charging ? 1 : 0);
    else
        say("stats 60s: requests=%llu events=%llu accepts=%llu clients=%u peak_sockets=%u/%u build_us_max=%u battery=n/a charging=n/a",
            (unsigned long long)(requests - s.stats_requests), (unsigned long long)(events - s.stats_events),
            (unsigned long long)s.stats_accepts, client_count(), s.stats_peak, COMPANION_SOCKET_BUDGET,
            (unsigned)companion_mailbox_take_build_max());
    s.stats_requests = requests;
    s.stats_events = events;
    s.stats_accepts = 0;
    s.stats_peak = open_sockets();
}

/* One pass: wait for events (at most the shortest wait anything needs), then
 * serve them. */
static void serve_once(void)
{
    static struct pollfd pfd[1 + COMPANION_MAX_CLIENTS + LINGER_SLOTS];
    static struct { enum ref_kind kind; unsigned idx; } ref[1 + COMPANION_MAX_CLIENTS + LINGER_SLOTS];
    unsigned n = 0, wait = POLL_IDLE_MS;
    bool streaming = false, holding = false, commanding = false;
    uint64_t now;
    int r, err;

    pfd[n] = (struct pollfd){.fd = s.listen_fd, .events = POLLIN};
    ref[n++].kind = REF_LISTEN;
    for (unsigned i = 0; i < COMPANION_MAX_CLIENTS; i++) {
        const struct client *c = &s.client[i];
        short ev = 0;

        if (c->phase == PH_FREE)
            continue;
        if (c->phase == PH_HEADERS || c->phase == PH_BODY)
            ev = POLLIN;
        else if (c->phase == PH_SEND)
            ev = POLLOUT;
        else if (c->phase == PH_STREAM)
            ev = (short)(POLLIN | (pending(c) ? POLLOUT : 0));
        streaming |= c->phase == PH_STREAM;
        holding |= c->phase == PH_HOLD;
        commanding |= c->phase == PH_CMD;
        pfd[n] = (struct pollfd){.fd = c->fd, .events = ev};
        ref[n].kind = REF_CLIENT;
        ref[n++].idx = i;
    }
    for (unsigned i = 0; i < LINGER_SLOTS; i++) {
        if (s.lingering[i].fd < 0)
            continue;
        pfd[n] = (struct pollfd){.fd = s.lingering[i].fd, .events = POLLIN};
        ref[n].kind = REF_LINGER;
        ref[n++].idx = i;
    }
    if (streaming)
        wait = POLL_STREAM_MS;
    if (holding)
        wait = POLL_HOLD_MS;
    if (commanding)
        wait = POLL_CMD_MS;
    r = poll(pfd, n, (int)wait);
    err = errno;
    now = now_ms();
    if (r < 0 && err != EINTR) {
        fail_listener("poll", err, now);
        return;
    }
    /* The sample time first, then the text: a held request that sees a sample
     * after its arrival then also sees the snapshot that sample published. */
    s.sampled_ms = companion_mailbox_sampled_ms();
    s.view = current_view();
    reap_results(now);
    if (auth_sync())
        say("pin: a new PIN is in force; every token and every lockout is gone");
    if (s.control_was && !companion_control_enabled()) {
        auth_revoke_all();
        say("control off: every token revoked");
    }
    s.control_was = companion_control_enabled();
    if (streaming)
        companion_mailbox_note_demand(now);
    if (r > 0 && pfd[0].revents) {
        if (pfd[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            int soerr = 0;
            socklen_t size = sizeof soerr;

            getsockopt(s.listen_fd, SOL_SOCKET, SO_ERROR, &soerr, &size);
            fail_listener("poll", soerr, now);
            return;
        }
        for (unsigned i = 0; i < ACCEPT_BURST; i++) {
            struct sockaddr_in peer;
            socklen_t size = sizeof peer;
            int fd = accept(s.listen_fd, (struct sockaddr *)&peer, &size);

            if (fd < 0) {
                if (errno == ECONNABORTED || errno == EPROTO || would_block(errno))
                    break;
                fail_listener("accept", errno, now);
                return;
            }
            s.stats_accepts++;
            intake(fd, peer.sin_addr.s_addr, now);
            note_peak();
        }
    }
    for (unsigned i = 1; r > 0 && i < n; i++) {
        if (pfd[i].revents == 0)
            continue;
        if (ref[i].kind == REF_CLIENT)
            client_event(&s.client[ref[i].idx], pfd[i].revents, now);
        else
            drain_lingering(&s.lingering[ref[i].idx], now);
    }
    for (unsigned i = 0; i < COMPANION_MAX_CLIENTS; i++)
        if (s.client[i].phase != PH_FREE)
            client_tick(&s.client[i], now);
    for (unsigned i = 0; i < LINGER_SLOTS; i++) {
        if (s.lingering[i].fd >= 0 && now >= s.lingering[i].until_ms) {
            close(s.lingering[i].fd);
            s.lingering[i].fd = -1;
        }
    }
}

static void reset_state(const struct companion_net_cfg *cfg)
{
    memset(&s, 0, sizeof s);
    s.cfg = cfg;
    s.listen_fd = -1;
    s.view = (struct view){0, builtin_json, sizeof builtin_json - 1};
    for (unsigned i = 0; i < COMPANION_MAX_CLIENTS; i++)
        s.client[i].fd = -1;
    for (unsigned i = 0; i < LINGER_SLOTS; i++)
        s.lingering[i].fd = -1;
    s.plain.left = s.stream.left = s.reject.left = s.fault.left = s.bind.left = LOG_FIRST;
}

void companion_net_main(const struct companion_net_cfg *cfg)
{
    uint64_t now;

    reset_state(cfg);
    now = now_ms();
    s.started_ms = now;
    s.next_stats_ms = now + STATS_MS;
    auth_init(NULL, companion_os_random);
    if (companion_os_net_up(log_line) != 0) {
        /* Nothing can be served and waiting does not fix it: say so and idle until stopped. */
        atomic_store_explicit(&pub.state, COMPANION_NET_NO_NETWORK, memory_order_relaxed);
        while (!atomic_load_explicit(&pub.stop, memory_order_relaxed))
            companion_os_sleep_ms(IDLE_SLEEP_MS);
    } else {
        while (!atomic_load_explicit(&pub.stop, memory_order_relaxed)) {
            now = now_ms();
            address_step(now);
            listener_step(now);
            publish_status();
            if (s.listen_fd >= 0)
                serve_once();
            else
                companion_os_sleep_ms(IDLE_SLEEP_MS);
            now = now_ms();
            stats_step(now);
            publish_status();
        }
        close_connections("server");
        close_listener();
        companion_os_net_down();
    }
    say("stopped: %llu served, %llu errors, %llu rebuilds", (unsigned long long)LOAD(requests),
        (unsigned long long)LOAD(errors), (unsigned long long)LOAD(rebuilds));
    atomic_store_explicit(&pub.clients, 0, memory_order_relaxed);
    atomic_store_explicit(&pub.port, 0, memory_order_relaxed);
    atomic_store_explicit(&pub.ip_be, 0, memory_order_relaxed);
    atomic_store_explicit(&pub.state, COMPANION_NET_STOPPED, memory_order_relaxed);
}

/* ---- any thread ------------------------------------------------------------ */

void companion_net_status(struct companion_net_status *out)
{
    out->state = (enum companion_net_state)atomic_load_explicit(&pub.state, memory_order_relaxed);
    out->ip_be = (uint32_t)LOAD(ip_be);
    out->port = (uint16_t)LOAD(port);
    out->clients = LOAD(clients);
    out->requests = LOAD(requests);
    out->events = LOAD(events);
    out->errors = LOAD(errors);
    out->rebuilds = LOAD(rebuilds);
}

void companion_net_prepare(void)
{
    atomic_store(&pub.stop, false);
    atomic_store(&pub.ip_be, 0);
    atomic_store(&pub.port, 0);
    atomic_store(&pub.clients, 0);
    atomic_store(&pub.requests, 0);
    atomic_store(&pub.events, 0);
    atomic_store(&pub.errors, 0);
    atomic_store(&pub.rebuilds, 0);
    atomic_store(&pub.state, COMPANION_NET_STARTING);
}

void companion_net_request_stop(void)
{
    atomic_store(&pub.stop, true);
}
