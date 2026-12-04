/* UUID v4 formatting. See uuid_source.h. */
#include "uuid_source.h"

static const char HEX_DIGITS[] = "0123456789abcdef";
static const unsigned DASH_BEFORE[] = {4, 6, 8, 10}; /* byte index at which a '-' is emitted first */

static int is_dash_position(unsigned byte_index)
{
    for (unsigned entry = 0; entry < 4; ++entry)
        if (DASH_BEFORE[entry] == byte_index)
            return 1;
    return 0;
}

void uuid_format_v4(const uint8_t random_bytes[UUID_RANDOM_BYTES], char out[UUID_TEXT_BYTES])
{
    uint8_t bytes[UUID_RANDOM_BYTES];
    unsigned position = 0;
    for (unsigned index = 0; index < UUID_RANDOM_BYTES; ++index)
        bytes[index] = random_bytes[index];
    bytes[6] = (uint8_t)((bytes[6] & 0x0F) | 0x40);
    bytes[8] = (uint8_t)((bytes[8] & 0x3F) | 0x80);
    for (unsigned index = 0; index < UUID_RANDOM_BYTES; ++index) {
        if (is_dash_position(index))
            out[position++] = '-';
        out[position++] = HEX_DIGITS[bytes[index] >> 4];
        out[position++] = HEX_DIGITS[bytes[index] & 15];
    }
    out[position] = '\0';
}
