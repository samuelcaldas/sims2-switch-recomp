/* pad_trace: see pad_trace.h. */
#include "pad_trace.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void pad_trace_init(struct pad_trace *trace)
{
    memset(trace, 0, sizeof *trace);
}

static const char *mode_name(enum input_mode mode)
{
    return mode == INPUT_MODE_DOCKED ? "docked" : "handheld";
}

static bool state_changed(const struct pad_trace *trace, const struct hid_snapshot *snapshot, enum input_mode mode)
{
    return !trace->started || trace->mode != mode || trace->style_set != snapshot->pad_style_set
        || trace->attributes != snapshot->pad_attributes;
}

static bool stick_pushed(const struct hid_snapshot *snapshot)
{
    int32_t axes[4] = {snapshot->left_x, snapshot->left_y, snapshot->right_x, snapshot->right_y};
    for (int index = 0; index < 4; ++index)
        if (abs(axes[index]) >= PAD_TRACE_STICK_THRESHOLD)
            return true;
    return false;
}

static size_t write_state(struct pad_trace *trace, const struct hid_snapshot *snapshot, enum input_mode mode,
                          char *line, size_t capacity)
{
    trace->started = true;
    trace->mode = mode;
    trace->style_set = snapshot->pad_style_set;
    trace->attributes = snapshot->pad_attributes;
    return (size_t)snprintf(line, capacity, "SIMS2_SWITCH_INPUT pad state mode=%s style=0x%x attributes=0x%x",
                            mode_name(mode), (unsigned)snapshot->pad_style_set, (unsigned)snapshot->pad_attributes);
}

static size_t write_buttons(struct pad_trace *trace, const struct hid_snapshot *snapshot, char *line, size_t capacity)
{
    trace->buttons_seen = true;
    return (size_t)snprintf(line, capacity, "SIMS2_SWITCH_INPUT pad first-buttons mask=0x%llx",
                            (unsigned long long)snapshot->button_bits);
}

static size_t write_stick(struct pad_trace *trace, const struct hid_snapshot *snapshot, char *line, size_t capacity)
{
    trace->stick_seen = true;
    return (size_t)snprintf(line, capacity, "SIMS2_SWITCH_INPUT pad first-stick left=%d,%d right=%d,%d",
                            (int)snapshot->left_x, (int)snapshot->left_y, (int)snapshot->right_x, (int)snapshot->right_y);
}

static size_t next_line(struct pad_trace *trace, const struct hid_snapshot *snapshot, enum input_mode mode,
                        char *line, size_t capacity)
{
    if (state_changed(trace, snapshot, mode))
        return write_state(trace, snapshot, mode, line, capacity);
    if (!trace->buttons_seen && snapshot->button_bits != 0)
        return write_buttons(trace, snapshot, line, capacity);
    if (!trace->stick_seen && stick_pushed(snapshot))
        return write_stick(trace, snapshot, line, capacity);
    return 0;
}

static size_t budget_notice(char *line, size_t capacity)
{
    return (size_t)snprintf(line, capacity, "SIMS2_SWITCH_INPUT pad trace budget spent");
}

static size_t clipped(size_t written, size_t capacity)
{
    return written < capacity ? written : capacity - 1;
}

size_t pad_trace_observe(struct pad_trace *trace, const struct hid_snapshot *snapshot, enum input_mode mode,
                         char *line, size_t capacity)
{
    size_t written;
    if (!trace || !snapshot || !line || capacity == 0 || (unsigned)mode >= INPUT_MODE_COUNT)
        return 0;
    if (trace->lines >= PAD_TRACE_MAX_LINES)
        return 0;
    written = trace->lines + 1 == PAD_TRACE_MAX_LINES ? budget_notice(line, capacity)
                                                       : next_line(trace, snapshot, mode, line, capacity);
    if (written == 0)
        return 0;
    ++trace->lines;
    return clipped(written, capacity);
}
