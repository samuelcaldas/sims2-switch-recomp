/* Host checks for the Switch guest_mem backend, driven through a fake svc_port. */
#include "guest_mem_switch.h"
#include "backing_config.h"
#include "guest_base.h"
#include "../host/guest_mem.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define PAGE_BYTES 4096u
#define CHUNK_BYTES SWITCH_CHUNK_BYTES
#define CHUNK_PAGES (CHUNK_BYTES / PAGE_BYTES)
#define POOL_CHUNKS SWITCH_CODEMEM_MAX_OBJECTS /* (POOL_CHUNKS + 1) chunks must fit the 4 GiB window */
#define POOL_PAGES (POOL_CHUNKS * CHUNK_PAGES)
#define IMAGE_PAGES 4556u
#define EXE_IMAGE_BYTES 0x0120F000u
#define STALE 0xEE
#define LOG_LINES 4u
#define WINDOW_SPAN (4ull << 30)
#define LOG_CAPACITY 256u
#define NEVER (-1)
#define PATTERN 0xAB
#define STALE_PREFIX_BYTES (32u << 20) /* stale bytes the fake leaves at the start of every mapped chunk */

enum call_kind { CALL_MAP, CALL_UNMAP };
struct call { enum call_kind kind; void *address; };

static struct call call_log[LOG_CAPACITY];
static size_t call_count;
static int mapped_count;
static int maps_until_failure = NEVER;
static int map_failure_result = -ENOMEM;
static int unmap_result;
static void *last_reserve_want = (void *)1;
static size_t prepared_pages;
static int prepare_result;
static int reserve_unaligned;
static int release_calls;
static char log_lines[LOG_LINES][96];
static size_t log_line_count;

_Static_assert(SWITCH_CODEMEM_MAX_OBJECTS == 8u, "8 pool slots; Atmosphere 1.12.2 SlabCountKCodeMemory=10 leaves 2 spare");
_Static_assert(SWITCH_CHUNK_BYTES == (256u << 20), "256 MiB chunks: 8 objects reach 2 GiB");
_Static_assert(SWITCH_HANDLE_BUDGET == SWITCH_CODEMEM_MAX_OBJECTS, "budget matches kernel object cap");
_Static_assert(SWITCH_HANDLE_BUDGET * SWITCH_CHUNK_BYTES == SWITCH_BACKING_POOL_BYTES, "budget derives from the pool");

static void expect(int condition, const char *what)
{
    if (condition)
        return;
    fprintf(stderr, "FAIL: %s\n", what);
    exit(1);
}

static void record(enum call_kind kind, void *address)
{
    expect(call_count < LOG_CAPACITY, "call log capacity");
    call_log[call_count].kind = kind;
    call_log[call_count++].address = address;
}

static int fake_reserve(void *want, size_t span, void **out_base)
{
    last_reserve_want = want;
    uint8_t *memory = mmap(NULL, span + CHUNK_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (memory == MAP_FAILED)
        return -ENOMEM;
    uintptr_t aligned = ((uintptr_t)memory + CHUNK_BYTES - 1) & ~(uintptr_t)(CHUNK_BYTES - 1);
    *out_base = (void *)(aligned + (reserve_unaligned ? PAGE_BYTES : 0));
    return 0;
}

static int fake_release(void *base, size_t span) { (void)base; (void)span; release_calls++; return 0; }

static int fake_map(void *address, size_t size)
{
    expect(size == CHUNK_BYTES && (uintptr_t)address % CHUNK_BYTES == 0, "map one aligned chunk at a time");
    record(CALL_MAP, address);
    if (maps_until_failure == 0)
        return map_failure_result;
    if (maps_until_failure > 0)
        maps_until_failure--;
    mapped_count++;
    memset(address, STALE, size < STALE_PREFIX_BYTES ? size : STALE_PREFIX_BYTES);
    return 0;
}

static int fake_unmap(void *address, size_t size)
{
    expect(size == CHUNK_BYTES && (uintptr_t)address % CHUNK_BYTES == 0, "unmap one aligned chunk at a time");
    record(CALL_UNMAP, address);
    if (unmap_result != 0)
        return unmap_result;
    mapped_count--;
    return 0;
}

static int fake_set_rw(void *address, size_t size) { (void)address; (void)size; return 0; }

static int fake_prepare(size_t pages)
{
    prepared_pages = pages;
    return prepare_result;
}

static void fake_log(const char *line)
{
    if (log_line_count < LOG_LINES)
        snprintf(log_lines[log_line_count++], sizeof log_lines[0], "%s", line);
}

static int logged(const char *text)
{
    for (size_t index = 0; index < log_line_count; index++)
        if (strstr(log_lines[index], text) != NULL)
            return 1;
    return 0;
}

static const struct svc_port FAKE_PORT = { fake_reserve, fake_release, fake_map, fake_unmap, fake_set_rw, fake_prepare, fake_log };

static void clear_log(void) { call_count = 0; }

static void expect_fail(int result, int error_number, const char *what)
{
    expect(result == -1 && errno == error_number, what);
}

/* Maps the first count chunks of the window by committing one page in each (a whole chunk would touch 256 MiB). */
static void commit_chunk_heads(uint8_t *base, size_t count)
{
    for (size_t index = 0; index < count; index++)
        expect(guest_mem_commit(base + index * CHUNK_BYTES, PAGE_BYTES, GUEST_MEM_RW) == 0, "commit a chunk head");
}

static void decommit_chunk_heads(uint8_t *base, size_t count)
{
    for (size_t index = 0; index < count; index++)
        expect(guest_mem_decommit(base + index * CHUNK_BYTES, PAGE_BYTES) == 0, "decommit a chunk head");
}

static void check_bind_and_order(void)
{
    errno = 0;
    expect(guest_mem_reserve(NULL, WINDOW_SPAN) == NULL && errno == EINVAL, "reserve before bind -> EINVAL");
    expect(guest_mem_switch_bind(NULL, POOL_PAGES) == -EINVAL, "NULL port rejected");
    expect(guest_mem_switch_bind(&FAKE_PORT, 0) == -EINVAL, "zero pages rejected");
    prepare_result = -ENOMEM;
    expect(guest_mem_switch_bind(&FAKE_PORT, 100) == -ENOMEM, "backing preparation failure -> -ENOMEM");
    expect(prepared_pages == CHUNK_PAGES, "bind rounds 100 pages up to one whole chunk");
    prepare_result = 0;
    expect(guest_mem_switch_bind(&FAKE_PORT, POOL_PAGES) == 0, "bind after failed preparation");
    expect(prepared_pages == POOL_PAGES, "bind prepares the port backing for the pool size");
    expect(guest_mem_switch_bind(&FAKE_PORT, POOL_PAGES) == -EBUSY, "second bind -> EBUSY");
    expect(guest_mem_page_size() == PAGE_BYTES, "page size 4096");
}

static uint8_t *reserve_window(void)
{
    expect(g_void_guest_base == 0, "runtime base unset before reserve");
    errno = 0;
    expect(guest_mem_reserve((void *)(uintptr_t)(CHUNK_BYTES + PAGE_BYTES), WINDOW_SPAN) == NULL && errno == EINVAL,
           "reserve at an unaligned base -> EINVAL");
    expect(last_reserve_want == (void *)1, "unaligned want never reaches the port");
    reserve_unaligned = 1;
    expect(guest_mem_reserve(NULL, WINDOW_SPAN) == NULL && errno == EINVAL && release_calls == 1,
           "port base not chunk aligned -> EINVAL and the port reservation is released");
    reserve_unaligned = 0;
    uint8_t *base = guest_mem_reserve(NULL, WINDOW_SPAN);
    expect(base != NULL, "reserve");
    expect(last_reserve_want == NULL, "reserve_va received NULL (the port picks the base)");
    expect(g_void_guest_base == (uintptr_t)base, "g_void_guest_base published after reserve");
    return base;
}

static struct backing_stats stats(void)
{
    struct backing_stats snapshot;
    expect(guest_mem_switch_stats(&snapshot) == 0, "stats readable");
    expect(guest_mem_switch_stats(NULL) == -EINVAL, "stats NULL -> EINVAL");
    return snapshot;
}

static void check_commit_sizes(uint8_t *base)
{
    expect_fail(guest_mem_commit(base, 0, GUEST_MEM_RW), EINVAL, "commit 0 -> EINVAL");
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0 && mapped_count == 1, "commit 1 page maps its chunk");
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0 && mapped_count == 0, "decommit the last page unmaps the chunk");
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_RW) == 0 && mapped_count == 1, "commit 4 pages: one chunk");
    clear_log();
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0 && call_count == 0, "overlapping commit is a no-op");
    expect(guest_mem_decommit(base, 4 * PAGE_BYTES) == 0 && mapped_count == 0, "decommit 4 pages");
}

static void check_image_sized_commit(uint8_t *base)
{
    clear_log();
    expect(guest_mem_commit(base, IMAGE_PAGES * PAGE_BYTES, GUEST_MEM_RW) == 0, "commit an image-sized range");
    expect(call_count <= 10 && mapped_count <= 10, "at most 10 map calls and live handles for 4,556 pages");
    expect(call_count == 1 && stats().live_chunks == 1 && stats().peak_chunks >= 1, "1 chunk for the image range, stats agree");
    for (size_t index = 0; index < IMAGE_PAGES * PAGE_BYTES; index++)
        expect(base[index] == 0, "image-sized commit reads zero over stale chunk memory");
    expect(guest_mem_decommit(base, IMAGE_PAGES * PAGE_BYTES) == 0 && mapped_count == 0, "decommit the image range");
    expect(stats().live_chunks == 0, "no live chunk after decommit");
}

static void check_console_exe_commit_capacity(uint8_t *base)
{
    clear_log();
    expect(guest_mem_commit(base, EXE_IMAGE_BYTES, GUEST_MEM_RW) == 0,
           "console EXE range fits within the default backing and handle budgets");
    expect(call_count == 1 && stats().live_chunks == 1,
           "0x0120F000 fits in 1 code-memory chunk");
    expect(guest_mem_decommit(base, EXE_IMAGE_BYTES) == 0, "decommit console EXE range");
    expect(stats().live_chunks == 0, "console EXE decommit releases the chunk handle");
}

static void check_console_exe_commit_preserves_port_error(uint8_t *base)
{
    maps_until_failure = 0;
    map_failure_result = -EIO;
    log_line_count = 0;
    expect_fail(guest_mem_commit(base, EXE_IMAGE_BYTES, GUEST_MEM_RW), EIO,
                "console EXE commit preserves a provider error instead of reporting ENOMEM");
    maps_until_failure = NEVER;
    map_failure_result = -ENOMEM;
    expect(logged("SVC_FAIL map_pages errno="), "provider failure is logged with its errno");
    expect(logged("live=0 budget=8"), "provider failure is logged with live chunks and budget");
    expect(logged("chunk=0x"), "provider failure is logged with the chunk address");
    expect(mapped_count == 0 && stats().live_chunks == 0,
           "failed console EXE commit rolls back earlier mapped chunks");
}

static void check_chunk_unmapped_with_last_page(uint8_t *base)
{
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_RW) == 0, "commit 4 pages");
    memset(base, PATTERN, 4 * PAGE_BYTES);
    clear_log();
    expect(guest_mem_decommit(base + PAGE_BYTES, PAGE_BYTES) == 0 && call_count == 0, "decommit one of several pages: no unmap");
    expect(guest_mem_commit(base + PAGE_BYTES, PAGE_BYTES, GUEST_MEM_RW) == 0 && call_count == 0, "recommit: no map");
    for (size_t index = PAGE_BYTES; index < 2 * PAGE_BYTES; index++)
        expect(base[index] == 0, "recommitted page reads zero");
    expect(base[0] == PATTERN && base[2 * PAGE_BYTES] == PATTERN, "neighbours keep contents");
    expect(guest_mem_decommit(base, 3 * PAGE_BYTES) == 0 && call_count == 0, "decommit three of four pages: no unmap");
    expect(guest_mem_decommit(base + 3 * PAGE_BYTES, PAGE_BYTES) == 0, "decommit the last committed page");
    expect(call_count == 1 && call_log[0].kind == CALL_UNMAP && call_log[0].address == base, "exactly one chunk unmap");
}

static void check_pool_exhaustion(uint8_t *base)
{
    guest_mem_switch_set_handle_budget(POOL_CHUNKS);
    size_t before = (size_t)mapped_count;
    expect_fail(guest_mem_commit(base, (POOL_CHUNKS + 1) * CHUNK_BYTES, GUEST_MEM_RW), ENOMEM, "commit past the pool -> ENOMEM");
    expect(mapped_count == (int)before && stats().live_chunks == before, "live handles unchanged");
    commit_chunk_heads(base, POOL_CHUNKS);
    expect(mapped_count == (int)POOL_CHUNKS && stats().live_chunks == POOL_CHUNKS, "every chunk of the pool can be mapped");
    expect_fail(guest_mem_commit(base + POOL_CHUNKS * CHUNK_BYTES, PAGE_BYTES, GUEST_MEM_RW), ENOMEM, "pool full -> ENOMEM");
    decommit_chunk_heads(base, POOL_CHUNKS);
    expect(mapped_count == 0, "decommit whole pool");
    guest_mem_switch_set_handle_budget(SWITCH_HANDLE_BUDGET);
}

static void check_handle_budget(uint8_t *base)
{
    guest_mem_switch_set_handle_budget(2);
    log_line_count = 0;
    expect_fail(guest_mem_commit(base, 3 * CHUNK_BYTES, GUEST_MEM_RW), ENOMEM, "3 chunks over a budget of 2 -> ENOMEM");
    expect(logged("SVC_FAIL handle budget"), "log names the handle budget");
    expect(logged("live=0 need=3 budget=2"), "budget log includes live, requested, and allowed chunks");
    expect(logged("chunk=0x"), "budget log includes the first chunk address");
    expect(mapped_count == 0 && stats().live_chunks == 0, "no chunk from the failed call stays mapped");
    commit_chunk_heads(base, 2);
    expect_fail(guest_mem_commit(base + 2 * CHUNK_BYTES, PAGE_BYTES, GUEST_MEM_RW), ENOMEM, "one more chunk -> ENOMEM");
    decommit_chunk_heads(base, 2);
    guest_mem_switch_set_handle_budget(SWITCH_HANDLE_BUDGET);
}

static void check_commit_rolls_back(uint8_t *base)
{
    guest_mem_switch_set_handle_budget(POOL_CHUNKS);
    maps_until_failure = 2;
    expect_fail(guest_mem_commit(base, 4 * CHUNK_BYTES, GUEST_MEM_RW), ENOMEM, "mid-range failure -> ENOMEM");
    maps_until_failure = NEVER;
    expect(mapped_count == 0 && stats().live_chunks == 0, "rollback returns the fake's mapped count to 0");
    commit_chunk_heads(base, POOL_CHUNKS);
    decommit_chunk_heads(base, POOL_CHUNKS);
    expect(mapped_count == 0, "pool fully free after rollback");
    guest_mem_switch_set_handle_budget(SWITCH_HANDLE_BUDGET);
}

static void check_decommit_idempotent(uint8_t *base)
{
    clear_log();
    expect(guest_mem_decommit(base, 3 * PAGE_BYTES) == 0, "decommit of uncommitted range succeeds");
    expect(call_count == 0, "no port unmap for uncommitted pages");
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "commit for enoent case");
    unmap_result = -ENOENT;
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "port ENOENT ignored");
    unmap_result = -EIO;
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "commit again");
    expect_fail(guest_mem_decommit(base, PAGE_BYTES), EIO, "other port errors propagate");
    unmap_result = 0;
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "cleanup");
    mapped_count = 0;
}

static void check_failed_unmap_retry(uint8_t *base)
{
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "commit for failed unmap retry");
    clear_log();
    unmap_result = -EIO;
    expect_fail(guest_mem_decommit(base, PAGE_BYTES), EIO, "unmap failure is reported");
    expect(mapped_count == 1 && stats().live_chunks == 1, "failed unmap keeps slot and live handle");
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "recommit reuses retained mapping");
    expect(call_count == 1 && call_log[0].kind == CALL_UNMAP, "recommit did not create another handle");
    unmap_result = 0;
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "retry unmaps retained handle");
    expect(mapped_count == 0 && stats().live_chunks == 0 && call_count == 2, "retry releases slot and handle");
}

static void check_failed_rollback_retry(uint8_t *base)
{
    maps_until_failure = 1;
    unmap_result = -EIO;
    expect_fail(guest_mem_commit(base, 2 * CHUNK_BYTES, GUEST_MEM_RW), ENOMEM, "map fails after first chunk");
    expect(mapped_count == 1 && stats().live_chunks == 1, "failed rollback keeps handle accounted");
    maps_until_failure = NEVER;
    unmap_result = 0;
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "retry releases rollback mapping");
    expect(mapped_count == 0 && stats().live_chunks == 0, "rollback retry releases handle");
}

static void check_reset_full_chunk(uint8_t *base)
{
    expect(guest_mem_commit(base, CHUNK_BYTES, GUEST_MEM_RW) == 0, "commit a chunk");
    memset(base, PATTERN, CHUNK_BYTES);
    clear_log();
    expect(guest_mem_reset(base, CHUNK_BYTES) == 0, "reset a full chunk");
    expect(call_count == 2 && call_log[0].kind == CALL_UNMAP && call_log[1].kind == CALL_MAP, "one unmap then one map");
    expect(call_log[0].address == base && call_log[1].address == base, "same chunk");
    for (size_t index = 0; index < CHUNK_BYTES; index++)
        expect(base[index] == 0, "zero after full-chunk reset");
    expect(mapped_count == 1, "chunk still committed after reset");
    maps_until_failure = 0;
    expect_fail(guest_mem_reset(base, CHUNK_BYTES), ENOMEM, "reset remap failure -> ENOMEM");
    maps_until_failure = NEVER;
    expect(mapped_count == 0, "range left decommitted");
    expect(guest_mem_decommit(base, CHUNK_BYTES) == 0, "second decommit still succeeds");
}

static void check_reset_half_chunk(uint8_t *base)
{
    expect(guest_mem_commit(base, CHUNK_BYTES, GUEST_MEM_RW) == 0, "commit a chunk");
    memset(base, PATTERN, CHUNK_BYTES);
    clear_log();
    expect(guest_mem_reset(base, CHUNK_BYTES / 2) == 0 && call_count == 0, "half-chunk reset makes no port call");
    for (size_t index = 0; index < CHUNK_BYTES / 2; index++)
        expect(base[index] == 0, "reset half is zero");
    expect(base[CHUNK_BYTES / 2] == PATTERN && base[CHUNK_BYTES - 1] == PATTERN, "other half keeps contents");
    expect(guest_mem_decommit(base, CHUNK_BYTES) == 0 && mapped_count == 0, "cleanup");
}

static void check_recommit_keeps_contents(uint8_t *base)
{
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_RW) == 0, "commit 4 pages");
    memset(base, PATTERN, 4 * PAGE_BYTES);
    clear_log();
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_R) == 0, "recommit read-only");
    expect(call_count == 0 && mapped_count == 1, "recommit makes no port call");
    for (size_t index = 0; index < 4 * PAGE_BYTES; index++)
        expect(base[index] == PATTERN, "contents kept after recommit");
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_NONE) == 0, "recommit NONE accepted");
    expect(guest_mem_decommit(base, 4 * PAGE_BYTES) == 0, "cleanup");
}

static void check_partial_overlap_commit(uint8_t *base)
{
    expect(guest_mem_commit(base + 2 * PAGE_BYTES, 2 * PAGE_BYTES, GUEST_MEM_RW) == 0, "commit middle");
    memset(base + 2 * PAGE_BYTES, 0xCD, 2 * PAGE_BYTES);
    memset(base, 0xEE, 2 * PAGE_BYTES);
    memset(base + 4 * PAGE_BYTES, 0xEE, 4 * PAGE_BYTES);
    clear_log();
    expect(guest_mem_commit(base, 8 * PAGE_BYTES, GUEST_MEM_RW) == 0, "commit around committed pages");
    expect(call_count == 0 && mapped_count == 1, "the chunk is already mapped: no port call");
    expect(base[2 * PAGE_BYTES] == 0xCD && base[4 * PAGE_BYTES - 1] == 0xCD, "committed pages keep contents");
    expect(base[0] == 0 && base[2 * PAGE_BYTES - 1] == 0 && base[4 * PAGE_BYTES] == 0 && base[8 * PAGE_BYTES - 1] == 0,
           "new pages are zero");
    expect(guest_mem_decommit(base, 8 * PAGE_BYTES) == 0, "cleanup");
}

static void check_partial_failure_rolls_back_only_new(uint8_t *base)
{
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "pre-committed page");
    memset(base, 0xCD, PAGE_BYTES);
    maps_until_failure = 1;
    expect_fail(guest_mem_commit(base, 3 * CHUNK_BYTES, GUEST_MEM_RW), ENOMEM, "third chunk fails");
    maps_until_failure = NEVER;
    expect(mapped_count == 1 && base[0] == 0xCD, "only this call's chunk rolled back");
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "cleanup");
}

static int temporary_file(size_t length)
{
    char name[] = "/tmp/guest_mem_switch_check_XXXXXX";
    int descriptor = mkstemp(name);
    expect(descriptor >= 0, "temporary file");
    unlink(name);
    for (size_t index = 0; index < length; index++) {
        uint8_t byte = (uint8_t)(index % 251 + 1);
        expect(write(descriptor, &byte, 1) == 1, "write temporary file");
    }
    return descriptor;
}

static void check_map_file(uint8_t *base)
{
    enum { FILE_BYTES = 5000 };
    int descriptor = temporary_file(FILE_BYTES);
    expect(guest_mem_map_file(base, 2 * PAGE_BYTES, descriptor, 0, GUEST_MEM_R, 0) == 0, "map_file private");
    for (size_t index = 0; index < FILE_BYTES; index++)
        expect(base[index] == (uint8_t)(index % 251 + 1), "file bytes copied");
    for (size_t index = FILE_BYTES; index < 2 * PAGE_BYTES; index++)
        expect(base[index] == 0, "tail past end-of-file is zero");
    expect(mapped_count == 1, "one chunk committed");
    expect(guest_mem_decommit(base, 2 * PAGE_BYTES) == 0, "cleanup");
    expect(guest_mem_map_file(base, PAGE_BYTES, descriptor, 100, GUEST_MEM_R, 0) == 0, "map_file at offset");
    expect(base[0] == (uint8_t)(100 % 251 + 1), "offset honoured");
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "cleanup offset");
    close(descriptor);
    expect_fail(guest_mem_map_file(base, PAGE_BYTES, -1, 0, GUEST_MEM_R, 0), EBADF, "bad fd -> EBADF");
    expect(mapped_count == 0, "range decommitted after read error");
    expect_fail(guest_mem_map_file(base, PAGE_BYTES, 0, 0, GUEST_MEM_R, 1), EINVAL, "shared -> EINVAL");
}

static uint8_t *window_low, *window_high;
static size_t largest_read;

/* Mimics Horizon: fs IPC rejects a destination inside the code-memory window (InvalidCurrentMemory). */
static ssize_t horizon_like_read(int descriptor, void *buffer, size_t length, off_t offset)
{
    uint8_t *destination = buffer;
    if (destination + length > window_low && destination < window_high) {
        errno = EFAULT;
        return -1;
    }
    largest_read = length > largest_read ? length : largest_read;
    return pread(descriptor, buffer, length, offset);
}

static void check_map_file_bounces(uint8_t *base)
{
    enum { FILE_BYTES = 3 * 65536 + 123 };
    size_t span = (FILE_BYTES + PAGE_BYTES - 1) / PAGE_BYTES * PAGE_BYTES;
    int descriptor = temporary_file(FILE_BYTES);
    window_low = base, window_high = base + WINDOW_SPAN;
    guest_mem_switch_set_file_reader(horizon_like_read);
    expect(guest_mem_map_file(base, span, descriptor, 0, GUEST_MEM_RW, 0) == 0, "map_file never reads into the window");
    for (size_t index = 0; index < FILE_BYTES; index++)
        expect(base[index] == (uint8_t)(index % 251 + 1), "bounced bytes copied");
    expect(base[FILE_BYTES] == 0, "bounced tail is zero");
    expect(largest_read <= GUEST_MEM_SWITCH_BOUNCE_BYTES, "reads bounded by the bounce buffer");
    expect(guest_mem_decommit(base, span) == 0, "cleanup bounced view");
    guest_mem_switch_set_file_reader(NULL);
    close(descriptor);
}

static void check_rejections(uint8_t *base)
{
    expect_fail(guest_mem_map_file(base, PAGE_BYTES, 0, 0, GUEST_MEM_R, 1), EINVAL, "shared map_file -> EINVAL");
    expect_fail(guest_mem_map_file(base, PAGE_BYTES, 0, 0, GUEST_MEM_RX, 0), ENOTSUP, "RX map_file -> ENOTSUP");
    expect_fail(guest_mem_map_file(base, PAGE_BYTES, 0, 0, GUEST_MEM_RWX, 0), ENOTSUP, "RWX map_file -> ENOTSUP");
    expect_fail(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RX), ENOTSUP, "RX commit -> ENOTSUP");
    expect_fail(guest_mem_commit(base + WINDOW_SPAN - PAGE_BYTES, 2 * PAGE_BYTES, GUEST_MEM_RW), EINVAL, "commit past reservation end -> EINVAL");
    expect_fail(guest_mem_commit(base + 1, PAGE_BYTES, GUEST_MEM_RW), EINVAL, "unaligned commit -> EINVAL");
    expect(mapped_count == 0, "rejections change nothing");
}

/*
 * Simulate the game allocation pattern up to SIMS2_SWITCH_FIRST_PRESENT
 * (docs/adr/0004-switch-m3-host-runtime-facts.md:347-349, peak=19 2 MiB chunks;
 * docs/sot/switch-codememory-options.md:4, registry + EXE 0x120F000 + DLL + pools).
 */
static void check_game_allocation_pattern_fits_budget(uint8_t *base)
{
    static const struct { size_t offset; size_t bytes; } regions[] = {
        {0x00100000u, 2u << 20},        /* void_registry_init / low pseudo (1 x 2 MiB) */
        {0x60000000u, 2u << 20},        /* ijl15.dll (1 x 2 MiB) */
        {0xA0000000u, EXE_IMAGE_BYTES}, /* Sims2EP9.exe (10 x 2 MiB) */
        {0x20000000u, 4u << 20},        /* guest heap/pool 1 (2 x 2 MiB) */
        {0x40000000u, 4u << 20},        /* guest heap/pool 2 (2 x 2 MiB) */
        {0x80000000u, 4u << 20},        /* guest heap/pool 3 (2 x 2 MiB) */
        {0xC0000000u, 4u << 20},        /* guest heap/pool 4 (2 x 2 MiB) */
    };
    clear_log();
    for (size_t i = 0; i < sizeof regions / sizeof regions[0]; i++)
        expect(guest_mem_commit(base + regions[i].offset, regions[i].bytes, GUEST_MEM_RW) == 0,
               "game allocation region commits within 8-object budget");
    expect(stats().live_chunks <= SWITCH_CODEMEM_MAX_OBJECTS && stats().live_chunks == 7u && call_count == 7u,
           "distinct chunks touched must not exceed SWITCH_CODEMEM_MAX_OBJECTS (8)");
    for (size_t i = 0; i < sizeof regions / sizeof regions[0]; i++)
        expect(guest_mem_decommit(base + regions[i].offset, regions[i].bytes) == 0,
               "decommit game allocation region");
    expect(stats().live_chunks == 0, "all game allocation chunks released");
}

static void check_range_is_backed(uint8_t *base)
{
    expect(guest_mem_switch_range_is_backed(base, PAGE_BYTES) == 0, "an unmapped chunk is not backed");
    commit_chunk_heads(base + CHUNK_BYTES, 1);
    expect(guest_mem_switch_range_is_backed(base + CHUNK_BYTES, PAGE_BYTES) == 1, "a mapped chunk is backed");
    expect(guest_mem_switch_range_is_backed(base + CHUNK_BYTES + 100 * PAGE_BYTES, 10 * PAGE_BYTES) == 1,
           "pages of a mapped chunk that are not committed yet are backed");
    expect(guest_mem_switch_range_is_backed(base + 2 * CHUNK_BYTES - PAGE_BYTES, 2 * PAGE_BYTES) == 0,
           "a range that reaches an unmapped chunk is not backed");
    commit_chunk_heads(base + 2 * CHUNK_BYTES, 1);
    expect(guest_mem_switch_range_is_backed(base + 2 * CHUNK_BYTES - PAGE_BYTES, 2 * PAGE_BYTES) == 1,
           "two mapped chunks side by side are backed");
    expect(guest_mem_switch_range_is_backed(base + CHUNK_BYTES, 3 * CHUNK_BYTES) == 0, "a third, unmapped chunk breaks it");
    expect(guest_mem_switch_range_is_backed(base + CHUNK_BYTES, 0) == 0, "size 0 is not backed");
    expect(guest_mem_switch_range_is_backed(base + CHUNK_BYTES + 1, PAGE_BYTES) == 0, "unaligned range is not backed");
    expect(guest_mem_switch_range_is_backed(base - PAGE_BYTES, 2 * PAGE_BYTES) == 0, "a range before the window is not backed");
    expect(guest_mem_switch_range_is_backed(base + WINDOW_SPAN - PAGE_BYTES, 2 * PAGE_BYTES) == 0, "a range past the window is not backed");
    expect(guest_mem_switch_range_is_backed(NULL, PAGE_BYTES) == 0, "NULL is not backed");
    decommit_chunk_heads(base + CHUNK_BYTES, 1);
    expect(guest_mem_switch_range_is_backed(base + CHUNK_BYTES, PAGE_BYTES) == 0, "an unmapped chunk is not backed again");
    decommit_chunk_heads(base + 2 * CHUNK_BYTES, 1);
}

static void check_range_fits_budget(uint8_t *base)
{
    guest_mem_switch_set_handle_budget(2);
    expect(guest_mem_switch_range_fits_budget(base, PAGE_BYTES) == 1, "one unmapped chunk fits an empty budget of two");
    expect(guest_mem_switch_range_fits_budget(base, 2 * CHUNK_BYTES) == 1, "two unmapped chunks fit a budget of two");
    expect(guest_mem_switch_range_fits_budget(base, 3 * CHUNK_BYTES) == 0, "three unmapped chunks do not");
    commit_chunk_heads(base + CHUNK_BYTES, 1);
    expect(guest_mem_switch_range_fits_budget(base + CHUNK_BYTES, PAGE_BYTES) == 1, "a mapped chunk always fits");
    expect(guest_mem_switch_range_fits_budget(base, 2 * CHUNK_BYTES) == 1, "one mapped and one new chunk fit");
    expect(guest_mem_switch_range_fits_budget(base, 3 * CHUNK_BYTES) == 0, "one mapped and two new chunks do not");
    commit_chunk_heads(base + 3 * CHUNK_BYTES, 1);
    expect(guest_mem_switch_range_fits_budget(base, PAGE_BYTES) == 0, "a full budget refuses an unmapped chunk");
    expect(guest_mem_switch_range_fits_budget(base + CHUNK_BYTES, PAGE_BYTES) == 1, "a full budget still fits a mapped chunk");
    expect(guest_mem_switch_range_fits_budget(base, 0) == 0, "size 0 does not fit");
    expect(guest_mem_switch_range_fits_budget(base + 1, PAGE_BYTES) == 0, "an unaligned range does not fit");
    expect(guest_mem_switch_range_fits_budget(base - PAGE_BYTES, 2 * PAGE_BYTES) == 0, "a range before the window does not fit");
    expect(guest_mem_switch_range_fits_budget(NULL, PAGE_BYTES) == 0, "NULL does not fit");
    decommit_chunk_heads(base + CHUNK_BYTES, 1);
    decommit_chunk_heads(base + 3 * CHUNK_BYTES, 1);
    guest_mem_switch_set_handle_budget(SWITCH_HANDLE_BUDGET);
}

static void check_chunk_map_description(uint8_t *base)
{
    char text[128];
    expect(guest_mem_switch_describe(text, sizeof text) == 0 && text[0] == '\0', "no mapped chunk -> empty text");
    expect(guest_mem_commit(base + 3 * CHUNK_BYTES, 5 * PAGE_BYTES, GUEST_MEM_RW) == 0, "map window chunk 3");
    expect(guest_mem_commit(base + 12 * CHUNK_BYTES + PAGE_BYTES, 256 * PAGE_BYTES, GUEST_MEM_RW) == 0, "map window chunk 12");
    size_t length = guest_mem_switch_describe(text, sizeof text);
    expect(length == strlen(text) && strcmp(text, "c3=20K c12=1024K") == 0, "chunks are listed by window index with committed KiB");
    char tiny[8];
    length = guest_mem_switch_describe(tiny, sizeof tiny);
    expect(length == strlen(tiny) && length < sizeof tiny && strncmp(tiny, "c3=20K", length) == 0, "a short buffer keeps whole entries only");
    expect(guest_mem_switch_describe(NULL, 10) == 0 && guest_mem_switch_describe(text, 0) == 0, "no buffer -> 0");
    expect(guest_mem_decommit(base + 3 * CHUNK_BYTES, 5 * PAGE_BYTES) == 0, "cleanup chunk 3");
    expect(guest_mem_decommit(base + 12 * CHUNK_BYTES + PAGE_BYTES, 256 * PAGE_BYTES) == 0, "cleanup chunk 12");
}

static void check_capacity_failure_names_the_chunk_map(uint8_t *base)
{
    guest_mem_switch_set_handle_budget(2);
    commit_chunk_heads(base, 2);
    log_line_count = 0;
    expect_fail(guest_mem_commit(base + 5 * CHUNK_BYTES, PAGE_BYTES, GUEST_MEM_RW), ENOMEM, "third chunk over a budget of 2");
    expect(logged("SIMS2_SWITCH_CHUNKS c0=4K c1=4K"), "the failure lists the mapped chunks");
    decommit_chunk_heads(base, 2);
    guest_mem_switch_set_handle_budget(SWITCH_HANDLE_BUDGET);
}

/* A pool smaller than the object cap (the console may not afford all of it) limits the budget to the pool. */
static int run_small_pool(void)
{
    enum { SMALL_CHUNKS = 3 };
    expect(guest_mem_switch_bind(&FAKE_PORT, SMALL_CHUNKS * CHUNK_PAGES) == 0, "bind a pool of 3 chunks");
    expect(prepared_pages == SMALL_CHUNKS * CHUNK_PAGES, "the port prepares exactly the small pool");
    uint8_t *base = guest_mem_reserve(NULL, WINDOW_SPAN);
    expect(base != NULL, "reserve");
    commit_chunk_heads(base, SMALL_CHUNKS);
    log_line_count = 0;
    expect_fail(guest_mem_commit(base + SMALL_CHUNKS * CHUNK_BYTES, PAGE_BYTES, GUEST_MEM_RW), ENOMEM, "a 4th chunk does not exist");
    expect(logged("budget=3"), "the default budget follows the pool, not the object cap");
    expect(stats().live_chunks == SMALL_CHUNKS && stats().peak_chunks == SMALL_CHUNKS, "three chunks live");
    decommit_chunk_heads(base, SMALL_CHUNKS);
    expect(guest_mem_release(base, WINDOW_SPAN) == 0, "release");
    puts("guest_mem_switch checks passed");
    return 0;
}

static void check_release(uint8_t *base)
{
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "commit before release");
    expect_fail(guest_mem_release(base, WINDOW_SPAN), EBUSY, "release with committed pages -> EBUSY");
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "decommit");
    expect_fail(guest_mem_release(base, PAGE_BYTES), EINVAL, "release with wrong size -> EINVAL");
    expect(guest_mem_release(base, WINDOW_SPAN) == 0, "release");
    expect(g_void_guest_base == 0, "runtime base cleared by release");
    expect_fail(guest_mem_release(base, WINDOW_SPAN), EINVAL, "second release -> EINVAL");
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "small-pool") == 0)
        return run_small_pool();
    check_bind_and_order();
    uint8_t *base = reserve_window();
    check_commit_sizes(base);
    check_image_sized_commit(base);
    check_console_exe_commit_capacity(base);
    check_chunk_unmapped_with_last_page(base);
    check_pool_exhaustion(base);
    check_handle_budget(base);
    check_commit_rolls_back(base);
    check_console_exe_commit_preserves_port_error(base);
    check_decommit_idempotent(base);
    check_failed_unmap_retry(base);
    check_failed_rollback_retry(base);
    check_reset_full_chunk(base);
    check_reset_half_chunk(base);
    check_recommit_keeps_contents(base);
    check_partial_overlap_commit(base);
    check_partial_failure_rolls_back_only_new(base);
    check_map_file(base);
    check_map_file_bounces(base);
    check_rejections(base);
    check_game_allocation_pattern_fits_budget(base);
    check_range_is_backed(base);
    check_range_fits_budget(base);
    check_chunk_map_description(base);
    check_capacity_failure_names_the_chunk_map(base);
    check_release(base);
    puts("guest_mem_switch checks passed");
    return 0;
}
