/*
 * companion.h: the LAN companion app (docs/COMPANION.md). A phone on the
 * same Wi-Fi opens a page the game serves and sees the party, the battle,
 * the place, the trainer card and the bag, as the 3DS's lower screen would.
 *
 * Everything the rest of the platform sees is here. Two threads exist when
 * the setting is ON: the game thread, which owns every pret global and builds
 * the snapshot (companion_state.h) into the mailbox (companion_mailbox.h),
 * and one server thread (companion_net.h), which only moves bytes. With the
 * setting OFF no thread, socket or nifm session exists and companion_frame
 * returns at its first line.
 */
#ifndef COMPANION_H
#define COMPANION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The command line's part (platform/main.c). */
struct companion_options {
    bool port_given;       /* --companion-port N: serve on N (0: any free port) whatever the setting says */
    unsigned port;
    const char *log_path;  /* --companion-log PATH (host): sample all the time, append each published snapshot as a line */
    unsigned hold_seconds; /* --companion-hold S (host): keep serving S seconds when the run ends */
    const char *theme;     /* --companion-theme day|night|sun|auto: the theme in the QR code's URL (default auto) */
    unsigned json_cap;     /* --companion-cap N (host, tests): a snapshot of at most N bytes, to reach the truncation path */
    unsigned pace_us;      /* --companion-pace-us N (host, tests): sleep N us a frame while a battle menu waits */
    unsigned stall_ms;     /* --companion-stall-ms N (host, tests): the game thread sleeps N ms before it first drains a command */
};

/* After settings_load and load_rom_assets (the icons come from RAM tables the
 * ROM fills). Starts the server when PORT_SETTING_COMPANION is ON or a
 * command-line option asks for it. Never fails the game: errors are logged
 * as "companion:" lines. */
void companion_init(const struct companion_options *options);

/* The host frame hook, game thread, next to trace_frame: about 10 Hz of wall
 * time (every 6th frame at 1x, 6N at speed N) it builds the snapshot and
 * publishes it when its text changed, while a client has asked in the last 5
 * seconds (or --companion-log is set). */
void companion_frame(uint32_t frame);

/* Nanoseconds the last companion_frame call spent building (0 when it did
 * not sample), for frames.csv's companion_ms column. */
uint64_t companion_frame_ns(void);

/* The setting's apply callback (settings.c): starts or stops the server and
 * joins its thread before returning (at most a few hundred ms). */
void companion_set_enabled(bool on);

/* End of the run: with --companion-hold, serves a while longer; then stops
 * the server, joins and closes its thread (an unclosed thread stack makes
 * hbloader fail 0xD401). */
void companion_hold(void);
void companion_shutdown(void);

/* The setting's apply callback (settings.c) for PORT_SETTING_COMPANION_CONTROL (docs/COMPANION.md, "The PIN"): turning it on
 * makes the PIN when there is none, then phone control follows the setting, the PIN and the server. */
void companion_control_apply(bool on);

/* The OPTION row (include/platform/port_settings.h, patch 0270). Returns
 * 0 off, 1 starting, 2 no network, 3 listening; in the last case address
 * holds "A.B.C.D:PORT" (ASCII, NUL-terminated, empty otherwise). Any thread
 * that is not the server's. */
int PlatformCompanionStatus(char *address, int size);

/* The PORT page's PIN and NEW PIN rows (patch 0274, include/platform/port_settings.h): the PIN and its state, and a new
 * one. Game thread. */
int PlatformCompanionPin(char *digits, int size);
void PlatformCompanionNewPin(void);

/* The PORT page, game thread, once a frame while its cursor is on COMPANION (patch 0272): the host overlay shows the
 * address as a QR code (companion_qr.h) while the page keeps asking and the server listens. */
void PlatformCompanionQrWanted(int wanted);

#endif /* COMPANION_H */
