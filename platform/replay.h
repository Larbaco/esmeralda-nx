/*
 * replay.h: input replays that wait on the game's state.
 *
 * A replay script stands in for a player at the keypad (tests/route/). It is
 * text, one command per line, `#` to the end of a line is a comment. The
 * driver runs once after every frame and decides the keys for the next one,
 * so a route never counts frames: it waits for the map, the flag, the
 * battle's end. Everything it reads is game state, never the host's clock,
 * so a run is the same on every host and every run.
 *
 * KEYS is a key or keys joined by '+': A, B, START, SELECT, UP, DOWN, LEFT,
 * RIGHT, L, R, X, Y, ZL, ZR. A tap holds the keys one frame and releases them one frame.
 *
 *   wait N                      N frames without keys
 *   press KEYS [N]              N taps (default 1)
 *   hold KEYS N                 hold KEYS for N frames
 *   hold KEYS until COND        hold KEYS until COND holds
 *   press KEYS until COND       tap KEYS until COND holds (dialogue)
 *   wait-until COND             no keys until COND holds
 *   auto until COND             the automatic player (below) until COND holds
 *   messages until COND         the automatic player without the battle's action and move menus: it presses
 *                               nothing there, so somebody else (the companion app's phone, tests/companion) chooses,
 *                               and advances text and prompts like a person at the console
 *   expect COND                 fail the run unless COND holds now
 *   walk-to X Y                 walk to tile (X, Y) of the current map: a
 *                               path is planned every frame around walls,
 *                               ledges, water and people; battles and text on
 *                               the way are left to the automatic player. The
 *                               map must not change on the way, unless (X, Y)
 *                               is a warp: a door or stairs end the command
 *                               when the map changes; an exit mat ends it on
 *                               the mat (then: hold DOWN until map=...).
 *   grind X1 Y1 X2 Y2 until COND
 *                               walk back and forth between two tiles (in
 *                               grass) and fight what comes, until COND holds
 *                               while the player is free to walk
 *   battle-auto                 the automatic player until a battle has been
 *                               fought and the overworld takes keys again
 *   face DIR                    turn to DOWN, UP, LEFT or RIGHT
 *   screenshot NAME             write NAME.png to the output directory
 *   dump-map NAME               write the current map as text to NAME.txt
 *   label NAME / goto NAME [if COND]
 *   call NAME / return          run from label NAME until a return
 *   log TEXT                    a line in the run log
 *   pause-ms N                  sleep N wall-clock milliseconds (at most 60000) and go on, no
 *                               frame passes: for a client outside the game to see a state
 *                               (tests/companion); the only command that reads the host's clock
 *
 * Each waiting command takes "max N" at the end: fail if it takes more than
 * N frames (defaults in replay.c).
 *
 * The automatic player (replay_game.h rg_auto): in a battle, the damaging
 * move with the most expected damage, and RUN from a wild battle when the
 * lead's HP is under a quarter; in an evolution, let it happen and decline
 * new moves; otherwise B through text.
 *
 * COND is terms joined by '&' (all) or '|' (any, binds looser): FACT, or
 * FACT OP VALUE with OP one of = != < <= > >=. A bare FACT means FACT != 0,
 * !FACT means FACT = 0.
 * FACT is a name from replay_game.c's table, with ":ARG" for those that
 * take one: map=MAP_ROUTE101, flag:FLAG_BADGE01_GET, level:0>=12,
 * cb2=CB2_Overworld, task:Task_HandleYesNoInput. VALUE is a number, a pret
 * constant (MAP_*, FLAG_*, VAR_*, SPECIES_*, MOVE_*, ITEM_*, B_OUTCOME_*,
 * MUS_*, PORT_*), a direction, or for cb2 a function name.
 *
 * The run log (OUT/run.log and stdout) has a line for each finished command,
 * each map change, each battle and each failure, with the frame number. Two
 * runs of a script from a clean start give the same log.
 */
#ifndef PLATFORM_REPLAY_H
#define PLATFORM_REPLAY_H

#include <stdbool.h>
#include <stdint.h>

enum replay_status {
    REPLAY_RUNNING,
    REPLAY_PASSED, /* the script ended */
    REPLAY_FAILED, /* a command failed or timed out; the log says why */
};

/* Reads and checks the script; out_dir gets the log and screenshots. 0, or
 * -1 with the first error (line and reason) on stderr. */
int replay_open(const char *script_path, const char *out_dir);

/* Call after every frame with its number, its picture and the picture's
 * width, or NULL when the frame was run without drawing it
 * (frame_skip_next_picture). Sets *keys to what the game reads in the next
 * frame. A screenshot on a frame without a picture fails the run. */
enum replay_status replay_frame(uint32_t frame, const uint16_t *pixels, unsigned width, uint16_t *keys);

/* After replay_frame: whether the next frame's picture may be needed, for a
 * screenshot. A headless run draws only those frames. */
bool replay_picture_wanted(void);

/* Closes the log. */
void replay_close(void);

/* Prints the facts a COND can use. */
void replay_print_facts(void);

#endif /* PLATFORM_REPLAY_H */
