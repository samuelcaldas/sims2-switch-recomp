#ifndef WINDOW_EXERCISER_H
#define WINDOW_EXERCISER_H

#include <stddef.h>
#include <stdint.h>

/* Writes a fixed byte pattern through ADDR(guest_va + i), reads it back and
 * returns the sum of the bytes read. Uses no game data. */
uint64_t window_exerciser_fill_and_sum(uintptr_t guest_va, size_t length);

#endif
