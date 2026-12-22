/*
 * settings.h: the port's own settings (pret's include/platform/port_settings.h,
 * patch 0100), kept in a text file apart from the save (CLAUDE.md rule 5).
 *
 * The file is settings.txt: on the Switch in sdmc:/switch/esmeralda-nx/,
 * elsewhere beside the executable, or --settings PATH. A replay starts with
 * none in its output directory, and a --headless run without --settings
 * keeps the defaults, so test runs do not depend on a player's file.
 *
 * One setting a line, key=value with the value's name ("screen=gba"); blank
 * lines and lines starting with # are comments. A missing key, an unknown
 * value or a file that is not text (or over 16 KiB) gives the default,
 * value 0. A write keeps every other line as it was, so keys from a newer
 * build survive.
 *
 * PlatformSettingSet applies a value at once and marks the file to write;
 * settings_flush writes it (host_file_replace), from the frame hook.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include "platform/port_settings.h"

/* Reads path (finishing a write a crash interrupted first). Every setting
 * the file does not give a valid value is at its default. With no path,
 * every setting is at its default and nothing is written. 0, or -1 when the
 * path is too long; a file that cannot be read is reported and ignored. */
int settings_load(const char *path);

/* The value of setting whose name in the file is name, or -1. */
int settings_value_named(int setting, const char *name);

/* A command-line value: in effect for this run, not written to the file
 * unless the menu sets the setting. */
void settings_override(int setting, int value);

/* The PIN of phone control (docs/COMPANION.md, "The PIN"), a line of the file, companion_pin=DDDDDD, kept in plain text:
 * the six digits, or NULL when there is none (a value that is not exactly six digits is none). settings_pin_set
 * stores it (NULL removes it), marks the file to write, and keeps every other line as it was. The PIN is never
 * printed: the start-up line says companion_pin=******. */
const char *settings_pin(void);
void settings_pin_set(const char *pin);

/* Writes the file if a setting changed since it was read or written. 0, or
 * -1 when the write failed (reported; not retried until the next change). */
int settings_flush(void);

#endif /* SETTINGS_H */
