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

struct fake_stack {
    uint32_t word[3];
    int readable[3];
};

static int read_stack_word(void *user, uint32_t offset, uint32_t *value)
{
    const struct fake_stack *stack = user;
    if (offset > 8 || (offset & 3u))
        return 0;
    uint32_t slot = offset / 4;
    if (!stack->readable[slot])
        return 0;
    *value = stack->word[slot];
    return 1;
}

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

static void e12_resource_key_object_and_group_are_printable(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    const int32_t offsets[] = {-0x1C, -0x18, -0x14, -0x10, 0x0C, 0x50};
    put(&guest, 0x1000 - 0x1C, 0xAC8A7A2Eu);
    put(&guest, 0x1000 - 0x18, 0x12345678u);
    put(&guest, 0x1000 - 0x14, 1u);
    put(&guest, 0x1000 - 0x10, 0u);
    put(&guest, 0x1000 + 0x0C, 0x3000u);
    put(&guest, 0x1000 + 0x50, 0x00000023u);
    CHECK(trap_facts_words(line, sizeof line, "ebp-e12", 0x1000, offsets,
                           sizeof offsets / sizeof offsets[0], read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] ebp-e12=00001000 -1C=AC8A7A2E -18=12345678 -14=00000001 -10=00000000 +C=00003000 +50=00000023") == 0);
}

static void vtable_slot_reports_the_frame_object_and_method(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    put(&guest, 0x1000 + 0x0C, 0x3000u);
    put(&guest, 0x3000, 0x4000u);
    put(&guest, 0x4000 + 0x14, 0xA04799B0u);
    CHECK(trap_facts_vtable_slot(line, sizeof line, "ebp", 0x1000, 0x0C, 0x14, read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] vtable-slot ebp +C=00003000 object=00003000 vtable=00004000 +14=A04799B0") == 0);
}

static void vtable_slot_marks_unreadable_links_and_does_not_wrap(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    CHECK(trap_facts_vtable_slot(line, sizeof line, "ebp", 0x1000, 0x0C, 0x14, read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] vtable-slot ebp +C=unreadable object=unreadable vtable=unreadable +14=unreadable") == 0);
    CHECK(trap_facts_vtable_slot(line, sizeof line, "ebp", 0xFFFFFFF8u, 0x0C, 0x14, read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] vtable-slot ebp +C=unreadable object=unreadable vtable=unreadable +14=unreadable") == 0);
}

static void get_resource_facts_join_key_temporary_object_and_result(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    struct trap_facts_resource_call call = {
        .key_address = 0x5000u, .riid = 0xAC8A7A29u, .tmp = 0x3000u, .vtable = 0x4000u,
        .qi_target = 0xA0B47770u, .al = 0, .output = 0, .phase = TRAP_FACTS_RESOURCE_RETURN,
        .tmp_seen = 1, .vtable_readable = 1, .qi_seen = 1, .al_valid = 1, .output_readable = 1,
    };
    put(&guest, 0x5000u, 0xAC8A7A2Eu);
    put(&guest, 0x5004u, 0x12345678u);
    put(&guest, 0x5008u, 1u);
    put(&guest, 0x500Cu, 0u);
    CHECK(trap_facts_get_resource(line, sizeof line, &call, read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] get-resource phase=return key=AC8A7A2E,12345678,00000001,00000000 riid=AC8A7A29 tmp=00003000 vtable=00004000 qi=A0B47770 al=00 out=00000000") == 0);
}

static void get_resource_facts_mark_missing_temporary_and_key_unreadable(void)
{
    struct fake_guest guest = {0};
    char line[TRAP_FACTS_LINE_BYTES];
    struct trap_facts_resource_call call = {
        .key_address = 0xFFFFFFFCu, .riid = 0xAC8A7A29u, .tmp_seen = 0, .vtable_readable = 0,
        .qi_seen = 0, .output_readable = 0, .al = 1, .phase = TRAP_FACTS_RESOURCE_IN_FLIGHT,
    };
    CHECK(trap_facts_get_resource(line, sizeof line, &call, read_word, &guest) > 0);
    CHECK(strcmp(line, "[trap-facts] get-resource phase=in-flight key=unreadable,unreadable,unreadable,unreadable riid=AC8A7A29 tmp=none vtable=none qi=none al=pending out=unreadable") == 0);
}

static void query_interface_riid_is_found_in_each_supported_stack_slot(void)
{
    static const uint32_t offsets[] = {0, 4, 8};
    const uint32_t riid = 0xAC8A7A29u;
    for (uint32_t slot = 0; slot < sizeof offsets / sizeof offsets[0]; ++slot) {
        struct fake_stack stack = {.word = {0x11111111u, 0x22222222u, 0x33333333u}, .readable = {1, 1, 1}};
        stack.word[slot] = riid;
        CHECK_EQ(trap_facts_find_riid_stack_slot(read_stack_word, &stack, riid), offsets[slot]);
    }
}

static void query_interface_riid_skips_unreadable_words_and_uses_first_match(void)
{
    struct fake_stack stack = {.word = {0xAC8A7A29u, 0xAC8A7A29u, 0x33333333u}, .readable = {0, 1, 1}};
    CHECK_EQ(trap_facts_find_riid_stack_slot(read_stack_word, &stack, 0xAC8A7A29u), 4u);
    stack.readable[0] = 1;
    CHECK_EQ(trap_facts_find_riid_stack_slot(read_stack_word, &stack, 0xAC8A7A29u), 0u);
    stack.word[0] = 0x11111111u;
    stack.word[1] = 0x22222222u;
    CHECK_EQ(trap_facts_find_riid_stack_slot(read_stack_word, &stack, 0xAC8A7A29u),
             TRAP_FACTS_RIID_STACK_SLOT_NONE);
    CHECK_EQ(trap_facts_find_riid_stack_slot(NULL, &stack, 0xAC8A7A29u),
             TRAP_FACTS_RIID_STACK_SLOT_NONE);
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
    e12_resource_key_object_and_group_are_printable();
    vtable_slot_reports_the_frame_object_and_method();
    vtable_slot_marks_unreadable_links_and_does_not_wrap();
    get_resource_facts_join_key_temporary_object_and_result();
    get_resource_facts_mark_missing_temporary_and_key_unreadable();
    query_interface_riid_is_found_in_each_supported_stack_slot();
    query_interface_riid_skips_unreadable_words_and_uses_first_match();
    negative_offsets_print_with_a_minus_sign();
    a_base_near_the_top_of_the_address_space_does_not_wrap();
    bad_arguments_and_tiny_buffers_write_nothing_out_of_bounds();
    too_many_offsets_are_cut_to_the_line_budget();
    return check_finish("trap_facts");
}
