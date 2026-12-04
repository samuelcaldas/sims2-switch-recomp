/* file_system_posix: the file_system table (switch/app/file_system.h) over POSIX/newlib calls.
 *
 * Purpose: real files for preferences, display settings and neighbourhood recovery. On the Switch
 * the root is the SD card mount ("sdmc:/switch/sims2"), on the host tests a temporary directory.
 * Every path handed to the table is joined to `root` with a '/'; ".." components are rejected
 * (FILE_BAD_ARGUMENT). write_atomic writes "<path>.tmp", flushes, then renames over the target;
 * the old file stays when any step fails. Failure mapping: ENOENT is FILE_NOT_FOUND, EEXIST and a
 * rename onto an existing target FILE_EXISTS, a too-small read buffer FILE_TOO_LARGE, any other
 * errno FILE_IO_ERROR.
 */
#ifndef SWITCH_HOST_FILE_SYSTEM_POSIX_H
#define SWITCH_HOST_FILE_SYSTEM_POSIX_H

#include <stdbool.h>
#include <stddef.h>

#include "file_system.h"

#define FILE_SYSTEM_POSIX_PATH_BYTES 1024

struct file_system_posix {
    char root[FILE_SYSTEM_POSIX_PATH_BYTES];
};

/* False when `root` is NULL, empty or too long for a join. */
bool file_system_posix_init(struct file_system_posix *state, const char *root);

/* The table; `state` must outlive it. */
struct file_system file_system_posix_table(struct file_system_posix *state);

/* Join root and `path` into out. False for "..", NULL, or when it does not fit. */
bool file_system_posix_resolve(const struct file_system_posix *state, const char *path, char *out,
                               size_t capacity);

#endif
