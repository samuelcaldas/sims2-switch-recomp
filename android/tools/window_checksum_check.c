/* Host check for window_checksum (FNV-1a 64). */
#include "window_selftest.h"

#include <stdio.h>
#include <stdlib.h>

static void expect(int condition, const char *what)
{
    if (condition)
        return;
    fprintf(stderr, "FAIL: %s\n", what);
    exit(1);
}

int main(void)
{
    uint8_t letter = 'a';
    uint8_t pattern[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint64_t before = window_checksum(pattern, sizeof pattern);

    expect(window_checksum(NULL, 0) == 0xcbf29ce484222325ull, "empty input is the FNV offset basis");
    expect(window_checksum(&letter, 1) == 0xaf63dc4c8601ec8cull, "FNV-1a of \"a\"");
    pattern[5] ^= 0x01;
    expect(window_checksum(pattern, sizeof pattern) != before, "a corrupted byte changes the checksum");
    puts("window_checksum checks passed");
    return 0;
}
