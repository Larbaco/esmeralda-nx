/*
 * companion_os_nx.c: companion_os.h for the Switch (libnx): the server's
 * thread, bsd sockets, the console's address (nifm), the applet's state and
 * the battery (psm). Everything but thread start and join runs on the server
 * thread. Shapes follow the phase 1 probe, which ran in Ryujinx; the real
 * console's behavior is unverified (docs/COMPANION.md, section 3.3).
 */
#include "../companion_os.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <switch.h>

#include "../companion_net.h"
#include "nx_host.h"

#define SERVER_STACK 0x10000
#define SERVER_PRIORITY 0x32 /* below the render, worker and log threads on core 2 */
#define SERVER_CORE 2

static Thread thread;
static bool thread_open;
static void (*thread_fn)(void);
static bool socket_ready, nifm_ready, psm_ready;

uint64_t companion_os_now_ns(void)
{
    return armTicksToNs(armGetSystemTick());
}

void companion_os_sleep_ms(unsigned ms)
{
    svcSleepThread((int64_t)ms * 1000000);
}

static void thread_main(void *arg)
{
    (void)arg;
    thread_fn();
}

int companion_os_thread_start(void (*entry)(void))
{
    Result rc;

    if (thread_open)
        return -1;
    thread_fn = entry;
    rc = threadCreate(&thread, thread_main, NULL, NULL, SERVER_STACK, SERVER_PRIORITY, SERVER_CORE);
    if (R_FAILED(rc)) /* core 2 may be refused: any core of the process mask */
        rc = threadCreate(&thread, thread_main, NULL, NULL, SERVER_STACK, SERVER_PRIORITY, -2);
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&thread);
        if (R_FAILED(rc))
            threadClose(&thread);
    }
    if (R_FAILED(rc)) {
        nx_host_log("companion: error op=threadCreate rc=0x%x", (unsigned)rc);
        return -1;
    }
    thread_open = true;
    return 0;
}

/* An unclosed thread stack makes hbloader fail 0xD401 at exit. */
void companion_os_thread_join(void)
{
    Result waited, closed;

    if (!thread_open)
        return;
    waited = threadWaitForExit(&thread);
    closed = threadClose(&thread);
    thread_open = false;
    nx_host_log("companion: thread joined (rc=0x%x) and closed (rc=0x%x)", (unsigned)waited, (unsigned)closed);
}

/* libnx's randomGet is a ChaCha generator seeded from the kernel's 256 bits of process entropy (nx/source/kernel/random.c),
 * behind a mutex, so any thread may call it and no service is needed (the csrng service would be one more session). */
int companion_os_random(void *buf, size_t n)
{
    randomGet(buf, n);
    return 0;
}

int companion_os_net_up(void (*log)(const char *line))
{
    SocketInitConfig config = *socketGetDefaultInitConfig();
    char line[80];
    Result rc;

    /* One session (the server thread makes every call), fixed 16 KiB TCP buffers (a snapshot is a few KiB), and
     * buffers for every socket the server may have open at once (companion_net.h): with sb_efficiency 1, v1 on the
     * console served a page's first connection and never the browser's next ones. */
    config.tcp_tx_buf_size = config.tcp_rx_buf_size = 0x4000;
    config.tcp_tx_buf_max_size = config.tcp_rx_buf_max_size = 0;
    config.sb_efficiency = COMPANION_SOCKET_BUDGET;
    config.num_bsd_sessions = 1;
    rc = socketInitialize(&config);
    if (R_FAILED(rc)) {
        snprintf(line, sizeof line, "error op=socketInitialize rc=0x%x; no network", (unsigned)rc);
        log(line);
        return -1;
    }
    socket_ready = true;
    rc = nifmInitialize(NifmServiceType_User);
    if (R_FAILED(rc)) {
        snprintf(line, sizeof line, "error op=nifmInitialize rc=0x%x; no network", (unsigned)rc);
        log(line);
        companion_os_net_down();
        return -1;
    }
    nifm_ready = true;
    psm_ready = R_SUCCEEDED(psmInitialize()); /* the battery line only: not needed to serve */
    log("net up (socket init ok, nifm ok)");
    snprintf(line, sizeof line, "sockets: buffers for %u (the listener, %u clients, %u lingering, one being accepted)",
             (unsigned)COMPANION_SOCKET_BUDGET, (unsigned)COMPANION_MAX_CLIENTS, (unsigned)COMPANION_LINGER_SLOTS);
    log(line);
    return 0;
}

void companion_os_net_down(void)
{
    if (psm_ready)
        psmExit();
    if (nifm_ready)
        nifmExit();
    if (socket_ready)
        socketExit();
    psm_ready = nifm_ready = socket_ready = false;
}

/* Both come back in network order, as the probe printed them. */
int companion_os_address(uint32_t *ip_be, uint32_t *mask_be)
{
    u32 ip = 0, mask = 0, gateway = 0, dns1 = 0, dns2 = 0;

    if (!nifm_ready || R_FAILED(nifmGetCurrentIpConfigInfo(&ip, &mask, &gateway, &dns1, &dns2)) || ip == 0)
        return -1;
    *ip_be = ip;
    /* A zero mask would trust every peer: assume the usual /24 instead. */
    *mask_be = mask != 0 ? mask : htonl(0xFFFFFF00u);
    return 0;
}

void companion_os_watch(void (*log)(const char *line))
{
    static int last_focus = -1, last_mode = -1;
    const int focus = (int)appletGetFocusState(), mode = (int)appletGetOperationMode();
    char line[48];

    if (focus == last_focus && mode == last_mode)
        return;
    last_focus = focus;
    last_mode = mode;
    snprintf(line, sizeof line, "applet focus=%d mode=%d", focus, mode);
    log(line);
}

int companion_os_battery(int *percent, bool *charging)
{
    u32 level = 0;
    PsmChargerType charger = PsmChargerType_Unconnected;

    if (!psm_ready || R_FAILED(psmGetBatteryChargePercentage(&level)) || R_FAILED(psmGetChargerType(&charger)))
        return -1;
    *percent = (int)level;
    *charging = charger != PsmChargerType_Unconnected;
    return 0;
}
