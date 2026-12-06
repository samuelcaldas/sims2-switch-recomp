/* Switch compat: portable process shims (dlfcn, syscall, gettid, properties, native window, prctl).
 * pthread_setname_np / pthread_getcpuclockid are not shimmed here: Task 3 showed getcpuclockid resolves
 * in libnx; pthread_setname_np needs a declaration and is added with the Task 8b pthread wrapper. */
#include <errno.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "compat_seams.h"
#include <dlfcn.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/system_properties.h>
#include <android/native_window.h>

#undef dlopen
#undef dlsym
#undef dladdr
#undef dlerror
#undef syscall
#undef gettid
#undef prctl

static const char UNAVAILABLE_MESSAGE[] = "dlopen unavailable on Switch";

void *compat_dlopen(const char *path, int flags)
{
    (void)path;
    (void)flags;
    return NULL;
}

void *compat_dlsym(void *handle, const char *name)
{
    (void)handle;
    (void)name;
    return NULL;
}

int compat_dladdr(const void *address, Dl_info *info)
{
    (void)address;
    (void)info;
    return 0;
}

char *compat_dlerror(void)
{
    return (char *)UNAVAILABLE_MESSAGE;
}

static atomic_int next_thread_id = 1;
static _Thread_local pid_t thread_id;

pid_t compat_gettid(void)
{
    if (thread_id == 0)
        thread_id = (pid_t)atomic_fetch_add(&next_thread_id, 1);
    return thread_id;
}

static long random_syscall(va_list arguments)
{
    void *buffer = va_arg(arguments, void *);
    size_t length = va_arg(arguments, size_t);
    if (compat_random_fill(buffer, length) != 0) {
        errno = EIO;
        return -1;
    }
    return (long)length;
}

long compat_syscall(long number, ...)
{
    va_list arguments;
    long result;
    if (number == SYS_gettid)
        return (long)compat_gettid();
    if (number != SYS_getrandom) {
        errno = ENOSYS;
        return -1;
    }
    va_start(arguments, number);
    result = random_syscall(arguments);
    va_end(arguments);
    return result;
}

/* debug.s2.asynclink: the renderer tries background program linkers unless the property says "0". They need a
 * second EGL context, which no console run has shown to be safe, so Switch keeps them off until the launcher
 * exports S2_ASYNC_LINK=1 ([debug] async_link = true). Every other property is unset. */
int __system_property_get(const char *name, char *value)
{
    if (!value)
        return 0;
    value[0] = '\0';
    if (strcmp(name, "debug.s2.asynclink"))
        return 0;
    const char *enabled = getenv("S2_ASYNC_LINK");
    if (enabled && !strcmp(enabled, "1"))
        return 0;
    strcpy(value, "0");
    return 1;
}

void ANativeWindow_acquire(ANativeWindow *window) { (void)window; }
void ANativeWindow_release(ANativeWindow *window) { (void)window; }
int32_t ANativeWindow_getWidth(ANativeWindow *window) { (void)window; return 0; }
int32_t ANativeWindow_getHeight(ANativeWindow *window) { (void)window; return 0; }

int compat_prctl(int option, ...)
{
    (void)option;
    return 0;
}
