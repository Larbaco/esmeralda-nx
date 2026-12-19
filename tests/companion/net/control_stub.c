/*
 * control_stub.c: phone control as the net tests' fake game thread has it: OFF. companion_net.c asks
 * companion_control_enabled() before it routes a POST, and calls the ring when control is on; the v1.1 tests run the
 * server with control OFF (no route of v2 exists: POST is 405 as it was), so this is all they need.
 * Set COMPANION_FAKE_CONTROL=1 for a server that has the routes and a ring that answers nothing.
 */
#include <stdlib.h>

#include "companion_control.h"

bool companion_control_enabled(void)
{
    return getenv("COMPANION_FAKE_CONTROL") != NULL;
}

void companion_control_set_enabled(bool on)
{
    (void)on;
}

void companion_control_forget(unsigned slot)
{
    (void)slot;
}

bool companion_ctl_submit(const struct companion_cmd *cmd)
{
    (void)cmd;
    return true;
}

bool companion_ctl_reap(struct companion_res *out)
{
    (void)out;
    return false;
}
