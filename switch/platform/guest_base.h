#ifndef SWITCH_PLATFORM_GUEST_BASE_H
#define SWITCH_PLATFORM_GUEST_BASE_H

#include <stdint.h>

/*
 * Runtime guest window base on Switch. The Horizon address space differs per
 * configuration (36 or 39 bit, region addresses), so no fixed compile-time base is
 * viable; generated code reads this variable through ADDR() (recomp_types.h, built
 * with -DVOID_GUEST_BASE_RUNTIME). Written once by guest_mem_reserve on success, reset
 * to 0 by guest_mem_release. Single-threaded: set before any guest code runs.
 */
extern uintptr_t g_void_guest_base;

#endif
