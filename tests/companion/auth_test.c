/*
 * auth_test.c: the PIN, the tokens and the limits of phone control (platform/companion_auth.c), against a fake clock
 * and a fake random source: every limit of docs/COMPANION.md's v2 section, by its number.
 *   cc -std=gnu17 -fsanitize=address,undefined -Iplatform tests/companion/auth_test.c platform/companion_auth.c -o auth_test
 */
#include <stdio.h>
#include <string.h>

#include "companion_auth.h"

static int failed;
static unsigned rng_calls;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed = 1; } } while (0)

static int fake_random(void *buf, size_t n)
{
    unsigned char *p = buf;

    for (size_t i = 0; i < n; i++)
        p[i] = (unsigned char)(rng_calls * 37u + i * 11u + 5u);
    rng_calls++;
    return 0;
}

static unsigned rng_values[16];
static unsigned rng_next;

static int scripted_random(void *buf, size_t n) /* the next of rng_values, as a 32-bit draw */
{
    unsigned v = rng_values[rng_next++ % 16u];

    if (n != sizeof v)
        return -1;
    memcpy(buf, &v, sizeof v);
    return 0;
}

static int fixed_random(void *buf, size_t n)
{
    unsigned v = 123456u;

    if (n != sizeof v)
        return -1;
    memcpy(buf, &v, sizeof v);
    return 0;
}

static int no_random(void *buf, size_t n)
{
    (void)buf; (void)n;
    return -1;
}

#define PIN "482916"
#define S(x) ((uint64_t)(x) * 1000u)

static enum auth_pair pair(uint32_t peer, const char *pin, uint64_t now_s, struct auth_pair_out *out)
{
    return auth_pair(peer, pin, strlen(pin), S(now_s), out);
}

int main(void)
{
    struct auth_pair_out o, o2;
    uint64_t t = 1000;

    /* a token: 26 base32 characters, found again, refused when changed */
    auth_init(PIN, fake_random);
    CHECK(pair(1, PIN, t, &o) == AUTH_PAIR_OK);
    CHECK(strlen(o.token) == AUTH_TOKEN_CHARS);
    CHECK(strspn(o.token, "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567") == AUTH_TOKEN_CHARS);
    CHECK(o.ttl_s == 12 * 3600);
    CHECK(auth_token(o.token, AUTH_TOKEN_CHARS, S(t)) == (int)o.slot);
    {
        char bad[AUTH_TOKEN_CHARS + 1];

        memcpy(bad, o.token, sizeof bad);
        bad[5] = bad[5] == 'A' ? 'B' : 'A';
        CHECK(auth_token(bad, AUTH_TOKEN_CHARS, S(t)) == -1);
        CHECK(auth_token(o.token, AUTH_TOKEN_CHARS - 1, S(t)) == -1);
    }

    /* a wrong PIN says how many tries are left; the right one resets the count */
    auth_init(PIN, fake_random);
    CHECK(pair(1, "000000", t, &o) == AUTH_PAIR_WRONG && o.left == 4);
    CHECK(pair(1, "000001", t, &o) == AUTH_PAIR_WRONG && o.left == 3);
    CHECK(pair(1, "12345", t, &o) == AUTH_PAIR_BAD && o.left == 2); /* not 6 digits: a wrong PIN too */
    CHECK(pair(1, PIN, t, &o) == AUTH_PAIR_OK);
    CHECK(pair(1, "000000", t, &o) == AUTH_PAIR_WRONG && o.left == 4); /* the count started again */

    /* five wrong PINs from one address: locked out 30 s, then 60 s, 120 s ... up to 15 min; others are not */
    auth_init(PIN, fake_random);
    for (int i = 0; i < 4; i++)
        CHECK(pair(7, "000000", t, &o) == AUTH_PAIR_WRONG);
    CHECK(pair(7, "000000", t, &o) == AUTH_PAIR_LOCKED && o.wait_s == 30);
    CHECK(pair(7, PIN, t + 10, &o) == AUTH_PAIR_LOCKED && o.wait_s == 20); /* even the right PIN, while locked out */
    CHECK(pair(8, PIN, t + 10, &o) == AUTH_PAIR_OK);                         /* another address is not */
    CHECK(pair(7, PIN, t + 31, &o) == AUTH_PAIR_OK);                         /* the lockout ended */
    auth_init(PIN, fake_random);
    {
        uint64_t now = t;
        unsigned expect[] = {30, 60, 120, 240, 480, 900, 900}; /* doubles, capped at 15 minutes */

        for (unsigned round = 0; round < 7; round++) {
            enum auth_pair r = AUTH_PAIR_WRONG;

            for (int i = 0; i < 5; i++) {
                r = pair(9, "000000", now, &o);
                if (r == AUTH_PAIR_GLOBAL || r == AUTH_PAIR_KILLED)
                    break;
            }
            if (r == AUTH_PAIR_LOCKED) {
                CHECK(o.wait_s == expect[round]);
                now += expect[round] + 1;
            } else {
                break; /* the global limits take over from here (below) */
            }
        }
    }

    /* ten wrong PINs in ten minutes from anybody: pairing stops for everyone for 15 minutes */
    auth_init(PIN, fake_random);
    for (uint32_t peer = 1; peer <= 4; peer++) {
        CHECK(pair(peer, "000000", t, &o) == AUTH_PAIR_WRONG);
        CHECK(pair(peer, "000000", t, &o) == AUTH_PAIR_WRONG);
    }
    CHECK(pair(5, "000000", t, &o) == AUTH_PAIR_WRONG);
    CHECK(pair(5, "000000", t, &o) == AUTH_PAIR_GLOBAL && o.wait_s == 900); /* the tenth */
    CHECK(pair(6, PIN, t + 100, &o) == AUTH_PAIR_GLOBAL && o.wait_s == 800);
    CHECK(pair(6, PIN, t + 901, &o) == AUTH_PAIR_OK);
    /* the window is ten minutes: nine wrong, then ten minutes of quiet, then one more, is not the tenth */
    auth_init(PIN, fake_random);
    for (uint32_t peer = 1; peer <= 4; peer++) {
        pair(peer, "000000", t, &o);
        pair(peer, "000000", t, &o);
    }
    pair(5, "000000", t, &o);
    CHECK(pair(5, "000000", t + 601, &o) == AUTH_PAIR_WRONG);

    /* thirty wrong PINs since the PIN was set: control turns itself off and the PIN has to be new */
    auth_init(PIN, fake_random);
    {
        uint64_t now = t;
        enum auth_pair last = AUTH_PAIR_WRONG;

        for (int i = 0; i < 200 && last != AUTH_PAIR_KILLED; i++) {
            last = pair((uint32_t)(100 + i), "000000", now, &o); /* a new address each time, spaced out of the limits */
            now += 700;
        }
        CHECK(last == AUTH_PAIR_KILLED);
        CHECK(auth_wrong_total() == AUTH_KILL_FAILS);
        CHECK(pair(1, PIN, now + 99999, &o) == AUTH_PAIR_KILLED); /* and the right PIN no longer works */
    }

    /* tokens: four slots, the least recently used goes; idle for two hours or twelve in all, a token dies */
    auth_init(PIN, fake_random);
    {
        char tok[5][AUTH_TOKEN_CHARS + 1];

        for (int i = 0; i < 4; i++) {
            CHECK(pair(1, PIN, t + (uint64_t)i, &o) == AUTH_PAIR_OK);
            memcpy(tok[i], o.token, sizeof tok[i]);
        }
        CHECK(auth_live_tokens() == 4);
        CHECK(auth_token(tok[0], AUTH_TOKEN_CHARS, S(t + 10)) >= 0); /* slot 0 used again: slot 1 is now the oldest */
        CHECK(pair(1, PIN, t + 11, &o) == AUTH_PAIR_OK);             /* the fifth evicts it */
        memcpy(tok[4], o.token, sizeof tok[4]);
        CHECK(auth_token(tok[1], AUTH_TOKEN_CHARS, S(t + 12)) == -1);
        CHECK(auth_token(tok[0], AUTH_TOKEN_CHARS, S(t + 12)) >= 0);
        CHECK(auth_token(tok[4], AUTH_TOKEN_CHARS, S(t + 12)) >= 0);
        CHECK(auth_token(tok[4], AUTH_TOKEN_CHARS, S(t + 12 + 7199)) >= 0);   /* used within two hours: alive */
        CHECK(auth_token(tok[4], AUTH_TOKEN_CHARS, S(t + 12 + 7199 + 7201)) == -1); /* two hours idle: dead */
        auth_revoke_all();
        CHECK(auth_live_tokens() == 0 && auth_token(tok[0], AUTH_TOKEN_CHARS, S(t + 13)) == -1);
    }
    auth_init(PIN, fake_random);
    CHECK(pair(1, PIN, t, &o) == AUTH_PAIR_OK);
    for (uint64_t at = t; at < t + 12 * 3600; at += 3600) /* used every hour: still dead after twelve */
        CHECK(auth_token(o.token, AUTH_TOKEN_CHARS, S(at)) >= 0);
    CHECK(auth_token(o.token, AUTH_TOKEN_CHARS, S(t + 12 * 3600 + 1)) == -1);

    /* commands: a burst of 20, then 10 a second */
    auth_init(PIN, fake_random);
    CHECK(pair(1, PIN, t, &o) == AUTH_PAIR_OK);
    {
        unsigned ok = 0;

        for (int i = 0; i < 40; i++)
            ok += auth_command_ok(o.slot, S(t));
        CHECK(ok == 20);
        ok = 0;
        for (int i = 0; i < 40; i++)
            ok += auth_command_ok(o.slot, S(t) + 1000 + (uint64_t)i * 100); /* one every 100 ms: 10 a second */
        CHECK(ok >= 39);
        ok = 0;
        for (int i = 0; i < 40; i++)
            ok += auth_command_ok(o.slot, S(t) + 5000 + (uint64_t)i * 50); /* one every 50 ms: 20 a second, half pass */
        CHECK(ok > 18 && ok < 32);
        CHECK(!auth_command_ok(3, S(t)));                                   /* a slot with no token */
    }

    /* no randomness, no token */
    auth_init(PIN, no_random);
    CHECK(pair(1, PIN, t, &o2) == AUTH_PAIR_NORNG && o2.token[0] == '\0');
    /* no PIN, no pairing */
    auth_init(NULL, fake_random);
    CHECK(pair(1, PIN, t, &o2) == AUTH_PAIR_NOPIN);
    /* a PIN that is not 6 characters is refused at init */
    auth_init("12345", fake_random);
    CHECK(pair(1, "12345", t, &o2) == AUTH_PAIR_NOPIN);

    /* the PIN is made from the random source: six digits, no bias at the top of the range, never from nothing */
    {
        char pin[AUTH_PIN_DIGITS + 1];

        CHECK(auth_pin_make(fixed_random, pin) == 0 && strcmp(pin, "123456") == 0);
        CHECK(auth_pin_make(no_random, pin) == -1);
        CHECK(auth_pin_make(NULL, pin) == -1);
        rng_values[0] = 4294000000u;     /* the first draw is in the biased tail: drawn again */
        rng_values[1] = 4294967295u;
        rng_values[2] = 41u;             /* 41 -> "000041": leading zeros stay */
        rng_next = 0;
        CHECK(auth_pin_make(scripted_random, pin) == 0 && strcmp(pin, "000041") == 0 && rng_next == 3);
        rng_values[0] = 4293999999u;     /* the last draw that is used: 4,293,999,999 mod 10^6 = 999,999 */
        rng_next = 0;
        CHECK(auth_pin_make(scripted_random, pin) == 0 && strcmp(pin, "999999") == 0 && rng_next == 1);
        for (int i = 0; i < 16; i++)
            rng_values[i] = 4294000000u + (unsigned)i;
        rng_next = 0;
        CHECK(auth_pin_make(scripted_random, pin) == -1);                               /* 16 tail draws in a row: give up */
        /* the first digit is as likely as any other: 99,000 draws strided over the 32-bit range below the rejected tail */
        {
            unsigned count[10] = {0};

            for (unsigned i = 0; i < 99000u; i++) {
                rng_values[0] = i * 42949u + 7u; /* a stride over the whole 32-bit range */
                rng_next = 0;
                CHECK(auth_pin_make(scripted_random, pin) == 0 && strspn(pin, "0123456789") == AUTH_PIN_DIGITS);
                count[pin[0] - '0']++;
            }
            for (int d = 0; d < 10; d++)
                CHECK(count[d] > 9000 && count[d] < 11000);
        }
    }

    /* a new PIN, published by the game thread and adopted by the server's: every token, lockout and counter goes */
    auth_publish_pin(PIN);
    auth_init(NULL, fake_random);
    CHECK(auth_sync());                                                       /* the first pass adopts what was published */
    CHECK(!auth_sync());                                                      /* and then there is nothing new */
    CHECK(pair(1, PIN, t, &o) == AUTH_PAIR_OK);
    memcpy(&o2, &o, sizeof o2);
    CHECK(auth_token(o2.token, AUTH_TOKEN_CHARS, S(t)) >= 0);
    for (int i = 0; i < 4; i++)
        CHECK(pair(1, "000000", t, &o) == AUTH_PAIR_WRONG);
    CHECK(pair(1, "000000", t, &o) == AUTH_PAIR_LOCKED);                       /* this address is locked */
    CHECK(auth_wrong_total() == 5);
    auth_publish_pin("135790");
    CHECK(auth_sync());
    CHECK(auth_token(o2.token, AUTH_TOKEN_CHARS, S(t)) == -1 && auth_live_tokens() == 0);   /* the old token is dead */
    CHECK(auth_wrong_total() == 0);
    CHECK(pair(1, PIN, t, &o) == AUTH_PAIR_WRONG);                             /* the old PIN is wrong ... */
    CHECK(pair(1, "135790", t + 100, &o) == AUTH_PAIR_OK);                     /* ... the new one pairs, and the lock is lifted */
    auth_publish_pin(NULL);                                                   /* a voided PIN: nothing pairs */
    CHECK(auth_sync());
    CHECK(pair(1, "135790", t + 200, &o) == AUTH_PAIR_NOPIN);
    CHECK(auth_live_tokens() == 0);
    auth_publish_pin("12345");                                                /* only six digits make a PIN */
    CHECK(auth_sync());
    CHECK(pair(1, "12345", t, &o) == AUTH_PAIR_NOPIN);
    /* the kill: thirty wrong PINs void it; a new one brings it back */
    auth_publish_pin(PIN);
    CHECK(auth_sync());
    {
        enum auth_pair last = AUTH_PAIR_WRONG;
        uint64_t now = t + 1000;

        for (int i = 0; i < 200 && last != AUTH_PAIR_KILLED; i++) {
            last = pair((uint32_t)(300 + i), "000000", now, &o);
            now += 700;
        }
        CHECK(last == AUTH_PAIR_KILLED && pair(7, PIN, now + 99999, &o) == AUTH_PAIR_KILLED);
        auth_publish_pin("246810");
        CHECK(auth_sync() && pair(7, "246810", now + 99999, &o) == AUTH_PAIR_OK);
    }

    printf(failed ? "FAIL auth_test\n" : "PASS auth_test: the PIN, the tokens and the limits\n");
    return failed;
}
