/* cheat_input: command validation, receipts and the prompt flow. See cheat_commands.h. */
#include "cheat_commands.h"

#include <string.h>

#define PROMPT_RAW_BYTES 1024
#define PROMPT_HEADER "Game console"
#define PROMPT_GUIDE "Enter a game command"

/* Length of the UTF-8 sequence at p (limit bounds the read), 0 if it is not well formed. */
static size_t sequence_length(const unsigned char *p, const unsigned char *limit)
{
    size_t length = p[0] < 0x80 ? 1 : (p[0] >= 0xC2 && p[0] <= 0xDF) ? 2 : (p[0] >= 0xE0 && p[0] <= 0xEF) ? 3
                  : (p[0] >= 0xF0 && p[0] <= 0xF4) ? 4 : 0;
    if (length == 0 || (size_t)(limit - p) < length)
        return 0;
    for (size_t index = 1; index < length; ++index)
        if ((p[index] & 0xC0) != 0x80)
            return 0;
    if ((p[0] == 0xE0 && p[1] < 0xA0) || (p[0] == 0xED && p[1] > 0x9F))
        return 0;
    if ((p[0] == 0xF0 && p[1] < 0x90) || (p[0] == 0xF4 && p[1] > 0x8F))
        return 0;
    return length;
}

enum cheat_validation cheat_validate_command(const char *text, char out[CHEAT_TEXT_BYTES])
{
    const unsigned char *start, *end, *p;
    unsigned units = 0;
    if (text == NULL)
        return CHEAT_EMPTY;
    for (start = (const unsigned char *)text; *start != '\0' && *start <= 0x20; ++start)
        ;
    for (end = start + strlen((const char *)start); end > start && end[-1] <= 0x20; --end)
        ;
    if (start == end)
        return CHEAT_EMPTY;
    for (p = start; p < end;) {
        size_t length;
        if (*p == '\n' || *p == '\r')
            return CHEAT_CONTROL_CHARACTER;
        length = sequence_length(p, end);
        if (length == 0)
            return CHEAT_BAD_UTF8;
        units += length == 4 ? 2 : 1;
        if (units > CHEAT_MAX_UNITS)
            return CHEAT_TOO_LONG;
        p += length;
    }
    memcpy(out, start, (size_t)(end - start));
    out[end - start] = '\0';
    return CHEAT_VALID;
}

struct cheat_receipt cheat_receipt_decode(uint64_t receipt)
{
    return (struct cheat_receipt){(uint8_t)(receipt & 0xFF), (uint32_t)(receipt >> 32)};
}

enum cheat_notice cheat_receipt_notice(uint8_t status)
{
    switch (status) {
    case CHEAT_STATUS_IN_PROGRESS: return CHEAT_NOTICE_NONE;
    case CHEAT_STATUS_CHANGED: return CHEAT_NOTICE_SENT;
    case CHEAT_STATUS_CANCELLED: return CHEAT_NOTICE_CANCELLED;
    case CHEAT_STATUS_BUSY: return CHEAT_NOTICE_WAIT;
    default: return CHEAT_NOTICE_REJECTED;
    }
}

enum cheat_prompt_status cheat_prompt_command(const struct text_input *input, const struct cheat_command *command,
                                              char out[CHEAT_TEXT_BYTES], enum cheat_validation *invalid)
{
    char raw[PROMPT_RAW_BYTES];
    struct text_input_request request = {PROMPT_HEADER, PROMPT_GUIDE, command != NULL ? command->input : "",
                                         CHEAT_MAX_UNITS};
    enum text_input_status asked;
    enum cheat_validation verdict;
    if (out == NULL)
        return CHEAT_PROMPT_UNAVAILABLE;
    out[0] = '\0';
    asked = text_input_ask(input, &request, raw, sizeof raw);
    if (asked == TEXT_INPUT_CANCELLED)
        return CHEAT_PROMPT_CANCELLED;
    if (asked != TEXT_INPUT_OK)
        return CHEAT_PROMPT_UNAVAILABLE;
    verdict = cheat_validate_command(raw, out);
    if (verdict == CHEAT_VALID)
        return CHEAT_PROMPT_OK;
    out[0] = '\0';
    if (invalid != NULL)
        *invalid = verdict;
    return CHEAT_PROMPT_INVALID;
}
