/*
 * companion_json.c: the fixed-buffer JSON writer (companion_json.h).
 */
#include "companion_json.h"

#include <stdio.h>
#include <string.h>

#define MAX_DEPTH 32u

void jw_init(struct jw *w, char *buf, size_t cap)
{
    *w = (struct jw){.buf = buf, .cap = cap};
    if (cap > 0)
        buf[0] = '\0';
    else
        w->overflow = true;
}

/* n bytes of text; always leaves room for the NUL. */
static void put(struct jw *w, const char *text, size_t n)
{
    if (w->overflow)
        return;
    if (w->len + n + 1 > w->cap) {
        w->overflow = true;
        return;
    }
    memcpy(w->buf + w->len, text, n);
    w->len += n;
    w->buf[w->len] = '\0';
}

static void put_char(struct jw *w, char c)
{
    put(w, &c, 1);
}

/* The comma that separates this value from the one before it. */
static void separate(struct jw *w)
{
    if (w->after_key) {
        w->after_key = false;
        return;
    }
    if (w->depth > 0 && (w->has_item >> w->depth & 1u))
        put_char(w, ',');
    if (w->depth > 0)
        w->has_item |= 1u << w->depth;
}

static void scope_begin(struct jw *w, char c)
{
    separate(w);
    put_char(w, c);
    if (w->depth + 1 >= MAX_DEPTH) {
        w->overflow = true;
        return;
    }
    w->depth++;
    w->has_item &= ~(1u << w->depth);
}

static void scope_end(struct jw *w, char c)
{
    if (w->depth == 0) {
        w->overflow = true;
        return;
    }
    w->depth--;
    put_char(w, c);
}

void jw_obj_begin(struct jw *w)
{
    scope_begin(w, '{');
}

void jw_obj_end(struct jw *w)
{
    scope_end(w, '}');
}

void jw_arr_begin(struct jw *w)
{
    scope_begin(w, '[');
}

void jw_arr_end(struct jw *w)
{
    scope_end(w, ']');
}

void jw_key(struct jw *w, const char *key)
{
    separate(w);
    put_char(w, '"');
    put(w, key, strlen(key));
    put(w, "\":", 2);
    w->after_key = true;
}

void jw_int(struct jw *w, long value)
{
    char text[24];
    int n = snprintf(text, sizeof text, "%ld", value);

    separate(w);
    put(w, text, (size_t)n);
}

static void jw_bool(struct jw *w, bool value)
{
    separate(w);
    put(w, value ? "true" : "false", value ? 4 : 5);
}

void jw_null(struct jw *w)
{
    separate(w);
    put(w, "null", 4);
}

void jw_str(struct jw *w, const char *utf8)
{
    static const char hex[] = "0123456789abcdef";

    separate(w);
    put_char(w, '"');
    for (const unsigned char *p = (const unsigned char *)utf8; *p != '\0'; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = {'\\', (char)*p};

            put(w, esc, 2);
        } else if (*p < 0x20) {
            char esc[6] = {'\\', 'u', '0', '0', hex[*p >> 4], hex[*p & 15]};

            put(w, esc, 6);
        } else {
            put_char(w, (char)*p);
        }
    }
    put_char(w, '"');
}

void jw_kint(struct jw *w, const char *key, long value)
{
    jw_key(w, key);
    jw_int(w, value);
}

void jw_kbool(struct jw *w, const char *key, bool value)
{
    jw_key(w, key);
    jw_bool(w, value);
}

void jw_kstr(struct jw *w, const char *key, const char *utf8)
{
    jw_key(w, key);
    jw_str(w, utf8);
}

struct jw_mark jw_mark(const struct jw *w)
{
    return (struct jw_mark){w->len, w->depth, w->has_item, w->after_key};
}

void jw_rollback(struct jw *w, const struct jw_mark *mark)
{
    w->len = mark->len;
    w->depth = mark->depth;
    w->has_item = mark->has_item;
    w->after_key = mark->after_key;
    w->overflow = false;
    w->buf[w->len] = '\0';
}
