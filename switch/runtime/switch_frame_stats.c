#include "switch_frame_stats.h"

/* FNV-1a over RGBA bytes; unique colors count RGB, ignoring alpha. */
struct switch_frame_stats switch_frame_stats_compute(const uint8_t *rgba, size_t count)
{
    struct switch_frame_stats result = {0, 0, UINT64_C(14695981039346656037)};
    for (size_t i = 0; i < count; ++i) {
        const uint8_t *pixel = rgba + 4 * i;
        result.nonblack += pixel[0] || pixel[1] || pixel[2];
        size_t j = 0;
        while (j < i && (rgba[4*j] != pixel[0] || rgba[4*j+1] != pixel[1] || rgba[4*j+2] != pixel[2])) ++j;
        result.distinct += j == i;
        for (unsigned k = 0; k < 4; ++k) result.hash = (result.hash ^ pixel[k]) * UINT64_C(1099511628211);
    }
    return result;
}
