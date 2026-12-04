/* Characterizes the guest VM API of android/host/memory.c on the build host
 * (x86_64 VOID_DESKTOP_TEST window, or ARM32 segmented under qemu-arm):
 * commit reads zero, protection faults, decommit zeroes and faults, release
 * faults, file views (read-only, shared and private writable) and heap page
 * release keep live data. memory.c is compiled into this file, as in
 * heap_check.c. Each check prints one line; any FAIL exits 1.
 * Driven by tools/check_guest_mem_routing.py. */
#define _GNU_SOURCE
#ifndef MEMORY_C
#define MEMORY_C "../host/memory.c"
#endif
#include MEMORY_C
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PROBE_SIZE (64u * 1024u)
#define FILE_SIZE (64u * 1024u)
#define FILE_BYTE 0x5Au
#define WRITTEN_BYTE 0xA5u
#define HEAP_BLOCK (1024u * 1024u)

recomp_machine_t g_m;
static uint32_t last_error;
void void_set_last_error(uint32_t e) { last_error = e; }
void void_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); printf("\n"); }
void void_fatal(const char *fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); printf("\nFATAL\n"); exit(3); }

static sigjmp_buf fault_jump;
static int failures;

static void on_fault(int signal_number) { siglongjmp(fault_jump, signal_number); }

static void expect(const char *what, int ok)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    failures += !ok;
}

/* 1 if reading (or writing) the guest byte faults. */
static int faults(uint32_t va, int write)
{
    volatile uint8_t *p = (volatile uint8_t *)GPTR(va);
    if (sigsetjmp(fault_jump, 1)) return 1;
    if (write) *p = WRITTEN_BYTE;
    else (void)*p;
    return 0;
}

static void commit_and_protect(void)
{
    uint32_t va = void_vm_alloc(0, PROBE_SIZE, MEM_RESERVE_, PAGE_READWRITE_);
    expect("reserve", va != 0);
    expect("reserved page faults", faults(va, 0));
    expect("commit", void_vm_alloc(va, GUEST_PAGE, MEM_COMMIT_, PAGE_READWRITE_) == va);
    expect("committed page reads zero", MEM8(va) == 0 && !faults(va, 1));
    uint32_t old = 0;
    expect("protect readonly", void_vm_protect(va, GUEST_PAGE, PAGE_READONLY_, &old) && old == PAGE_READWRITE_);
    expect("readonly write faults", faults(va, 1) && !faults(va, 0) && MEM8(va) == WRITTEN_BYTE);
    expect("protect noaccess", void_vm_protect(va, GUEST_PAGE, PAGE_NOACCESS_, &old) && old == PAGE_READONLY_);
    expect("noaccess read faults", faults(va, 0));
    expect("protect readwrite", void_vm_protect(va, GUEST_PAGE, PAGE_READWRITE_, &old) && old == PAGE_NOACCESS_);
    expect("data kept across protect", MEM8(va) == WRITTEN_BYTE);
    expect("decommit", void_vm_free(va, GUEST_PAGE, MEM_DECOMMIT_));
    expect("decommitted page faults", faults(va, 0));
    expect("recommit", void_vm_alloc(va, GUEST_PAGE, MEM_COMMIT_, PAGE_READWRITE_) == va);
    expect("recommitted page reads zero", MEM8(va) == 0);
    expect("release", void_vm_free(va, 0, MEM_RELEASE_));
    expect("released page faults", faults(va, 0));
    expect("released range reusable", void_vm_alloc(va, PROBE_SIZE, MEM_RESERVE_ | MEM_COMMIT_, PAGE_READWRITE_) == va);
    expect("reused range reads zero", MEM8(va) == 0);
    expect("release reused", void_vm_free(va, 0, MEM_RELEASE_));
}

static int probe_file(void)
{
    char path[] = "/tmp/guest_mem_routing_XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) return -1;
    unlink(path);
    static uint8_t bytes[FILE_SIZE];
    memset(bytes, FILE_BYTE, sizeof bytes);
    if (write(fd, bytes, sizeof bytes) != (ssize_t)sizeof bytes) { close(fd); return -1; }
    return fd;
}

static uint8_t file_byte(int fd)
{
    uint8_t value = 0;
    if (pread(fd, &value, 1, 0) != 1) return 0;
    return value;
}

static void file_views(void)
{
    int fd = probe_file();
    expect("probe file", fd >= 0);
    if (fd < 0) return;
    uint32_t view = void_vm_map_file(fd, 0, FILE_SIZE, 0, 0);
    expect("readonly view maps file bytes", view && MEM8(view) == FILE_BYTE && MEM8(view + FILE_SIZE - 1) == FILE_BYTE);
    expect("readonly view write faults", view && faults(view, 1));
    expect("unmap readonly view", void_vm_unmap_file(view));
    expect("unmapped view faults", faults(view, 0));
    view = void_vm_map_file(fd, 0, FILE_SIZE, 1, 1);
    expect("shared view writes reach file", view && !faults(view, 1) && file_byte(fd) == WRITTEN_BYTE);
    expect("unmap shared view", void_vm_unmap_file(view));
    view = void_vm_map_file(fd, 0, FILE_SIZE, 1, 0);
    expect("private view sees file", view && MEM8(view) == WRITTEN_BYTE);
    MEM8(view) = FILE_BYTE;
    expect("private view write stays private", MEM8(view) == FILE_BYTE && file_byte(fd) == WRITTEN_BYTE);
    expect("unmap private view", void_vm_unmap_file(view));
    view = void_vm_map_file(fd, 0, FILE_SIZE, 1, 1);
#if !VOID_GUEST_SEGMENTED
    /* As Win32 and the 16 KiB path: a view is not decommitted, only unmapped. */
    last_error = 0;
    int refused = view && !void_vm_free(view, GUEST_PAGE, MEM_DECOMMIT_);
    expect("view decommit refused", refused && last_error == ERROR_INVALID_ADDRESS_);
    expect("refused view decommit keeps view", refused && !faults(view, 1) && MEM8(view) == WRITTEN_BYTE &&
        file_byte(fd) == WRITTEN_BYTE);
#endif
    int decommitted = view && void_vm_free(view, GUEST_PAGE, MEM_DECOMMIT_);
    int recommitted = decommitted && void_vm_alloc(view, GUEST_PAGE, MEM_COMMIT_, PAGE_READWRITE_) == view;
    /* Informational: decommitting a file view has no Win32 equivalent. */
    printf("note: view decommit=%d recommit=%d reads %02X (file byte %02X)\n", decommitted, recommitted,
        recommitted ? MEM8(view) : 0u, file_byte(fd));
    if (view) void_vm_unmap_file(view);
    close(fd);
    expect("view of a closed file fails", !void_vm_map_file(fd, 0, FILE_SIZE, 0, 0));
    uint32_t after = void_vm_alloc(0, FILE_SIZE, MEM_RESERVE_ | MEM_COMMIT_, PAGE_READWRITE_);
    expect("range after a failed view is usable", after && !faults(after, 1) && void_vm_free(after, 0, MEM_RELEASE_));
}

static void heap_release(void)
{
    uint32_t heap = void_heap_create(0, 0);
    uint32_t big = void_heap_alloc(heap, HEAP_BLOCK, 0);
    uint32_t after = void_heap_alloc(heap, GUEST_PAGE, 0);
    expect("heap blocks", heap && big && after);
    memset(GPTR(big), WRITTEN_BYTE, HEAP_BLOCK);
    MEM8(after) = WRITTEN_BYTE;
    uint64_t footprint, peak, before, released;
    int count;
    void_heap_stats(&footprint, &peak, &count, &before);
    expect("heap free", void_heap_free(heap, big));
    void_heap_stats(&footprint, &peak, &count, &released);
    expect("freed large block returns pages", released > before);
    uint32_t again = void_heap_alloc(heap, HEAP_BLOCK, 0);
    int writable = again && !faults(again + HEAP_BLOCK / 2, 1);
    expect("released heap pages stay writable", writable);
    expect("neighbour block kept", MEM8(after) == WRITTEN_BYTE);
    expect("heap destroy", void_heap_destroy(heap));
}

int main(void)
{
    struct sigaction action = { 0 };
    action.sa_handler = on_fault;
    sigaction(SIGSEGV, &action, NULL);
    sigaction(SIGBUS, &action, NULL);
    if (!void_guest_reserve()) { printf("FAIL: guest window\n"); return 2; }
    commit_and_protect();
    file_views();
    heap_release();
    printf(failures ? "FAILED %d\n" : "PASS\n", failures);
    return failures ? 1 : 0;
}
