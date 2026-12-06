#include "switch_screen_size.h"
#include <errno.h>
#include <stdlib.h>

static int positive(const char *text, long *value)
{
    if (!text || !*text)
        return 0;
    char *end;
    errno = 0;
    *value = strtol(text, &end, 10);
    return !errno && !*end && *value > 0;
}

static int clamp(long value, int low, int high)
{
    return value < low ? low : value > high ? high : (int)value;
}

void switch_screen_size_parse(const char *width_text, const char *height_text, int *width, int *height)
{
    long w, h;
    *width = SWITCH_SCREEN_DEFAULT_WIDTH;
    *height = SWITCH_SCREEN_DEFAULT_HEIGHT;
    if (!positive(width_text, &w) || !positive(height_text, &h))
        return;
    *width = clamp(w, SWITCH_SCREEN_MIN_WIDTH, SWITCH_SCREEN_MAX_WIDTH);
    *height = clamp(h, SWITCH_SCREEN_MIN_HEIGHT, SWITCH_SCREEN_MAX_HEIGHT);
}

void switch_screen_size_from_env(int *width, int *height)
{
    switch_screen_size_parse(getenv("S2_SCREEN_WIDTH"), getenv("S2_SCREEN_HEIGHT"), width, height);
}
