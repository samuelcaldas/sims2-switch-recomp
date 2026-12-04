/* neighborhood_recovery: record, load, plan, move, clear. See neighborhood_recovery.h. */
#include "neighborhood_recovery.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "neighborhood_internal.h"

bool recovery_environment_valid(const struct recovery_environment *env)
{
    return env != NULL && file_system_is_complete(env->files) && env->hash_file != NULL && env->make_uuid != NULL
        && env->now_millis != NULL;
}

bool recovery_record_path(char out[RECOVERY_PATH_BYTES], const char *state_dir)
{
    return recovery_format_path(out, "%s/%s", state_dir, RECOVERY_RECORD_NAME);
}

enum recovery_status recovery_record(const struct recovery_environment *env, const char *state_dir, const char *base_dir,
                                     const char *profile_name, const char *info)
{
    struct recovery_entry entry;
    char path[RECOVERY_PATH_BYTES], text[1024];
    enum recovery_status status;
    int length;
    if (!recovery_environment_valid(env) || state_dir == NULL || base_dir == NULL || profile_name == NULL)
        return RECOVERY_BAD_ARGUMENT;
    if ((status = recovery_resolve(env, base_dir, profile_name, info, &entry)) != RECOVERY_OK)
        return status;
    if (!recovery_record_path(path, state_dir))
        return RECOVERY_PATH_TOO_LONG;
    length = snprintf(text, sizeof text, "profile=%s\npackage=%s\nfolder=%s\ntoken=%s\nsha256=%s\n", entry.profile,
                      entry.package, entry.folder, entry.token, entry.hash);
    if (length < 0 || (size_t)length >= sizeof text)
        return RECOVERY_IO_ERROR;
    return env->files->write_atomic(env->files->user, path, text, (size_t)length) == FILE_OK ? RECOVERY_OK
                                                                                            : RECOVERY_IO_ERROR;
}

struct record_fields {
    char profile[RECOVERY_NAME_BYTES], package[RECOVERY_NAME_BYTES], folder[RECOVERY_NAME_BYTES];
    char token[RECOVERY_UUID_BYTES + 8], hash[RECOVERY_HASH_BYTES + 8];
};

static void assign_field(struct record_fields *fields, const char *key, const char *value)
{
    static const struct { const char *name; size_t offset, size; } table[] = {
        {"profile", offsetof(struct record_fields, profile), RECOVERY_NAME_BYTES},
        {"package", offsetof(struct record_fields, package), RECOVERY_NAME_BYTES},
        {"folder", offsetof(struct record_fields, folder), RECOVERY_NAME_BYTES},
        {"token", offsetof(struct record_fields, token), RECOVERY_UUID_BYTES + 8},
        {"sha256", offsetof(struct record_fields, hash), RECOVERY_HASH_BYTES + 8}};
    for (size_t index = 0; index < sizeof table / sizeof table[0]; ++index)
        if (strcmp(key, table[index].name) == 0)
            snprintf((char *)fields + table[index].offset, table[index].size, "%s", value);
}

static void parse_record(struct record_fields *fields, char *text)
{
    char *line = text;
    while (*line != '\0') {
        size_t length = strcspn(line, "\n");
        char *equals;
        bool more = line[length] == '\n';
        line[length] = '\0';
        if (length > 0 && line[length - 1] == '\r')
            line[length - 1] = '\0';
        equals = strchr(line, '=');
        if (equals != NULL) {
            *equals = '\0';
            assign_field(fields, line, equals + 1);
        }
        line += length + (more ? 1 : 0);
    }
}

static bool fields_valid(const struct record_fields *fields)
{
    char prefix[RECOVERY_NAME_BYTES + 2];
    if (!recovery_is_profile_name(fields->profile) || !recovery_is_id(fields->folder) || !recovery_is_package(fields->package))
        return false;
    snprintf(prefix, sizeof prefix, "%s_", fields->folder);
    return recovery_starts_with_fold(fields->package, prefix) && recovery_is_uuid(fields->token)
        && recovery_is_hash(fields->hash);
}

static enum recovery_status build_entry(const struct recovery_environment *env, const char *base_dir,
                                        const struct record_fields *fields, struct recovery_entry *entry)
{
    struct recovery_entry built = {{0}, {0}, {0}, {0}, {0}, {0}, {0}, {0}};
    char root[RECOVERY_PATH_BYTES];
    snprintf(built.profile, sizeof built.profile, "%s", fields->profile);
    snprintf(built.folder, sizeof built.folder, "%s", fields->folder);
    snprintf(built.package, sizeof built.package, "%s", fields->package);
    memcpy(built.token, fields->token, RECOVERY_UUID_BYTES - 1); /* validated: exactly 36 bytes */
    memcpy(built.hash, fields->hash, strlen(fields->hash) + 1);  /* validated: 64 hex or "missing" */
    if (!recovery_format_path(built.profile_path, "%s/%s", base_dir, built.profile)
        || !recovery_neighborhoods_path(root, built.profile_path)
        || !recovery_format_path(built.folder_path, "%s/%s", root, built.folder)
        || !recovery_format_path(built.package_path, "%s/%s", built.folder_path, built.package))
        return RECOVERY_PATH_TOO_LONG;
    if (env->files->kind_of(env->files->user, built.folder_path) != FILE_KIND_DIRECTORY
        || env->files->kind_of(env->files->user, built.package_path) == FILE_KIND_DIRECTORY)
        return RECOVERY_INVALID_RECORD;
    *entry = built;
    return RECOVERY_OK;
}

enum recovery_status recovery_load(const struct recovery_environment *env, const char *state_dir, const char *base_dir,
                                   struct recovery_entry *entry)
{
    char path[RECOVERY_PATH_BYTES], text[RECOVERY_RECORD_LIMIT + 1];
    struct record_fields fields;
    size_t length = 0;
    enum file_status read;
    if (!recovery_environment_valid(env) || state_dir == NULL || base_dir == NULL || entry == NULL)
        return RECOVERY_BAD_ARGUMENT;
    if (!recovery_record_path(path, state_dir))
        return RECOVERY_PATH_TOO_LONG;
    read = env->files->read_file(env->files->user, path, text, sizeof text, &length);
    if (read == FILE_NOT_FOUND)
        return RECOVERY_NO_RECORD;
    if (read == FILE_TOO_LARGE || (read == FILE_OK && strlen(text) != length))
        return RECOVERY_INVALID_RECORD;
    if (read != FILE_OK)
        return RECOVERY_IO_ERROR;
    memset(&fields, 0, sizeof fields);
    parse_record(&fields, text);
    if (!fields_valid(&fields))
        return RECOVERY_INVALID_RECORD;
    return build_entry(env, base_dir, &fields, entry);
}

