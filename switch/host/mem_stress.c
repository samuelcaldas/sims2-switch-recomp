/* Emulator memory stress core (see mem_stress.h). Pure: the allocator is supplied by the caller. */
#include "mem_stress.h"

#include <stdlib.h>

#define BYTES_PER_MIB (1024u * 1024u)

uint32_t mem_stress_target_mib(const char *text)
{
    char *end = NULL;
    if (text == NULL)
        return MEM_STRESS_DEFAULT_MIB;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n')
        text++;
    if (*text < '0' || *text > '9')
        return MEM_STRESS_DEFAULT_MIB;
    unsigned long value = strtoul(text, &end, 10);
    if (value == 0)
        return MEM_STRESS_DEFAULT_MIB;
    return value > MEM_STRESS_MAX_MIB ? MEM_STRESS_MAX_MIB : (uint32_t)value;
}

static int usable(const struct mem_stress_ops *ops, uint32_t step_mib)
{
    return ops != NULL && ops->allocate != NULL && ops->release != NULL && step_mib != 0;
}

static void release_all(const struct mem_stress_ops *ops, const uint32_t *bases, uint32_t count)
{
    while (count > 0)
        ops->release(bases[--count], ops->context);
}

struct mem_stress_result mem_stress_run(const struct mem_stress_ops *ops, uint32_t target_mib, uint32_t step_mib)
{
    struct mem_stress_result result = { 0, 0, 1 };
    if (!usable(ops, step_mib))
        return result;
    uint32_t wanted = (target_mib + step_mib - 1) / step_mib;
    result.failed = 0;
    uint32_t *bases = calloc(wanted != 0 ? wanted : 1, sizeof *bases);
    if (bases == NULL) {
        result.failed = 1;
        return result;
    }
    while (result.steps < wanted) {
        uint32_t base = ops->allocate(step_mib * BYTES_PER_MIB, ops->context);
        if (base == 0) {
            result.failed = 1;
            break;
        }
        bases[result.steps++] = base;
    }
    result.reached_mib = result.steps * step_mib;
    if (ops->peak != NULL)
        ops->peak(&result, ops->context);
    release_all(ops, bases, result.steps);
    free(bases);
    return result;
}
