/* Host checks for the soak heartbeat: line format and loop behavior through fake deps. */
#include "heartbeat.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_CAPACITY 64u
#define LOG_CAPACITY 16u

static char emitted[LOG_CAPACITY][LINE_CAPACITY];
static unsigned emitted_count;
static unsigned sleep_count;
static uint32_t last_sleep_milliseconds;

static void require(int condition, const char *what)
{
    if (condition)
        return;
    fprintf(stderr, "FAILED: %s\n", what);
    exit(1);
}

static void fake_sleep(uint32_t milliseconds)
{
    sleep_count++;
    last_sleep_milliseconds = milliseconds;
    require(emitted_count == sleep_count, "one line is emitted before each sleep");
}

static void fake_emit(const char *line)
{
    require(emitted_count < LOG_CAPACITY, "log capacity");
    snprintf(emitted[emitted_count++], LINE_CAPACITY, "%s", line);
}

static void reset_fakes(void)
{
    emitted_count = 0;
    sleep_count = 0;
    last_sleep_milliseconds = 0;
}

static void check_format(void)
{
    char buffer[LINE_CAPACITY];
    require(heartbeat_format_line(buffer, sizeof buffer, 1) == 24, "length for sequence 1");
    require(strcmp(buffer, "SIMS2_SWITCH_HEARTBEAT 1") == 0, "sequence 1 text");
    heartbeat_format_line(buffer, sizeof buffer, UINT32_MAX);
    require(strcmp(buffer, "SIMS2_SWITCH_HEARTBEAT 4294967295") == 0, "max sequence text");
}

static void check_bad_arguments(void)
{
    char small[24];
    char guard[8] = "guard!!";
    require(heartbeat_format_line(NULL, 64, 1) == 0, "NULL buffer");
    require(heartbeat_format_line(small, sizeof small, 1) == 0, "capacity without room for terminator");
    require(heartbeat_format_line(guard, 0, 1) == 0, "zero capacity");
    require(strcmp(guard, "guard!!") == 0, "zero capacity leaves buffer untouched");
}

static void check_run(void)
{
    struct heartbeat_deps deps = {fake_sleep, fake_emit};
    reset_fakes();
    heartbeat_run(&deps, 3);
    require(emitted_count == 3 && sleep_count == 3, "three lines and three sleeps");
    require(last_sleep_milliseconds == 1000, "sleep interval is 1000 ms");
    require(strcmp(emitted[0], "SIMS2_SWITCH_HEARTBEAT 1") == 0, "first sequence");
    require(strcmp(emitted[1], "SIMS2_SWITCH_HEARTBEAT 2") == 0, "second sequence");
    require(strcmp(emitted[2], "SIMS2_SWITCH_HEARTBEAT 3") == 0, "third sequence");
    reset_fakes();
    heartbeat_run(&deps, 0);
    require(emitted_count == 0 && sleep_count == 0, "count 0 emits nothing");
}

int main(void)
{
    check_format();
    check_bad_arguments();
    check_run();
    puts("heartbeat checks passed");
    return 0;
}
