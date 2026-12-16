/* STUB, replaced by the state worker (docs/COMPANION.md section 4.1). */
#include "companion_state.h"

#include <stdio.h>
#include <string.h>

size_t companion_state_build(char *out, size_t cap, uint32_t seq)
{
    return (size_t)snprintf(out, cap, "{\"v\":1,\"seq\":%u,\"lang\":\"en\",\"scene\":\"title\"}", (unsigned)seq);
}

const char *companion_state_body(const char *json)
{
    const char *p = strstr(json, "\"seq\":");

    return p == NULL ? json : strchr(p, ',') + 1;
}

size_t companion_state_icon(unsigned id, uint8_t *out, size_t cap)
{
    (void)id;
    (void)out;
    (void)cap;
    return 0;
}
