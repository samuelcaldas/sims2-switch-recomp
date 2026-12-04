/* Switch guest_mem backend: page_pool bookkeeping driving a svc_port. */
#include "guest_mem_switch.h"

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "../../android/host/guest_mem.h"
#include "guest_base.h"
#include "page_pool.h"

#define PAGE_SIZE_BYTES 4096u

struct backend_state {
    const struct svc_port *port;
    page_pool *pool;
    size_t backing_pages;
    uint8_t *reserved_base;
    size_t reserved_span;
};

static struct backend_state state;

uintptr_t g_void_guest_base;

int guest_mem_switch_bind(const struct svc_port *port, size_t backing_pages)
{
    if (port == NULL || backing_pages == 0)
        return -EINVAL;
    if (state.port != NULL)
        return -EBUSY;
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, backing_pages);
    if (pool == NULL)
        return -ENOMEM;
    int prepared = port->prepare_backing ? port->prepare_backing(backing_pages) : 0;
    if (prepared != 0) {
        page_pool_destroy(pool);
        return prepared;
    }
    state.port = port;
    state.pool = pool;
    state.backing_pages = backing_pages;
    return 0;
}

static int fail(int error_number)
{
    errno = error_number;
    return -1;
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

static uint64_t page_number(const void *address)
{
    return (uint64_t)((uintptr_t)address / PAGE_SIZE_BYTES);
}

static void *page_at(void *address, size_t index)
{
    return (uint8_t *)address + index * PAGE_SIZE_BYTES;
}

void *guest_mem_reserve(void *want, size_t span)
{
    void *base = NULL;
    if (state.port == NULL || span == 0 || span % PAGE_SIZE_BYTES != 0)
        return errno = EINVAL, NULL;
    if (state.reserved_base != NULL)
        return errno = ENOMEM, NULL;
    int result = state.port->reserve_va(want, span, &base);
    if (result != 0)
        return errno = -result, NULL;
    state.reserved_base = base;
    state.reserved_span = span;
    g_void_guest_base = (uintptr_t)base;
    return base;
}

static void roll_back_pages(void *address, size_t mapped_pages, size_t total_pages)
{
    for (size_t index = 0; index < mapped_pages; index++)
        state.port->unmap_pages(page_at(address, index), PAGE_SIZE_BYTES);
    page_pool_unmap(state.pool, page_number(address), total_pages);
}

static int map_and_zero(void *address, size_t pages)
{
    for (size_t index = 0; index < pages; index++) {
        if (state.port->map_pages(page_at(address, index), PAGE_SIZE_BYTES) != 0) {
            roll_back_pages(address, index, pages);
            return fail(ENOMEM);
        }
        memset(page_at(address, index), 0, PAGE_SIZE_BYTES);
    }
    return 0;
}

/* Pages from address on that are not yet mapped, up to limit. */
static size_t unmapped_run_length(const void *address, size_t limit)
{
    size_t length = 0;
    while (length < limit && !page_pool_is_mapped(state.pool, page_number(address) + length))
        length++;
    return length;
}

static size_t mapped_run_length(const void *address, size_t limit)
{
    size_t length = 0;
    while (length < limit && page_pool_is_mapped(state.pool, page_number(address) + length))
        length++;
    return length;
}

static void undo_run(void *address, size_t pages)
{
    int saved_errno = errno;
    roll_back_pages(address, pages, pages);
    errno = saved_errno;
}

static int commit_new_run(void *address, size_t pages)
{
    int booked = page_pool_map(state.pool, page_number(address), pages);
    if (booked != 0)
        return fail(-booked);
    return map_and_zero(address, pages);
}

/* Maps only pages not yet committed; a later failure undoes just the runs this call mapped. */
static int commit_pages(void *address, size_t pages)
{
    size_t skipped = mapped_run_length(address, pages);
    if (skipped == pages)
        return 0;
    void *start = page_at(address, skipped);
    size_t run = unmapped_run_length(start, pages - skipped);
    if (commit_new_run(start, run) != 0)
        return -1;
    if (commit_pages(page_at(start, run), pages - skipped - run) == 0)
        return 0;
    undo_run(start, run);
    return -1;
}

int guest_mem_commit(void *addr, size_t size, guest_mem_prot prot)
{
    if (prot == GUEST_MEM_RX || prot == GUEST_MEM_RWX)
        return fail(ENOTSUP);
    if (!range_is_valid(addr, size))
        return fail(EINVAL);
    return commit_pages(addr, size / PAGE_SIZE_BYTES);
}

static int unmap_one_page(void *address)
{
    int booked = page_pool_unmap(state.pool, page_number(address), 1);
    if (booked == -ENOENT)
        return 0;
    if (booked != 0)
        return booked;
    int result = state.port->unmap_pages(address, PAGE_SIZE_BYTES);
    return result == -ENOENT ? 0 : result;
}

int guest_mem_decommit(void *addr, size_t size)
{
    if (!range_is_valid(addr, size))
        return fail(EINVAL);
    for (size_t index = 0; index < size / PAGE_SIZE_BYTES; index++) {
        int result = unmap_one_page(page_at(addr, index));
        if (result != 0)
            return fail(-result);
    }
    return 0;
}

int guest_mem_reset(void *addr, size_t size)
{
    if (!range_is_valid(addr, size))
        return fail(EINVAL);
    if (guest_mem_decommit(addr, size) != 0)
        return -1;
    return guest_mem_commit(addr, size, GUEST_MEM_RW);
}

int guest_mem_release(void *addr, size_t size)
{
    if (state.reserved_base == NULL || addr != state.reserved_base || size != state.reserved_span)
        return fail(EINVAL);
    if (page_pool_free_count(state.pool) != state.backing_pages)
        return fail(EBUSY);
    int result = state.port->release_va(addr, size);
    if (result != 0)
        return fail(-result);
    state.reserved_base = NULL;
    state.reserved_span = 0;
    g_void_guest_base = 0;
    return 0;
}

/* Reads up to size bytes at offset; the remainder past end-of-file is zeroed. Returns 0 or -1 with errno. */
static int read_file_into(uint8_t *destination, size_t size, int fd, uint64_t offset)
{
    size_t done = 0;
    while (done < size) {
        ssize_t count = pread(fd, destination + done, size - done, (off_t)(offset + done));
        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0)
            return -1;
        if (count == 0)
            break;
        done += (size_t)count;
    }
    memset(destination + done, 0, size - done);
    return 0;
}

/* Private views are copies: Horizon pages stay read-write, so prot only has to be accepted. */
int guest_mem_map_file(void *addr, size_t size, int fd, uint64_t offset, guest_mem_prot prot, int shared)
{
    if (shared != 0)
        return fail(EINVAL);
    if (prot == GUEST_MEM_RX || prot == GUEST_MEM_RWX)
        return fail(ENOTSUP);
    if (guest_mem_commit(addr, size, GUEST_MEM_RW) != 0)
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
