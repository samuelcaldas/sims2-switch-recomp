/*
 * Host-runtime stubs for the M2 full link. They stand in for android/host (core.c), which M3 replaces
 * with a real Switch host; they are not a fork of it. M2 never executes generated code, so every
 * function traps through svcBreak and every global is zero data of the type the runtime header declares.
 * Fix the generated references here, never in generated/. libm (sin cos tan atan2 pow log frexp ldexp),
 * memcpy, memset and setjmp come from newlib and libgcc, not from here.
 */
#include <switch.h>

#include "recomp_types.h"

/* Machine state and x87 window (android/host/core.c). */
VOID_HIDDEN recomp_machine_t g_m;
VOID_HIDDEN x87_window_t g_x87;
uint16_t g_fpu_sw, g_fpu_tw = 0xffff;    /* the lifter of 0.7-dev keeps the x87 status and tag words */
unsigned g_fpu_top_bias;
VOID_HIDDEN int g_fp_bias;

/* Indirect-call trace ring (android/host/core.c). */
VOID_HIDDEN uint32_t g_icall_trace[ICALL_TRACE_SIZE], g_icall_from[ICALL_TRACE_SIZE];
VOID_HIDDEN uint32_t g_icall_trace_idx, g_icall_count;

VOID_HIDDEN void (*recomp_yield_hook)(void);

/* MMX registers and segment registers (android/host/core.c). */
VOID_HIDDEN uint64_t g_mm[8];
VOID_HIDDEN uint16_t g_seg_cs, g_seg_ds, g_seg_es, g_seg_fs, g_seg_gs, g_seg_ss;

static void trap_never_reached(void)
{
    svcBreak(BreakReason_Panic, 0, 0);
    __builtin_unreachable();
}

void void_lift_trap(uint32_t address, const char *instruction)
{
    (void)address;
    (void)instruction;
    trap_never_reached();
}

recomp_func_t void_resolve(uint32_t address)
{
    (void)address;
    trap_never_reached();
}

void (void_fpu_remainder)(uint32_t address, int nearest)
{
    (void)address;
    (void)nearest;
    trap_never_reached();
}

void void_cpuid(uint32_t leaf, uint32_t subleaf)
{
    (void)leaf;
    (void)subleaf;
    trap_never_reached();
}

uint64_t void_rdtsc(void)
{
    trap_never_reached();
}

void recomp_eh_push(recomp_ehframe_t *frame)
{
    (void)frame;
    trap_never_reached();
}

void recomp_eh_pop(recomp_ehframe_t *frame)
{
    (void)frame;
    trap_never_reached();
}

/* The probe has no guest memory map to check an x87 environment image against. */
int void_lift32_span(uintptr_t memory, unsigned bytes, unsigned write, uint32_t pc)
{ (void)memory; (void)bytes; (void)write; (void)pc; return 0; }
