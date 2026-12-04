#ifndef SWITCH_LAUNCHER_FILES_CHECK_H
#define SWITCH_LAUNCHER_FILES_CHECK_H
#include <stddef.h>
#include <stdint.h>

#define LAUNCHER_ROOT "sdmc:/switch/sims2/"
enum launcher_file_status {
    LAUNCHER_FILE_OK, LAUNCHER_FILE_MISSING, LAUNCHER_FILE_EMPTY, LAUNCHER_FILE_OVERSIZE,
    LAUNCHER_FILE_HASH, LAUNCHER_FILE_IO, LAUNCHER_ARCHIVE_MISSING
};
struct launcher_reader {
    void *user;
    enum launcher_file_status (*describe)(void *user, const char *path, uint64_t *size);
    long long (*read_at)(void *user, const char *path, uint64_t offset, void *data, size_t size);
};
struct launcher_requirement {
    const char *path, *digest;
    uint64_t size_limit;
};
enum { LEGACY_FILE_COUNT = 2 };
extern const struct launcher_requirement legacy_requirements[LEGACY_FILE_COUNT];

enum launcher_file_status launcher_check_file(const struct launcher_reader *reader,
                                               const struct launcher_requirement *file);
#endif
