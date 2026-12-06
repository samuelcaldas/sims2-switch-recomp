/* Link-time IPC buffer guard: keeps guest-window (code memory) addresses out of IPC buffers.
 *
 * switch/Makefile links the M3 NRO with --wrap=fsFileRead, --wrap=fsFileWrite and --wrap=svcSendSyncRequest:
 *  - fsFileRead/fsFileWrite move data that touches the window through one 64 KiB bounce (libnx's fsdev, newlib
 *    read/pread/write/pwrite, stdio and the zip reader all end here);
 *  - svcSendSyncRequest refuses, with the kernel's own InvalidCurrentMemory result and without sending, any
 *    request that still names the window in an A/B/W buffer. The client sees the same error either way; the
 *    server (fs_mitm in ams.mitm) never has to survive the failed receive.
 * Pure logic and the reasoning: switch_ipc_guard.h and docs/superpowers/specs/2026-12-06-fs-ipc-buffer-guard-design.md. */
#include <switch.h>

#include "guest_base.h"
#include "recomp_types.h"
#include "switch_ipc_guard.h"
#include "switch_ipc_guard_libnx.h"

_Static_assert(IPC_GUARD_RESULT_INVALID_CURRENT_MEMORY == MAKERESULT(Module_Kernel, 106),
               "0xD401 is the kernel's InvalidCurrentMemory");
_Static_assert(IPC_GUARD_RESULT_BAD_ARGUMENT == MAKERESULT(Module_Libnx, LibnxError_BadInput),
               "0x1759 is libnx's BadInput");

Result __real_fsFileRead(FsFile *file, s64 offset, void *buffer, u64 size, u32 option, u64 *bytes_read);
Result __real_fsFileWrite(FsFile *file, s64 offset, const void *buffer, u64 size, u32 option);
Result __real_svcSendSyncRequest(Handle session);

enum { CMIF_MAGIC = 0x49434653u /* "SFCI" */, CMIF_COMMAND_WORD = 2, DOMAIN_HEADER_WORDS = 4, UNKNOWN_COMMAND = 0xFFFFFFFFu };

struct file_read_context {
    FsFile *file;
    u32 option;
};

struct file_write_context {
    FsFile *file;
    u32 option;
};

static struct ipc_guard_stats guard_stats;
static uint8_t bounce[IPC_GUARD_BOUNCE_BYTES] __attribute__((aligned(0x1000)));
static Mutex bounce_lock;

/* Unset until the runtime reserves the window (guest_mem_reserve publishes g_void_guest_base); span 0 = no window. */
static struct ipc_guard_window guest_window(void)
{
    uintptr_t base = __atomic_load_n(&g_void_guest_base, __ATOMIC_RELAXED);
    return (struct ipc_guard_window){base, base != 0 ? (size_t)VOID_GUEST_SPAN : 0};
}

static int touches_window(const void *buffer, u64 size)
{
    struct ipc_guard_window window = guest_window();
    return ipc_guard_overlaps(&window, buffer, size);
}

static uint32_t read_through_service(void *context, int64_t offset, void *buffer, uint64_t length, uint64_t *transferred)
{
    const struct file_read_context *read = context;
    return __real_fsFileRead(read->file, offset, buffer, length, read->option, transferred);
}

static uint32_t write_through_service(void *context, int64_t offset, const void *buffer, uint64_t length)
{
    const struct file_write_context *write = context;
    return __real_fsFileWrite(write->file, offset, buffer, length, write->option);
}

Result __wrap_fsFileRead(FsFile *file, s64 offset, void *buffer, u64 size, u32 option, u64 *bytes_read)
{
    if (!touches_window(buffer, size))
        return __real_fsFileRead(file, offset, buffer, size, option, bytes_read);
    struct file_read_context context = {file, option};
    u64 transferred = 0;
    mutexLock(&bounce_lock);
    Result result = ipc_guard_read(read_through_service, &context, bounce, sizeof bounce, offset, buffer, size, &transferred);
    mutexUnlock(&bounce_lock);
    ipc_guard_note_bounced(&guard_stats, transferred);
    if (bytes_read != NULL)
        *bytes_read = transferred;
    return result;
}

Result __wrap_fsFileWrite(FsFile *file, s64 offset, const void *buffer, u64 size, u32 option)
{
    if (!touches_window(buffer, size))
        return __real_fsFileWrite(file, offset, buffer, size, option);
    struct file_write_context context = {file, option};
    mutexLock(&bounce_lock);
    Result result = ipc_guard_write(write_through_service, &context, bounce, sizeof bounce, offset, buffer, size);
    mutexUnlock(&bounce_lock);
    ipc_guard_note_bounced(&guard_stats, result == 0 ? size : 0);
    return result;
}

/* The CMIF command id of a request, for the first-refusal diagnostic: "SFCI" is word 0, or word 4 behind a
 * domain header. Only words the sender declared are read. */
static u32 command_id(const HipcParsedRequest *request)
{
    const u32 *words = request->data.data_words;
    u32 declared = request->meta.num_data_words;
    for (u32 start = 0; start <= DOMAIN_HEADER_WORDS; start += DOMAIN_HEADER_WORDS)
        if (start + CMIF_COMMAND_WORD < declared && words[start] == CMIF_MAGIC)
            return words[start + CMIF_COMMAND_WORD];
    return UNKNOWN_COMMAND;
}

static int names_window(const struct ipc_guard_window *window, const HipcBufferDescriptor *descriptors, u32 count, u32 command)
{
    for (u32 index = 0; index < count; index++) {
        const void *address = hipcGetBufferAddress(&descriptors[index]);
        size_t size = hipcGetBufferSize(&descriptors[index]);
        if (!ipc_guard_overlaps(window, address, size))
            continue;
        ipc_guard_note_refused(&guard_stats, command, (uintptr_t)address, size);
        return 1;
    }
    return 0;
}

/* A, B and W buffers are mapped into the server; X (pointer) buffers are copied by the kernel and stay allowed. */
static int request_names_window(const struct ipc_guard_window *window)
{
    HipcParsedRequest request = hipcParseRequest(armGetTls());
    u32 command = command_id(&request);
    return names_window(window, request.data.send_buffers, request.meta.num_send_buffers, command)
        || names_window(window, request.data.recv_buffers, request.meta.num_recv_buffers, command)
        || names_window(window, request.data.exch_buffers, request.meta.num_exch_buffers, command);
}

Result __wrap_svcSendSyncRequest(Handle session)
{
    struct ipc_guard_window window = guest_window();
    if (window.span != 0 && request_names_window(&window))
        return IPC_GUARD_RESULT_INVALID_CURRENT_MEMORY;
    return __real_svcSendSyncRequest(session);
}

size_t switch_ipc_guard_format(char *out, size_t capacity)
{
    return ipc_guard_format(out, capacity, &guard_stats, armGetSystemTick());
}
