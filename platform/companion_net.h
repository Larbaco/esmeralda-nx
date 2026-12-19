/*
 * companion_net.h: the server thread's side. HTTP/1.1 and SSE over BSD
 * sockets, one thread, every socket non-blocking, so a silent or slow client
 * never delays another. It knows nothing of pret: it moves the mailbox's
 * bytes (companion_mailbox.h), embedded files (companion_assets) and icons
 * (a callback). No allocation after start, no file is ever opened for a
 * request.
 *
 * Routes (a fixed table; other paths 404, other methods 405):
 *   GET /, /app.js, /app.css     the embedded bundle (companion_assets)
 *   GET /api/state               the latest snapshot, application/json
 *   GET /api/events              SSE: the snapshot on connect, then one
 *                                "id: SEQ\ndata: JSON\n\n" per new seq,
 *                                ": ping" + "event: hb" every 15 s, "retry: 2000" first
 *   GET /api/icon/<n>            companion_net_cfg.icon bytes, octet-stream
 *   GET /api/frame/<n>           the game's window frame n (art kind 1)
 *   GET /api/front/<n>[s]        a Pokemon's front picture, "s" for its shiny palette (kind 2)
 *   GET /api/item/<n>            an item's 24x24 icon (kind 3)
 *   GET /api/trainer/<n>         a trainer's picture (kind 4)
 *   GET /api/health              {"v":1,"up":SECONDS}
 * Every API answer is Cache-Control: no-store. No CORS header is ever sent.
 * The bundle is Content-Security-Policy: default-src 'self'; img-src 'self'
 * data: blob:; frame-ancestors 'none' (blob: for the window frame the page
 * builds from the game's tiles).
 *
 * Refusals (each logged as "reject ADDR reason=..."): 403 when the peer is
 * neither 127.0.0.1 nor in the console's subnet (address and mask from
 * companion_os_address), 403 when the Host header names neither the console's
 * address, "localhost" nor "127.0.0.1" (DNS rebinding), 503 for a fifth
 * client, 414 for a request line over 1 KiB, 431 for headers over 2 KiB, 400
 * for garbage, 405 and 404 as above; a client that has not finished its
 * headers 2 s after connecting is closed. HEAD is not supported (405).
 */
#ifndef COMPANION_NET_H
#define COMPANION_NET_H

#include <stddef.h>
#include <stdint.h>

#define COMPANION_MAX_CLIENTS 4u

/*
 * The sockets the server may have open at once, and the budget the console's socket driver is given for them.
 * The Switch's bsd service shares one transfer memory among every TCP socket's buffers, in units of
 * SocketInitConfig.sb_efficiency sockets (companion_os_nx.c): a connection that cannot get its buffers is never
 * answered at the TCP level (no accept, no RST, no log line on our side), and the phone waits. The first real
 * console test of v1 (2026-12-19) showed exactly that with a budget of one: the page's "/" was served and every
 * follow-up connection of the browser (the stylesheet, the script) never arrived. So the server keeps its own open
 * sockets under the budget: the listener, at most COMPANION_MAX_CLIENTS clients, at most COMPANION_LINGER_SLOTS
 * finished connections waiting for their peer to close, and the one being accepted. libnx documents sb_efficiency
 * as 1 to 8 ("standard values").
 */
#define COMPANION_LINGER_SLOTS 2u
#define COMPANION_SOCKET_BUDGET (1u + COMPANION_MAX_CLIENTS + COMPANION_LINGER_SLOTS + 1u)
_Static_assert(COMPANION_SOCKET_BUDGET <= 8u, "libnx documents sb_efficiency up to 8");

struct companion_net_cfg {
    unsigned port;        /* first port to try; 0: let the OS pick (tests) */
    unsigned port_tries;  /* ports tried upward from port (10: 8765 to 8774) */
    const char *pin;      /* v2 phone control: the 6 digits of the PIN, or NULL (companion_auth.h); with control off, unused */
    /* Any thread. One line, no newline; the callee adds "companion: ". */
    void (*log)(const char *line);
    /* Server thread. Writes the icon for id (32 bytes of palette, then 1024 of
     * tiles) into out and returns its size, or returns 0 for an unknown id.
     * Reads only data that never changes after start-up. */
    size_t (*icon)(unsigned id, uint8_t *out, size_t cap);
    /* Server thread. The other pictures, straight from the game's RAM tables:
     * kind is one of COMPANION_ART_*, id the number in the path, shiny 1 for
     * "<n>s". Writes the picture (32 bytes of palette, then the pixels) into
     * out and returns its size, or 0 for an unknown id. Reads only data that
     * never changes after start-up. */
    size_t (*art)(unsigned kind, unsigned id, unsigned shiny, uint8_t *out, size_t cap);
    /* Server thread (v2, /api/region): the Hoenn map's picture and sections, a buffer that never changes, or 0. */
    size_t (*region)(const uint8_t **out);
};

enum companion_art_kind {
    COMPANION_ART_FRAME = 1, /* 32 B palette + 9 tiles of 4bpp: a 3x3 window frame */
    COMPANION_ART_FRONT,     /* 32 B palette + 64x64 4bpp (8x8 tiles in order) */
    COMPANION_ART_ITEM,      /* 32 B palette + 24x24 4bpp */
    COMPANION_ART_TRAINER,   /* 32 B palette + 64x64 4bpp */
    COMPANION_ART_KINDS
};

struct companion_asset {
    const char *path; /* "/", "/app.js", "/app.css" */
    const char *type; /* "text/html; charset=utf-8" ... */
    const uint8_t *data;
    size_t size;
};
/* Generated by tools/companion/embed.py from the files of web/companion (companion_web.c). */
extern const struct companion_asset companion_assets[];
extern const unsigned companion_asset_count;

enum companion_net_state {
    COMPANION_NET_STOPPED,
    COMPANION_NET_STARTING,   /* the thread runs, no listener yet */
    COMPANION_NET_NO_NETWORK, /* the console has no address; retrying */
    COMPANION_NET_LISTENING,
};

struct companion_net_status {
    enum companion_net_state state;
    uint32_t ip_be; /* the console's address, network order, 0 when none */
    uint16_t port;  /* the bound port, host order */
    unsigned clients;
    uint64_t requests, events, errors, rebuilds; /* since the thread started */
};

/* Any thread: the state as of the last server loop (relaxed atomics). */
void companion_net_status(struct companion_net_status *out);

/* The server thread's body: brings the network up (companion_os_net_up),
 * listens, serves until companion_net_request_stop(), then closes every
 * socket and brings the network down. Any socket error, a poll error on the
 * listener or a change of the console's address (polled every second, logged
 * as "address ...") closes every client and rebuilds the listener (logged as
 * "error op=... errno=N; listener rebuilt (n=K)" or "address changed; listener
 * rebuilt"). While there is no address the state is NO_NETWORK and nothing
 * listens. Every loop wakes within 250 ms (100 ms with a stream open), so a stop request is quick. Logs:
 *   net up (socket init ok, nifm ok) | address A.B.C.D/N | address none
 *   listening 0.0.0.0:PORT | client A.B.C.D connect path=P clients=N/4
 *   client closed reason=eof|error|ping|stalled|server served=N bytes=B
 *   reject A.B.C.D reason=subnet|host|full|method|bad-request|timeout|path
 *   error op=... errno=N; listener rebuilt (n=K)
 *   stats 60s: requests=R events=E clients=C build_us_max=U battery=P% charging=0|1
 *   stopped: S served, E errors, R rebuilds */
void companion_net_main(const struct companion_net_cfg *cfg);

/* Game thread, before the thread starts: clears an earlier stop request and
 * sets the state to STARTING. */
void companion_net_prepare(void);

/* Any thread: ask companion_net_main to return (it keeps the request until
 * companion_net_prepare). */
void companion_net_request_stop(void);

#endif /* COMPANION_NET_H */
