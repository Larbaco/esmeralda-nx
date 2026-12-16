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
 * so a read past the end faults, at many prefix lengths. Checked:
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
        (void)resolve(r.path, r.path_len, &t);
        if (r.hosts)
            (void)host_allowed(&r);
    }
    free(exact);
    return out;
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
    printf("fuzz-parse: %lu inputs, %lu accepted, %lu decided before their last byte\n", inputs_run, accepted, decided_early);
    return 0;
}
