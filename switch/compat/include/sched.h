/* Switch compat wrapper: adds cpu_set_t and affinity shims (cores 0-2 only) when the libc lacks them. */
#ifndef SWITCH_COMPAT_SCHED_H
#define SWITCH_COMPAT_SCHED_H

#include_next <sched.h>
#include <stddef.h>
#include <string.h>
#include <sys/types.h>
#include "switch_compat_redirect.h"

#ifndef CPU_SETSIZE
#define CPU_SETSIZE 1024
#define COMPAT_CPU_BITS (8 * sizeof(unsigned long))
typedef struct { unsigned long bits[CPU_SETSIZE / (8 * sizeof(unsigned long))]; } cpu_set_t;
#define CPU_ZERO(set) ((void)memset((set), 0, sizeof(cpu_set_t)))
#define CPU_SET(cpu, set) ((void)((set)->bits[(cpu) / COMPAT_CPU_BITS] |= 1ul << ((cpu) % COMPAT_CPU_BITS)))
#define CPU_CLR(cpu, set) ((void)((set)->bits[(cpu) / COMPAT_CPU_BITS] &= ~(1ul << ((cpu) % COMPAT_CPU_BITS))))
#define CPU_ISSET(cpu, set) (((set)->bits[(cpu) / COMPAT_CPU_BITS] >> ((cpu) % COMPAT_CPU_BITS)) & 1ul)
#define CPU_COUNT(set) compat_cpu_count(set)
#endif

#ifdef __cplusplus
extern "C" {
#endif

int compat_cpu_count(const cpu_set_t *set);
/* Reports cores 0-2 (the cores Horizon gives applications). */
int compat_sched_getaffinity(pid_t pid, size_t size, cpu_set_t *set);
/* EINVAL for an empty set or any core above 2; otherwise forwards the mask to compat_set_core_mask. */
int compat_sched_setaffinity(pid_t pid, size_t size, const cpu_set_t *set);

#ifdef __cplusplus
}
#endif

#if SWITCH_COMPAT_ACTIVE
#define sched_getaffinity compat_sched_getaffinity
#define sched_setaffinity compat_sched_setaffinity
#endif

#endif
