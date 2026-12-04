/* Switch compat: syscall(2) subset (getrandom, gettid) and a per-thread gettid.
 * __NR_memfd_create is deliberately NOT defined; zip_files.c is guarded in Task 10.
 * SYS_tgkill is deliberately NOT defined either: gettid() is a counter, not a kernel id. */
#ifndef SWITCH_COMPAT_SYS_SYSCALL_H
#define SWITCH_COMPAT_SYS_SYSCALL_H

#include <sys/types.h>

#ifndef SYS_gettid
#define SYS_gettid 178
#endif
#ifndef SYS_getrandom
#define SYS_getrandom 278
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Unsupported numbers return -1 with errno ENOSYS. */
long compat_syscall(long number, ...);
/* A process-unique id per calling thread, from an atomic counter (not a kernel thread id). */
pid_t compat_gettid(void);

#ifdef __cplusplus
}
#endif

#define syscall compat_syscall
#define gettid compat_gettid

#endif
