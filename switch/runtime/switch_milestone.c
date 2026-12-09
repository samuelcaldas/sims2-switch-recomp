/* Milestone markers and the budgeted SIMS2_LOG sink. One mutex guards all state, so the STOP latch is
 * global across threads and a line is never interleaved with another. */
#include <stdio.h>
#include <string.h>
#include "switch_milestone.h"

#ifdef __SWITCH__
#include <switch.h>
#include "svc_port.h"
typedef Mutex milestone_mutex;
#define MILESTONE_MUTEX_INIT 0
static void lock(milestone_mutex *mutex) { mutexLock(mutex); }
static void unlock(milestone_mutex *mutex) { mutexUnlock(mutex); }
static void default_emit(const char *line)
{
    svcOutputDebugString(line, strlen(line));
    svc_port_emit_marker(line);
    printf("%s\n", line);
}
#else
#include <pthread.h>
typedef pthread_mutex_t milestone_mutex;
#define MILESTONE_MUTEX_INIT PTHREAD_MUTEX_INITIALIZER
static void lock(milestone_mutex *mutex) { pthread_mutex_lock(mutex); }
static void unlock(milestone_mutex *mutex) { pthread_mutex_unlock(mutex); }
static void default_emit(const char *line) { printf("%s\n", line); }
#endif

#define LOG_BUDGET_BEFORE_ENTRY 500u
#define LOG_BUDGET_AFTER_ENTRY 2000u
#define IMPORT_LIMIT 64u
#define KEY_CAPACITY 128u
#define LINE_CAPACITY 1024u
#define UNIMPLEMENTED_PREFIX "[void] unimplemented import "
#define MAPPED_PREFIX "[void] mapped "

static milestone_mutex state_lock = MILESTONE_MUTEX_INIT;
static struct milestone_sink sink = { default_emit };
static int stopped, entered, presented;
static uint64_t present_count;
static uint64_t present_fail_count;
static unsigned logged_before, logged_after, dropped, import_count;
static char imports[IMPORT_LIMIT][KEY_CAPACITY];

void switch_milestone_bind(const struct milestone_sink *bound)
{
    lock(&state_lock);
    sink.emit_line = bound ? bound->emit_line : default_emit;
    unlock(&state_lock);
}

size_t switch_milestone_format(char *buffer, size_t capacity, const char *tag,
                               const char *first, const char *second)
{
    int length = snprintf(buffer, capacity, "%s%s%s%s%s", tag, first ? " " : "", first ? first : "",
                          second && *second ? " " : "", second && *second ? second : "");
    return length < 0 || (size_t)length >= capacity ? 0 : (size_t)length;
}

static void emit_marker(const char *tag, const char *first, const char *second)
{
    char line[LINE_CAPACITY];
    if (switch_milestone_format(line, sizeof line, tag, first, second) == 0)
        return;
    sink.emit_line(line);
}

void switch_milestone_stage(const char *name)
{
    lock(&state_lock);
    emit_marker("SIMS2_SWITCH_HOST_STAGE", name, NULL);
    unlock(&state_lock);
}

void switch_milestone_entry(uint32_t va)
{
    char text[16];
    snprintf(text, sizeof text, "0x%08X", (unsigned)va);
    lock(&state_lock);
    entered = 1;
    emit_marker("SIMS2_SWITCH_GUEST_ENTRY", text, NULL);
    unlock(&state_lock);
}

static int import_seen(const char *key)
{
    for (unsigned index = 0; index < import_count; index++)
        if (strcmp(imports[index], key) == 0)
            return 1;
    return 0;
}

void switch_milestone_import(const char *key)
{
    if (key == NULL)
        return;
    lock(&state_lock);
    if (import_count < IMPORT_LIMIT && !import_seen(key)) {
        snprintf(imports[import_count++], KEY_CAPACITY, "%s", key);
        emit_marker("SIMS2_SWITCH_IMPORT", key, NULL);
    }
    unlock(&state_lock);
}

static int stop_locked(const char *reason, const char *detail)
{
    if (stopped)
        return 0;
    if (!entered && strcmp(reason, "first-file-open") == 0)
        return 0;
    stopped = 1;
    emit_marker("SIMS2_SWITCH_STOP", reason, detail);
    return 1;
}

int switch_milestone_stop(const char *reason, const char *detail)
{
    if (reason == NULL)
        return 0;
    lock(&state_lock);
    int first = stop_locked(reason, detail);
    unlock(&state_lock);
    return first;
}

void switch_milestone_exception(const char *detail)
{
    if (detail == NULL)
        return;
    lock(&state_lock);
    emit_marker("SIMS2_SWITCH_EXCEPTION", detail, NULL);
    unlock(&state_lock);
}

int switch_milestone_first_present(void)
{
    lock(&state_lock);
    int first = !presented;
    presented = 1;
    present_count++;
    if (first)
        emit_marker("SIMS2_SWITCH_FIRST_PRESENT", "frame=1", NULL);
    else if (present_count == 2 || present_count == 10 || present_count == 30 ||
             present_count == 60 || present_count == 120 || present_count % 300 == 0) {
        char detail[48];
        snprintf(detail, sizeof detail, "frame=%llu", (unsigned long long)present_count);
        emit_marker("SIMS2_SWITCH_PRESENT", detail, NULL);
    }
    unlock(&state_lock);
    return first;
}

void switch_milestone_present_fail(uint32_t frame)
{
    lock(&state_lock);
    present_fail_count++;
    if (present_fail_count <= 8 || present_fail_count % 300 == 0) {
        char detail[48];
        snprintf(detail, sizeof detail, "frame=%u", (unsigned)frame);
        emit_marker("SIMS2_SWITCH_PRESENT_FAIL", detail, NULL);
    }
    unlock(&state_lock);
}

size_t switch_fatal_detail(char *buffer, size_t capacity, uint32_t result, uintptr_t caller_offset)
{
    int length = snprintf(buffer, capacity, "rc=0x%08X module=%u description=%u caller=+0x%08lX",
                          (unsigned)result, (unsigned)(result & 0x1FFu), (unsigned)((result >> 9) & 0x1FFFu),
                          (unsigned long)caller_offset);
    return length < 0 || (size_t)length >= capacity ? 0 : (size_t)length;
}

int switch_milestone_stopped(void)
{
    lock(&state_lock);
    int result = stopped;
    unlock(&state_lock);
    return result;
}

unsigned switch_log_dropped(void)
{
    lock(&state_lock);
    unsigned result = dropped;
    unlock(&state_lock);
    return result;
}

static void match_unimplemented(const char *line)
{
    char key[KEY_CAPACITY];
    size_t prefix = strlen(UNIMPLEMENTED_PREFIX);
    if (strncmp(line, UNIMPLEMENTED_PREFIX, prefix) != 0)
        return;
    size_t length = strcspn(line + prefix, " ");
    snprintf(key, sizeof key, "%.*s", (int)length, line + prefix);
    stop_locked("unimplemented-import", key);
}

static void match_mapped(const char *line)
{
    char name[KEY_CAPACITY], base[16], size[16];
    if (strncmp(line, MAPPED_PREFIX, strlen(MAPPED_PREFIX)) != 0)
        return;
    if (sscanf(line + strlen(MAPPED_PREFIX), "%127s at %15s size %15s", name, base, size) != 3)
        return;
    char detail[64];
    snprintf(detail, sizeof detail, "%s %s", base, size);
    emit_marker("SIMS2_SWITCH_MODULE", name, detail);
}

static int within_budget(void)
{
    unsigned *used = entered ? &logged_after : &logged_before;
    if (*used < (entered ? LOG_BUDGET_AFTER_ENTRY : LOG_BUDGET_BEFORE_ENTRY)) {
        ++*used;
        return 1;
    }
    ++dropped;
    return 0;
}

void switch_log_line(const char *line)
{
    char text[LINE_CAPACITY];
    if (line == NULL)
        return;
    lock(&state_lock);
    match_unimplemented(line);
    match_mapped(line);
    if (within_budget() && snprintf(text, sizeof text, "SIMS2_LOG %s", line) > 0)
        sink.emit_line(text);
    unlock(&state_lock);
}

void switch_milestone_reset_for_test(void)
{
    lock(&state_lock);
    stopped = entered = presented = 0;
    present_count = 0;
    present_fail_count = 0;
    logged_before = logged_after = dropped = import_count = 0;
    unlock(&state_lock);
}
