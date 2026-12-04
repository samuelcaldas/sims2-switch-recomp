/* Switch compat: prctl(2) is accepted and ignored (memory.c only names its VMA). */
#ifndef SWITCH_COMPAT_SYS_PRCTL_H
#define SWITCH_COMPAT_SYS_PRCTL_H

#define PR_SET_VMA 0x53564d41
#define PR_SET_VMA_ANON_NAME 0

#ifdef __cplusplus
extern "C" {
#endif

int compat_prctl(int option, ...);

#ifdef __cplusplus
}
#endif

#define prctl compat_prctl

#endif
