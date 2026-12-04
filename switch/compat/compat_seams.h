/* Switch compat: seams that compat_process.c calls and the Switch glue (Task 8c) or a host test provides. */
#ifndef SWITCH_COMPAT_SEAMS_H
#define SWITCH_COMPAT_SEAMS_H

#include <stddef.h>
#include <stdint.h>

/* Fills the buffer with random bytes; returns 0 on success, -1 on failure. */
int compat_random_fill(void *buffer, size_t length);
/* Restricts the calling thread to the given core mask; returns 0 on success. */
int compat_set_core_mask(uint64_t mask);

/* Sleeps the calling thread for the given nanoseconds (svcSleepThread on Switch). */
void compat_sleep_ns(int64_t nanoseconds);
/* Reports the calling thread's stack base and size; returns 0 on success. */
int compat_thread_stack(void **base, size_t *size);

#endif
