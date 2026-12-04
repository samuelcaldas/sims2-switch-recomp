/* text_input: pure interface for "ask the player for one line of text".
 *
 * Purpose: replaces Android's EditText/AlertDialog (GameActivity cheat console) with a small
 * interface so the pure logic never touches libnx. Implementations: text_input_scripted (tests)
 * and text_input_swkbd (libnx swkbd adapter, compile-checked only).
 * Contract: the answer is written NUL-terminated into `out` (capacity bytes, UTF-8). `max_units`
 * is the limit in UTF-16 units the implementation should enforce (the game takes 128).
 * Failure: text_input_status; `out` is empty unless OK. CANCELLED and FAILED both mean no text.
 */
#ifndef SWITCH_APP_TEXT_INPUT_H
#define SWITCH_APP_TEXT_INPUT_H

#include <stddef.h>
#include <stdint.h>

enum text_input_status {
    TEXT_INPUT_OK = 0,
    TEXT_INPUT_CANCELLED,   /* the player dismissed the keyboard */
    TEXT_INPUT_UNAVAILABLE, /* no keyboard can be shown right now */
    TEXT_INPUT_BAD_REQUEST, /* NULL fields, zero capacity or zero limit */
    TEXT_INPUT_FAILED       /* the platform reported an error */
};

struct text_input_request {
    const char *header;  /* title line */
    const char *guide;   /* hint shown while empty */
    const char *initial; /* prefilled text, may be "" */
    uint32_t max_units;
};

struct text_input {
    void *user;
    enum text_input_status (*request)(void *user, const struct text_input_request *request, char *out,
                                      size_t capacity);
};

/* Validate the arguments, clear `out`, then call the implementation. */
enum text_input_status text_input_ask(const struct text_input *input, const struct text_input_request *request,
                                      char *out, size_t capacity);

#endif
