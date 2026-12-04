#include "pixels.h"
#include <string.h>

int switch_gles_check_pixels(const uint8_t samples[GLES_SAMPLE_COUNT][4],
                             uint32_t *checksum)
{
    static const uint8_t expected[GLES_SAMPLE_COUNT][4] = {
        {32, 64, 128, 255}, {255, 0, 0, 255}, {0, 255, 0, 255},
    };
    if (memcmp(samples, expected, sizeof expected) != 0)
        return 0;
    uint32_t hash = UINT32_C(2166136261);
    for (unsigned pixel = 0; pixel < GLES_SAMPLE_COUNT; ++pixel)
        for (unsigned channel = 0; channel < 4; ++channel)
            hash = (hash ^ samples[pixel][channel]) * UINT32_C(16777619);
    *checksum = hash;
    return 1;
}
