#ifndef SWITCH_GLES_PLATFORM_SEAMS_H
#define SWITCH_GLES_PLATFORM_SEAMS_H

#include <switch.h>
#include <sys/types.h>
#include <pthread.h>
#include <time.h>

#ifndef TIMER_ABSTIME
#define TIMER_ABSTIME 1
#endif
/* newlib lacks the per-thread CPU clock. Probe timing is diagnostic only. */
#ifndef CLOCK_THREAD_CPUTIME_ID
#define CLOCK_THREAD_CPUTIME_ID CLOCK_MONOTONIC
#endif

int pthread_setname_np(pthread_t thread, const char *name);
int clock_nanosleep(clockid_t clock, int flags, const struct timespec *request,
                    struct timespec *remaining);

typedef NWindow ANativeWindow;
void ANativeWindow_release(ANativeWindow *window);
int ANativeWindow_getWidth(ANativeWindow *window);
int ANativeWindow_getHeight(ANativeWindow *window);

/* Android's <sys/system_properties.h> is not included on Switch; shared renderer code sizes its property buffers
 * with PROP_VALUE_MAX (92 on Android). Every lookup here is empty. */
#ifndef PROP_VALUE_MAX
#define PROP_VALUE_MAX 92
#endif
int __system_property_get(const char *name, char *value);
pid_t gettid(void);

void switch_gles_report(const char *line);
void switch_gles_report_context(void);
void void_android_screen_size(int *w, int *h);

#endif
