/*
 * companion.c: the game thread's side of the companion app (companion.h):
 * the lifecycle of the server thread and the sampling of the snapshot.
 *
 * The snapshot is built here, on the game thread, at the host frame hook
 * (companion_state.c), and handed to the server through the mailbox; the
 * server thread (companion_net.c) never touches a pret global.
 */
#include "companion.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "companion_auth.h"
#include "companion_control.h"
#include "companion_mailbox.h"
#include "companion_net.h"
#include "companion_os.h"
#include "companion_qr.h"
#include "companion_state.h"
#include "input.h"
#include "settings.h"
#ifdef __SWITCH__
#include "switch/nx_host.h"
#endif

#define BASE_PORT 8765u
#define PORT_TRIES 10u
#define FRAMES_PER_SAMPLE 6u /* about 10 Hz at 1x */
#define DEMAND_MS 5000u      /* sample while a client asked this recently */
#define PUBLISH_LOG_FIRST 20u
#define PUBLISH_LOG_EVERY_MS 60000u

static struct {
    struct companion_options options;
    struct companion_net_cfg cfg;
    bool running;      /* the server thread exists */
    bool failed;       /* it could not be started */
    bool sampling;     /* companion_frame has work: the server runs or a log file is open */
    FILE *log;         /* --companion-log */
    uint32_t last_frame;
    uint32_t seq;      /* of the last published snapshot */
    uint64_t frame_ns;
    unsigned published;
    unsigned build_errors;
    uint64_t next_publish_log_ms;
    char last_body[COMPANION_JSON_MAX + 1];
    uint64_t cost_n, cost_total_ns, cost_max_ns; /* every sample taken, for the "snapshot cost" line */
    uint64_t cost_ns[2048];                      /* the first 2048 of them, for the median */
    bool pin_void;     /* too many wrong PINs turned control off and voided the PIN: the PORT page says so */
} c;

static void companion_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void companion_log(const char *fmt, ...)
{
    char line[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
#ifdef __SWITCH__
    nx_host_log("companion: %s", line);
#else
    fprintf(stderr, "companion: %s\n", line);
#endif
}

static void net_log(const char *line)
{
    companion_log("%s", line);
}

static void thread_entry(void)
{
    companion_net_main(&c.cfg);
}

static void start_server(const char *via)
{
    if (c.running)
        return;
    c.cfg = (struct companion_net_cfg){
        .port = c.options.port_given ? c.options.port : BASE_PORT,
        .port_tries = c.options.port_given ? 1u : PORT_TRIES,
        .log = net_log,
        .icon = companion_state_icon,
        .art = companion_state_art,
        .region = companion_state_region,
    };
    companion_mailbox_reset(); /* no thread runs: a restart serves no stale snapshot */
    c.seq = 0;
    c.published = 0;
    c.last_body[0] = '\0';
    c.last_frame = 0;
    companion_net_prepare();
    companion_log("enabled port=%u via=%s", c.cfg.port, via);
    if (companion_os_thread_start(thread_entry) != 0) {
        companion_log("error op=thread errno=0; the server did not start");
        c.failed = true;
        return;
    }
    c.failed = false;
    c.running = true;
    c.sampling = true;
}

static void stop_server(void)
{
    if (!c.running)
        return;
    companion_net_request_stop();
    companion_os_thread_join();
    c.running = false;
    c.sampling = c.log != NULL;
}

/* Phone control runs when the PHONE CONTROL setting is ON, the server runs and the console has a PIN. */
static void refresh_control(void)
{
    companion_control_set_enabled(PlatformSettingGet(PORT_SETTING_COMPANION_CONTROL) == PORT_QOL_ON && c.running
                                  && settings_pin() != NULL);
}

/* A PIN from the console's own random source; the server adopts it at its next pass, which ends every token and every
 * lockout and counter. The log says that a PIN was made, never which. */
static bool make_pin(const char *why)
{
    char pin[AUTH_PIN_DIGITS + 1];

    if (auth_pin_make(companion_os_random, pin) != 0) {
        companion_log("error op=random; no PIN made (%s)", why);
        return false;
    }
    settings_pin_set(pin);
    auth_publish_pin(pin);
    c.pin_void = false;
    companion_log("pin made (%s); every phone must pair again", why);
    return true;
}

void companion_control_apply(bool on)
{
    if (on && settings_pin() == NULL)
        (void)make_pin("control on");
    if (on)
        c.pin_void = false;
    refresh_control();
}

/* The server turned control off by itself after too many wrong PINs; the game thread owns the settings, so it says so
 * in them, and the PIN is void: turning control on again makes a new one. */
static void control_killed(void)
{
    companion_log("control killed: too many wrong PINs; the setting is off and the PIN is void");
    settings_pin_set(NULL);
    auth_publish_pin(NULL);
    c.pin_void = true;
    PlatformSettingSet(PORT_SETTING_COMPANION_CONTROL, PORT_QOL_OFF);
}

int PlatformCompanionPin(char *digits, int size)
{
    const char *pin = settings_pin();

    if (size > 0)
        digits[0] = '\0';
    if (PlatformSettingGet(PORT_SETTING_COMPANION_CONTROL) != PORT_QOL_ON)
        return c.pin_void ? PORT_PIN_VOID : PORT_PIN_NONE;
    if (pin == NULL || size < (int)AUTH_PIN_DIGITS + 1)
        return PORT_PIN_NONE;
    memcpy(digits, pin, AUTH_PIN_DIGITS + 1);
    return PORT_PIN_SET;
}

void PlatformCompanionNewPin(void)
{
    if (PlatformSettingGet(PORT_SETTING_COMPANION_CONTROL) == PORT_QOL_ON)
        (void)make_pin("new PIN");
}

void companion_init(const struct companion_options *options)
{
    c.options = *options;
    companion_qr_set_theme(options->theme);
    companion_control_set_log(net_log);
    companion_control_set_pace_us(options->pace_us);
    companion_control_set_stall_ms(options->stall_ms);
    companion_control_set_kill_handler(control_killed);
    companion_mailbox_reset();
    if (c.options.log_path != NULL) {
#ifdef __SWITCH__
        companion_log("--companion-log is a host option; ignored");
#else
        c.log = fopen(c.options.log_path, "w");
        if (c.log == NULL)
            companion_log("error op=log path=%s; no snapshot log", c.options.log_path);
        else
            c.sampling = true;
#endif
    }
    if (c.options.port_given)
        start_server("option");
    else if (PlatformSettingGet(PORT_SETTING_COMPANION) == PORT_QOL_ON)
        start_server("boot");
    if (PlatformSettingGet(PORT_SETTING_COMPANION_CONTROL) == PORT_QOL_ON) {
        if (settings_pin() == NULL)
            (void)make_pin("boot"); /* a file with PHONE CONTROL on and no PIN, by hand */
        else
            auth_publish_pin(settings_pin());
        companion_log("control on at boot");
    }
    refresh_control();
}

void companion_set_enabled(bool on)
{
    if (c.options.port_given)
        return; /* a test run's server follows the command line */
    if (on)
        start_server("settings");
    else if (c.running) {
        companion_log("disabled");
        stop_server();
    }
    refresh_control();
}

static void log_publish(uint32_t seq, size_t bytes, unsigned us, uint64_t now_ms)
{
    if (c.published <= PUBLISH_LOG_FIRST || now_ms >= c.next_publish_log_ms) {
        companion_log("publish seq=%u bytes=%zu build_us=%u", seq, bytes, us);
        c.next_publish_log_ms = now_ms + PUBLISH_LOG_EVERY_MS;
    }
}

void companion_frame(uint32_t frame)
{
    unsigned period;
    uint64_t t0, t1, now_ms;
    struct companion_doc *doc;
    const char *body;
    size_t size;
    unsigned us;

    c.frame_ns = 0;
    companion_control_frame(frame); /* every frame, before the keys are written; returns at once while control is off */
    if (!c.sampling)
        return;
    period = FRAMES_PER_SAMPLE * (unsigned)(input_speed() > 1 ? input_speed() : 1);
    if (frame - c.last_frame < period)
        return;
    t0 = companion_os_now_ns();
    now_ms = t0 / 1000000u;
    if (c.log == NULL && now_ms - companion_mailbox_demand_ms() > DEMAND_MS)
        return; /* nobody is watching */
    c.last_frame = frame;
    doc = companion_mailbox_begin();
    size = companion_state_build(doc->json, c.options.json_cap != 0 && c.options.json_cap < sizeof doc->json ? c.options.json_cap + 1 : sizeof doc->json,
                                 c.seq + 1);
    if (size == 0) {
        if (c.build_errors++ % 600u == 0)
            companion_log("error op=build; no snapshot (%u so far)", c.build_errors);
        c.frame_ns = companion_os_now_ns() - t0;
        return;
    }
    body = companion_state_body(doc->json);
    if (c.seq == 0 || strcmp(body, c.last_body) != 0) {
        c.seq++;
        doc->seq = c.seq;
        doc->size = (uint32_t)size;
        snprintf(c.last_body, sizeof c.last_body, "%s", body);
        companion_mailbox_commit(doc);
        c.published++;
        t1 = companion_os_now_ns();
        us = (unsigned)((t1 - t0) / 1000u);
        log_publish(c.seq, size, us, now_ms);
        if (c.log != NULL) {
            fwrite(doc->json, 1, size, c.log);
            fputc('\n', c.log);
            fflush(c.log);
        }
    }
    companion_mailbox_note_sample(now_ms);
    t1 = companion_os_now_ns();
    c.frame_ns = t1 - t0;
    if (c.cost_n < sizeof c.cost_ns / sizeof c.cost_ns[0])
        c.cost_ns[c.cost_n] = c.frame_ns;
    c.cost_n++;
    c.cost_total_ns += c.frame_ns;
    if (c.frame_ns > c.cost_max_ns)
        c.cost_max_ns = c.frame_ns;
    companion_mailbox_note_build((uint32_t)(c.frame_ns / 1000u));
}

uint64_t companion_frame_ns(void)
{
    return c.frame_ns;
}

void companion_hold(void)
{
    if (!c.running || c.options.hold_seconds == 0)
        return;
    companion_log("hold %u s", c.options.hold_seconds);
    for (unsigned ms = 0; ms < c.options.hold_seconds * 1000u; ms += 50u)
        companion_os_sleep_ms(50);
}

static int cmp_u64(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;

    return x < y ? -1 : x > y;
}

void companion_shutdown(void)
{
    companion_control_report();
    if (c.cost_n > 0) {
        size_t n = c.cost_n < sizeof c.cost_ns / sizeof c.cost_ns[0] ? c.cost_n : sizeof c.cost_ns / sizeof c.cost_ns[0];

        qsort(c.cost_ns, n, sizeof c.cost_ns[0], cmp_u64);
        companion_log("snapshot cost: %llu samples, mean %llu us, median %llu us, p99 %llu us, max %llu us",
                      (unsigned long long)c.cost_n, (unsigned long long)(c.cost_total_ns / c.cost_n / 1000u),
                      (unsigned long long)(c.cost_ns[n / 2] / 1000u), (unsigned long long)(c.cost_ns[n * 99 / 100] / 1000u),
                      (unsigned long long)(c.cost_max_ns / 1000u));
    }
    stop_server();
    if (c.log != NULL)
        fclose(c.log);
    c.log = NULL;
    c.sampling = false;
}

int PlatformCompanionStatus(char *address, int size)
{
    struct companion_net_status st;

    if (size > 0)
        address[0] = '\0';
    if (c.failed)
        return PORT_COMPANION_NO_NETWORK;
    if (!c.running)
        return PORT_COMPANION_OFF;
    companion_net_status(&st);
    switch (st.state) {
    case COMPANION_NET_LISTENING: {
        const uint8_t *b = (const uint8_t *)&st.ip_be;

        if (size > 0)
            snprintf(address, (size_t)size, "%u.%u.%u.%u:%u", b[0], b[1], b[2], b[3], (unsigned)st.port);
        return PORT_COMPANION_LISTENING;
    }
    case COMPANION_NET_NO_NETWORK:
        return PORT_COMPANION_NO_NETWORK;
    default:
        return PORT_COMPANION_STARTING;
    }
}

/* The PORT page asks once a frame while its cursor is on COMPANION (patch 0272); the host overlay draws the code. */
void PlatformCompanionQrWanted(int wanted)
{
    struct companion_net_status st;
    int event;

    if (!wanted || !c.running || c.failed) {
        event = companion_qr_wanted(false, 0, 0);
    } else {
        companion_net_status(&st);
        event = companion_qr_wanted(st.state == COMPANION_NET_LISTENING, st.ip_be, st.port);
    }
    if (event > 0)
        companion_log("qr shown %dx%d modules", companion_qr_side(), companion_qr_side());
    else if (event < 0)
        companion_log("qr hidden");
}
