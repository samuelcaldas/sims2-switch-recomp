/* text_input: argument validation in front of every implementation. See text_input.h. */
#include "text_input.h"

enum text_input_status text_input_ask(const struct text_input *input, const struct text_input_request *request,
                                      char *out, size_t capacity)
{
    if (out == NULL || capacity == 0)
        return TEXT_INPUT_BAD_REQUEST;
    out[0] = '\0';
    if (input == NULL || input->request == NULL || request == NULL)
        return TEXT_INPUT_BAD_REQUEST;
    if (request->header == NULL || request->guide == NULL || request->initial == NULL || request->max_units == 0)
        return TEXT_INPUT_BAD_REQUEST;
    return input->request(input->user, request, out, capacity);
}
