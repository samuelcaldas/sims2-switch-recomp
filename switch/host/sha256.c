/* SHA-256 per FIPS 180-4. See sha256.h. */
#include "sha256.h"

#include <string.h>

static const uint32_t ROUND_CONSTANTS[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static uint32_t rotate_right(uint32_t value, unsigned bits)
{
    return (value >> bits) | (value << (32 - bits));
}

static void expand_schedule(const uint8_t block[SHA256_BLOCK_BYTES], uint32_t schedule[64])
{
    for (unsigned index = 0; index < 16; ++index)
        schedule[index] = (uint32_t)block[index * 4] << 24 | (uint32_t)block[index * 4 + 1] << 16 |
                          (uint32_t)block[index * 4 + 2] << 8 | block[index * 4 + 3];
    for (unsigned index = 16; index < 64; ++index) {
        uint32_t early = schedule[index - 15], late = schedule[index - 2];
        uint32_t small0 = rotate_right(early, 7) ^ rotate_right(early, 18) ^ (early >> 3);
        uint32_t small1 = rotate_right(late, 17) ^ rotate_right(late, 19) ^ (late >> 10);
        schedule[index] = schedule[index - 16] + small0 + schedule[index - 7] + small1;
    }
}

static void round_step(uint32_t working[8], uint32_t constant, uint32_t word)
{
    uint32_t sum1 = rotate_right(working[4], 6) ^ rotate_right(working[4], 11) ^ rotate_right(working[4], 25);
    uint32_t choose = (working[4] & working[5]) ^ (~working[4] & working[6]);
    uint32_t first = working[7] + sum1 + choose + constant + word;
    uint32_t sum0 = rotate_right(working[0], 2) ^ rotate_right(working[0], 13) ^ rotate_right(working[0], 22);
    uint32_t majority = (working[0] & working[1]) ^ (working[0] & working[2]) ^ (working[1] & working[2]);
    memmove(&working[1], &working[0], 7 * sizeof working[0]);
    working[4] += first;
    working[0] = first + sum0 + majority;
}

static void process_block(struct sha256_state *state, const uint8_t block[SHA256_BLOCK_BYTES])
{
    uint32_t schedule[64], working[8];
    expand_schedule(block, schedule);
    memcpy(working, state->words, sizeof working);
    for (unsigned index = 0; index < 64; ++index)
        round_step(working, ROUND_CONSTANTS[index], schedule[index]);
    for (unsigned index = 0; index < 8; ++index)
        state->words[index] += working[index];
}

void sha256_init(struct sha256_state *state)
{
    static const uint32_t initial[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(state->words, initial, sizeof initial);
    state->byte_count = 0;
    state->block_used = 0;
}

void sha256_update(struct sha256_state *state, const void *data, size_t length)
{
    const uint8_t *bytes = data;
    state->byte_count += length;
    while (length > 0) {
        size_t room = SHA256_BLOCK_BYTES - state->block_used;
        size_t take = length < room ? length : room;
        memcpy(state->block + state->block_used, bytes, take);
        state->block_used += (uint32_t)take;
        bytes += take;
        length -= take;
        if (state->block_used == SHA256_BLOCK_BYTES) {
            process_block(state, state->block);
            state->block_used = 0;
        }
    }
}

static void pad_message(struct sha256_state *state)
{
    static const uint8_t one_bit = 0x80;
    static const uint8_t zero = 0;
    uint64_t bit_count = state->byte_count * 8;
    uint8_t length_bytes[8];
    for (unsigned index = 0; index < 8; ++index)
        length_bytes[index] = (uint8_t)(bit_count >> (56 - 8 * index));
    sha256_update(state, &one_bit, 1);
    while (state->block_used != 56)
        sha256_update(state, &zero, 1);
    sha256_update(state, length_bytes, 8);
}

void sha256_final(struct sha256_state *state, uint8_t digest[SHA256_DIGEST_BYTES])
{
    pad_message(state);
    for (unsigned index = 0; index < 8; ++index)
        for (unsigned byte = 0; byte < 4; ++byte)
            digest[index * 4 + byte] = (uint8_t)(state->words[index] >> (24 - 8 * byte));
}

void sha256_to_hex(const uint8_t digest[SHA256_DIGEST_BYTES], char hex[SHA256_HEX_BYTES])
{
    static const char digits[] = "0123456789abcdef";
    for (unsigned index = 0; index < SHA256_DIGEST_BYTES; ++index) {
        hex[index * 2] = digits[digest[index] >> 4];
        hex[index * 2 + 1] = digits[digest[index] & 15];
    }
    hex[SHA256_HEX_BYTES - 1] = '\0';
}
