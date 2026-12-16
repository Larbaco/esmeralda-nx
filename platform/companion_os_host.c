/* STUB, replaced by the net worker (companion_os.h). */
#include "companion_os.h"

#include <pthread.h>
#include <time.h>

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
static void *tramp(void *arg)
{
    (void)arg;
    thread_fn();
    return NULL;
}
int companion_os_thread_start(void (*entry)(void))
{
    thread_fn = entry;
    return pthread_create(&thread, NULL, tramp, NULL) == 0 ? 0 : -1;
}
void companion_os_thread_join(void)
{
    pthread_join(thread, NULL);
}
int companion_os_net_up(void (*log)(const char *line))
{
    (void)log;
    return 0;
}
void companion_os_net_down(void) {}
int companion_os_address(uint32_t *ip_be, uint32_t *mask_be)
{
    (void)ip_be;
    (void)mask_be;
    return -1;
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
