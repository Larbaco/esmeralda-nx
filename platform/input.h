/*
 * input.h: the keypad (GBATEK "GBA Keypad Input").
 *
 * KEYINPUT (4000130h) holds the ten keys, 0 = pressed. The host decides
 * which keys are down each frame (keyboard, or a scripted press for
 * headless runs) and writes them here at the end of the frame, where the
 * game's next ReadKeys sees them.
 */
#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>

/* GBATEK KEYINPUT bit numbers. */
#define INPUT_A 0x001u
#define INPUT_B 0x002u
#define INPUT_SELECT 0x004u
#define INPUT_START 0x008u
#define INPUT_RIGHT 0x010u
#define INPUT_LEFT 0x020u
#define INPUT_UP 0x040u
#define INPUT_DOWN 0x080u
#define INPUT_R 0x100u
#define INPUT_L 0x200u
#define INPUT_X 0x400u
#define INPUT_Y 0x800u
#define INPUT_ZL 0x1000u
#define INPUT_ZR 0x2000u
#define INPUT_ALL 0x3FFu

/* After a swap, wait for release before applying the new assignments. */
void input_suppress_held(void);
int input_speed(void);
int input_quit_requested(void);

/* keys: physical buttons. Only the ten GBA actions reach KEYINPUT. */
void input_write_keyinput(uint16_t keys);

/* A key name (A, B, SELECT, START, RIGHT, LEFT, UP, DOWN, R, L, X, Y, ZL, ZR), or 0. */
uint16_t input_key_from_name(const char *name);

#endif /* INPUT_H */
