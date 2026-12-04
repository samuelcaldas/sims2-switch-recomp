#include "input_script.h"
#include <assert.h>
#include <string.h>

static void check_script(void)
{
    struct input_script script = {0};
    struct input_frame frame;
    const char *line = "0 0 0x20 0 0 0 0 12 640 360\n";
    assert(input_script_parse(&script, line) == SCRIPT_OK);
    assert(input_script_frame(&script, 0, 1000, &frame) == INPUT_FRAME_OK);
    assert(frame.timestamp_ms == 1000 && frame.touch_count == 1);
    assert(frame.touches[0].id == 12 && frame.button_mask == 32);
    assert(input_script_parse(&script, "0 1 0 0 0 0 0") == SCRIPT_ORDER);
    assert(input_script_parse(&script, "1 1 0 32767 0 0 0") == SCRIPT_OK);
    assert(input_script_frame(&script, 1, 1016, &frame) == INPUT_FRAME_OK);
    assert(frame.mode == INPUT_MODE_DOCKED && frame.left_stick.x == 1 && frame.touch_count == 0);
    assert(input_script_parse(&script, "2 0 0 0 0 0 2147483648") == SCRIPT_VALUE);
    assert(input_script_parse(&script, "2 0 0 0 0 0 0 1 15") == SCRIPT_VALUE);
    assert(script.index == 1);
}

int main(void)
{
    check_script();
    return 0;
}
