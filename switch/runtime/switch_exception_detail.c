#include "switch_exception_detail.h"

#include <stdio.h>

#define GUEST_WINDOW_BYTES 0x100000000ull   /* the 4 GiB guest address space */

static int inside_guest_window(const struct switch_exception_facts *facts)
{
    return facts->guest_base != 0 && facts->fault_address >= facts->guest_base &&
           facts->fault_address - facts->guest_base < GUEST_WINDOW_BYTES;
}

size_t switch_exception_detail(char *buffer, size_t capacity, const struct switch_exception_facts *facts)
{
    char guest[16] = "none";
    if (buffer == NULL || capacity == 0 || facts == NULL)
        return 0;
    if (inside_guest_window(facts))
        snprintf(guest, sizeof guest, "0x%08llx", (unsigned long long)(facts->fault_address - facts->guest_base));
    int length = snprintf(buffer, capacity,
                          "desc=0x%x esr=0x%x pc=0x%llx far=0x%llx guest=%s lr=0x%llx sp=0x%llx fp=0x%llx base=0x%llx",
                          (unsigned)facts->description, (unsigned)facts->syndrome, (unsigned long long)facts->pc,
                          (unsigned long long)facts->fault_address, guest, (unsigned long long)facts->lr,
                          (unsigned long long)facts->sp, (unsigned long long)facts->fp,
                          (unsigned long long)facts->module_base);
    if (length >= 0 && (size_t)length < capacity)
        return (size_t)length;
    buffer[0] = '\0';
    return 0;
}
