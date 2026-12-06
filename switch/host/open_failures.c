/* open_failures: see open_failures.h. */
#include "open_failures.h"

#include <stdio.h>
#include <string.h>

#define FNV_OFFSET 2166136261u
#define FNV_PRIME 16777619u

void open_failures_init(struct open_failures *failures)
{
    memset(failures, 0, sizeof *failures);
}

static uint32_t hash_path(const char *path)
{
    uint32_t hash = FNV_OFFSET;
    for (; *path; ++path)
        hash = (hash ^ (uint8_t)*path) * FNV_PRIME;
    return hash ? hash : 1u;
}

static int holds(const struct open_failure_slot *slot, uint32_t hash, const char *path)
{
    return slot->count != 0 && slot->hash == hash && strncmp(slot->path, path, OPEN_FAILURES_PATH_BYTES - 1) == 0;
}

/* The slot that counts this path: its own, a free one, or the first one with a single failure to evict. */
static struct open_failure_slot *find_slot(struct open_failures *failures, uint32_t hash, const char *path)
{
    struct open_failure_slot *evictable = NULL;
    for (unsigned probe = 0; probe < OPEN_FAILURES_PROBES; ++probe) {
        struct open_failure_slot *slot = &failures->slots[(hash + probe) & (OPEN_FAILURES_SLOTS - 1)];
        if (holds(slot, hash, path))
            return slot;
        if (slot->count == 0)
            return evictable ? evictable : slot;
        if (!evictable && slot->count == 1)
            evictable = slot;
    }
    return evictable;
}

static void start_slot(struct open_failure_slot *slot, uint32_t hash, const char *path)
{
    slot->hash = hash;
    slot->count = 0;
    snprintf(slot->path, sizeof slot->path, "%s", path);
}

static int worth_a_line(uint32_t count)
{
    return count == OPEN_FAILURES_HOT || count == OPEN_FAILURES_REPEAT;
}

static size_t clipped(int written, size_t capacity)
{
    if (written < 0)
        return 0;
    return (size_t)written < capacity ? (size_t)written : capacity - 1;
}

static size_t write_report(const struct open_failure_slot *slot, uint32_t access, uint32_t disposition,
                           uint32_t win32_error, char *line, size_t capacity)
{
    return clipped(snprintf(line, capacity, "[files] hot open failure x%u: win32=%u access=%08x disposition=%u path=%s",
                            (unsigned)slot->count, (unsigned)win32_error, (unsigned)access, (unsigned)disposition,
                            slot->path),
                   capacity);
}

static size_t write_budget_notice(char *line, size_t capacity)
{
    return clipped(snprintf(line, capacity, "[files] hot open failure report budget spent"), capacity);
}

size_t open_failures_note(struct open_failures *failures, const char *path, uint32_t access, uint32_t disposition,
                          uint32_t win32_error, char *line, size_t capacity)
{
    struct open_failure_slot *slot;
    uint32_t hash;
    if (!failures || !path || !*path || !line || capacity == 0 || failures->lines >= OPEN_FAILURES_MAX_LINES)
        return 0;
    hash = hash_path(path);
    slot = find_slot(failures, hash, path);
    if (!slot)
        return 0;
    if (slot->count == 0 || !holds(slot, hash, path))
        start_slot(slot, hash, path);
    ++slot->count;
    if (!worth_a_line(slot->count))
        return 0;
    ++failures->lines;
    return failures->lines == OPEN_FAILURES_MAX_LINES ? write_budget_notice(line, capacity)
                                                      : write_report(slot, access, disposition, win32_error, line, capacity);
}
