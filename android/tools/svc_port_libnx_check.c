/* Host test for svc_port_libnx.c against the libnx stub. */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backing_config.h"
#include "svc_port_libnx.h"
#include <switch.h>

Result stub_create_result, stub_map_result, stub_unmap_result, stub_permission_result;
int stub_reservation_available = 1;
int stub_debug_string_calls;
bool stub_code_memory_hinted = true;
const u64 *stub_aslr_candidates;
int stub_open_handles, stub_map_owner_calls, stub_unmap_owner_calls;
void *stub_last_source;
void *stub_last_reservation_base;
u64 stub_last_find_size;
u64 stub_last_size;

#define CHUNK SWITCH_CHUNK_BYTES
_Static_assert(SWITCH_CHUNK_BYTES == (256u << 20), "256 MiB chunks (8-object pool)");
_Static_assert(SWITCH_CODEMEM_MAX_OBJECTS == 8u, "8 pool objects; Atmosphere SlabCountKCodeMemory=10 leaves 2 spare");
#define CHUNK_PAGES (CHUNK / 4096)
#define GIB 0x40000000ull
#define FOUR_GIB (4 * GIB)
/* Regions as measured in the emulator (EMULATOR-ONLY, ADR 0002). */
static const u64 INFO_VALUES[][2] = {
    {InfoType_AliasRegionAddress, 0x80000000ull}, {InfoType_AliasRegionSize, 0x180000000ull},
    {InfoType_HeapRegionAddress, 0x200000000ull}, {InfoType_HeapRegionSize, 0x180000000ull},
    {InfoType_AslrRegionAddress, 0x8000000ull}, {InfoType_AslrRegionSize, 0xff8000000ull},
    {InfoType_StackRegionAddress, 0x8000000ull}, {InfoType_StackRegionSize, 0x78000000ull},
};

static int reservation_token;
static char captured[256];
static int captured_count;
static Handle next_handle = 100;

void virtmemLock(void) {}
void virtmemUnlock(void) {}
VirtmemReservation *virtmemAddReservation(void *mem, size_t size)
{
    (void)size;
    stub_last_reservation_base = mem;
    return stub_reservation_available ? (VirtmemReservation *)&reservation_token : NULL;
}
void virtmemRemoveReservation(VirtmemReservation *reservation) { (void)reservation; }
void *virtmemFindAslr(size_t size, size_t guard_size)
{
    (void)guard_size;
    stub_last_find_size = size;
    if (stub_aslr_candidates == NULL || *stub_aslr_candidates == 0)
        return NULL;
    return (void *)(uintptr_t)*stub_aslr_candidates++;
}
bool envIsSyscallHinted(unsigned svc) { (void)svc; return stub_code_memory_hinted; }
Result svcGetInfo(u64 *out, InfoType type, Handle handle, u64 sub_type)
{
    (void)handle; (void)sub_type;
    *out = 0;
    for (size_t index = 0; index < sizeof INFO_VALUES / sizeof INFO_VALUES[0]; index++)
        if (INFO_VALUES[index][0] == (u64)type)
            *out = INFO_VALUES[index][1];
    return 0;
}
Result svcCreateCodeMemory(Handle *out, void *source, u64 size)
{
    stub_last_source = source;
    stub_last_size = size;
    if (stub_create_result != 0)
        return stub_create_result;
    *out = next_handle++;
    stub_open_handles++;
    return 0;
}
Result svcControlCodeMemory(Handle handle, CodeMapOperation operation, void *destination, u64 size, u64 permission)
{
    (void)handle; (void)destination; (void)size; (void)permission;
    if (operation == CodeMapOperation_MapOwner) {
        stub_map_owner_calls++;
        return stub_map_result;
    }
    stub_unmap_owner_calls++;
    return stub_unmap_result;
}
Result svcCloseHandle(Handle handle) { (void)handle; stub_open_handles--; return 0; }
Result svcSetMemoryPermission(void *address, u64 size, u32 permission)
{
    (void)address; (void)size; (void)permission;
    return stub_permission_result;
}
Result svcOutputDebugString(const char *text, u64 size) { (void)text; (void)size; stub_debug_string_calls++; return 0; }

/* Interposes the libc call so a test can make the Nth chunk block fail; everything else is the real thing. */
static size_t aligned_alloc_calls, aligned_alloc_failing_call;
static size_t largest_aligned_alloc;

void *aligned_alloc(size_t alignment, size_t size)
{
    void *block = NULL;
    aligned_alloc_calls++;
    largest_aligned_alloc = size > largest_aligned_alloc ? size : largest_aligned_alloc;
    if (aligned_alloc_calls == aligned_alloc_failing_call)
        return NULL;
    return posix_memalign(&block, alignment, size) == 0 ? block : NULL;
}

static void capture_line(const char *line)
{
    captured_count++;
    snprintf(captured, sizeof captured, "%s", line);
}

static void prepare(size_t pages)
{
    const struct svc_port *port = svc_port_libnx();
    assert(port->prepare_backing != NULL);
    assert(port->prepare_backing(pages) == 0);
}

static void test_prepare_requires_hinted_syscalls(void)
{
    const struct svc_port *port = svc_port_libnx();
    stub_code_memory_hinted = false;
    captured_count = 0;
    assert(port->prepare_backing(CHUNK_PAGES) == -ENOSYS);
    assert(captured_count == 1 && strstr(captured, "svcCreateCodeMemory not hinted"));
    stub_code_memory_hinted = true;
    assert(port->prepare_backing(0) == -EINVAL);
}

/* Runs before the first successful prepare: a failure halfway through leaves the port unprepared and retryable. */
static void test_partial_backing_allocation_is_released(void)
{
    const struct svc_port *port = svc_port_libnx();
    aligned_alloc_calls = 0;
    aligned_alloc_failing_call = 3;
    assert(port->prepare_backing(4 * CHUNK_PAGES) == -ENOMEM);
    assert(aligned_alloc_calls == 3);
    assert(port->map_pages((void *)CHUNK, CHUNK) == -EINVAL);
    aligned_alloc_failing_call = 0;
    aligned_alloc_calls = 0;
    largest_aligned_alloc = 0;
    prepare(2 * CHUNK_PAGES);
    assert(aligned_alloc_calls == 2 && largest_aligned_alloc == CHUNK);
}

static void test_create_failure_logs_size_and_chunk_index(void)
{
    const struct svc_port *port = svc_port_libnx();
    assert(port->map_pages((void *)(1 * CHUNK), CHUNK) == 0);
    stub_create_result = 0xce01;
    captured_count = 0;
    assert(port->map_pages((void *)(2 * CHUNK), 0xf000) == -EIO);
    assert(captured_count == 1);
    assert(strstr(captured, "svcCreateCodeMemory") != NULL);
    assert(strstr(captured, "0xce01") != NULL);
    assert(strstr(captured, "size=0xf000") != NULL);
    assert(strstr(captured, "chunk=1") != NULL);
    stub_create_result = 0;
    assert(port->unmap_pages((void *)(1 * CHUNK), CHUNK) == 0);
}

static void test_map_failure_logged_once_and_handle_closed(void)
{
    const struct svc_port *port = svc_port_libnx();
    stub_map_result = 0xdc01;
    captured_count = 0;
    assert(port->map_pages((void *)CHUNK, CHUNK) == -EIO);
    assert(captured_count == 1);
    assert(strstr(captured, "svcControlCodeMemory") != NULL);
    assert(strstr(captured, "0xdc01") != NULL);
    assert(stub_open_handles == 0);
    stub_map_result = 0;
}

static void test_map_unmap_pairs_chunks_with_distinct_sources(void)
{
    const struct svc_port *port = svc_port_libnx();
    captured_count = 0;
    stub_map_owner_calls = stub_unmap_owner_calls = 0;
    assert(port->map_pages((void *)(1 * CHUNK), CHUNK) == 0);
    void *first_source = stub_last_source;
    assert((uintptr_t)first_source % 4096 == 0 && stub_last_size == CHUNK);
    assert(port->map_pages((void *)(2 * CHUNK), CHUNK) == 0);
    assert(stub_last_source != first_source && stub_open_handles == 2);
    assert(port->map_pages((void *)(3 * CHUNK), CHUNK) == -ENOMEM);
    assert(port->map_pages((void *)(3 * CHUNK), 2 * CHUNK) == -EINVAL);
    assert(port->unmap_pages((void *)(7 * CHUNK), CHUNK) == -ENOENT);
    assert(port->unmap_pages((void *)(1 * CHUNK), CHUNK) == 0);
    assert(port->unmap_pages((void *)(2 * CHUNK), CHUNK) == 0);
    assert(stub_open_handles == 0 && stub_unmap_owner_calls == 2 && stub_map_owner_calls == 2);
    assert(port->map_pages((void *)(1 * CHUNK), CHUNK) == 0);
    assert(port->unmap_pages((void *)(1 * CHUNK), CHUNK) == 0);
    assert(port->set_rw((void *)0x1000, 4096) == 0);
    assert(captured_count == 1 && strstr(captured, "pool exhausted"));
}

static void test_other_failures_named(void)
{
    const struct svc_port *port = svc_port_libnx();
    assert(port->map_pages((void *)CHUNK, CHUNK) == 0);
    stub_unmap_result = 0x1234;
    stub_permission_result = 0x5678;
    captured_count = 0;
    assert(port->unmap_pages((void *)CHUNK, CHUNK) == -EIO);
    assert(strstr(captured, "svcControlCodeMemory") && strstr(captured, "0x1234"));
    assert(port->set_rw((void *)0x1000, 4096) == -EIO);
    assert(strstr(captured, "svcSetMemoryPermission") && strstr(captured, "0x5678"));
    assert(captured_count == 2);
    stub_unmap_result = stub_permission_result = 0;
    assert(port->unmap_pages((void *)CHUNK, CHUNK) == 0);
}

static void test_runtime_base_skips_overlapping_candidates(void)
{
    const struct svc_port *port = svc_port_libnx();
    /* 1st: inside the stack region, 2nd: beyond the ASLR end, 3rd: valid (0x380000000 is the first free byte). */
    static const u64 candidates[] = {0x20000000ull, 0xff0000000ull, 0x400000000ull, 0};
    stub_aslr_candidates = candidates;
    void *base = NULL;
    captured_count = 0;
    assert(port->reserve_va(NULL, FOUR_GIB, &base) == 0);
    assert(base == (void *)0x400000000ull && stub_last_reservation_base == base);
    assert(stub_last_find_size == FOUR_GIB + CHUNK);
    assert(captured_count == 1 && strstr(captured, "SIMS2_SWITCH_WINDOW_BASE 0x400000000"));
    assert(port->reserve_va(NULL, FOUR_GIB, &base) == -EBUSY);
    assert(port->release_va(base, FOUR_GIB) == 0);
    assert(port->release_va(base, FOUR_GIB) == -EINVAL);
}

static void test_runtime_base_is_chunk_aligned(void)
{
    const struct svc_port *port = svc_port_libnx();
    static const u64 unaligned[] = {0x400001000ull, 0};
    void *base = NULL;
    stub_aslr_candidates = unaligned;
    assert(port->reserve_va(NULL, FOUR_GIB, &base) == 0);
    assert(base == (void *)(0x400000000ull + CHUNK) && (uintptr_t)base % CHUNK == 0);
    assert(stub_last_reservation_base == base);
    assert(port->release_va(base, FOUR_GIB) == 0);
}

static void test_runtime_base_fails_closed(void)
{
    const struct svc_port *port = svc_port_libnx();
    static const u64 bad[] = {0x20000000ull, 0x100000000ull, 0x300000000ull, 0};
    void *base = NULL;
    stub_aslr_candidates = bad;
    captured_count = 0;
    assert(port->reserve_va(NULL, FOUR_GIB, &base) == -ENOMEM);
    assert(captured_count == 1 && strstr(captured, "no legal window"));
    stub_aslr_candidates = NULL;
    assert(port->reserve_va(NULL, FOUR_GIB, &base) == -ENOMEM);
    assert(port->reserve_va(NULL, 0, &base) == -EINVAL);
    assert(port->reserve_va(NULL, FOUR_GIB, NULL) == -EINVAL);
    static const u64 good[] = {0x400000000ull, 0};
    stub_aslr_candidates = good;
    stub_reservation_available = 0;
    captured_count = 0;
    assert(port->reserve_va(NULL, FOUR_GIB, &base) == -EIO);
    assert(captured_count == 1 && strstr(captured, "virtmemAddReservation"));
    stub_reservation_available = 1;
}

static void test_explicit_want_is_still_validated(void)
{
    const struct svc_port *port = svc_port_libnx();
    void *base = NULL;
    assert(port->reserve_va((void *)0x2000000000ull, FOUR_GIB, &base) == -ENOMEM);
    assert(port->reserve_va((void *)0x400000000ull, FOUR_GIB, &base) == 0);
    assert(base == (void *)0x400000000ull);
    assert(port->release_va(base, FOUR_GIB) == 0);
}

static void test_default_sink_is_debug_string(void)
{
    const struct svc_port *port = svc_port_libnx();
    svc_port_libnx_set_log(NULL);
    stub_map_result = 0x1;
    assert(port->map_pages((void *)CHUNK, CHUNK) == -EIO);
    assert(stub_debug_string_calls == 1);
    stub_map_result = 0;
}

int main(void)
{
    svc_port_libnx_set_log(capture_line);
    test_prepare_requires_hinted_syscalls();
    test_partial_backing_allocation_is_released();
    test_create_failure_logs_size_and_chunk_index();
    test_map_failure_logged_once_and_handle_closed();
    test_map_unmap_pairs_chunks_with_distinct_sources();
    test_other_failures_named();
    test_runtime_base_skips_overlapping_candidates();
    test_runtime_base_is_chunk_aligned();
    test_runtime_base_fails_closed();
    test_explicit_want_is_still_validated();
    test_default_sink_is_debug_string();
    puts("svc_port_libnx checks passed");
    return 0;
}
