/* Host test for switch/compat/compat_process.c (fake seams for random and core mask). */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat_seams.h"
#include <dlfcn.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/system_properties.h>
#include <android/native_window.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); failures++; } } while (0)

int compat_random_fill(void *buffer, size_t length)
{
    memset(buffer, 0xA5, length);
    return 0;
}

int compat_set_core_mask(uint64_t mask)
{
    (void)mask;
    return 0;
}

static void *report_id(void *slot)
{
    *(pid_t *)slot = gettid();
    return NULL;
}

static pid_t id_from_new_thread(void)
{
    pthread_t thread;
    pid_t id = 0;
    pthread_create(&thread, NULL, report_id, &id);
    pthread_join(thread, NULL);
    return id;
}

static void test_dl(void)
{
    Dl_info info;
    CHECK(dlopen("libx.so", RTLD_NOW) == NULL);
    CHECK(strcmp(dlerror(), "dlopen unavailable on Switch") == 0);
    CHECK(dlsym(RTLD_DEFAULT, "x") == NULL);
    CHECK(dladdr((void *)test_dl, &info) == 0);
}

static void test_gettid(void)
{
    pid_t first = id_from_new_thread();
    pid_t second = id_from_new_thread();
    pid_t main_first = gettid();
    CHECK(first != second);
    CHECK(first != main_first && second != main_first);
    CHECK(gettid() == main_first);
    CHECK(syscall(SYS_gettid) == (long)main_first);
}

static void test_syscall(void)
{
    unsigned char buffer[16] = {0};
    errno = 0;
    CHECK(syscall(SYS_getrandom, buffer, (size_t)16, 0u) == 16);
    CHECK(buffer[0] == 0xA5 && buffer[15] == 0xA5);
    errno = 0;
    CHECK(syscall(9999L) == -1 && errno == ENOSYS);
}

static void test_misc(void)
{
    char value[8] = "junk";
    CHECK(__system_property_get("ro.x", value) == 0 && value[0] == '\0');
    /* E4: background GL program linkers are off unless the launcher exported S2_ASYNC_LINK=1 */
    unsetenv("S2_ASYNC_LINK");
    CHECK(__system_property_get("debug.s2.asynclink", value) == 1 && !strcmp(value, "0"));
    setenv("S2_ASYNC_LINK", "0", 1);
    CHECK(__system_property_get("debug.s2.asynclink", value) == 1 && !strcmp(value, "0"));
    setenv("S2_ASYNC_LINK", "1", 1);
    CHECK(__system_property_get("debug.s2.asynclink", value) == 0 && value[0] == '\0');   /* unset: the renderer tries */
    unsetenv("S2_ASYNC_LINK");
    CHECK(prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, 0ul, 0ul, 0ul) == 0);
    ANativeWindow_acquire(NULL);
    ANativeWindow_release(NULL);
    CHECK(ANativeWindow_getWidth(NULL) == 0 && ANativeWindow_getHeight(NULL) == 0);
}

int main(void)
{
    test_dl();
    test_gettid();
    test_syscall();
    test_misc();
    if (failures)
        return 1;
    printf("compat_process checks passed\n");
    return 0;
}
