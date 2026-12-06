/* Host run of switch/runtime/switch_thread_profile_libnx.c against real pthreads: the pthread_create wrapper,
 * the thread stub (slot taken on start, given back on exit), the 65th thread, the name hint and the tick source's
 * fallback and failure paths. libnx is replaced by switch/tests/libnx_stub/switch.h (fake ticks, fake clock).
 * It proves the glue's logic, not that Horizon accepts the info ids: that stays UNVERIFIED until a console run.
 * Usage: thread_profile_glue_check off|new|old|none|total (one scenario per process: the glue keeps static state). */
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdlib.h>
#include <string.h>

#include "check_support.h"
#include "switch.h"
#include "switch_thread_profile_libnx.h"
#include "thread_profile.h"

#define HANDLES 128
#define FAKE_FAILURE 0xF001u

char test_image_start[64];   /* the glue's _start is renamed to this by the build */

static u64 fake_ticks[HANDLES][4];
static u64 fake_extra[HANDLES];   /* ticks only the total counts */
static bool cores_read_zero;       /* like the emulator: per-core sub ids answer 0 */
static u64 fake_now = 1000000;
static bool new_id_works = true, deprecated_id_works = true;
static Handle main_handle;
static Handle next_handle = 1;
static __thread Handle my_handle;
static char emitted[16][256];
static unsigned emitted_count;

Result svcGetInfo(u64 *out, u32 id0, Handle handle, u64 id1)
{
    bool allowed = (id0 == InfoType_ThreadTickCount && new_id_works) || (id0 == InfoType_ThreadTickCountDeprecated && deprecated_id_works);
    if (!allowed)
        return FAKE_FAILURE;
    if (handle >= HANDLES || (id1 > 3 && id1 != TickCountInfo_Total))
        return 0xE401u;
    *out = id1 == TickCountInfo_Total ? fake_extra[handle] : cores_read_zero ? 0 : fake_ticks[handle][id1];
    for (unsigned core = 0; id1 == TickCountInfo_Total && core < 4; ++core)
        *out += fake_ticks[handle][core];
    return 0;
}

void mutexLock(Mutex *mutex)
{
    while (__atomic_exchange_n(mutex, 1, __ATOMIC_ACQUIRE))
        sched_yield();
}

void mutexUnlock(Mutex *mutex) { __atomic_store_n(mutex, 0, __ATOMIC_RELEASE); }
Handle threadGetCurHandle(void) { return my_handle ? my_handle : (my_handle = __atomic_fetch_add(&next_handle, 1, __ATOMIC_RELAXED)); }
Handle envGetMainThreadHandle(void) { return main_handle; }
u32 hosversionGet(void) { return (18u << 16) | (1u << 8); }
u64 armGetSystemTick(void) { return fake_now; }
u64 armGetSystemTickFreq(void) { return 1000; }

static void emit(const char *line)
{
    if (emitted_count < 16)
        snprintf(emitted[emitted_count], sizeof emitted[0], "%s", line);
    ++emitted_count;
}

static unsigned tick_window(void)
{
    emitted_count = 0;
    fake_now += 2000;
    switch_thread_profile_tick(emit);
    return emitted_count;
}

static bool any_line_contains(const char *needle)
{
    for (unsigned index = 0; index < emitted_count && index < 16; ++index)
        if (strstr(emitted[index], needle) != NULL)
            return true;
    return false;
}

struct worker {
    sem_t started, release;
    Handle handle;
};

static void *blocked_worker(void *argument)
{
    struct worker *worker = argument;
    worker->handle = threadGetCurHandle();
    sem_post(&worker->started);
    sem_wait(&worker->release);
    return argument;
}

static pthread_t start_worker(struct worker *worker)
{
    pthread_t thread;
    sem_init(&worker->started, 0, 0);
    sem_init(&worker->release, 0, 0);
    CHECK(pthread_create(&thread, NULL, blocked_worker, worker) == 0);
    sem_wait(&worker->started);
    return thread;
}

static void stop_worker(struct worker *worker, pthread_t thread)
{
    void *result = NULL;
    sem_post(&worker->release);
    CHECK(pthread_join(thread, &result) == 0);
    CHECK(result == worker);   /* the real routine's return value passes through the stub */
}

static void spend_everywhere(u64 ticks)
{
    for (Handle handle = 1; handle < HANDLES; ++handle)
        fake_ticks[handle][0] += ticks;
}

static void profile_off(void)
{
    struct worker worker;
    CHECK_EQ(switch_thread_profile_register_self("x"), -1);
    switch_thread_profile_name_next("never");
    pthread_t thread = start_worker(&worker);
    stop_worker(&worker, thread);
    CHECK_EQ(tick_window(), 0);
}

static void profile_on(void)
{
    struct worker worker, spare[THREAD_PROFILE_CAPACITY];
    pthread_t thread, spare_thread[THREAD_PROFILE_CAPACITY];
    main_handle = threadGetCurHandle();
    switch_thread_profile_start();
    switch_thread_profile_name_next("hinted");
    thread = start_worker(&worker);
    CHECK_EQ(tick_window(), 1);   /* the header */
    CHECK(any_line_contains("2 threads"));
    CHECK(any_line_contains(new_id_works ? "ticks via info id 0x19" : "ticks via info id 0xf0000002"));
    CHECK(any_line_contains("firmware 18.1.0") && any_line_contains("main") && any_line_contains("hinted"));
    fake_ticks[main_handle][0] += 1000;
    fake_ticks[worker.handle][1] += 400;
    CHECK_EQ(tick_window(), 1);
    CHECK(any_line_contains("main: core0 50% | hinted: core1 20%"));
    stop_worker(&worker, thread);
    spend_everywhere(1000);
    CHECK_EQ(tick_window(), 1);
    CHECK(any_line_contains("main: core0 50%") && !any_line_contains("hinted"));
    for (unsigned index = 0; index < THREAD_PROFILE_CAPACITY - 1; ++index)
        spare_thread[index] = start_worker(&spare[index]);   /* main + 63 = 64: the table is full */
    pthread_t refused = start_worker(&spare[THREAD_PROFILE_CAPACITY - 1]);   /* the 65th still runs */
    spend_everywhere(100);
    CHECK(tick_window() > 0 && any_line_contains("untracked 1") && any_line_contains("#"));
    for (unsigned index = 0; index < THREAD_PROFILE_CAPACITY - 1; ++index)
        stop_worker(&spare[index], spare_thread[index]);
    stop_worker(&spare[THREAD_PROFILE_CAPACITY - 1], refused);
    spend_everywhere(1000);
    CHECK_EQ(tick_window(), 1);
    CHECK(any_line_contains("main: core0 50%") && !any_line_contains("hinted"));
}

static void profile_total_only(void)
{
    struct worker worker;
    main_handle = threadGetCurHandle();
    cores_read_zero = true;
    switch_thread_profile_start();
    pthread_t thread = start_worker(&worker);
    CHECK_EQ(tick_window(), 1);
    fake_extra[main_handle] += 1000;   /* the cores answer 0 but the total moves: "other" */
    fake_ticks[worker.handle][2] += 400;
    CHECK_EQ(tick_window(), 1);
    CHECK(any_line_contains("main: other 50%") && !any_line_contains("core"));
    stop_worker(&worker, thread);
}

static void profile_unavailable(void)
{
    struct worker worker;
    main_handle = threadGetCurHandle();
    switch_thread_profile_start();
    pthread_t thread = start_worker(&worker);
    CHECK_EQ(tick_window(), 1);
    CHECK(strcmp(emitted[0], "[thread-profile] unavailable (rc=0xf001)") == 0);
    CHECK_EQ(tick_window(), 0);
    stop_worker(&worker, thread);   /* the wrapper keeps working */
    CHECK_EQ(tick_window(), 0);
}

int main(int argc, char **argv)
{
    const char *scenario = argc > 1 ? argv[1] : "";
    new_id_works = strcmp(scenario, "old") != 0 && strcmp(scenario, "none") != 0;
    deprecated_id_works = strcmp(scenario, "none") != 0;
    if (strcmp(scenario, "off") != 0)
        setenv("S2_THREAD_PROFILE", "1", 1);
    if (strcmp(scenario, "off") == 0)
        profile_off();
    else if (strcmp(scenario, "none") == 0)
        profile_unavailable();
    else if (strcmp(scenario, "total") == 0)
        profile_total_only();
    else
        profile_on();
    return check_finish("thread_profile_glue");
}
