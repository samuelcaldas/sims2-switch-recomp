/* text_input_scripted: a text_input that replays a fixed list of answers. Test double only; also
 * records how often it was asked and the last request, so tests can assert what the player saw. */
#ifndef SWITCH_APP_TEXT_INPUT_SCRIPTED_H
#define SWITCH_APP_TEXT_INPUT_SCRIPTED_H

#include "text_input.h"

#define TEXT_INPUT_SCRIPTED_FIELD 160

struct text_input_scripted_answer {
    enum text_input_status status;
    const char *text; /* used when status is OK; truncated to the caller capacity */
};

struct text_input_scripted {
    const struct text_input_scripted_answer *answers;
    int answer_count, calls;
    char last_initial[TEXT_INPUT_SCRIPTED_FIELD];
    char last_header[TEXT_INPUT_SCRIPTED_FIELD];
    uint32_t last_max_units;
};

/* The script is not copied; it must outlive the double. Running past the end answers FAILED. */
void text_input_scripted_init(struct text_input_scripted *script, const struct text_input_scripted_answer *answers,
                              int answer_count);

struct text_input text_input_scripted_interface(struct text_input_scripted *script);

#endif
