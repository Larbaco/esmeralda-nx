/*
 * companion_auth.c: companion_auth.h. Server thread only (one owner, no locks).
 */
#include "companion_auth.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

struct token {
    bool live;
    char text[AUTH_TOKEN_CHARS + 1];
    uint64_t born_ms, used_ms;
    uint32_t budget_x1000; /* command tokens, in thousandths */
    uint64_t budget_ms;
};

struct peer {
    uint32_t addr;
    unsigned fails, strikes;
    uint64_t locked_until_ms, seen_ms;
};

#define PEERS 8u
#define WRONG_RING AUTH_GLOBAL_FAILS

static struct {
    char pin[AUTH_PIN_DIGITS + 1];
    bool have_pin;
    int (*random)(void *, size_t);
    struct token token[AUTH_TOKEN_SLOTS];
    struct peer peer[PEERS];
    uint64_t wrong_at[WRONG_RING]; /* the times of the last wrong PINs (a ring), for the global window */
    unsigned wrong_next, wrong_total;
    uint64_t global_until_ms;
    bool killed;
    uint32_t synced; /* the generation of auth_publish_pin this state was built from */
} a;

/* What the game thread published: the generation in the high word, bit 20 "there is a PIN", the PIN's value below. */
static _Atomic uint64_t published;
#define PUBLISHED_HAS (UINT64_C(1) << 20)
#define PUBLISHED_VALUE (PUBLISHED_HAS - 1u)

static bool same(const char *x, const char *y, size_t n) /* constant time */
{
    unsigned char d = 0;

    for (size_t i = 0; i < n; i++)
        d |= (unsigned char)(x[i] ^ y[i]);
    return d == 0;
}

void auth_init(const char *pin, int (*random)(void *, size_t))
{
    memset(&a, 0, sizeof a);
    a.random = random;
    if (pin != NULL && strlen(pin) == AUTH_PIN_DIGITS) {
        memcpy(a.pin, pin, AUTH_PIN_DIGITS);
        a.have_pin = true;
        a.synced = (uint32_t)(atomic_load_explicit(&published, memory_order_acquire) >> 32); /* this PIN stands */
    }
}

int auth_pin_make(int (*random)(void *, size_t), char out[AUTH_PIN_DIGITS + 1])
{
    for (unsigned tries = 0; tries < 16u && random != NULL; tries++) {
        uint32_t v;

        if (random(&v, sizeof v) != 0)
            return -1;
        if (v >= 4294000000u)
            continue; /* the top of the range would make the low values likelier */
        snprintf(out, AUTH_PIN_DIGITS + 1, "%06u", (unsigned)(v % 1000000u));
        return 0;
    }
    return -1;
}

void auth_publish_pin(const char *pin)
{
    uint64_t old = atomic_load_explicit(&published, memory_order_relaxed);
    uint64_t cell = ((old >> 32) + 1) << 32;

    if (pin != NULL && strlen(pin) == AUTH_PIN_DIGITS) {
        unsigned value = 0;

        for (unsigned i = 0; i < AUTH_PIN_DIGITS; i++)
            value = value * 10u + (unsigned)(pin[i] - '0');
        cell |= PUBLISHED_HAS | value;
    }
    atomic_store_explicit(&published, cell, memory_order_release);
}

bool auth_sync(void)
{
    uint64_t cell = atomic_load_explicit(&published, memory_order_acquire);
    int (*random)(void *, size_t) = a.random;

    if ((uint32_t)(cell >> 32) == a.synced)
        return false;
    memset(&a, 0, sizeof a);
    a.random = random;
    a.synced = (uint32_t)(cell >> 32);
    if (cell & PUBLISHED_HAS) {
        snprintf(a.pin, sizeof a.pin, "%06u", (unsigned)(cell & PUBLISHED_VALUE) % 1000000u);
        a.have_pin = true;
    }
    return true;
}

void auth_revoke_all(void)
{
    memset(a.token, 0, sizeof a.token);
}

void auth_revoke(unsigned slot)
{
    if (slot < AUTH_TOKEN_SLOTS)
        memset(&a.token[slot], 0, sizeof a.token[slot]);
}

unsigned auth_live_tokens(void)
{
    unsigned n = 0;

    for (unsigned i = 0; i < AUTH_TOKEN_SLOTS; i++)
        n += a.token[i].live;
    return n;
}

unsigned auth_wrong_total(void)
{
    return a.wrong_total;
}

static struct peer *peer_of(uint32_t addr, uint64_t now)
{
    struct peer *oldest = &a.peer[0];

    for (unsigned i = 0; i < PEERS; i++) {
        if (a.peer[i].addr == addr && a.peer[i].seen_ms != 0) {
            a.peer[i].seen_ms = now | 1u;
            return &a.peer[i];
        }
        if (a.peer[i].seen_ms < oldest->seen_ms)
            oldest = &a.peer[i];
    }
    memset(oldest, 0, sizeof *oldest);
    oldest->addr = addr;
    oldest->seen_ms = now | 1u;
    return oldest;
}

static unsigned secs_left(uint64_t until, uint64_t now)
{
    return until > now ? (unsigned)((until - now + 999u) / 1000u) : 0;
}

/* Wrong PINs within the last window, counting the one that just happened. */
static unsigned wrong_in_window(uint64_t now)
{
    unsigned n = 0;

    for (unsigned i = 0; i < WRONG_RING; i++)
        n += a.wrong_at[i] != 0 && now - a.wrong_at[i] < AUTH_GLOBAL_WINDOW_MS;
    return n;
}

static void base32(const uint8_t *in, size_t n, char *out)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    unsigned bits = 0, value = 0, k = 0;

    for (size_t i = 0; i < n; i++) {
        value = (value << 8) | in[i];
        bits += 8;
        while (bits >= 5) {
            out[k++] = alphabet[(value >> (bits - 5)) & 31u];
            bits -= 5;
        }
    }
    if (bits > 0)
        out[k++] = alphabet[(value << (5 - bits)) & 31u];
    out[k] = '\0';
}

enum auth_pair auth_pair(uint32_t peer_addr, const char *pin, size_t n, uint64_t now, struct auth_pair_out *out)
{
    struct peer *p;
    bool digits = n == AUTH_PIN_DIGITS;

    memset(out, 0, sizeof *out);
    if (!a.have_pin)
        return AUTH_PAIR_NOPIN;
    if (a.killed)
        return AUTH_PAIR_KILLED;
    if (now < a.global_until_ms) {
        out->wait_s = secs_left(a.global_until_ms, now);
        return AUTH_PAIR_GLOBAL;
    }
    p = peer_of(peer_addr, now);
    if (now < p->locked_until_ms) {
        out->wait_s = secs_left(p->locked_until_ms, now);
        return AUTH_PAIR_LOCKED;
    }
    for (size_t i = 0; digits && i < n; i++)
        digits = pin[i] >= '0' && pin[i] <= '9';
    if (digits && same(pin, a.pin, AUTH_PIN_DIGITS)) {
        uint8_t raw[16];
        struct token *t = &a.token[0];

        if (a.random == NULL || a.random(raw, sizeof raw) != 0)
            return AUTH_PAIR_NORNG;
        p->fails = 0;
        for (unsigned i = 0; i < AUTH_TOKEN_SLOTS; i++) { /* a free slot, else the one used longest ago */
            if (!a.token[i].live) {
                t = &a.token[i];
                break;
            }
            if (a.token[i].used_ms < t->used_ms)
                t = &a.token[i];
        }
        memset(t, 0, sizeof *t);
        t->live = true;
        base32(raw, sizeof raw, t->text);
        t->born_ms = t->used_ms = now;
        t->budget_x1000 = AUTH_CMD_BURST * 1000u;
        t->budget_ms = now;
        memcpy(out->token, t->text, sizeof out->token);
        out->slot = (unsigned)(t - a.token);
        out->ttl_s = AUTH_TOKEN_LIFE_MS / 1000u;
        return AUTH_PAIR_OK;
    }
    /* a wrong PIN, or not 6 digits */
    a.wrong_total++;
    a.wrong_at[a.wrong_next++ % WRONG_RING] = now;
    p->fails++;
    if (a.wrong_total >= AUTH_KILL_FAILS) {
        a.killed = true;
        return AUTH_PAIR_KILLED;
    }
    if (wrong_in_window(now) >= AUTH_GLOBAL_FAILS) {
        a.global_until_ms = now + AUTH_GLOBAL_LOCK_MS;
        out->wait_s = secs_left(a.global_until_ms, now);
        return AUTH_PAIR_GLOBAL;
    }
    if (p->fails >= AUTH_PEER_FAILS) {
        uint64_t lock = (uint64_t)AUTH_PEER_LOCK_MS << (p->strikes < 5 ? p->strikes : 5);

        if (lock > AUTH_PEER_LOCK_MAX_MS)
            lock = AUTH_PEER_LOCK_MAX_MS;
        p->strikes++;
        p->fails = 0;
        p->locked_until_ms = now + lock;
        out->wait_s = secs_left(p->locked_until_ms, now);
        return AUTH_PAIR_LOCKED;
    }
    out->left = AUTH_PEER_FAILS - p->fails;
    return digits ? AUTH_PAIR_WRONG : AUTH_PAIR_BAD;
}

int auth_token(const char *token, size_t n, uint64_t now)
{
    int found = -1;

    if (n != AUTH_TOKEN_CHARS)
        return -1;
    for (unsigned i = 0; i < AUTH_TOKEN_SLOTS; i++) {
        struct token *t = &a.token[i];

        if (!t->live)
            continue;
        if (now - t->born_ms >= AUTH_TOKEN_LIFE_MS || now - t->used_ms >= AUTH_TOKEN_IDLE_MS) {
            memset(t, 0, sizeof *t);
            continue;
        }
        if (same(token, t->text, AUTH_TOKEN_CHARS))
            found = (int)i; /* every slot is compared: the time does not say which one matched */
    }
    if (found >= 0)
        a.token[found].used_ms = now;
    return found;
}

bool auth_command_ok(unsigned slot, uint64_t now)
{
    struct token *t;
    uint64_t add;

    if (slot >= AUTH_TOKEN_SLOTS || !a.token[slot].live)
        return false;
    t = &a.token[slot];
    add = (now - t->budget_ms) * AUTH_CMD_PER_SEC; /* thousandths of a command: ms * per-second */
    t->budget_x1000 = (uint32_t)((t->budget_x1000 + add > AUTH_CMD_BURST * 1000u) ? AUTH_CMD_BURST * 1000u : t->budget_x1000 + add);
    t->budget_ms = now;
    if (t->budget_x1000 < 1000u)
        return false;
    t->budget_x1000 -= 1000u;
    return true;
}
