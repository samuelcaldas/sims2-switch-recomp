/* file_system: the small file-system interface the pure Switch logic uses.
 *
 * Purpose: preferences, display settings and neighbourhood recovery read and write files only
 * through this table, so host tests use an in-memory fake and the Switch build can later plug in
 * a stdio/libnx adapter (not written yet). Paths are UTF-8, '/' separated.
 * Contract:
 *   read_file       whole file into out (capacity includes the NUL); FILE_TOO_LARGE when the file does
 *                   not fit; *length is the byte count; out is NUL terminated on FILE_OK.
 *   write_atomic    all or nothing: temp file, flush, rename over `path`; on failure the old file stays.
 *   make_directories  create every missing level; FILE_OK if it already exists as a directory.
 *   move_file       rename; FILE_EXISTS when `to` exists (never overwrites).
 *   remove_file     a file or an EMPTY directory; FILE_NOT_FOUND when absent.
 *   move_file also moves a directory with everything under it.
 *   list_directory  calls visit once per entry (no "." or ".."), order unspecified.
 *   kind_of         FILE_KIND_NONE when absent.
 */
#ifndef SWITCH_APP_FILE_SYSTEM_H
#define SWITCH_APP_FILE_SYSTEM_H

#include <stdbool.h>
#include <stddef.h>

enum file_status { FILE_OK = 0, FILE_NOT_FOUND, FILE_TOO_LARGE, FILE_EXISTS, FILE_IO_ERROR, FILE_BAD_ARGUMENT };

enum file_kind { FILE_KIND_NONE = 0, FILE_KIND_FILE, FILE_KIND_DIRECTORY };

typedef void (*file_entry_visitor)(void *user, const char *name, enum file_kind kind);

struct file_system {
    void *user;
    enum file_status (*read_file)(void *user, const char *path, char *out, size_t capacity, size_t *length);
    enum file_status (*write_atomic)(void *user, const char *path, const void *data, size_t length);
    enum file_status (*make_directories)(void *user, const char *path);
    enum file_status (*move_file)(void *user, const char *from, const char *to);
    enum file_status (*remove_file)(void *user, const char *path);
    enum file_status (*list_directory)(void *user, const char *path, file_entry_visitor visit, void *visit_user);
    enum file_kind (*kind_of)(void *user, const char *path);
};

/* True when every function pointer is set. */
bool file_system_is_complete(const struct file_system *files);

#endif
