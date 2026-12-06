/* Host check for pad_trace: the few log lines that say what the controller gave the port (the style set
 * libnx recognised, handheld or docked, the first button, the first stick push). Pure; no libnx. */
#include <string.h>

#include "check_support.h"
#include "pad_trace.h"

static struct hid_snapshot quiet_snapshot(void)
{
    struct hid_snapshot snapshot;
    memset(&snapshot, 0, sizeof snapshot);
    snapshot.pad_style_set = 0x4;
    snapshot.pad_attributes = 0x1;
    return snapshot;
}

static size_t observe(struct pad_trace *trace, const struct hid_snapshot *snapshot, enum input_mode mode, char *line)
{
    memset(line, 'x', PAD_TRACE_LINE_BYTES);
    return pad_trace_observe(trace, snapshot, mode, line, PAD_TRACE_LINE_BYTES);
}

static void the_first_observation_logs_the_state_once(void)
{
    struct pad_trace trace;
    struct hid_snapshot snapshot = quiet_snapshot();
    char line[PAD_TRACE_LINE_BYTES];
    pad_trace_init(&trace);
    CHECK(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line) > 0);
    CHECK(strstr(line, "SIMS2_SWITCH_INPUT pad state") == line);
    CHECK(strstr(line, "mode=handheld") != NULL);
    CHECK(strstr(line, "style=0x4") != NULL);
    CHECK(strstr(line, "attributes=0x1") != NULL);
    CHECK_EQ(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), 0);
}

static void a_controller_the_port_does_not_see_logs_style_zero(void)
{
    struct pad_trace trace;
    struct hid_snapshot snapshot = quiet_snapshot();
    char line[PAD_TRACE_LINE_BYTES];
    snapshot.pad_style_set = 0;
    snapshot.pad_attributes = 0;
    pad_trace_init(&trace);
    CHECK(observe(&trace, &snapshot, INPUT_MODE_DOCKED, line) > 0);
    CHECK(strstr(line, "mode=docked") != NULL);
    CHECK(strstr(line, "style=0x0") != NULL);
}

static void a_change_of_style_attributes_or_mode_logs_a_new_state(void)
{
    struct pad_trace trace;
    struct hid_snapshot snapshot = quiet_snapshot();
    char line[PAD_TRACE_LINE_BYTES];
    pad_trace_init(&trace);
    observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line);
    snapshot.pad_style_set = 0x1;
    CHECK(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line) > 0);
    snapshot.pad_attributes = 0x3;
    CHECK(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line) > 0);
    CHECK(observe(&trace, &snapshot, INPUT_MODE_DOCKED, line) > 0);
    CHECK_EQ(observe(&trace, &snapshot, INPUT_MODE_DOCKED, line), 0);
}

static void the_first_button_is_logged_once(void)
{
    struct pad_trace trace;
    struct hid_snapshot snapshot = quiet_snapshot();
    char line[PAD_TRACE_LINE_BYTES];
    pad_trace_init(&trace);
    observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line);
    snapshot.button_bits = 0x1;
    CHECK(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line) > 0);
    CHECK(strstr(line, "pad first-buttons mask=0x1") != NULL);
    snapshot.button_bits = 0x4;
    CHECK_EQ(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), 0);
}

static void the_first_stick_push_is_logged_once_and_noise_is_not(void)
{
    struct pad_trace trace;
    struct hid_snapshot snapshot = quiet_snapshot();
    char line[PAD_TRACE_LINE_BYTES];
    pad_trace_init(&trace);
    observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line);
    snapshot.left_x = PAD_TRACE_STICK_THRESHOLD - 1;
    CHECK_EQ(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), 0);
    snapshot.right_y = -PAD_TRACE_STICK_THRESHOLD;
    CHECK(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line) > 0);
    CHECK(strstr(line, "pad first-stick left=7999,0 right=0,-8000") != NULL);
    CHECK_EQ(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), 0);
}

static void the_state_line_comes_before_button_and_stick_lines(void)
{
    struct pad_trace trace;
    struct hid_snapshot snapshot = quiet_snapshot();
    char line[PAD_TRACE_LINE_BYTES];
    pad_trace_init(&trace);
    snapshot.button_bits = 0x2;
    snapshot.left_x = 30000;
    CHECK(strstr((observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), line), "pad state") != NULL);
    CHECK(strstr((observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), line), "pad first-buttons") != NULL);
    CHECK(strstr((observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), line), "pad first-stick") != NULL);
    CHECK_EQ(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), 0);
}

static void the_trace_stops_after_its_line_budget_with_one_notice(void)
{
    struct pad_trace trace;
    struct hid_snapshot snapshot = quiet_snapshot();
    char line[PAD_TRACE_LINE_BYTES];
    unsigned logged = 0;
    pad_trace_init(&trace);
    for (unsigned change = 0; change < PAD_TRACE_MAX_LINES * 3; ++change) {
        snapshot.pad_attributes = change;
        logged += observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line) > 0;
    }
    CHECK_EQ(logged, PAD_TRACE_MAX_LINES);
    snapshot.pad_attributes = 0xFFFF;
    CHECK_EQ(observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line), 0);
}

static void bad_arguments_and_tiny_buffers_never_write_out_of_bounds(void)
{
    struct pad_trace trace;
    struct hid_snapshot snapshot = quiet_snapshot();
    char guarded[16];
    char line[PAD_TRACE_LINE_BYTES];
    pad_trace_init(&trace);
    CHECK_EQ(pad_trace_observe(NULL, &snapshot, INPUT_MODE_HANDHELD, line, sizeof line), 0);
    CHECK_EQ(pad_trace_observe(&trace, NULL, INPUT_MODE_HANDHELD, line, sizeof line), 0);
    CHECK_EQ(pad_trace_observe(&trace, &snapshot, INPUT_MODE_HANDHELD, NULL, sizeof line), 0);
    CHECK_EQ(pad_trace_observe(&trace, &snapshot, INPUT_MODE_HANDHELD, line, 0), 0);
    CHECK_EQ(pad_trace_observe(&trace, &snapshot, INPUT_MODE_COUNT, line, sizeof line), 0);
    memset(guarded, 'x', sizeof guarded);
    CHECK(pad_trace_observe(&trace, &snapshot, INPUT_MODE_HANDHELD, guarded, 8) < 8);
    CHECK_EQ(guarded[8], 'x');
    CHECK_EQ(strnlen(guarded, 8), strlen(guarded));
}

int main(void)
{
    the_first_observation_logs_the_state_once();
    a_controller_the_port_does_not_see_logs_style_zero();
    a_change_of_style_attributes_or_mode_logs_a_new_state();
    the_first_button_is_logged_once();
    the_first_stick_push_is_logged_once_and_noise_is_not();
    the_state_line_comes_before_button_and_stick_lines();
    the_trace_stops_after_its_line_budget_with_one_notice();
    bad_arguments_and_tiny_buffers_never_write_out_of_bounds();
    return check_finish("pad_trace");
}
