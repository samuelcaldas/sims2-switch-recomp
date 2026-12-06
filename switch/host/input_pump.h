/* input_pump: runs the input tick on its own thread, never on the guest game thread.
 *
 * Purpose: the touch recogniser and the pad clicks ask the game what is under a point
 * (s2_touch_pick, s2_touch_ui_pick) and wait for the game thread to dispatch a marker message. On
 * Android the caller is the Java UI thread. Called from the game thread (d3d_present) it waited for
 * itself until the 500 ms timeout: the console log showed "[touch-query] zero ... ms=500 done=0" and
 * no touch or controller click ever reached the game.
 *
 * Usage: input_pump_start with a tick callback; the pump calls it every period_ms on its own thread
 * (live mode). With follow_presents the pump instead ticks exactly once per input_pump_present call
 * (scripted replay, whose frames are counted in presents). input_pump_present only counts and wakes:
 * it never runs, and never waits for, the tick, so the game thread stays free. input_pump_stop wakes
 * the thread and joins it; calling it again, or on a pump that never started, does nothing.
 * Failure: input_pump_start returns false (nothing started) for a NULL argument, a NULL tick, a zero
 * period or when the thread cannot be created. No libnx; plain pthreads.
 */
#ifndef SWITCH_HOST_INPUT_PUMP_H
#define SWITCH_HOST_INPUT_PUMP_H

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

struct input_pump_config {
    void (*tick)(void *user);
    void *user;
    unsigned period_ms;   /* live mode: time between ticks */
    bool follow_presents; /* one tick per input_pump_present instead of a timer */
};

struct input_pump {
    struct input_pump_config config;
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t wake;
    uint64_t presents, ticked;
    bool running, stop;
};

bool input_pump_start(struct input_pump *pump, const struct input_pump_config *config);
void input_pump_present(struct input_pump *pump);
void input_pump_stop(struct input_pump *pump);

#endif
