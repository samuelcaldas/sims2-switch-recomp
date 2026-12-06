/* Host test of switch/runtime/switch_ipc_guard.c: window predicate, bounce chunking, counters. */
#include "switch_ipc_guard.h"

#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>

enum { BOUNCE = 4096, FILE_CAPACITY = 20000, THREADS = 4, NOTES_PER_THREAD = 10000 };

/* A file that records every call: each transfer must go through the bounce, never the caller's buffer. */
struct fake_file {
    uint8_t data[FILE_CAPACITY];
    uint64_t size;
    const void *bounce;
    unsigned calls;
    uint64_t largest;
    unsigned fail_at_call;
    uint32_t fail_result;
    int foreign_buffer;
    int overreport;
};

static void fill_pattern(uint8_t *bytes, size_t count)
{
    for (size_t i = 0; i < count; i++)
        bytes[i] = (uint8_t)(i * 31u + 7u);
}

static void note_call(struct fake_file *file, const void *buffer, uint64_t length)
{
    file->calls++;
    file->largest = length > file->largest ? length : file->largest;
    file->foreign_buffer |= buffer != file->bounce;
}

static uint32_t fake_read(void *context, int64_t offset, void *buffer, uint64_t length, uint64_t *transferred)
{
    struct fake_file *file = context;
    note_call(file, buffer, length);
    *transferred = 0;
    if (file->calls == file->fail_at_call)
        return file->fail_result;
    uint64_t available = (uint64_t)offset < file->size ? file->size - (uint64_t)offset : 0;
    uint64_t count = length < available ? length : available;
    memcpy(buffer, file->data + offset, count);
    *transferred = file->overreport ? count + 10 : count;
    return 0;
}

static uint32_t fake_write(void *context, int64_t offset, const void *buffer, uint64_t length)
{
    struct fake_file *file = context;
    note_call(file, buffer, length);
    if (file->calls == file->fail_at_call)
        return file->fail_result;
    memcpy(file->data + offset, buffer, length);
    file->size = (uint64_t)offset + length > file->size ? (uint64_t)offset + length : file->size;
    return 0;
}

struct overlap_case {
    uintptr_t address;
    uint64_t length;
    int expected;
};

static void test_overlaps(void)
{
    const struct ipc_guard_window window = {0x10000000u, 0x1000u};
    const struct overlap_case cases[] = {
        {0x0FFFF000u, 0x1000, 0},      /* ends exactly at the base */
        {0x0FFFFFFFu, 2, 1},           /* one byte inside, from below */
        {0x10000800u, 4, 1},           /* inside */
        {0x10000FFFu, 1, 1},           /* last byte */
        {0x10001000u, 8, 0},           /* starts at the end */
        {0x0FFFF000u, 0x3000, 1},      /* spans the whole window */
        {0x10000800u, 0, 0},           /* zero length */
        {0x0FFFF000u, UINT64_MAX, 1},  /* a length that would wrap the end address */
        {0x20000000u, UINT64_MAX, 0},  /* huge length above the window */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
        assert(ipc_guard_overlaps(&window, (const void *)cases[i].address, cases[i].length) == cases[i].expected);
    const struct ipc_guard_window unset = {0, 0};
    assert(!ipc_guard_overlaps(&unset, (const void *)0x10000800u, 4));
    assert(!ipc_guard_overlaps(NULL, (const void *)0x10000800u, 4));
    const struct ipc_guard_window at_zero = {0, 0x1000u};
    assert(ipc_guard_overlaps(&at_zero, NULL, 8));
}

static void test_read_chunks_through_bounce(void)
{
    static uint8_t bounce[BOUNCE];
    static uint8_t destination[FILE_CAPACITY + 16];
    struct fake_file file = {.size = 10000, .bounce = bounce};
    fill_pattern(file.data, file.size);
    memset(destination, 0xEE, sizeof destination);
    uint64_t transferred = 77;
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, 0, destination, 10000, &transferred) == 0);
    assert(transferred == 10000 && file.calls == 3 && file.largest == BOUNCE && !file.foreign_buffer);
    assert(memcmp(destination, file.data, 10000) == 0 && destination[10000] == 0xEE);
}

static void test_read_exact_multiple_and_zero_length(void)
{
    static uint8_t bounce[BOUNCE];
    static uint8_t destination[FILE_CAPACITY];
    struct fake_file file = {.size = 10000, .bounce = bounce};
    fill_pattern(file.data, file.size);
    uint64_t transferred = 77;
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, 0, destination, 2 * BOUNCE, &transferred) == 0);
    assert(transferred == 2 * BOUNCE && file.calls == 2);
    file.calls = 0;
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, 0, destination, 0, &transferred) == 0);
    assert(transferred == 0 && file.calls == 0);
}

static void test_read_stops_at_end_of_file(void)
{
    static uint8_t bounce[BOUNCE];
    static uint8_t destination[FILE_CAPACITY];
    struct fake_file file = {.size = 5000, .bounce = bounce};
    fill_pattern(file.data, file.size);
    uint64_t transferred = 77;
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, 0, destination, 10000, &transferred) == 0);
    assert(transferred == 5000 && file.calls == 2);
    assert(memcmp(destination, file.data, 5000) == 0);
    file.calls = 0;
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, 6000, destination, 100, &transferred) == 0);
    assert(transferred == 0 && file.calls == 1);
}

static void test_read_error_keeps_the_copied_bytes(void)
{
    static uint8_t bounce[BOUNCE];
    static uint8_t destination[FILE_CAPACITY];
    struct fake_file file = {.size = 10000, .bounce = bounce, .fail_at_call = 2, .fail_result = 0x1234};
    fill_pattern(file.data, file.size);
    uint64_t transferred = 77;
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, 0, destination, 10000, &transferred) == 0x1234);
    assert(transferred == BOUNCE && memcmp(destination, file.data, BOUNCE) == 0);
}

static void test_read_clamps_an_overreporting_server(void)
{
    static uint8_t bounce[BOUNCE];
    static uint8_t destination[FILE_CAPACITY];
    struct fake_file file = {.size = 10000, .bounce = bounce, .overreport = 1};
    fill_pattern(file.data, file.size);
    uint64_t transferred = 77;
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, 0, destination, 100, &transferred) == 0);
    assert(transferred == 100);
}

static void test_read_rejects_bad_arguments_without_io(void)
{
    static uint8_t bounce[BOUNCE];
    static uint8_t destination[64];
    struct fake_file file = {.size = 10, .bounce = bounce};
    uint64_t transferred = 77;
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, -1, destination, 8, &transferred)
           == IPC_GUARD_RESULT_BAD_ARGUMENT);
    assert(ipc_guard_read(fake_read, &file, bounce, sizeof bounce, INT64_MAX, destination, 2, &transferred)
           == IPC_GUARD_RESULT_BAD_ARGUMENT);
    assert(ipc_guard_read(fake_read, &file, NULL, sizeof bounce, 0, destination, 8, &transferred)
           == IPC_GUARD_RESULT_BAD_ARGUMENT);
    assert(ipc_guard_read(fake_read, &file, bounce, 0, 0, destination, 8, &transferred)
           == IPC_GUARD_RESULT_BAD_ARGUMENT);
    assert(file.calls == 0 && transferred == 0);
}

static void test_write_chunks_through_bounce(void)
{
    static uint8_t bounce[BOUNCE];
    static uint8_t source[FILE_CAPACITY];
    struct fake_file file = {.bounce = bounce};
    fill_pattern(source, 10000);
    assert(ipc_guard_write(fake_write, &file, bounce, sizeof bounce, 100, source, 10000) == 0);
    assert(file.calls == 3 && file.largest == BOUNCE && !file.foreign_buffer && file.size == 10100);
    assert(memcmp(file.data + 100, source, 10000) == 0);
    file.calls = 0;
    assert(ipc_guard_write(fake_write, &file, bounce, sizeof bounce, 0, source, 0) == 0 && file.calls == 0);
}

static void test_write_error_and_bad_arguments(void)
{
    static uint8_t bounce[BOUNCE];
    static uint8_t source[FILE_CAPACITY];
    struct fake_file file = {.bounce = bounce, .fail_at_call = 2, .fail_result = 0x5678};
    assert(ipc_guard_write(fake_write, &file, bounce, sizeof bounce, 0, source, 10000) == 0x5678);
    file.calls = 0;
    assert(ipc_guard_write(fake_write, &file, bounce, sizeof bounce, -4, source, 8) == IPC_GUARD_RESULT_BAD_ARGUMENT);
    assert(ipc_guard_write(fake_write, &file, NULL, sizeof bounce, 0, source, 8) == IPC_GUARD_RESULT_BAD_ARGUMENT);
    assert(file.calls == 0);
}

static void *note_bounces(void *argument)
{
    struct ipc_guard_stats *stats = argument;
    for (int i = 0; i < NOTES_PER_THREAD; i++)
        ipc_guard_note_bounced(stats, 3);
    return NULL;
}

static void test_counters_are_thread_safe(void)
{
    struct ipc_guard_stats stats = {0};
    pthread_t threads[THREADS];
    for (int i = 0; i < THREADS; i++)
        assert(pthread_create(&threads[i], NULL, note_bounces, &stats) == 0);
    for (int i = 0; i < THREADS; i++)
        assert(pthread_join(threads[i], NULL) == 0);
    assert(stats.bounced_calls == (uint64_t)THREADS * NOTES_PER_THREAD);
    assert(stats.bounced_bytes == (uint64_t)THREADS * NOTES_PER_THREAD * 3u);
}

static void test_format_reports_counters_and_first_refusal(void)
{
    const char *zero = "SIMS2_SWITCH_IPC_GUARD tick=0 bounced=0 bytes=0 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0";
    const char *expected = "SIMS2_SWITCH_IPC_GUARD tick=7939000000 bounced=2 bytes=128 refused=2 "
                           "first_cmd=0x1234 first_addr=0xabcd0000 first_size=0x10";
    struct ipc_guard_stats stats = {0};
    char text[200];
    assert(ipc_guard_format(text, sizeof text, &stats, 0) == strlen(zero) && strcmp(text, zero) == 0);
    ipc_guard_note_bounced(&stats, 100);
    ipc_guard_note_bounced(&stats, 28);
    ipc_guard_note_refused(&stats, 0x1234, 0xABCD0000ull, 0x10);
    ipc_guard_note_refused(&stats, 0x99, 1, 2);
    assert(ipc_guard_format(text, sizeof text, &stats, 7939000000ull) == strlen(expected) && strcmp(text, expected) == 0);
    char tiny[16];
    assert(ipc_guard_format(tiny, sizeof tiny, &stats, 7939000000ull) == 15 && tiny[15] == '\0'
           && strncmp(tiny, expected, 15) == 0);
    assert(ipc_guard_format(NULL, 0, &stats, 0) == 0);
}

int main(void)
{
    test_overlaps();
    test_read_chunks_through_bounce();
    test_read_exact_multiple_and_zero_length();
    test_read_stops_at_end_of_file();
    test_read_error_keeps_the_copied_bytes();
    test_read_clamps_an_overreporting_server();
    test_read_rejects_bad_arguments_without_io();
    test_write_chunks_through_bounce();
    test_write_error_and_bad_arguments();
    test_counters_are_thread_safe();
    test_format_reports_counters_and_first_refusal();
    return 0;
}
