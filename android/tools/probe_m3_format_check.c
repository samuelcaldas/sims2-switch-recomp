/* Host test for the M3 probe line formatter (switch/probe_m3/src/probe_m3_format.c). */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "probe_m3_format.h"

#define GUARD_BYTE 0x5a

static void check_expected_lines(void)
{
    char buffer[64];
    size_t written = probe3_format_value(buffer, sizeof buffer, "sdmc_exe_size", 18662744);
    assert(strcmp(buffer, "PROBE3 sdmc_exe_size=18662744") == 0);
    assert(written == strlen(buffer));
    probe3_format_value(buffer, sizeof buffer, "sdmc_dll_size", -2);
    assert(strcmp(buffer, "PROBE3 sdmc_dll_size=-2") == 0);
    probe3_format_value(buffer, sizeof buffer, "x", INT64_MIN);
    assert(strcmp(buffer, "PROBE3 x=-9223372036854775808") == 0);
}

static void check_capacity_too_small(void)
{
    char buffer[40];
    memset(buffer, GUARD_BYTE, sizeof buffer);
    assert(probe3_format_value(buffer, 8, "sdmc_exe_size", 5) == 0);
    assert((unsigned char)buffer[8] == GUARD_BYTE);
    assert(probe3_format_value(buffer, 0, "k", 5) == 0);
}

static void check_exact_capacity_boundary(void)
{
    char buffer[32];
    size_t length = strlen("PROBE3 k=5");
    assert(probe3_format_value(buffer, length + 1, "k", 5) == length);
    assert(probe3_format_value(buffer, length, "k", 5) == 0);
}

static void check_invalid_input(void)
{
    char buffer[32];
    assert(probe3_format_value(buffer, sizeof buffer, NULL, 1) == 0);
    assert(probe3_format_value(NULL, 32, "k", 1) == 0);
    assert(probe3_format_value(buffer, sizeof buffer, "", 1) == 0);
}

int main(void)
{
    check_expected_lines();
    check_capacity_too_small();
    check_exact_capacity_boundary();
    check_invalid_input();
    puts("probe_m3_format checks passed");
    return 0;
}
