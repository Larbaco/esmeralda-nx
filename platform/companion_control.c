/*
 * companion_control.c: the game thread's half of phone control (companion_control.h), docs/COMPANION.md, "The input path" and "Threads and rings"
 * and 11.5.
 *
 * Reads pret's own battle globals through its headers, as replay_game.c does (that file's automatic player is the
 * model: it too tells the controller's states apart by the address of pret's static HandleInput* functions, found
 * in the build's symbol table, and presses A and the D-pad toward a target cursor).
 */
#include "companion_control.h"

#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "global.h"
#include "battle.h"
#include "battle_main.h"
#include "main.h"
#include "battle_anim.h"
#include "pokemon.h"
#include "util.h"
#include "constants/battle.h"
#include "constants/moves.h"

#include "companion_os.h"
#include "input.h"
#include "replay_symbols.h"

#define RING 8u
#define SLOTS 4u
#define TIMEOUT_FRAMES 120u /* two seconds at 1x: an executor that has not finished by then gives up */
#define TARGET_CYCLES 5u

struct ring_cmd {
    atomic_uint head, tail; /* head: written by the producer, tail: by the consumer */
    struct companion_cmd cmd[RING];
};
struct ring_res {
    atomic_uint head, tail;
    struct companion_res res[RING];
};

static struct ring_cmd to_game;
static struct ring_res to_server;
/* One word both threads read: control is on (the game thread sets it, from the setting), and the server killed it (it
 * turned itself off after too many wrong PINs: the game thread then turns the setting off and voids the PIN). */
#define STATE_ENABLED 1u
#define STATE_KILLED 2u
static atomic_uint state;
static void (*log_fn)(const char *line);
static void (*kill_fn)(void);
static unsigned pace_us, stall_ms;
static uint64_t stalled_ns; /* the test knob's sleep, taken out of the frame's cost */
#define LATE_MS 1500u /* a command that waited this long in the ring was sent before a pause (HOME, sleep, a long frame): dropped */
static struct { uint64_t frames, total_ns, max_ns, idle_frames, idle_ns; } cost; /* game thread */

/* Game thread only below. */
static struct {
    bool looked_up;
    const void *choose_action, *choose_move, *choose_target, *selecting;
    uint8_t kind, battler, cursor;
    uint16_t q;
    uint32_t last_n[SLOTS];
    uint8_t have_n[SLOTS];
    uint32_t last_end_n;
    const char *last_end;
    bool released; /* the last frame's key was a press: this frame releases */
    struct {
        bool on, final_sent;
        uint8_t act, arg, kind, battler, cycles;
        uint16_t q;
        uint32_t n, start;
    } ex;
} g;

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
    char line[160];
    va_list ap;

    if (log_fn == NULL)
        return;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    log_fn(line);
}

void companion_control_set_log(void (*fn)(const char *line))
{
    log_fn = fn;
}

void companion_control_set_pace_us(unsigned us)
{
    pace_us = us;
}

void companion_control_set_stall_ms(unsigned ms)
{
    stall_ms = ms;
}

/* ---- the rings: wait-free, one producer and one consumer each ----------------------------------------------- */

bool companion_ctl_submit(const struct companion_cmd *cmd)
{
    unsigned head = atomic_load_explicit(&to_game.head, memory_order_relaxed);
    unsigned tail = atomic_load_explicit(&to_game.tail, memory_order_acquire);

    if (head - tail >= RING)
        return false;
    to_game.cmd[head % RING] = *cmd;
    atomic_store_explicit(&to_game.head, head + 1, memory_order_release);
    return true;
}

static bool cmd_pop(struct companion_cmd *out)
{
    unsigned tail = atomic_load_explicit(&to_game.tail, memory_order_relaxed);
    unsigned head = atomic_load_explicit(&to_game.head, memory_order_acquire);

    if (tail == head)
        return false;
    *out = to_game.cmd[tail % RING];
    atomic_store_explicit(&to_game.tail, tail + 1, memory_order_release);
    return true;
}

static void res_push(uint32_t ticket, uint8_t code)
{
    unsigned head = atomic_load_explicit(&to_server.head, memory_order_relaxed);
    unsigned tail = atomic_load_explicit(&to_server.tail, memory_order_acquire);

    if (ticket == 0 || head - tail >= RING)
        return; /* the server times the held request out: the phone resends the same n and learns "dup" */
    to_server.res[head % RING] = (struct companion_res){ticket, code};
    atomic_store_explicit(&to_server.head, head + 1, memory_order_release);
}

bool companion_ctl_reap(struct companion_res *out)
{
    unsigned tail = atomic_load_explicit(&to_server.tail, memory_order_relaxed);
    unsigned head = atomic_load_explicit(&to_server.head, memory_order_acquire);

    if (tail == head)
        return false;
    *out = to_server.res[tail % RING];
    atomic_store_explicit(&to_server.tail, tail + 1, memory_order_release);
    return true;
}

bool companion_control_enabled(void)
{
    return atomic_load_explicit(&state, memory_order_relaxed) & STATE_ENABLED;
}

static void look_up(void);

void companion_control_set_enabled(bool on)
{
    if (on) {
        look_up(); /* the symbol table is scanned here, at the toggle, and never in a frame of a battle (0.56 ms) */
        atomic_fetch_or_explicit(&state, STATE_ENABLED, memory_order_relaxed);
    } else {
        atomic_fetch_and_explicit(&state, ~STATE_ENABLED, memory_order_relaxed);
    }
}

void companion_control_kill(void)
{
    atomic_fetch_or_explicit(&state, STATE_KILLED, memory_order_relaxed);
    atomic_fetch_and_explicit(&state, ~STATE_ENABLED, memory_order_relaxed);
}

void companion_control_set_kill_handler(void (*fn)(void))
{
    kill_fn = fn;
}

/* A fresh token starts its sequence again: a message through the same ring (act NONE, ticket 0). */
void companion_control_forget(unsigned slot)
{
    struct companion_cmd cmd = {.slot = (uint8_t)slot};

    (void)companion_ctl_submit(&cmd);
}

/* ---- watching the controller -------------------------------------------------------------------------------- */

static void look_up(void)
{
    if (g.looked_up)
        return;
    g.choose_action = replay_symbol_find("battle_controller_player.c:HandleInputChooseAction");
    g.choose_move = replay_symbol_find("battle_controller_player.c:HandleInputChooseMove");
    g.choose_target = replay_symbol_find("battle_controller_player.c:HandleInputChooseTarget");
    g.selecting = replay_symbol_find("battle_main.c:HandleTurnActionSelectionState");
    g.looked_up = true;
    if (g.choose_action == NULL || g.choose_move == NULL || g.choose_target == NULL || g.selecting == NULL)
        say("error op=ctl-symbols; phone control sees no question");
}

/* Battles whose player controller is the one these three functions belong to: not a link battle, the Safari Zone
 * (its own controller), Wally's tutorial (its own) or a recorded one. */
static bool battle_is_ours(void)
{
    return gMain.inBattle && !(gBattleTypeFlags & (BATTLE_TYPE_LINK | BATTLE_TYPE_SAFARI | BATTLE_TYPE_WALLY_TUTORIAL
                                                    | BATTLE_TYPE_RECORDED | BATTLE_TYPE_RECORDED_LINK));
}

/* The targets HandleInputChooseTarget's cursor can reach (the loops in pret: opponents that are present, the
 * partner, the user only for a move that may select it). A mask of battler ids. The move is read as pret reads it
 * there, from the party Pokemon's own move at the menu's cursor (not gBattleMons, which a Mimic or a Transform
 * changes), so that this set and the cursor's cycle cannot part. */
static uint8_t reachable_targets(u8 battler)
{
    uint8_t mask = 0;
    u16 move = GetMonData(&gPlayerParty[gBattlerPartyIndexes[battler]], MON_DATA_MOVE1 + (gMoveSelectionCursor[battler] & 3));

    for (u8 t = 0; t < gBattlersCount && t < MAX_BATTLERS_COUNT; t++) {
        if (gAbsentBattlerFlags & gBitTable[t])
            continue;
        if (GetBattlerSide(t) == B_SIDE_OPPONENT || t != battler
            || (move < MOVES_COUNT && (gBattleMoves[move].target & MOVE_TARGET_USER_OR_SELECTED)))
            mask |= (uint8_t)(1u << t);
    }
    return mask;
}

static void observe(void)
{
    uint8_t kind = CTL_NONE, battler = 0;

    if (battle_is_ours() && g.selecting != NULL && (const void *)gBattleMainFunc == g.selecting) {
        for (u8 b = 0; b < MAX_BATTLERS_COUNT && kind == CTL_NONE; b += 2) {
            const void *f;

            if (b >= gBattlersCount || GetBattlerSide(b) != B_SIDE_PLAYER)
                continue;
            f = (const void *)gBattlerControllerFuncs[b];
            if (f == g.choose_action)
                kind = CTL_ACTION;
            else if (f == g.choose_move)
                kind = CTL_MOVE;
            else if (f == g.choose_target)
                kind = CTL_TARGET;
            battler = b;
        }
    }
    if (kind == CTL_NONE)
        battler = 0;
    if (kind != CTL_NONE && (kind != g.kind || battler != g.battler))
        g.q++;
    g.kind = kind;
    g.battler = battler;
    switch (kind) {
    case CTL_ACTION: g.cursor = gActionSelectionCursor[battler]; break;
    case CTL_MOVE: g.cursor = gMoveSelectionCursor[battler]; break;
    case CTL_TARGET: g.cursor = gMultiUsePlayerCursor; break;
    default: g.cursor = 0; break;
    }
}

/* ---- commands -------------------------------------------------------------------------------------------------- */

static bool partner_menu(u8 battler)
{
    return (gBattleTypeFlags & BATTLE_TYPE_DOUBLE) && !(gBattleTypeFlags & BATTLE_TYPE_MULTI)
           && GetBattlerPosition(battler) == B_POSITION_PLAYER_RIGHT
           && !(gAbsentBattlerFlags & gBitTable[GetBattlerAtPosition(B_POSITION_PLAYER_LEFT)]);
}

static bool back_is_a_choice(void)
{
    return g.kind == CTL_MOVE || g.kind == CTL_TARGET || (g.kind == CTL_ACTION && partner_menu(g.battler));
}

/* Does this action belong to the question, with an argument that is one of its choices? */
static bool fits(uint8_t act, uint8_t arg)
{
    switch (act) {
    case ACT_FIGHT:
    case ACT_BAG:
    case ACT_MON:
    case ACT_RUN:
        return g.kind == CTL_ACTION;
    case ACT_MOVE:
        return g.kind == CTL_MOVE && arg < gNumberOfMovesToChoose && arg < MAX_MON_MOVES;
    case ACT_TARGET:
        return g.kind == CTL_TARGET && arg < MAX_BATTLERS_COUNT && (reachable_targets(g.battler) & (1u << arg));
    case ACT_BACK:
        return back_is_a_choice();
    }
    return false;
}

static uint8_t judge(const struct companion_cmd *c, uint32_t now_ms)
{
    if (c->slot >= SLOTS)
        return RES_BAD;
    if (now_ms - c->born_ms > LATE_MS) { /* the phone is told "stale" and nothing is remembered: its n is still free */
        return RES_STALE;
    }
    if (g.have_n[c->slot] && c->n <= g.last_n[c->slot])
        return RES_DUP;
    g.have_n[c->slot] = 1;
    g.last_n[c->slot] = c->n;
    if (g.ex.on)
        return RES_BUSY;
    if (g.kind == CTL_NONE || c->q != g.q)
        return RES_STALE;
    if (!fits(c->act, c->arg))
        return RES_BAD;
    g.ex.on = true;
    g.ex.final_sent = false;
    g.ex.act = c->act;
    g.ex.arg = c->arg;
    g.ex.kind = g.kind;
    g.ex.battler = g.battler;
    g.ex.q = g.q;
    g.ex.n = c->n;
    g.ex.cycles = 0;
    g.ex.start = 0; /* set by the caller with the frame */
    g.last_end_n = c->n;
    g.last_end = "run";
    return RES_OK;
}

static const char *result_name(uint8_t r)
{
    switch (r) {
    case RES_OK: return "ok";
    case RES_DUP: return "dup";
    case RES_STALE: return "stale";
    case RES_BUSY: return "busy";
    case RES_BAD: return "bad";
    }
    return "?";
}

static const char *act_name(uint8_t a)
{
    static const char *const names[] = {"-", "fight", "bag", "mon", "run", "move", "target", "back"};

    return a < sizeof names / sizeof names[0] ? names[a] : "?";
}

/* The lines of refused commands: the first 20, then one a minute, with how many were refused since (a phone that sends ten a second
 * that cannot act must not fill boot.log; every accepted command and every key is still a line). */
static struct { unsigned logged, since; uint32_t next_ms; } drops;
static char drop_text[48]; /* " (4294967295 refused since the last line)" is 42 bytes with its NUL */

static bool drop_log_due(uint32_t now_ms)
{
    drops.since++;
    if (drops.logged >= 20u && (int32_t)(now_ms - drops.next_ms) < 0)
        return false;
    if (drops.logged >= 20u)
        drops.next_ms = now_ms + 60000u;
    drop_text[0] = '\0';
    if (drops.since > 1)
        snprintf(drop_text, sizeof drop_text, " (%u refused since the last line)", drops.since);
    drops.logged++;
    drops.since = 0;
    return true;
}

static const char *drop_note(void)
{
    return drop_text;
}

static void drain(uint32_t frame)
{
    struct companion_cmd c;

    while (cmd_pop(&c)) {
        uint8_t r;

        if (c.act != ACT_NONE && stall_ms != 0) { /* tests: a pause between the server's read and the game's drain, once */
            struct timespec ts = {(time_t)(stall_ms / 1000u), (long)(stall_ms % 1000u) * 1000000L};

            stall_ms = 0;
            stalled_ns = (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
            nanosleep(&ts, NULL);
        }
        if (c.act == ACT_NONE) { /* a token was issued: its sequence starts again */
            if (c.slot < SLOTS)
                g.have_n[c.slot] = 0;
            continue;
        }
        uint32_t now_ms = (uint32_t)(companion_os_now_ns() / 1000000u);

        r = judge(&c, now_ms);
        if (r == RES_OK)
            g.ex.start = frame;
        if (r == RES_OK || drop_log_due(now_ms))
            say("ctl %s n=%u q=%u act=%s arg=%u at kind=%u q=%u -> %s%s", r == RES_OK ? "accept" : "drop", c.n, c.q, act_name(c.act),
                c.arg, g.kind, g.q, result_name(r), r == RES_OK ? "" : drop_note());
        res_push(c.ticket, r);
    }
}

/* ---- pressing ------------------------------------------------------------------------------------------------ */

/* Menus laid out 2x2 (0 1 / 2 3): the key that moves the cursor one step toward target, A on it (replay_game.c). */
static uint16_t toward(uint8_t cursor, uint8_t target)
{
    if (cursor == target)
        return INPUT_A;
    if ((cursor & 1) != (target & 1))
        return (target & 1) ? INPUT_RIGHT : INPUT_LEFT;
    return (target & 2) ? INPUT_DOWN : INPUT_UP;
}

static void end_command(const char *how, uint32_t frame)
{
    say("ctl end n=%u act=%s r=%s frames=%u", g.ex.n, act_name(g.ex.act), how, frame - g.ex.start);
    g.last_end = how;
    g.ex.on = false;
}

static uint16_t decide(void)
{
    switch (g.ex.act) {
    case ACT_FIGHT: case ACT_BAG: case ACT_MON: case ACT_RUN:
        return toward(g.cursor, (uint8_t)(g.ex.act - ACT_FIGHT));
    case ACT_MOVE:
        return toward(g.cursor, g.ex.arg);
    case ACT_TARGET:
        if (g.cursor == g.ex.arg)
            return INPUT_A;
        return g.ex.cycles++ < TARGET_CYCLES ? INPUT_RIGHT : 0; /* the cursor cycles through the reachable ones */
    case ACT_BACK:
        return INPUT_B;
    }
    return 0;
}

static void run(uint32_t frame, bool release_frame)
{
    uint16_t key;

    if (!g.ex.on)
        return;
    if (g.kind != g.ex.kind || g.battler != g.ex.battler || g.q != g.ex.q) {
        end_command(g.ex.final_sent ? "done" : "abort-state", frame);
        return;
    }
    if (frame - g.ex.start > TIMEOUT_FRAMES) {
        end_command("abort-timeout", frame);
        return;
    }
    if (release_frame) /* a tap is one frame down and one frame up */
        return;
    key = decide();
    if (key == 0) {
        end_command("abort-stuck", frame);
        return;
    }
    if (key == INPUT_A || key == INPUT_B)
        g.ex.final_sent = true;
    input_synthetic(key);
    g.released = true;
    say("ctl key %s frame=%u kind=%u q=%u", key == INPUT_A ? "A" : key == INPUT_B ? "B" : key == INPUT_UP ? "UP"
        : key == INPUT_DOWN ? "DOWN" : key == INPUT_LEFT ? "LEFT" : "RIGHT", frame, g.kind, g.q);
}

static void frame_body(uint32_t frame, bool release_frame)
{
    if (release_frame) { /* the frame after a press: the keys go up (also when control was just turned off) */
        input_synthetic(0);
        g.released = false;
    }
    if (!companion_control_enabled())
        return;
    observe();
    drain(frame);
    run(frame, release_frame);
}

void companion_control_frame(uint32_t frame)
{
    bool release_frame = g.released;
    uint64_t t0;
    unsigned now = atomic_load_explicit(&state, memory_order_relaxed);

    if (now == 0 && !release_frame)
        return; /* control off: this line is all a frame costs */
    if (now & STATE_KILLED) { /* the server turned control off: the game thread, which owns the settings, says so */
        atomic_fetch_and_explicit(&state, ~STATE_KILLED, memory_order_relaxed);
        if (kill_fn != NULL)
            kill_fn();
    }
    t0 = companion_os_now_ns();
    frame_body(frame, release_frame);
    t0 = companion_os_now_ns() - t0 - stalled_ns;
    stalled_ns = 0;
    if (g.kind == CTL_NONE) {
        cost.idle_frames++;
        cost.idle_ns += t0;
    } else {
        cost.frames++;
        cost.total_ns += t0;
    }
    if (t0 > cost.max_ns)
        cost.max_ns = t0;
    if (g.kind != CTL_NONE && pace_us != 0) { /* tests: a headless game waiting for a person would spin */
        struct timespec ts = {0, (long)pace_us * 1000L};

        nanosleep(&ts, NULL);
    }
}

void companion_control_report(void)
{
    if (cost.frames + cost.idle_frames != 0)
        say("ctl cost: %llu frames with no question mean %llu ns, %llu with one mean %llu ns, max %llu ns",
            (unsigned long long)cost.idle_frames, (unsigned long long)(cost.idle_frames ? cost.idle_ns / cost.idle_frames : 0),
            (unsigned long long)cost.frames, (unsigned long long)(cost.frames ? cost.total_ns / cost.frames : 0),
            (unsigned long long)cost.max_ns);
}

void companion_control_view(struct companion_ctl_view *out)
{
    memset(out, 0, sizeof *out);
    out->on = companion_control_enabled();
    if (!out->on)
        return;
    out->q = g.q;
    out->kind = g.kind;
    out->battler = g.battler;
    out->cursor = g.cursor;
    if (g.kind == CTL_MOVE)
        out->moves = gNumberOfMovesToChoose;
    if (g.kind == CTL_TARGET)
        out->targets = reachable_targets(g.battler);
    out->back = g.kind != CTL_NONE && back_is_a_choice();
    out->last_n = g.last_end_n;
    out->last_end = g.last_end;
}
