#include "input_pump.h"

#include <errno.h>
#include <time.h>

#define INPUT_PUMP_STACK_BYTES (512u * 1024u)

static void deadline_after(unsigned period_ms, struct timespec *deadline)
{
    clock_gettime(CLOCK_REALTIME, deadline);
    deadline->tv_sec += period_ms / 1000;
    deadline->tv_nsec += (long)(period_ms % 1000) * 1000000L;
    if (deadline->tv_nsec >= 1000000000L) {
        ++deadline->tv_sec;
        deadline->tv_nsec -= 1000000000L;
    }
}

/* Holding the lock: waits until the next tick is due. False when the pump was stopped. */
static bool wait_for_next_tick(struct input_pump *pump)
{
    struct timespec deadline;
    if (!pump->config.follow_presents) {
        deadline_after(pump->config.period_ms, &deadline);
        while (!pump->stop && pthread_cond_timedwait(&pump->wake, &pump->lock, &deadline) != ETIMEDOUT)
            ;
        return !pump->stop;
    }
    while (!pump->stop && pump->ticked == pump->presents)
        pthread_cond_wait(&pump->wake, &pump->lock);
    if (pump->stop)
        return false;
    ++pump->ticked;
    return true;
}

static void *pump_main(void *argument)
{
    struct input_pump *pump = argument;
    pthread_mutex_lock(&pump->lock);
    while (wait_for_next_tick(pump)) {
        pthread_mutex_unlock(&pump->lock);
        pump->config.tick(pump->config.user);
        pthread_mutex_lock(&pump->lock);
    }
    pump->finished = true;
    pthread_cond_broadcast(&pump->wake);
    pthread_mutex_unlock(&pump->lock);
    return NULL;
}

/* The recogniser and the runtime's pick code run here, as they do on the Java UI thread. */
static int create_thread(struct input_pump *pump)
{
    pthread_attr_t attributes;
    int status;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, INPUT_PUMP_STACK_BYTES);
    status = pthread_create(&pump->thread, &attributes, pump_main, pump);
    pthread_attr_destroy(&attributes);
    return status;
}

static bool valid_configuration(const struct input_pump_config *config)
{
    return config && config->tick && config->period_ms > 0;
}

bool input_pump_start(struct input_pump *pump, const struct input_pump_config *config)
{
    if (!pump || !valid_configuration(config))
        return false;
    *pump = (struct input_pump){.config = *config};
    pthread_mutex_init(&pump->lock, NULL);
    pthread_cond_init(&pump->wake, NULL);
    if (create_thread(pump) != 0) {
        pthread_cond_destroy(&pump->wake);
        pthread_mutex_destroy(&pump->lock);
        return false;
    }
    pump->running = true;
    return true;
}

void input_pump_present(struct input_pump *pump)
{
    pthread_mutex_lock(&pump->lock);
    ++pump->presents;
    pthread_cond_signal(&pump->wake);
    pthread_mutex_unlock(&pump->lock);
}

static unsigned stop_wait_ms(const struct input_pump *pump)
{
    return pump->config.stop_wait_ms ? pump->config.stop_wait_ms : INPUT_PUMP_STOP_WAIT_MS;
}

/* Holding the lock: true when the thread left its loop before the deadline. */
static bool wait_until_finished(struct input_pump *pump, const struct timespec *deadline)
{
    while (!pump->finished && pthread_cond_timedwait(&pump->wake, &pump->lock, deadline) != ETIMEDOUT)
        ;
    return pump->finished;
}

bool input_pump_stop(struct input_pump *pump)
{
    struct timespec deadline;
    bool finished;
    if (!pump || !pump->running)
        return true;
    deadline_after(stop_wait_ms(pump), &deadline);
    pthread_mutex_lock(&pump->lock);
    pump->stop = true;
    pthread_cond_broadcast(&pump->wake);
    finished = wait_until_finished(pump, &deadline);
    pthread_mutex_unlock(&pump->lock);
    if (finished)
        pthread_join(pump->thread, NULL);
    else
        pthread_detach(pump->thread);
    pump->running = false;
    /* The lock and condition stay valid: the game thread may still call input_pump_present. */
    return finished;
}
