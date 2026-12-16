/*
 * companion_probe.c: PROBE for docs/COMPANION.md, phase 1 (companion_probe.h).
 * Throwaway, replaced by the real server.
 *
 * One thread, poll() with a 200 ms timeout, one request at a time. It never
 * touches game state: the game thread stores the frame number in an atomic
 * and the thread reads it. On the Switch the sockets are libnx's (bsd:u),
 * the address is nifm's, and the thread is joined and closed before the
 * heap probe at exit (an unclosed thread stack makes hbloader fail 0xD401).
 */
#include "companion_probe.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#if defined(__SWITCH__)
#include <switch.h>
#include "switch/nx_host.h"
#else
#include <pthread.h>
#endif

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define CHECK_MS 200
#define STATUS_EVERY_MS 2000
#define BEAT_EVERY_MS 10000
#define CSV_CAPACITY (1u << 18)

static struct {
    unsigned port;
    bool started;
    atomic_bool quit;
    atomic_uint frame;
    atomic_uint served;
    atomic_uint errors;
    atomic_uint rebuilds;
    int listen_fd;
#if defined(__SWITCH__)
    Thread thread;
#else
    pthread_t thread;
    uint64_t *frame_ns; /* COMPANION_PROBE_CSV: the game thread's frame times */
    unsigned frame_count;
    const char *csv_path;
#endif
} probe = {.listen_fd = -1};

static uint64_t now_ns(void)
{
#if defined(__SWITCH__)
    return armTicksToNs(armGetSystemTick());
#else
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
#endif
}

static void sleep_ms(unsigned ms)
{
#if defined(__SWITCH__)
    svcSleepThread((int64_t)ms * 1000000);
#else
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};

    nanosleep(&ts, NULL);
#endif
}

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
    char line[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
#if defined(__SWITCH__)
    nx_host_log("companion: %s", line);
#else
    fprintf(stderr, "companion: %s\n", line);
#endif
}

/* ---- the Switch's network ------------------------------------------------ */

#if defined(__SWITCH__)
static bool net_ready, nifm_ready;

static void net_start(void)
{
    SocketInitConfig cfg = *socketGetDefaultInitConfig();
    u64 before = 0, after = 0;
    Result rc;

    say("socket defaults: tcp tx %#x/%#x rx %#x/%#x, udp %#x/%#x, sb_efficiency %u, %u session(s)",
        cfg.tcp_tx_buf_size, cfg.tcp_tx_buf_max_size, cfg.tcp_rx_buf_size, cfg.tcp_rx_buf_max_size,
        cfg.udp_tx_buf_size, cfg.udp_rx_buf_size, cfg.sb_efficiency, cfg.num_bsd_sessions);
    /* One session (this thread makes every call), fixed 16 KiB TCP buffers: a page of
     * JSON is a few KiB. */
    cfg.tcp_tx_buf_size = cfg.tcp_rx_buf_size = 0x4000;
    cfg.tcp_tx_buf_max_size = cfg.tcp_rx_buf_max_size = 0;
    cfg.sb_efficiency = 1;
    cfg.num_bsd_sessions = 1;
    svcGetInfo(&before, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    rc = socketInitialize(&cfg);
    svcGetInfo(&after, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    if (R_FAILED(rc)) {
        say("socketInitialize failed rc=0x%x", (unsigned)rc);
        return;
    }
    net_ready = true;
    say("socketInitialize ok, process memory +%llu KiB", (unsigned long long)((after - before) >> 10));
    rc = nifmInitialize(NifmServiceType_User);
    if (R_FAILED(rc))
        say("nifmInitialize failed rc=0x%x", (unsigned)rc);
    else
        nifm_ready = true;
}

static void net_stop(void)
{
    if (nifm_ready)
        nifmExit();
    if (net_ready)
        socketExit();
    nifm_ready = net_ready = false;
}

/* The console's IPv4 address in network order, 0 when it has none. */
static uint32_t net_address(void)
{
    u32 ip = 0;

    if (!nifm_ready || R_FAILED(nifmGetCurrentIpAddress(&ip)))
        return 0;
    return ip;
}

static void net_report(void)
{
    u32 ip = 0, mask = 0, gateway = 0, dns1 = 0, dns2 = 0;
    NifmInternetConnectionType type = 0;
    NifmInternetConnectionStatus status = 0;
    u32 strength = 0;
    Result rc_ip = nifm_ready ? nifmGetCurrentIpConfigInfo(&ip, &mask, &gateway, &dns1, &dns2) : (Result)-1;
    Result rc_st = nifm_ready ? nifmGetInternetConnectionStatus(&type, &strength, &status) : (Result)-1;
    struct in_addr a = {.s_addr = ip}, m = {.s_addr = mask}, hostid = {.s_addr = (in_addr_t)gethostid()};
    char ip_text[16], mask_text[16], hostid_text[16];

    snprintf(ip_text, sizeof ip_text, "%s", inet_ntoa(a));
    snprintf(mask_text, sizeof mask_text, "%s", inet_ntoa(m));
    snprintf(hostid_text, sizeof hostid_text, "%s", inet_ntoa(hostid));
    say("nifm ip %s mask %s (rc=0x%x), gethostid %s, link type %d strength %u status %d (rc=0x%x)", ip_text,
        mask_text, (unsigned)rc_ip, hostid_text, (int)type, (unsigned)strength, (int)status, (unsigned)rc_st);
}

/* Logs the address and the applet state when either changed. */
static void net_watch(void)
{
    static uint32_t last_ip = 0xFFFFFFFFu;
    static int last_focus = -1, last_mode = -1;
    const uint32_t ip = net_address();
    const int focus = (int)appletGetFocusState(), mode = (int)appletGetOperationMode();

    if (ip != last_ip) {
        struct in_addr a = {.s_addr = ip};

        say("address %s", ip == 0 ? "none" : inet_ntoa(a));
        last_ip = ip;
    }
    if (focus != last_focus || mode != last_mode) {
        say("applet focus %d, operation mode %d", focus, mode);
        last_focus = focus;
        last_mode = mode;
    }
}
#else
static void net_start(void) {}
static void net_stop(void) {}
static void net_report(void) {}
static void net_watch(void) {}
#endif

/* ---- the listener -------------------------------------------------------- */

static void close_listener(void)
{
    if (probe.listen_fd >= 0)
        close(probe.listen_fd);
    probe.listen_fd = -1;
}

static bool open_listener(void)
{
    struct sockaddr_in addr;
    int one = 1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd < 0) {
        say("socket failed: errno %d (%s)", errno, strerror(errno));
        return false;
    }
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)probe.port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(fd, 4) < 0) {
        say("bind/listen on port %u failed: errno %d (%s)", probe.port, errno, strerror(errno));
        close(fd);
        return false;
    }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    probe.listen_fd = fd;
    say("listening on 0.0.0.0:%u", probe.port);
    return true;
}

static void handle(int client, const struct sockaddr_in *peer)
{
    char request[1024], reply[320], body[64];
    size_t size = 0;
    struct pollfd p = {.fd = client, .events = POLLIN};
    unsigned served;
    int body_size, n;

    while (size < sizeof request - 1) {
        ssize_t got;

        if (poll(&p, 1, 500) <= 0)
            break;
        got = recv(client, request + size, sizeof request - 1 - size, 0);
        if (got <= 0)
            break;
        size += (size_t)got;
        request[size] = '\0';
        if (strstr(request, "\r\n\r\n") != NULL)
            break;
    }
    if (strncmp(request, "GET /events", 11) == 0) {
        /* SSE check: ten events 200 ms apart on this one thread (a second of
         * everyone else's waiting: the real server is non-blocking). */
        static const char head[] = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
                                   "Connection: close\r\n\r\nretry: 2000\n\n";
        send(client, head, sizeof head - 1, MSG_NOSIGNAL);
        for (int i = 0; i < 10 && !atomic_load(&probe.quit); i++) {
            n = snprintf(reply, sizeof reply, "id: %d\ndata: {\"frame\":%u}\n\n", i, atomic_load(&probe.frame));
            if (send(client, reply, (size_t)n, MSG_NOSIGNAL) != n)
                break;
            sleep_ms(200);
        }
        atomic_fetch_add(&probe.served, 1);
        close(client);
        return;
    }
    body_size = snprintf(body, sizeof body, "ok frame=%u\n", atomic_load(&probe.frame));
    n = snprintf(reply, sizeof reply,
                 "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\n"
                 "Cache-Control: no-store\r\nConnection: close\r\n\r\n%s",
                 body_size, body);
    if (send(client, reply, (size_t)n, MSG_NOSIGNAL) != n)
        atomic_fetch_add(&probe.errors, 1);
    served = atomic_fetch_add(&probe.served, 1) + 1;
    if (served <= 3) {
        char *eol = strpbrk(request, "\r\n");

        if (eol != NULL)
            *eol = '\0';
        say("client %s: \"%.60s\" (request %u)", inet_ntoa(peer->sin_addr), request, served);
    }
    close(client);
}

static void serve(void)
{
    uint64_t next_status = 0, next_beat = now_ns() + BEAT_EVERY_MS * 1000000ull;

    while (!atomic_load(&probe.quit)) {
        struct pollfd p;
        struct sockaddr_in peer;
        socklen_t peer_size = sizeof peer;
        int client, r;
        const uint64_t t = now_ns();

        if (t >= next_status) {
            net_watch();
            next_status = t + STATUS_EVERY_MS * 1000000ull;
        }
        if (t >= next_beat) {
            say("beat: %u served, %u errors, %u rebuilds, frame %u", atomic_load(&probe.served),
                atomic_load(&probe.errors), atomic_load(&probe.rebuilds), atomic_load(&probe.frame));
            next_beat = t + BEAT_EVERY_MS * 1000000ull;
        }
        if (probe.listen_fd < 0) {
            if (!open_listener()) {
                atomic_fetch_add(&probe.errors, 1);
                sleep_ms(1000);
                continue;
            }
            atomic_fetch_add(&probe.rebuilds, 1);
        }
        p = (struct pollfd){.fd = probe.listen_fd, .events = POLLIN};
        r = poll(&p, 1, CHECK_MS);
        if (r < 0 && errno != EINTR) {
            say("poll failed: errno %d (%s); rebuilding the listener", errno, strerror(errno));
            atomic_fetch_add(&probe.errors, 1);
            close_listener();
            continue;
        }
        if (r <= 0)
            continue;
        if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            say("listener revents %#x; rebuilding it", (unsigned)p.revents);
            atomic_fetch_add(&probe.errors, 1);
            close_listener();
            continue;
        }
        client = accept(probe.listen_fd, (struct sockaddr *)&peer, &peer_size);
        if (client < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != ECONNABORTED && errno != EINTR) {
                say("accept failed: errno %d (%s); rebuilding the listener", errno, strerror(errno));
                atomic_fetch_add(&probe.errors, 1);
                close_listener();
            }
            continue;
        }
        handle(client, &peer);
    }
}

static void server_main(void)
{
    net_start();
    net_report();
    serve();
    close_listener();
    say("stopped: %u served, %u errors, %u rebuilds", atomic_load(&probe.served), atomic_load(&probe.errors),
        atomic_load(&probe.rebuilds));
    net_stop();
}

/* ---- the game thread's side ---------------------------------------------- */

#if defined(__SWITCH__)
static void thread_main(void *arg)
{
    (void)arg;
    server_main();
}

int companion_probe_start(unsigned port)
{
    Result rc;

    probe.port = port;
    /* Core 2 holds the render thread (blocked most of the frame), the second line
     * worker and the log writer (0x30); this thread is below all of them. */
    rc = threadCreate(&probe.thread, thread_main, NULL, NULL, 0x10000, 0x32, 2);
    if (R_FAILED(rc))
        rc = threadCreate(&probe.thread, thread_main, NULL, NULL, 0x10000, 0x32, -2);
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&probe.thread);
        if (R_FAILED(rc))
            threadClose(&probe.thread);
    }
    if (R_FAILED(rc)) {
        say("thread failed rc=0x%x", (unsigned)rc);
        return -1;
    }
    probe.started = true;
    return 0;
}

void companion_probe_frame(uint32_t frame)
{
    atomic_store_explicit(&probe.frame, frame, memory_order_relaxed);
}

void companion_probe_stop(void)
{
    Result wait, close_rc;

    if (!probe.started)
        return;
    atomic_store(&probe.quit, true);
    wait = threadWaitForExit(&probe.thread);
    close_rc = threadClose(&probe.thread);
    say("thread joined (rc=0x%x) and closed (rc=0x%x)", (unsigned)wait, (unsigned)close_rc);
    probe.started = false;
}
#else
static void *thread_main(void *arg)
{
    (void)arg;
    server_main();
    return NULL;
}

int companion_probe_start(unsigned port)
{
    probe.port = port;
    probe.csv_path = getenv("COMPANION_PROBE_CSV");
    if (probe.csv_path != NULL)
        probe.frame_ns = calloc(CSV_CAPACITY, sizeof *probe.frame_ns);
    if (port == 0) /* frame times only, no thread: the control run */
        return 0;
    if (pthread_create(&probe.thread, NULL, thread_main, NULL) != 0) {
        say("thread failed: errno %d", errno);
        return -1;
    }
    probe.started = true;
    return 0;
}

void companion_probe_frame(uint32_t frame)
{
    atomic_store_explicit(&probe.frame, frame, memory_order_relaxed);
    if (probe.frame_ns != NULL && probe.frame_count < CSV_CAPACITY)
        probe.frame_ns[probe.frame_count++] = now_ns();
}

void companion_probe_stop(void)
{
    if (probe.started) {
        atomic_store(&probe.quit, true);
        pthread_join(probe.thread, NULL);
        probe.started = false;
    }
    if (probe.frame_ns != NULL) {
        FILE *f = fopen(probe.csv_path, "w");

        if (f != NULL) {
            fputs("frame,dt_ms\n", f);
            for (unsigned i = 1; i < probe.frame_count; i++)
                fprintf(f, "%u,%.3f\n", i, (double)(probe.frame_ns[i] - probe.frame_ns[i - 1]) / 1e6);
            fclose(f);
        }
        free(probe.frame_ns);
        probe.frame_ns = NULL;
    }
}
#endif
