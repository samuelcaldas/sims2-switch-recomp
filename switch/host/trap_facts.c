/* trap_facts: see trap_facts.h. */
#include "trap_facts.h"

#include <stdio.h>
#include <string.h>

#define LOW_MEMORY_WORDS 4

static const uint32_t low_memory_addresses[LOW_MEMORY_WORDS] = {0x0u, 0x4u, 0x23u, 0x24u};
static const uint32_t riid_stack_offsets[] = {0u, 4u, 8u};

struct cursor {
    char *line;
    size_t capacity;
    size_t used;
};

uint32_t trap_facts_find_riid_stack_slot(trap_facts_stack_reader reader, void *user, uint32_t riid)
{
    uint32_t value;
    if (!reader)
        return TRAP_FACTS_RIID_STACK_SLOT_NONE;
    for (size_t index = 0; index < sizeof riid_stack_offsets / sizeof riid_stack_offsets[0]; ++index) {
        uint32_t offset = riid_stack_offsets[index];
        if (reader(user, offset, &value) && value == riid)
            return offset;
    }
    return TRAP_FACTS_RIID_STACK_SLOT_NONE;
}

static void append_text(struct cursor *cursor, const char *format, uint32_t first, uint32_t second)
{
    int written;
    if (cursor->used + 1 >= cursor->capacity)
        return;
    written = snprintf(cursor->line + cursor->used, cursor->capacity - cursor->used, format, first, second);
    if (written < 0)
        return;
    cursor->used += (size_t)written < cursor->capacity - cursor->used ? (size_t)written
                                                                      : cursor->capacity - cursor->used - 1;
}

static void append_literal(struct cursor *cursor, const char *text)
{
    size_t length = strlen(text);
    size_t available;
    if (cursor->used >= cursor->capacity - 1)
        return;
    available = cursor->capacity - cursor->used - 1;
    if (length > available)
        length = available;
    memcpy(cursor->line + cursor->used, text, length);
    cursor->used += length;
    cursor->line[cursor->used] = '\0';
}

static void append_equal_word(struct cursor *cursor, int readable, uint32_t value)
{
    if (readable)
        append_text(cursor, "=%08X", value, 0);
    else
        append_literal(cursor, "=unreadable");
}

static void append_word(struct cursor *cursor, uint32_t address, trap_facts_reader reader, void *user)
{
    uint32_t value;
    if (reader(user, address, &value))
        append_text(cursor, "=%08X", value, 0);
    else
        append_text(cursor, "=unreadable", 0, 0);
}

static int usable(char *line, size_t capacity)
{
    if (!line || capacity == 0)
        return 0;
    line[0] = 0;
    return 1;
}

size_t trap_facts_icall(char *line, size_t capacity, uint32_t from, uint32_t to)
{
    struct cursor cursor = {line, capacity, 0};
    if (!usable(line, capacity))
        return 0;
    append_text(&cursor, "[trap-facts] icall-slot from=%08X", from, 0);
    append_text(&cursor, " to=%08X", to, 0);
    return cursor.used;
}

size_t trap_facts_low_memory(char *line, size_t capacity, trap_facts_reader reader, void *user)
{
    struct cursor cursor = {line, capacity, 0};
    if (!usable(line, capacity) || !reader)
        return 0;
    append_text(&cursor, "[trap-facts] low-memory", 0, 0);
    for (size_t index = 0; index < LOW_MEMORY_WORDS; ++index) {
        append_text(&cursor, " [%X]", low_memory_addresses[index], 0);
        append_word(&cursor, low_memory_addresses[index], reader, user);
    }
    return cursor.used;
}

static int offset_reaches(uint32_t base, int32_t offset, uint32_t *address)
{
    int64_t target = (int64_t)base + offset;
    if (target < 0 || target > (int64_t)0xFFFFFFFCll)
        return 0;
    *address = (uint32_t)target;
    return 1;
}

static void append_offset(struct cursor *cursor, int32_t offset)
{
    if (offset < 0)
        append_text(cursor, " -%X", (uint32_t)(-(int64_t)offset), 0);
    else
        append_text(cursor, " +%X", (uint32_t)offset, 0);
}

size_t trap_facts_words(char *line, size_t capacity, const char *label, uint32_t base, const int32_t *offsets,
                        size_t count, trap_facts_reader reader, void *user)
{
    struct cursor cursor = {line, capacity, 0};
    uint32_t address;
    if (!usable(line, capacity) || !label || !offsets || !reader)
        return 0;
    cursor.used = (size_t)snprintf(line, capacity, "[trap-facts] %s=%08X", label, base);
    if (cursor.used >= capacity)
        cursor.used = capacity - 1;
    for (size_t index = 0; index < count; ++index) {
        append_offset(&cursor, offsets[index]);
        if (offset_reaches(base, offsets[index], &address))
            append_word(&cursor, address, reader, user);
        else
            append_text(&cursor, "=unreadable", 0, 0);
    }
    return cursor.used;
}

size_t trap_facts_vtable_slot(char *line, size_t capacity, const char *label, uint32_t base,
                              int32_t object_offset, int32_t slot_offset, trap_facts_reader reader,
                              void *user)
{
    struct cursor cursor = {line, capacity, 0};
    uint32_t object_slot, object = 0, vtable = 0, method_slot, value = 0;
    int written, object_readable, vtable_readable, method_readable;
    if (!usable(line, capacity) || !label || !reader)
        return 0;
    written = snprintf(line, capacity, "[trap-facts] vtable-slot %s", label);
    if (written < 0)
        return 0;
    cursor.used = (size_t)written < capacity ? (size_t)written : capacity - 1;
    append_offset(&cursor, object_offset);
    if (!offset_reaches(base, object_offset, &object_slot)) {
        append_literal(&cursor, "=unreadable object=unreadable vtable=unreadable");
        append_offset(&cursor, slot_offset);
        append_literal(&cursor, "=unreadable");
        return cursor.used;
    }
    object_readable = reader(user, object_slot, &object);
    append_equal_word(&cursor, object_readable, object);
    append_literal(&cursor, " object");
    append_equal_word(&cursor, object_readable, object);
    if (!object_readable) {
        append_literal(&cursor, " vtable=unreadable");
        append_offset(&cursor, slot_offset);
        append_literal(&cursor, "=unreadable");
        return cursor.used;
    }
    vtable_readable = reader(user, object, &vtable);
    append_literal(&cursor, " vtable");
    append_equal_word(&cursor, vtable_readable, vtable);
    if (!vtable_readable) {
        append_offset(&cursor, slot_offset);
        append_literal(&cursor, "=unreadable");
        return cursor.used;
    }
    method_readable = offset_reaches(vtable, slot_offset, &method_slot)
        && reader(user, method_slot, &value);
    append_offset(&cursor, slot_offset);
    append_equal_word(&cursor, method_readable, value);
    return cursor.used;
}

static void value_string(char *out, size_t capacity, int readable, uint32_t value)
{
    if (readable)
        snprintf(out, capacity, "%08X", value);
    else
        snprintf(out, capacity, "unreadable");
}

size_t trap_facts_get_resource(char *line, size_t capacity, const struct trap_facts_resource_call *call,
                               trap_facts_reader reader, void *user)
{
    static const char *const phases[] = {"entry", "return", "in-flight"};
    char key[4][16], tmp[16], vtable[16], qi[16], al[16], output[16];
    uint32_t address, value;
    const char *phase;
    int written;
    if (!usable(line, capacity) || !call || !reader)
        return 0;
    for (int index = 0; index < 4; ++index) {
        if (offset_reaches(call->key_address, index * 4, &address) && reader(user, address, &value))
            snprintf(key[index], sizeof key[index], "%08X", value);
        else
            snprintf(key[index], sizeof key[index], "unreadable");
    }
    value_string(tmp, sizeof tmp, call->tmp_seen, call->tmp);
    value_string(vtable, sizeof vtable, call->tmp_seen && call->vtable_readable, call->vtable);
    value_string(qi, sizeof qi, call->qi_seen, call->qi_target);
    value_string(output, sizeof output, call->output_readable, call->output);
    if (call->al_valid)
        snprintf(al, sizeof al, "%02X", call->al & 0xFFu);
    else
        snprintf(al, sizeof al, "pending");
    if (call->phase < 0 || (size_t)call->phase >= sizeof phases / sizeof phases[0])
        phase = "unknown";
    else
        phase = phases[call->phase];
    if (!call->tmp_seen) snprintf(tmp, sizeof tmp, "none");
    if (!call->tmp_seen) snprintf(vtable, sizeof vtable, "none");
    if (!call->qi_seen) snprintf(qi, sizeof qi, "none");
    written = snprintf(line, capacity,
                       "[trap-facts] get-resource phase=%s key=%s,%s,%s,%s riid=%08X tmp=%s vtable=%s qi=%s al=%s out=%s",
                       phase, key[0], key[1], key[2], key[3], call->riid, tmp, vtable, qi, al, output);
    if (written < 0)
        return 0;
    return (size_t)written < capacity ? (size_t)written : capacity - 1;
}
