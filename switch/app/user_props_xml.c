/* user_props_xml: see user_props_xml.h. Mirrors xml_property_value / xml_value / xml_set. */
#include "user_props_xml.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NAME_LIMIT 64
#define LINE_LIMIT 256

static bool make_needle(char needle[NAME_LIMIT + 8], const char *name)
{
    int written;
    if (name == NULL || strlen(name) >= NAME_LIMIT)
        return false;
    written = snprintf(needle, NAME_LIMIT + 8, "key=\"%s\"", name);
    return written > 0;
}

int user_props_int(const char *text, const char *name)
{
    char needle[NAME_LIMIT + 8];
    const char *at, *close;
    if (text == NULL || !make_needle(needle, name))
        return -1;
    at = strstr(text, needle);
    close = at != NULL ? strchr(at, '>') : NULL;
    return close != NULL ? atoi(close + 1) : -1;
}

static bool replace_range(char *text, size_t capacity, size_t head, size_t old_end, const char *line)
{
    size_t total = strlen(text), tail = total - old_end, line_length = strlen(line);
    if (head + line_length + tail + 1 > capacity)
        return false;
    memmove(text + head + line_length, text + old_end, tail + 1);
    memcpy(text + head, line, line_length);
    return true;
}

static bool replace_element(char *text, size_t capacity, char *at, const char *line)
{
    char *start = at, *end = strstr(at, "</");
    while (start > text && *start != '<')
        --start;
    end = end != NULL ? strchr(end, '>') : NULL;
    if (end == NULL)
        return false;
    return replace_range(text, capacity, (size_t)(start - text), (size_t)(end + 1 - text), line);
}

static bool insert_before_close(char *text, size_t capacity, const char *line)
{
    char indented[LINE_LIMIT + 8];
    char *close = strstr(text, USER_PROPS_CLOSE_TAG);
    size_t head;
    if (close == NULL)
        return false;
    head = (size_t)(close - text);
    snprintf(indented, sizeof indented, "  %s\n", line);
    return replace_range(text, capacity, head, head, indented);
}

bool user_props_set(char *text, size_t capacity, const char *element, const char *type, const char *name,
                    const char *value)
{
    char needle[NAME_LIMIT + 8], line[LINE_LIMIT];
    char *at;
    int written;
    if (text == NULL || element == NULL || type == NULL || value == NULL || !make_needle(needle, name))
        return false;
    written = snprintf(line, sizeof line, "<%s key=\"%s\" type=\"%s\">%s</%s>", element, name, type, value, element);
    if (written < 0 || (size_t)written >= sizeof line)
        return false;
    at = strstr(text, needle);
    if (at != NULL)
        return replace_element(text, capacity, at, line);
    return insert_before_close(text, capacity, line);
}
