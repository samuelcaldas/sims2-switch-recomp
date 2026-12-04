/* neighborhood_resolve: turn the game's identity text into one package of one profile. See neighborhood_recovery.h. */
#include <stdio.h>
#include <string.h>

#include "neighborhood_internal.h"

#define LINE_BYTES (RECOVERY_IDENTITY_LIMIT + 2)
#define SCORE_ID 1
#define SCORE_PACKAGE_WITHOUT_EXTENSION 2
#define SCORE_PACKAGE 3

struct listing {
    const char *wanted;
    char found[RECOVERY_NAME_BYTES];
    int matches;
};

static void visit(void *user, const char *name, enum file_kind kind)
{
    struct listing *listing = user;
    (void)kind;
    if (!recovery_equal_fold(name, listing->wanted))
        return;
    ++listing->matches;
    snprintf(listing->found, sizeof listing->found, "%s", name);
}

enum recovery_status recovery_existing_child(const struct file_system *files, const char *parent, const char *name,
                                             char out[RECOVERY_NAME_BYTES])
{
    struct listing listing = {name, "", 0};
    if (strlen(name) >= RECOVERY_NAME_BYTES)
        return RECOVERY_NOT_IDENTIFIED;
    (void)files->list_directory(files->user, parent, visit, &listing);
    if (listing.matches > 1)
        return RECOVERY_AMBIGUOUS_PATH;
    snprintf(out, RECOVERY_NAME_BYTES, "%s", listing.matches == 1 ? listing.found : name);
    return RECOVERY_OK;
}

#define LEAF_LIMIT 60

/* Last path segment of one identity line: backslashes become '/', ends are trimmed like String.trim,
 * trailing '/' dropped. False when it does not fit. */
static bool last_segment(const char *line, char leaf[LEAF_LIMIT])
{
    char text[LINE_BYTES];
    size_t from = 0, length, start = 0;
    snprintf(text, sizeof text, "%s", line);
    for (char *at = text; *at != '\0'; ++at)
        *at = *at == '\\' ? '/' : *at;
    while (text[from] != '\0' && (unsigned char)text[from] <= 0x20)
        ++from;
    length = strlen(text);
    while (length > from && ((unsigned char)text[length - 1] <= 0x20 || text[length - 1] == '/'))
        text[--length] = '\0';
    for (size_t index = from; index < length; ++index)
        start = text[index] == '/' ? index + 1 : start;
    start = start < from ? from : start;
    if (length - start >= LEAF_LIMIT)
        return false;
    snprintf(leaf, LEAF_LIMIT, "%s", text + start);
    return true;
}

/* One line to a package file name and its score, or score 0 when it names nothing. */
static int score_line(const char *line, char name[RECOVERY_NAME_BYTES])
{
    char leaf[LEAF_LIMIT];
    if (!last_segment(line, leaf))
        return 0;
    if (recovery_is_id(leaf)) {
        snprintf(name, RECOVERY_NAME_BYTES, "%s_Neighborhood.package", leaf);
        return SCORE_ID;
    }
    snprintf(name, RECOVERY_NAME_BYTES, "%s.package", leaf);
    if (recovery_is_package(name))
        return SCORE_PACKAGE_WITHOUT_EXTENSION;
    snprintf(name, RECOVERY_NAME_BYTES, "%s", leaf);
    return recovery_is_package(name) ? SCORE_PACKAGE : 0;
}

struct candidate {
    int score;
    bool present;
    char folder[RECOVERY_NAME_BYTES], package[RECOVERY_NAME_BYTES];
};

static enum recovery_status consider(const struct file_system *files, const char *root, const char *name, int score,
                                     struct candidate *best)
{
    char id[RECOVERY_NAME_BYTES], folder[RECOVERY_NAME_BYTES], folder_path[RECOVERY_PATH_BYTES], package[RECOVERY_NAME_BYTES];
    enum recovery_status status;
    size_t id_length = strcspn(name, "_");
    memcpy(id, name, id_length);
    id[id_length] = '\0';
    if ((status = recovery_existing_child(files, root, id, folder)) != RECOVERY_OK)
        return status;
    if (!recovery_format_path(folder_path, "%s/%s", root, folder))
        return RECOVERY_PATH_TOO_LONG;
    if ((status = recovery_existing_child(files, folder_path, name, package)) != RECOVERY_OK)
        return status;
    if (score > best->score) {
        *best = (struct candidate){score, true, "", ""};
        snprintf(best->folder, sizeof best->folder, "%s", folder);
        snprintf(best->package, sizeof best->package, "%s", package);
        return RECOVERY_OK;
    }
    bool same = strcmp(best->folder, folder) == 0 && strcmp(best->package, package) == 0;
    return score == best->score && best->present && !same ? RECOVERY_AMBIGUOUS_IDENTITY : RECOVERY_OK;
}

static enum recovery_status choose(const struct file_system *files, const char *root, const char *info,
                                   struct candidate *best)
{
    char line[LINE_BYTES], name[RECOVERY_NAME_BYTES];
    const char *cursor = info;
    enum recovery_status status;
    int score;
    *best = (struct candidate){0, false, "", ""};
    while (*cursor != '\0') {
        size_t length = strcspn(cursor, "\n");
        memcpy(line, cursor, length);
        line[length] = '\0';
        cursor += length + (cursor[length] == '\n' ? 1 : 0);
        score = score_line(line, name);
        if (score == 0)
            continue;
        if ((status = consider(files, root, name, score, best)) != RECOVERY_OK)
            return status;
    }
    return best->present ? RECOVERY_OK : RECOVERY_NOT_IDENTIFIED;
}

static enum recovery_status fill_entry(const struct recovery_environment *env, const char *base_dir,
                                       const char *profile_name, const char *root, const struct candidate *best,
                                       struct recovery_entry *entry)
{
    struct recovery_entry built = {{0}, {0}, {0}, {0}, {0}, {0}, {0}, {0}};
    snprintf(built.profile, sizeof built.profile, "%s", profile_name);
    snprintf(built.folder, sizeof built.folder, "%s", best->folder);
    snprintf(built.package, sizeof built.package, "%s", best->package);
    if (!recovery_format_path(built.profile_path, "%s/%s", base_dir, profile_name)
        || !recovery_format_path(built.folder_path, "%s/%s", root, best->folder)
        || !recovery_format_path(built.package_path, "%s/%s", built.folder_path, best->package))
        return RECOVERY_PATH_TOO_LONG;
    if (env->files->kind_of(env->files->user, built.folder_path) != FILE_KIND_DIRECTORY)
        return RECOVERY_NOT_IDENTIFIED;
    switch (env->files->kind_of(env->files->user, built.package_path)) {
    case FILE_KIND_DIRECTORY: return RECOVERY_NOT_IDENTIFIED;
    case FILE_KIND_NONE: snprintf(built.hash, sizeof built.hash, "%s", RECOVERY_HASH_MISSING); break;
    default:
        if (!env->hash_file(env->user, built.package_path, built.hash))
            return RECOVERY_IO_ERROR;
    }
    env->make_uuid(env->user, built.token);
    *entry = built;
    return RECOVERY_OK;
}

enum recovery_status recovery_resolve(const struct recovery_environment *env, const char *base_dir,
                                      const char *profile_name, const char *info, struct recovery_entry *entry)
{
    char profile_path[RECOVERY_PATH_BYTES], root[RECOVERY_PATH_BYTES];
    struct candidate best;
    enum recovery_status status;
    if (!recovery_is_profile_name(profile_name))
        return RECOVERY_INVALID_PROFILE;
    if (info == NULL || strlen(info) > RECOVERY_IDENTITY_LIMIT)
        return RECOVERY_MISSING_IDENTITY;
    if (!recovery_format_path(profile_path, "%s/%s", base_dir, profile_name) || !recovery_neighborhoods_path(root, profile_path))
        return RECOVERY_PATH_TOO_LONG;
    if ((status = choose(env->files, root, info, &best)) != RECOVERY_OK)
        return status;
    return fill_entry(env, base_dir, profile_name, root, &best, entry);
}
