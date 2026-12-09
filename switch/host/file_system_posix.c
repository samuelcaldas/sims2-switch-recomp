/* file_system over POSIX/newlib. See file_system_posix.h. */
#define _POSIX_C_SOURCE 200809L
#include "file_system_posix.h"
#include "rename_replace.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static enum file_status status_from_errno(int code)
{
    if (code == ENOENT)
        return FILE_NOT_FOUND;
    return code == EEXIST || code == ENOTEMPTY ? FILE_EXISTS : FILE_IO_ERROR;
}

static bool has_parent_component(const char *path)
{
    for (const char *cursor = path; *cursor; ++cursor) {
        bool starts = cursor == path || cursor[-1] == '/';
        if (starts && cursor[0] == '.' && cursor[1] == '.' && (cursor[2] == '/' || cursor[2] == '\0'))
            return true;
    }
    return false;
}

bool file_system_posix_init(struct file_system_posix *state, const char *root)
{
    size_t length = root ? strlen(root) : 0;
    if (length == 0 || length >= sizeof state->root - 2)
        return false;
    memcpy(state->root, root, length + 1);
    while (length > 1 && state->root[length - 1] == '/')
        state->root[--length] = '\0';
    return true;
}

bool file_system_posix_resolve(const struct file_system_posix *state, const char *path, char *out,
                               size_t capacity)
{
    int written;
    if (!state || !path || !out || has_parent_component(path))
        return false;
    while (*path == '/')
        ++path;
    written = snprintf(out, capacity, "%s/%s", state->root, path);
    return written > 0 && (size_t)written < capacity;
}

static enum file_status resolve_or_reject(void *user, const char *path, char *out, size_t capacity)
{
    return file_system_posix_resolve(user, path, out, capacity) ? FILE_OK : FILE_BAD_ARGUMENT;
}

static enum file_status read_whole(void *user, const char *path, char *out, size_t capacity, size_t *length)
{
    char full[FILE_SYSTEM_POSIX_PATH_BYTES * 2];
    enum file_status status = resolve_or_reject(user, path, full, sizeof full);
    FILE *file;
    size_t got;
    if (status != FILE_OK || !out || capacity == 0 || !length)
        return status != FILE_OK ? status : FILE_BAD_ARGUMENT;
    file = fopen(full, "rb");
    if (!file)
        return status_from_errno(errno);
    got = fread(out, 1, capacity, file);
    if (got == capacity || ferror(file)) {
        status = ferror(file) ? FILE_IO_ERROR : FILE_TOO_LARGE;
        fclose(file);
        out[0] = '\0';
        return status;
    }
    fclose(file);
    out[got] = '\0';
    *length = got;
    return FILE_OK;
}

static enum file_status write_temp(const char *temp, const void *data, size_t length)
{
    FILE *file = fopen(temp, "wb");
    int saved;
    if (!file)
        return status_from_errno(errno);
    if (length > 0 && fwrite(data, 1, length, file) != length)
        goto failed;
    if (fflush(file) != 0 || fsync(fileno(file)) != 0)
        goto failed;
    return fclose(file) == 0 ? FILE_OK : FILE_IO_ERROR;
failed:
    saved = errno;
    fclose(file);
    remove(temp);
    return status_from_errno(saved);
}

static enum file_status write_atomic(void *user, const char *path, const void *data, size_t length)
{
    char full[FILE_SYSTEM_POSIX_PATH_BYTES * 2], temp[FILE_SYSTEM_POSIX_PATH_BYTES * 2 + 8];
    enum file_status status = resolve_or_reject(user, path, full, sizeof full - 8);
    if (status != FILE_OK)
        return status;
    snprintf(temp, sizeof temp, "%s.tmp", full);
    status = write_temp(temp, data, length);
    if (status != FILE_OK)
        return status;
    if (rename_replace(temp, full) == 0)   /* libnx's rename never replaces an existing file */
        return FILE_OK;
    status = status_from_errno(errno);
    remove(temp);
    return status;
}

static enum file_status make_one(const char *directory)
{
    struct stat info;
    if (mkdir(directory, 0777) == 0)
        return FILE_OK;
    if (errno == EEXIST && stat(directory, &info) == 0 && S_ISDIR(info.st_mode))
        return FILE_OK;
    return errno == EEXIST ? FILE_EXISTS : FILE_IO_ERROR;
}

static enum file_status make_directories(void *user, const char *path)
{
    char full[FILE_SYSTEM_POSIX_PATH_BYTES * 2];
    enum file_status status = resolve_or_reject(user, path, full, sizeof full);
    size_t root_length = strlen(((const struct file_system_posix *)user)->root);
    if (status != FILE_OK)
        return status;
    status = make_one(((const struct file_system_posix *)user)->root); /* the root itself may not exist yet */
    if (status != FILE_OK)
        return status;
    for (char *cursor = full + root_length + 1; *cursor; ++cursor) {
        if (*cursor != '/')
            continue;
        *cursor = '\0';
        status = make_one(full);
        *cursor = '/';
        if (status != FILE_OK)
            return status;
    }
    return make_one(full);
}

static enum file_status move_file(void *user, const char *from, const char *to)
{
    char source[FILE_SYSTEM_POSIX_PATH_BYTES * 2], target[FILE_SYSTEM_POSIX_PATH_BYTES * 2];
    struct stat info;
    enum file_status status = resolve_or_reject(user, from, source, sizeof source);
    if (status == FILE_OK)
        status = resolve_or_reject(user, to, target, sizeof target);
    if (status != FILE_OK)
        return status;
    if (lstat(target, &info) == 0)
        return FILE_EXISTS;
    return rename(source, target) == 0 ? FILE_OK : status_from_errno(errno);
}

static enum file_status remove_file(void *user, const char *path)
{
    char full[FILE_SYSTEM_POSIX_PATH_BYTES * 2];
    enum file_status status = resolve_or_reject(user, path, full, sizeof full);
    if (status != FILE_OK)
        return status;
    if (remove(full) == 0)
        return FILE_OK;
    return status_from_errno(errno);
}

static enum file_status list_directory(void *user, const char *path, file_entry_visitor visit, void *visit_user)
{
    char full[FILE_SYSTEM_POSIX_PATH_BYTES * 2], child[FILE_SYSTEM_POSIX_PATH_BYTES * 3];
    enum file_status status = resolve_or_reject(user, path, full, sizeof full);
    struct dirent *entry;
    struct stat info;
    DIR *directory;
    if (status != FILE_OK)
        return status;
    directory = opendir(full);
    if (!directory)
        return status_from_errno(errno);
    while ((entry = readdir(directory)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        snprintf(child, sizeof child, "%s/%s", full, entry->d_name);
        visit(visit_user, entry->d_name,
              stat(child, &info) == 0 && S_ISDIR(info.st_mode) ? FILE_KIND_DIRECTORY : FILE_KIND_FILE);
    }
    closedir(directory);
    return FILE_OK;
}

static enum file_kind kind_of(void *user, const char *path)
{
    char full[FILE_SYSTEM_POSIX_PATH_BYTES * 2];
    struct stat info;
    if (resolve_or_reject(user, path, full, sizeof full) != FILE_OK || stat(full, &info) != 0)
        return FILE_KIND_NONE;
    return S_ISDIR(info.st_mode) ? FILE_KIND_DIRECTORY : FILE_KIND_FILE;
}

struct file_system file_system_posix_table(struct file_system_posix *state)
{
    struct file_system table = {state, read_whole, write_atomic, make_directories, move_file,
                                remove_file, list_directory, kind_of};
    return table;
}
