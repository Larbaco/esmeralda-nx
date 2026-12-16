/* STUB, replaced by the net worker (companion_net.h). */
#include "companion_net.h"

void companion_net_status(struct companion_net_status *out)
{
    out->state = COMPANION_NET_STOPPED;
}
void companion_net_main(const struct companion_net_cfg *cfg)
{
    (void)cfg;
}
void companion_net_prepare(void) {}
void companion_net_request_stop(void) {}
