#ifndef SWITCH_GLES_PIXELS_H
#define SWITCH_GLES_PIXELS_H

#include <stdint.h>

enum { GLES_SAMPLE_COUNT = 3 };
int switch_gles_check_pixels(const uint8_t samples[GLES_SAMPLE_COUNT][4],
                             uint32_t *checksum);

#endif
