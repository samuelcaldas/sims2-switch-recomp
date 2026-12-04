#define _FILE_OFFSET_BITS 64
#include "edition_files.h"
#include "zipmount.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

enum { INDEX_SIZE_LIMIT = 64 * 1024 * 1024 };
struct edition_source {
    const char *root;
    zm_mount *mount;
    const zm_entry *entry;
    int descriptor;
};

static enum launcher_file_status open_file(struct edition_source *source, const char *path, uint64_t *size)
{
    char location[512];
    struct stat status;
    if (snprintf(location, sizeof location, "%s/%s", source->root, path) >= (int)sizeof location)
        return LAUNCHER_FILE_IO;
    source->descriptor = open(location, O_RDONLY | O_NONBLOCK);
    if (source->descriptor < 0)
        return (errno == ENOENT || errno == ENOTDIR) ? LAUNCHER_FILE_MISSING : LAUNCHER_FILE_IO;
    if (fstat(source->descriptor, &status) || !S_ISREG(status.st_mode))
        return LAUNCHER_FILE_IO;
    *size = status.st_size;
    return LAUNCHER_FILE_OK;
}

static enum launcher_file_status describe(void *user, const char *path, uint64_t *size)
{
    struct edition_source *source = user;
    source->entry = NULL;
    enum launcher_file_status loose = open_file(source, path, size);
    if (loose != LAUNCHER_FILE_MISSING || !source->mount)
        return loose;
    source->entry = zm_find(source->mount, path);
    if (!source->entry)
        return LAUNCHER_FILE_MISSING;
    if (source->entry->flags & ZM_SIDECAR)
        return LAUNCHER_FILE_IO;
    *size = source->entry->size;
    return LAUNCHER_FILE_OK;
}

static long long read_at(void *user, const char *path, uint64_t offset, void *data, size_t size)
{
    (void)path;
    struct edition_source *source = user;
    if (source->entry)
        return zm_pread(source->mount, source->entry, data, size, offset);
    if (lseek(source->descriptor, (off_t)offset, SEEK_SET) < 0)
        return -1;
    return read(source->descriptor, data, size);
}

static bool validate(struct edition_source *source, enum launcher_file_status *results)
{
    const struct launcher_reader reader = {source, describe, read_at};
    bool ready = true;
    for (unsigned file = 0; file < LEGACY_FILE_COUNT; ++file) {
        results[file] = launcher_check_file(&reader, &legacy_requirements[file]);
        if (source->descriptor >= 0)
            close(source->descriptor);
        source->descriptor = -1;
        ready &= results[file] == LAUNCHER_FILE_OK;
    }
    return ready;
}

static bool archive_error(enum launcher_file_status *results, enum launcher_file_status status)
{
    for (unsigned file = 0; file < LEGACY_FILE_COUNT; ++file)
        results[file] = status;
    return false;
}

bool launcher_validate_legacy(const char *root, const char *archive, const char *index,
                              enum launcher_file_status results[LEGACY_FILE_COUNT])
{
    struct edition_source source = {.root = root, .descriptor = -1};
    if (!archive && !index)
        return validate(&source, results);
    if (!archive || !index)
        return archive_error(results, LAUNCHER_ARCHIVE_MISSING);
    int descriptor = open(archive, O_RDONLY | O_NONBLOCK);
    if (descriptor < 0)
        return archive_error(results, errno == ENOENT ? LAUNCHER_ARCHIVE_MISSING : LAUNCHER_FILE_IO);
    struct stat status;
    if (stat(index, &status) || !S_ISREG(status.st_mode) || status.st_size > INDEX_SIZE_LIMIT) {
        close(descriptor);
        return archive_error(results, LAUNCHER_FILE_IO);
    }
    source.mount = zm_open(descriptor, index, root);
    bool ready = source.mount ? validate(&source, results) : archive_error(results, LAUNCHER_FILE_IO);
    zm_close(source.mount);
    close(descriptor);
    return ready;
}
