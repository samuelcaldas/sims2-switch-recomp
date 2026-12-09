/* Host test for switch/runtime/switch_milestone.c with a recording sink. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "switch_exception_detail.h"
#include "switch_milestone.h"

#define MAX_LINES 4096
static int failures;
static char lines[MAX_LINES][256];
static int count;
static pthread_mutex_t record_lock = PTHREAD_MUTEX_INITIALIZER;

#define CHECK(condition) do { if (!(condition)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); failures++; } } while (0)

static void record(const char *line)
{
    pthread_mutex_lock(&record_lock);
    if (count < MAX_LINES)
        snprintf(lines[count++], sizeof lines[0], "%s", line);
    pthread_mutex_unlock(&record_lock);
}

static const struct milestone_sink recording = { record };

static void begin(void)
{
    switch_milestone_reset_for_test();
    count = 0;
}

static int count_prefix(const char *prefix)
{
    int total = 0;
    for (int index = 0; index < count; index++)
        total += strncmp(lines[index], prefix, strlen(prefix)) == 0;
    return total;
}

static int has_line(const char *text)
{
    for (int index = 0; index < count; index++)
        if (strcmp(lines[index], text) == 0)
            return 1;
    return 0;
}

static void test_stage_and_entry(void)
{
    begin();
    switch_milestone_stage("files");
    switch_milestone_entry(0xA0826B4Bu);
    CHECK(count == 2);
    CHECK(has_line("SIMS2_SWITCH_HOST_STAGE files"));
    CHECK(has_line("SIMS2_SWITCH_GUEST_ENTRY 0xA0826B4B"));
}

static void test_imports(void)
{
    char key[32];
    begin();
    for (int index = 0; index < 100; index++) {
        snprintf(key, sizeof key, "kernel32.dll!F%d", index);
        switch_milestone_import(key);
        switch_milestone_import(key);
    }
    CHECK(count_prefix("SIMS2_SWITCH_IMPORT ") == 64);
    CHECK(has_line("SIMS2_SWITCH_IMPORT kernel32.dll!F0"));
    CHECK(!has_line("SIMS2_SWITCH_IMPORT kernel32.dll!F64"));
}

static void test_stop_latch(void)
{
    begin();
    CHECK(switch_milestone_stop("guest-exit", "0") == 1);
    CHECK(switch_milestone_stop("trap", "x") == 0);
    CHECK(count == 1 && has_line("SIMS2_SWITCH_STOP guest-exit 0"));
    CHECK(switch_milestone_stopped() == 1);
    begin();
    CHECK(switch_milestone_stop("first-file-open", "a") == 0 && count == 0);
    switch_milestone_entry(0xA0000000u);
    CHECK(switch_milestone_stop("first-file-open", "a") == 1);
    CHECK(has_line("SIMS2_SWITCH_STOP first-file-open a"));
}

static void test_log_matching(void)
{
    begin();
    switch_log_line("[void] unimplemented import kernel32.dll!Foo called from A0001234");
    CHECK(count_prefix("SIMS2_LOG ") == 1);
    CHECK(has_line("SIMS2_SWITCH_STOP unimplemented-import kernel32.dll!Foo"));
    begin();
    switch_log_line("[void] mapped Sims2EP9.exe at A0000000 size 00ABCDEF entry A0826B4B from x");
    CHECK(has_line("SIMS2_SWITCH_MODULE Sims2EP9.exe A0000000 00ABCDEF"));
}

static void test_log_budget(unsigned lines_sent, unsigned expected, int after_entry)
{
    char text[32];
    begin();
    if (after_entry)
        switch_milestone_entry(0xA0000000u);
    int before = count_prefix("SIMS2_LOG ");
    for (unsigned index = 0; index < lines_sent; index++) {
        snprintf(text, sizeof text, "line %u", index);
        switch_log_line(text);
    }
    CHECK((unsigned)(count_prefix("SIMS2_LOG ") - before) == expected);
    CHECK(switch_log_dropped() == lines_sent - expected);
}

static void test_budgets(void)
{
    test_log_budget(499, 499, 0);
    test_log_budget(500, 500, 0);
    test_log_budget(501, 500, 0);
    test_log_budget(1999, 1999, 1);
    test_log_budget(2000, 2000, 1);
    test_log_budget(2001, 2000, 1);
    begin();
    for (int index = 0; index < 600; index++)
        switch_log_line("noise");
    switch_log_line("[void] unimplemented import user32.dll!Bar called from A0001234");
    CHECK(has_line("SIMS2_SWITCH_STOP unimplemented-import user32.dll!Bar"));
    CHECK(count_prefix("SIMS2_LOG ") == 500);
}

static void test_independent_budgets(void)
{
    begin();
    for (int index = 0; index < 500; index++)
        switch_log_line("before");
    switch_milestone_entry(0xA0000000u);
    switch_log_line("after");
    CHECK(count_prefix("SIMS2_LOG ") == 501);
}

static void test_precedence(void)
{
    begin();
    switch_log_line("[void] unimplemented import kernel32.dll!Foo called from A0001234");
    switch_milestone_stop("trap", "A0001234 unimplemented import");
    CHECK(count_prefix("SIMS2_SWITCH_STOP ") == 1);
    CHECK(has_line("SIMS2_SWITCH_STOP unimplemented-import kernel32.dll!Foo"));
    begin();
    switch_milestone_stop("trap", "A0001234 hlt");
    CHECK(has_line("SIMS2_SWITCH_STOP trap A0001234 hlt"));
}

static pthread_barrier_t gate;

static void *racer(void *reason)
{
    pthread_barrier_wait(&gate);
    switch_milestone_stop((const char *)reason, "x");
    return NULL;
}

static void test_concurrency(void)
{
    for (int round = 0; round < 1000; round++) {
        pthread_t first, second;
        begin();
        pthread_barrier_init(&gate, NULL, 2);
        pthread_create(&first, NULL, racer, "trap");
        pthread_create(&second, NULL, racer, "exception");
        pthread_join(first, NULL);
        pthread_join(second, NULL);
        pthread_barrier_destroy(&gate);
        CHECK(count_prefix("SIMS2_SWITCH_STOP ") == 1);
    }
}

static void test_format(void)
{
    char small[8], buffer[64];
    CHECK(switch_milestone_format(small, sizeof small, "SIMS2_SWITCH_STOP", "trap", NULL) == 0);
    CHECK(switch_milestone_format(buffer, sizeof buffer, "T", "a", "b") == 5 && strcmp(buffer, "T a b") == 0);
    CHECK(switch_milestone_format(buffer, sizeof buffer, "T", "a", NULL) == 3 && strcmp(buffer, "T a") == 0);
}

static void test_first_present(void)
{
    begin();
    CHECK(switch_milestone_first_present() == 1);
    CHECK(switch_milestone_first_present() == 0);
    CHECK(count_prefix("SIMS2_SWITCH_FIRST_PRESENT") == 1);
    CHECK(has_line("SIMS2_SWITCH_FIRST_PRESENT frame=1"));
    for (int frame = 3; frame <= 600; frame++)
        CHECK(switch_milestone_first_present() == 0);
    CHECK(count_prefix("SIMS2_SWITCH_PRESENT ") == 7);
    CHECK(has_line("SIMS2_SWITCH_PRESENT frame=2"));
    CHECK(has_line("SIMS2_SWITCH_PRESENT frame=10"));
    CHECK(has_line("SIMS2_SWITCH_PRESENT frame=30"));
    CHECK(has_line("SIMS2_SWITCH_PRESENT frame=60"));
    CHECK(has_line("SIMS2_SWITCH_PRESENT frame=120"));
    CHECK(has_line("SIMS2_SWITCH_PRESENT frame=300"));
    CHECK(has_line("SIMS2_SWITCH_PRESENT frame=600"));
    CHECK(switch_milestone_stopped() == 0);
    CHECK(switch_milestone_stop("renderer-failed", "OpenGL ES: no config") == 1);
    CHECK(has_line("SIMS2_SWITCH_STOP renderer-failed OpenGL ES: no config"));
}

static void test_fatal_detail(void)
{
    char detail[96];
    /* Horizon Result layout: module = rc & 0x1FF, description = (rc >> 9) & 0x1FFF */
    CHECK(switch_fatal_detail(detail, sizeof detail, 0x3A8u, 0x7F3CA38u) > 0);
    CHECK(strcmp(detail, "rc=0x000003A8 module=424 description=1 caller=+0x07F3CA38") == 0);
    CHECK(switch_fatal_detail(detail, 8, 0x3A8u, 0) == 0);
}

/* The STOP latch keeps one STOP line per run; the fault facts must still reach the log when a STOP came first. */
static void test_exception_marker_survives_the_stop_latch(void)
{
    begin();
    CHECK(switch_milestone_stop("trap", "A0826425 uncaught guest MSVC C++ exception") == 1);
    switch_milestone_exception("desc=0x101 pc=0x10");
    CHECK(has_line("SIMS2_SWITCH_EXCEPTION desc=0x101 pc=0x10"));
    CHECK(count_prefix("SIMS2_SWITCH_STOP ") == 1);
}

static int detail_has(const struct switch_exception_facts *facts, const char *needle)
{
    char detail[256];
    return switch_exception_detail(detail, sizeof detail, facts) > 0 && strstr(detail, needle) != NULL;
}

/* A fault address inside the 4 GiB guest window is printed as the guest address; anything else says none. */
static void test_exception_detail(void)
{
    char detail[256];
    struct switch_exception_facts facts = {0x101u, 0x96000045u, 0x4904ab7f14ull, 0x2a00123456ull, 0x4904abc9e4ull,
                                           0x4906266f50ull, 0x9d843fd30ull, 0x2a00000000ull, 0x48fc78b000ull};
    CHECK(switch_exception_detail(detail, sizeof detail, &facts) > 0);
    CHECK(strcmp(detail, "desc=0x101 esr=0x96000045 pc=0x4904ab7f14 far=0x2a00123456 guest=0x00123456 "
                         "lr=0x4904abc9e4 sp=0x4906266f50 fp=0x9d843fd30 base=0x48fc78b000") == 0);
    facts.fault_address = 0x2a00000000ull + 0xFFFFFFFFull;
    CHECK(detail_has(&facts, "guest=0xffffffff "));
    facts.fault_address = 0x2a00000000ull + 0x100000000ull;
    CHECK(detail_has(&facts, "guest=none "));
    facts.fault_address = 8;
    CHECK(detail_has(&facts, "far=0x8 guest=none "));
    facts.fault_address = 0x2a00001000ull;
    facts.guest_base = 0;
    CHECK(detail_has(&facts, "guest=none "));
    CHECK(switch_exception_detail(detail, 16, &facts) == 0 && detail[0] == '\0');
    CHECK(switch_exception_detail(NULL, sizeof detail, &facts) == 0);
    CHECK(switch_exception_detail(detail, sizeof detail, NULL) == 0);
}

int main(void)
{
    switch_milestone_bind(&recording);
    test_stage_and_entry();
    test_imports();
    test_stop_latch();
    test_log_matching();
    test_budgets();
    test_independent_budgets();
    test_precedence();
    test_concurrency();
    test_format();
    test_first_present();
    test_fatal_detail();
    test_exception_marker_survives_the_stop_latch();
    test_exception_detail();
    puts(failures ? "switch milestone check FAILED" : "switch milestone check OK");
    return failures != 0;
}
