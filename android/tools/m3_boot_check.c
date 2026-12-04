/* Host test for switch/m3/src/m3_boot.c with fakes that record the call order. */
#include <stdio.h>
#include <string.h>
#include "m3_boot.h"
#include "switch_milestone.h"

#define MAX_LINES 64
const char *void_command_line = "";
static char lines[MAX_LINES][256];
static int count, failures, bind_result, thread_result, game_code;
static size_t requested_stack;
static void (*captured_entry)(void *);
static void *captured_arg;
static char seen_game[128], seen_data[128], seen_images[128], seen_command[512];
static int seen_selftest = -1;

#define CHECK(condition) do { if (!(condition)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); failures++; } } while (0)

static void record(const char *line) { if (count < MAX_LINES) snprintf(lines[count++], sizeof lines[0], "%s", line); }
static int fake_bind(void) { record("bind"); return bind_result; }
static void fake_after(void) { record("after_start"); }

static int fake_thread(void (*entry)(void *), void *arg, size_t stack_bytes)
{
    record("thread_start");
    captured_entry = entry;
    captured_arg = arg;
    requested_stack = stack_bytes;
    return thread_result;
}

static int fake_game(const char *game, const char *data, const char *images, int selftest)
{
    snprintf(seen_game, sizeof seen_game, "%s", game);
    snprintf(seen_data, sizeof seen_data, "%s", data);
    snprintf(seen_images, sizeof seen_images, "%s", images);
    snprintf(seen_command, sizeof seen_command, "%s", void_command_line);
    seen_selftest = selftest;
    record("game_main");
    return game_code;
}

static const struct milestone_sink sink = { record };
static const struct m3_boot_deps deps = { record, fake_bind, fake_thread, fake_game, fake_after };

static void begin(void)
{
    switch_milestone_reset_for_test();
    switch_milestone_bind(&sink);
    count = bind_result = thread_result = game_code = 0;
    captured_entry = NULL;
}

static void test_success_order(void)
{
    begin();
    CHECK(m3_boot_run(&deps) == 0);
    CHECK(count == 4);
    CHECK(!strcmp(lines[0], "SIMS2_SWITCH_BOOT_OK") && !strcmp(lines[1], "bind"));
    CHECK(!strcmp(lines[2], "thread_start") && !strcmp(lines[3], "after_start"));
    CHECK(requested_stack == (64u << 20) && requested_stack == M3_GAME_STACK_BYTES);
}

static void test_thread_body(void)
{
    begin();
    game_code = 7;
    m3_boot_run(&deps);
    count = 0;
    CHECK(captured_entry != NULL);
    captured_entry(captured_arg);
    CHECK(!strcmp(seen_game, "sdmc:/switch/sims2/game") && !strcmp(seen_data, "sdmc:/switch/sims2/userdata"));
    CHECK(!strcmp(seen_images, "sdmc:/switch/sims2/images") && seen_selftest == 0);
    CHECK(!strncmp(seen_command, "\"C:\\", 4) && strstr(seen_command, ".exe\" ") != NULL);
    CHECK(count == 2 && !strcmp(lines[1], "SIMS2_SWITCH_STOP guest-exit 7"));
}

static void test_exit_code_zero(void)
{
    begin();
    m3_boot_run(&deps);
    count = 0;
    captured_entry(captured_arg);
    CHECK(count == 2 && !strcmp(lines[1], "SIMS2_SWITCH_STOP guest-exit 0"));
}

static void test_bind_failure(void)
{
    begin();
    bind_result = -12;
    CHECK(m3_boot_run(&deps) == -12);
    CHECK(count == 3 && !strcmp(lines[0], "SIMS2_SWITCH_BOOT_OK"));
    CHECK(!strcmp(lines[2], "SIMS2_SWITCH_STOP host-stage-failed bind"));
    CHECK(captured_entry == NULL);
}

static void test_thread_failure(void)
{
    begin();
    thread_result = -11;
    CHECK(m3_boot_run(&deps) == -11);
    CHECK(count == 4 && !strcmp(lines[3], "SIMS2_SWITCH_STOP host-stage-failed game-thread"));
    CHECK(strcmp(lines[count - 1], "after_start") != 0);
}

int main(void)
{
    test_success_order();
    test_thread_body();
    test_exit_code_zero();
    test_bind_failure();
    test_thread_failure();
    if (failures)
        return 1;
    printf("m3_boot_check OK\n");
    return 0;
}
