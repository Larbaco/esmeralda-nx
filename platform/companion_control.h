/*
 * companion_control.h: the companion app's phone control (docs/COMPANION.md, "Phone control"): the battle's action, move and target
 * menus, answered from the phone as synthetic button presses.
 *
 * Two threads meet here and nowhere else (besides the mailbox of the snapshot):
 *
 *   server thread  ->  companion_ctl_submit()   a command (a wait-free ring of 8)
 *   game thread    <-  companion_control_frame() drains it, once a frame, at the host hook; no pret code ever runs on
 *                      the server thread
 *   game thread    ->  the result of each ticket (a second ring of 8)
 *   server thread  <-  companion_ctl_reap()     the answer it was holding the HTTP request for
 *
 * The game thread's executor reads the battle controller's own state (which menu is waiting, where its cursor is)
 * and presses A, B and the D-pad, one tap at a time, through input_synthetic(): the game cannot tell the phone's
 * tap from the player's thumb. It presses only while the controller stands exactly at HandleInputChooseAction,
 * HandleInputChooseMove or HandleInputChooseTarget, and the question's number (q) must be the one the command named.
 */
#ifndef COMPANION_CONTROL_H
#define COMPANION_CONTROL_H

#include <stdbool.h>
#include <stdint.h>

enum companion_ctl_kind { CTL_NONE, CTL_ACTION, CTL_MOVE, CTL_TARGET };

enum companion_ctl_act {
    ACT_NONE,
    ACT_FIGHT, /* action menu: cursor 0, A */
    ACT_BAG,   /* 1 */
    ACT_MON,   /* 2 */
    ACT_RUN,   /* 3 */
    ACT_MOVE,  /* move menu: arg = the slot 0-3 */
    ACT_TARGET, /* target choice: arg = the battler id */
    ACT_BACK,  /* B */
};

/* What the game thread answers to a command; the HTTP reply's "r". */
enum companion_ctl_result {
    RES_NONE,
    RES_OK,    /* accepted: the presses follow, in the next frames */
    RES_DUP,   /* this n was already seen (the first answer stands, nothing is done twice) */
    RES_STALE, /* the question is not the one the command named, or no question is waiting */
    RES_BUSY,  /* an earlier command is still being pressed */
    RES_BAD,   /* the action does not belong to the question, or its argument is not a choice there */
};

struct companion_cmd {
    uint32_t ticket; /* the server's, to find the held request again */
    uint32_t n;      /* the token's sequence number */
    uint16_t q;      /* the question the phone saw */
    uint8_t slot;    /* the token's slot, 0-3 */
    uint32_t born_ms; /* when the server read it (companion_os_now_ns / 1e6, low 32 bits): the game drops a command that waited too long */
    uint8_t act, arg;
};

struct companion_res {
    uint32_t ticket;
    uint8_t code; /* enum companion_ctl_result */
};

/* Server thread. false when the ring is full. */
bool companion_ctl_submit(const struct companion_cmd *cmd);
/* Server thread. One finished answer, or false. */
bool companion_ctl_reap(struct companion_res *out);

/* Any thread: is phone control on (the PHONE CONTROL row, with COMPANION on and a PIN)? */
bool companion_control_enabled(void);
/* Game thread: turns control on or off. Turning it on looks up pret's controller functions in the symbol table (once;
 * 0.56 ms), so that no frame of a battle ever does. Off, the executor releases a key it holds the next frame. */
void companion_control_set_enabled(bool on);
/* Server thread: too many wrong PINs. Control goes off at once for every thread; the game thread's next frame runs
 * the handler below, which turns the setting off and voids the PIN. */
void companion_control_kill(void);
void companion_control_set_kill_handler(void (*fn)(void));

/* A token slot was issued: its sequence memory restarts. Server thread; a message through the command ring, so the game
 * thread restarts that slot's sequence in the order commands were sent. */
void companion_control_forget(unsigned slot);

/* Game thread, EVERY frame at the host hook, before the frame's keys are written: drains the ring, watches the
 * battle controller, presses. Returns at its first line while control is off. */
void companion_control_frame(uint32_t frame);

/* The log (any thread; one line, no newline) and, for headless tests only, a sleep per frame while a question waits. */
void companion_control_set_log(void (*fn)(const char *line));
void companion_control_set_pace_us(unsigned us);
/* Host tests: the game thread sleeps this long, once, before it first drains a command (a HOME or sleep in miniature). */
void companion_control_set_stall_ms(unsigned ms);

/* Game thread: the part of the snapshot ("ctl") and the battler ids. */
struct companion_ctl_view {
    bool on;
    uint16_t q;        /* the question's number, counted up at each entry into an action, move or target menu */
    uint8_t kind;      /* enum companion_ctl_kind */
    uint8_t battler;   /* whose menu: the battler id, 0 or 2 */
    uint8_t cursor;    /* the menu's own cursor (battler id in a target choice) */
    uint8_t moves;     /* how many moves the move menu offers */
    uint8_t targets;   /* a mask of battler ids the target cursor can reach */
    uint8_t back;      /* B is a choice here */
    uint32_t last_n;   /* the last command's n and how it ended */
    const char *last_end; /* "run", "done", "abort-state", "abort-timeout", or NULL */
};
/* Game thread, at the end of the run: one "ctl cost" line (frames with and without a question, mean and max ns). */
void companion_control_report(void);

void companion_control_view(struct companion_ctl_view *out);

#endif /* COMPANION_CONTROL_H */
