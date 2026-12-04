/* neighborhood_move: plan, move and clear of the recovery record. See neighborhood_recovery.h. */
#include <stdio.h>
#include <string.h>

#include "neighborhood_internal.h"

enum recovery_status recovery_plan(const struct recovery_environment *env, const struct recovery_entry *entry,
                                   bool whole, struct recovery_destination *destination)
{
    struct recovery_destination planned = {{0}, {0}, {0}, {0}};
    char uuid[RECOVERY_UUID_BYTES];
    int length;
    if (!recovery_environment_valid(env) || entry == NULL || destination == NULL)
        return RECOVERY_BAD_ARGUMENT;
    env->make_uuid(env->user, uuid);
    uuid[8] = '\0';
    length = snprintf(planned.batch_name, sizeof planned.batch_name, "%s-%llu-%s", entry->folder,
                      (unsigned long long)env->now_millis(env->user), uuid);
    if (length < 0 || (size_t)length >= sizeof planned.batch_name)
        return RECOVERY_PATH_TOO_LONG;
    snprintf(planned.leaf_name, sizeof planned.leaf_name, "%s", whole ? entry->folder : entry->package);
    if (!recovery_format_path(planned.batch_path, "%s/Recovery/%s", entry->profile_path, planned.batch_name)
        || !recovery_format_path(planned.path, "%s/%s", planned.batch_path, planned.leaf_name))
        return RECOVERY_PATH_TOO_LONG;
    *destination = planned;
    return RECOVERY_OK;
}

static bool destination_matches(const struct recovery_entry *entry, bool whole,
                                const struct recovery_destination *destination)
{
    struct recovery_destination expected = {{0}, {0}, {0}, {0}};
    char prefix[RECOVERY_NAME_BYTES + 2];
    snprintf(prefix, sizeof prefix, "%s-", entry->folder);
    for (const char *at = destination->batch_name; *at != '\0'; ++at)
        if (!((*at >= '0' && *at <= '9') || (*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') || *at == '-' || *at == '_'))
            return false;
    if (strncmp(destination->batch_name, prefix, strlen(prefix)) != 0 || strlen(destination->batch_name) == strlen(prefix))
        return false;
    snprintf(expected.leaf_name, sizeof expected.leaf_name, "%s", whole ? entry->folder : entry->package);
    if (strcmp(destination->leaf_name, expected.leaf_name) != 0)
        return false;
    return recovery_format_path(expected.batch_path, "%s/Recovery/%s", entry->profile_path, destination->batch_name)
        && recovery_format_path(expected.path, "%s/%s", expected.batch_path, destination->leaf_name)
        && strcmp(expected.batch_path, destination->batch_path) == 0 && strcmp(expected.path, destination->path) == 0;
}

static enum recovery_status check_unchanged(const struct recovery_environment *env, const struct recovery_entry *entry,
                                            const struct recovery_entry *current, bool whole)
{
    char observed[RECOVERY_HASH_BYTES];
    bool present = env->files->kind_of(env->files->user, current->package_path) == FILE_KIND_FILE;
    if (present && !env->hash_file(env->user, current->package_path, observed))
        return RECOVERY_IO_ERROR;
    if (!present)
        snprintf(observed, sizeof observed, "%s", RECOVERY_HASH_MISSING);
    if (strcmp(current->token, entry->token) != 0 || strcmp(current->package_path, entry->package_path) != 0
        || strcmp(current->hash, observed) != 0)
        return RECOVERY_CHANGED;
    return !whole && !present ? RECOVERY_ALREADY_MISSING : RECOVERY_OK;
}

static enum recovery_status relocate(const struct recovery_environment *env, const struct recovery_entry *current,
                                     bool whole, const struct recovery_destination *destination)
{
    const struct file_system *files = env->files;
    char recovery_path[RECOVERY_PATH_BYTES];
    if (!recovery_format_path(recovery_path, "%s/Recovery", current->profile_path))
        return RECOVERY_PATH_TOO_LONG;
    if (files->make_directories(files->user, recovery_path) != FILE_OK)
        return RECOVERY_IO_ERROR;
    if (files->kind_of(files->user, destination->batch_path) != FILE_KIND_NONE
        || files->make_directories(files->user, destination->batch_path) != FILE_OK)
        return RECOVERY_IO_ERROR;
    if (files->move_file(files->user, whole ? current->folder_path : current->package_path, destination->path) == FILE_OK)
        return RECOVERY_OK;
    (void)files->remove_file(files->user, destination->batch_path); /* undo the empty batch; the move error is reported */
    return RECOVERY_IO_ERROR;
}

enum recovery_status recovery_move(const struct recovery_environment *env, const char *state_dir, const char *base_dir,
                                   const struct recovery_entry *entry, bool whole,
                                   const struct recovery_destination *destination)
{
    struct recovery_entry current;
    char path[RECOVERY_PATH_BYTES];
    enum recovery_status status;
    if (!recovery_environment_valid(env) || entry == NULL || destination == NULL)
        return RECOVERY_BAD_ARGUMENT;
    if ((status = recovery_load(env, state_dir, base_dir, &current)) != RECOVERY_OK)
        return status;
    if ((status = check_unchanged(env, entry, &current, whole)) != RECOVERY_OK)
        return status;
    if (!destination_matches(&current, whole, destination))
        return RECOVERY_INVALID_DESTINATION;
    if ((status = relocate(env, &current, whole, destination)) != RECOVERY_OK)
        return status;
    if (!recovery_record_path(path, state_dir))
        return RECOVERY_PATH_TOO_LONG;
    return env->files->remove_file(env->files->user, path) == FILE_OK ? RECOVERY_OK : RECOVERY_MOVED_MARKER_KEPT;
}

enum recovery_status recovery_clear(const struct recovery_environment *env, const char *state_dir)
{
    char path[RECOVERY_PATH_BYTES];
    enum file_status removed;
    if (!recovery_environment_valid(env) || state_dir == NULL)
        return RECOVERY_BAD_ARGUMENT;
    if (!recovery_record_path(path, state_dir))
        return RECOVERY_PATH_TOO_LONG;
    removed = env->files->remove_file(env->files->user, path);
    return removed == FILE_OK || removed == FILE_NOT_FOUND ? RECOVERY_OK : RECOVERY_IO_ERROR;
}
