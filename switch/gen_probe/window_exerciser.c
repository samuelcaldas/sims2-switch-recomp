/* Window exerciser: accesses guest memory exactly the way generated code does
 * (ADDR() from recomp_types.h), so the Switch window self-test exercises the
 * real addressing path. Compiled with the generated-code flags. */
#ifndef RECOMP_GENERATED_CODE
#define RECOMP_GENERATED_CODE
#endif

#include "../../android/runtime/recomp_types.h"
#include "window_exerciser.h"

#define PATTERN_MULTIPLIER 31u
#define PATTERN_OFFSET 7u

static uint8_t pattern_byte(size_t index)
{
    return (uint8_t)(index * PATTERN_MULTIPLIER + PATTERN_OFFSET);
}

uint64_t window_exerciser_fill_and_sum(uintptr_t guest_va, size_t length)
{
    uint64_t sum = 0;
    for (size_t index = 0; index < length; index++)
        MEM8(guest_va + index) = pattern_byte(index);
    for (size_t index = 0; index < length; index++)
        sum += MEM8(guest_va + index);
    return sum;
}
