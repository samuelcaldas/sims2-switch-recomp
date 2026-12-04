#include "files_check.h"
#include "sha256.h"
#include <string.h>

#define MEBIBYTE (1024u * 1024u)

const struct launcher_requirement legacy_requirements[LEGACY_FILE_COUNT] = {
    {"EP9/TSBin/Sims2EP9.exe", "7b65c2e8cb3100368d3e10db422768d99ef07169a7cee3aa30e6908aefd0ea88", 128 * MEBIBYTE},
    {"EP9/TSBin/ijl15.dll", "41d37bfb0a39017497e0aa373dc01f71ac9c5046c75f7cd269bee52112a5f3a1", 8 * MEBIBYTE},
};

static enum launcher_file_status hash_file(const struct launcher_reader *reader, const char *path,
                                           uint64_t size, char *hash)
{
    struct sha256_state state;
    uint8_t buffer[4096], digest[SHA256_DIGEST_BYTES];
    sha256_init(&state);
    for (uint64_t offset = 0; offset < size;) {
        size_t wanted = size - offset < sizeof buffer ? (size_t)(size - offset) : sizeof buffer;
        long long read = reader->read_at(reader->user, path, offset, buffer, wanted);
        if (read <= 0 || (uint64_t)read > wanted)
            return LAUNCHER_FILE_IO;
        sha256_update(&state, buffer, (size_t)read);
        offset += (uint64_t)read;
    }
    sha256_final(&state, digest);
    sha256_to_hex(digest, hash);
    return LAUNCHER_FILE_OK;
}

enum launcher_file_status launcher_check_file(const struct launcher_reader *reader,
                                               const struct launcher_requirement *file)
{
    uint64_t size = 0;
    char hash[SHA256_HEX_BYTES];
    enum launcher_file_status status = reader->describe(reader->user, file->path, &size);
    if (status != LAUNCHER_FILE_OK)
        return status;
    if (!size)
        return LAUNCHER_FILE_EMPTY;
    if (size > file->size_limit)
        return LAUNCHER_FILE_OVERSIZE;
    status = hash_file(reader, file->path, size, hash);
    if (status != LAUNCHER_FILE_OK)
        return status;
    return strcmp(hash, file->digest) ? LAUNCHER_FILE_HASH : LAUNCHER_FILE_OK;
}
