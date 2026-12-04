/*
 * M2b backing-primitive probe NRO. Reports every Horizon region and tries, inside the regions
 * actually reported, the candidate backing primitives (svcMapPhysicalMemory, svcMapMemory from
 * the heap). Spike only, not playable. Output lines are "PROBE2 <key>=<value>".
 */
#include <inttypes.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

#define LINE_CAPACITY 160
#define PAGE 0x1000ull
#define HEAP_BYTES 0x400000ull
#define MARKER "SIMS2_PROBE_BACKING_DONE"

static void emit(const char *line)
{
    printf("%s\n", line);
    fflush(stdout);
    svcOutputDebugString(line, strlen(line));
}

static void emit_info(const char *name, InfoType type)
{
    char line[LINE_CAPACITY];
    u64 value = 0;
    Result result = svcGetInfo(&value, type, CUR_PROCESS_HANDLE, 0);
    if (R_FAILED(result))
        snprintf(line, sizeof line, "PROBE2 %s=error 0x%x", name, (unsigned)result);
    else
        snprintf(line, sizeof line, "PROBE2 %s=0x%" PRIx64, name, value);
    emit(line);
}

static void emit_result(const char *name, uint64_t address, Result result)
{
    char line[LINE_CAPACITY];
    snprintf(line, sizeof line, "PROBE2 %s at 0x%" PRIx64 " rc=0x%x", name, address, (unsigned)result);
    emit(line);
}

static u64 info_value(InfoType type)
{
    u64 value = 0;
    svcGetInfo(&value, type, CUR_PROCESS_HANDLE, 0);
    return value;
}

static void emit_regions(void)
{
    emit_info("aslr_base", InfoType_AslrRegionAddress);
    emit_info("aslr_size", InfoType_AslrRegionSize);
    emit_info("alias_base", InfoType_AliasRegionAddress);
    emit_info("alias_size", InfoType_AliasRegionSize);
    emit_info("alias_extra", InfoType_AliasRegionExtraSize);
    emit_info("heap_base", InfoType_HeapRegionAddress);
    emit_info("heap_size", InfoType_HeapRegionSize);
    emit_info("stack_base", InfoType_StackRegionAddress);
    emit_info("stack_size", InfoType_StackRegionSize);
    emit_info("total_memory", InfoType_TotalMemorySize);
    emit_info("used_memory", InfoType_UsedMemorySize);
    emit_info("system_resource_total", InfoType_SystemResourceSizeTotal);
    emit_info("system_resource_used", InfoType_SystemResourceSizeUsed);
    emit_info("is_application", InfoType_IsApplication);
}

static void try_map_physical(const char *name, uint64_t address)
{
    Result result = svcMapPhysicalMemory((void *)address, PAGE);
    emit_result(name, address, result);
    if (R_FAILED(result))
        return;
    volatile uint8_t *page = (volatile uint8_t *)address;
    char line[LINE_CAPACITY];
    uint8_t before = page[0];
    page[0] = 0x5a;
    snprintf(line, sizeof line, "PROBE2 map_physical readback before=%u after=%u", before, page[0]);
    emit(line);
    emit_result("unmap_physical", address, svcUnmapPhysicalMemory((void *)address, PAGE));
}

static void probe_map_physical(void)
{
    u64 alias_base = info_value(InfoType_AliasRegionAddress);
    u64 alias_size = info_value(InfoType_AliasRegionSize);
    try_map_physical("map_physical alias_base", alias_base);
    try_map_physical("map_physical alias_mid", alias_base + alias_size / 2);
    try_map_physical("map_physical alias_last", alias_base + alias_size - PAGE);
    u64 heap_base = info_value(InfoType_HeapRegionAddress);
    u64 heap_size = info_value(InfoType_HeapRegionSize);
    try_map_physical("map_physical heap_far", heap_base + heap_size - PAGE);
    u64 stack_base = info_value(InfoType_StackRegionAddress);
    try_map_physical("map_physical stack_base", stack_base);
    u64 aslr_base = info_value(InfoType_AslrRegionAddress);
    try_map_physical("map_physical aslr_base", aslr_base);
}

static void try_map_memory(const char *name, uint64_t destination, void *source)
{
    Result result = svcMapMemory((void *)destination, source, PAGE);
    emit_result(name, destination, result);
    if (R_FAILED(result))
        return;
    volatile uint8_t *page = (volatile uint8_t *)destination;
    char line[LINE_CAPACITY];
    uint8_t before = page[0];
    page[0] = 0x5a;
    snprintf(line, sizeof line, "PROBE2 map_memory readback before=%u after=%u", before, page[0]);
    emit(line);
    emit_result("unmap_memory", destination, svcUnmapMemory((void *)destination, source, PAGE));
}

static void probe_map_memory(void)
{
    /* Do not resize the heap: libnx and newlib live in it. Borrow one page of a malloc block. */
    uint8_t *block = aligned_alloc(PAGE, 3 * PAGE);
    if (block == NULL) {
        emit("PROBE2 map_memory source alloc failed");
        return;
    }
    void *source = block + PAGE;
    u64 alias_base = info_value(InfoType_AliasRegionAddress);
    u64 alias_size = info_value(InfoType_AliasRegionSize);
    u64 stack_base = info_value(InfoType_StackRegionAddress);
    u64 stack_size = info_value(InfoType_StackRegionSize);
    u64 aslr_base = info_value(InfoType_AslrRegionAddress);
    virtmemLock();
    void *free_stack = virtmemFindStack(PAGE, PAGE);
    void *free_aslr = virtmemFindAslr(PAGE, PAGE);
    virtmemUnlock();
    try_map_memory("map_memory heap->stack_free", (uint64_t)free_stack, source);
    try_map_memory("map_memory heap->stack_last", stack_base + stack_size - PAGE, source);
    try_map_memory("map_memory heap->aslr_free", (uint64_t)free_aslr, source);
    try_map_memory("map_memory heap->alias_base", alias_base, source);
    try_map_memory("map_memory heap->alias_last", alias_base + alias_size - PAGE, source);
    try_map_memory("map_memory heap->aslr_after_stack", stack_base + stack_size + 0x10000000ull, source);
    (void)aslr_base;
    free(block);
}

static void emit_hint(const char *name, unsigned number)
{
    char line[LINE_CAPACITY];
    snprintf(line, sizeof line, "PROBE2 hint_%s svc=0x%x hinted=%d", name, number, (int)envIsSyscallHinted(number));
    emit(line);
}

/* Same sequence as libnx jit.c JitType_CodeMemory, but at the window ends (4 GiB span). */
static void try_code_memory(const char *name, uint64_t destination, void *source)
{
    Handle handle = INVALID_HANDLE;
    Result result = svcCreateCodeMemory(&handle, source, PAGE);
    emit_result("create_code_memory", (uint64_t)source, result);
    if (R_FAILED(result))
        return;
    result = svcControlCodeMemory(handle, CodeMapOperation_MapOwner, (void *)destination, PAGE, Perm_Rw);
    emit_result(name, destination, result);
    if (R_SUCCEEDED(result)) {
        volatile uint8_t *page = (volatile uint8_t *)destination;
        char line[LINE_CAPACITY];
        uint8_t before = page[0];
        page[0] = 0x6b;
        snprintf(line, sizeof line, "PROBE2 code_memory readback before=%u after=%u source=%u",
                 before, page[0], ((volatile uint8_t *)source)[0]);
        emit(line);
        emit_result("code_memory unmap_owner", destination,
                    svcControlCodeMemory(handle, CodeMapOperation_UnmapOwner, (void *)destination, PAGE, 0));
    }
    svcCloseHandle(handle);
}

static void probe_code_memory(void)
{
    emit_hint("create_code_memory", 0x4B);
    emit_hint("control_code_memory", 0x4C);
    if (!envIsSyscallHinted(0x4B) || !envIsSyscallHinted(0x4C)) {
        emit("PROBE2 code_memory skipped: svc not hinted");
        return;
    }
    uint8_t *block = aligned_alloc(PAGE, 3 * PAGE);
    if (block == NULL)
        return;
    void *source = block + PAGE;
    virtmemLock();
    void *window = virtmemFindAslr(0x100000000ull, 0x10000);
    virtmemUnlock();
    try_code_memory("code_memory MapOwner window_base", (uint64_t)window, source);
    try_code_memory("code_memory MapOwner window_end", (uint64_t)window + 0x100000000ull - PAGE, source);
    try_code_memory("code_memory MapOwner window_base again", (uint64_t)window, source);
    free(block);
}

static void probe_transfer_memory(void)
{
    emit_hint("map_transfer_memory", 0x51);
    uint8_t *block = aligned_alloc(PAGE, 3 * PAGE);
    if (block == NULL)
        return;
    void *source = block + PAGE;
    Handle handle = INVALID_HANDLE;
    Result result = svcCreateTransferMemory(&handle, source, PAGE, Perm_Rw);
    emit_result("create_transfer_memory", (uint64_t)source, result);
    if (R_SUCCEEDED(result)) {
        virtmemLock();
        void *window = virtmemFindAslr(0x100000000ull, 0x10000);
        virtmemUnlock();
        emit_result("map_transfer_memory window_base", (uint64_t)window,
                    svcMapTransferMemory(handle, window, PAGE, Perm_Rw));
        svcCloseHandle(handle);
    }
    free(block);
}

static void probe_libnx_virtmem(void)
{
    char line[LINE_CAPACITY];
    virtmemLock();
    void *aslr = virtmemFindAslr(0x100000000ull, 0x10000);
    void *stack = virtmemFindStack(0x100000, 0x10000);
    virtmemUnlock();
    snprintf(line, sizeof line, "PROBE2 virtmem find_aslr_4g=%p find_stack_1m=%p", aslr, stack);
    emit(line);
}

int main(void)
{
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    emit_regions();
    probe_libnx_virtmem();
    probe_map_physical();
    probe_map_memory();
    probe_code_memory();
    probe_transfer_memory();
    emit(MARKER);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
