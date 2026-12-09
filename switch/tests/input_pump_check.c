/* Host check for switch/host/input_pump: the input tick must never run on the guest game thread.
 * Why it matters: the touch recogniser asks the game what is under a finger and waits for the game
 * thread to answer. Run from the game thread (d3d_present) it waited for itself until its 500 ms
 * timeout (console log: "[touch-query] zero ... ms=500 done=0"), so no touch or pad click worked. */
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>

#include "check_support.h"
#include "input_pump.h"

struct recorder {
    pthread_t first_tick_thread;
    atomic_int ticks;
    atomic_bool first_tick_done;
    sem_t release; /* a tick that blocks until released, to prove the caller does not wait */
    bool block_first;
    unsigned first_tick_ms; /* a first tick that takes this long, to prove stop waits for a tick in progress */
};

static void record_tick(void *user)
{
    struct recorder *recorder = user;
    if (atomic_fetch_add(&recorder->ticks, 1) == 0) {
        recorder->first_tick_thread = pthread_self();
        if (recorder->block_first)
            sem_wait(&recorder->release);
        if (recorder->first_tick_ms)
            usleep(recorder->first_tick_ms * 1000u);
        atomic_store(&recorder->first_tick_done, true);
    }
}

static long long elapsed_ms(const struct timespec *from)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long long)(now.tv_sec - from->tv_sec) * 1000 + (now.tv_nsec - from->tv_nsec) / 1000000;
}

static bool wait_for_ticks(struct recorder *recorder, int wanted, int timeout_ms)
{
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    while (atomic_load(&recorder->ticks) < wanted && elapsed_ms(&start) < timeout_ms)
        usleep(1000);
    return atomic_load(&recorder->ticks) >= wanted;
}

static void tick_runs_off_the_calling_thread(void)
{
    struct recorder recorder = {0};
    struct input_pump pump;
    struct input_pump_config config = {record_tick, &recorder, 2, false, 0};
    sem_init(&recorder.release, 0, 0);
    CHECK(input_pump_start(&pump, &config));
    CHECK(wait_for_ticks(&recorder, 1, 1000));
    CHECK(!pthread_equal(recorder.first_tick_thread, pthread_self()));
    input_pump_stop(&pump);
    sem_destroy(&recorder.release);
}

static void present_never_waits_for_a_blocked_tick(void)
{
    struct recorder recorder = {.block_first = true};
    struct input_pump pump;
    struct input_pump_config config = {record_tick, &recorder, 2, false, 0};
    struct timespec start;
    sem_init(&recorder.release, 0, 0);
    CHECK(input_pump_start(&pump, &config));
    CHECK(wait_for_ticks(&recorder, 1, 1000));
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (int index = 0; index < 100; ++index)
        input_pump_present(&pump);
    CHECK(elapsed_ms(&start) < 100);
    sem_post(&recorder.release);
    input_pump_stop(&pump);
    sem_destroy(&recorder.release);
}

static void live_mode_ticks_without_presents(void)
{
    struct recorder recorder = {0};
    struct input_pump pump;
    struct input_pump_config config = {record_tick, &recorder, 2, false, 0};
    sem_init(&recorder.release, 0, 0);
    CHECK(input_pump_start(&pump, &config));
    CHECK(wait_for_ticks(&recorder, 5, 1000));
    input_pump_stop(&pump);
    sem_destroy(&recorder.release);
}

static void replay_mode_ticks_once_per_present(void)
{
    struct recorder recorder = {0};
    struct input_pump pump;
    struct input_pump_config config = {record_tick, &recorder, 2, true, 0};
    sem_init(&recorder.release, 0, 0);
    CHECK(input_pump_start(&pump, &config));
    usleep(30000);
    CHECK_EQ(atomic_load(&recorder.ticks), 0);
    for (int index = 0; index < 7; ++index)
        input_pump_present(&pump);
    CHECK(wait_for_ticks(&recorder, 7, 1000));
    usleep(30000);
    CHECK_EQ(atomic_load(&recorder.ticks), 7);
    input_pump_stop(&pump);
    sem_destroy(&recorder.release);
}

static void stop_joins_and_ticks_end(void)
{
    struct recorder recorder = {0};
    struct input_pump pump;
    struct input_pump_config config = {record_tick, &recorder, 2, false, 0};
    int before;
    sem_init(&recorder.release, 0, 0);
    CHECK(input_pump_start(&pump, &config));
    CHECK(wait_for_ticks(&recorder, 2, 1000));
    input_pump_stop(&pump);
    before = atomic_load(&recorder.ticks);
    usleep(30000);
    CHECK_EQ(atomic_load(&recorder.ticks), before);
    input_pump_stop(&pump); /* a second stop is harmless */
    sem_destroy(&recorder.release);
}

static void start_rejects_bad_configuration(void)
{
    struct input_pump pump;
    struct input_pump_config no_tick = {NULL, NULL, 2, false, 0};
    struct input_pump_config no_period = {record_tick, NULL, 0, false, 0};
    CHECK(!input_pump_start(NULL, &no_tick));
    CHECK(!input_pump_start(&pump, NULL));
    CHECK(!input_pump_start(&pump, &no_tick));
    CHECK(!input_pump_start(&pump, &no_period));
}


/* Why: libnx closes the HID service (hidExit) while the process exits. A tick still reading the pad
 * then aborts with NotInitialized (console crash report 0x1159, 2026-12-09, "Sair" in the game UI).
 * input_pump_stop is the barrier that makes the tick finish first, so it must wait for one in progress. */
static void stop_waits_for_a_tick_in_progress(void)
{
    struct recorder recorder = {.first_tick_ms = 80};
    struct input_pump pump;
    struct input_pump_config config = {record_tick, &recorder, 2, false, 0};
    sem_init(&recorder.release, 0, 0);
    CHECK(input_pump_start(&pump, &config));
    CHECK(wait_for_ticks(&recorder, 1, 1000));
    CHECK(!atomic_load(&recorder.first_tick_done));
    CHECK(input_pump_stop(&pump));
    CHECK(atomic_load(&recorder.first_tick_done));
    sem_destroy(&recorder.release);
}

static void stop_reports_a_pump_that_is_not_running(void)
{
    struct input_pump never_started = {0};
    struct recorder recorder = {0};
    struct input_pump pump;
    struct input_pump_config config = {record_tick, &recorder, 2, false, 0};
    sem_init(&recorder.release, 0, 0);
    CHECK(input_pump_stop(NULL));
    CHECK(input_pump_stop(&never_started));
    CHECK(input_pump_start(&pump, &config));
    CHECK(input_pump_stop(&pump));
    CHECK(input_pump_stop(&pump)); /* already stopped: nothing left to wait for */
    sem_destroy(&recorder.release);
}

/* A tick stuck beyond the bound (for instance a pick query the exiting game thread can no longer answer)
 * must not hang the exit: stop gives up, says so, and the thread ends by itself once released. */
static void stop_gives_up_on_a_tick_that_never_returns(void)
{
    static struct recorder recorder = {.block_first = true};
    static struct input_pump pump; /* the abandoned thread still touches it after this function returns */
    struct input_pump_config config = {record_tick, &recorder, 2, false, 50};
    struct timespec start;
    int ticks_when_released;
    sem_init(&recorder.release, 0, 0);
    CHECK(input_pump_start(&pump, &config));
    CHECK(wait_for_ticks(&recorder, 1, 1000));
    clock_gettime(CLOCK_MONOTONIC, &start);
    CHECK(!input_pump_stop(&pump));
    CHECK(elapsed_ms(&start) >= 40);
    CHECK(elapsed_ms(&start) < 1000);
    sem_post(&recorder.release);
    for (int waited = 0; waited < 1000 && !atomic_load(&recorder.first_tick_done); ++waited)
        usleep(1000);
    CHECK(atomic_load(&recorder.first_tick_done));
    ticks_when_released = atomic_load(&recorder.ticks);
    usleep(30000);
    CHECK_EQ(atomic_load(&recorder.ticks), ticks_when_released); /* stop was requested: no tick starts again */
}

int main(void)
{
    tick_runs_off_the_calling_thread();
    present_never_waits_for_a_blocked_tick();
    live_mode_ticks_without_presents();
    replay_mode_ticks_once_per_present();
    stop_joins_and_ticks_end();
    stop_waits_for_a_tick_in_progress();
    stop_reports_a_pump_that_is_not_running();
    stop_gives_up_on_a_tick_that_never_returns();
    start_rejects_bad_configuration();
    return check_finish("input_pump");
}
