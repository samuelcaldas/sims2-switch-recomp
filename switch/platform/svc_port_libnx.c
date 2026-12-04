/* libnx adapter for struct svc_port. The only file that includes libnx headers. */
#include "svc_port_libnx.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "window_placement.h"

enum { LOG_LINE_CAPACITY = 96 };

static VirtmemReservation *window_reservation;
static void (*log_sink)(const char *);

static void debug_string_log(const char *line)
{
    svcOutputDebugString(line, strlen(line));
}

void svc_port_libnx_set_log(void (*log_line)(const char *))
{
    log_sink = log_line;
}

static void log_message(const char *line)
{
    void (*sink)(const char *) = log_sink ? log_sink : debug_string_log;

    sink(line);
}

static int fail_with_log(const char *operation, Result result)
{
    char line[LOG_LINE_CAPACITY];

    snprintf(line, sizeof line, "SVC_FAIL %s result=0x%x", operation, (unsigned)R_VALUE(result));
    log_message(line);
    return -EIO;
}

static int check_result(const char *operation, Result result)
{
    if (R_FAILED(result))
        return fail_with_log(operation, result);
    return 0;
}

enum {
    PAGE_BYTES = 4096,
    WINDOW_GUARD_BYTES = 0x10000,
    PLACEMENT_ATTEMPTS = 16,
    SVC_CREATE_CODE_MEMORY = 0x4B,
    SVC_CONTROL_CODE_MEMORY = 0x4C,
    REGION_COUNT = 3
};

/* One committed page: its destination in the window and the kernel code-memory handle. */
struct backing_slot {
    uint64_t destination;
    Handle handle;
    int in_use;
};

static struct {
    uint8_t *block;
    struct backing_slot *slots;
    size_t capacity;
} backing;

static int prepare_backing(size_t pages)
{
    if (pages == 0)
        return -EINVAL;
    if (backing.block != NULL)
        return -EBUSY;
    if (!envIsSyscallHinted(SVC_CREATE_CODE_MEMORY) || !envIsSyscallHinted(SVC_CONTROL_CODE_MEMORY)) {
        log_message("SVC_FAIL svcCreateCodeMemory not hinted by the loader");
        return -ENOSYS;
    }
    backing.block = aligned_alloc(PAGE_BYTES, pages * PAGE_BYTES);
    backing.slots = calloc(pages, sizeof *backing.slots);
    if (backing.block == NULL || backing.slots == NULL) {
        free(backing.block);
        free(backing.slots);
        backing.block = NULL;
        backing.slots = NULL;
        return -ENOMEM;
    }
    backing.capacity = pages;
    return 0;
}

static uint64_t info_value(InfoType type)
{
    u64 value = 0;
    svcGetInfo(&value, type, CUR_PROCESS_HANDLE, 0);
    return value;
}

static struct address_range info_range(InfoType base_type, InfoType size_type)
{
    struct address_range range = {info_value(base_type), info_value(size_type)};
    return range;
}

/* The alias, heap and stack regions are never part of the window (libnx owns them). */
static enum window_placement_result check_candidate(void *candidate, size_t span)
{
    struct address_range window = {(uintptr_t)candidate, span};
    struct address_range aslr = info_range(InfoType_AslrRegionAddress, InfoType_AslrRegionSize);
    struct address_range excluded[REGION_COUNT] = {
        info_range(InfoType_AliasRegionAddress, InfoType_AliasRegionSize),
        info_range(InfoType_HeapRegionAddress, InfoType_HeapRegionSize),
        info_range(InfoType_StackRegionAddress, InfoType_StackRegionSize),
    };
    return window_placement_check_excluding(window, aslr, excluded, REGION_COUNT);
}

/* Caller holds the virtmem lock. An explicit want is validated, never searched around. */
static void *find_legal_window(void *want, size_t span)
{
    for (int attempt = 0; attempt < PLACEMENT_ATTEMPTS; attempt++) {
        void *candidate = want ? want : virtmemFindAslr(span, WINDOW_GUARD_BYTES);
        if (candidate == NULL)
            return NULL;
        if (check_candidate(candidate, span) == WINDOW_PLACEMENT_OK)
            return candidate;
        if (want != NULL)
            return NULL;
    }
    return NULL;
}

static int pick_and_reserve(void *want, size_t span, void **out_base)
{
    virtmemLock();
    void *candidate = find_legal_window(want, span);
    if (candidate != NULL)
        window_reservation = virtmemAddReservation(candidate, span);
    virtmemUnlock();
    if (candidate == NULL) {
        log_message("SVC_FAIL no legal window found in the ASLR region");
        return -ENOMEM;
    }
    if (window_reservation == NULL)
        return fail_with_log("virtmemAddReservation", 0);
    *out_base = candidate;
    return 0;
}

static int reserve_va(void *want, size_t span, void **out_base)
{
    char line[LOG_LINE_CAPACITY];
    if (span == 0 || out_base == NULL)
        return -EINVAL;
    if (window_reservation != NULL)
        return -EBUSY;
    int result = pick_and_reserve(want, span, out_base);
    if (result != 0)
        return result;
    snprintf(line, sizeof line, "SIMS2_SWITCH_WINDOW_BASE 0x%llx span 0x%llx",
             (unsigned long long)(uintptr_t)*out_base, (unsigned long long)span);
    log_message(line);
    return 0;
}

static int release_va(void *base, size_t span)
{
    (void)base;
    (void)span;
    if (window_reservation == NULL)
        return -EINVAL;
    virtmemLock();
    virtmemRemoveReservation(window_reservation);
    virtmemUnlock();
    window_reservation = NULL;
    return 0;
}

static struct backing_slot *free_slot(void)
{
    for (size_t index = 0; index < backing.capacity; index++)
        if (!backing.slots[index].in_use)
            return &backing.slots[index];
    return NULL;
}

static struct backing_slot *slot_for(uint64_t destination)
{
    for (size_t index = 0; index < backing.capacity; index++)
        if (backing.slots[index].in_use && backing.slots[index].destination == destination)
            return &backing.slots[index];
    return NULL;
}

static int map_one_page(uint64_t destination)
{
    struct backing_slot *slot = free_slot();
    if (slot == NULL) {
        log_message("SVC_FAIL backing pool exhausted");
        return -ENOMEM;
    }
    void *source = backing.block + (size_t)(slot - backing.slots) * PAGE_BYTES;
    Handle handle = INVALID_HANDLE;
    int result = check_result("svcCreateCodeMemory", svcCreateCodeMemory(&handle, source, PAGE_BYTES));
    if (result != 0)
        return result;
    result = check_result("svcControlCodeMemory",
                          svcControlCodeMemory(handle, CodeMapOperation_MapOwner, (void *)destination, PAGE_BYTES, Perm_Rw));
    if (result != 0) {
        svcCloseHandle(handle);
        return result;
    }
    *slot = (struct backing_slot){destination, handle, 1};
    return 0;
}

static int unmap_one_page(uint64_t destination)
{
    struct backing_slot *slot = slot_for(destination);
    if (slot == NULL)
        return -ENOENT;
    int result = check_result("svcControlCodeMemory",
                              svcControlCodeMemory(slot->handle, CodeMapOperation_UnmapOwner, (void *)destination, PAGE_BYTES, 0));
    if (result != 0)
        return result;
    svcCloseHandle(slot->handle);
    slot->in_use = 0;
    return 0;
}

static int map_pages(void *address, size_t size)
{
    if (backing.block == NULL || size == 0 || size % PAGE_BYTES != 0)
        return -EINVAL;
    for (size_t index = 0; index < size / PAGE_BYTES; index++) {
        int result = map_one_page((uintptr_t)address + index * PAGE_BYTES);
        if (result == 0)
            continue;
        while (index-- > 0)
            unmap_one_page((uintptr_t)address + index * PAGE_BYTES);
        return result;
    }
    return 0;
}

static int unmap_pages(void *address, size_t size)
{
    if (backing.block == NULL || size == 0 || size % PAGE_BYTES != 0)
        return -EINVAL;
    for (size_t index = 0; index < size / PAGE_BYTES; index++) {
        int result = unmap_one_page((uintptr_t)address + index * PAGE_BYTES);
        if (result != 0)
            return result;
    }
    return 0;
}

static int set_rw(void *address, size_t size)
{
    return check_result("svcSetMemoryPermission",
                        svcSetMemoryPermission(address, size, Perm_Rw));
}

static const struct svc_port libnx_port = {
    reserve_va, release_va, map_pages, unmap_pages, set_rw, prepare_backing,
};

const struct svc_port *svc_port_libnx(void)
{
    return &libnx_port;
}
