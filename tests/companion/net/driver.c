/*
 * driver.c: a fake game around the real server thread, for tests/companion/net.sh.
 *
 * The main thread plays the game thread as platform/companion.c does: while a
 * client has asked in the last --demand-ms it builds a snapshot every
 * --sample-ms, publishes it when its text changed and notes the sample. It
 * reads one-line commands on stdin and answers on stdout; the server's log
 * goes to stderr, "companion: " in front, as on the host build.
 *
 * Options: --port N --tries N --sample-ms N --demand-ms N --tick-ms N (the
 * fake game state changes every N ms; 0: never) --stamp (the snapshot carries
 * the time it was built) --pad N (bytes of padding in each snapshot)
 * --no-sample (the game thread never samples).
 * Commands: status | pause | resume | set KEY VALUE | kill-listener |
 * mallocs | halt | restart | stop. (set chop N makes the server's writes short.)
 * Phone control (v2, control_stub.c): pin DDDDDD|none (the game thread publishes the PIN) | control on|off |
 * ctlmode ok|dup|stale|busy|bad|hold | ctl (what the server handed over). COMPANION_FAKE_CONTROL=1 and
 * COMPANION_FAKE_PIN=DDDDDD in the environment start with control on and that PIN.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "companion_auth.h"
#include "companion_mailbox.h"
#include "companion_net.h"
#include "companion_os.h"
#include "control_stub.h"

static struct {
    unsigned port, tries, sample_ms, demand_ms, tick_ms, pad;
    bool stamp, no_sample, paused;
    uint64_t start_ms, samples;
    uint32_t seq;
    char last_body[COMPANION_JSON_MAX + 1];
} g = {.tries = 10, .sample_ms = 100, .demand_ms = 5000, .tick_ms = 100};

static struct companion_net_cfg cfg;
static __thread bool in_server;
static atomic_ulong allocs;
static atomic_uint chop; /* "set chop N": the server's send() takes at most N bytes, or none at all */
static bool running;

/* ld --wrap=send: the server's writes come back short or with EAGAIN the way a full
 * socket buffer returns them, which loopback hardly ever does for a message this small. */
ssize_t __real_send(int fd, const void *buf, size_t n, int flags);
ssize_t __wrap_send(int fd, const void *buf, size_t n, int flags)
{
    static __thread uint32_t x = 2463534242u;
    unsigned limit = atomic_load(&chop);

    if (limit != 0 && in_server) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        if (x % 4 == 0) {
            errno = EAGAIN;
            return -1;
        }
        if (n > limit)
            n = 1 + x % limit;
    }
    return __real_send(fd, buf, n, flags);
}

#ifdef COUNT_ALLOC
/* The sockets the server thread has open: socket(), accept() and close() are wrapped, so a test can ask how many it ever
 * had at once (the console's socket budget, companion_net.h). */
static atomic_int open_socks, peak_socks;
static atomic_bool is_sock[4096];
static void sock_opened(int fd)
{
    if (fd >= 0 && fd < 4096 && in_server && !atomic_exchange(&is_sock[fd], true)) {
        int n = atomic_fetch_add(&open_socks, 1) + 1, old = atomic_load(&peak_socks);

        while (n > old && !atomic_compare_exchange_weak(&peak_socks, &old, n))
            ;
    }
}
int __real_socket(int, int, int);
int __wrap_socket(int domain, int type, int protocol)
{
    int fd = __real_socket(domain, type, protocol);

    sock_opened(fd);
    return fd;
}
int __real_accept(int, struct sockaddr *, socklen_t *);
int __wrap_accept(int fd, struct sockaddr *addr, socklen_t *len)
{
    int c = __real_accept(fd, addr, len);

    sock_opened(c);
    return c;
}
int __real_close(int);
int __wrap_close(int fd)
{
    if (fd >= 0 && fd < 4096 && atomic_exchange(&is_sock[fd], false))
        atomic_fetch_sub(&open_socks, 1);
    return __real_close(fd);
}

/* Direct calls from the server's objects only (ld --wrap); libc's own are out of reach. */
void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);
void __real_free(void *);
void *__wrap_malloc(size_t n)
{
    if (in_server)
        atomic_fetch_add(&allocs, 1);
    return __real_malloc(n);
}
void *__wrap_calloc(size_t a, size_t b)
{
    if (in_server)
        atomic_fetch_add(&allocs, 1);
    return __real_calloc(a, b);
}
void *__wrap_realloc(void *p, size_t n)
{
    if (in_server)
        atomic_fetch_add(&allocs, 1);
    return __real_realloc(p, n);
}
void __wrap_free(void *p)
{
    if (in_server && p != NULL)
        atomic_fetch_add(&allocs, 1);
    __real_free(p);
}
#endif

static uint64_t now_ms(void)
{
    return companion_os_now_ns() / 1000000u;
}

/* write(2) only: the server thread calls this and must not allocate. */
static void log_cb(const char *line)
{
    char buf[320];
    int n = snprintf(buf, sizeof buf, "companion: %s\n", line);

    if (n > 0 && write(2, buf, (size_t)n) < 0)
        return;
}

static size_t icon_cb(unsigned id, uint8_t *out, size_t cap)
{
    if (id >= 100 || cap < 1056)
        return 0;
    for (unsigned i = 0; i < 1056; i++)
        out[i] = (uint8_t)(id * 7u + i);
    return 1056;
}

/* The pictures of the game, made up: sizes as the game's (frame 320, front and trainer 2080, item 320), bytes by
 * kind, id and the shiny flag, so a test can tell which one it got. */
static size_t art_cb(unsigned kind, unsigned id, unsigned shiny, uint8_t *out, size_t cap)
{
    static const size_t sizes[COMPANION_ART_KINDS] = {0, 320, 2080, 320, 2080};
    size_t n;

    if (kind == 0 || kind >= COMPANION_ART_KINDS || id >= 100 || cap < sizes[kind])
        return 0;
    n = sizes[kind];
    for (size_t i = 0; i < n; i++)
        out[i] = (uint8_t)(kind * 31u + id * 7u + shiny * 101u + i);
    return n;
}

static void entry(void)
{
    in_server = true;
    companion_net_main(&cfg);
}

static void start_server(void)
{
    cfg = (struct companion_net_cfg){.port = g.port, .port_tries = g.tries, .log = log_cb, .icon = icon_cb, .art = art_cb};
    companion_mailbox_reset();
    g.seq = 0;
    g.last_body[0] = '\0';
    companion_net_prepare();
    {
        struct companion_net_status st;

        companion_net_status(&st);
        printf("prepared state=%d\n", (int)st.state);
        fflush(stdout);
    }
    if (companion_os_thread_start(entry) != 0) {
        fprintf(stderr, "driver: thread did not start\n");
        exit(2);
    }
    running = true;
}

static void sample(uint64_t now)
{
    struct companion_doc *doc = companion_mailbox_begin();
    static char pad[8001];
    char body[COMPANION_JSON_MAX + 1];
    unsigned pad_n = g.pad > 8000 ? 8000 : g.pad;

    g.samples++;
    memset(pad, 'x', pad_n);
    pad[pad_n] = '\0';
    snprintf(body, sizeof body, "\"state\":%llu,\"built\":%llu,\"pad\":\"%s\"}",
             (unsigned long long)(g.tick_ms ? (now - g.start_ms) / g.tick_ms : 0), (unsigned long long)(g.stamp ? now : 0),
             pad);
    if (g.seq == 0 || strcmp(body, g.last_body) != 0) {
        g.seq++;
        doc->size = (uint32_t)snprintf(doc->json, sizeof doc->json, "{\"v\":1,\"seq\":%u,%s", g.seq, body);
        doc->seq = g.seq;
        snprintf(g.last_body, sizeof g.last_body, "%s", body);
        companion_mailbox_commit(doc);
    }
    companion_mailbox_note_sample(now);
}

static void print_status(void)
{
    struct companion_net_status st;
    const uint8_t *ip;

    companion_net_status(&st);
    ip = (const uint8_t *)&st.ip_be;
    printf("status state=%d ip=%u.%u.%u.%u port=%u clients=%u requests=%llu events=%llu errors=%llu rebuilds=%llu "
           "samples=%llu seq=%u\n",
           (int)st.state, ip[0], ip[1], ip[2], ip[3], (unsigned)st.port, st.clients, (unsigned long long)st.requests,
           (unsigned long long)st.events, (unsigned long long)st.errors, (unsigned long long)st.rebuilds,
           (unsigned long long)g.samples, g.seq);
    fflush(stdout);
}

/* Shuts the listening socket down under the server (a test of "an error on
 * the listener"): the first descriptor that accepts connections. */
static void kill_listener(void)
{
    for (int fd = 3; fd < 256; fd++) {
        int on = 0;
        socklen_t size = sizeof on;

        if (getsockopt(fd, SOL_SOCKET, SO_ACCEPTCONN, &on, &size) == 0 && on) {
            shutdown(fd, SHUT_RDWR);
            printf("killed fd=%d\n", fd);
            fflush(stdout);
            return;
        }
    }
    printf("killed none\n");
    fflush(stdout);
}

static void stop_server(bool say_so)
{
    uint64_t t0 = now_ms();

    if (running) {
        companion_net_request_stop();
        companion_os_thread_join();
        running = false;
    }
    if (say_so) {
        printf("stopped ms=%llu\n", (unsigned long long)(now_ms() - t0));
        fflush(stdout);
    }
}

static bool command(char *line)
{
    char key[32];
    unsigned value;

    if (strcmp(line, "status") == 0)
        print_status();
    else if (strcmp(line, "pause") == 0 || strcmp(line, "resume") == 0) {
        g.paused = line[0] == 'p';
        puts("ok");
    } else if (sscanf(line, "set %31s %u", key, &value) == 2) {
        if (strcmp(key, "pad") == 0)
            g.pad = value;
        else if (strcmp(key, "sample-ms") == 0)
            g.sample_ms = value;
        else if (strcmp(key, "tick-ms") == 0)
            g.tick_ms = value;
        else if (strcmp(key, "chop") == 0)
            atomic_store(&chop, value);
        puts("ok");
    } else if (strncmp(line, "pin ", 4) == 0) {
        auth_publish_pin(strcmp(line + 4, "none") == 0 ? NULL : line + 4);
        puts("ok");
    } else if (strncmp(line, "control ", 8) == 0) {
        fake_control_enable(strcmp(line + 8, "on") == 0);
        puts("ok");
    } else if (strncmp(line, "ctlmode ", 8) == 0)
        puts(fake_control_mode(line + 8) == 0 ? "ok" : "unknown mode");
    else if (strcmp(line, "ctl") == 0) {
        char report[160];

        fake_control_report(report, sizeof report);
        puts(report);
    } else if (strcmp(line, "kill-listener") == 0)
        kill_listener();
    else if (strcmp(line, "mallocs") == 0)
        printf("mallocs=%lu\n", (unsigned long)atomic_load(&allocs));
    else if (strcmp(line, "sockets") == 0) {
#ifdef COUNT_ALLOC
        printf("sockets open=%d peak=%d budget=%u\n", atomic_load(&open_socks), atomic_load(&peak_socks), (unsigned)COMPANION_SOCKET_BUDGET);
#else
        printf("sockets unknown\n");
#endif
    }
    else if (strcmp(line, "halt") == 0) /* stop the server, keep the driver */
        stop_server(true);
    else if (strcmp(line, "restart") == 0) {
        stop_server(false);
        start_server();
        puts("restarted");
    } else if (strcmp(line, "stop") == 0) {
        stop_server(true);
        return false;
    } else
        puts("unknown");
    fflush(stdout);
    return true;
}

int main(int argc, char **argv)
{
    char line[128];
    size_t len = 0;

    for (int i = 1; i < argc; i++) {
        unsigned *target = NULL;

        if (strcmp(argv[i], "--stamp") == 0)
            g.stamp = true;
        else if (strcmp(argv[i], "--no-sample") == 0)
            g.no_sample = true;
        else if (i + 1 < argc) {
            if (strcmp(argv[i], "--port") == 0) target = &g.port;
            else if (strcmp(argv[i], "--tries") == 0) target = &g.tries;
            else if (strcmp(argv[i], "--sample-ms") == 0) target = &g.sample_ms;
            else if (strcmp(argv[i], "--demand-ms") == 0) target = &g.demand_ms;
            else if (strcmp(argv[i], "--tick-ms") == 0) target = &g.tick_ms;
            else if (strcmp(argv[i], "--pad") == 0) target = &g.pad;
            if (target != NULL)
                *target = (unsigned)strtoul(argv[++i], NULL, 10);
        }
    }
    g.start_ms = now_ms();
    if (getenv("COMPANION_FAKE_PIN") != NULL)
        auth_publish_pin(getenv("COMPANION_FAKE_PIN"));
    start_server();
    for (;;) {
        struct pollfd in = {.fd = 0, .events = POLLIN};
        uint64_t now;

        if (poll(&in, 1, (int)(g.sample_ms ? g.sample_ms : 1)) > 0) {
            char ch;
            ssize_t n = read(0, &ch, 1);

            if (n <= 0) {
                stop_server(false);
                return 0; /* the test script went away */
            }
            if (ch == '\n') {
                line[len] = '\0';
                len = 0;
                if (!command(line))
                    return 0;
            } else if (len + 1 < sizeof line)
                line[len++] = ch;
            continue;
        }
        now = now_ms();
        if (!g.paused && !g.no_sample && now - companion_mailbox_demand_ms() <= g.demand_ms)
            sample(now);
    }
}
