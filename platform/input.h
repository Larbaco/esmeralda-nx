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
#define INPUT_ALL 0x3FFu

/* keys: the pressed keys, INPUT_* bits. */
void input_write_keyinput(uint16_t keys);

/* A key name (A, B, SELECT, START, RIGHT, LEFT, UP, DOWN, R, L), or 0. */
uint16_t input_key_from_name(const char *name);

#endif /* INPUT_H */
