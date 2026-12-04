#include <stdio.h>
#include <string.h>
#include <switch.h>
#include "text_input_scripted.h"
#include "text_input_swkbd.h"

static void emit(const char *message)
{
    svcOutputDebugString(message, strlen(message));
}

static bool read_scripted_answer(char *answer, size_t capacity)
{
    char line[256];
    FILE *file = fopen("sdmc:/switch/sims2/input.txt", "r");
    if (!file) return false;
    while (fgets(line, sizeof line, file)) {
        if (strncmp(line, "text=", 5)) continue;
        line[strcspn(line, "\r\n")] = 0;
        snprintf(answer, capacity, "%s", line + 5);
        fclose(file);
        return true;
    }
    fclose(file);
    return false;
}

int main(void)
{
    char answer[64], scripted_text[64], status[96];
    const struct text_input_request request = {"Input probe", "Enter text", "", 16};
    struct text_input_scripted replay;
    struct text_input_scripted_answer scripted[] = {{TEXT_INPUT_OK, scripted_text}};
    bool has_script = read_scripted_answer(scripted_text, sizeof scripted_text);
    struct text_input keyboard;
    if (has_script) {
        text_input_scripted_init(&replay, scripted, 1);
        keyboard = text_input_scripted_interface(&replay);
    } else {
        keyboard = text_input_swkbd_interface();
    }
    emit("SIMS2_SWITCH_SWKBD stage=request");
    enum text_input_status result = text_input_ask(&keyboard, &request, answer, sizeof answer);
    snprintf(status, sizeof status, "SIMS2_SWITCH_SWKBD_DONE source=%s status=%d bytes=%zu",
             has_script ? "scripted" : "applet", result, strlen(answer));
    emit(status);
    return result == TEXT_INPUT_FAILED;
}
