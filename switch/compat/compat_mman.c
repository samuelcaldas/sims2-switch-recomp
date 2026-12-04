/* Switch compat: mmap family on page-aligned heap blocks with a fixed-capacity mapping table.
 * See switch/compat/include/sys/mman.h for the contract. Not thread-safe by itself: guarded by one mutex. */
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>

#undef mmap
#undef munmap
#undef mprotect
#undef madvise
#undef mincore

#define PAGE_BYTES 4096u
#define MAPPING_CAPACITY 1024

typedef struct {
    void *base;
    size_t length;
    int anonymous;
} Mapping;

static Mapping mappings[MAPPING_CAPACITY];
static pthread_mutex_t table_lock = PTHREAD_MUTEX_INITIALIZER;

static size_t round_to_page(size_t length)
{
    return (length + PAGE_BYTES - 1) & ~(size_t)(PAGE_BYTES - 1);
}

static Mapping *find_mapping(void *base)
{
    for (int index = 0; index < MAPPING_CAPACITY; index++)
        if (mappings[index].base == base && base)
            return &mappings[index];
    return NULL;
}

static Mapping *find_containing(void *address)
{
    for (int index = 0; index < MAPPING_CAPACITY; index++)
        if (mappings[index].base && (char *)address >= (char *)mappings[index].base &&
            (char *)address < (char *)mappings[index].base + mappings[index].length)
            return &mappings[index];
    return NULL;
}

static int validate_request(size_t length, int flags, int protection, off_t offset)
{
    if (length == 0 || length > SIZE_MAX - PAGE_BYTES || (offset & (PAGE_BYTES - 1)) != 0)
        return EINVAL;
    if (flags & MAP_FIXED)
        return EINVAL;
    if (!(flags & (MAP_PRIVATE | MAP_SHARED)))
        return EINVAL;
    if ((flags & MAP_SHARED) && (protection & PROT_WRITE))
        return ENOTSUP;
    return 0;
}

static int fill_from_file(void *block, size_t length, int descriptor, off_t offset)
{
    size_t done = 0;
    while (done < length) {
        ssize_t got = pread(descriptor, (char *)block + done, length - done, offset + (off_t)done);
        if (got < 0)
            return -1;
        if (got == 0)
            return 0;
        done += (size_t)got;
    }
    return 0;
}

static void *new_block(size_t length, int flags, int descriptor, off_t offset)
{
    void *block = aligned_alloc(PAGE_BYTES, round_to_page(length));
    if (!block) {
        errno = ENOMEM;
        return NULL;
    }
    memset(block, 0, round_to_page(length));
    if ((flags & MAP_ANONYMOUS) || fill_from_file(block, length, descriptor, offset) == 0)
        return block;
    free(block);
    return NULL;
}

static Mapping *free_slot(void)
{
    for (int index = 0; index < MAPPING_CAPACITY; index++)
        if (!mappings[index].base)
            return &mappings[index];
    return NULL;
}

static void *map_locked(size_t length, int flags, int descriptor, off_t offset)
{
    Mapping *slot = free_slot();
    if (!slot) {
        errno = ENOMEM;
        return MAP_FAILED;
    }
    void *block = new_block(length, flags, descriptor, offset);
    if (!block)
        return MAP_FAILED;
    slot->base = block;
    slot->length = length;
    slot->anonymous = (flags & MAP_ANONYMOUS) != 0;
    return block;
}

void *compat_mmap(void *address, size_t length, int protection, int flags, int descriptor, off_t offset)
{
    (void)address;
    int refusal = validate_request(length, flags, protection, offset);
    if (refusal) {
        errno = refusal;
        return MAP_FAILED;
    }
    pthread_mutex_lock(&table_lock);
    void *result = map_locked(length, flags, descriptor, offset);
    pthread_mutex_unlock(&table_lock);
    return result;
}

int compat_munmap(void *address, size_t length)
{
    (void)length;
    pthread_mutex_lock(&table_lock);
    Mapping *mapping = find_mapping(address);
    if (mapping) {
        free(mapping->base);
        mapping->base = NULL;
        mapping->length = 0;
    }
    pthread_mutex_unlock(&table_lock);
    if (mapping)
        return 0;
    errno = EINVAL;
    return -1;
}

int compat_mprotect(void *address, size_t length, int protection)
{
    (void)address;
    (void)length;
    (void)protection;
    return 0;
}

/* Zero-fills the range only inside anonymous mappings; file copies keep their bytes (the kernel would re-read them). */
int compat_madvise(void *address, size_t length, int advice)
{
    pthread_mutex_lock(&table_lock);
    Mapping *mapping = find_containing(address);
    int zero_it = advice == MADV_DONTNEED && mapping && mapping->anonymous;
    if (zero_it)
        memset(address, 0, length);
    pthread_mutex_unlock(&table_lock);
    return 0;
}

int compat_mincore(void *address, size_t length, unsigned char *residency)
{
    (void)address;
    size_t pages = round_to_page(length) / PAGE_BYTES;
    memset(residency, 1, pages);
    return 0;
}
