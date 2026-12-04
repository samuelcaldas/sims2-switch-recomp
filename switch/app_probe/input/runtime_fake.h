#ifndef SWITCH_RUNTIME_FAKE_H
#define SWITCH_RUNTIME_FAKE_H
#include <stdint.h>

struct runtime_counts {
    unsigned down, up, warps, keys, cameras;
};
extern struct runtime_counts runtime_counts;
#endif
