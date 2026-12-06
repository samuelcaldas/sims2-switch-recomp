#include "platform_seams.h"
#include <errno.h>
#include <sys/mman.h>
#include <dlfcn.h>
#include <dirent.h>
#include <malloc.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>

void *void_android_window_acquire(uint32_t *serial)
{
    *serial = 1;
    return nwindowGetDefault();
}

void *void_android_window_current(uint32_t *serial, int wait)
{
    (void)wait;
    return void_android_window_acquire(serial);
}

/* Same 1280x720 default nwindow size the M3 runtime reports (switch/runtime/switch_platform.c); s2r_gles.c
 * falls back to it when EGL reports a 0x0 surface. */
void void_android_screen_size(int *w, int *h)
{
    *w = 1280;
    *h = 720;
}

void ANativeWindow_release(ANativeWindow *window)
{
    (void)window;
}

int ANativeWindow_getWidth(ANativeWindow *window)
{
    uint32_t width = 0, height = 0;
    nwindowGetDimensions(window, &width, &height);
    return (int)width;
}

int ANativeWindow_getHeight(ANativeWindow *window)
{
    uint32_t width = 0, height = 0;
    nwindowGetDimensions(window, &width, &height);
    return (int)height;
}

int __system_property_get(const char *name, char *value)
{
    if (!strcmp(name, "debug.s2.asynclink")) {
        strcpy(value, "0");
        return 1;
    }
    value[0] = '\0';
    return 0;
}

pid_t gettid(void)
{
    uint64_t id;
    return R_SUCCEEDED(svcGetThreadId(&id, CUR_THREAD_HANDLE)) ? (pid_t)id : -1;
}

/* The spike has no optional on-disk shader library or texture cache. */
void *mmap(void *address, size_t length, int protection, int flags, int fd, off_t offset)
{
    (void)address; (void)length; (void)protection; (void)flags; (void)fd; (void)offset;
    errno = ENOSYS;
    return MAP_FAILED;
}

int munmap(void *address, size_t length)
{
    (void)address; (void)length;
    errno = ENOSYS;
    return -1;
}

int madvise(void *address, size_t length, int advice)
{
    (void)address; (void)length; (void)advice;
    errno = ENOSYS;
    return -1;
}

void *dlopen(const char *path, int flags)
{
    (void)path; (void)flags;
    return NULL;
}

void *dlsym(void *library, const char *name)
{
    (void)library; (void)name;
    return NULL;
}

int pthread_setname_np(pthread_t thread, const char *name)
{
    (void)thread; (void)name;
    return ENOSYS;
}

int clock_nanosleep(clockid_t clock, int flags, const struct timespec *request,
                    struct timespec *remaining)
{
    struct timespec now;
    if (flags != TIMER_ABSTIME)
        return nanosleep(request, remaining) == 0 ? 0 : errno;
    if (clock_gettime(clock, &now) != 0)
        return errno;
    int64_t nanoseconds = ((int64_t)request->tv_sec - now.tv_sec) * 1000000000
                          + request->tv_nsec - now.tv_nsec;
    if (nanoseconds > 0)
        svcSleepThread(nanoseconds);
    return 0;
}

int dladdr(const void *address, Dl_info *info)
{
    (void)address; (void)info;
    return 0;
}

const char *dlerror(void)
{
    return "dynamic loading unavailable";
}

int pause(void)
{
    svcSleepThread(-1);
    errno = EINTR;
    return -1;
}

int posix_memalign(void **memory, size_t alignment, size_t size)
{
    if (alignment < sizeof(void *) || (alignment & (alignment - 1)))
        return EINVAL;
    void *aligned = memalign(alignment, size);
    if (!aligned)
        return ENOMEM;
    *memory = aligned;
    return 0;
}

long sysconf(int name)
{
    if (name == _SC_PAGESIZE)
        return 4096;
    errno = EINVAL;
    return -1;
}

/* Directory-relative cache operations are unavailable in this probe. */
int dirfd(DIR *directory)
{
    (void)directory;
    errno = ENOSYS;
    return -1;
}

int fstatat(int fd, const char *path, struct stat *status, int flags)
{
    (void)fd; (void)path; (void)status; (void)flags;
    errno = ENOSYS;
    return -1;
}

int unlinkat(int fd, const char *path, int flags)
{
    (void)fd; (void)path; (void)flags;
    errno = ENOSYS;
    return -1;
}

ssize_t pread(int fd, void *data, size_t size, off_t offset)
{
    (void)fd; (void)data; (void)size; (void)offset;
    errno = ENOSYS;
    return -1;
}
