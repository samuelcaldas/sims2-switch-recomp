#include "input_script.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>

static bool number(const char **line, int64_t minimum, int64_t maximum, int64_t *value)
{
    char *end;
    errno = 0;
    int64_t parsed = strtoll(*line, &end, 0);
    if (end == *line || errno || parsed < minimum || parsed > maximum)
        return false;
    if (*end && !isspace((unsigned char)*end))
        return false;
    while (isspace((unsigned char)*end))
        ++end;
    *line = end;
    *value = parsed;
    return true;
}

static bool sticks(const char **line, struct hid_snapshot *snapshot)
{
    int32_t *axes[] = {&snapshot->left_x, &snapshot->left_y, &snapshot->right_x, &snapshot->right_y};
    int64_t value;
    for (size_t index = 0; index < sizeof axes / sizeof axes[0]; ++index) {
        if (!number(line, -HID_STICK_MAX, HID_STICK_MAX, &value))
            return false;
        *axes[index] = value;
    }
    return true;
}

static bool touch(const char **line, struct hid_snapshot *snapshot)
{
    int64_t id, x, y;
    if (snapshot->touch_count == INPUT_FRAME_MAX_TOUCH_POINTS ||
        !number(line, 0, UINT32_MAX, &id) || !number(line, 0, 1279, &x) || !number(line, 0, 719, &y))
        return false;
    for (uint32_t index = 0; index < snapshot->touch_count; ++index)
        if (snapshot->touches[index].finger_id == id)
            return false;
    snapshot->touches[snapshot->touch_count++] = (struct hid_raw_touch){id, x, y};
    return true;
}

enum script_status input_script_parse(struct input_script *script, const char *line)
{
    int64_t index, mode, buttons;
    struct input_script next = {.started = true};
    if (!number(&line, 0, UINT32_MAX, &index) || !number(&line, 0, INPUT_MODE_COUNT - 1, &mode) ||
        !number(&line, 0, HID_BUTTON_MASK, &buttons) || !sticks(&line, &next.snapshot))
        return SCRIPT_VALUE;
    if (index != (script->started ? (int64_t)script->index + 1 : 0))
        return SCRIPT_ORDER;
    while (*line)
        if (mode != INPUT_MODE_HANDHELD || !touch(&line, &next.snapshot))
            return SCRIPT_VALUE;
    next.index = index;
    next.mode = mode;
    next.snapshot.button_bits = buttons;
    *script = next;
    return SCRIPT_OK;
}

enum input_frame_status input_script_frame(const struct input_script *script, uint32_t index,
                                           uint64_t now_ms, struct input_frame *frame)
{
    if (!script->started || index != script->index)
        return INPUT_FRAME_BAD_VALUE;
    return hid_snapshot_to_frame(&script->snapshot, now_ms, script->mode, frame);
}
