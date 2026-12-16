/*
 * json_test.c: the snapshot's JSON writer (platform/companion_json.c): the
 * commas, the escapes, the overflow, the rollback.
 * usage: json_test
 */
#include <stdio.h>
#include <string.h>

#include "companion_json.h"

static unsigned failed;

static void expect(const char *name, const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL %s: got %s, want %s\n", name, got, want);
        failed++;
    }
}

int main(void)
{
    char buf[256];
    struct jw w;
    struct jw_mark mark;

    jw_init(&w, buf, sizeof buf);
    jw_obj_begin(&w);
    jw_kint(&w, "a", -7);
    jw_kbool(&w, "b", true);
    jw_key(&w, "c");
    jw_arr_begin(&w);
    jw_int(&w, 1);
    jw_null(&w);
    jw_obj_begin(&w);
    jw_obj_end(&w);
    jw_arr_begin(&w);
    jw_arr_end(&w);
    jw_arr_end(&w);
    jw_kstr(&w, "d", "q\"b\\n\n\t\x01 \xC3\xA3\xE2\x80\xA6 </script>");
    jw_obj_end(&w);
    expect("commas and escapes", buf,
           "{\"a\":-7,\"b\":true,\"c\":[1,null,{},[]],\"d\":\"q\\\"b\\\\n\\u000a\\u0009\\u0001 \xC3\xA3\xE2\x80\xA6 </script>\"}");
    if (w.overflow)
        failed++;

    jw_init(&w, buf, 12);
    jw_obj_begin(&w);
    jw_kstr(&w, "key", "a long value that does not fit");
    jw_obj_end(&w);
    if (!w.overflow || strlen(buf) >= 12) {
        printf("FAIL overflow: %d \"%s\"\n", w.overflow, buf);
        failed++;
    }
    expect("overflow keeps a NUL-ended prefix of the text", buf, "{\"key\":\"a l");

    jw_init(&w, buf, sizeof buf);
    jw_obj_begin(&w);
    jw_kint(&w, "x", 1);
    mark = jw_mark(&w);
    jw_key(&w, "bag");
    jw_arr_begin(&w);
    jw_int(&w, 1);
    jw_rollback(&w, &mark);
    jw_kbool(&w, "truncated", true);
    jw_obj_end(&w);
    expect("rollback", buf, "{\"x\":1,\"truncated\":true}");

    printf("%s\n", failed ? "FAIL json" : "ok: json writer");
    return failed != 0;
}
