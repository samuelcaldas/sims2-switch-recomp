#include <stdio.h>
#include <string.h>
#include <switch.h>
#include "text_input_swkbd.h"

static void emit(const char *message)
{
    svcOutputDebugString(message, strlen(message));
}

int main(void)
{
    char answer[64], status[96];
    const struct text_input_request request = {"Input probe", "Enter text", "", 16};
    struct text_input keyboard = text_input_swkbd_interface();
    emit("SIMS2_SWITCH_SWKBD stage=request");
    enum text_input_status result = text_input_ask(&keyboard, &request, answer, sizeof answer);
    snprintf(status, sizeof status, "SIMS2_SWITCH_SWKBD_DONE status=%d bytes=%zu", result, strlen(answer));
    emit(status);
    return result == TEXT_INPUT_FAILED;
}
