/* Switch compat wrapper: FNM_CASEFOLD handled by lowercasing both strings before the libc fnmatch. */
#ifndef SWITCH_COMPAT_FNMATCH_H
#define SWITCH_COMPAT_FNMATCH_H

#include_next <fnmatch.h>
#include "switch_compat_redirect.h"

#ifndef FNM_CASEFOLD
#define FNM_CASEFOLD 0x10
#endif

#ifdef __cplusplus
extern "C" {
#endif

int compat_fnmatch(const char *pattern, const char *name, int flags);

#ifdef __cplusplus
}
#endif

#if SWITCH_COMPAT_ACTIVE
#define fnmatch compat_fnmatch
#endif

#endif
