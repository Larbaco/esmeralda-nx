/*
 * companion_probe.h: PROBE for docs/COMPANION.md, phase 1. Throwaway: it
 * answers "does a listening socket in the game work on the host and in
 * Ryujinx, and does it disturb the frames", then the real server
 * (docs/COMPANION.md, "Design") replaces it.
 *
 * --companion-probe PORT starts one thread that listens on 0.0.0.0:PORT and
 * answers every HTTP request with "ok frame=N", N being the last frame the
 * game finished. The game thread's only calls are companion_probe_frame
 * (one atomic store) and start/stop. Lines "companion: ..." go to boot.log.
 */
#ifndef COMPANION_PROBE_H
#define COMPANION_PROBE_H

#include <stdint.h>

/* Starts the server thread; 0, or -1 when the thread could not start. */
int companion_probe_start(unsigned port);

/* After each frame, from the game thread. */
void companion_probe_frame(uint32_t frame);

/* Stops and joins the thread, closes the sockets; no-op when not started. */
void companion_probe_stop(void);

#endif /* COMPANION_PROBE_H */
