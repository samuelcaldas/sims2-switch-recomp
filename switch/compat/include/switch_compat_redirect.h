/* Switch compat: SWITCH_COMPAT_ACTIVE is 1 when the wrapper headers redirect calls to the compat_* shims.
 * It is on for the Switch build (__SWITCH__) and for host tests that define SWITCH_COMPAT_REDIRECT.
 * Without it a wrapper only adds declarations and leaves every host-libc call untouched. */
#ifndef SWITCH_COMPAT_REDIRECT_H
#define SWITCH_COMPAT_REDIRECT_H

#if defined(__SWITCH__) || defined(SWITCH_COMPAT_REDIRECT)
#define SWITCH_COMPAT_ACTIVE 1
#else
#define SWITCH_COMPAT_ACTIVE 0
#endif

#endif
