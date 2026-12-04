/* Switch compat wrapper: sysconf. The pinned newlib declares it but the Switch link has no definition. */
#ifndef SWITCH_COMPAT_UNISTD_H
#define SWITCH_COMPAT_UNISTD_H

#include_next <unistd.h>
#include "switch_compat_redirect.h"

#ifdef __cplusplus
extern "C" {
#endif

/* _SC_PAGESIZE is 4096; _SC_NPROCESSORS_CONF/ONLN are 3 (application cores); anything else is -1 with EINVAL. */
long compat_sysconf(int name);

#ifdef __cplusplus
}
#endif

#if SWITCH_COMPAT_ACTIVE
#define sysconf compat_sysconf
#endif

#endif
