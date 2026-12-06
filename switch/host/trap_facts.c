/* trap_facts: see trap_facts.h. */
#include "trap_facts.h"

#include <stdio.h>

#define LOW_MEMORY_WORDS 4

static const uint32_t low_memory_addresses[LOW_MEMORY_WORDS] = {0x0u, 0x4u, 0x23u, 0x24u};

struct cursor {
    char *line;
    size_t capacity;
    size_t used;
};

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
