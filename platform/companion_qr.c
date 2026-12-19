/* companion_qr.c: see companion_qr.h. */
#include "companion_qr.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "companion_os.h"
#include "qrcodegen.h"

#define SHOW_MS 250u /* how long after the last ask the code stays on screen */
#define QR_MAX_VERSION 8

static struct {
    atomic_uint seq;     /* odd while a writer is copying a new matrix into shown */
    struct companion_qr shown;
    atomic_uint_least64_t asked_ms; /* the last ask, 0: none */
    char url[96];                   /* what shown encodes */
    bool showing;                   /* the game thread's account of "wanted", for the log */
    char theme[8];
} q = {.theme = "auto"};

void companion_qr_set_theme(const char *theme)
{
    if (theme != NULL && (strcmp(theme, "auto") == 0 || strcmp(theme, "day") == 0 || strcmp(theme, "night") == 0
                          || strcmp(theme, "sun") == 0))
        snprintf(q.theme, sizeof q.theme, "%s", theme);
}

size_t companion_qr_url(uint32_t ip_be, unsigned port, const char *theme, char *out, size_t cap)
{
    const uint8_t *b = (const uint8_t *)&ip_be;
    int n = snprintf(out, cap, "http://%u.%u.%u.%u:%u/?theme=%s", b[0], b[1], b[2], b[3], port, theme);

    return n > 0 && (size_t)n < cap ? (size_t)n : 0;
}

bool companion_qr_encode(const char *text, struct companion_qr *out)
{
    static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_MAX_VERSION)];
    static uint8_t scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_MAX_VERSION)];
    int side;

    out->side = 0;
    if (!qrcodegen_encodeText(text, scratch, code, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN, QR_MAX_VERSION,
                              qrcodegen_Mask_AUTO, true))
        return false;
    side = qrcodegen_getSize(code);
    if (side > COMPANION_QR_MAX_SIDE)
        return false;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++)
            out->dark[y * side + x] = qrcodegen_getModule(code, x, y) ? 1 : 0;
    out->side = side;
    return true;
}

int companion_qr_side(void)
{
    return q.shown.side;
}

static int stop_wanting(void)
{
    int was = q.showing;

    atomic_store_explicit(&q.asked_ms, 0, memory_order_release);
    q.showing = false;
    return was ? -1 : 0;
}

int companion_qr_wanted(bool wanted, uint32_t ip_be, unsigned port)
{
    char url[sizeof q.url];
    int event;

    if (!wanted || ip_be == 0)
        return stop_wanting();
    if (companion_qr_url(ip_be, port, q.theme, url, sizeof url) == 0)
        return stop_wanting();
    if (strcmp(url, q.url) != 0) {
        struct companion_qr fresh;

        if (!companion_qr_encode(url, &fresh))
            return stop_wanting();
        atomic_fetch_add_explicit(&q.seq, 1, memory_order_acq_rel); /* odd: writing */
        q.shown = fresh;
        snprintf(q.url, sizeof q.url, "%s", url);
        atomic_fetch_add_explicit(&q.seq, 1, memory_order_release); /* even: done */
    }
    event = q.showing ? 0 : 1;
    q.showing = true;
    atomic_store_explicit(&q.asked_ms, companion_os_now_ns() / 1000000u + 1u, memory_order_release);
    return event;
}

bool companion_qr_current(struct companion_qr *out)
{
    uint_least64_t asked = atomic_load_explicit(&q.asked_ms, memory_order_acquire);

    if (asked == 0 || companion_os_now_ns() / 1000000u > asked + SHOW_MS)
        return false;
    for (int tries = 0; tries < 8; tries++) {
        unsigned before = atomic_load_explicit(&q.seq, memory_order_acquire), after;

        if (before & 1u)
            continue;
        *out = q.shown;
        after = atomic_load_explicit(&q.seq, memory_order_acquire);
        if (before == after)
            return out->side > 0;
    }
    return false;
}
