/* Switch compat wrapper: UTIME_NOW and UTIME_OMIT, which the pinned newlib sys/stat.h lacks.
 * Missing-only: nothing is redefined where the host libc already has it. */
#ifndef SWITCH_COMPAT_SYS_STAT_H
#define SWITCH_COMPAT_SYS_STAT_H

#include_next <sys/stat.h>

#ifndef UTIME_NOW
#define UTIME_NOW ((1l << 30) - 1l)
#endif
#ifndef UTIME_OMIT
#define UTIME_OMIT ((1l << 30) - 2l)
#endif

#endif
