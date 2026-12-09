/* Emulator-only guest memory stress, Switch side (E16). The stepping and the report logic are switch/host/mem_stress.c. */
#include <stdio.h>
#include <string.h>

#include "guest_mem_switch.h"
#include "host.h"
#include "mem_stress.h"
#include "switch_hooks.h"

#define STRESS_FLAG_FILE "mem_stress"
#define STRESS_PATH_CAPACITY 1100
#define STRESS_TEXT_CAPACITY 32
#define STRESS_MAP_CAPACITY 160
#define STRESS_ALLOC_RESERVE_COMMIT 0x3000u /* MEM_COMMIT | MEM_RESERVE */
#define STRESS_PAGE_READWRITE 0x04u
#define STRESS_FREE_RELEASE 0x8000u         /* MEM_RELEASE */

static uint32_t stress_allocate(uint32_t bytes, void *context)
{
    (void)context;
    return void_vm_alloc(0, bytes, STRESS_ALLOC_RESERVE_COMMIT, STRESS_PAGE_READWRITE);
}

static void stress_release(uint32_t base, void *context)
{
    (void)context;
    void_vm_free(base, 0, STRESS_FREE_RELEASE);
}

static void stress_peak(const struct mem_stress_result *so_far, void *context)
{
    char map[STRESS_MAP_CAPACITY];
    (void)context;
    guest_mem_switch_describe(map, sizeof map);
    void_log("[mem-stress] peak %u MiB in %u steps; mapped chunks: %s", so_far->reached_mib, so_far->steps, map);
}

/* The flag file text, or 0 when there is no flag. */
static int read_flag(const char *data_root, char *text, size_t capacity)
{
    char path[STRESS_PATH_CAPACITY];
    snprintf(path, sizeof path, "%s/" STRESS_FLAG_FILE, data_root);
    FILE *flag = fopen(path, "r");
    if (flag == NULL)
        return 0;
    size_t length = fread(text, 1, capacity - 1, flag);
    fclose(flag);
    text[length] = '\0';
    return 1;
}

void switch_mem_stress(const char *data_root)
{
    char text[STRESS_TEXT_CAPACITY];
    char marker[96];
    if (!read_flag(data_root, text, sizeof text))
        return;
    uint32_t target = mem_stress_target_mib(text);
    struct mem_stress_ops ops = { stress_allocate, stress_release, stress_peak, NULL };
    void_log("[mem-stress] flag found: asking the guest allocator for %u MiB in %u MiB steps", target, MEM_STRESS_STEP_MIB);
    struct mem_stress_result result = mem_stress_run(&ops, target, MEM_STRESS_STEP_MIB);
    snprintf(marker, sizeof marker, "SIMS2_SWITCH_MEM_STRESS target=%u reached=%u steps=%u failed=%d",
             target, result.reached_mib, result.steps, result.failed);
    void_log("[mem-stress] %s", marker);
    switch_log_line(marker);
}
