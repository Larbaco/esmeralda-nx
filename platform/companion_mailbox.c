/*
 * companion_mailbox.c: the triple buffer of companion_mailbox.h.
 *
 * Three slots: the producer owns `back`, the consumer owns `front`, and
 * `middle` holds the slot last committed with a dirty bit. Commit swaps
 * back and middle; a fetch swaps front and middle when the bit is set. Each
 * side touches only the slot it owns, so no lock and no wait.
 */
#include "companion_mailbox.h"

#include <stdatomic.h>
#include <string.h>

#define DIRTY 4u

static struct {
    struct companion_doc slot[3];
    unsigned back;  /* producer only */
    unsigned front; /* consumer only */
    atomic_uint middle;
    atomic_uint_least64_t sampled_ms;
    atomic_uint_least64_t demand_ms;
    atomic_uint build_max_us;
} mb;

void companion_mailbox_reset(void)
{
    memset(mb.slot, 0, sizeof mb.slot);
    mb.back = 0;
    mb.front = 1;
    atomic_store(&mb.middle, 2u);
    atomic_store(&mb.sampled_ms, 0);
    atomic_store(&mb.demand_ms, 0);
    atomic_store(&mb.build_max_us, 0);
}

struct companion_doc *companion_mailbox_begin(void)
{
    return &mb.slot[mb.back];
}

void companion_mailbox_commit(struct companion_doc *doc)
{
    (void)doc; /* always the slot begin returned */
    mb.back = atomic_exchange_explicit(&mb.middle, mb.back | DIRTY, memory_order_acq_rel) & 3u;
}

const struct companion_doc *companion_mailbox_latest(uint32_t after_seq)
{
    if (atomic_load_explicit(&mb.middle, memory_order_acquire) & DIRTY)
        mb.front = atomic_exchange_explicit(&mb.middle, mb.front, memory_order_acq_rel) & 3u;
    if (mb.slot[mb.front].seq == 0 || mb.slot[mb.front].seq == after_seq)
        return NULL;
    return &mb.slot[mb.front];
}

void companion_mailbox_note_sample(uint64_t now_ms)
{
    atomic_store_explicit(&mb.sampled_ms, now_ms, memory_order_release);
}

uint64_t companion_mailbox_sampled_ms(void)
{
    return atomic_load_explicit(&mb.sampled_ms, memory_order_acquire);
}

void companion_mailbox_note_demand(uint64_t now_ms)
{
    atomic_store_explicit(&mb.demand_ms, now_ms, memory_order_release);
}

uint64_t companion_mailbox_demand_ms(void)
{
    return atomic_load_explicit(&mb.demand_ms, memory_order_acquire);
}

void companion_mailbox_note_build(uint32_t us)
{
    if (us > atomic_load_explicit(&mb.build_max_us, memory_order_relaxed))
        atomic_store_explicit(&mb.build_max_us, us, memory_order_relaxed);
}

uint32_t companion_mailbox_take_build_max(void)
{
    return atomic_exchange_explicit(&mb.build_max_us, 0, memory_order_relaxed);
}
