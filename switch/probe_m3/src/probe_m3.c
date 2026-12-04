/*
 * M3 probe NRO: SD card access, code-memory handle limit, 2 MiB chunk mapping, thread stacks,
 * TLS and path behaviour under the real M3 flags (-mtp=soft). Spike only, not playable.
 * Output lines are "PROBE3 <key>=<value>". Game files are only stat'ed or listed, never opened.
 */
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <switch.h>

#include "probe_m3_format.h"

#define PAGE 0x1000ull
#define CHUNK 0x200000ull
#define MAX_HANDLES 8192u
#define HANDLE_BUFFER_BYTES (MAX_HANDLES * PAGE)
#define LINE_CAPACITY 96
#define PATH_CAPACITY 256
#define BIG_STACK (32ull << 20)
#define FRAME_BYTES 0x10000u
#define FRAME_LIMIT_MIB 31
#define NULL_STACK_BYTES (64ull << 20)
#define GAME_DIR "sdmc:/switch/sims2/game"
#define EXE_RELATIVE "EP9/TSBin/Sims2EP9.exe"
#define DLL_RELATIVE "EP9/TSBin/ijl15.dll"
#define TSBIN_RELATIVE "EP9/TSBin"
#define USERDATA_DIR "sdmc:/switch/sims2/userdata"
#define PROBE_FILE "probe_m3.tmp"

static __thread int tls_slot;

/* Not declared by the devkitA64 headers; weak so a missing symbol reports bit 0 clear, not a link error. */
extern int pthread_setname_np(pthread_t thread, const char *name) __attribute__((weak));

static void emit(const char *line)
{
    printf("%s\n", line);
    fflush(stdout);
    svcOutputDebugString(line, strlen(line));
}

static void emit_value(const char *key, int64_t value)
{
    char line[LINE_CAPACITY];
    if (probe3_format_value(line, sizeof line, key, value) == 0)
        return;
    emit(line);
}

static int64_t stat_size(const char *path)
{
    struct stat info;
    if (stat(path, &info) != 0)
        return -(int64_t)errno;
    return (int64_t)info.st_size;
}

static int64_t join_stat(const char *base, const char *relative)
{
    char path[PATH_CAPACITY];
    snprintf(path, sizeof path, "%s/%s", base, relative);
    return stat_size(path);
}

static int64_t count_entries(const char *path)
{
    DIR *directory = opendir(path);
    if (directory == NULL)
        return -(int64_t)errno;
    int64_t count = 0;
    while (readdir(directory) != NULL)
        count++;
    closedir(directory);
    return count;
}

static int64_t write_one_byte(const char *relative)
{
    char path[PATH_CAPACITY];
    snprintf(path, sizeof path, "%s/%s", USERDATA_DIR, relative);
    FILE *file = fopen(path, "wb");
    if (file == NULL)
        return -(int64_t)errno;
    int stored = fputc(0x5a, file);
    int closed = fclose(file);
    remove(path);
    return (stored == EOF || closed != 0) ? -(int64_t)EIO : 0;
}

static void probe_sdmc(void)
{
    emit_value("sdmc_exe_size", join_stat(GAME_DIR, EXE_RELATIVE));
    emit_value("sdmc_dll_size", stat_size(GAME_DIR "/" DLL_RELATIVE));
    emit_value("userdata_writable", write_one_byte(PROBE_FILE) == 0);
    char directory[PATH_CAPACITY];
    snprintf(directory, sizeof directory, "%s/%s", GAME_DIR, TSBIN_RELATIVE);
    emit_value("sdmc_opendir", count_entries(directory));
    emit_value("sdmc_join_stat", join_stat(GAME_DIR, DLL_RELATIVE) >= 0 ? 0 : -ENOENT);
    emit_value("sdmc_fopen_write", write_one_byte("nested_probe.tmp"));
}

static void close_handles(Handle *handles, unsigned count)
{
    for (unsigned index = 0; index < count; index++)
        svcCloseHandle(handles[index]);
}

static void probe_handle_limit(void)
{
    uint8_t *buffer = aligned_alloc(PAGE, HANDLE_BUFFER_BYTES);
    Handle *handles = calloc(MAX_HANDLES, sizeof *handles);
    if (buffer == NULL || handles == NULL) {
        emit_value("code_memory_handles", -ENOMEM);
        emit_value("code_memory_first_fail", -ENOMEM);
        free(buffer);
        free(handles);
        return;
    }
    Result result = 0;
    unsigned count = 0;
    while (count < MAX_HANDLES && R_SUCCEEDED(result)) {
        result = svcCreateCodeMemory(&handles[count], buffer + count * PAGE, PAGE);
        count += R_SUCCEEDED(result) ? 1u : 0u;
    }
    close_handles(handles, count);
    emit_value("code_memory_handles", count);
    emit_value("code_memory_first_fail", (int64_t)result);
    free(buffer);
    free(handles);
}

static Result touch_every_page(volatile uint8_t *base)
{
    for (uint64_t offset = 0; offset < CHUNK; offset += PAGE)
        base[offset] = (uint8_t)(offset / PAGE + 1);
    for (uint64_t offset = 0; offset < CHUNK; offset += PAGE)
        if (base[offset] != (uint8_t)(offset / PAGE + 1))
            return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    return 0;
}

static Result map_and_touch(Handle handle, void *destination)
{
    Result result = svcControlCodeMemory(handle, CodeMapOperation_MapOwner, destination, CHUNK, Perm_Rw);
    if (R_FAILED(result))
        return result;
    Result touched = touch_every_page(destination);
    Result unmapped = svcControlCodeMemory(handle, CodeMapOperation_UnmapOwner, destination, CHUNK, 0);
    return R_FAILED(touched) ? touched : unmapped;
}

static Result create_chunk(Handle *handle, void *source)
{
    if (source == NULL)
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    return svcCreateCodeMemory(handle, source, CHUNK);
}

static void probe_chunk_map(void)
{
    void *source = aligned_alloc(CHUNK, CHUNK);
    virtmemLock();
    uintptr_t region = (uintptr_t)virtmemFindAslr(2 * CHUNK, 0);
    virtmemUnlock();
    uintptr_t destination = (region + CHUNK - 1) & ~(uintptr_t)(CHUNK - 1);
    char line[LINE_CAPACITY];
    snprintf(line, sizeof line, "PROBE3 chunk_source=%p destination=%p", source, (void *)destination);
    emit(line);
    Handle handle = INVALID_HANDLE;
    Result result = create_chunk(&handle, source);
    if (R_SUCCEEDED(result) && region == 0)
        result = MAKERESULT(Module_Libnx, LibnxError_NotFound);
    if (R_SUCCEEDED(result))
        result = map_and_touch(handle, (void *)destination);
    if (handle != INVALID_HANDLE)
        svcCloseHandle(handle);
    emit_value("chunk_map", (int64_t)result);
    free(source);
}

static unsigned recurse_stack(unsigned mib_left)
{
    volatile char frame[FRAME_BYTES];
    frame[0] = (char)mib_left;
    frame[FRAME_BYTES - 1] = frame[0];
    if (mib_left == 0)
        return 0;
    unsigned deeper = recurse_stack(mib_left - 1);
    return deeper + 1 + (unsigned)(frame[FRAME_BYTES - 1] - frame[0]);
}

static void *deep_thread(void *argument)
{
    (void)argument;
    /* 16 frames of 64 KiB make 1 MiB, so MiB reached = frames / 16. */
    return (void *)(uintptr_t)(recurse_stack(FRAME_LIMIT_MIB * 16) / 16);
}

static int64_t probe_pthread_stack(void)
{
    pthread_attr_t attributes;
    pthread_t thread;
    void *reached = NULL;
    pthread_attr_init(&attributes);
    int result = pthread_attr_setstacksize(&attributes, BIG_STACK);
    if (result == 0)
        result = pthread_create(&thread, &attributes, deep_thread, NULL);
    pthread_attr_destroy(&attributes);
    if (result != 0)
        return -(int64_t)result;
    pthread_join(thread, &reached);
    return (int64_t)(uintptr_t)reached;
}

static void *tls_pthread_entry(void *argument)
{
    (void)argument;
    tls_slot = 1234;
    return (void *)(uintptr_t)tls_slot;
}

static int64_t probe_tls_pthread(void)
{
    pthread_t thread;
    void *value = NULL;
    int result = pthread_create(&thread, NULL, tls_pthread_entry, NULL);
    if (result != 0)
        return -(int64_t)result;
    pthread_join(thread, &value);
    return (int64_t)(uintptr_t)value;
}

static struct {
    int tls_value;
    size_t stack_size;
} native_report;

static void native_thread_entry(void *argument)
{
    (void)argument;
    tls_slot = 4321;
    native_report.tls_value = tls_slot;
    native_report.stack_size = threadGetSelf()->stack_sz;
}

static Result run_native_thread(void)
{
    Thread thread;
    Result result = threadCreate(&thread, native_thread_entry, NULL, NULL, NULL_STACK_BYTES, 0x2c, -2);
    if (R_SUCCEEDED(result))
        result = threadStart(&thread);
    if (R_SUCCEEDED(result))
        result = threadWaitForExit(&thread);
    if (R_SUCCEEDED(result))
        result = threadClose(&thread);
    return result;
}

static int symbol_bit(int result, int bit)
{
    return result == 0 ? 1 << bit : 0;
}

static int64_t probe_pthread_symbols(void)
{
    pthread_attr_t attributes;
    clockid_t clock = 0;
    pthread_attr_init(&attributes);
    int mask = symbol_bit(pthread_setname_np ? pthread_setname_np(pthread_self(), "probe_m3") : -1, 0);
    mask |= symbol_bit(pthread_getcpuclockid(pthread_self(), &clock), 1);
    mask |= symbol_bit(pthread_attr_setstacksize(&attributes, BIG_STACK), 2);
    pthread_attr_destroy(&attributes);
    return mask;
}

static void probe_threads(void)
{
    emit_value("pthread_stack_depth_mib", probe_pthread_stack());
    emit_value("tls_pthread", probe_tls_pthread());
    Result result = run_native_thread();
    emit_value("tls_libnx", native_report.tls_value);
    emit_value("thread_null_stack_rc", (int64_t)result);
    emit_value("thread_null_stack_sz", (int64_t)native_report.stack_size);
    emit_value("pthread_symbols", probe_pthread_symbols());
}

int main(void)
{
    emit("SIMS2_PROBE_M3_START");
    probe_sdmc();
    probe_handle_limit();
    probe_chunk_map();
    probe_threads();
    emit("PROBE3 done");
    emit("SIMS2_SWITCH_BOOT_OK");
    for (;;)
        svcSleepThread(1000000000ll);
}
