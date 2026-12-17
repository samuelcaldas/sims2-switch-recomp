/* Switch guest_mem backend: page_pool bookkeeping driving a svc_port. */
#include "guest_mem_switch.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../android/host/guest_mem.h"
#include "backing_config.h"
#include "guest_base.h"
#include "page_bitmap.h"
#include "page_pool.h"

#define PAGE_SIZE_BYTES 4096u
#define PAGES_PER_CHUNK (SWITCH_CHUNK_BYTES / PAGE_SIZE_BYTES)

struct backend_state {
    const struct svc_port *port;
    page_pool *pool;        /* pages of the pool are whole chunks */
    page_bitmap *committed; /* one bit per guest page of the window */
    size_t backing_chunks;
    size_t handle_budget;
    struct backing_stats stats;
    uint8_t *reserved_base;
    size_t reserved_span;
};

static struct backend_state state;
static guest_mem_switch_observer observer;
static guest_mem_switch_file_reader file_reader = pread;

void guest_mem_switch_set_file_reader(guest_mem_switch_file_reader reader)
{
    file_reader = reader != NULL ? reader : pread;
}

void guest_mem_switch_set_observer(guest_mem_switch_observer bound)
{
    observer = bound;
}

static void observe(const char *point, long long first, long long second)
{
    if (observer != NULL)
        observer(point, first, second);
}

uintptr_t g_void_guest_base;

int guest_mem_switch_bind(const struct svc_port *port, size_t backing_pages)
{
    if (port == NULL || backing_pages == 0)
        return -EINVAL;
    if (state.port != NULL)
        return -EBUSY;
    size_t chunks = (backing_pages + PAGES_PER_CHUNK - 1) / PAGES_PER_CHUNK;
    page_pool *pool = page_pool_create(SWITCH_CHUNK_BYTES, chunks);
    if (pool == NULL)
        return -ENOMEM;
    int prepared = port->prepare_backing ? port->prepare_backing(chunks * PAGES_PER_CHUNK) : 0;
    if (prepared != 0) {
        page_pool_destroy(pool);
        return prepared;
    }
    state.port = port;
    state.pool = pool;
    state.backing_chunks = chunks;
    state.handle_budget = chunks < SWITCH_HANDLE_BUDGET ? chunks : SWITCH_HANDLE_BUDGET;
    return 0;
}

int guest_mem_switch_stats(struct backing_stats *out)
{
    if (out == NULL)
        return -EINVAL;
    *out = state.stats;
    return 0;
}

void guest_mem_switch_set_handle_budget(size_t chunks)
{
    state.handle_budget = chunks;
}

static int fail(int error_number)
{
    errno = error_number;
    return -1;
}

static void log_line(const char *line)
{
    if (state.port->log_line != NULL)
        state.port->log_line(line);
}

static int range_is_valid(const void *address, size_t size)
{
    uintptr_t offset = (uintptr_t)address - (uintptr_t)state.reserved_base;
    if (state.reserved_base == NULL || size == 0)
        return 0;
    if ((uintptr_t)address % PAGE_SIZE_BYTES != 0 || size % PAGE_SIZE_BYTES != 0)
        return 0;
    if ((uintptr_t)address < (uintptr_t)state.reserved_base)
        return 0;
    return offset <= state.reserved_span && size <= state.reserved_span - offset;
}

static uint64_t chunk_number(const void *address)
{
    return (uint64_t)((uintptr_t)address / SWITCH_CHUNK_BYTES);
}

static void *chunk_address(uint64_t chunk)
{
    return (void *)(uintptr_t)(chunk * SWITCH_CHUNK_BYTES);
}

static size_t window_page(const void *address)
{
    return ((uintptr_t)address - (uintptr_t)state.reserved_base) / PAGE_SIZE_BYTES;
}

static size_t chunk_first_page(uint64_t chunk)
{
    return window_page(chunk_address(chunk));
}

static uint64_t last_chunk(const void *address, size_t size)
{
    return chunk_number((const uint8_t *)address + size - 1);
}

static int reserve_arguments_valid(void *want, size_t span)
{
    if (state.port == NULL || span == 0 || span % PAGE_SIZE_BYTES != 0)
        return 0;
    return (uintptr_t)want % SWITCH_CHUNK_BYTES == 0;
}

static int accept_reservation(void *base, size_t span)
{
    if ((uintptr_t)base % SWITCH_CHUNK_BYTES != 0)
        return fail(EINVAL);
    state.committed = page_bitmap_create(span / PAGE_SIZE_BYTES);
    if (state.committed == NULL)
        return fail(ENOMEM);
    state.reserved_base = base;
    state.reserved_span = span;
    g_void_guest_base = (uintptr_t)base;
    return 0;
}

void *guest_mem_reserve(void *want, size_t span)
{
    void *base = NULL;
    if (!reserve_arguments_valid(want, span))
        return errno = EINVAL, NULL;
    if (state.reserved_base != NULL)
        return errno = ENOMEM, NULL;
    int result = state.port->reserve_va(want, span, &base);
    if (result != 0)
        return errno = -result, NULL;
    if (accept_reservation(base, span) == 0)
        return base;
    int saved_errno = errno;
    state.port->release_va(base, span);
    return errno = saved_errno, NULL;
}

static int chunk_is_mapped(uint64_t chunk)
{
    return page_pool_is_mapped(state.pool, chunk);
}

static size_t committed_pages_in_chunk(uint64_t chunk)
{
    return page_bitmap_count(state.committed, chunk_first_page(chunk), PAGES_PER_CHUNK);
}

int guest_mem_switch_range_is_backed(const void *address, size_t size)
{
    if (state.pool == NULL || !range_is_valid(address, size))
        return 0;
    for (uint64_t chunk = chunk_number(address); chunk <= last_chunk(address, size); chunk++)
        if (!chunk_is_mapped(chunk))
            return 0;
    return 1;
}

static int append_chunk(char *out, size_t capacity, size_t length, uint64_t window_chunk, size_t committed_pages)
{
    return snprintf(out + length, capacity - length, "%sc%llu=%zuK", length != 0 ? " " : "",
                    (unsigned long long)window_chunk, committed_pages * (PAGE_SIZE_BYTES / 1024u));
}

size_t guest_mem_switch_describe(char *out, size_t capacity)
{
    if (out == NULL || capacity == 0)
        return 0;
    out[0] = '\0';
    if (state.reserved_base == NULL)
        return 0;
    size_t length = 0;
    uint64_t first = chunk_number(state.reserved_base);
    for (uint64_t chunk = first; chunk < first + state.reserved_span / SWITCH_CHUNK_BYTES; chunk++) {
        if (!chunk_is_mapped(chunk))
            continue;
        int written = append_chunk(out, capacity, length, chunk - first, committed_pages_in_chunk(chunk));
        if (written < 0 || (size_t)written >= capacity - length)
            break;
        length += (size_t)written;
    }
    out[length] = '\0';
    return length;
}

/* One line with the mapped chunks, logged next to every capacity failure so a crash report shows where the backing went. */
static void log_chunk_map(void)
{
    char line[160];
    int prefix = snprintf(line, sizeof line, "SIMS2_SWITCH_CHUNKS ");
    guest_mem_switch_describe(line + prefix, sizeof line - (size_t)prefix);
    log_line(line);
}

static int map_chunk(uint64_t chunk)
{
    if (page_pool_map(state.pool, chunk, 1) != 0)
        return fail(ENOMEM);
    int result = state.port->map_pages(chunk_address(chunk), SWITCH_CHUNK_BYTES);
    if (result != 0) {
        page_pool_unmap(state.pool, chunk, 1);
        int error = result < 0 ? -result : EIO;
        char line[160];
        snprintf(line, sizeof line,
                 "SVC_FAIL map_pages errno=%d chunk=0x%llX live=%zu budget=%zu free=%zu",
                 error, (unsigned long long)(uintptr_t)chunk_address(chunk), state.stats.live_chunks,
                 state.handle_budget, page_pool_free_count(state.pool));
        log_line(line);
        log_chunk_map();
        return fail(error);
    }
    state.stats.live_chunks++;
    if (state.stats.live_chunks > state.stats.peak_chunks)
        state.stats.peak_chunks = state.stats.live_chunks;
    return 0;
}

/* Retain bookkeeping on failure so the live mapping can be retried. */
static int unmap_chunk(uint64_t chunk)
{
    int result = state.port->unmap_pages(chunk_address(chunk), SWITCH_CHUNK_BYTES);
    if (result != 0 && result != -ENOENT)
        return result;
    page_pool_unmap(state.pool, chunk, 1);
    state.stats.live_chunks--;
    return 0;
}

static size_t unmapped_chunks_in(const void *address, size_t size)
{
    size_t count = 0;
    for (uint64_t chunk = chunk_number(address); chunk <= last_chunk(address, size); chunk++)
        count += (size_t)!chunk_is_mapped(chunk);
    return count;
}

int guest_mem_switch_range_fits_budget(const void *address, size_t size)
{
    if (state.pool == NULL || !range_is_valid(address, size))
        return 0;
    return state.stats.live_chunks + unmapped_chunks_in(address, size) <= state.handle_budget;
}

/* A chunk mapped by this call has no committed page yet; chunks mapped earlier always have one. */
static void undo_new_chunks(uint64_t first, uint64_t end)
{
    for (uint64_t chunk = first; chunk < end; chunk++)
        if (chunk_is_mapped(chunk) && committed_pages_in_chunk(chunk) == 0) {
            int result = unmap_chunk(chunk);
            if (result != 0)
                log_line("SVC_FAIL rollback unmap failed; mapping retained for retry");
        }
}

static void log_capacity_failure(const char *reason, size_t need, uint64_t first_chunk)
{
    char line[160];
    snprintf(line, sizeof line,
             "SVC_FAIL %s live=%zu need=%zu budget=%zu free=%zu chunk=0x%llX",
             reason, state.stats.live_chunks, need, state.handle_budget,
             page_pool_free_count(state.pool), (unsigned long long)(uintptr_t)chunk_address(first_chunk));
    log_line(line);
    log_chunk_map();
}

static int budget_allows(size_t new_chunks, uint64_t first_chunk)
{
    if (state.stats.live_chunks + new_chunks <= state.handle_budget)
        return 1;
    log_capacity_failure("handle budget", new_chunks, first_chunk);
    return 0;
}

static int map_missing_chunks(const void *address, size_t size)
{
    uint64_t first_chunk = chunk_number(address);
    size_t missing = unmapped_chunks_in(address, size);
    if (!budget_allows(missing, first_chunk))
        return fail(ENOMEM);
    if (missing > page_pool_free_count(state.pool)) {
        log_capacity_failure("backing pool exhausted", missing, first_chunk);
        return fail(ENOMEM);
    }
    for (uint64_t chunk = first_chunk; chunk <= last_chunk(address, size); chunk++) {
        if (chunk_is_mapped(chunk) || map_chunk(chunk) == 0)
            continue;
        int saved_errno = errno;
        undo_new_chunks(chunk_number(address), chunk);
        return fail(saved_errno);
    }
    return 0;
}

/* Zero-fills pages that were not committed and marks them; committed pages keep their contents. */
static void commit_new_pages(uint8_t *address, size_t pages)
{
    size_t first = window_page(address);
    for (size_t index = 0; index < pages; index++) {
        if (page_bitmap_test(state.committed, first + index))
            continue;
        memset(address + index * PAGE_SIZE_BYTES, 0, PAGE_SIZE_BYTES);
        page_bitmap_set(state.committed, first + index, 1);
    }
}

static int commit_pages(void *address, size_t size)
{
    if (map_missing_chunks(address, size) != 0)
        return -1;
    commit_new_pages(address, size / PAGE_SIZE_BYTES);
    return 0;
}

int guest_mem_commit(void *addr, size_t size, guest_mem_prot prot)
{
    if (prot == GUEST_MEM_RX || prot == GUEST_MEM_RWX)
        return fail(ENOTSUP);
    if (!range_is_valid(addr, size))
        return fail(EINVAL);
    return commit_pages(addr, size);
}

int guest_mem_decommit(void *addr, size_t size)
{
    if (!range_is_valid(addr, size))
        return fail(EINVAL);
    page_bitmap_clear(state.committed, window_page(addr), size / PAGE_SIZE_BYTES);
    for (uint64_t chunk = chunk_number(addr); chunk <= last_chunk(addr, size); chunk++) {
        if (!chunk_is_mapped(chunk) || committed_pages_in_chunk(chunk) != 0)
            continue;
        int result = unmap_chunk(chunk);
        if (result != 0)
            return fail(-result);
    }
    return 0;
}

/* Chunks entirely inside [addr, addr + size) are unmapped and remapped; partial chunks are zero-filled in place. */
static int return_whole_chunks(uint8_t *addr, size_t size)
{
    uintptr_t first = ((uintptr_t)addr + SWITCH_CHUNK_BYTES - 1) & ~(uintptr_t)(SWITCH_CHUNK_BYTES - 1);
    uintptr_t end = ((uintptr_t)addr + size) & ~(uintptr_t)(SWITCH_CHUNK_BYTES - 1);
    if (first >= end)
        return 0;
    return guest_mem_decommit((void *)first, end - first);
}

int guest_mem_reset(void *addr, size_t size)
{
    if (!range_is_valid(addr, size))
        return fail(EINVAL);
    if (return_whole_chunks(addr, size) != 0)
        return -1;
    if (commit_pages(addr, size) != 0) {
        int saved_errno = errno;
        guest_mem_decommit(addr, size);
        return fail(saved_errno);
    }
    memset(addr, 0, size);
    return 0;
}

static void forget_reservation(void)
{
    page_bitmap_destroy(state.committed);
    state.committed = NULL;
    state.reserved_base = NULL;
    state.reserved_span = 0;
    g_void_guest_base = 0;
}

int guest_mem_release(void *addr, size_t size)
{
    if (state.reserved_base == NULL || addr != state.reserved_base || size != state.reserved_span)
        return fail(EINVAL);
    if (page_pool_free_count(state.pool) != state.backing_chunks)
        return fail(EBUSY);
    int result = state.port->release_va(addr, size);
    if (result != 0)
        return fail(-result);
    forget_reservation();
    return 0;
}

/* One bounded read into the host bounce buffer, retried on EINTR. Returns the byte count or -1 with errno. */
static ssize_t read_bounce(uint8_t *bounce, size_t length, int fd, uint64_t offset)
{
    for (;;) {
        ssize_t count = file_reader(fd, bounce, length, (off_t)offset);
        observe("pread", (long long)count, count < 0 ? errno : (long long)length);
        if (count >= 0 || errno != EINTR)
            return count;
    }
}

/* Copies up to size bytes at offset through bounce; the remainder past end-of-file is zeroed. */
static int copy_through(uint8_t *bounce, uint8_t *destination, size_t size, int fd, uint64_t offset)
{
    size_t done = 0;
    while (done < size) {
        size_t step = size - done < GUEST_MEM_SWITCH_BOUNCE_BYTES ? size - done : GUEST_MEM_SWITCH_BOUNCE_BYTES;
        ssize_t count = read_bounce(bounce, step, fd, offset + done);
        if (count < 0)
            return -1;
        if (count == 0)
            break;
        memcpy(destination + done, bounce, (size_t)count);
        done += (size_t)count;
    }
    memset(destination + done, 0, size - done);
    return 0;
}

/* Reads into guest pages via a heap bounce buffer (fs IPC cannot target the window). 0 or -1 with errno. */
static int read_file_into(uint8_t *destination, size_t size, int fd, uint64_t offset)
{
    uint8_t *bounce = malloc(GUEST_MEM_SWITCH_BOUNCE_BYTES);
    if (bounce == NULL)
        return fail(ENOMEM);
    int result = copy_through(bounce, destination, size, fd, offset);
    int saved_errno = errno;
    free(bounce);
    errno = saved_errno;
    return result;
}

/* Private views are copies: Horizon pages stay read-write, so prot only has to be accepted. */
int guest_mem_map_file(void *addr, size_t size, int fd, uint64_t offset, guest_mem_prot prot, int shared)
{
    if (shared != 0)
        return fail(EINVAL);
    if (prot == GUEST_MEM_RX || prot == GUEST_MEM_RWX)
        return fail(ENOTSUP);
    int committed = guest_mem_commit(addr, size, GUEST_MEM_RW);
    observe("map-file-commit", committed, committed != 0 ? errno : (long long)state.stats.live_chunks);
    if (committed != 0)
        return -1;
    if (read_file_into(addr, size, fd, offset) == 0)
        return 0;
    int saved_errno = errno;
    guest_mem_decommit(addr, size);
    return fail(saved_errno);
}

size_t guest_mem_page_size(void)
{
    return PAGE_SIZE_BYTES;
}
