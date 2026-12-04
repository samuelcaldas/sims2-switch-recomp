#define _GNU_SOURCE
#include "guest_mem.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WINDOW_SPAN (4ull << 30)
#define FILE_PATTERN "guest-mem-file-bytes"

static int failures;

static void expect(int condition, const char *what)
{
    if (condition) return;
    printf("FAIL: %s\n", what);
    ++failures;
}

static void expect_einval(int result, const char *what)
{
    expect(result == -1 && errno == EINVAL, what);
}

static unsigned char *reserve_window(void)
{
    unsigned char *window = guest_mem_reserve(NULL, WINDOW_SPAN);
    if (window) return window;
    printf("FAIL: cannot reserve 4 GiB PROT_NONE window (errno %d: %s); host overcommit limits too strict\n",
        errno, strerror(errno));
    exit(2);
}

static void check_commit_cycle(unsigned char *window, size_t page)
{
    expect(guest_mem_commit(window, page, GUEST_MEM_RW) == 0, "commit one page RW");
    window[0] = 0xAB;
    expect(window[0] == 0xAB, "read back written byte");
    expect(guest_mem_decommit(window, page) == 0, "decommit");
    expect(guest_mem_commit(window, page, GUEST_MEM_RW) == 0, "recommit");
    expect(window[0] == 0, "recommitted page reads zero");
    expect(guest_mem_decommit(window, page) == 0, "second decommit succeeds");
    expect(guest_mem_decommit(window, page) == 0, "double decommit does not fail");
}

static void check_invalid_args(unsigned char *window, size_t page)
{
    unsigned char outside;
    expect_einval(guest_mem_commit(window, 0, GUEST_MEM_RW), "commit size 0");
    expect_einval(guest_mem_commit(window + 1, page, GUEST_MEM_RW), "commit unaligned address");
    expect_einval(guest_mem_commit(window, page + 1, GUEST_MEM_RW), "commit unaligned size");
    expect_einval(guest_mem_commit(&outside, page, GUEST_MEM_RW), "commit outside reservation");
    expect_einval(guest_mem_commit(window + WINDOW_SPAN - page, 2 * page, GUEST_MEM_RW), "commit straddling end");
    expect_einval(guest_mem_decommit(&outside, page), "decommit outside reservation");
    expect_einval(guest_mem_decommit(window, 0), "decommit size 0");
}

static void check_reset(unsigned char *window, size_t page)
{
    unsigned char outside;
    expect(guest_mem_commit(window, 2 * page, GUEST_MEM_RW) == 0, "commit two pages for reset");
    window[0] = 0xCD;
    window[page] = 0xEF;
    expect(guest_mem_reset(window, 2 * page) == 0, "reset committed RW range");
    expect(window[0] == 0 && window[page] == 0, "reset range reads zero");
    window[0] = 0x12;
    expect(window[0] == 0x12, "reset range stays writable");
    expect_einval(guest_mem_reset(window, 0), "reset size 0");
    expect_einval(guest_mem_reset(window + 1, page), "reset unaligned address");
    expect_einval(guest_mem_reset(window, page + 1), "reset unaligned size");
    expect_einval(guest_mem_reset(&outside, page), "reset outside reservation");
    expect_einval(guest_mem_reset(window + WINDOW_SPAN - page, 2 * page), "reset straddling end");
    expect(guest_mem_decommit(window, 2 * page) == 0, "decommit after reset");
}

static int make_temp_file(void)
{
    char path[] = "/tmp/guest_mem_check_XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) exit(3);
    unlink(path);
    if (write(fd, FILE_PATTERN, sizeof FILE_PATTERN) != (ssize_t)sizeof FILE_PATTERN) exit(3);
    return fd;
}

static void check_map_file(unsigned char *window, size_t page)
{
    int fd = make_temp_file();
    unsigned char *view = window + 16 * page;
    expect(guest_mem_map_file(view, page, fd, 0, GUEST_MEM_R, 0) == 0, "map_file");
    expect(memcmp(view, FILE_PATTERN, sizeof FILE_PATTERN) == 0, "mapped bytes match file");
    expect_einval(guest_mem_map_file(view, page, fd, 1, GUEST_MEM_R, 0), "map_file unaligned offset");
    expect_einval(guest_mem_map_file(view + 1, page, fd, 0, GUEST_MEM_R, 0), "map_file unaligned address");
    expect(guest_mem_decommit(view, page) == 0, "decommit over file view");
    expect(guest_mem_commit(view, page, GUEST_MEM_RW) == 0, "recommit over file view");
    expect(view[0] == 0, "file view decommit reads zero");
    close(fd);
}

static void check_release(unsigned char *window)
{
    expect_einval(guest_mem_release(window + 1, WINDOW_SPAN), "release unaligned address");
    expect_einval(guest_mem_release(window, WINDOW_SPAN / 2), "release partial reservation");
    expect(guest_mem_release(window, WINDOW_SPAN) == 0, "release");
    expect_einval(guest_mem_release(window, WINDOW_SPAN), "double release returns EINVAL");
    expect_einval(guest_mem_commit(window, 1, GUEST_MEM_RW), "commit after release");
}

int main(void)
{
    size_t page = guest_mem_page_size();
    expect(page >= 4096 && (page & (page - 1)) == 0, "page size is power of two >= 4096");
    unsigned char *window = reserve_window();
    check_commit_cycle(window, page);
    check_invalid_args(window, page);
    check_reset(window, page);
    check_map_file(window, page);
    check_release(window);
    if (failures) return 1;
    printf("guest_mem checks passed\n");
    return 0;
}
