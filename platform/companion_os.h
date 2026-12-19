/*
 * companion_os.h: what the server needs from the operating system, one file
 * for the Switch (switch/companion_os_nx.c: libnx sockets, nifm, applet,
 * psm, threads) and one for the host (companion_os_host.c: POSIX).
 */
#ifndef COMPANION_OS_H
#define COMPANION_OS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Any thread. Monotonic. */
uint64_t companion_os_now_ns(void);
void companion_os_sleep_ms(unsigned ms);

/* Game thread: runs entry() on a new thread (the Switch: core 2, priority
 * 0x32, 64 KiB stack, below the render, worker and log threads there) and
 * returns 0, or -1. companion_os_thread_join waits for entry to return and
 * releases the thread (the Switch: threadWaitForExit and threadClose). Only
 * one thread exists at a time. */
int companion_os_thread_start(void (*entry)(void));
void companion_os_thread_join(void);

/* Server thread, at its start and end: the Switch's socketInitialize (one
 * session, fixed 16 KiB TCP buffers) and nifmInitialize, and their exits.
 * 0 on success, -1 on failure (logged by the callee through log). */
int companion_os_net_up(void (*log)(const char *line));
void companion_os_net_down(void);

/* Server thread: the console's IPv4 address and mask in network order.
 * 0, or -1 when there is no network. The host build's answer is the first
 * non-loopback IPv4 interface that is up, else 127.0.0.1/255.0.0.0 (so the
 * tests need no network); the file named by COMPANION_FAKE_ADDR_FILE, read on
 * every call and holding "A.B.C.D/N" or "none", overrides it (tests move the
 * address under a running server). */
int companion_os_address(uint32_t *ip_be, uint32_t *mask_be);

/* Server thread, every 250 ms: logs a line when the applet's focus state or
 * the operation mode changed (the Switch only; no-op on the host). */
void companion_os_watch(void (*log)(const char *line));

/* Any thread: n bytes from the operating system's cryptographic source (the host: getrandom; the Switch: libnx's
 * randomGet, a ChaCha generator seeded by the kernel's entropy). 0, or -1 when there is none, in which case neither a
 * PIN nor a token is ever made. The PIN and the session tokens of phone control (companion_auth.h) are the only users. */
int companion_os_random(void *buf, size_t n);

/* Server thread: battery percent (0-100) and whether it is charging, or -1
 * when unknown (the host). */
int companion_os_battery(int *percent, bool *charging);

#endif /* COMPANION_OS_H */
