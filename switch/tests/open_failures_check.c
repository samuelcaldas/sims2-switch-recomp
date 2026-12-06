/* Host check for open_failures: finds the file a game keeps failing to open (a loop of failing CreateFile
 * calls, such as the 10 000 opens per 2 s seen while loading a neighbourhood on the console). Pure. */
#include <string.h>

#include "check_support.h"
#include "open_failures.h"

static size_t fail(struct open_failures *failures, const char *path, uint32_t error, char *line)
{
    return open_failures_note(failures, path, 0x80000000u, 3u, error, line, OPEN_FAILURES_LINE_BYTES);
}

static void a_path_is_reported_once_it_fails_often_enough(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    size_t reported = 0;
    open_failures_init(&failures);
    for (unsigned attempt = 1; attempt < OPEN_FAILURES_HOT; ++attempt)
        reported += fail(&failures, "C:\\Games\\Sims\\a.package", 2, line);
    CHECK_EQ(reported, 0);
    CHECK(fail(&failures, "C:\\Games\\Sims\\a.package", 2, line) > 0);
    CHECK(strstr(line, "[files] hot open failure x50: win32=2 access=80000000 disposition=3 path=C:\\Games\\Sims\\a.package") == line);
}

static void the_same_path_reports_again_at_the_repeat_count_and_not_between(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    unsigned reports = 0;
    open_failures_init(&failures);
    for (unsigned attempt = 1; attempt <= OPEN_FAILURES_REPEAT; ++attempt)
        reports += fail(&failures, "x", 5, line) > 0;
    CHECK_EQ(reports, 2);
    CHECK(strstr(line, "x5000:") != NULL);
}

static void distinct_paths_are_counted_apart(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    unsigned reports = 0;
    open_failures_init(&failures);
    for (unsigned attempt = 0; attempt < OPEN_FAILURES_HOT; ++attempt) {
        reports += fail(&failures, "a", 2, line) > 0;
        reports += fail(&failures, "b", 2, line) > 0;
    }
    CHECK_EQ(reports, 2);
}

static void probing_many_different_files_once_each_reports_nothing(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    char path[32];
    unsigned reports = 0;
    open_failures_init(&failures);
    for (unsigned index = 0; index < 5000; ++index) {
        snprintf(path, sizeof path, "probe%u", index);
        reports += fail(&failures, path, 2, line) > 0;
    }
    CHECK_EQ(reports, 0);
}

static void a_hot_path_is_still_found_after_the_table_filled_with_other_paths(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    char path[32];
    unsigned reports = 0;
    open_failures_init(&failures);
    for (unsigned index = 0; index < OPEN_FAILURES_SLOTS * 2; ++index) {
        snprintf(path, sizeof path, "probe%u", index);
        fail(&failures, path, 2, line);
    }
    for (unsigned attempt = 0; attempt < OPEN_FAILURES_HOT; ++attempt)
        reports += fail(&failures, "late-hot", 2, line) > 0;
    CHECK_EQ(reports, 1);
}

static void a_path_that_already_failed_often_is_not_evicted_by_new_ones(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    char path[32];
    unsigned reports = 0;
    open_failures_init(&failures);
    for (unsigned attempt = 0; attempt < OPEN_FAILURES_HOT / 2; ++attempt)
        fail(&failures, "keeper", 2, line);
    for (unsigned index = 0; index < OPEN_FAILURES_SLOTS * 4; ++index) {
        snprintf(path, sizeof path, "probe%u", index);
        fail(&failures, path, 2, line);
    }
    for (unsigned attempt = OPEN_FAILURES_HOT / 2; attempt < OPEN_FAILURES_HOT; ++attempt)
        reports += fail(&failures, "keeper", 2, line) > 0;
    CHECK_EQ(reports, 1);
}

static void a_long_path_is_cut_to_the_line_budget_and_still_matches_itself(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    char path[600];
    memset(path, 'p', sizeof path - 1);
    path[sizeof path - 1] = 0;
    open_failures_init(&failures);
    for (unsigned attempt = 1; attempt < OPEN_FAILURES_HOT; ++attempt)
        fail(&failures, path, 2, line);
    CHECK(fail(&failures, path, 2, line) > 0);
    CHECK(strlen(line) < OPEN_FAILURES_LINE_BYTES);
}

static void the_log_budget_ends_with_one_notice(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    char path[32];
    unsigned reports = 0;
    open_failures_init(&failures);
    for (unsigned index = 0; index < OPEN_FAILURES_MAX_LINES * 2; ++index) {
        snprintf(path, sizeof path, "hot%u", index);
        for (unsigned attempt = 0; attempt < OPEN_FAILURES_HOT; ++attempt)
            reports += fail(&failures, path, 2, line) > 0;
    }
    CHECK_EQ(reports, OPEN_FAILURES_MAX_LINES);
    CHECK(strstr(line, "budget spent") != NULL);
}

static void bad_arguments_report_nothing(void)
{
    struct open_failures failures;
    char line[OPEN_FAILURES_LINE_BYTES];
    open_failures_init(&failures);
    CHECK_EQ(open_failures_note(NULL, "a", 0, 0, 0, line, sizeof line), 0);
    CHECK_EQ(open_failures_note(&failures, NULL, 0, 0, 0, line, sizeof line), 0);
    CHECK_EQ(open_failures_note(&failures, "a", 0, 0, 0, NULL, sizeof line), 0);
    CHECK_EQ(open_failures_note(&failures, "a", 0, 0, 0, line, 0), 0);
    CHECK_EQ(open_failures_note(&failures, "", 0, 0, 0, line, sizeof line), 0);
}

int main(void)
{
    a_path_is_reported_once_it_fails_often_enough();
    the_same_path_reports_again_at_the_repeat_count_and_not_between();
    distinct_paths_are_counted_apart();
    probing_many_different_files_once_each_reports_nothing();
    a_hot_path_is_still_found_after_the_table_filled_with_other_paths();
    a_path_that_already_failed_often_is_not_evicted_by_new_ones();
    a_long_path_is_cut_to_the_line_budget_and_still_matches_itself();
    the_log_budget_ends_with_one_notice();
    bad_arguments_report_nothing();
    return check_finish("open_failures");
}
