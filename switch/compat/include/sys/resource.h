/* Switch compat wrapper: getpriority/setpriority (no scheduling priorities on Horizon; both succeed). */
#ifndef SWITCH_COMPAT_SYS_RESOURCE_H
#define SWITCH_COMPAT_SYS_RESOURCE_H

#include_next <sys/resource.h>
#include <sys/types.h>
#include "switch_compat_redirect.h"

#ifndef PRIO_PROCESS
#define PRIO_PROCESS 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Always 0. */
int compat_getpriority(int which, id_t who);
/* Always 0 (documented no-op). */
int compat_setpriority(int which, id_t who, int priority);

#ifdef __cplusplus
}
#endif

#if SWITCH_COMPAT_ACTIVE
#define getpriority compat_getpriority
#define setpriority compat_setpriority
#endif

#endif
