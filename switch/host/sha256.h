/* sha256: streaming SHA-256 (FIPS 180-4), pure C, no libnx.
 *
 * Purpose: the recovery record stores the SHA-256 of a neighbourhood package; this is the hasher
 * behind recovery_environment.hash_file. Usage: init, update any number of times, final, then
 * sha256_to_hex for the lowercase text form. Failure: none (all inputs are valid; length 0 is the
 * empty message). Host-tested against the FIPS test vectors.
 */
#ifndef SWITCH_HOST_SHA256_H
#define SWITCH_HOST_SHA256_H

#include <stddef.h>
#include <stdint.h>

#define SHA256_DIGEST_BYTES 32
#define SHA256_HEX_BYTES 65 /* 64 hex digits plus NUL */
#define SHA256_BLOCK_BYTES 64

struct sha256_state {
    uint32_t words[8];
    uint64_t byte_count;
    uint8_t block[SHA256_BLOCK_BYTES];
    uint32_t block_used;
};

void sha256_init(struct sha256_state *state);
void sha256_update(struct sha256_state *state, const void *data, size_t length);
/* Finish the message; `state` must be re-initialised before reuse. */
void sha256_final(struct sha256_state *state, uint8_t digest[SHA256_DIGEST_BYTES]);
/* Lowercase hex of `digest`, NUL terminated. */
void sha256_to_hex(const uint8_t digest[SHA256_DIGEST_BYTES], char hex[SHA256_HEX_BYTES]);

#endif
