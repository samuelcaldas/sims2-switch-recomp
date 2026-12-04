/* cheat_commands: pure C port of android/app/src/org/sims2/port/CheatCommands.java plus the
 * validation and receipt handling that GameActivity wrapped around it.
 *
 * Purpose: turn the game's cheat catalog rows ("name<TAB>help") into a sorted, grouped list, and
 * turn text typed by the player into a command the game accepts (cheat_encode in
 * android/host/sims2_cheats.c: 1..128 UTF-16 units, no lone surrogates). Receipts from the game
 * map to player messages. Prompting goes through text_input (swkbd on Switch).
 * DEVIATION: Russian titles, help and group labels are NOT PORTED (the Switch UI has its own
 * locale layer); names sort by ASCII case folding on UTF-8 bytes (Java used UTF-16 folding).
 * Limits: 512 commands, names up to 63 bytes, help up to 511 bytes (cut at a UTF-8 boundary).
 * Failure: cheat_parse_status / cheat_validation / cheat_prompt_status; nothing partial is kept.
 */
#ifndef SWITCH_APP_CHEAT_COMMANDS_H
#define SWITCH_APP_CHEAT_COMMANDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "text_input.h"

#define CHEAT_MAX_COMMANDS 512
#define CHEAT_NAME_BYTES 64
#define CHEAT_HELP_BYTES 512
#define CHEAT_INPUT_BYTES CHEAT_NAME_BYTES
#define CHEAT_GROUP_COUNT 8
#define CHEAT_MAX_UNITS 128
#define CHEAT_TEXT_BYTES 513 /* same buffer size as cheat_encode; 128 units are at most 384 UTF-8 bytes */
#define CHEAT_TESTING_CHEATS "testingcheatsenabled"

struct cheat_command {
    char name[CHEAT_NAME_BYTES];
    char help[CHEAT_HELP_BYTES];
    char input[CHEAT_INPUT_BYTES]; /* what the console is prefilled with: the name, or a full command */
};

struct cheat_catalog {
    struct cheat_command commands[CHEAT_MAX_COMMANDS];
    int count;
};

enum cheat_parse_status { CHEAT_PARSE_OK = 0, CHEAT_PARSE_TOO_MANY, CHEAT_PARSE_NAME_TOO_LONG, CHEAT_PARSE_BAD_ARGUMENT };

/* Parse rows (NULL and empty rows skipped, exact duplicates dropped), add the testingcheatsenabled
 * shortcut when missing, sort by name ignoring ASCII case (stable). `rows` may be NULL when count is 0. */
enum cheat_parse_status cheat_catalog_parse(struct cheat_catalog *catalog, const char *const *rows, int count);

/* Group 0..7 of a command (first matching rule wins), see the Java group(). */
int cheat_command_group(const struct cheat_command *command);

/* English group label, NULL for an out-of-range group. */
const char *cheat_group_label(int group);

/* Title line: the name, or "Developer mode (testingcheatsenabled)" for the testing shortcut. */
size_t cheat_command_title(const struct cheat_command *command, char *out, size_t capacity);

/* Help text as the Java builds it. snprintf semantics: returns the full length, output truncated. */
size_t cheat_command_help(const struct cheat_command *command, char *out, size_t capacity);

enum cheat_validation { CHEAT_VALID = 0, CHEAT_EMPTY, CHEAT_CONTROL_CHARACTER, CHEAT_BAD_UTF8, CHEAT_TOO_LONG };

/* Trim (bytes <= 0x20 at both ends, like String.trim), then check. On CHEAT_VALID `out` holds the
 * trimmed command. Interior CR/LF is rejected; invalid UTF-8 (overlong, surrogates, > U+10FFFF) is rejected;
 * length counts UTF-16 units (non-BMP is 2). */
enum cheat_validation cheat_validate_command(const char *text, char out[CHEAT_TEXT_BYTES]);

enum cheat_status { /* values match S2_SLIDER_* in android/host/sims2_settings.h */
    CHEAT_STATUS_UNKNOWN = 0, CHEAT_STATUS_IN_PROGRESS = 1, CHEAT_STATUS_CHANGED = 2, CHEAT_STATUS_LIMIT = 3,
    CHEAT_STATUS_REJECTED = 4, CHEAT_STATUS_CANCELLED = 5, CHEAT_STATUS_BUSY = 6, CHEAT_STATUS_FAILED = 7
};

struct cheat_receipt {
    uint8_t status;
    uint32_t serial;
};

enum cheat_notice { CHEAT_NOTICE_NONE, CHEAT_NOTICE_SENT, CHEAT_NOTICE_CANCELLED, CHEAT_NOTICE_WAIT, CHEAT_NOTICE_REJECTED };

/* status = low 8 bits, serial = high 32 bits. */
struct cheat_receipt cheat_receipt_decode(uint64_t receipt);

/* IN_PROGRESS has no notice yet (the request is still queued); the others as in handleCheatReceipt. */
enum cheat_notice cheat_receipt_notice(uint8_t status);

enum cheat_prompt_status { CHEAT_PROMPT_OK = 0, CHEAT_PROMPT_CANCELLED, CHEAT_PROMPT_INVALID, CHEAT_PROMPT_UNAVAILABLE };

/* Ask for a command (prefilled with `command->input` when given) and validate the answer.
 * `invalid` receives the cheat_validation reason when the status is INVALID. */
enum cheat_prompt_status cheat_prompt_command(const struct text_input *input, const struct cheat_command *command,
                                              char out[CHEAT_TEXT_BYTES], enum cheat_validation *invalid);

#endif
