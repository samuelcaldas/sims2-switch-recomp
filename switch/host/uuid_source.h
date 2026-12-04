/* uuid_source: format 16 random bytes as an RFC 4122 version 4 UUID, lowercase 8-4-4-4-12.
 *
 * Purpose: recovery_environment.make_uuid. The randomness comes from a random_source
 * (platform_services.h), so the formatter is pure. Failure: none; version nibble is forced to 4
 * and the variant bits to 10xx, so any input yields a well-formed UUID.
 */
#ifndef SWITCH_HOST_UUID_SOURCE_H
#define SWITCH_HOST_UUID_SOURCE_H

#include <stdint.h>

#define UUID_RANDOM_BYTES 16
#define UUID_TEXT_BYTES 37 /* 36 characters plus NUL */

void uuid_format_v4(const uint8_t random_bytes[UUID_RANDOM_BYTES], char out[UUID_TEXT_BYTES]);

#endif
