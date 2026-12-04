/* Host check for cheat_commands, text_input and the scripted text_input (CheatCommands.java port). */
#include <stdio.h>
#include <string.h>

#include "check_support.h"
#include "cheat_commands.h"
#include "text_input_scripted.h"

static struct cheat_catalog catalog;

static enum cheat_parse_status parse(const char *const *rows, int count)
{
    return cheat_catalog_parse(&catalog, rows, count);
}

static void check_row_splitting(void) /* rows C1 C2 */
{
    const char *rows[] = {"kaching\tAdds 1000", "a\tb\tc", "plain"};
    CHECK_EQ(parse(rows, 3), CHEAT_PARSE_OK);
    CHECK_EQ(catalog.count, 4); /* a, kaching, plain, testingcheatsenabled */
    CHECK(strcmp(catalog.commands[0].name, "a") == 0);
    CHECK(strcmp(catalog.commands[0].help, "b\tc") == 0);   /* only the first tab splits */
    CHECK(strcmp(catalog.commands[1].help, "Adds 1000") == 0);
    CHECK(strcmp(catalog.commands[2].help, "") == 0);
    CHECK(strcmp(catalog.commands[2].input, "plain") == 0);
}

static void check_dedupe_is_exact_and_case_sensitive(void) /* row C3 */
{
    const char *rows[] = {"Money\tx", "Money\tx", "money\tx", "Money\ty"};
    CHECK_EQ(parse(rows, 4), CHEAT_PARSE_OK);
    CHECK_EQ(catalog.count, 4); /* three distinct rows + testing cheats */
}

static void check_testing_cheats_shortcut(void) /* rows C4 C5 */
{
    const char *none[] = {"x"};
    const char *present[] = {"TestingCheatsEnabled\tgame help", "x"};
    CHECK_EQ(parse(none, 1), CHEAT_PARSE_OK);
    CHECK_EQ(catalog.count, 2);
    CHECK(strcmp(catalog.commands[0].name, CHEAT_TESTING_CHEATS) == 0);
    CHECK(strcmp(catalog.commands[0].input, "boolProp testingcheatsenabled true") == 0);
    CHECK(strcmp(catalog.commands[0].help, "") == 0);
    CHECK_EQ(parse(present, 2), CHEAT_PARSE_OK);
    CHECK_EQ(catalog.count, 2); /* matched ignoring case, not added again */
    CHECK(strcmp(catalog.commands[0].input, "TestingCheatsEnabled") == 0);
}

static void check_sort_is_stable_and_case_insensitive(void) /* row C6 */
{
    const char *rows[] = {"b", "A", "a", "B\t2"};
    CHECK_EQ(parse(rows, 4), CHEAT_PARSE_OK);
    CHECK(strcmp(catalog.commands[0].name, "A") == 0);  /* input order kept for A, a */
    CHECK(strcmp(catalog.commands[1].name, "a") == 0);
    CHECK(strcmp(catalog.commands[2].name, "b") == 0);  /* b before B: input order */
    CHECK(strcmp(catalog.commands[3].name, "B") == 0);
    CHECK(strcmp(catalog.commands[4].name, CHEAT_TESTING_CHEATS) == 0);
}

static void check_null_and_empty_rows(void) /* row C7 */
{
    const char *rows[] = {NULL, "", "ok"};
    CHECK_EQ(parse(rows, 3), CHEAT_PARSE_OK);
    CHECK_EQ(catalog.count, 2);
    CHECK_EQ(parse(NULL, 0), CHEAT_PARSE_OK);
    CHECK_EQ(catalog.count, 1);
    CHECK_EQ(parse(NULL, 2), CHEAT_PARSE_BAD_ARGUMENT);
    CHECK_EQ(cheat_catalog_parse(NULL, rows, 3), CHEAT_PARSE_BAD_ARGUMENT);
    CHECK_EQ(parse(rows, -1), CHEAT_PARSE_BAD_ARGUMENT);
}

static void check_limits(void) /* rows C8 C9 C10 */
{
    static char storage[CHEAT_MAX_COMMANDS + 1][16];
    const char *rows[CHEAT_MAX_COMMANDS + 1];
    char long_name[80], long_help[700];
    CHECK_EQ(CHEAT_MAX_COMMANDS, 512); /* pinned literals, not just the macros */
    CHECK_EQ(CHEAT_NAME_BYTES, 64);
    CHECK_EQ(CHEAT_HELP_BYTES, 512);
    CHECK_EQ(CHEAT_MAX_UNITS, 128);
    const char *long_rows[2] = {long_name, long_help};
    for (int index = 0; index <= CHEAT_MAX_COMMANDS; ++index) {
        snprintf(storage[index], sizeof storage[index], "cmd%d", index);
        rows[index] = storage[index];
    }
    CHECK_EQ(parse(rows, CHEAT_MAX_COMMANDS - 1), CHEAT_PARSE_OK);
    CHECK_EQ(catalog.count, CHEAT_MAX_COMMANDS);
    catalog.count = 77;
    CHECK_EQ(parse(rows, CHEAT_MAX_COMMANDS), CHEAT_PARSE_TOO_MANY);
    CHECK_EQ(catalog.count, 77); /* untouched on error */
    memset(long_name, 'n', 64);
    long_name[64] = '\0';
    CHECK_EQ(parse(long_rows, 1), CHEAT_PARSE_NAME_TOO_LONG);
    long_name[63] = '\0';
    CHECK_EQ(parse(long_rows, 1), CHEAT_PARSE_OK);
    memcpy(long_help, "h\t", 2);
    for (int index = 0; index < 299; ++index)
        memcpy(long_help + 2 + 2 * index, "\xC3\xA9", 2);
    long_help[2 + 598] = '\0';
    CHECK_EQ(parse(long_rows + 1, 1), CHEAT_PARSE_OK);
    CHECK_EQ(strlen(catalog.commands[0].help), 510); /* 598 bytes cut to 511, back to a character boundary */
}

static int group_of(const char *name)
{
    struct cheat_command command = {{0}, {0}, {0}};
    snprintf(command.name, sizeof command.name, "%s", name);
    return cheat_command_group(&command);
}

static void check_groups(void) /* rows C11 C12 */
{
    static const struct { const char *name; int group; } cases[] = {
        {"KaChing", 0}, {"familyfunds", 0}, {"motivedecay", 0}, {"aspirationlevel", 0}, {"kachings", 7},
        {"aging", 1}, {"forcetwins", 1}, {"plumbbobtoggle", 1}, {"faceblendlimits", 1},
        {"moveobjects", 2}, {"roofslopeangle", 2}, {"deleteallobjects", 2}, {"sethighestallowedlevel", 2},
        {"createneighborhood", 3}, {"loadlot", 3}, {"terraintype", 3},
        {"sethour", 4}, {"displayanimlist", 4}, {"timeofday", 4}, {"bugjartimedecay", 4},
        {"bloom", 5}, {"aev", 5}, {"fog", 5}, {"lightmap", 5}, {"ehx", 7}, {"eh", 5},
        {"testingcheatsenabled", 6}, {"boolprop", 6}, {"help", 6}, {"gameversion", 6}, {"somethingprop", 6},
        {"unknowncmd", 7}, {"", 7}};
    for (size_t index = 0; index < sizeof cases / sizeof cases[0]; ++index)
        CHECK_EQ(group_of(cases[index].name), cases[index].group);
    CHECK(strcmp(cheat_group_label(0), "Money, needs and rewards") == 0);
    CHECK(strcmp(cheat_group_label(4), "Time and animation") == 0);
    CHECK(strcmp(cheat_group_label(7), "Diagnostics and other commands") == 0);
    CHECK(cheat_group_label(8) == NULL);
    CHECK(cheat_group_label(-1) == NULL);
}

static void check_title_and_help(void) /* rows C13..C17 */
{
    struct cheat_command plain = {"kaching", "Adds money", "kaching"}, bare = {"kaching", "", "kaching"};
    struct cheat_command testing = {"TestingCheatsEnabled", "", "x"};
    char out[600];
    CHECK_EQ(cheat_command_title(&plain, out, sizeof out), 7);
    CHECK(strcmp(out, "kaching") == 0);
    cheat_command_title(&testing, out, sizeof out);
    CHECK(strcmp(out, "Developer mode (testingcheatsenabled)") == 0);
    cheat_command_help(&plain, out, sizeof out);
    CHECK(strcmp(out, "kaching\n\nOriginal game syntax and help:\nAdds money") == 0);
    cheat_command_help(&bare, out, sizeof out);
    CHECK(strcmp(out, "kaching") == 0);
    cheat_command_help(&testing, out, sizeof out);
    CHECK(strstr(out, "Use true to enable developer mode and show the testingcheats checkbox in Live mode. "
                      "Use false to turn it off.") != NULL);
    CHECK(strstr(out, "Original game syntax") == NULL);
    snprintf(testing.help, sizeof testing.help, "syntax");
    cheat_command_help(&testing, out, sizeof out);
    CHECK(strstr(out, "Original game syntax and help:\nsyntax") != NULL);
}

static void check_help_truncation(void) /* row C18 */
{
    struct cheat_command plain = {"kaching", "Adds money", "kaching"};
    char out[10];
    size_t full = cheat_command_help(&plain, NULL, 0);
    CHECK_EQ(full, strlen("kaching\n\nOriginal game syntax and help:\nAdds money"));
    CHECK_EQ(cheat_command_help(&plain, out, sizeof out), full);
    CHECK_EQ(strlen(out), 9);
    CHECK(strncmp(out, "kaching\n\n", 9) == 0);
}

static void check_validation(void) /* rows C19..C27 */
{
    char out[CHEAT_TEXT_BYTES], big[600], emoji[CHEAT_TEXT_BYTES + 8];
    CHECK_EQ(cheat_validate_command("  kaching 1000 \n", out), CHEAT_VALID);
    CHECK(strcmp(out, "kaching 1000") == 0);
    CHECK_EQ(cheat_validate_command("\x01" "abc\x1f", out), CHEAT_VALID); /* String.trim strips <= 0x20 */
    CHECK(strcmp(out, "abc") == 0);
    CHECK_EQ(cheat_validate_command("", out), CHEAT_EMPTY);
    CHECK_EQ(cheat_validate_command("   \t\n", out), CHEAT_EMPTY);
    CHECK_EQ(cheat_validate_command(NULL, out), CHEAT_EMPTY);
    CHECK_EQ(cheat_validate_command("a\nb", out), CHEAT_CONTROL_CHARACTER);
    CHECK_EQ(cheat_validate_command("a\rb", out), CHEAT_CONTROL_CHARACTER);
    CHECK_EQ(cheat_validate_command("a\x7f" "b", out), CHEAT_VALID);
    memset(big, 'a', 128);
    big[128] = '\0';
    CHECK_EQ(cheat_validate_command(big, out), CHEAT_VALID);
    big[128] = 'a';
    big[129] = '\0';
    CHECK_EQ(cheat_validate_command(big, out), CHEAT_TOO_LONG);
    memset(big, 'a', 599);
    big[599] = '\0';
    CHECK_EQ(cheat_validate_command(big, out), CHEAT_TOO_LONG);
    for (int index = 0; index < 64; ++index)
        memcpy(emoji + 4 * index, "\xF0\x9F\x98\x80", 4);
    emoji[256] = '\0';
    CHECK_EQ(cheat_validate_command(emoji, out), CHEAT_VALID); /* 64 * 2 = 128 units */
    CHECK_EQ(strlen(out), 256);
    memcpy(emoji + 256, "\xF0\x9F\x98\x80", 5);
    CHECK_EQ(cheat_validate_command(emoji, out), CHEAT_TOO_LONG); /* 130 units */
    memset(emoji, 'a', 126);
    memcpy(emoji + 126, "\xF0\x9F\x98\x80", 5);
    CHECK_EQ(cheat_validate_command(emoji, out), CHEAT_VALID);   /* 126 + 2 = 128 */
    memset(emoji, 'a', 127);
    memcpy(emoji + 127, "\xF0\x9F\x98\x80", 5);
    CHECK_EQ(cheat_validate_command(emoji, out), CHEAT_TOO_LONG); /* 129 */
    CHECK_EQ(cheat_validate_command("\xEF\xBF\xBF", out), CHEAT_VALID); /* U+FFFF, one unit */
}

static void check_bad_utf8(void) /* row C28 */
{
    static const char *const bad[] = {"\xC0\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xE2\x82", "\x80", "a\xFF",
                                      "\xC1\xBF", "\xE0\x80\x80", "\xF0\x80\x80\x80"};
    char out[CHEAT_TEXT_BYTES];
    for (size_t index = 0; index < sizeof bad / sizeof bad[0]; ++index)
        CHECK_EQ(cheat_validate_command(bad[index], out), CHEAT_BAD_UTF8);
    CHECK_EQ(cheat_validate_command("\xC3\xA9", out), CHEAT_VALID);
    CHECK_EQ(cheat_validate_command("\xF4\x8F\xBF\xBF", out), CHEAT_VALID); /* U+10FFFF */
}

static void check_receipts(void) /* rows C29 C30 */
{
    struct cheat_receipt receipt = cheat_receipt_decode((uint64_t)5 << 32 | 2u);
    CHECK_EQ(receipt.status, 2);
    CHECK_EQ(receipt.serial, 5);
    receipt = cheat_receipt_decode(0xFFFFFFFF00000000ull | 0x1FFu);
    CHECK_EQ(receipt.status, 255);
    CHECK_EQ(receipt.serial, 0xFFFFFFFFu);
    CHECK_EQ(CHEAT_STATUS_UNKNOWN, 0);
    CHECK_EQ(CHEAT_STATUS_IN_PROGRESS, 1);
    CHECK_EQ(CHEAT_STATUS_CHANGED, 2);
    CHECK_EQ(CHEAT_STATUS_CANCELLED, 5);
    CHECK_EQ(CHEAT_STATUS_BUSY, 6);
    CHECK_EQ(CHEAT_STATUS_FAILED, 7);
    CHECK_EQ(cheat_receipt_notice(2), CHEAT_NOTICE_SENT);
    CHECK_EQ(cheat_receipt_notice(5), CHEAT_NOTICE_CANCELLED);
    CHECK_EQ(cheat_receipt_notice(6), CHEAT_NOTICE_WAIT);
    CHECK_EQ(cheat_receipt_notice(1), CHEAT_NOTICE_NONE);
    for (int status = 0; status < 256; ++status)
        if (status != 1 && status != 2 && status != 5 && status != 6)
            CHECK_EQ(cheat_receipt_notice((uint8_t)status), CHEAT_NOTICE_REJECTED);
}

static void check_prompt(void) /* rows C31..C37 */
{
    static const struct text_input_scripted_answer answers[] = {
        {TEXT_INPUT_OK, "  kaching \n"}, {TEXT_INPUT_CANCELLED, ""}, {TEXT_INPUT_FAILED, ""},
        {TEXT_INPUT_OK, "a\nb"}, {TEXT_INPUT_OK, "x"}, {TEXT_INPUT_UNAVAILABLE, ""}};
    struct text_input_scripted script;
    struct text_input input;
    struct cheat_command command = {"kaching", "", "boolProp kaching true"};
    enum cheat_validation reason = CHEAT_VALID;
    char out[CHEAT_TEXT_BYTES];
    text_input_scripted_init(&script, answers, 6);
    input = text_input_scripted_interface(&script);
    CHECK_EQ(cheat_prompt_command(&input, &command, out, &reason), CHEAT_PROMPT_OK);
    CHECK(strcmp(out, "kaching") == 0);
    CHECK(strcmp(script.last_initial, "boolProp kaching true") == 0);
    CHECK_EQ(script.last_max_units, CHEAT_MAX_UNITS);
    CHECK(script.last_header[0] != '\0');
    CHECK_EQ(cheat_prompt_command(&input, NULL, out, NULL), CHEAT_PROMPT_CANCELLED);
    CHECK(strcmp(script.last_initial, "") == 0);
    CHECK(out[0] == '\0');
    CHECK_EQ(cheat_prompt_command(&input, NULL, out, NULL), CHEAT_PROMPT_UNAVAILABLE);
    CHECK_EQ(cheat_prompt_command(&input, NULL, out, &reason), CHEAT_PROMPT_INVALID);
    CHECK_EQ(reason, CHEAT_CONTROL_CHARACTER);
    CHECK(out[0] == '\0');
    CHECK_EQ(cheat_prompt_command(&input, NULL, out, NULL), CHEAT_PROMPT_OK);
    CHECK_EQ(cheat_prompt_command(&input, NULL, out, NULL), CHEAT_PROMPT_UNAVAILABLE);
    CHECK_EQ(cheat_prompt_command(&input, NULL, out, NULL), CHEAT_PROMPT_UNAVAILABLE); /* script exhausted */
    CHECK_EQ(cheat_prompt_command(NULL, NULL, out, NULL), CHEAT_PROMPT_UNAVAILABLE);
}

static void check_oversize_answer(void) /* row C38 */
{
    static char huge[2000];
    struct text_input_scripted_answer answers[1] = {{TEXT_INPUT_OK, huge}};
    struct text_input_scripted script;
    struct text_input input;
    enum cheat_validation reason = CHEAT_VALID;
    char out[CHEAT_TEXT_BYTES];
    memset(huge, 'z', sizeof huge - 1);
    text_input_scripted_init(&script, answers, 1);
    input = text_input_scripted_interface(&script);
    CHECK_EQ(cheat_prompt_command(&input, NULL, out, &reason), CHEAT_PROMPT_INVALID);
    CHECK_EQ(reason, CHEAT_TOO_LONG);
}

static void check_text_input_arguments(void) /* row C39 */
{
    struct text_input_scripted script;
    struct text_input input;
    struct text_input_request request = {"h", "g", "i", 10};
    char out[8] = "junk";
    text_input_scripted_init(&script, NULL, 0);
    input = text_input_scripted_interface(&script);
    CHECK_EQ(text_input_ask(&input, &request, NULL, 8), TEXT_INPUT_BAD_REQUEST);
    CHECK_EQ(text_input_ask(&input, &request, out, 0), TEXT_INPUT_BAD_REQUEST);
    CHECK_EQ(text_input_ask(NULL, &request, out, 8), TEXT_INPUT_BAD_REQUEST);
    CHECK(out[0] == '\0');
    CHECK_EQ(text_input_ask(&input, NULL, out, 8), TEXT_INPUT_BAD_REQUEST);
    request.max_units = 0;
    CHECK_EQ(text_input_ask(&input, &request, out, 8), TEXT_INPUT_BAD_REQUEST);
    request.max_units = 10;
    request.guide = NULL;
    CHECK_EQ(text_input_ask(&input, &request, out, 8), TEXT_INPUT_BAD_REQUEST);
    CHECK_EQ(script.calls, 0);
}

int main(void)
{
    check_row_splitting();
    check_dedupe_is_exact_and_case_sensitive();
    check_testing_cheats_shortcut();
    check_sort_is_stable_and_case_insensitive();
    check_null_and_empty_rows();
    check_limits();
    check_groups();
    check_title_and_help();
    check_help_truncation();
    check_validation();
    check_bad_utf8();
    check_receipts();
    check_prompt();
    check_oversize_answer();
    check_text_input_arguments();
    return check_finish("cheat_commands");
}
