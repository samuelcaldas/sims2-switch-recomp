/* Switch compat wrapper: sysconf and gettid. The pinned newlib declares it but the Switch link has no definition. */
#ifndef SWITCH_COMPAT_UNISTD_H
#define SWITCH_COMPAT_UNISTD_H

#include_next <unistd.h>
#include "switch_compat_redirect.h"

#ifdef __cplusplus
extern "C" {
#endif

/* _SC_PAGESIZE is 4096; _SC_NPROCESSORS_CONF/ONLN are 3 (application cores); anything else is -1 with EINVAL. */
long compat_sysconf(int name);
/* A process-unique id per calling thread (counter, not a kernel id); Android declares gettid in unistd.h. */
pid_t compat_gettid(void);

#ifdef __cplusplus
}
#endif

#if SWITCH_COMPAT_ACTIVE
#define sysconf compat_sysconf
#define gettid compat_gettid
#endif

#endif
