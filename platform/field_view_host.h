/*
 * field_view_host.h: what main sets for the field's widescreen view
 * (field_view.c).
 */
#ifndef FIELD_VIEW_HOST_H
#define FIELD_VIEW_HOST_H

#include <stdbool.h>

/* --wide-check: the field redraws its whole wide view every frame, the
 * reference tools/check-margins.py compares a normal run's margins with. */
void field_view_set_check(bool on);

#endif /* FIELD_VIEW_HOST_H */
