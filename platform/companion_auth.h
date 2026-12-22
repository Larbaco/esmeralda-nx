/*
 * companion_auth.h: the PIN, the session tokens and the limits of phone control (docs/COMPANION.md, "The PIN"). Pure: no
 * socket, no clock of its own (every call is given `now`), no pret; the server thread calls it, and the tests
 * drive it with a fake clock and a fake random source.
 *
 * The PIN is 6 digits the console makes and shows (auth_pin_make); a phone sends it once to /api/pair and gets a
 * token (16 random bytes as 26 base32 characters) to send as the X-Companion-Token header with every command.
 * Tokens live in RAM only: a restart, PHONE CONTROL turned off, or a new PIN revokes them all.
 *
 * Two threads meet here, and only here: the game thread makes and publishes the PIN (auth_publish_pin), the server
 * thread adopts it (auth_sync). Everything else is the server thread's alone.
 */
#ifndef COMPANION_AUTH_H
#define COMPANION_AUTH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUTH_PIN_DIGITS 6u
#define AUTH_TOKEN_CHARS 26u /* 16 bytes, base32, no padding */
#define AUTH_TOKEN_SLOTS 4u

/* The limits (milliseconds), in one place so the doc and the tests quote them. The counts can be set at the compiler's
 * command line (-DAUTH_PEER_FAILS=1000) for a test that cannot wait half an hour to reach the kill; the shipped build
 * never does (tests/companion/net.sh builds one extra driver that does, and says so). */
#define AUTH_TOKEN_IDLE_MS (2u * 3600u * 1000u)      /* a token unused this long dies */
#define AUTH_TOKEN_LIFE_MS (12u * 3600u * 1000u)     /* and none lives longer than this, used or not */
#ifndef AUTH_PEER_FAILS
#define AUTH_PEER_FAILS 5u                           /* wrong PINs in a row from one address before it is locked out */
#endif
#define AUTH_PEER_LOCK_MS 30000u                     /* the first lockout; doubles at each further one, up to: */
#define AUTH_PEER_LOCK_MAX_MS (15u * 60u * 1000u)
#ifndef AUTH_GLOBAL_FAILS
#define AUTH_GLOBAL_FAILS 10u                        /* wrong PINs from anyone within the window: pairing stops for all */
#endif
#define AUTH_GLOBAL_WINDOW_MS (10u * 60u * 1000u)
#define AUTH_GLOBAL_LOCK_MS (15u * 60u * 1000u)
#ifndef AUTH_KILL_FAILS
#define AUTH_KILL_FAILS 30u                          /* wrong PINs since the PIN was set: control turns itself off */
#endif
#ifndef AUTH_CMD_BURST
#define AUTH_CMD_BURST 20u                           /* commands a token may send at once ... */
#endif
#ifndef AUTH_CMD_PER_SEC
#define AUTH_CMD_PER_SEC 10u                         /* ... and per second after that */
#endif

/* The server thread's start (and the tests'): everything forgotten. pin: AUTH_PIN_DIGITS ASCII digits (copied), or NULL
 * for none until auth_sync adopts the published one. random: the OS's cryptographic source (companion_os_random). */
void auth_init(const char *pin, int (*random)(void *buf, size_t n));

/* Six uniformly random digits in out (with its end): 32 random bits, drawn again at 4,294,000,000 or more so that the
 * remainder modulo 10^6 has no bias. 0, or -1 when there is no randomness: no PIN is made from nothing. */
int auth_pin_make(int (*random)(void *buf, size_t n), char out[AUTH_PIN_DIGITS + 1]);

/* Any thread: the PIN the server must use from now on (NULL: none), as the game thread keeps it. A new PIN ends every
 * token and every lockout and counter, as a restart would. */
void auth_publish_pin(const char *pin);
/* Server thread, every pass of its loop (one atomic load): adopts what auth_publish_pin published since. True when it
 * did, so that the caller can log it. */
bool auth_sync(void);

enum auth_pair {
    AUTH_PAIR_OK,
    AUTH_PAIR_WRONG,  /* left = tries before this address is locked out */
    AUTH_PAIR_LOCKED, /* this address is locked out: wait_s */
    AUTH_PAIR_GLOBAL, /* too many wrong PINs from everyone: wait_s */
    AUTH_PAIR_KILLED, /* AUTH_KILL_FAILS wrong PINs since the PIN was set: control must go off, the PIN rotate */
    AUTH_PAIR_BAD,    /* not 6 digits (counts as a wrong PIN) */
    AUTH_PAIR_NORNG,  /* no randomness: no token can be made */
    AUTH_PAIR_NOPIN,  /* the console has no PIN (it makes one when control is turned on): nothing can pair */
};

struct auth_pair_out {
    char token[AUTH_TOKEN_CHARS + 1];
    unsigned slot;
    unsigned left, wait_s;
    uint64_t ttl_s;
};

/* peer: the address in network order. */
enum auth_pair auth_pair(uint32_t peer, const char *pin, size_t n, uint64_t now_ms, struct auth_pair_out *out);

/* The slot of a live token, or -1; refreshes its idle clock. */
int auth_token(const char *token, size_t n, uint64_t now_ms);

/* A token's command budget: false when it sends faster than the limit. */
bool auth_command_ok(unsigned slot, uint64_t now_ms);

/* Every token dies (control off, a new PIN, a restart). */
void auth_revoke_all(void);
/* One token dies (the phone's "forget this phone"). */
void auth_revoke(unsigned slot);

/* Counters for the stats line and the tests. */
unsigned auth_live_tokens(void);
unsigned auth_wrong_total(void);

#endif /* COMPANION_AUTH_H */
