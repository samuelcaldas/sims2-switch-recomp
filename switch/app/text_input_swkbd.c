/* text_input_swkbd: libnx swkbd adapter. See text_input_swkbd.h; built only for devkitA64. */
#include "text_input_swkbd.h"

#include <switch.h>

static enum text_input_status show_keyboard(void *user, const struct text_input_request *request, char *out,
                                            size_t capacity)
{
    SwkbdConfig keyboard;
    Result result;
    (void)user;
    if (R_FAILED(swkbdCreate(&keyboard, 0)))
        return TEXT_INPUT_UNAVAILABLE;
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetHeaderText(&keyboard, request->header);
    swkbdConfigSetGuideText(&keyboard, request->guide);
    swkbdConfigSetInitialText(&keyboard, request->initial);
    swkbdConfigSetStringLenMax(&keyboard, request->max_units);
    result = swkbdShow(&keyboard, out, capacity);
    swkbdClose(&keyboard);
    if (R_FAILED(result)) {
        out[0] = '\0';
        return TEXT_INPUT_FAILED;
    }
    return TEXT_INPUT_OK;
}

struct text_input text_input_swkbd_interface(void)
{
    return (struct text_input){NULL, show_keyboard};
}
