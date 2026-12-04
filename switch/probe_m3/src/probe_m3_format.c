#include "probe_m3_format.h"

#include <inttypes.h>
#include <stdio.h>

size_t probe3_format_value(char *buffer, size_t capacity, const char *key, int64_t value)
{
    if (buffer == NULL || capacity == 0 || key == NULL || key[0] == '\0')
        return 0;
    int written = snprintf(buffer, capacity, "PROBE3 %s=%" PRId64, key, value);
    if (written < 0 || (size_t)written >= capacity)
        return 0;
    return (size_t)written;
}
