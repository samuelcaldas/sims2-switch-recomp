#define _GNU_SOURCE
#include "guest_mem.h"
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>

#define RESERVATION_LIMIT 8

typedef struct {
    uintptr_t base;
    size_t span;
} reservation;

static reservation table[RESERVATION_LIMIT];
static pthread_mutex_t table_lock = PTHREAD_MUTEX_INITIALIZER;

size_t guest_mem_page_size(void)
{
    return (size_t)sysconf(_SC_PAGESIZE);
}

static int is_page_multiple(uintptr_t value)
{
    return (value & (guest_mem_page_size() - 1)) == 0;
}

static int fail(int error)
{
    errno = error;
    return -1;
}

static int host_prot(guest_mem_prot prot)
{
    static const int mapping[] = {
        [GUEST_MEM_NONE] = PROT_NONE,
        [GUEST_MEM_R] = PROT_READ,
        [GUEST_MEM_RW] = PROT_READ | PROT_WRITE,
        [GUEST_MEM_RX] = PROT_READ | PROT_EXEC,
        [GUEST_MEM_RWX] = PROT_READ | PROT_WRITE | PROT_EXEC,
    };
    return mapping[prot];
}

static int prot_is_valid(guest_mem_prot prot)
{
    return prot >= GUEST_MEM_NONE && prot <= GUEST_MEM_RWX;
}

static int contains(const reservation *entry, uintptr_t begin, size_t size)
{
    if (!entry->span) return 0;
    if (begin < entry->base) return 0;
    return size <= entry->span && begin - entry->base <= entry->span - size;
}

static int inside_reservation(uintptr_t begin, size_t size)
{
    pthread_mutex_lock(&table_lock);
    int found = 0;
    for (int i = 0; i < RESERVATION_LIMIT; ++i)
        found |= contains(&table[i], begin, size);
    pthread_mutex_unlock(&table_lock);
    return found;
}

static int validate_range(void *addr, size_t size)
{
    uintptr_t begin = (uintptr_t)addr;
    if (!size || !is_page_multiple(begin) || !is_page_multiple(size)) return fail(EINVAL);
    if (!inside_reservation(begin, size)) return fail(EINVAL);
    return 0;
}

static int remember(void *base, size_t span)
{
    int stored = 0;
    pthread_mutex_lock(&table_lock);
    for (int i = 0; i < RESERVATION_LIMIT && !stored; ++i) {
        if (table[i].span) continue;
        table[i] = (reservation){ (uintptr_t)base, span };
        stored = 1;
    }
    pthread_mutex_unlock(&table_lock);
    return stored;
}

void *guest_mem_reserve(void *want, size_t span)
{
    if (!span || !is_page_multiple(span) || !is_page_multiple((uintptr_t)want)) return fail(EINVAL), NULL;
    void *got = mmap(want, span, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (got == MAP_FAILED) return NULL;
    if (want && got != want) {
        munmap(got, span);
        return fail(EADDRINUSE), NULL;
    }
    if (remember(got, span)) return got;
    munmap(got, span);
    return fail(ENOMEM), NULL;
}

int guest_mem_commit(void *addr, size_t size, guest_mem_prot prot)
{
    if (!prot_is_valid(prot)) return fail(EINVAL);
    if (validate_range(addr, size)) return -1;
    return mprotect(addr, size, host_prot(prot));
}

/* Remapping instead of MADV_DONTNEED guarantees zeroes even over private
 * file views, where DONTNEED would restore the file contents. */
int guest_mem_decommit(void *addr, size_t size)
{
    if (validate_range(addr, size)) return -1;
    void *result = mmap(addr, size, PROT_NONE,
        MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
    return result == MAP_FAILED ? -1 : 0;
}

int guest_mem_reset(void *addr, size_t size)
{
    if (validate_range(addr, size)) return -1;
    return madvise(addr, size, MADV_DONTNEED);
}

static int forget(uintptr_t base, size_t span)
{
    int removed = 0;
    pthread_mutex_lock(&table_lock);
    for (int i = 0; i < RESERVATION_LIMIT; ++i) {
        if (table[i].base != base || table[i].span != span) continue;
        table[i].span = 0;
        removed = 1;
    }
    pthread_mutex_unlock(&table_lock);
    return removed;
}

int guest_mem_release(void *addr, size_t size)
{
    if (!forget((uintptr_t)addr, size)) return fail(EINVAL);
    return munmap(addr, size);
}

int guest_mem_map_file(void *addr, size_t size, int fd, uint64_t offset, guest_mem_prot prot, int shared)
{
    if (!prot_is_valid(prot) || offset > INT64_MAX || !is_page_multiple((uintptr_t)offset)) return fail(EINVAL);
    if (validate_range(addr, size)) return -1;
    int flags = (shared ? MAP_SHARED : MAP_PRIVATE) | MAP_FIXED;
    void *result = mmap(addr, size, host_prot(prot), flags, fd, (off_t)offset);
    return result == MAP_FAILED ? -1 : 0;
}
