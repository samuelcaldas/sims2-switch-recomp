/* text_input_scripted: replay implementation of text_input. See text_input_scripted.h. */
#include "text_input_scripted.h"

#include <string.h>

static void remember(char *field, const char *text)
{
    strncpy(field, text, TEXT_INPUT_SCRIPTED_FIELD - 1);
    field[TEXT_INPUT_SCRIPTED_FIELD - 1] = '\0';
}

static enum text_input_status replay(void *user, const struct text_input_request *request, char *out,
                                     size_t capacity)
{
    struct text_input_scripted *script = user;
    const struct text_input_scripted_answer *answer;
    remember(script->last_initial, request->initial);
    remember(script->last_header, request->header);
    script->last_max_units = request->max_units;
    if (script->calls >= script->answer_count) {
        ++script->calls;
        return TEXT_INPUT_FAILED;
    }
    answer = &script->answers[script->calls++];
    if (answer->status != TEXT_INPUT_OK)
        return answer->status;
    strncpy(out, answer->text, capacity - 1);
    out[capacity - 1] = '\0';
    return TEXT_INPUT_OK;
}

void text_input_scripted_init(struct text_input_scripted *script, const struct text_input_scripted_answer *answers,
                              int answer_count)
{
    memset(script, 0, sizeof *script);
    script->answers = answers;
    script->answer_count = answer_count;
}

struct text_input text_input_scripted_interface(struct text_input_scripted *script)
{
    return (struct text_input){script, replay};
}
