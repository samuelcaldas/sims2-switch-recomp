#ifndef SWITCH_FRAME_STATS_H
#define SWITCH_FRAME_STATS_H
#include <stddef.h>
#include <stdint.h>
struct switch_frame_stats { size_t nonblack, distinct; uint64_t hash; };
struct switch_frame_stats switch_frame_stats_compute(const uint8_t *rgba, size_t count);
void switch_frame_stats_enable(int enabled);
void switch_frame_stats_capture(int width, int height);
void switch_frame_stats_presented(void);
#endif
