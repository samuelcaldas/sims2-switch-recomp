/* Pure core of the Switch IPC buffer guard; see switch_ipc_guard.h. No libnx here, so it runs in host tests. */
#include "switch_ipc_guard.h"

#include <stdio.h>
#include <string.h>

static uint64_t smaller(uint64_t first, uint64_t second)
{
    return first < second ? first : second;
}

static uintptr_t clamped_end(uintptr_t start, uint64_t length)
{
    uintptr_t room = UINTPTR_MAX - start;
    return length >= room ? UINTPTR_MAX : start + (uintptr_t)length;
}

int ipc_guard_overlaps(const struct ipc_guard_window *window, const void *address, uint64_t length)
{
    if (window == NULL || window->span == 0 || length == 0)
        return 0;
    uintptr_t start = (uintptr_t)address;
    uintptr_t window_end = clamped_end(window->base, window->span);
    return start < window_end && clamped_end(start, length) > window->base;
}

static int request_is_valid(const void *bounce, size_t bounce_bytes, int64_t offset, uint64_t length)
{
    if (bounce == NULL || bounce_bytes == 0 || offset < 0)
        return 0;
    return length <= (uint64_t)INT64_MAX - (uint64_t)offset;
}

/* One read step into the bounce, copied on to destination. *copied is 0 when the step failed. */
static uint32_t read_step(ipc_guard_read_fn read, void *context, void *bounce, int64_t offset,
                          uint64_t step, void *destination, uint64_t *copied)
{
    uint64_t produced = 0;
    *copied = 0;
    uint32_t result = read(context, offset, bounce, step, &produced);
    if (result != 0)
        return result;
    *copied = smaller(produced, step);
    memcpy(destination, bounce, (size_t)*copied);
    return 0;
}

uint32_t ipc_guard_read(ipc_guard_read_fn read, void *context, void *bounce, size_t bounce_bytes,
                        int64_t offset, void *destination, uint64_t length, uint64_t *transferred)
{
    *transferred = 0;
    if (!request_is_valid(bounce, bounce_bytes, offset, length))
        return IPC_GUARD_RESULT_BAD_ARGUMENT;
    uint64_t done = 0;
    uint64_t step = 0;
    uint64_t copied = 0;
    while (done < length) {
        step = smaller(length - done, bounce_bytes);
        uint32_t result = read_step(read, context, bounce, offset + (int64_t)done, step,
                                    (uint8_t *)destination + done, &copied);
        done += copied;
        *transferred = done;
        if (result != 0 || copied < step)
            return result;
    }
    return 0;
}

uint32_t ipc_guard_write(ipc_guard_write_fn write, void *context, void *bounce, size_t bounce_bytes,
                         int64_t offset, const void *source, uint64_t length)
{
    if (!request_is_valid(bounce, bounce_bytes, offset, length))
        return IPC_GUARD_RESULT_BAD_ARGUMENT;
    uint64_t done = 0;
    while (done < length) {
        uint64_t step = smaller(length - done, bounce_bytes);
        memcpy(bounce, (const uint8_t *)source + done, (size_t)step);
        uint32_t result = write(context, offset + (int64_t)done, bounce, step);
        if (result != 0)
            return result;
        done += step;
    }
    return 0;
}

void ipc_guard_note_bounced(struct ipc_guard_stats *stats, uint64_t bytes)
{
    __atomic_fetch_add(&stats->bounced_calls, 1, __ATOMIC_RELAXED);
    __atomic_fetch_add(&stats->bounced_bytes, bytes, __ATOMIC_RELAXED);
}

void ipc_guard_note_refused(struct ipc_guard_stats *stats, uint32_t command, uint64_t address, uint64_t size)
{
    uint64_t before = __atomic_fetch_add(&stats->refused_calls, 1, __ATOMIC_RELAXED);
    if (before != 0)
        return;
    __atomic_store_n(&stats->first_refused_command, command, __ATOMIC_RELAXED);
    __atomic_store_n(&stats->first_refused_address, address, __ATOMIC_RELAXED);
    __atomic_store_n(&stats->first_refused_size, size, __ATOMIC_RELAXED);
}

static unsigned long long counter(const uint64_t *value)
{
    return (unsigned long long)__atomic_load_n(value, __ATOMIC_RELAXED);
}

size_t ipc_guard_format(char *out, size_t capacity, const struct ipc_guard_stats *stats, uint64_t tick)
{
    if (out == NULL || capacity == 0)
        return 0;
    int written = snprintf(out, capacity,
                           "SIMS2_SWITCH_IPC_GUARD tick=%llu bounced=%llu bytes=%llu refused=%llu "
                           "first_cmd=0x%llx first_addr=0x%llx first_size=0x%llx",
                           (unsigned long long)tick, counter(&stats->bounced_calls), counter(&stats->bounced_bytes),
                           counter(&stats->refused_calls), counter(&stats->first_refused_command),
                           counter(&stats->first_refused_address), counter(&stats->first_refused_size));
    if (written < 0)
        return out[0] = '\0', 0;
    return (size_t)written < capacity ? (size_t)written : capacity - 1;
}
