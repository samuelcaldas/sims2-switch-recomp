/* Switch bring-up trace (spike, not playable). See switch_trace.h. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "switch_trace.h"

#ifdef __SWITCH__
#include <switch.h>
typedef Mutex trace_mutex;
#define TRACE_MUTEX_INIT 0
static void lock(trace_mutex *mutex) { mutexLock(mutex); }
static void unlock(trace_mutex *mutex) { mutexUnlock(mutex); }
#else
#include <pthread.h>
typedef pthread_mutex_t trace_mutex;
#define TRACE_MUTEX_INIT PTHREAD_MUTEX_INITIALIZER
static void lock(trace_mutex *mutex) { pthread_mutex_lock(mutex); }
static void unlock(trace_mutex *mutex) { pthread_mutex_unlock(mutex); }
#endif

#define POINT_CAPACITY 48u
#define TRACE_LINE_CAPACITY 256u

static void default_emit(const char *line) { printf("%s\n", line); }

static trace_mutex trace_lock = TRACE_MUTEX_INIT;
static struct milestone_sink trace_sink = { default_emit };
static char point_now[POINT_CAPACITY], point_reported[POINT_CAPACITY];
static unsigned long count_now, count_reported;
static unsigned lines_used;

void switch_trace_bind(const struct milestone_sink *sink)
{
    lock(&trace_lock);
    trace_sink.emit_line = sink ? sink->emit_line : default_emit;
    unlock(&trace_lock);
}

static void emit_locked(const char *point, const char *format, va_list arguments)
{
    char detail[TRACE_LINE_CAPACITY], line[TRACE_LINE_CAPACITY + POINT_CAPACITY + 24];
    if (lines_used >= TRACE_LINE_BUDGET)
        return;
    lines_used++;
    vsnprintf(detail, sizeof detail, format, arguments);
    snprintf(line, sizeof line, "SIMS2_SWITCH_TRACE %s %s", point, detail);
    trace_sink.emit_line(line);
}

void switch_trace(const char *point, const char *format, ...)
{
    va_list arguments;
    if (point == NULL || format == NULL)
        return;
    lock(&trace_lock);
    snprintf(point_now, sizeof point_now, "%s", point);
    count_now++;
    va_start(arguments, format);
    emit_locked(point, format, arguments);
    va_end(arguments);
    unlock(&trace_lock);
}

static size_t progress_locked(char *buffer, size_t capacity)
{
    if (count_now == count_reported)
        return 0;
    int length = snprintf(buffer, capacity, "SIMS2_SWITCH_PROGRESS point=%s count=%lu", point_now, count_now);
    if (length < 0 || (size_t)length >= capacity)
        return 0;
    count_reported = count_now;
    memcpy(point_reported, point_now, sizeof point_reported);
    return (size_t)length;
}

size_t switch_trace_progress(char *buffer, size_t capacity)
{
    if (buffer == NULL || capacity == 0)
        return 0;
    lock(&trace_lock);
    size_t length = progress_locked(buffer, capacity);
    unlock(&trace_lock);
    return length;
}

void switch_trace_reset_for_test(void)
{
    lock(&trace_lock);
    point_now[0] = point_reported[0] = '\0';
    count_now = count_reported = 0;
    lines_used = 0;
    unlock(&trace_lock);
}
