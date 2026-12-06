/* Host check for switch/host/thread_profile: the table of threads, the per-window deltas and the log lines
 * (R1 of docs/sot/switch-cpu-cores.md). The platform is a fake: 1000 system ticks per second, so one 2 s
 * window is 2000 ticks and 1220 ticks on a core are 61%. */
#include <stdlib.h>
#include <string.h>

#include "check_support.h"
#include "thread_profile.h"

enum { FREQUENCY = 1000, WINDOW = FREQUENCY * THREAD_PROFILE_WINDOW_SECONDS, FAKE_HANDLES = 80, START = 1000000 };

struct world {
    uint64_t now, frequency;
    uint64_t ticks[FAKE_HANDLES][THREAD_PROFILE_CORES];
    uint64_t unattributed[FAKE_HANDLES];   /* ticks the total counts but no core does */
    bool total_is_zero;                    /* a platform that cannot tell the total */
    uint32_t failure[FAKE_HANDLES];
    uint32_t fail_everything;
    unsigned reads;
};

static struct world world;
static struct thread_profile profile;
static struct thread_profile_report report;

static uint64_t fake_now(void *user) { return ((struct world *)user)->now; }
static uint64_t fake_frequency(void *user) { return ((struct world *)user)->frequency; }

static uint32_t fake_read(void *user, uint32_t handle, struct thread_profile_ticks *out)
{
    struct world *fake = user;
    ++fake->reads;
    if (fake->fail_everything)
        return fake->fail_everything;
    if (handle >= FAKE_HANDLES || fake->failure[handle])
        return handle >= FAKE_HANDLES ? 0xE401u : fake->failure[handle];
    memcpy(out->core, fake->ticks[handle], sizeof fake->ticks[handle]);
    out->total = fake->total_is_zero ? 0 : fake->unattributed[handle];
    for (unsigned core = 0; core < THREAD_PROFILE_CORES && !fake->total_is_zero; ++core)
        out->total += fake->ticks[handle][core];
    return 0;
}

static void fake_describe(void *user, char *out, size_t capacity)
{
    (void)user;
    strncpy(out, "info id 25", capacity);
}

static void begin(void)
{
    memset(&world, 0, sizeof world);
    world.now = START;
    world.frequency = FREQUENCY;
    memset(&report, 0, sizeof report);
    thread_profile_init(&profile, &(struct thread_profile_source){&world, fake_now, fake_frequency, fake_read, fake_describe});
}

static int start_thread(const char *name, uint32_t handle)
{
    int slot = thread_profile_reserve(&profile, name, 0, 0);
    thread_profile_attach(&profile, slot, handle);
    return slot;
}

static unsigned sample(void)
{
    return thread_profile_sample(&profile, &report);
}

static unsigned next_window(void)
{
    world.now += WINDOW;
    return sample();
}

static void spend(uint32_t handle, unsigned core, uint64_t ticks)
{
    world.ticks[handle][core] += ticks;
}

static void expect_line(unsigned index, const char *expected)
{
    ++check_total;
    if (index < report.count && strcmp(report.lines[index], expected) == 0)
        return;
    ++check_failures;
    printf("FAIL line %u: got \"%s\", expected \"%s\" (count %u)\n", index,
           index < report.count ? report.lines[index] : "(none)", expected, report.count);
}

static void no_threads_prints_a_header_then_quiet_windows(void)
{
    begin();
    CHECK_EQ(sample(), 1);
    expect_line(0, "[thread-profile] start | 0 threads | window 2 s | info id 25");
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | no threads");
}

static void one_thread_lists_the_cores_it_ran_on(void)
{
    begin();
    start_thread("game", 1);
    spend(1, 0, 5000000);   /* its whole life so far: the first window must not show it */
    CHECK_EQ(sample(), 1);
    expect_line(0, "[thread-profile] start | 1 thread | window 2 s | info id 25 | game");
    spend(1, 0, 1220);
    spend(1, 1, 60);
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | game: core0 61% core1 3%");
    spend(1, 2, 2000);
    spend(1, 3, 200);
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | game: core2 100% core3 10%");
}

static void a_window_is_only_closed_when_it_has_passed(void)
{
    begin();
    start_thread("game", 1);
    sample();
    unsigned reads_before = world.reads;
    world.now += WINDOW - 1;
    CHECK_EQ(sample(), 0);
    CHECK_EQ(world.reads, reads_before);
    world.now += 1;
    CHECK_EQ(sample(), 1);
    CHECK_EQ(sample(), 0);
}

static void threads_sort_by_share_and_under_one_percent_only_count(void)
{
    begin();
    start_thread("a", 1);
    start_thread("b", 2);
    start_thread("c", 3);
    start_thread("d", 4);
    sample();
    spend(1, 1, 200);   /* 10% */
    spend(2, 0, 1000);  /* 50% */
    spend(3, 0, 19);    /* 0.95%: below the line */
    spend(4, 2, 20);    /* exactly 1% */
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | b: core0 50% | a: core1 10% | d: core2 1% | idle 1");
}

static void ticks_no_core_claims_show_as_other(void)
{
    begin();
    start_thread("odd", 1);
    start_thread("total-only", 2);
    start_thread("small", 3);
    sample();
    spend(1, 0, 1000);
    world.unattributed[1] += 400;    /* 20% on no known core */
    world.unattributed[2] += 1000;   /* a thread whose cores all read 0: only the total moves */
    spend(3, 1, 1000);
    world.unattributed[3] += 19;     /* under 1%: not worth a word */
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | odd: core0 50% other 20% | small: core1 50% | total-only: other 50%");
}

static void a_total_below_the_core_sum_adds_nothing(void)
{
    begin();
    start_thread("plain", 1);
    sample();
    spend(1, 0, 1000);
    world.total_is_zero = true;
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | plain: core0 50%");
}

static void a_thread_that_exits_leaves_the_table(void)
{
    begin();
    start_thread("a", 1);
    int ending = start_thread("b", 2);
    sample();
    spend(1, 0, 400);
    spend(2, 1, 400);
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | a: core0 20% | b: core1 20%");
    thread_profile_release(&profile, ending);
    CHECK_EQ(thread_profile_thread_count(&profile), 1);
    spend(1, 0, 400);
    unsigned reads_before = world.reads;
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | a: core0 20%");
    CHECK_EQ(world.reads - reads_before, 1);
}

static void a_counter_that_does_not_move_is_idle(void)
{
    begin();
    start_thread("sleeper", 1);
    spend(1, 0, 777);
    sample();
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | idle 1");
}

static void a_thread_that_appears_later_starts_from_zero(void)
{
    begin();
    start_thread("main", 1);
    sample();
    spend(1, 0, 100);
    int slot = thread_profile_reserve(&profile, "late", 0, 0);   /* reserved, not running yet */
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | main: core0 5%");
    thread_profile_attach(&profile, slot, 2);
    spend(2, 1, 1000);   /* its whole life, begun inside this window: 50% of it */
    spend(1, 0, 100);
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | late: core1 50% | main: core0 5%");
}

static void a_reused_slot_starts_from_zero(void)
{
    begin();
    int first = start_thread("old", 1);
    sample();
    spend(1, 0, 900);
    next_window();
    thread_profile_release(&profile, first);
    int second = start_thread("new", 2);
    CHECK_EQ(second, first);
    spend(2, 2, 1000);
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | new: core2 50%");
}

static void a_counter_that_goes_backwards_counts_as_no_ticks(void)
{
    begin();
    start_thread("odd", 1);
    spend(1, 0, 5000);
    sample();
    world.ticks[1][0] = 4000;
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | idle 1");
    spend(1, 0, 1000);
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | odd: core0 50%");
}

static void huge_deltas_saturate_instead_of_overflowing(void)
{
    begin();
    start_thread("wild", 1);
    sample();
    spend(1, 0, UINT64_MAX / 2);
    spend(1, 1, UINT64_MAX / 4);
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | wild: core0 9999% core1 9999%");
}

static void the_table_holds_sixty_four_threads_and_refuses_the_next(void)
{
    begin();
    for (uint32_t index = 0; index < THREAD_PROFILE_CAPACITY; ++index)
        CHECK(start_thread("t", index + 1) >= 0);
    CHECK_EQ(thread_profile_reserve(&profile, "extra", 0, 0), THREAD_PROFILE_NO_SLOT);
    CHECK_EQ(thread_profile_thread_count(&profile), THREAD_PROFILE_CAPACITY);
    sample();
    spend(1, 0, 1000);
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | untracked 1 | t: core0 50% | idle 63");
    thread_profile_release(&profile, 5);
    CHECK(thread_profile_reserve(&profile, "again", 0, 0) >= 0);
}

static void sixty_four_busy_threads_split_into_whole_entries(void)
{
    begin();
    char name[16];
    for (uint32_t index = 0; index < THREAD_PROFILE_CAPACITY; ++index) {
        snprintf(name, sizeof name, "worker%u", index);
        start_thread(name, index + 1);
    }
    sample();
    for (uint32_t index = 0; index < THREAD_PROFILE_CAPACITY; ++index)
        spend(index + 1, index % 3, 200 + index);
    CHECK_EQ(next_window(), THREAD_PROFILE_MAX_LINES);
    unsigned shown = 0, hidden = 0;
    for (unsigned line = 0; line < report.count; ++line) {
        CHECK(strlen(report.lines[line]) < THREAD_PROFILE_LINE_BYTES);
        CHECK(strncmp(report.lines[line], "[thread-profile] 2.0 s", 22) == 0);
        for (const char *at = report.lines[line]; (at = strstr(at, ": core")) != NULL; ++at)
            ++shown;
        const char *more = strstr(report.lines[line], "+");
        hidden += more ? (unsigned)atoi(more + 1) : 0;
        CHECK(report.lines[line][strlen(report.lines[line]) - 1] == '%' || more != NULL);
    }
    CHECK(strstr(report.lines[THREAD_PROFILE_MAX_LINES - 1], " more") != NULL);
    CHECK_EQ(shown + hidden, THREAD_PROFILE_CAPACITY);
    CHECK(shown > 10 && hidden > 0);
    CHECK(strstr(report.lines[0], "worker63: ") != NULL);   /* the busiest thread comes first */
}

static void the_first_failed_read_turns_the_profile_off_once(void)
{
    begin();
    start_thread("main", 1);
    start_thread("game", 2);
    world.fail_everything = 0xF001;
    CHECK_EQ(sample(), 1);
    expect_line(0, "[thread-profile] unavailable (rc=0xf001)");
    CHECK_EQ(world.reads, 1);
    CHECK_EQ(next_window(), 0);
    CHECK_EQ(next_window(), 0);
    CHECK_EQ(world.reads, 1);
    CHECK_EQ(thread_profile_reserve(&profile, "late", 0, 0) >= 0, 1);   /* the table itself keeps working */
}

static void a_later_failed_read_drops_only_that_thread(void)
{
    begin();
    start_thread("a", 1);
    start_thread("b", 2);
    sample();
    spend(1, 0, 400);
    spend(2, 0, 400);
    world.failure[2] = 0xE401;
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | a: core0 20%");
    spend(1, 0, 400);
    unsigned reads_before = world.reads;
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] 2.0 s | a: core0 20%");
    CHECK_EQ(world.reads - reads_before, 1);
}

static void a_failure_before_any_success_in_a_later_window_also_turns_it_off(void)
{
    begin();
    sample();
    start_thread("late", 1);
    world.failure[1] = 0xF001;
    CHECK_EQ(next_window(), 1);
    expect_line(0, "[thread-profile] unavailable (rc=0xf001)");
    CHECK_EQ(next_window(), 0);
}

static void clocks_that_stand_still_or_run_backwards_do_nothing(void)
{
    begin();
    start_thread("game", 1);
    sample();
    unsigned reads_before = world.reads;
    world.now -= 5;
    CHECK_EQ(sample(), 0);
    CHECK_EQ(world.reads, reads_before);
    world.now = START + WINDOW;
    CHECK_EQ(sample(), 1);
    begin();
    world.frequency = 0;
    start_thread("game", 1);
    CHECK_EQ(sample(), 0);
    world.now += 1000000;
    CHECK_EQ(sample(), 0);
}

static void the_window_cap_ends_with_one_final_line(void)
{
    begin();
    start_thread("game", 1);
    sample();
    for (unsigned window = 1; window < THREAD_PROFILE_MAX_WINDOWS; ++window)
        CHECK_EQ(next_window(), 1);
    CHECK_EQ(next_window(), 2);
    expect_line(1, "[thread-profile] stopped after 900 windows (the file log has a size cap)");
    CHECK_EQ(next_window(), 0);
}

static void names_come_from_the_caller_or_from_the_routine(void)
{
    char name[THREAD_PROFILE_NAME_BYTES * 2];
    thread_profile_routine_name(name, sizeof name, 0x1234 + 0x80000, 0x80000);
    CHECK(strcmp(name, "t+0x1234") == 0);
    thread_profile_routine_name(name, sizeof name, 0x40, 0x80000);
    CHECK(strcmp(name, "t@0x40") == 0);
    begin();
    CHECK_EQ(thread_profile_reserve(&profile, NULL, 0x81234, 0x80000), 0);
    CHECK_EQ(thread_profile_reserve(&profile, "", 0x81234, 0x80000), 1);
    CHECK_EQ(thread_profile_reserve(&profile, "named", 0x81234, 0x80000), 2);
    CHECK_EQ(thread_profile_reserve(&profile, "a-very-long-thread-name-over-the-limit", 0, 0), 3);
    CHECK(strcmp(profile.slots[0].name, "t+0x1234#1") == 0);
    CHECK(strcmp(profile.slots[1].name, "t+0x1234#2") == 0);
    CHECK(strcmp(profile.slots[3].name, "a-very-long-thread-name") == 0);
    CHECK_EQ(strlen(profile.slots[3].name), THREAD_PROFILE_NAME_BYTES - 1);
}

static void bad_arguments_are_ignored(void)
{
    begin();
    CHECK_EQ(thread_profile_reserve(NULL, "x", 0, 0), THREAD_PROFILE_NO_SLOT);
    thread_profile_attach(&profile, THREAD_PROFILE_NO_SLOT, 1);
    thread_profile_attach(&profile, (int)THREAD_PROFILE_CAPACITY, 1);
    thread_profile_attach(&profile, 3, 1);   /* free slot */
    CHECK_EQ(profile.slots[3].state, THREAD_PROFILE_FREE);
    thread_profile_release(&profile, THREAD_PROFILE_NO_SLOT);
    thread_profile_release(&profile, 1000);
    thread_profile_release(&profile, 3);
    CHECK_EQ(thread_profile_thread_count(&profile), 0);
    CHECK_EQ(thread_profile_thread_count(NULL), 0);
    struct thread_profile_report untouched = {{{0}}, 7};
    CHECK_EQ(thread_profile_sample(NULL, &untouched), 0);
}

int main(void)
{
    no_threads_prints_a_header_then_quiet_windows();
    one_thread_lists_the_cores_it_ran_on();
    a_window_is_only_closed_when_it_has_passed();
    threads_sort_by_share_and_under_one_percent_only_count();
    ticks_no_core_claims_show_as_other();
    a_total_below_the_core_sum_adds_nothing();
    a_thread_that_exits_leaves_the_table();
    a_counter_that_does_not_move_is_idle();
    a_thread_that_appears_later_starts_from_zero();
    a_reused_slot_starts_from_zero();
    a_counter_that_goes_backwards_counts_as_no_ticks();
    huge_deltas_saturate_instead_of_overflowing();
    the_table_holds_sixty_four_threads_and_refuses_the_next();
    sixty_four_busy_threads_split_into_whole_entries();
    the_first_failed_read_turns_the_profile_off_once();
    a_later_failed_read_drops_only_that_thread();
    a_failure_before_any_success_in_a_later_window_also_turns_it_off();
    clocks_that_stand_still_or_run_backwards_do_nothing();
    the_window_cap_ends_with_one_final_line();
    names_come_from_the_caller_or_from_the_routine();
    bad_arguments_are_ignored();
    return check_finish("thread_profile");
}
