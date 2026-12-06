/* Host check for trap_facts: the extra lines a guest trap prints on the console (what the one-slot icall
 * record held, what guest low memory reads, the words around EBP). Pure; the guest is a fake word map. */
#include <string.h>

#include "check_support.h"
#include "trap_facts.h"

struct fake_guest {
    uint32_t address[8];
    uint32_t value[8];
    int count;
};

static int read_word(void *user, uint32_t address, uint32_t *value)
{
    const struct fake_guest *guest = user;
    for (int index = 0; index < guest->count; ++index) {
        if (guest->address[index] != address)
            continue;
        *value = guest->value[index];
        return 1;
    }
    return 0;
}

static void put(struct fake_guest *guest, uint32_t address, uint32_t value)
{
    guest->address[guest->count] = address;
    guest->value[guest->count++] = value;
}

static void the_icall_record_names_both_ends(void)
{
    char line[TRAP_FACTS_LINE_BYTES];
    CHECK(trap_facts_icall(line, sizeof line, 0xA0C3093Au, 0xFFFFFFFFu) > 0);
    CHECK(strcmp(line, "[trap-facts] icall-slot from=A0C3093A to=FFFFFFFF") == 0);
}

static void low_memory_facts_print_each_word_or_unreadable(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    put(&guest, 0, 0xFFFFFFFFu);
    put(&guest, 0x24, 0x12345678u);
    CHECK(trap_facts_low_memory(line, sizeof line, read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] low-memory [0]=FFFFFFFF [4]=unreadable [23]=unreadable [24]=12345678") == 0);
}

static void words_around_a_base_cover_the_requested_offsets(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    const int32_t offsets[] = {0x58, 0x5C, 0x60};
    put(&guest, 0x1000 + 0x58, 0xAAu);
    put(&guest, 0x1000 + 0x5C, 0u);
    CHECK(trap_facts_words(line, sizeof line, "ebp", 0x1000, offsets, 3, read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] ebp=00001000 +58=000000AA +5C=00000000 +60=unreadable") == 0);
}

static void negative_offsets_print_with_a_minus_sign(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    const int32_t offsets[] = {-8, -4};
    put(&guest, 0x2000 - 8, 7u);
    CHECK(trap_facts_words(line, sizeof line, "ebp", 0x2000, offsets, 2, read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] ebp=00002000 -8=00000007 -4=unreadable") == 0);
}

static void a_base_near_the_top_of_the_address_space_does_not_wrap(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    const int32_t offsets[] = {0x10};
    put(&guest, 0x0Cu, 1u);
    CHECK(trap_facts_words(line, sizeof line, "esp", 0xFFFFFFFCu, offsets, 1, read_word, &guest) > 0);
    CHECK(strstr(line, "+10=unreadable") != NULL);
}

static void bad_arguments_and_tiny_buffers_write_nothing_out_of_bounds(void)
{
    struct fake_guest guest = {0};
    char tiny[8];
    char line[TRAP_FACTS_LINE_BYTES];
    const int32_t offsets[] = {0};
    memset(tiny, 'x', sizeof tiny);
    CHECK_EQ(trap_facts_icall(NULL, 10, 1, 2), 0);
    CHECK_EQ(trap_facts_icall(line, 0, 1, 2), 0);
    CHECK_EQ(trap_facts_low_memory(line, sizeof line, NULL, &guest), 0);
    CHECK_EQ(trap_facts_words(line, sizeof line, NULL, 0, offsets, 1, read_word, &guest), 0);
    CHECK_EQ(trap_facts_words(line, sizeof line, "x", 0, NULL, 1, read_word, &guest), 0);
    CHECK_EQ(trap_facts_words(line, sizeof line, "x", 0, offsets, 1, NULL, &guest), 0);
    CHECK(trap_facts_icall(tiny, 6, 1, 2) < 6);
    CHECK_EQ(strlen(tiny) < 6, 1);
    CHECK_EQ(tiny[6], 'x');
}

static void too_many_offsets_are_cut_to_the_line_budget(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    int32_t offsets[64];
    for (int index = 0; index < 64; ++index)
        offsets[index] = index * 4;
    CHECK(trap_facts_words(line, sizeof line, "ebp", 0x100, offsets, 64, read_word, &guest) > 0);
    CHECK(strlen(line) < sizeof line);
}

int main(void)
{
    the_icall_record_names_both_ends();
    low_memory_facts_print_each_word_or_unreadable();
    words_around_a_base_cover_the_requested_offsets();
    negative_offsets_print_with_a_minus_sign();
    a_base_near_the_top_of_the_address_space_does_not_wrap();
    bad_arguments_and_tiny_buffers_write_nothing_out_of_bounds();
    too_many_offsets_are_cut_to_the_line_budget();
    return check_finish("trap_facts");
}
