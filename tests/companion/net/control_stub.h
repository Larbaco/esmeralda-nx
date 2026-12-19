/*
 * control_stub.h: the fake game thread's phone control, for the net tests (control_stub.c).
 */
#ifndef CONTROL_STUB_H
#define CONTROL_STUB_H

#include <stddef.h>

/* Turns control on or off as the PHONE CONTROL setting would (the server revokes every token when it goes off). */
void fake_control_enable(int on);
/* What the fake game answers to a command: ok, dup, stale, busy, bad, or hold (it never answers: the phone times out
 * and the ring fills). 0, or -1 for a name it does not know. */
int fake_control_mode(const char *name);
/* "ctl on=1 mode=stale kills=0 forgets=3 seen=7 last=n,q,slot,act,arg": what the server handed over. */
void fake_control_report(char *out, size_t cap);

#endif /* CONTROL_STUB_H */
