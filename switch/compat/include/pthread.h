/* Switch compat wrapper: pthread_getattr_np (stack from a seam) and pthread_setname_np.
 * Both are declared by the pinned newlib but have no definition at Switch link time (measured with a link probe). */
#ifndef SWITCH_COMPAT_PTHREAD_H
#define SWITCH_COMPAT_PTHREAD_H

#include_next <pthread.h>
#include "switch_compat_redirect.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Fills attr with the calling thread's stack from compat_thread_stack; EINVAL for any other thread. */
int compat_pthread_getattr_np(pthread_t thread, pthread_attr_t *attr);
/* Accepts and ignores the name. */
int compat_pthread_setname_np(pthread_t thread, const char *name);

#ifdef __cplusplus
}
#endif

#if SWITCH_COMPAT_ACTIVE
#define pthread_getattr_np compat_pthread_getattr_np
#define pthread_setname_np compat_pthread_setname_np
#endif

#endif
