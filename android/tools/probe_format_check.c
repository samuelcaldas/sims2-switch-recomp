/* Host test for the Switch probe line formatter (switch/probe/src/probe_format.c). */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "probe_format.h"

#define GUARD_BYTE 0x5a

static void check_expected_line(void)
{
    char buffer[64];
    size_t written = probe_format_region(buffer, sizeof buffer, "aslr",
                                         0x8000000ull, 0xf8000000ull);
    assert(written == strlen("PROBE aslr=0x8000000+0xf8000000"));
    assert(strcmp(buffer, "PROBE aslr=0x8000000+0xf8000000") == 0);
}

static void check_capacity_too_small(void)
{
    char buffer[8 + 1];
    memset(buffer, GUARD_BYTE, sizeof buffer);
    assert(probe_format_region(buffer, 8, "aslr", 1, 2) == 0);
    assert((unsigned char)buffer[8] == GUARD_BYTE);
    assert(probe_format_region(buffer, 0, "aslr", 1, 2) == 0);
}

static void check_exact_capacity_boundary(void)
{
    char buffer[64];
    size_t needed = probe_format_region(buffer, sizeof buffer, "a", 1, 2);
    assert(needed > 0);
    assert(probe_format_region(buffer, needed, "a", 1, 2) == 0);
    assert(probe_format_region(buffer, needed + 1, "a", 1, 2) == needed);
}

static void check_invalid_input(void)
{
    char buffer[64];
    assert(probe_format_region(buffer, sizeof buffer, NULL, 1, 2) == 0);
    assert(probe_format_region(NULL, sizeof buffer, "aslr", 1, 2) == 0);
    assert(probe_format_region(buffer, sizeof buffer, "", 1, 2) == 0);
}

int main(void)
{
    check_expected_line();
    check_capacity_too_small();
    check_exact_capacity_boundary();
    check_invalid_input();
    puts("probe_format checks passed");
    return 0;
}
