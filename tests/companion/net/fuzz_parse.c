/*
 * fuzz_parse.c: the request parser and the route and Host checks of
 * companion_net.c, in this process, under ASan and UBSan. It includes the
 * server's source so the static functions are reachable.
 *
 * usage: fuzz-parse [INPUTS [SEED]]
 *
 * Inputs are random bytes and mutations of valid requests (flipped bytes,
 * inserted CR, LF, NUL, space and colon, cut spans, duplicated lines, long
 * fields, junk at the end). Each is parsed from an exactly sized heap block,
 * so a read past the end faults, at many prefix lengths. The request templates include the POSTs of phone control
 * (docs/COMPANION.md, "The routes of phone control"), and a second pass fuzzes the flat JSON parser of their bodies. Checked:
 *   - a verdict, once it is not "need more", never changes as more bytes
 *     arrive (and an accepted request keeps its path and Host);
 *   - an accepted request has a path that starts with '/', inside the input,
 *     at most one Host, and a request line and header block within the limits.
 */
#include "../../../platform/companion_net.c"

#include <stdlib.h>

static uint64_t rng = 88172645463325252ull;

static uint32_t rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return (uint32_t)(rng >> 16);
}

static unsigned pick(unsigned n)
{
    return rnd() % n;
}

static unsigned long inputs_run, accepted, decided_early;

static const char *templates[] = {
    "GET /api/state HTTP/1.1\r\nHost: 192.0.2.10:8765\r\nAccept: */*\r\nUser-Agent: x\r\n\r\n",
    "GET /api/events HTTP/1.1\r\nHost: localhost\r\nAccept: text/event-stream\r\nCache-Control: no-cache\r\n\r\n",
    "GET / HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n",
    "POST /api/state?x=1 HTTP/1.1\r\nHost: 192.0.2.10\r\nContent-Length: 4\r\n\r\nabcd",
    "GET /api/icon/17 HTTP/1.1\r\nhost:   192.0.2.10  \r\nX-A: b\r\n\r\n",
    "GET /app.js HTTP/1.1\r\nHost: 192.0.2.10\r\n\r\n",
    "POST /api/pair HTTP/1.1\r\nHost: 192.0.2.10:8765\r\nOrigin: http://192.0.2.10:8765\r\nContent-Type: application/json\r\n"
    "Content-Length: 16\r\n\r\n{\"pin\":\"482916\"}",
    "POST /api/do HTTP/1.1\r\nhost: 192.0.2.10\r\nX-Companion-Token: ABCDEFGHIJKLMNOPQRSTUVWXYZ\r\n"
    "content-type: application/json; charset=utf-8\r\nContent-length: 38\r\n\r\n{\"n\":7,\"q\":412,\"a\":\"move\",\"m\":2}",
    "POST /api/unpair HTTP/1.0\r\nHost: localhost\r\nX-Companion-Token: ABCDEFGHIJKLMNOPQRSTUVWXYZ\r\nContent-Type: application/json\r\n"
    "Content-Length: 2\r\n\r\n{}",
};
static const char interesting[] = "\r\n\0 :?#/%.\t\x7f\xff";

static size_t make_input(uint8_t *out, size_t cap)
{
    size_t n = 0;

    if (pick(5) == 0) { /* random bytes, text-leaning */
        n = pick(4000);
        for (size_t i = 0; i < n; i++)
            out[i] = pick(3) == 0 ? (uint8_t)interesting[pick(sizeof interesting - 1)] : (uint8_t)(pick(2) ? 32 + pick(95) : pick(256));
        return n;
    }
    {
        const char *t = templates[pick(sizeof templates / sizeof *templates)];

        n = strlen(t);
        memcpy(out, t, n);
    }
    for (unsigned k = 1 + pick(5); k > 0; k--) {
        size_t at = n ? pick((unsigned)n) : 0;

        switch (pick(7)) {
        case 0: if (n) out[at] = (uint8_t)pick(256); break;
        case 1: if (n + 1 < cap) { memmove(out + at + 1, out + at, n - at); out[at] = (uint8_t)interesting[pick(sizeof interesting - 1)]; n++; } break;
        case 2: if (n) { size_t cut = 1 + pick(16); if (cut > n - at) cut = n - at; memmove(out + at, out + at + cut, n - at - cut); n -= cut; } break;
        case 3: { size_t len = 1 + pick(40); if (len > n - at) len = n - at; if (n + len < cap) { memmove(out + at + len, out + at, n - at); memcpy(out + at, out + at + len, len); n += len; } } break;
        case 4: { size_t len = 900 + pick(1400); if (n + len < cap) { memmove(out + at + len, out + at, n - at); memset(out + at, 'a' + (int)pick(26), len); n += len; } } break;
        case 5: { size_t len = 1 + pick(300); while (len-- && n + 1 < cap) out[n++] = (uint8_t)pick(256); } break;
        default: if (n) n = at; break; /* truncate */
        }
    }
    return n;
}

struct verdict {
    enum parse v;
    size_t path_off, path_len, host_off, host_len;
    bool get;
};

static struct verdict parse_exact(const uint8_t *in, size_t len)
{
    char *exact = malloc(len ? len : 1);
    struct request r;
    struct target t;
    struct verdict out = {0};

    memcpy(exact, in, len);
    out.v = http_parse(exact, len, &r);
    if (out.v == PARSE_OK) {
        if (exact[0] < 'A' || exact[0] > 'Z' || r.path < exact || r.path + r.path_len > exact + len || r.path_len == 0 || r.path[0] != '/' ||
            r.hosts > 1 ||
            (r.hosts == 1 && (r.host < exact || r.host + r.host_len > exact + len))) {
            fprintf(stderr, "fuzz-parse: bad request fields for a %zu byte input\n", len);
            abort();
        }
        out.path_off = (size_t)(r.path - exact);
        out.path_len = r.path_len;
        out.host_off = r.hosts ? (size_t)(r.host - exact) : 0;
        out.host_len = r.host_len;
        out.get = r.get;
        if ((r.token != NULL && (r.token < exact || r.token + r.token_len > exact + len)) ||
            (r.origin != NULL && (r.origin < exact || r.origin + r.origin_len > exact + len)) || r.content_length < -2 ||
            r.head_len > len || r.head_len == 0) {
            fprintf(stderr, "fuzz-parse: bad POST fields for a %zu byte input\n", len);
            abort();
        }
        (void)resolve(r.path, r.path_len, &t);
        if (r.hosts)
            (void)host_allowed(&r);
    }
    free(exact);
    return out;
}

/* ---- the flat JSON parser of the POST bodies ---- */

static const char *bodies[] = {
    "{\"pin\":\"482916\"}",
    "{\"n\":7,\"q\":412,\"a\":\"move\",\"m\":2}",
    "{\"n\":123456789,\"q\":65535,\"a\":\"target\",\"t\":3}",
    "{ \"n\" : 1 , \"q\" : 0 , \"a\" : \"fight\" }\r\n",
    "{}",
    "{\"a\":\"b\",\"c\":\"d\",\"e\":1,\"f\":2,\"g\":3,\"h\":4}",
};

static unsigned long flat_run, flat_accepted;

static bool flat_ws(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void flat_check(const char *in, size_t len)
{
    struct kv kv[8];
    unsigned count = 99, first = 0;
    char *exact;
    bool prefix_ok = false;
    size_t first_at = 0;

    exact = malloc(len ? len : 1);
    memcpy(exact, in, len);
    for (size_t k = 0; k <= len; k++) {
        char *cut = malloc(k ? k : 1);
        bool ok;

        memcpy(cut, exact, k);
        ok = flat_parse(cut, k, kv, &count);
        if (ok) {
            if (count > 6) {
                fprintf(stderr, "fuzz-parse: flat_parse took %u keys\n", count);
                abort();
            }
            for (unsigned i = 0; i < count; i++) {
                size_t n = strlen(kv[i].key);

                if (n < 1 || n > 3 || strspn(kv[i].key, "abcdefghijklmnopqrstuvwxyz") != n || (kv[i].is_str && strlen(kv[i].str) >= sizeof kv[i].str) ||
                    (!kv[i].is_str && (kv[i].num < 0 || kv[i].num > 999999999))) {
                    fprintf(stderr, "fuzz-parse: flat_parse accepted a bad pair\n");
                    abort();
                }
                for (unsigned j = 0; j < i; j++)
                    if (strcmp(kv[i].key, kv[j].key) == 0) {
                        fprintf(stderr, "fuzz-parse: flat_parse accepted a duplicate key\n");
                        abort();
                    }
            }
            if (!prefix_ok) {
                prefix_ok = true;
                first_at = k;
                first = count;
            } else if (count != first) {
                fprintf(stderr, "fuzz-parse: the verdict on a body changed with its trailing bytes\n");
                abort();
            }
        } else if (prefix_ok) { /* once complete, only white space may follow */
            bool tail_ws = true;

            for (size_t i = first_at; i < k; i++)
                tail_ws = tail_ws && flat_ws(exact[i]);
            if (tail_ws) {
                fprintf(stderr, "fuzz-parse: a body was complete at %zu bytes and not at %zu, with only white space between\n", first_at, k);
                abort();
            }
        }
        free(cut);
    }
    flat_accepted += prefix_ok;
    free(exact);
}

static void fuzz_flat(unsigned long count)
{
    static uint8_t in[512];

    for (unsigned long i = 0; i < count; i++) {
        size_t n;

        if (pick(6) == 0) { /* JSON-shaped soup */
            static const char soup[] = "{}[]\":,0123456789abcxyzAZ \t\r\n\\-.eE\0\xff";

            n = pick(60);
            for (size_t k = 0; k < n; k++)
                in[k] = (uint8_t)soup[pick(sizeof soup - 1)];
        } else {
            const char *t = bodies[pick(sizeof bodies / sizeof *bodies)];

            n = strlen(t);
            memcpy(in, t, n);
            for (unsigned m = pick(4); m > 0; m--) {
                size_t at = n ? pick((unsigned)n) : 0;

                switch (pick(5)) {
                case 0: if (n) in[at] = (uint8_t)pick(256); break;
                case 1: if (n + 1 < sizeof in) { memmove(in + at + 1, in + at, n - at); in[at] = (uint8_t)"{}\":,0 9a-\\\x00"[pick(11)]; n++; } break;
                case 2: if (n) { memmove(in + at, in + at + 1, n - at - 1); n--; } break;
                case 3: if (n + 20 < sizeof in) { memmove(in + at + 10, in + at, n - at); memset(in + at, '0' + (int)pick(10), 10); n += 10; } break;
                default: n = at; break;
                }
            }
        }
        flat_run++;
        flat_check((const char *)in, n);
    }
}

int main(int argc, char **argv)
{
    unsigned long count = argc > 1 ? strtoul(argv[1], NULL, 10) : 200000;
    static uint8_t in[8192];

    if (argc > 2)
        rng ^= strtoull(argv[2], NULL, 10) * 0x9E3779B97F4A7C15ull;
    strcpy(s.ip_text, "192.0.2.10");
    for (unsigned long i = 0; i < count; i++) {
        size_t len = make_input(in, sizeof in), step;
        struct verdict first = {PARSE_MORE};
        size_t first_at = 0;

        if (len > 3072)
            len = 3072; /* the server's buffer */
        inputs_run++;
        for (size_t k = 0; k <= len; k += step) {
            struct verdict v = parse_exact(in, k);

            step = k < 80 ? 1 : 1 + pick(23);
            if (k + step > len && k != len)
                step = len - k;
            if (first.v == PARSE_MORE) {
                if (v.v != PARSE_MORE) {
                    first = v;
                    first_at = k;
                }
            } else if (v.v != first.v || (v.v == PARSE_OK && (v.path_off != first.path_off || v.path_len != first.path_len ||
                                                              v.host_off != first.host_off || v.host_len != first.host_len || v.get != first.get))) {
                fprintf(stderr, "fuzz-parse: the verdict changed from %d at %zu bytes to %d at %zu (input %lu)\n", first.v, first_at, v.v, k, i);
                return 1;
            }
            if (step == 0)
                break;
        }
        accepted += first.v == PARSE_OK;
        decided_early += first.v != PARSE_MORE && first_at < len;
    }
    fuzz_flat(count);
    printf("fuzz-parse: %lu inputs, %lu accepted, %lu decided before their last byte; %lu POST bodies, %lu accepted\n", inputs_run, accepted,
           decided_early, flat_run, flat_accepted);
    return 0;
}
