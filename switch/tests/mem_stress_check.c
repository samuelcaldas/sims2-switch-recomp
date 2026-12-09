/* Host probe for the emulator memory stress core (E16): allocate guest memory in steps, report how far it got, free it. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "mem_stress.h"

#define MIB (1024u * 1024u)
#define EXPECT(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(1); } } while (0)

enum { CAPACITY_SLOTS = 2048 };

static uint32_t capacity_mib;
static uint32_t used_mib;
static uint32_t next_base;
static uint32_t live[CAPACITY_SLOTS];
static uint32_t live_count;
static uint32_t release_order[CAPACITY_SLOTS];
static uint32_t release_count;
static uint32_t last_request_bytes;
static uint32_t peak_calls;
static uint32_t live_at_peak;
static uint32_t steps_at_peak;

static void reset(uint32_t capacity)
{
    capacity_mib = capacity;
    used_mib = 0;
    next_base = 0x10000u;
    live_count = 0;
    release_count = 0;
    last_request_bytes = 0;
    peak_calls = live_at_peak = steps_at_peak = 0;
}

static uint32_t fake_allocate(uint32_t bytes, void *context)
{
    (void)context;
    last_request_bytes = bytes;
    if (used_mib + bytes / MIB > capacity_mib || live_count == CAPACITY_SLOTS)
        return 0;
    used_mib += bytes / MIB;
    live[live_count++] = next_base;
    next_base += bytes;
    return live[live_count - 1];
}

static void fake_release(uint32_t base, void *context)
{
    (void)context;
    release_order[release_count++] = base;
    for (uint32_t index = 0; index < live_count; index++)
        if (live[index] == base) {
            live[index] = live[--live_count];
            return;
        }
    EXPECT(!"released a base that is not live");
}

static void fake_peak(const struct mem_stress_result *so_far, void *context)
{
    (void)context;
    peak_calls++;
    live_at_peak = live_count;
    steps_at_peak = so_far->steps;
}

static const struct mem_stress_ops OPS = { fake_allocate, fake_release, fake_peak, NULL };

static void check_target_parsing(void)
{
    EXPECT(mem_stress_target_mib("1024") == 1024u);
    EXPECT(mem_stress_target_mib("  2048\n") == 2048u);
    EXPECT(mem_stress_target_mib("1536 MiB") == 1536u);
    EXPECT(mem_stress_target_mib("") == MEM_STRESS_DEFAULT_MIB);
    EXPECT(mem_stress_target_mib("abc") == MEM_STRESS_DEFAULT_MIB);
    EXPECT(mem_stress_target_mib("0") == MEM_STRESS_DEFAULT_MIB);
    EXPECT(mem_stress_target_mib(NULL) == MEM_STRESS_DEFAULT_MIB);
    EXPECT(mem_stress_target_mib("99999") == MEM_STRESS_MAX_MIB);
    EXPECT(mem_stress_target_mib("-5") == MEM_STRESS_DEFAULT_MIB);
}

static void check_reaches_the_target_and_frees_everything(void)
{
    reset(4096);
    struct mem_stress_result result = mem_stress_run(&OPS, 100, 4);
    EXPECT(result.steps == 25 && result.reached_mib == 100 && result.failed == 0);
    EXPECT(live_count == 0 && release_count == 25 && last_request_bytes == 4 * MIB);
}

static void check_reports_the_first_failure(void)
{
    reset(40);
    struct mem_stress_result result = mem_stress_run(&OPS, 100, 4);
    EXPECT(result.steps == 10 && result.reached_mib == 40 && result.failed == 1);
    EXPECT(live_count == 0 && release_count == 10);
}

static void check_releases_in_reverse_order(void)
{
    reset(4096);
    mem_stress_run(&OPS, 12, 4);
    EXPECT(release_count == 3);
    EXPECT(release_order[0] > release_order[1] && release_order[1] > release_order[2]);
}

static void check_a_step_that_does_not_divide_the_target_overshoots_by_less_than_a_step(void)
{
    reset(4096);
    struct mem_stress_result result = mem_stress_run(&OPS, 10, 4);
    EXPECT(result.steps == 3 && result.reached_mib == 12 && result.failed == 0);
}

static void check_the_peak_is_reported_while_the_blocks_are_still_held(void)
{
    reset(40);
    mem_stress_run(&OPS, 100, 4);
    EXPECT(peak_calls == 1 && live_at_peak == 10 && steps_at_peak == 10);
    reset(4096);
    struct mem_stress_ops quiet = { fake_allocate, fake_release, NULL, NULL };
    EXPECT(mem_stress_run(&quiet, 8, 4).steps == 2 && peak_calls == 0);
    reset(4096);
    mem_stress_run(NULL, 8, 4);
    mem_stress_run(&OPS, 8, 0);
    EXPECT(peak_calls == 0);
}

static void check_nothing_fits(void)
{
    reset(2);
    struct mem_stress_result result = mem_stress_run(&OPS, 100, 4);
    EXPECT(result.steps == 0 && result.reached_mib == 0 && result.failed == 1);
    EXPECT(release_count == 0);
}

static void check_degenerate_arguments(void)
{
    reset(4096);
    struct mem_stress_result none = mem_stress_run(NULL, 100, 4);
    EXPECT(none.steps == 0 && none.failed == 1);
    none = mem_stress_run(&OPS, 100, 0);
    EXPECT(none.steps == 0 && none.failed == 1);
    none = mem_stress_run(&OPS, 0, 4);
    EXPECT(none.steps == 0 && none.failed == 0 && none.reached_mib == 0);
    struct mem_stress_ops half = { NULL, fake_release, NULL, NULL };
    none = mem_stress_run(&half, 100, 4);
    EXPECT(none.steps == 0 && none.failed == 1);
}

int main(void)
{
    check_target_parsing();
    check_reaches_the_target_and_frees_everything();
    check_reports_the_first_failure();
    check_releases_in_reverse_order();
    check_a_step_that_does_not_divide_the_target_overshoots_by_less_than_a_step();
    check_the_peak_is_reported_while_the_blocks_are_still_held();
    check_nothing_fits();
    check_degenerate_arguments();
    puts("mem_stress checks passed");
    return 0;
}
