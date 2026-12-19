/*
 * control_stub.c: phone control as the net tests' fake game thread has it. companion_net.c asks
 * companion_control_enabled() before it routes a POST, hands every command to companion_ctl_submit() and takes the
 * answer from companion_ctl_reap(); the real ones are platform/companion_control.c, which needs pret. This is the same
 * interface with a fake game behind it: a thread that reads the commands about every millisecond and answers each in
 * the mode a test chose (control_stub.h). Control starts OFF, so the v1.1 tests see no route of v2; COMPANION_FAKE_CONTROL=1
 * in the environment turns it on from the start.
 */
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "companion_control.h"
#include "control_stub.h"

#define RING 8u

enum mode { M_OK, M_DUP, M_STALE, M_BUSY, M_BAD, M_HOLD, M_COUNT };
static const char *const mode_names[M_COUNT] = {"ok", "dup", "stale", "busy", "bad", "hold"};
static const uint8_t mode_result[M_COUNT] = {RES_OK, RES_DUP, RES_STALE, RES_BUSY, RES_BAD, RES_NONE};

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static struct {
    atomic_bool on;
    enum mode mode;
    unsigned kills, forgets, seen;
    struct companion_cmd queue[RING], last;
    unsigned queued;
    struct companion_res results[RING];
    unsigned ready;
    bool started;
} f = {.mode = M_STALE};

static void *answerer(void *unused)
{
    (void)unused;
    for (;;) {
        struct timespec ts = {0, 1000000L};

        nanosleep(&ts, NULL);
        pthread_mutex_lock(&mu);
        if (f.mode != M_HOLD) {
            while (f.queued > 0 && f.ready < RING) {
                struct companion_cmd c = f.queue[0];

                memmove(f.queue, f.queue + 1, (f.queued - 1) * sizeof f.queue[0]);
                f.queued--;
                f.last = c;
                f.seen++;
                f.results[f.ready++] = (struct companion_res){c.ticket, mode_result[f.mode]};
            }
        }
        pthread_mutex_unlock(&mu);
    }
    return NULL;
}

static void start(void)
{
    pthread_t t;

    if (f.started)
        return;
    f.started = true;
    if (pthread_create(&t, NULL, answerer, NULL) == 0)
        pthread_detach(t);
}

__attribute__((constructor)) static void from_environment(void)
{
    if (getenv("COMPANION_FAKE_CONTROL") != NULL)
        fake_control_enable(1);
}

void fake_control_enable(int on)
{
    start();
    atomic_store(&f.on, on != 0);
}

int fake_control_mode(const char *name)
{
    for (unsigned i = 0; i < M_COUNT; i++) {
        if (strcmp(mode_names[i], name) == 0) {
            pthread_mutex_lock(&mu);
            f.mode = (enum mode)i;
            pthread_mutex_unlock(&mu);
            return 0;
        }
    }
    return -1;
}

void fake_control_report(char *out, size_t cap)
{
    pthread_mutex_lock(&mu);
    snprintf(out, cap, "ctl on=%d mode=%s kills=%u forgets=%u seen=%u last=%u,%u,%u,%u,%u", (int)atomic_load(&f.on), mode_names[f.mode],
             f.kills, f.forgets, f.seen, (unsigned)f.last.n, (unsigned)f.last.q, (unsigned)f.last.slot, (unsigned)f.last.act,
             (unsigned)f.last.arg);
    pthread_mutex_unlock(&mu);
}

bool companion_control_enabled(void)
{
    return atomic_load(&f.on);
}

void companion_control_set_enabled(bool on)
{
    fake_control_enable(on);
}

void companion_control_kill(void)
{
    pthread_mutex_lock(&mu);
    f.kills++;
    pthread_mutex_unlock(&mu);
    atomic_store(&f.on, false);
}

void companion_control_forget(unsigned slot)
{
    (void)slot;
    pthread_mutex_lock(&mu);
    f.forgets++;
    pthread_mutex_unlock(&mu);
}

bool companion_ctl_submit(const struct companion_cmd *cmd)
{
    bool ok;

    pthread_mutex_lock(&mu);
    ok = f.queued < RING;
    if (ok)
        f.queue[f.queued++] = *cmd;
    pthread_mutex_unlock(&mu);
    return ok;
}

bool companion_ctl_reap(struct companion_res *out)
{
    bool ok;

    pthread_mutex_lock(&mu);
    ok = f.ready > 0;
    if (ok) {
        *out = f.results[0];
        memmove(f.results, f.results + 1, (f.ready - 1) * sizeof f.results[0]);
        f.ready--;
    }
    pthread_mutex_unlock(&mu);
    return ok;
}
