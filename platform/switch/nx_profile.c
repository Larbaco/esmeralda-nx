/* Whose save on the Switch, chosen as the owner's dw3-switch chooses it.
 *
 * Adapted from dw3-switch (MIT, same owner; THIRD_PARTY.md):
 * platforms/switch/source/user_switch.c (the account calls and their order)
 * and port/saves/user_saves.c (the folder name and the copy of the old
 * saves). Design and owner decisions: dw3's docs/PER_USER_SAVES.md. Changed
 * here: one folder per user with the saves in it (no region folders), the
 * resolver calls libnx directly (no provider seam), and the files copied are
 * this game's saves. The save's name in the folder is main.c's rule from
 * before profiles (the ROM's name, or an old emerald.sav).
 *
 * Order: accountInitialize (failure: the shared folder), the preselected
 * user, the only user, else pselShowUserSelector. A cancel or an error in
 * the selector means the game does not start and nothing is written. Every
 * step is logged, since the console's answers are unverified on the OLED.
 */
#include "nx_profile.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <switch.h>

#include "nx_game.h"
#include "nx_host.h"

#define SAVES_DIR NX_GAME_DIR "/saves"
#define SHARED_KEY "shared"

static bool s_account_open;

static const char *applet_type_name(AppletType type)
{
    switch (type) {
    case AppletType_Application: return "Application";
    case AppletType_SystemApplet: return "SystemApplet";
    case AppletType_LibraryApplet: return "LibraryApplet";
    case AppletType_OverlayApplet: return "OverlayApplet";
    case AppletType_SystemApplication: return "SystemApplication";
    default: return "other";
    }
}

/* The user, or an all-zero uid for the shared folder. False: the game must
 * not start. */
static bool choose_user(AccountUid *uid, const char **reason)
{
    AccountUid users[ACC_USER_LIST_SIZE];
    PselUserSelectionSettings settings;
    s32 count = 0;
    Result rc;

    memset(uid, 0, sizeof *uid);
    rc = accountInitialize(AccountServiceType_Application);
    nx_host_log("profile: accountInitialize rc=0x%x", (unsigned)rc);
    if (R_FAILED(rc)) {
        *reason = "shared (no account service)";
        return true;
    }
    s_account_open = true;

    rc = accountGetPreselectedUser(uid);
    nx_host_log("profile: accountGetPreselectedUser rc=0x%x valid=%d", (unsigned)rc,
                R_SUCCEEDED(rc) && accountUidIsValid(uid));
    if (R_SUCCEEDED(rc) && accountUidIsValid(uid)) {
        *reason = "preselected";
        return true;
    }

    memset(users, 0, sizeof users);
    rc = accountListAllUsers(users, ACC_USER_LIST_SIZE, &count);
    nx_host_log("profile: accountListAllUsers rc=0x%x count=%d", (unsigned)rc, (int)count);
    if (R_FAILED(rc)) {
        *reason = "error (no user list)";
        return false;
    }
    if (count == 1 && accountUidIsValid(&users[0])) {
        *uid = users[0];
        *reason = "only user";
        return true;
    }
    if (count <= 0) {
        memset(uid, 0, sizeof *uid);
        *reason = "shared (no users)";
        return true;
    }

    memset(uid, 0, sizeof *uid);
    memset(&settings, 0, sizeof settings);
    nx_host_log("profile: showing the system profile selector");
    rc = pselShowUserSelector(uid, &settings);
    nx_host_log("profile: pselShowUserSelector rc=0x%x (module %u desc %u) valid=%d", (unsigned)rc,
                (unsigned)R_MODULE(rc), (unsigned)R_DESCRIPTION(rc), R_SUCCEEDED(rc) && accountUidIsValid(uid));
    if (R_SUCCEEDED(rc) && accountUidIsValid(uid)) {
        *reason = "selector";
        return true;
    }
    /* Whether a cancel has its own result is unverified (dw3 the same): a
     * cancel and an error both leave without starting the game. */
    *reason = "selector cancelled or failed";
    return false;
}

static void read_nickname(const AccountUid *uid, char *out, size_t size)
{
    AccountProfile profile;
    AccountProfileBase base;

    out[0] = '\0';
    if (!s_account_open || !accountUidIsValid(uid) || R_FAILED(accountGetProfile(&profile, *uid)))
        return;
    memset(&base, 0, sizeof base);
    if (R_SUCCEEDED(accountProfileGet(&profile, NULL, &base)))
        (void)snprintf(out, size, "%.*s", (int)sizeof base.nickname, base.nickname);
    accountProfileClose(&profile);
    for (char *c = out; *c != '\0'; c++) {
        if (*c == '\n' || *c == '\r')
            *c = ' ';
    }
}

static bool is_dir(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool make_dir(const char *path)
{
    return mkdir(path, 0777) == 0 || errno == EEXIST || is_dir(path);
}

/* 0 copied, 1 no such file, -1 error. */
static int copy_file(const char *from, const char *to)
{
    static char buf[16 * 1024];
    FILE *in = fopen(from, "rb");
    FILE *out;
    size_t n;
    int rc = 0;

    if (in == NULL)
        return 1;
    out = fopen(to, "wb");
    if (out == NULL) {
        fclose(in);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            rc = -1;
            break;
        }
    }
    if (ferror(in))
        rc = -1;
    fclose(in);
    if (fclose(out) != 0)
        rc = -1;
    return rc;
}

/* The save, its clock, and the temporaries a stopped write leaves
 * (platform/flash.c, rtc_offset_store.c), which the game recovers. */
static const char *const k_suffixes[] = {"", ".tmp", ".rtc", ".rtc.tmp"};

/* Copies the saves of NX_GAME_DIR into tmp (never moves or deletes them);
 * returns how many, or -1. */
static int copy_old_saves(const char *tmp, const char *save_name)
{
    const char *names[2] = {save_name, "emerald.sav"};
    char from[512], to[512];
    int copied = 0;

    for (int i = 0; i < 2; i++) {
        if (i == 1 && strcmp(save_name, names[1]) == 0)
            break;
        for (size_t s = 0; s < sizeof k_suffixes / sizeof k_suffixes[0]; s++) {
            (void)snprintf(from, sizeof from, "%s/%s%s", NX_GAME_DIR, names[i], k_suffixes[s]);
            (void)snprintf(to, sizeof to, "%s/%s%s", tmp, names[i], k_suffixes[s]);
            int rc = copy_file(from, to);
            if (rc < 0) {
                nx_host_log("profile: copying %s failed: %s", from, strerror(errno));
                return -1;
            }
            if (rc == 0) {
                nx_host_log("profile: copied %s", from);
                copied++;
            }
        }
    }
    return copied;
}

static void write_notes(const char *tmp, const char *nickname, int copied)
{
    char path[512];
    time_t now = time(NULL);
    struct tm tm;
    char date[16] = "unknown";
    FILE *f;

    if (gmtime_r(&now, &tm) != NULL)
        (void)strftime(date, sizeof date, "%Y-%m-%d", &tm);
    (void)snprintf(path, sizeof path, "%s/profile.txt", tmp);
    if ((f = fopen(path, "w")) != NULL) {
        fprintf(f, "nickname=%s\nfirst_seen=%s\n", nickname, date);
        fclose(f);
    }
    (void)snprintf(path, sizeof path, "%s/imported.txt", tmp);
    if ((f = fopen(path, "w")) != NULL) {
        fprintf(f, "source=%s\nfiles_copied=%d\nmode=copy (originals untouched)\n", NX_GAME_DIR, copied);
        fclose(f);
    }
}

/* Makes dir, the first time with a copy of the old saves. The copy is made
 * in dir.tmp and renamed, so a stop half way leaves no half-filled folder. */
static bool prepare(const char *dir, const char *save_name, const char *nickname)
{
    char tmp[300];
    int copied;

    if (is_dir(dir)) {
        nx_host_log("profile: folder exists: no copy");
        return true;
    }
    (void)snprintf(tmp, sizeof tmp, "%s.tmp", dir);
    if (!make_dir(SAVES_DIR) || !make_dir(tmp)) {
        nx_host_log("profile: cannot create %s: %s", tmp, strerror(errno));
        return false;
    }
    if ((copied = copy_old_saves(tmp, save_name)) < 0)
        return false;
    write_notes(tmp, nickname, copied);
    if (rename(tmp, dir) != 0) {
        nx_host_log("profile: cannot rename %s: %s", tmp, strerror(errno));
        return false;
    }
    nx_host_log("profile: new folder, %d file(s) copied from %s", copied, NX_GAME_DIR);
    return true;
}

static const char *choose_dir(const char *save_name)
{
    static char dir[256];
    AccountUid uid;
    const char *reason;
    char nickname[64];
    AppletType type = appletGetAppletType();

    nx_host_log("profile: applet type %s (%d)", applet_type_name(type), (int)type);
    if (!choose_user(&uid, &reason)) {
        nx_host_log("profile: %s: the game does not start; nothing written", reason);
        nx_profile_exit();
        return NULL;
    }
    if (accountUidIsValid(&uid))
        (void)snprintf(dir, sizeof dir, "%s/%016llx%016llx", SAVES_DIR, (unsigned long long)uid.uid[0],
                       (unsigned long long)uid.uid[1]);
    else
        (void)snprintf(dir, sizeof dir, "%s/%s", SAVES_DIR, SHARED_KEY);
    nx_host_log("profile: %s, folder %s", reason, dir);
    read_nickname(&uid, nickname, sizeof nickname);
    if (!prepare(dir, save_name, nickname)) {
        /* Playing on the base folder, as before profiles, beats losing the
         * session (dw3 does the same). */
        nx_host_log("profile: using %s instead", NX_GAME_DIR);
        return NX_GAME_DIR;
    }
    return dir;
}

const char *nx_profile_save_path(const char *rom)
{
    static char name[256], path[512];
    const char *base = strrchr(rom, '/') != NULL ? strrchr(rom, '/') + 1 : rom;
    const char *dot = strrchr(base, '.');
    const char *dir;

    if (dot == NULL || (size_t)(dot - base) + sizeof ".sav" > sizeof name)
        (void)snprintf(name, sizeof name, "emerald.sav");
    else
        (void)snprintf(name, sizeof name, "%.*s.sav", (int)(dot - base), base);
    if ((dir = choose_dir(name)) == NULL)
        return NULL;
    (void)snprintf(path, sizeof path, "%s/%s", dir, name);
    if (access(path, F_OK) != 0) {
        (void)snprintf(path, sizeof path, "%s/emerald.sav", dir);
        if (access(path, F_OK) != 0)
            (void)snprintf(path, sizeof path, "%s/%s", dir, name);
    }
    nx_host_log("profile: save %s", path);
    return path;
}

void nx_profile_exit(void)
{
    if (!s_account_open)
        return;
    accountExit();
    s_account_open = false;
    nx_host_log("profile: account service closed");
}
