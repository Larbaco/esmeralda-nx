/*
 * replay.c: the replay script's parser and driver (replay.h has the
 * language). The driver is a state machine stepped once per frame; the game
 * facts and the walking and battle rules are replay_game.c's.
 *
 * The idea of a text script with wait-until and expect on named game facts
 * follows uehlbran's pokeemerald-expansion port (platform/replay.h, MIT,
 * THIRD_PARTY.md); this file is a separate implementation for pret.
 */
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "input.h"
#include "png.h"
#include "frame.h"
#include "replay.h"
#include "replay_game.h"

#define MAX_COMMANDS 4096
#define MAX_TOKENS 24
#define MAX_TERMS 8
#define TEXT_SIZE 160
#define PATH_SIZE 1024

/* Default limits, in frames (60 = 1 s of game time). */
#define DEFAULT_WAIT_MAX 3600u
#define DEFAULT_HOLD_MAX 600u
#define DEFAULT_WALK_MAX 30000u /* battles on the way count too */
#define DEFAULT_BATTLE_MAX 36000u
#define DEFAULT_GRIND_MAX 216000u
#define FACE_MAX 120u
/* Frames walk-to waits for a path before it gives up (an NPC can stand in a
 * corridor for a while). */
#define NO_PATH_MAX 900u
/* Commands one frame may run without waiting (a goto loop guard). */
#define MAX_INSTANT_COMMANDS 10000
#define MAX_CALL_DEPTH 16

enum verb {
    V_WAIT,
    V_PRESS,
    V_HOLD,
    V_HOLD_UNTIL,
    V_PRESS_UNTIL,
    V_WAIT_UNTIL,
    V_AUTO_UNTIL,
    V_MESSAGES_UNTIL,
    V_EXPECT,
    V_WALK,
    V_GRIND,
    V_BATTLE,
    V_FACE,
    V_SCREENSHOT,
    V_DUMP_MAP,
    V_LABEL,
    V_GOTO,
    V_CALL,
    V_RETURN,
    V_LOG,
    V_PAUSE,
};

enum op { OP_NONZERO, OP_ZERO, OP_EQ, OP_NE, OP_LT, OP_LE, OP_GT, OP_GE };

struct term {
    const struct rg_fact *fact;
    long arg;
    enum op op;
    long value;
    unsigned group; /* terms of one group must all hold; any group will do */
};

struct cond {
    struct term terms[MAX_TERMS];
    unsigned count;
    char text[TEXT_SIZE];
};

struct command {
    enum verb verb;
    unsigned line;
    uint16_t keys;
    long n;
    int x[2], y[2];
    uint32_t max;
    bool has_cond;
    struct cond cond;
    char text[TEXT_SIZE];  /* screenshot/dump-map/label/goto name, log text */
    char words[TEXT_SIZE]; /* the line as written, for the log */
    size_t target;         /* goto: the label's command */
};

static struct {
    struct command *commands;
    size_t count;
    char out_dir[PATH_SIZE];
    FILE *log;

    size_t pc;
    bool started;
    uint32_t start;
    uint32_t no_path;
    int leg;
    bool seen_battle;
    long start_map;
    bool target_is_warp;
    uint16_t last_keys;

    size_t calls[MAX_CALL_DEPTH];
    unsigned call_depth;

    long logged_map;
    bool was_in_battle;
    bool battle_logged;
} r;

/* --- the log ------------------------------------------------------------------ */

static void log_line(uint32_t frame, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void log_line(uint32_t frame, const char *format, ...)
{
    char text[512];
    va_list args;

    va_start(args, format);
    (void)vsnprintf(text, sizeof text, format, args);
    va_end(args);
    (void)printf("%8u  %s\n", frame, text);
    (void)fflush(stdout);
    if (r.log != NULL)
        (void)fprintf(r.log, "%8u  %s\n", frame, text);
    if (r.log != NULL)
        (void)fflush(r.log); /* a crash keeps the log up to it */
}

static void where(char *out, size_t size)
{
    const char *map = rg_name_of("MAP_", rg_map());
    int x, y;

    if (!rg_player_pos(&x, &y))
        (void)snprintf(out, size, "-");
    else
        (void)snprintf(out, size, "%s (%d,%d)", map != NULL ? map : "?", x, y);
}

/* --- parsing ------------------------------------------------------------------ */

static int parse_error(const char *path, unsigned line, const char *format, ...) __attribute__((format(printf, 3, 4)));

static int parse_error(const char *path, unsigned line, const char *format, ...)
{
    va_list args;

    (void)fprintf(stderr, "%s:%u: ", path, line);
    va_start(args, format);
    (void)vfprintf(stderr, format, args);
    va_end(args);
    (void)fputc('\n', stderr);
    return -1;
}

static bool parse_long(const char *text, long *out)
{
    char *end;

    errno = 0;
    *out = strtol(text, &end, 0);
    return errno == 0 && end != text && *end == '\0';
}

static bool parse_keys(const char *text, uint16_t *out)
{
    char copy[64], *save = NULL;

    if (strlen(text) >= sizeof copy)
        return false;
    strcpy(copy, text);
    *out = 0;
    for (char *name = strtok_r(copy, "+", &save); name != NULL; name = strtok_r(NULL, "+", &save)) {
        uint16_t key = input_key_from_name(name);
        if (key == 0)
            return false;
        *out |= key;
    }
    return *out != 0;
}

/* One term: FACT[:ARG][OP VALUE]. */
static const char *parse_term(char *text, struct term *term)
{
    static const struct {
        const char *text;
        enum op op;
    } ops[] = {{"!=", OP_NE}, {"<=", OP_LE}, {">=", OP_GE}, {"=", OP_EQ}, {"<", OP_LT}, {">", OP_GT}};
    bool negated = text[0] == '!';
    char *op_at, *colon;
    const char *value_text = NULL;

    if (negated)
        text++;
    op_at = strpbrk(text, "=!<>");
    term->op = negated ? OP_ZERO : OP_NONZERO;
    if (negated && op_at != NULL)
        return "!FACT takes no operator";
    if (op_at != NULL) {
        for (unsigned i = 0; i < sizeof ops / sizeof ops[0]; i++) {
            size_t length = strlen(ops[i].text);
            if (strncmp(op_at, ops[i].text, length) == 0) {
                term->op = ops[i].op;
                value_text = op_at + length;
                break;
            }
        }
        if (value_text == NULL)
            return "unknown operator";
        *op_at = '\0';
    }
    colon = strchr(text, ':');
    if (colon != NULL)
        *colon = '\0';
    term->fact = rg_fact_find(text);
    if (term->fact == NULL)
        return "unknown fact";
    if ((colon != NULL) != (term->fact->arg != RG_NONE))
        return colon != NULL ? "this fact takes no argument" : "this fact needs an argument (FACT:ARG)";
    if (colon != NULL && rg_parse_value(colon + 1, term->fact->arg, &term->arg) != 0)
        return "unknown argument";
    if (value_text != NULL && rg_parse_value(value_text, term->fact->value, &term->value) != 0)
        return "unknown value";
    if (term->fact->value == RG_CODE && term->op != OP_EQ && term->op != OP_NE)
        return "a function compares only with = or !=";
    return NULL;
}

static const char *parse_cond(const char *text, struct cond *cond)
{
    char copy[TEXT_SIZE], *save_or = NULL;
    unsigned group = 0;

    if (strlen(text) >= sizeof copy || text[0] == '\0')
        return "missing or too long condition";
    strcpy(copy, text);
    strcpy(cond->text, text);
    cond->count = 0;
    for (char *any = strtok_r(copy, "|", &save_or); any != NULL; any = strtok_r(NULL, "|", &save_or), group++) {
        char *save_and = NULL;
        for (char *all = strtok_r(any, "&", &save_and); all != NULL; all = strtok_r(NULL, "&", &save_and)) {
            if (cond->count == MAX_TERMS)
                return "too many terms";
            const char *error = parse_term(all, &cond->terms[cond->count]);
            if (error != NULL)
                return error;
            cond->terms[cond->count++].group = group;
        }
    }
    return NULL;
}

/* Joins tokens [from, to) without spaces (a condition may be written with
 * spaces around | and &). */
static void join(char **tokens, int from, int to, char *out, size_t size)
{
    out[0] = '\0';
    for (int i = from; i < to; i++) {
        if (strlen(out) + strlen(tokens[i]) + 1 > size)
            return;
        strcat(out, tokens[i]);
    }
}

static int find_token(char **tokens, int count, const char *word)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(tokens[i], word) == 0)
            return i;
    }
    return -1;
}

static bool parse_name(const char *text)
{
    if (text[0] == '\0' || strlen(text) >= 48)
        return false;
    for (const char *c = text; *c != '\0'; c++) {
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_'
              || *c == '-'))
            return false;
    }
    return true;
}

static int parse_line(const char *path, unsigned line_number, char *line, struct command *c)
{
    static const struct {
        const char *word;
        enum verb verb;
        uint32_t max;
    } verbs[] = {
        {"wait", V_WAIT, 0},
        {"press", V_PRESS, DEFAULT_WAIT_MAX},
        {"hold", V_HOLD, DEFAULT_HOLD_MAX},
        {"wait-until", V_WAIT_UNTIL, DEFAULT_WAIT_MAX},
        {"auto", V_AUTO_UNTIL, DEFAULT_WAIT_MAX},
        {"messages", V_MESSAGES_UNTIL, DEFAULT_WAIT_MAX},
        {"expect", V_EXPECT, 0},
        {"walk-to", V_WALK, DEFAULT_WALK_MAX},
        {"grind", V_GRIND, DEFAULT_GRIND_MAX},
        {"battle-auto", V_BATTLE, DEFAULT_BATTLE_MAX},
        {"face", V_FACE, FACE_MAX},
        {"screenshot", V_SCREENSHOT, 0},
        {"dump-map", V_DUMP_MAP, 0},
        {"label", V_LABEL, 0},
        {"goto", V_GOTO, 0},
        {"call", V_CALL, 0},
        {"return", V_RETURN, 0},
        {"log", V_LOG, 0},
        {"pause-ms", V_PAUSE, 0},
    };
    char *tokens[MAX_TOKENS], *save = NULL, cond_text[TEXT_SIZE];
    int count = 0, until;
    long value;
    const char *error;
    bool found = false;

    memset(c, 0, sizeof *c);
    c->line = line_number;
    if (strncmp(line, "log ", 4) == 0) {
        c->verb = V_LOG;
        (void)snprintf(c->text, sizeof c->text, "%s", line + 4);
        return 0;
    }
    (void)snprintf(c->words, sizeof c->words, "%s", line);
    for (char *t = strtok_r(line, " \t", &save); t != NULL; t = strtok_r(NULL, " \t", &save)) {
        if (count == MAX_TOKENS)
            return parse_error(path, line_number, "too many words");
        tokens[count++] = t;
    }
    for (unsigned i = 0; i < sizeof verbs / sizeof verbs[0]; i++) {
        if (strcmp(tokens[0], verbs[i].word) == 0) {
            c->verb = verbs[i].verb;
            c->max = verbs[i].max;
            found = true;
        }
    }
    if (!found)
        return parse_error(path, line_number, "unknown command '%s'", tokens[0]);
    if (count >= 3 && strcmp(tokens[count - 2], "max") == 0) {
        if (c->max == 0 || !parse_long(tokens[count - 1], &value) || value <= 0)
            return parse_error(path, line_number, "bad 'max'");
        c->max = (uint32_t)value;
        count -= 2;
    }
    until = find_token(tokens, count, "until");
    if (until >= 0) {
        join(tokens, until + 1, count, cond_text, sizeof cond_text);
        if ((error = parse_cond(cond_text, &c->cond)) != NULL)
            return parse_error(path, line_number, "condition '%s': %s", cond_text, error);
        c->has_cond = true;
        count = until;
    }

    switch (c->verb) {
    case V_WAIT:
        if (count != 2 || !parse_long(tokens[1], &c->n) || c->n < 0 || c->has_cond)
            return parse_error(path, line_number, "usage: wait N");
        return 0;
    case V_PAUSE:
        if (count != 2 || !parse_long(tokens[1], &c->n) || c->n < 0 || c->n > 60000 || c->has_cond)
            return parse_error(path, line_number, "usage: pause-ms N (at most 60000)");
        return 0;
    case V_PRESS:
    case V_HOLD:
        if (count < 2 || count > 3 || !parse_keys(tokens[1], &c->keys))
            return parse_error(path, line_number, "usage: %s KEYS [N | until COND]", tokens[0]);
        if (c->has_cond) {
            if (count != 2)
                return parse_error(path, line_number, "usage: %s KEYS until COND", tokens[0]);
            c->verb = c->verb == V_PRESS ? V_PRESS_UNTIL : V_HOLD_UNTIL;
            return 0;
        }
        c->n = 1;
        if (count == 3 && (!parse_long(tokens[2], &c->n) || c->n <= 0))
            return parse_error(path, line_number, "bad count");
        if (c->verb == V_HOLD && count != 3)
            return parse_error(path, line_number, "usage: hold KEYS N");
        return 0;
    case V_WAIT_UNTIL:
    case V_EXPECT:
        if (c->has_cond || count < 2)
            return parse_error(path, line_number, "usage: %s COND", tokens[0]);
        join(tokens, 1, count, cond_text, sizeof cond_text);
        if ((error = parse_cond(cond_text, &c->cond)) != NULL)
            return parse_error(path, line_number, "condition '%s': %s", cond_text, error);
        c->has_cond = true;
        return 0;
    case V_MESSAGES_UNTIL:
    case V_AUTO_UNTIL:
        if (!c->has_cond || count != 1)
            return parse_error(path, line_number, "usage: auto|messages until COND");
        return 0;
    case V_WALK:
    case V_GRIND: {
        int points = c->verb == V_WALK ? 1 : 2;
        if (count != 1 + 2 * points || (c->verb == V_GRIND) != c->has_cond)
            return parse_error(path, line_number, c->verb == V_WALK ? "usage: walk-to X Y"
                                                                     : "usage: grind X1 Y1 X2 Y2 until COND");
        for (int i = 0; i < points; i++) {
            long x, y;
            if (!parse_long(tokens[1 + 2 * i], &x) || !parse_long(tokens[2 + 2 * i], &y) || x < 0 || y < 0)
                return parse_error(path, line_number, "bad coordinates");
            c->x[i] = (int)x;
            c->y[i] = (int)y;
        }
        return 0;
    }
    case V_BATTLE:
        if (count != 1 || c->has_cond)
            return parse_error(path, line_number, "usage: battle-auto");
        return 0;
    case V_FACE:
        if (count != 2 || rg_parse_value(tokens[1], RG_NUMBER, &c->n) != 0 || c->n < 1 || c->n > 4)
            return parse_error(path, line_number, "usage: face DOWN|UP|LEFT|RIGHT");
        c->keys = c->n == 1 ? INPUT_DOWN : c->n == 2 ? INPUT_UP : c->n == 3 ? INPUT_LEFT : INPUT_RIGHT;
        return 0;
    case V_SCREENSHOT:
    case V_DUMP_MAP:
    case V_LABEL:
        if (count != 2 || c->has_cond || !parse_name(tokens[1]))
            return parse_error(path, line_number, "usage: %s NAME (letters, digits, _ and -)", tokens[0]);
        (void)snprintf(c->text, sizeof c->text, "%s", tokens[1]);
        return 0;
    case V_GOTO: {
        int at = find_token(tokens, count, "if");
        if (c->has_cond || count < 2 || !parse_name(tokens[1]) || (at >= 0 && (at != 2 || count < 4))
            || (at < 0 && count != 2))
            return parse_error(path, line_number, "usage: goto LABEL [if COND]");
        if (at >= 0) {
            join(tokens, 3, count, cond_text, sizeof cond_text);
            if ((error = parse_cond(cond_text, &c->cond)) != NULL)
                return parse_error(path, line_number, "condition '%s': %s", cond_text, error);
            c->has_cond = true;
        }
        (void)snprintf(c->text, sizeof c->text, "%s", tokens[1]);
        return 0;
    }
    case V_CALL:
        if (count != 2 || c->has_cond || !parse_name(tokens[1]))
            return parse_error(path, line_number, "usage: call LABEL");
        (void)snprintf(c->text, sizeof c->text, "%s", tokens[1]);
        return 0;
    case V_RETURN:
        if (count != 1 || c->has_cond)
            return parse_error(path, line_number, "usage: return");
        return 0;
    case V_HOLD_UNTIL:
    case V_PRESS_UNTIL:
    case V_LOG:
        break;
    }
    return parse_error(path, line_number, "unreachable");
}

static int resolve_labels(const char *path)
{
    for (size_t i = 0; i < r.count; i++) {
        struct command *c = &r.commands[i];
        bool found = false;
        if (c->verb != V_GOTO && c->verb != V_CALL)
            continue;
        for (size_t j = 0; j < r.count; j++) {
            if (r.commands[j].verb == V_LABEL && strcmp(r.commands[j].text, c->text) == 0) {
                c->target = j;
                found = true;
            }
        }
        if (!found)
            return parse_error(path, c->line, "no label '%s'", c->text);
    }
    return 0;
}

int replay_open(const char *script_path, const char *out_dir)
{
    char line[512], log_path[PATH_SIZE];
    unsigned line_number = 0;
    FILE *f;

    if (rg_init() != 0)
        return -1;
    f = fopen(script_path, "r");
    if (f == NULL) {
        (void)fprintf(stderr, "replay: cannot open %s: %s\n", script_path, strerror(errno));
        return -1;
    }
    r.commands = calloc(MAX_COMMANDS, sizeof *r.commands);
    if (r.commands == NULL) {
        (void)fclose(f);
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char *text = line, *end;
        line_number++;
        if (strchr(line, '\n') == NULL && !feof(f)) {
            (void)fclose(f);
            return parse_error(script_path, line_number, "line too long");
        }
        if ((end = strchr(text, '#')) != NULL)
            *end = '\0';
        while (*text == ' ' || *text == '\t')
            text++;
        end = text + strlen(text);
        while (end > text && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
            *--end = '\0';
        if (*text == '\0')
            continue;
        if (r.count == MAX_COMMANDS || parse_line(script_path, line_number, text, &r.commands[r.count]) != 0) {
            (void)fclose(f);
            return r.count == MAX_COMMANDS ? parse_error(script_path, line_number, "too many commands") : -1;
        }
        r.count++;
    }
    (void)fclose(f);
    if (resolve_labels(script_path) != 0)
        return -1;
    (void)snprintf(r.out_dir, sizeof r.out_dir, "%s", out_dir);
    if (mkdir(out_dir, 0777) != 0 && errno != EEXIST) {
        (void)fprintf(stderr, "replay: cannot create %s: %s\n", out_dir, strerror(errno));
        return -1;
    }
    (void)snprintf(log_path, sizeof log_path, "%s/run.log", out_dir);
    r.log = fopen(log_path, "w");
    if (r.log == NULL) {
        (void)fprintf(stderr, "replay: cannot write %s: %s\n", log_path, strerror(errno));
        return -1;
    }
    r.logged_map = -1;
    return 0;
}

void replay_close(void)
{
    if (r.log != NULL)
        (void)fclose(r.log);
    r.log = NULL;
    free(r.commands);
    r.commands = NULL;
}

void replay_print_facts(void)
{
    for (const struct rg_fact *f = rg_facts; f->name != NULL; f++)
        (void)printf("  %-12s %s\n", f->name, f->help);
}

/* --- running ------------------------------------------------------------------ */

static bool term_holds(const struct term *t)
{
    long v = t->fact->get(t->arg);

    switch (t->op) {
    case OP_NONZERO:
        return v != 0;
    case OP_ZERO:
        return v == 0;
    case OP_EQ:
        return v == t->value;
    case OP_NE:
        return v != t->value;
    case OP_LT:
        return v < t->value;
    case OP_LE:
        return v <= t->value;
    case OP_GT:
        return v > t->value;
    case OP_GE:
        return v >= t->value;
    }
    return false;
}

static bool cond_holds(const struct cond *cond)
{
    for (unsigned i = 0; i < cond->count;) {
        unsigned group = cond->terms[i].group;
        bool all = true;
        for (; i < cond->count && cond->terms[i].group == group; i++)
            all = all && term_holds(&cond->terms[i]);
        if (all)
            return true;
    }
    return false;
}

enum outcome { DONE, CONTINUE, FAIL };

struct step {
    struct rg_keys keys;
    char message[TEXT_SIZE];
};

static enum outcome fail(struct step *s, const char *format, ...) __attribute__((format(printf, 2, 3)));

static enum outcome fail(struct step *s, const char *format, ...)
{
    va_list args;

    va_start(args, format);
    (void)vsnprintf(s->message, sizeof s->message, format, args);
    va_end(args);
    return FAIL;
}

static int write_file_name(char *out, size_t size, const char *name, const char *extension)
{
    int n = snprintf(out, size, "%s/%s.%s", r.out_dir, name, extension);
    return n < 0 || (size_t)n >= size ? -1 : 0;
}

/* The width of the frame being played: 284 wide, 240 for --narrow. */
static unsigned frame_width;

static enum outcome run(const struct command *c, uint32_t frame, const uint16_t *pixels, struct step *s)
{
    uint32_t elapsed = frame - r.start;
    char path[PATH_SIZE];

    if (c->max != 0 && elapsed > c->max)
        return fail(s, "timed out after %u frames", c->max);
    switch (c->verb) {
    case V_WAIT:
        return elapsed >= (uint32_t)c->n ? DONE : CONTINUE;
    case V_PRESS:
        if (elapsed >= 2u * (uint32_t)c->n)
            return DONE;
        s->keys.keys = elapsed % 2 == 0 ? c->keys : 0;
        return CONTINUE;
    case V_HOLD:
        if (elapsed >= (uint32_t)c->n)
            return DONE;
        s->keys.keys = c->keys;
        return CONTINUE;
    case V_HOLD_UNTIL:
    case V_PRESS_UNTIL:
    case V_WAIT_UNTIL:
    case V_AUTO_UNTIL:
    case V_MESSAGES_UNTIL:
        if (cond_holds(&c->cond))
            return DONE;
        if (c->verb == V_AUTO_UNTIL)
            rg_auto(&s->keys);
        else if (c->verb == V_MESSAGES_UNTIL)
            rg_messages(&s->keys);
        else if (c->verb != V_WAIT_UNTIL)
            s->keys = (struct rg_keys){c->keys, c->verb == V_PRESS_UNTIL};
        return CONTINUE;
    case V_EXPECT:
        return cond_holds(&c->cond) ? DONE : fail(s, "expected %s", c->cond.text);
    case V_WALK:
    case V_GRIND: {
        if (elapsed == 0) {
            r.start_map = rg_map();
            r.target_is_warp = c->verb == V_WALK && rg_is_warp(c->x[0], c->y[0]);
        }
        if (rg_map() != r.start_map)
            return r.target_is_warp ? DONE : fail(s, "the map changed on the way");
        if (c->verb == V_GRIND && rg_field_free() && cond_holds(&c->cond))
            return DONE;
        switch (rg_walk(c->x[r.leg], c->y[r.leg], &s->keys)) {
        case RG_WALK_ARRIVED:
            if (c->verb == V_WALK)
                return DONE;
            r.leg ^= 1;
            break;
        case RG_WALK_NO_PATH:
            if (++r.no_path > NO_PATH_MAX)
                return fail(s, "no path to (%d,%d)", c->x[r.leg], c->y[r.leg]);
            break;
        case RG_WALK_STEP:
        case RG_WALK_BUSY:
            r.no_path = 0;
            break;
        }
        return CONTINUE;
    }
    case V_BATTLE:
        if (rg_in_battle())
            r.seen_battle = true;
        if (r.seen_battle && !rg_in_battle() && rg_field_free())
            return DONE;
        rg_auto(&s->keys);
        return CONTINUE;
    case V_FACE:
        if (rg_fact_find("facing")->get(0) == c->n)
            return DONE;
        if (rg_field_free())
            s->keys = (struct rg_keys){c->keys, true};
        return CONTINUE;
    case V_SCREENSHOT:
        if (pixels == NULL)
            return fail(s, "this frame's picture was not drawn (replay_picture_wanted missed the screenshot)");
        if (write_file_name(path, sizeof path, c->text, "png") != 0
            || png_write_bgr555(path, pixels, frame_width, FRAME_HEIGHT) != 0)
            return fail(s, "cannot write %s", path);
        return DONE;
    case V_DUMP_MAP:
        if (write_file_name(path, sizeof path, c->text, "txt") != 0 || rg_dump_map(path) != 0)
            return fail(s, "cannot write %s", path);
        return DONE;
    case V_CALL:
        if (r.call_depth == MAX_CALL_DEPTH)
            return fail(s, "calls nested deeper than %d", MAX_CALL_DEPTH);
        return DONE;
    case V_RETURN:
        if (r.call_depth == 0)
            return fail(s, "return without a call");
        return DONE;
    case V_PAUSE: {
        /* The one command that reads the host's clock: it lets a thread or a
         * client outside the game (the companion app's tests) see a state. */
        struct timespec ts = {c->n / 1000, (long)(c->n % 1000) * 1000000L};

#if !defined(__SWITCH__)
        (void)alarm(0); /* the frame watchdog: the next frame's hook sets it again */
#endif
        (void)nanosleep(&ts, NULL);
        return DONE;
    }
    case V_LABEL:
    case V_GOTO:
    case V_LOG:
        return DONE;
    }
    return fail(s, "unreachable");
}

/* Map changes and battles, for the log. */
static void watch(uint32_t frame)
{
    char text[256], place[128];
    long map = rg_map();

    if (map != r.logged_map && map >= 0 && rg_player_pos(&(int){0}, &(int){0})) {
        r.logged_map = map;
        where(place, sizeof place);
        log_line(frame, "map %s", place);
    }
    if (rg_in_battle() && !r.was_in_battle)
        r.battle_logged = false;
    if (rg_in_battle() && !r.battle_logged && rg_battle_choosing()) {
        rg_describe_battle(text, sizeof text);
        log_line(frame, "battle: %s", text);
        r.battle_logged = true;
    }
    if (!rg_in_battle() && r.was_in_battle) {
        const char *outcome = rg_name_of("B_OUTCOME_", rg_fact_find("outcome")->get(0));
        rg_describe_party(text, sizeof text);
        log_line(frame, "battle over: %s; party %s", outcome != NULL ? outcome + strlen("B_OUTCOME_") : "?", text);
    }
    r.was_in_battle = rg_in_battle();
}

static void finish_command(uint32_t frame, const struct command *c)
{
    char place[128];

    switch (c->verb) {
    case V_LABEL:
    case V_GOTO:
    case V_CALL:
    case V_RETURN:
        return;
    case V_LOG:
        log_line(frame, "# %s", c->text);
        return;
    default:
        where(place, sizeof place);
        log_line(frame, "line %u: %s  ok  %s", c->line, c->words, place);
    }
}

static void on_failure(uint32_t frame, const struct command *c, const char *message, const uint16_t *pixels)
{
    char path[PATH_SIZE], place[128];

    where(place, sizeof place);
    log_line(frame, "FAIL line %u: %s: %s  at %s", c->line, c->words, message, place);
    if (pixels != NULL && write_file_name(path, sizeof path, "fail", "png") == 0)
        (void)png_write_bgr555(path, pixels, frame_width, FRAME_HEIGHT);
    if (rg_player_pos(&(int){0}, &(int){0}) && write_file_name(path, sizeof path, "fail-map", "txt") == 0)
        (void)rg_dump_map(path);
}

static size_t next_command(const struct command *c)
{
    switch (c->verb) {
    case V_GOTO:
        return !c->has_cond || cond_holds(&c->cond) ? c->target : r.pc + 1;
    case V_CALL:
        r.calls[r.call_depth++] = r.pc + 1;
        return c->target;
    case V_RETURN:
        return r.calls[--r.call_depth];
    default:
        return r.pc + 1;
    }
}

enum replay_status replay_frame(uint32_t frame, const uint16_t *pixels, unsigned width, uint16_t *keys)
{
    frame_width = width;
    *keys = 0;
    watch(frame);
    for (int guard = 0; guard < MAX_INSTANT_COMMANDS; guard++) {
        struct step s = {{0, false}, ""};
        const struct command *c;

        if (r.pc >= r.count) {
            log_line(frame, "PASS");
            return REPLAY_PASSED;
        }
        c = &r.commands[r.pc];
        if (!r.started) {
            r.started = true;
            r.start = frame;
            r.no_path = 0;
            r.leg = 0;
            r.seen_battle = false;
        }
        switch (run(c, frame, pixels, &s)) {
        case DONE:
            finish_command(frame, c);
            r.started = false;
            r.pc = next_command(c);
            continue;
        case FAIL:
            on_failure(frame, c, s.message, pixels);
            return REPLAY_FAILED;
        case CONTINUE:
            /* A tap must be a new press: release first if the keys are down. */
            *keys = s.keys.tap && (s.keys.keys & r.last_keys) ? 0 : s.keys.keys;
            r.last_keys = *keys;
            return REPLAY_RUNNING;
        }
    }
    log_line(frame, "FAIL: more than %d commands ran without a frame (a goto loop?)", MAX_INSTANT_COMMANDS);
    return REPLAY_FAILED;
}

/* --- which pictures are needed -------------------------------------------- */

/* A wait, press or hold of a fixed length takes a frame; any other command
 * may end in the frame it starts in. */
static bool takes_a_frame(const struct command *c)
{
    return (c->verb == V_WAIT || c->verb == V_PRESS || c->verb == V_HOLD) && c->n > 0;
}

/* Whether a screenshot can run from command pc on before a command that
 * takes a frame. budget bounds the walk through gotos and calls. */
static bool screenshot_ahead(size_t pc, const size_t *calls, unsigned depth, unsigned *budget)
{
    size_t stack[MAX_CALL_DEPTH];

    memcpy(stack, calls, depth * sizeof *stack);
    while (pc < r.count && *budget > 0) {
        const struct command *c = &r.commands[pc];
        --*budget;
        switch (c->verb) {
        case V_SCREENSHOT:
            return true;
        case V_GOTO:
            if (c->has_cond && screenshot_ahead(pc + 1, stack, depth, budget))
                return true;
            pc = c->target;
            break;
        case V_CALL:
            if (depth == MAX_CALL_DEPTH)
                return false;
            stack[depth++] = pc + 1;
            pc = c->target;
            break;
        case V_RETURN:
            if (depth == 0)
                return false;
            pc = stack[--depth];
            break;
        default:
            if (takes_a_frame(c))
                return false;
            pc++;
        }
    }
    return false;
}

bool replay_picture_wanted(void)
{
    unsigned budget = 256;

    /* The running command can end in the next frame, and the commands after
     * it run in that frame too, up to one that takes a frame. */
    return screenshot_ahead(r.pc + 1, r.calls, r.call_depth, &budget);
}
