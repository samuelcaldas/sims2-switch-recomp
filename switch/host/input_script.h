#ifndef SWITCH_HOST_INPUT_SCRIPT_H
#define SWITCH_HOST_INPUT_SCRIPT_H

#include "hid_snapshot.h"

enum script_status { SCRIPT_OK, SCRIPT_VALUE, SCRIPT_ORDER };

struct input_script {
    struct hid_snapshot snapshot;
    enum input_mode mode;
    uint32_t index;
    bool started;
};

/* Parse one complete snapshot. The first frame is 0 and subsequent frames are consecutive.
 * Failure leaves the previous snapshot intact. */
enum script_status input_script_parse(struct input_script *script, const char *line);
enum input_frame_status input_script_frame(const struct input_script *script, uint32_t index,
                                           uint64_t now_ms, struct input_frame *frame);

#endif
