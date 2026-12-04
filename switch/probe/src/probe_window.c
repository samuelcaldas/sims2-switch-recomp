/*
 * M2 spike probe NRO. Reports Horizon address-space facts and tries to map one
 * 4 KiB page at the candidate window base. Spike only, not playable. The
 * reserve_bookkeeping value is libnx list bookkeeping, NOT placement evidence.
 */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

#include "probe_format.h"

#define BOOT_MARKER "SIMS2_SWITCH_BOOT_OK"
#define LINE_CAPACITY 128
#define CANDIDATE_BASE 0x2000000000ull
#define CANDIDATE_RESERVE_SIZE 0x100000000ull
#define PROBE_PAGE_SIZE 0x1000ull

static void emit_line(const char *line)
{
    printf("%s\n", line);
    fflush(stdout);
    svcOutputDebugString(line, strlen(line));
}

static void emit_region(const char *name, InfoType base_type, InfoType size_type)
{
    u64 base = 0, size = 0;
    char line[LINE_CAPACITY];
    Result base_result = svcGetInfo(&base, base_type, CUR_PROCESS_HANDLE, 0);
    Result size_result = svcGetInfo(&size, size_type, CUR_PROCESS_HANDLE, 0);
    if (R_FAILED(base_result) || R_FAILED(size_result)) {
        snprintf(line, sizeof line, "PROBE %s=error 0x%x 0x%x", name, base_result, size_result);
        emit_line(line);
        return;
    }
    if (probe_format_region(line, sizeof line, name, base, size) == 0)
        snprintf(line, sizeof line, "PROBE %s=format_error", name);
    emit_line(line);
}

static void emit_number(const char *prefix, const char *format, uint64_t value)
{
    char line[LINE_CAPACITY];
    int prefix_length = snprintf(line, sizeof line, "%s", prefix);
    snprintf(line + prefix_length, sizeof line - prefix_length, format, value);
    emit_line(line);
}

static void emit_system_resource(void)
{
    u64 total = 0;
    Result result = svcGetInfo(&total, InfoType_SystemResourceSizeTotal, CUR_PROCESS_HANDLE, 0);
    if (R_FAILED(result))
        emit_number("PROBE system_resource_total_error=0x", "%" PRIx64, result);
    else
        emit_number("PROBE system_resource_total=", "%" PRIu64, total);
}

static int reserve_candidate(void)
{
    virtmemLock();
    VirtmemReservation *reservation =
        virtmemAddReservation((void *)CANDIDATE_BASE, CANDIDATE_RESERVE_SIZE);
    virtmemUnlock();
    return reservation != NULL;
}

static Result map_probe_page(void)
{
    Result result = svcMapPhysicalMemory((void *)CANDIDATE_BASE, PROBE_PAGE_SIZE);
    if (R_SUCCEEDED(result))
        svcUnmapPhysicalMemory((void *)CANDIDATE_BASE, PROBE_PAGE_SIZE);
    return result;
}

static void run_probe(void)
{
    emit_region("aslr", InfoType_AslrRegionAddress, InfoType_AslrRegionSize);
    emit_region("alias", InfoType_AliasRegionAddress, InfoType_AliasRegionSize);
    emit_system_resource();
    emit_number("PROBE applet_type=", "%" PRIu64, (uint64_t)appletGetAppletType());
    emit_line("PROBE candidate_base=0x2000000000");
    emit_number("PROBE reserve_bookkeeping=", "%" PRIu64, (uint64_t)reserve_candidate());
    emit_number("PROBE map_physical=0x", "%" PRIx64, (uint64_t)map_probe_page());
    emit_line("PROBE done");
    emit_line(BOOT_MARKER);
}

int main(void)
{
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    run_probe();
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
