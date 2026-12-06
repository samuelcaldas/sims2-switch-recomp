/* Host stand-in for the few libnx names switch/runtime/switch_thread_profile_libnx.c uses, so its pthread_create
 * wrapper and thread stub can run against real pthreads in switch/tests/thread_profile_glue_check.c. Not libnx. */
#ifndef SWITCH_TESTS_LIBNX_STUB_H
#define SWITCH_TESTS_LIBNX_STUB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint32_t u32;
typedef uint64_t u64;
typedef u32 Result;
typedef u32 Handle;
typedef u32 Mutex;

#define R_SUCCEEDED(result) ((result) == 0)
#define R_FAILED(result) ((result) != 0)
#define HOSVER_MAJOR(version) (((version) >> 16) & 0xFF)
#define HOSVER_MINOR(version) (((version) >> 8) & 0xFF)
#define HOSVER_MICRO(version) ((version) & 0xFF)

enum { InfoType_ThreadTickCount = 25, InfoType_ThreadTickCountDeprecated = 0xF0000002u };

enum { TickCountInfo_Core0 = 0, TickCountInfo_Core1 = 1, TickCountInfo_Core2 = 2, TickCountInfo_Core3 = 3 };
#define TickCountInfo_Total UINT64_MAX

Result svcGetInfo(u64 *out, u32 id0, Handle handle, u64 id1);
void mutexLock(Mutex *mutex);
void mutexUnlock(Mutex *mutex);
Handle threadGetCurHandle(void);
Handle envGetMainThreadHandle(void);
u32 hosversionGet(void);
u64 armGetSystemTick(void);
u64 armGetSystemTickFreq(void);

#endif
