/*
 * elf_symbols.h: the executable's own symbol table, for naming code.
 *
 * The replay driver (replay.h) tells game states apart by the function a
 * callback or task runs, and many of those are static in pret's sources, so
 * the dynamic symbol table does not have them. This reads the full .symtab
 * of /proc/self/exe (an ELF build that is not stripped: Linux x86-64 and
 * aarch64) once. A local symbol is also known as "file.c:name", since pret
 * reuses static names across files (HandleInputChooseAction is in three
 * battle controllers).
 */
#ifndef PLATFORM_ELF_SYMBOLS_H
#define PLATFORM_ELF_SYMBOLS_H

#include <stddef.h>

/* Reads the symbol table. 0, or -1 (reported) when there is none. */
int elf_symbols_load(void);

/* The address of a function or object by name ("Func" for a unique or
 * global name, "file.c:Func" for a static one), or NULL. */
const void *elf_symbols_find(const char *name);

/* The name of the function or object that contains address, or NULL. */
const char *elf_symbols_name(const void *address);

#endif /* PLATFORM_ELF_SYMBOLS_H */
