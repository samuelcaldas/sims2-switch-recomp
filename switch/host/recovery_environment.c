/* Real services behind the recovery environment. See recovery_environment.h. */
#include "recovery_environment.h"

#include <stdio.h>
#include <string.h>

#include "sha256.h"
#include "uuid_source.h"

#define HASH_CHUNK_BYTES 4096

static bool hash_file(void *user, const char *path, char hex[RECOVERY_HASH_BYTES])
{
    struct recovery_host *host = user;
    char resolved[FILE_SYSTEM_POSIX_PATH_BYTES * 2];
    uint8_t chunk[HASH_CHUNK_BYTES], digest[SHA256_DIGEST_BYTES];
    struct sha256_state state;
    size_t got;
    FILE *file;
    if (!file_system_posix_resolve(host->files_state, path, resolved, sizeof resolved))
        return false;
    file = fopen(resolved, "rb");
    if (!file)
        return false;
    sha256_init(&state);
    while ((got = fread(chunk, 1, sizeof chunk, file)) > 0)
        sha256_update(&state, chunk, got);
    if (ferror(file)) {
        fclose(file);
        return false;
    }
    fclose(file);
    sha256_final(&state, digest);
    sha256_to_hex(digest, hex);
    return true;
}

static void fallback_bytes(struct recovery_host *host, uint8_t bytes[UUID_RANDOM_BYTES])
{
    uint64_t seed = host->clock.now_ms(host->clock.user) * 0x9E3779B97F4A7C15ull + ++host->fallback_counter;
    for (unsigned index = 0; index < UUID_RANDOM_BYTES; ++index) {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        bytes[index] = (uint8_t)(seed >> 56);
    }
}

static void make_uuid(void *user, char out[RECOVERY_UUID_BYTES])
{
    struct recovery_host *host = user;
    uint8_t bytes[UUID_RANDOM_BYTES];
    bool filled = host->random.fill && host->random.fill(host->random.user, bytes, sizeof bytes);
    if (!filled)
        fallback_bytes(host, bytes);
    uuid_format_v4(bytes, out);
}

static uint64_t now_millis(void *user)
{
    struct recovery_host *host = user;
    return host->clock.now_ms(host->clock.user);
}

struct recovery_environment recovery_environment_make(const struct file_system *files,
                                                      struct recovery_host *host)
{
    struct recovery_environment environment = {files, host, hash_file, make_uuid, now_millis};
    return environment;
}
