#ifndef SWITCH_HOST_MEM_STRESS_H
#define SWITCH_HOST_MEM_STRESS_H

#include <stdint.h>

/*
 * Emulator-only guest memory stress (E16). When userdata/mem_stress exists on the emulator SD card, the host asks the
 * guest allocator for memory in steps right after the modules are loaded (so the chunks holding the EXE and the DLL are
 * mapped as in the real game), reports how far it got, and frees everything before the game starts. It shows, without
 * playing for an hour, how much guest memory the backing pool really gives. Never put the flag on the console.
 */
#define MEM_STRESS_DEFAULT_MIB 1536u
#define MEM_STRESS_MAX_MIB 4096u
#define MEM_STRESS_STEP_MIB 4u

struct mem_stress_result {
    uint32_t steps;       /* allocations that succeeded */
    uint32_t reached_mib; /* steps * step_mib */
    int failed;           /* 1 when an allocation failed (or the arguments were unusable) before the target */
};

struct mem_stress_ops {
    uint32_t (*allocate)(uint32_t bytes, void *context); /* base of a committed range, 0 when it cannot be had */
    void (*release)(uint32_t base, void *context);
    /* Optional: called once at the peak, with every block still held (the caller logs the chunk map there). */
    void (*peak)(const struct mem_stress_result *so_far, void *context);
    void *context;
};

/* MiB to reach from the flag file text: a decimal count (clamped to MEM_STRESS_MAX_MIB); no number, 0 or NULL gives the default. */
uint32_t mem_stress_target_mib(const char *text);

/* Allocates step_mib blocks until target_mib is reached (it may overshoot by less than a step) or one fails, then releases
 * every block, last first. A target of 0 does nothing and is not a failure; NULL ops or a step of 0 is a failure. */
struct mem_stress_result mem_stress_run(const struct mem_stress_ops *ops, uint32_t target_mib, uint32_t step_mib);

#endif
