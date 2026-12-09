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
 * the thread and waits for it, so a tick in progress finishes before stop returns: libnx closes the HID
 * service while the process exits, and a tick still reading the pad then aborts (NotInitialized, console
 * crash report 0x1159). The wait is bounded (stop_wait_ms): a tick stuck beyond it, for instance on a pick
 * query the exiting game thread can no longer answer, is abandoned (thread detached) and stop returns
 * false, so a stuck tick can delay the exit but never hang it. Calling stop again, or on a pump that never
 * started, does nothing and returns true.
 * Failure: input_pump_start returns false (nothing started) for a NULL argument, a NULL tick, a zero
 * period or when the thread cannot be created. No libnx; plain pthreads.
 */
#ifndef SWITCH_HOST_INPUT_PUMP_H
#define SWITCH_HOST_INPUT_PUMP_H

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

enum { INPUT_PUMP_STOP_WAIT_MS = 2000 }; /* several 500 ms pick timeouts fit in one tick */

struct input_pump_config {
    void (*tick)(void *user);
    void *user;
    unsigned period_ms;   /* live mode: time between ticks */
    bool follow_presents; /* one tick per input_pump_present instead of a timer */
    unsigned stop_wait_ms; /* longest wait for a tick in progress at stop; 0 means INPUT_PUMP_STOP_WAIT_MS */
};

struct input_pump {
    struct input_pump_config config;
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t wake;
    uint64_t presents, ticked;
    bool running, stop, finished; /* finished: the thread left its loop (set under the lock) */
};

bool input_pump_start(struct input_pump *pump, const struct input_pump_config *config);
void input_pump_present(struct input_pump *pump);
bool input_pump_stop(struct input_pump *pump); /* true: no tick is running any more */

#endif
