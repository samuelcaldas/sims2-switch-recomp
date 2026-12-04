/* Host test: an index written by tools/build_switch_zip_index.py opens with zipmount.c and resolves files.
 * argv: archive index */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "zipmount.h"

static int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); failures++; } } while (0)

static void check_entry(const zm_mount *mount, const char *path, const char *expected)
{
    char buffer[64] = {0};
    const zm_entry *entry = zm_find(mount, path);
    CHECK(entry != NULL);
    if (!entry)
        return;
    CHECK(zm_pread(mount, entry, buffer, sizeof buffer - 1, 0) == (long long)strlen(expected));
    CHECK(strcmp(buffer, expected) == 0);
}

static int count_entry(const zm_entry *entry, void *user)
{
    (void)entry;
    ++*(int *)user;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;
    int fd = open(argv[1], O_RDONLY);
    zm_mount *mount = zm_open(fd, argv[2], NULL);
    CHECK(mount != NULL);
    if (!mount)
        return 1;
    CHECK(zm_count(mount) == 3);
    check_entry(mount, "EP9/TSData/Res/a.txt", "alpha");
    check_entry(mount, "ep9\\tsdata\\res\\B.TXT", "bravo bravo");
    check_entry(mount, "Base/TSData/c.dat", "charlie");
    CHECK(zm_find(mount, "EP9/TSData/Res") == NULL);
    int listed = 0;
    zm_list(mount, "EP9/TSData", count_entry, &listed);
    CHECK(listed == 2);
    zm_close(mount);
    close(fd);
    puts(failures ? "zip index check FAILED" : "zip index check OK");
    return failures != 0;
}
