/*
 * trace.h: --trace PATH, what the game is doing, a line per change (trace.c).
 */
#ifndef TRACE_H
#define TRACE_H

#include <stdint.h>

/* 0, or -1 (after a message) if the file cannot be written. */
int trace_open(const char *path);
void trace_close(void);

/* After frame `frame`: writes a line if anything traced changed. */
void trace_frame(uint32_t frame);

#endif /* TRACE_H */
