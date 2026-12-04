/* In-memory file_system for host checks, with failure injection. Test double only. */
#ifndef SWITCH_TESTS_FAKE_FILE_SYSTEM_H
#define SWITCH_TESTS_FAKE_FILE_SYSTEM_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "file_system.h"

#pragma GCC diagnostic ignored "-Wunused-function"

#define FAKE_FS_MAX_ENTRIES 64
#define FAKE_FS_PATH 256

struct fake_entry {
    char path[FAKE_FS_PATH];
    char *data;
    size_t length;
    bool directory, used;
};

struct fake_fs {
    struct fake_entry entries[FAKE_FS_MAX_ENTRIES];
    bool fail_read, fail_write, fail_move, fail_remove, fail_make_directories;
    int writes, moves, removes;
};

static struct fake_entry *fake_find(struct fake_fs *fake, const char *path)
{
    for (int index = 0; index < FAKE_FS_MAX_ENTRIES; ++index)
        if (fake->entries[index].used && strcmp(fake->entries[index].path, path) == 0)
            return &fake->entries[index];
    return NULL;
}

static struct fake_entry *fake_slot(struct fake_fs *fake, const char *path)
{
    struct fake_entry *entry = fake_find(fake, path);
    if (entry != NULL)
        return entry;
    for (int index = 0; index < FAKE_FS_MAX_ENTRIES; ++index) {
        if (fake->entries[index].used)
            continue;
        entry = &fake->entries[index];
        memset(entry, 0, sizeof *entry);
        entry->used = true;
        snprintf(entry->path, sizeof entry->path, "%s", path);
        return entry;
    }
    return NULL;
}

static void fake_add_directories(struct fake_fs *fake, const char *path)
{
    char prefix[FAKE_FS_PATH];
    for (size_t index = 1; path[index] != '\0'; ++index) {
        if (path[index] != '/')
            continue;
        memcpy(prefix, path, index);
        prefix[index] = '\0';
        if (fake_find(fake, prefix) == NULL)
            fake_slot(fake, prefix)->directory = true;
    }
}

static void fake_put(struct fake_fs *fake, const char *path, const void *data, size_t length)
{
    struct fake_entry *entry;
    fake_add_directories(fake, path);
    entry = fake_slot(fake, path);
    free(entry->data);
    entry->data = malloc(length + 1);
    memcpy(entry->data, data, length);
    entry->data[length] = '\0';
    entry->length = length;
    entry->directory = false;
}

static void fake_put_text(struct fake_fs *fake, const char *path, const char *text)
{
    fake_put(fake, path, text, strlen(text));
}

static void fake_free(struct fake_fs *fake)
{
    for (int index = 0; index < FAKE_FS_MAX_ENTRIES; ++index)
        free(fake->entries[index].data);
    memset(fake, 0, sizeof *fake);
}

static enum file_status fake_read(void *user, const char *path, char *out, size_t capacity, size_t *length)
{
    struct fake_fs *fake = user;
    struct fake_entry *entry = fake_find(fake, path);
    if (fake->fail_read)
        return FILE_IO_ERROR;
    if (entry == NULL || entry->directory)
        return FILE_NOT_FOUND;
    if (entry->length >= capacity)
        return FILE_TOO_LARGE;
    memcpy(out, entry->data, entry->length);
    out[entry->length] = '\0';
    *length = entry->length;
    return FILE_OK;
}

static enum file_status fake_write(void *user, const char *path, const void *data, size_t length)
{
    struct fake_fs *fake = user;
    if (fake->fail_write)
        return FILE_IO_ERROR; /* the old file stays: nothing is touched */
    ++fake->writes;
    fake_put(fake, path, data, length);
    return FILE_OK;
}

static enum file_status fake_mkdirs(void *user, const char *path)
{
    struct fake_fs *fake = user;
    struct fake_entry *entry;
    if (fake->fail_make_directories)
        return FILE_IO_ERROR;
    entry = fake_find(fake, path);
    if (entry != NULL && !entry->directory)
        return FILE_EXISTS;
    fake_add_directories(fake, path);
    if (entry == NULL)
        fake_slot(fake, path)->directory = true;
    return FILE_OK;
}

static enum file_status fake_move(void *user, const char *from, const char *to)
{
    struct fake_fs *fake = user;
    struct fake_entry *source = fake_find(fake, from);
    size_t base = strlen(from);
    char moved[FAKE_FS_PATH];
    if (fake->fail_move)
        return FILE_IO_ERROR;
    if (source == NULL)
        return FILE_NOT_FOUND;
    if (fake_find(fake, to) != NULL)
        return FILE_EXISTS;
    ++fake->moves;
    fake_add_directories(fake, to);
    for (int index = 0; index < FAKE_FS_MAX_ENTRIES; ++index) {
        struct fake_entry *entry = &fake->entries[index];
        if (entry->used && strncmp(entry->path, from, base) == 0 && entry->path[base] == '/') {
            snprintf(moved, sizeof moved, "%s%s", to, entry->path + base);
            snprintf(entry->path, sizeof entry->path, "%s", moved);
        }
    }
    snprintf(source->path, sizeof source->path, "%s", to);
    return FILE_OK;
}

static enum file_status fake_remove(void *user, const char *path)
{
    struct fake_fs *fake = user;
    struct fake_entry *entry = fake_find(fake, path);
    if (fake->fail_remove)
        return FILE_IO_ERROR;
    if (entry == NULL)
        return FILE_NOT_FOUND;
    for (int index = 0; entry->directory && index < FAKE_FS_MAX_ENTRIES; ++index)
        if (fake->entries[index].used && strncmp(fake->entries[index].path, path, strlen(path)) == 0
            && fake->entries[index].path[strlen(path)] == '/')
            return FILE_IO_ERROR; /* not empty */
    ++fake->removes;
    free(entry->data);
    memset(entry, 0, sizeof *entry);
    return FILE_OK;
}

static enum file_status fake_list(void *user, const char *path, file_entry_visitor visit, void *visit_user)
{
    struct fake_fs *fake = user;
    size_t base = strlen(path);
    struct fake_entry *directory = fake_find(fake, path);
    if (directory == NULL || !directory->directory)
        return FILE_NOT_FOUND;
    for (int index = 0; index < FAKE_FS_MAX_ENTRIES; ++index) {
        const struct fake_entry *entry = &fake->entries[index];
        if (!entry->used || strncmp(entry->path, path, base) != 0 || entry->path[base] != '/')
            continue;
        if (strchr(entry->path + base + 1, '/') == NULL)
            visit(visit_user, entry->path + base + 1, entry->directory ? FILE_KIND_DIRECTORY : FILE_KIND_FILE);
    }
    return FILE_OK;
}

static enum file_kind fake_kind(void *user, const char *path)
{
    struct fake_entry *entry = fake_find(user, path);
    if (entry == NULL)
        return FILE_KIND_NONE;
    return entry->directory ? FILE_KIND_DIRECTORY : FILE_KIND_FILE;
}

static struct file_system fake_interface(struct fake_fs *fake)
{
    return (struct file_system){fake, fake_read, fake_write, fake_mkdirs, fake_move, fake_remove, fake_list, fake_kind};
}

#endif
