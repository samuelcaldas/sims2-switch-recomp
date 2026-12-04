/* Host check for switch/runtime/switch_trace.c (bring-up trace and progress record). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "switch_trace.h"

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); exit(1); } } while (0)

static char last[256];
static unsigned emitted;

static void capture(const char *line)
{
    snprintf(last, sizeof last, "%s", line);
    emitted++;
}

static void check_line_and_progress(void)
{
    char buffer[128];
    CHECK(switch_trace_progress(buffer, sizeof buffer) == 0);
    switch_trace("mapview-args", "h=%08X", 0x1234u);
    CHECK(strcmp(last, "SIMS2_SWITCH_TRACE mapview-args h=00001234") == 0);
    CHECK(switch_trace_progress(buffer, sizeof buffer) > 0);
    CHECK(strcmp(buffer, "SIMS2_SWITCH_PROGRESS point=mapview-args count=1") == 0);
    CHECK(switch_trace_progress(buffer, sizeof buffer) == 0);
    switch_trace("pread", "n=%d", 1);
    CHECK(switch_trace_progress(buffer, sizeof buffer) > 0);
    CHECK(strcmp(buffer, "SIMS2_SWITCH_PROGRESS point=pread count=2") == 0);
}

static void check_budget(void)
{
    char buffer[128];
    switch_trace_reset_for_test();
    emitted = 0;
    for (unsigned index = 0; index < TRACE_LINE_BUDGET + 50u; index++)
        switch_trace("loop", "i=%u", index);
    CHECK(emitted == TRACE_LINE_BUDGET);
    CHECK(switch_trace_progress(buffer, sizeof buffer) > 0);
    CHECK(strstr(buffer, "count=450") != NULL);
    CHECK(switch_trace_progress(buffer, 8) == 0);
}

int main(void)
{
    static const struct milestone_sink sink = {capture};
    switch_trace_bind(&sink);
    switch_trace_reset_for_test();
    check_line_and_progress();
    check_budget();
    puts("switch_trace checks passed");
    return 0;
}
