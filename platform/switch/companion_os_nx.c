/* STUB, replaced by the net worker (companion_os.h). */
#include "../companion_os.h"

#include <switch.h>

uint64_t companion_os_now_ns(void)
{
    return armTicksToNs(armGetSystemTick());
}
void companion_os_sleep_ms(unsigned ms)
{
    svcSleepThread((int64_t)ms * 1000000);
}
int companion_os_thread_start(void (*entry)(void))
{
    (void)entry;
    return -1;
}
void companion_os_thread_join(void) {}
int companion_os_net_up(void (*log)(const char *line))
{
    (void)log;
    return -1;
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
