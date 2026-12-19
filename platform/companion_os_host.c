/*
 * companion_os_host.c: companion_os.h for the host build (POSIX). The tests
 * need no network: with no override and no non-loopback interface the
 * console is 127.0.0.1/8, and COMPANION_FAKE_ADDR_FILE moves the address
 * under a running server.
 */
#include "companion_os.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/random.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static pthread_t thread;
static void (*thread_fn)(void);

uint64_t companion_os_now_ns(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

void companion_os_sleep_ms(unsigned ms)
{
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};

    nanosleep(&ts, NULL);
}

static void *trampoline(void *arg)
{
    (void)arg;
    thread_fn();
    return NULL;
}

int companion_os_thread_start(void (*entry)(void))
{
    thread_fn = entry;
    return pthread_create(&thread, NULL, trampoline, NULL) == 0 ? 0 : -1;
}

void companion_os_thread_join(void)
{
    pthread_join(thread, NULL);
}

int companion_os_random(void *buf, size_t n)
{
    return getrandom(buf, n, 0) == (ssize_t)n ? 0 : -1;
}

int companion_os_net_up(void (*log)(const char *line))
{
    log("net up (host sockets)");
    return 0;
}

void companion_os_net_down(void) {}

/* "A.B.C.D/N" fills ip and mask; "none", a missing file or anything else is
 * no network (a test that moves the address must write the file whole, then
 * rename it into place). Plain read(): the server allocates nothing. */
static int fake_address(const char *path, uint32_t *ip_be, uint32_t *mask_be)
{
    char text[64];
    struct in_addr a;
    char *slash, *end;
    unsigned long prefix;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    ssize_t n;

    if (fd < 0)
        return -1;
    n = read(fd, text, sizeof text - 1);
    close(fd);
    if (n <= 0)
        return -1;
    while (n > 0 && (text[n - 1] == '\n' || text[n - 1] == '\r' || text[n - 1] == ' '))
        n--;
    text[n] = '\0';
    slash = strchr(text, '/');
    if (slash == NULL)
        return -1;
    *slash = '\0';
    prefix = strtoul(slash + 1, &end, 10);
    if (end == slash + 1 || *end != '\0' || prefix > 32 || inet_pton(AF_INET, text, &a) != 1)
        return -1;
    *ip_be = a.s_addr;
    *mask_be = prefix == 0 ? 0 : htonl(0xFFFFFFFFu << (32 - prefix));
    return 0;
}

int companion_os_address(uint32_t *ip_be, uint32_t *mask_be)
{
    const char *fake = getenv("COMPANION_FAKE_ADDR_FILE");
    struct ifaddrs *list, *i;
    int rc = -1;

    if (fake != NULL)
        return fake_address(fake, ip_be, mask_be);
    if (getifaddrs(&list) == 0) {
        for (i = list; i != NULL && rc != 0; i = i->ifa_next) {
            const struct sockaddr_in *a = (const struct sockaddr_in *)i->ifa_addr;
            const struct sockaddr_in *m = (const struct sockaddr_in *)i->ifa_netmask;

            if (a == NULL || m == NULL || a->sin_family != AF_INET || (i->ifa_flags & (IFF_UP | IFF_LOOPBACK)) != IFF_UP)
                continue;
            *ip_be = a->sin_addr.s_addr;
            *mask_be = m->sin_addr.s_addr;
            rc = 0;
        }
        freeifaddrs(list);
    }
    if (rc != 0) {
        *ip_be = htonl(INADDR_LOOPBACK);
        *mask_be = htonl(0xFF000000u);
        rc = 0;
    }
    return rc;
}

void companion_os_watch(void (*log)(const char *line))
{
    (void)log;
}

int companion_os_battery(int *percent, bool *charging)
{
    (void)percent;
    (void)charging;
    return -1;
}
