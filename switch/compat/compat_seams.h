/* Switch compat: seams that compat_process.c calls and the Switch glue (Task 8c) or a host test provides. */
#ifndef SWITCH_COMPAT_SEAMS_H
#define SWITCH_COMPAT_SEAMS_H

#include <stddef.h>
#include <stdint.h>

/* Fills the buffer with random bytes; returns 0 on success, -1 on failure. */
int compat_random_fill(void *buffer, size_t length);
/* Restricts the calling thread to the given core mask; returns 0 on success. */
int compat_set_core_mask(uint64_t mask);

#endif
