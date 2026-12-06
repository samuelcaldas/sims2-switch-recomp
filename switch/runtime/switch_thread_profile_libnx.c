/* libnx side of the per-thread core and CPU log: the link-time wrapper of pthread_create, the thread table's lock,
 * svcGetInfo as the tick source and armGetSystemTick as the clock. The decisions are in switch/host/thread_profile.c
 * (host-tested); the contract is switch_thread_profile_libnx.h. Nothing here has run on a console: whether the
 * kernel counts thread ticks in the same unit as armGetSystemTick is INFERRED (docs/sot/switch-cpu-cores.md). */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "../host/thread_profile.h"
#include "switch_thread_profile_libnx.h"

int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument);

/* The first word of the image (libnx's crt0 takes its ASLR base from it too); the linker script's __start__ is 0. */
extern char _start[];

enum { APPLICATION_CORES = 3 };

/* The sub id of svcGetInfo's thread tick count is the core number, or TickCountInfo_Total (all cores). */
_Static_assert(TickCountInfo_Core0 == 0 && TickCountInfo_Core3 == (int)THREAD_PROFILE_CORES - 1, "sub ids 0 to 3 are cores 0 to 3");

struct start_context {
    void *(*routine)(void *);
    void *argument;
    int slot;
};

static struct thread_profile profile;
static struct thread_profile_report report;
static struct start_context contexts[THREAD_PROFILE_CAPACITY];
static Mutex table_lock;
static bool enabled;
static const char *hinted_name;
static Handle hinted_owner;
static u32 tick_info_type = InfoType_ThreadTickCount;

static uintptr_t image_base(void)
{
    return (uintptr_t)_start;
}

static uint64_t system_ticks(void *user)
{
    (void)user;
    return armGetSystemTick();
}

static uint64_t system_ticks_per_second(void *user)
{
    (void)user;
    return armGetSystemTickFreq();
}

/* Core 3 belongs to the system: if the kernel refuses it for an application thread, it had no ticks there. */
static Result read_core(u32 info_type, Handle handle, unsigned core, u64 *ticks)
{
    Result result = svcGetInfo(ticks, info_type, handle, core);
    if (R_SUCCEEDED(result))
        return 0;
    *ticks = 0;
    return core >= APPLICATION_CORES ? 0 : result;
}

/* The ticks of every core, then the thread's total (sub id TickCountInfo_Total). The total is what a platform that
 * cannot split the ticks by core still tells: if it is refused it stays 0, which the pure core takes as "no more
 * than the cores' sum". */
static Result read_cores(u32 info_type, Handle handle, struct thread_profile_ticks *ticks)
{
    Result result = 0;
    for (unsigned core = 0; core < THREAD_PROFILE_CORES && R_SUCCEEDED(result); ++core)
        result = read_core(info_type, handle, core, &ticks->core[core]);
    ticks->total = 0;
    if (R_SUCCEEDED(result) && R_FAILED(svcGetInfo(&ticks->total, info_type, handle, (u64)TickCountInfo_Total)))
        ticks->total = 0;
    return result;
}

/* Firmware 13.0.0+ knows InfoType_ThreadTickCount; 1.0.0 to 12.1.0 know the deprecated id. The first id that
 * works is kept. A failure on both returns the new id's result. */
static uint32_t read_thread_ticks(void *user, uint32_t handle, struct thread_profile_ticks *ticks)
{
    (void)user;
    Result result = read_cores(tick_info_type, handle, ticks);
    if (R_SUCCEEDED(result) || tick_info_type == (u32)InfoType_ThreadTickCountDeprecated)
        return result;
    Result fallback = read_cores((u32)InfoType_ThreadTickCountDeprecated, handle, ticks);
    if (R_SUCCEEDED(fallback))
        tick_info_type = (u32)InfoType_ThreadTickCountDeprecated;
    return R_SUCCEEDED(fallback) ? 0 : result;
}

/* Holding table_lock. The hint belongs to the thread that set it. */
static const char *take_name_hint(void)
{
    const char *name = hinted_name;
    if (name == NULL || hinted_owner != threadGetCurHandle())
        return NULL;
    hinted_name = NULL;
    return name;
}

/* Holding table_lock. */
static int reserve_locked(const char *name, void *(*routine)(void *))
{
    return thread_profile_reserve(&profile, name, (uintptr_t)routine, image_base());
}

static int reserve_for_new_thread(void *(*routine)(void *))
{
    mutexLock(&table_lock);
    int slot = reserve_locked(take_name_hint(), routine);
    mutexUnlock(&table_lock);
    return slot;
}

static int reserve_named(const char *name)
{
    mutexLock(&table_lock);
    int slot = reserve_locked(name, NULL);
    mutexUnlock(&table_lock);
    return slot;
}

static void release_slot(int slot)
{
    mutexLock(&table_lock);
    thread_profile_release(&profile, slot);
    mutexUnlock(&table_lock);
}

static void attach_current_thread(int slot)
{
    mutexLock(&table_lock);
    thread_profile_attach(&profile, slot, threadGetCurHandle());
    mutexUnlock(&table_lock);
}

/* Runs on the new thread: joins the table, runs the real routine, leaves the table. */
static void *run_registered(void *argument)
{
    const struct start_context *context = argument;
    int slot = context->slot;
    void *(*routine)(void *) = context->routine;
    void *routine_argument = context->argument;
    attach_current_thread(slot);
    void *result = routine(routine_argument);
    release_slot(slot);
    return result;
}

static void thread_ticks_facts(void *user, char *out, size_t capacity)
{
    char trampoline[THREAD_PROFILE_NAME_BYTES];
    u32 version = hosversionGet();
    (void)user;
    thread_profile_routine_name(trampoline, sizeof trampoline, (uintptr_t)run_registered, image_base());
    snprintf(out, capacity, "ticks via info id 0x%x, firmware %u.%u.%u, thread start stub at %s", tick_info_type,
             (unsigned)HOSVER_MAJOR(version), (unsigned)HOSVER_MINOR(version), (unsigned)HOSVER_MICRO(version), trampoline);
}

static const struct thread_profile_source SOURCE = {NULL, system_ticks, system_ticks_per_second, read_thread_ticks, thread_ticks_facts};

static int create_registered(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
    int slot = reserve_for_new_thread(routine);
    if (slot == THREAD_PROFILE_NO_SLOT)
        return __real_pthread_create(thread, attributes, routine, argument);
    contexts[slot] = (struct start_context){routine, argument, slot};
    int status = __real_pthread_create(thread, attributes, run_registered, &contexts[slot]);
    if (status != 0)
        release_slot(slot);
    return status;
}

int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
    if (!__atomic_load_n(&enabled, __ATOMIC_ACQUIRE))
        return __real_pthread_create(thread, attributes, routine, argument);
    return create_registered(thread, attributes, routine, argument);
}

void switch_thread_profile_start(void)
{
    const char *requested = getenv("S2_THREAD_PROFILE");
    if (requested == NULL || strcmp(requested, "1") != 0)
        return;
    mutexLock(&table_lock);
    thread_profile_init(&profile, &SOURCE);
    thread_profile_attach(&profile, thread_profile_reserve(&profile, "main", 0, 0), envGetMainThreadHandle());
    mutexUnlock(&table_lock);
    __atomic_store_n(&enabled, true, __ATOMIC_RELEASE);
}

int switch_thread_profile_register_self(const char *name)
{
    if (!__atomic_load_n(&enabled, __ATOMIC_ACQUIRE))
        return THREAD_PROFILE_NO_SLOT;
    int slot = reserve_named(name);
    attach_current_thread(slot);
    return slot;
}

void switch_thread_profile_release(int slot)
{
    if (__atomic_load_n(&enabled, __ATOMIC_ACQUIRE))
        release_slot(slot);
}

void switch_thread_profile_name_next(const char *name)
{
    if (!__atomic_load_n(&enabled, __ATOMIC_ACQUIRE))
        return;
    mutexLock(&table_lock);
    hinted_name = name;
    hinted_owner = threadGetCurHandle();
    mutexUnlock(&table_lock);
}

void switch_thread_profile_tick(void (*emit_line)(const char *line))
{
    if (emit_line == NULL || !__atomic_load_n(&enabled, __ATOMIC_ACQUIRE))
        return;
    mutexLock(&table_lock);
    unsigned count = thread_profile_sample(&profile, &report);
    mutexUnlock(&table_lock);
    for (unsigned index = 0; index < count; ++index)
        emit_line(report.lines[index]);
}
