#include "switch_frame_stats.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void)
{
    uint8_t pixels[4 * 64] = {0};
    for (unsigned i = 0; i < 64; ++i) pixels[4 * i + 3] = 255;
    struct switch_frame_stats stats = switch_frame_stats_compute(pixels, 64);
    assert(stats.nonblack == 0 && stats.distinct == 1);
    uint64_t black_hash = stats.hash;
    for (unsigned i = 0; i < 64; ++i) pixels[4 * i] = (uint8_t)i;
    stats = switch_frame_stats_compute(pixels, 64);
    assert(stats.nonblack == 63 && stats.distinct == 64 && stats.hash != black_hash);
    assert(switch_frame_stats_compute(pixels, 64).hash == stats.hash);
    memset(pixels, 0, sizeof pixels);
    assert(switch_frame_stats_compute(pixels, 0).distinct == 0);
    return 0;
}
