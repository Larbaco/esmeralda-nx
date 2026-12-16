/*
 * companion_json.h: a fixed-buffer JSON writer for the snapshot (no malloc,
 * no pret headers). It writes compact text, puts the commas where they go,
 * escapes strings, and never writes past its buffer: a write that does not
 * fit sets `overflow` and the rest of the writes do nothing, so the caller
 * checks once at the end. A mark lets the caller take back what it wrote
 * (the bag, when the text would pass the limit).
 */
#ifndef COMPANION_JSON_H
#define COMPANION_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct jw {
    char *buf;
    size_t cap;       /* bytes of buf that may be used, the NUL included */
    size_t len;
    unsigned depth;   /* open objects and arrays */
    uint32_t has_item; /* bit d: something was written at depth d, so a comma comes first */
    bool after_key;   /* the next value follows a key: no comma */
    bool overflow;
};

struct jw_mark {
    size_t len;
    unsigned depth;
    uint32_t has_item;
    bool after_key;
};

void jw_init(struct jw *w, char *buf, size_t cap);
void jw_obj_begin(struct jw *w);
void jw_obj_end(struct jw *w);
void jw_arr_begin(struct jw *w);
void jw_arr_end(struct jw *w);
/* A key of an object, ASCII with no escapes needed (the schema's own names). */
void jw_key(struct jw *w, const char *key);
void jw_int(struct jw *w, long value);
void jw_bool(struct jw *w, bool value);
void jw_null(struct jw *w);
/* A UTF-8 string, quotes, backslashes and control characters escaped. */
void jw_str(struct jw *w, const char *utf8);
/* key and value in one call. */
void jw_kint(struct jw *w, const char *key, long value);
void jw_kbool(struct jw *w, const char *key, bool value);
void jw_kstr(struct jw *w, const char *key, const char *utf8);

/* Take the mark while nothing has overflowed: a rollback also clears the overflow. */
struct jw_mark jw_mark(const struct jw *w);
void jw_rollback(struct jw *w, const struct jw_mark *mark);

#endif /* COMPANION_JSON_H */
