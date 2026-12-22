/*
 * settings.c: the port's settings and their file (settings.h).
 */
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "companion.h"
#include "frame.h"
#include "input.h"
#include "host_file.h"
#include "settings.h"
#include "video.h"

#define TEXT_MAX (16u * 1024u)
#define PIN_KEY "companion_pin"
#define PIN_SIZE 7 /* six digits and the end */
#define NEW_FILE_HEADER "# esmeralda-nx settings: the OPTION menu, pages 2 and 3 (L or R). The save is not here.\n"

/* A setting: its key in the file, its values' names (value 0, the default,
 * first), whether this host uses it, and what changes at once when the
 * menu sets it (NULL for a setting read where it is used). */
struct setting {
    const char *key;
    const char *const *names;
    int count;
    bool available;
    void (*apply)(int value);
};

static void apply_screen(int value)
{
    frame_set_widescreen(value == PORT_SCREEN_WIDE);
}

static void apply_filter(int value)
{
    video_set_sharp_filter(value == PORT_FILTER_SHARP);
}

static void apply_companion(int value)
{
    companion_set_enabled(value == PORT_QOL_ON);
}

static void apply_companion_control(int value)
{
    companion_control_apply(value == PORT_QOL_ON);
}

static const char *const kScreenNames[PORT_SCREEN_COUNT] = {"wide", "gba"};
static const char *const kFilterNames[PORT_FILTER_COUNT] = {"sharp", "nearest"};

static const char *const kLanguageNames[PORT_LANGUAGE_COUNT] = {"en", "pt-BR"};

#if defined(__SWITCH__)
#define HAS_FILTER true
#else
#define HAS_FILTER false
#endif

static const char *const kStepNames[] = {"1", "2", "3", "4", "5", "6", "7", "8"};
static const char *const kQolNames[PORT_QOL_COUNT] = {"off", "on"};
/* A cyclic view starting at each key gives each binding its own default. */
#define ACTION_NAMES "a", "b", "select", "start", "right", "left", "up", "down", "r", "l", "x", "y", "zl", "zr"
static const char *const kActions[] = {ACTION_NAMES, ACTION_NAMES};
static const char *const kBarSpeedNames[PORT_BAR_SPEED_COUNT] = {"normal", "fast", "instant"};
#define QOL(id, name) [PORT_SETTING_QOL_##id] = {"qol_" name, kQolNames, PORT_QOL_COUNT, true, NULL}
#define BIND(key, name) [PORT_BIND_##key] = {"bind_" name, kActions + (PORT_BIND_##key - PORT_BIND_A), PORT_BUTTON_COUNT, true, NULL}

static const struct setting kSettings[PORT_SETTING_COUNT] = {
    [PORT_SETTING_SCREEN] = {"screen", kScreenNames, PORT_SCREEN_COUNT, true, apply_screen},
    [PORT_SETTING_FILTER] = {"filter", kFilterNames, PORT_FILTER_COUNT, HAS_FILTER, apply_filter},
    [PORT_SETTING_SPEED_STEP] = {"speed_step", kStepNames, 8, true, NULL},
    [PORT_SETTING_QOL_BAG_POCKETS] = {"qol_bag_pockets_lr", kQolNames, PORT_QOL_COUNT, true, NULL},
    [PORT_SETTING_QOL_MOVE_EFFECT] = {"qol_move_effectiveness", kQolNames, PORT_QOL_COUNT, true, NULL},
    QOL(INSTANT_TEXT, "instant_text"),
    [PORT_SETTING_QOL_BAR_SPEED] = {"qol_bar_speed", kBarSpeedNames, PORT_BAR_SPEED_COUNT, true, NULL},
    QOL(HOLD_TEXT, "hold_text"),
    QOL(RUN_INDOORS, "run_indoors"),
    QOL(B_TOGGLES_RUN, "b_toggles_run"),
    QOL(REPEL_PROMPT, "repel_prompt"),
    QOL(PC_B_DROP, "pc_b_drop"),
    QOL(EXP_SHARE_ALL, "exp_share_all"),
    QOL(PARTY_SHORTCUTS, "party_pc_shortcuts"),
    QOL(SKIP_INTRO, "skip_intro"),
    QOL(QUICK_SAVE, "quick_save"),
    QOL(FAST_WARPS, "fast_warps"),
    QOL(POISON_SURVIVE, "poison_survive"),
    QOL(QUICK_BERRIES, "quick_berries"),
    QOL(REMATCH_CALLS, "rematch_calls_only"),
    QOL(BAG_TO_PC, "full_bag_to_pc"),
    QOL(PARTY_RELEARN, "party_relearn"),
    QOL(REUSABLE_TMS, "reusable_tms"),
    QOL(TRADE_EVOS, "trade_evolutions"),
    QOL(FORGET_HMS, "forget_hms"),
    QOL(HM_FROM_BAG, "hm_from_bag"),
    QOL(SURE_BITE, "sure_bite"),
    QOL(SUMMARY_IVS, "summary_ivs"),
    QOL(BIKE_SWAP, "bike_swap"),
    QOL(REPEAT_MEDICINE, "repeat_medicine"),
    QOL(FAST_HEAL, "fast_heal"),
    QOL(B_TO_RUN, "b_to_run"),
    QOL(LAST_BALL, "last_ball"),
    [PORT_SETTING_COMPANION] = {"companion", kQolNames, PORT_QOL_COUNT, true, apply_companion},
    [PORT_SETTING_COMPANION_CONTROL] = {"companion_control", kQolNames, PORT_QOL_COUNT, true, apply_companion_control},
    BIND(A, "a"),
    BIND(B, "b"),
    BIND(SELECT, "select"),
    BIND(START, "start"),
    BIND(RIGHT, "right"),
    BIND(LEFT, "left"),
    BIND(UP, "up"),
    BIND(DOWN, "down"),
    BIND(R, "r"),
    BIND(L, "l"),
    BIND(X, "x"),
    BIND(Y, "y"),
    BIND(ZL, "zl"),
    BIND(ZR, "zr"),
    [PORT_SETTING_LANGUAGE] = {"language", kLanguageNames, PORT_LANGUAGE_COUNT, true, NULL},
};

static struct {
    char path[HOST_FILE_PATH_SIZE];
    /* The file as read, or as last written: a write keeps its other lines. */
    char text[TEXT_MAX];
    size_t text_size;
    int stored[PORT_SETTING_COUNT]; /* what the file holds, or will once written */
    int value[PORT_SETTING_COUNT];  /* in effect: stored, or a command-line value */
    /* The phone control's PIN (docs/COMPANION.md, "The PIN"): a string line of the file, companion_pin=DDDDDD, kept in
     * plain text like a router's Wi-Fi password (the SD holds the save too). Not a setting: it is not a value from a
     * list, so it has its own accessors, and no log line ever prints it. */
    char pin[PIN_SIZE];
    bool dirty;
} settings;

static bool valid(int setting)
{
    return setting >= 0 && setting < PORT_SETTING_COUNT;
}

static int value_named(int setting, const char *name, size_t size)
{
    for (int v = 0; v < kSettings[setting].count; v++) {
        if (strlen(kSettings[setting].names[v]) == size && strncasecmp(kSettings[setting].names[v], name, size) == 0)
            return v;
    }
    return -1;
}

int settings_value_named(int setting, const char *name)
{
    return valid(setting) ? value_named(setting, name, strlen(name)) : -1;
}

/* text[0..*size) without the spaces, tabs and CR at its ends. */
static const char *trim(const char *text, size_t *size)
{
    while (*size > 0 && (*text == ' ' || *text == '\t')) {
        text++;
        (*size)--;
    }
    while (*size > 0 && (text[*size - 1] == ' ' || text[*size - 1] == '\t' || text[*size - 1] == '\r'))
        (*size)--;
    return text;
}

/* The setting a key=value line sets, or -1; *value gets the value, or -1
 * when the line names none of the setting's. */
static int parse_line(const char *line, size_t size, int *value)
{
    const char *equals = memchr(line, '=', size);
    size_t key_size, name_size;
    const char *key, *name;

    *value = -1;
    if (equals == NULL)
        return -1;
    key_size = (size_t)(equals - line);
    key = trim(line, &key_size);
    name_size = size - (size_t)(equals + 1 - line);
    name = trim(equals + 1, &name_size);
    for (int s = 0; s < PORT_SETTING_COUNT; s++) {
        if (strlen(kSettings[s].key) == key_size && strncasecmp(kSettings[s].key, key, key_size) == 0) {
            *value = value_named(s, name, name_size);
            return s;
        }
    }
    return -1;
}

/* A companion_pin=DDDDDD line: true when line is one (a key by that name, whatever its value), and *pin gets the
 * six digits when the value is exactly six ASCII digits, else "". */
static bool pin_line(const char *line, size_t size, char pin[PIN_SIZE])
{
    const char *equals = memchr(line, '=', size);
    size_t key_size, value_size;
    const char *key, *value;

    pin[0] = '\0';
    if (equals == NULL)
        return false;
    key_size = (size_t)(equals - line);
    key = trim(line, &key_size);
    if (key_size != sizeof PIN_KEY - 1 || strncasecmp(key, PIN_KEY, key_size) != 0)
        return false;
    value_size = size - (size_t)(equals + 1 - line);
    value = trim(equals + 1, &value_size);
    if (value_size == PIN_SIZE - 1) {
        size_t i = 0;

        while (i < value_size && value[i] >= '0' && value[i] <= '9')
            i++;
        if (i == value_size) {
            memcpy(pin, value, value_size);
            pin[value_size] = '\0';
        }
    }
    return true;
}

/* Text is what a person can have typed: no NUL or other control bytes but
 * tab, CR and LF. Bytes from 0x80 (UTF-8) are fine. */
static bool is_text(const char *bytes, size_t size)
{
    for (size_t i = 0; i < size; i++) {
        unsigned char c = (unsigned char)bytes[i];
        if ((c < 0x20 && c != '\t' && c != '\r' && c != '\n') || c == 0x7F)
            return false;
    }
    return true;
}

/* A settings file left in path.tmp is whole when it ends with its last
 * line's newline: every write ends with one. */
static bool whole_text(const char *temp)
{
    uint64_t size;
    char last = 0;
    int fd;

    if (host_file_size(temp, &size) != 0 || size == 0)
        return false;
    fd = host_file_open(temp, O_RDONLY);
    if (fd < 0)
        return false;
    if (host_file_seek(fd, size - 1) != 0 || host_file_read(fd, &last, 1) != 1)
        last = 0;
    (void)host_file_close(fd);
    return last == '\n';
}

/* The file into settings.text; false when it is missing, unreadable, too
 * big or not text. */
static bool read_text(void)
{
    size_t got = 0;
    ptrdiff_t n;
    char extra;
    int fd = host_file_open(settings.path, O_RDONLY);

    if (fd < 0) {
        if (errno != ENOENT)
            (void)fprintf(stderr, "settings: cannot read %s (%s); using the defaults\n", settings.path,
                          strerror(errno));
        return false;
    }
    while ((n = host_file_read(fd, settings.text + got, TEXT_MAX - got)) > 0) {
        got += (size_t)n;
        if (got == TEXT_MAX) {
            n = host_file_read(fd, &extra, 1);
            break;
        }
    }
    (void)host_file_close(fd);
    if (n != 0) {
        (void)fprintf(stderr, "settings: %s is over %u bytes or unreadable; using the defaults\n", settings.path,
                      TEXT_MAX);
        return false;
    }
    if (!is_text(settings.text, got)) {
        (void)fprintf(stderr, "settings: %s is not text; using the defaults\n", settings.path);
        return false;
    }
    settings.text_size = got;
    return true;
}

int settings_load(const char *path)
{
    memset(&settings, 0, sizeof settings);
    if (path == NULL) {
        (void)fprintf(stderr, "settings: none, the defaults\n");
        return 0;
    }
    if (strlen(path) >= sizeof settings.path - sizeof ".tmp") {
        (void)fprintf(stderr, "settings: path too long: %s\n", path);
        return -1;
    }
    strcpy(settings.path, path);
    if (host_file_recover(path, whole_text) != 0)
        (void)fprintf(stderr, "settings: could not finish an interrupted write of %s\n", path);
    if (read_text()) {
        for (size_t start = 0, end; start < settings.text_size; start = end + 1) {
            const char *eol = memchr(settings.text + start, '\n', settings.text_size - start);
            int s, v;

            end = eol != NULL ? (size_t)(eol - settings.text) : settings.text_size;
            char pin[PIN_SIZE];

            s = parse_line(settings.text + start, end - start, &v);
            if (s < 0 && pin_line(settings.text + start, end - start, pin)) {
                if (settings.pin[0] == '\0') /* the first line that holds a PIN */
                    memcpy(settings.pin, pin, sizeof settings.pin);
            } else if (s >= 0 && v < 0)
                (void)fprintf(stderr, "settings: %.*s: no such value; %s=%s\n", (int)(end - start),
                              settings.text + start, kSettings[s].key, kSettings[s].names[settings.stored[s]]);
            else if (s >= 0)
                settings.stored[s] = v;
        }
    }
    /* Reject incomplete swaps: a bad file must never strand the player
     * without a key needed to open OPTION and reset the controls. */
    bool seen[PORT_BUTTON_COUNT] = {false};
    for (int i = 0; i < PORT_BUTTON_COUNT; i++) {
        int action = (i + settings.stored[PORT_BIND_A + i]) % PORT_BUTTON_COUNT;
        if (seen[action]) {
            memset(settings.stored + PORT_BIND_A, 0, PORT_BUTTON_COUNT * sizeof(int));
            PlatformControlEvent("invalid bindings, using defaults");
            break;
        }
        seen[action] = true;
    }
    memcpy(settings.value, settings.stored, sizeof settings.value);
    (void)fprintf(stderr, "settings: %s:", path);
    for (int s = 0; s < PORT_SETTING_COUNT; s++)
        (void)fprintf(stderr, " %s=%s", kSettings[s].key, kSettings[s].names[settings.value[s]]);
    if (settings.pin[0] != '\0') /* the PIN is shown on the console's PORT page and nowhere else */
        (void)fprintf(stderr, " " PIN_KEY "=******");
    (void)fprintf(stderr, "\n");
    return 0;
}

void settings_override(int setting, int value)
{
    if (valid(setting) && value >= 0 && value < kSettings[setting].count)
        settings.value[setting] = value;
}

/* Appends size bytes to out[*used]; false when they do not fit. */
static bool append(char *out, size_t capacity, size_t *used, const char *bytes, size_t size)
{
    if (size > capacity - *used)
        return false;
    memcpy(out + *used, bytes, size);
    *used += size;
    return true;
}

static bool append_setting(char *out, size_t capacity, size_t *used, int s)
{
    const char *key = kSettings[s].key, *name = kSettings[s].names[settings.stored[s]];

    return append(out, capacity, used, key, strlen(key)) && append(out, capacity, used, "=", 1)
        && append(out, capacity, used, name, strlen(name)) && append(out, capacity, used, "\n", 1);
}

static bool append_pin(char *out, size_t capacity, size_t *used)
{
    return append(out, capacity, used, PIN_KEY "=", sizeof(PIN_KEY "=") - 1) && append(out, capacity, used, settings.pin, PIN_SIZE - 1)
        && append(out, capacity, used, "\n", 1);
}

/* The file's new text: its lines as they were, but each setting's first
 * line with the stored value (later ones dropped), then the settings it
 * did not have. A new file starts with a comment saying what it is. */
static bool compose(char *out, size_t capacity, size_t *used)
{
    bool written[PORT_SETTING_COUNT] = {false};
    bool pin_written = false;
    bool ok = true;

    *used = 0;
    if (settings.text_size == 0)
        ok = append(out, capacity, used, NEW_FILE_HEADER, sizeof NEW_FILE_HEADER - 1);
    for (size_t start = 0, end; ok && start < settings.text_size; start = end + 1) {
        const char *eol = memchr(settings.text + start, '\n', settings.text_size - start);
        char scratch[PIN_SIZE];
        int v, s;

        end = eol != NULL ? (size_t)(eol - settings.text) : settings.text_size;
        s = parse_line(settings.text + start, end - start, &v);
        if (s < 0 && pin_line(settings.text + start, end - start, scratch)) {
            if (!pin_written && settings.pin[0] != '\0') /* the PIN's line in its place; a second one is dropped */
                ok = append_pin(out, capacity, used);
            pin_written = true;
        } else if (s < 0)
            ok = append(out, capacity, used, settings.text + start, end - start) && append(out, capacity, used, "\n", 1);
        else if (!written[s])
            ok = append_setting(out, capacity, used, s);
        if (s >= 0)
            written[s] = true;
    }
    for (int s = 0; ok && s < PORT_SETTING_COUNT; s++) {
        if (!written[s])
            ok = append_setting(out, capacity, used, s);
    }
    if (ok && !pin_written && settings.pin[0] != '\0')
        ok = append_pin(out, capacity, used);
    return ok;
}

int settings_flush(void)
{
    static char out[TEXT_MAX];
    size_t size;

    if (!settings.dirty || settings.path[0] == '\0')
        return 0;
    settings.dirty = false;
    if (!compose(out, sizeof out, &size)) {
        (void)fprintf(stderr, "settings: %s would be over %u bytes; not written\n", settings.path, TEXT_MAX);
        return -1;
    }
    if (host_file_replace(settings.path, out, size, NULL) != 0) {
        (void)fprintf(stderr, "settings: could not write %s\n", settings.path);
        return -1;
    }
    memcpy(settings.text, out, size);
    settings.text_size = size;
    return 0;
}

/* --- the game's view (port_settings.h) ------------------------------------ */

int PlatformSettingGet(int setting)
{
    return valid(setting) ? settings.value[setting] : 0;
}

void PlatformSettingSet(int setting, int value)
{
    if (!valid(setting) || value < 0 || value >= kSettings[setting].count || !kSettings[setting].available)
        return;
    settings.stored[setting] = value;
    settings.dirty = true;
    if (settings.value[setting] != value) {
        char event[80];
        settings.value[setting] = value;
        snprintf(event, sizeof event, "%s=%s", kSettings[setting].key, kSettings[setting].names[value]);
        PlatformControlEvent(event);
        if (kSettings[setting].apply != NULL)
            kSettings[setting].apply(value);
    }
}

const char *settings_pin(void)
{
    return settings.pin[0] != '\0' ? settings.pin : NULL;
}

void settings_pin_set(const char *pin)
{
    char next[PIN_SIZE] = "";

    if (pin != NULL && strlen(pin) == PIN_SIZE - 1) {
        size_t i = 0;

        while (i < PIN_SIZE - 1 && pin[i] >= '0' && pin[i] <= '9')
            i++;
        if (i == PIN_SIZE - 1)
            memcpy(next, pin, sizeof next);
    }
    if (memcmp(next, settings.pin, sizeof next) == 0)
        return;
    memcpy(settings.pin, next, sizeof next);
    settings.dirty = true;
}

int PlatformSettingValueCount(int setting)
{
    return valid(setting) ? kSettings[setting].count : 0;
}

int PlatformSettingAvailable(int setting)
{
    return valid(setting) && kSettings[setting].available;
}

int PlatformButtonAction(int button)
{
    return (button + PlatformSettingGet(PORT_BIND_A + button)) % PORT_BUTTON_COUNT;
}

void PlatformSwapButtons(int first, int second)
{
    int a = PlatformButtonAction(first), b = PlatformButtonAction(second);
    PlatformSettingSet(PORT_BIND_A + first, (b - first + PORT_BUTTON_COUNT) % PORT_BUTTON_COUNT);
    PlatformSettingSet(PORT_BIND_A + second, (a - second + PORT_BUTTON_COUNT) % PORT_BUTTON_COUNT);
    input_suppress_held();
    PlatformControlEvent("buttons swapped");
}

void PlatformResetButtons(void)
{
    for (int i = 0; i < PORT_BUTTON_COUNT; i++)
        PlatformSettingSet(PORT_BIND_A + i, 0);
    input_suppress_held();
    PlatformControlEvent("buttons reset");
}
