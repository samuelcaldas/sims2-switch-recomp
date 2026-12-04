/* Host checks for the Switch guest_mem backend, driven through a fake svc_port. */
#include "guest_mem_switch.h"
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
#define POOL_PAGES 8u
#define WINDOW_SPAN (4ull << 30)
#define LOG_CAPACITY 64u
#define NEVER (-1)
#define PATTERN 0xAB

enum call_kind { CALL_MAP, CALL_UNMAP };
struct call { enum call_kind kind; void *address; };

static struct call call_log[LOG_CAPACITY];
static size_t call_count;
static int mapped_count;
static int maps_until_failure = NEVER;
static int unmap_result;
static void *last_reserve_want = (void *)1;
static size_t prepared_pages;
static int prepare_result;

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
    void *memory = mmap(NULL, span, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (memory == MAP_FAILED)
        return -ENOMEM;
    *out_base = memory;
    return 0;
}

static int fake_release(void *base, size_t span) { return munmap(base, span); }

static int fake_map(void *address, size_t size)
{
    expect(size == PAGE_BYTES, "map one page at a time");
    record(CALL_MAP, address);
    if (maps_until_failure == 0)
        return -ENOMEM;
    if (maps_until_failure > 0)
        maps_until_failure--;
    mapped_count++;
    return 0;
}

static int fake_unmap(void *address, size_t size)
{
    expect(size == PAGE_BYTES, "unmap one page at a time");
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

static const struct svc_port FAKE_PORT = { fake_reserve, fake_release, fake_map, fake_unmap, fake_set_rw, fake_prepare };

static void clear_log(void) { call_count = 0; }

static void expect_fail(int result, int error_number, const char *what)
{
    expect(result == -1 && errno == error_number, what);
}

static void check_bind_and_order(void)
{
    errno = 0;
    expect(guest_mem_reserve(NULL, WINDOW_SPAN) == NULL && errno == EINVAL, "reserve before bind -> EINVAL");
    expect(guest_mem_switch_bind(NULL, POOL_PAGES) == -EINVAL, "NULL port rejected");
    expect(guest_mem_switch_bind(&FAKE_PORT, 0) == -EINVAL, "zero pages rejected");
    prepare_result = -ENOMEM;
    expect(guest_mem_switch_bind(&FAKE_PORT, POOL_PAGES) == -ENOMEM, "backing preparation failure -> -ENOMEM");
    prepare_result = 0;
    expect(guest_mem_switch_bind(&FAKE_PORT, POOL_PAGES) == 0, "bind after failed preparation");
    expect(prepared_pages == POOL_PAGES, "bind prepares the port backing for the pool size");
    expect(guest_mem_switch_bind(&FAKE_PORT, POOL_PAGES) == -EBUSY, "second bind -> EBUSY");
    expect(guest_mem_page_size() == PAGE_BYTES, "page size 4096");
}

static uint8_t *reserve_window(void)
{
    expect(g_void_guest_base == 0, "runtime base unset before reserve");
    uint8_t *base = guest_mem_reserve(NULL, WINDOW_SPAN);
    expect(base != NULL, "reserve");
    expect(last_reserve_want == NULL, "reserve_va received NULL (the port picks the base)");
    expect(g_void_guest_base == (uintptr_t)base, "g_void_guest_base published after reserve");
    return base;
}

static void check_commit_sizes(uint8_t *base)
{
    expect_fail(guest_mem_commit(base, 0, GUEST_MEM_RW), EINVAL, "commit 0 -> EINVAL");
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0 && mapped_count == 1, "commit 1 page");
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0 && mapped_count == 0, "decommit 1 page");
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_RW) == 0 && mapped_count == 4, "commit 4 pages");
    clear_log();
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0 && call_count == 0, "overlapping commit is a no-op");
    expect(guest_mem_decommit(base, 4 * PAGE_BYTES) == 0 && mapped_count == 0, "decommit 4 pages");
}

static void check_commit_rolls_back(uint8_t *base)
{
    maps_until_failure = 2;
    expect_fail(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_RW), ENOMEM, "mid-range failure -> ENOMEM");
    maps_until_failure = NEVER;
    expect(mapped_count == 0, "rollback returns the fake's mapped count to 0");
    expect(guest_mem_commit(base, POOL_PAGES * PAGE_BYTES, GUEST_MEM_RW) == 0, "pool fully free after rollback");
    expect(guest_mem_decommit(base, POOL_PAGES * PAGE_BYTES) == 0, "decommit full pool");
    expect_fail(guest_mem_commit(base, (POOL_PAGES + 1) * PAGE_BYTES, GUEST_MEM_RW), ENOMEM, "pool exhaustion -> ENOMEM");
}

static void check_decommit_idempotent(uint8_t *base)
{
    clear_log();
    expect(guest_mem_decommit(base, 3 * PAGE_BYTES) == 0, "decommit of uncommitted range succeeds");
    expect(call_count == 0, "no port unmap for uncommitted pages");
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "commit for enoent case");
    unmap_result = -ENOENT;
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "port ENOENT ignored");
    unmap_result = 0;
    unmap_result = -EIO;
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "commit again");
    expect_fail(guest_mem_decommit(base, PAGE_BYTES), EIO, "other port errors propagate");
    unmap_result = 0;
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "cleanup");
    mapped_count = 0;
}

static void check_zero_after_recommit(uint8_t *base)
{
    clear_log();
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_RW) == 0, "commit");
    memset(base, PATTERN, 4 * PAGE_BYTES);
    expect(guest_mem_decommit(base, 4 * PAGE_BYTES) == 0, "decommit");
    expect(call_log[call_count - 1].kind == CALL_UNMAP, "port saw unmap_pages");
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_RW) == 0, "recommit");
    for (size_t index = 0; index < 4 * PAGE_BYTES; index++)
        expect(base[index] == 0, "every byte zero after recommit");
    expect(guest_mem_decommit(base, 4 * PAGE_BYTES) == 0, "cleanup");
}

static void check_reset(uint8_t *base)
{
    expect(guest_mem_commit(base, 2 * PAGE_BYTES, GUEST_MEM_RW) == 0, "commit");
    memset(base, PATTERN, 2 * PAGE_BYTES);
    clear_log();
    expect(guest_mem_reset(base, 2 * PAGE_BYTES) == 0, "reset");
    expect(call_count == 4, "reset makes 2 unmaps and 2 maps");
    expect(call_log[0].kind == CALL_UNMAP && call_log[1].kind == CALL_UNMAP, "unmap first");
    expect(call_log[2].kind == CALL_MAP && call_log[3].kind == CALL_MAP, "then map");
    expect(call_log[0].address == base && call_log[2].address == base, "same range");
    for (size_t index = 0; index < 2 * PAGE_BYTES; index++)
        expect(base[index] == 0, "zero after reset");
    expect(mapped_count == 2, "pages still committed after reset");
    maps_until_failure = 0;
    expect_fail(guest_mem_reset(base, 2 * PAGE_BYTES), ENOMEM, "reset recommit failure -> ENOMEM");
    maps_until_failure = NEVER;
    expect(mapped_count == 0, "range left decommitted");
    expect(guest_mem_decommit(base, 2 * PAGE_BYTES) == 0, "second decommit still succeeds");
}

static void check_recommit_keeps_contents(uint8_t *base)
{
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_RW) == 0, "commit 4 pages");
    memset(base, PATTERN, 4 * PAGE_BYTES);
    clear_log();
    expect(guest_mem_commit(base, 4 * PAGE_BYTES, GUEST_MEM_R) == 0, "recommit read-only");
    expect(call_count == 0 && mapped_count == 4, "recommit makes no port call");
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
    expect(call_count == 6 && mapped_count == 8, "exactly 6 new maps");
    expect(base[2 * PAGE_BYTES] == 0xCD && base[4 * PAGE_BYTES - 1] == 0xCD, "committed pages keep contents");
    expect(base[0] == 0 && base[2 * PAGE_BYTES - 1] == 0 && base[4 * PAGE_BYTES] == 0 && base[8 * PAGE_BYTES - 1] == 0,
           "new pages are zero");
    expect(guest_mem_decommit(base, 8 * PAGE_BYTES) == 0, "cleanup");
}

static void check_partial_failure_rolls_back_only_new(uint8_t *base)
{
    expect(guest_mem_commit(base, PAGE_BYTES, GUEST_MEM_RW) == 0, "pre-committed page");
    memset(base, 0xCD, PAGE_BYTES);
    maps_until_failure = 2;
    expect_fail(guest_mem_commit(base, 6 * PAGE_BYTES, GUEST_MEM_RW), ENOMEM, "third new page fails");
    maps_until_failure = NEVER;
    expect(mapped_count == 1 && base[0] == 0xCD, "only this call's pages rolled back");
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
    expect(mapped_count == 2, "two pages committed");
    expect(guest_mem_decommit(base, 2 * PAGE_BYTES) == 0, "cleanup");
    expect(guest_mem_map_file(base, PAGE_BYTES, descriptor, 100, GUEST_MEM_R, 0) == 0, "map_file at offset");
    expect(base[0] == (uint8_t)(100 % 251 + 1), "offset honoured");
    expect(guest_mem_decommit(base, PAGE_BYTES) == 0, "cleanup offset");
    close(descriptor);
    expect_fail(guest_mem_map_file(base, PAGE_BYTES, -1, 0, GUEST_MEM_R, 0), EBADF, "bad fd -> EBADF");
    expect(mapped_count == 0, "range decommitted after read error");
    expect_fail(guest_mem_map_file(base, PAGE_BYTES, 0, 0, GUEST_MEM_R, 1), EINVAL, "shared -> EINVAL");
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

int main(void)
{
    check_bind_and_order();
    uint8_t *base = reserve_window();
    check_commit_sizes(base);
    check_commit_rolls_back(base);
    check_decommit_idempotent(base);
    check_zero_after_recommit(base);
    check_reset(base);
    check_recommit_keeps_contents(base);
    check_partial_overlap_commit(base);
    check_partial_failure_rolls_back_only_new(base);
    check_map_file(base);
    check_rejections(base);
    check_release(base);
    puts("guest_mem_switch checks passed");
    return 0;
}
