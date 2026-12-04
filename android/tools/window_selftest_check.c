/* Host checks for the window self-test, driven through a fake svc_port and a fake exerciser.
 * Each scenario runs in a forked child because the backend binds once per process. */
#include "window_selftest.h"
#include "guest_base.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define PAGE_BYTES 4096u
#define TEST_BYTES (4u * PAGE_BYTES)
#define LOG_CAPACITY 64u
#define LINE_CAPACITY 8u

struct scenario {
    const char *stage;       /* expected failing stage name, NULL for full success */
    const char *last_call;   /* kind of the last call that must appear in the log */
    int last_ordinal;        /* 1-based ordinal of that kind */
    const char *fail_kind;   /* port call kind to fail, NULL for none */
    int fail_ordinal;
    int wrong_fill_ordinal;  /* fill call that returns a wrong sum */
    int dirty_map_ordinal;   /* map call that dirties the previous page */
    int null_port;
};

static const char *const SUCCESS_LOG[] = {
    "prepare", "reserve", "map", "map", "map", "map", "fill", "unmap", "unmap", "unmap", "unmap",
    "map", "map", "map", "map", "fill", "unmap", "unmap", "unmap", "unmap",
    "map", "map", "map", "map", "unmap", "unmap", "unmap", "unmap", "release",
};
#define SUCCESS_LENGTH (sizeof SUCCESS_LOG / sizeof SUCCESS_LOG[0])

static const struct scenario *active;
static const char *call_log[LOG_CAPACITY];
static size_t call_count;
static char lines[LINE_CAPACITY][96];
static size_t line_count;
static uint8_t *window;
static void *reserve_want = (void *)1;

static void expect(int condition, const char *what)
{
    if (condition)
        return;
    fprintf(stderr, "FAIL: %s (%s)\n", what, active->stage ? active->stage : "success");
    _exit(1);
}

static int next_ordinal(const char *kind)
{
    expect(call_count < LOG_CAPACITY, "call log capacity");
    call_log[call_count++] = kind;
    int seen = 0;
    for (size_t index = 0; index < call_count; index++)
        seen += strcmp(call_log[index], kind) == 0;
    return seen;
}

static int injected(const char *kind, int ordinal)
{
    return active->fail_kind && strcmp(active->fail_kind, kind) == 0 && active->fail_ordinal == ordinal;
}

static int fake_reserve(void *want, size_t span, void **out_base)
{
    int ordinal = next_ordinal("reserve");
    reserve_want = want;
    if (injected("reserve", ordinal))
        return -ENOMEM;
    window = mmap(NULL, span, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (window == MAP_FAILED)
        return -ENOMEM;
    *out_base = window;
    return 0;
}

static int fake_release(void *base, size_t span)
{
    int ordinal = next_ordinal("release");
    if (injected("release", ordinal))
        return -EIO;
    return munmap(base, span);
}

static int fake_map(void *address, size_t size)
{
    int ordinal = next_ordinal("map");
    if (injected("map", ordinal))
        return -ENOMEM;
    expect(mprotect(address, size, PROT_READ | PROT_WRITE) == 0, "map protection");
    if (ordinal == active->dirty_map_ordinal)
        ((uint8_t *)address)[-1] = 0xAB;
    return 0;
}

/* After an unmap any read faults, as on Horizon: the self-test must not read before recommit. */
static int fake_unmap(void *address, size_t size)
{
    int ordinal = next_ordinal("unmap");
    if (injected("unmap", ordinal))
        return -EIO;
    expect(mprotect(address, size, PROT_NONE) == 0, "unmap protection");
    return 0;
}

static int fake_set_rw(void *address, size_t size) { (void)address; (void)size; return 0; }

static int fake_prepare(size_t pages)
{
    int ordinal = next_ordinal("prepare");
    if (injected("prepare", ordinal))
        return -ENOMEM;
    return pages == 4 ? 0 : -EINVAL;
}

static uint64_t fake_fill(uintptr_t guest_va, size_t length)
{
    int ordinal = next_ordinal("fill");
    uint64_t sum = 0;
    expect(guest_va == 0 && length == TEST_BYTES, "fill covers the 4 committed pages from window offset 0");
    expect(g_void_guest_base == (uintptr_t)window, "runtime base published before generated-style access");
    for (size_t index = 0; index < length; index++) {
        window[index] = (uint8_t)(index * 31u + 7u);
        sum += window[index];
    }
    return ordinal == active->wrong_fill_ordinal ? sum + 1 : sum;
}

static void fake_emit(const char *line)
{
    expect(line_count < LINE_CAPACITY, "line capacity");
    snprintf(lines[line_count++], sizeof lines[0], "%s", line);
}

static const struct svc_port FAKE_PORT = {fake_reserve, fake_release, fake_map, fake_unmap, fake_set_rw, fake_prepare};

static size_t expected_log_length(const struct scenario *scenario)
{
    int seen = 0;
    if (scenario->stage == NULL)
        return SUCCESS_LENGTH;
    if (scenario->last_ordinal == 0)
        return 0;
    for (size_t index = 0; index < SUCCESS_LENGTH; index++)
        if (strcmp(SUCCESS_LOG[index], scenario->last_call) == 0 && ++seen == scenario->last_ordinal)
            return index + 1;
    expect(0, "scenario names a call that the success log lacks");
    return 0;
}

static void check_log_prefix(size_t length)
{
    expect(call_count == length, "no call after the failing stage, none missing");
    for (size_t index = 0; index < length; index++)
        expect(strcmp(call_log[index], SUCCESS_LOG[index]) == 0, "call order matches the pinned sequence");
}

static void check_output(const struct scenario *scenario, int result)
{
    char expected[64];
    expect(line_count == 1, "exactly one output line");
    if (scenario->stage == NULL) {
        expect(result == 0 && strncmp(lines[0], "SIMS2_SWITCH_WINDOW_OK ", 23) == 0 && strlen(lines[0]) == 39, "OK line with 16 hex digits");
        return;
    }
    snprintf(expected, sizeof expected, "SIMS2_SWITCH_WINDOW_FAIL %s", scenario->stage);
    expect(result != 0 && strcmp(lines[0], expected) == 0, "FAIL line names the stage");
    expect(strstr(lines[0], "WINDOW_OK") == NULL, "OK marker never appears");
    expect(strcmp(window_selftest_stage_name(result), scenario->stage) == 0, "stage code maps to its name");
}

static void run_scenario(const struct scenario *scenario)
{
    struct selftest_deps deps = {scenario->null_port ? NULL : &FAKE_PORT, fake_fill, fake_emit};
    active = scenario;
    int result = window_selftest_run(&deps);
    check_output(scenario, result);
    check_log_prefix(expected_log_length(scenario));
    if (reserve_want != (void *)1)
        expect(reserve_want == NULL, "reserve asks the port to choose the base (NULL want)");
}

static const struct scenario SCENARIOS[] = {
    {NULL, NULL, 0, NULL, 0, 0, 0, 0},
    {"bind", NULL, 0, NULL, 0, 0, 0, 1},
    {"bind", "prepare", 1, "prepare", 1, 0, 0, 0},
    {"reserve", "reserve", 1, "reserve", 1, 0, 0, 0},
    {"commit", "map", 1, "map", 1, 0, 0, 0},
    {"fill", "fill", 1, NULL, 0, 1, 0, 0},
    {"decommit", "unmap", 1, "unmap", 1, 0, 0, 0},
    {"recommit", "map", 5, "map", 5, 0, 0, 0},
    {"zero_after_recommit", "map", 8, NULL, 0, 0, 8, 0},
    {"refill", "fill", 2, NULL, 0, 2, 0, 0},
    {"reset", "unmap", 5, "unmap", 5, 0, 0, 0},
    {"reset", "map", 9, "map", 9, 0, 0, 0},
    {"zero_after_reset", "map", 12, NULL, 0, 0, 12, 0},
    {"final_decommit", "unmap", 9, "unmap", 9, 0, 0, 0},
    {"release", "release", 1, "release", 1, 0, 0, 0},
};
#define SCENARIO_COUNT (sizeof SCENARIOS / sizeof SCENARIOS[0])

static int run_in_child(const struct scenario *scenario)
{
    int status = 0;
    pid_t child = fork();
    if (child == 0) {
        run_scenario(scenario);
        _exit(0);
    }
    waitpid(child, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(void)
{
    for (size_t index = 0; index < SCENARIO_COUNT; index++) {
        if (run_in_child(&SCENARIOS[index]))
            continue;
        fprintf(stderr, "FAIL: scenario %zu (%s)\n", index, SCENARIOS[index].stage ? SCENARIOS[index].stage : "success");
        return 1;
    }
    puts("window_selftest checks passed");
    return 0;
}
