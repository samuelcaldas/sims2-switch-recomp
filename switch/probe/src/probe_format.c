#include "probe_format.h"

#include <inttypes.h>
#include <stdio.h>

size_t probe_format_region(char *buffer, size_t capacity, const char *name,
                           uint64_t base, uint64_t size)
{
    if (buffer == NULL || name == NULL || name[0] == '\0' || capacity == 0)
        return 0;
    int needed = snprintf(buffer, capacity, "PROBE %s=0x%" PRIx64 "+0x%" PRIx64,
                          name, base, size);
    if (needed < 0 || (size_t)needed >= capacity) {
        buffer[0] = '\0';
        return 0;
    }
    return (size_t)needed;
}
