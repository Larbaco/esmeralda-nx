/*
 * companion_mailbox.h: the only object the game thread and the server thread
 * share (besides the atomics below). A wait-free single-producer,
 * single-consumer triple buffer of snapshot texts: the game thread never
 * waits for the network, and the server never sees a half-written text.
 */
#ifndef COMPANION_MAILBOX_H
#define COMPANION_MAILBOX_H

#include <stdint.h>

#define COMPANION_JSON_MAX 12288u

struct companion_doc {
    uint32_t seq;  /* 1, 2, ...; 0 means no snapshot yet */
    uint32_t size; /* bytes of json, no NUL counted */
    char json[COMPANION_JSON_MAX + 1];
};

/* Before any thread uses it: no snapshot, no demand, no sample. */
void companion_mailbox_reset(void);

/* Game thread. The slot to fill (never NULL); commit publishes it. */
struct companion_doc *companion_mailbox_begin(void);
void companion_mailbox_commit(struct companion_doc *doc);

/* Server thread. The newest committed document if its seq differs from
 * after_seq, else NULL. The pointer stays valid until the next call. */
const struct companion_doc *companion_mailbox_latest(uint32_t after_seq);

/* Game thread: a sample was taken (changed or not) at now_ms (monotonic
 * milliseconds). The server holds a request until the game has sampled after
 * it arrived, so a first paint is never older than one sample. */
void companion_mailbox_note_sample(uint64_t now_ms);
uint64_t companion_mailbox_sampled_ms(void);

/* Server thread: a client asked at now_ms. The game thread skips sampling
 * when nobody asked in the last 5 seconds. */
void companion_mailbox_note_demand(uint64_t now_ms);
uint64_t companion_mailbox_demand_ms(void);

/* Game thread: a snapshot took us microseconds to build; the server thread
 * reports the largest of the last minute in its "stats" line. */
void companion_mailbox_note_build(uint32_t us);
uint32_t companion_mailbox_take_build_max(void);

#endif /* COMPANION_MAILBOX_H */
