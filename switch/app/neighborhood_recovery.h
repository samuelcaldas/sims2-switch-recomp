/* neighborhood_recovery: pure C port of android/app/src/org/sims2/port/NeighborhoodRecovery.java.
 *
 * Purpose: when a profile fails to load, remember which neighbourhood package the game was
 * reading (record), and later move that package or its whole town folder into a Recovery
 * folder (move) without ever deleting data. Everything goes through file_system, an injected
 * SHA-256 file hasher, an injected UUID source and an injected millisecond clock.
 * Layout: <base>/<profile>/Documents/EA Games/The Sims 2 Legacy/Neighborhoods/<ID>/<ID>_*.package,
 * profile = userdata or userdata-qa-<1..64 of A-Za-z0-9_->; destination
 * <base>/<profile>/Recovery/<ID>-<millis>-<uuid8>/<leaf>.
 * Record file <state>/neighborhood-recovery.properties (Switch format, at most 8192 bytes; Android never
 * reads it): lines profile=<name>, package=<file>, folder=<ID>, token=<uuid>, sha256=<64 hex|missing>.
 * Identity text: at most 1024 bytes, one candidate per line, scored 1 bare ID, 2 package without
 * extension, 3 package with extension; the best score wins; a different file at the same best score
 * is ambiguous. Names match case-insensitively among existing directory entries.
 * DEVIATIONS: no file lock (one process and thread on Switch); no canonical-path or symlink checks
 * (FAT has neither; names are validated segment by segment so no '/' or ".." can occur); the profile
 * is a name, not a path. The Android dialogs are not ported.
 * Failure: recovery_status. Nothing is deleted or moved unless every check passed.
 */
#ifndef SWITCH_APP_NEIGHBORHOOD_RECOVERY_H
#define SWITCH_APP_NEIGHBORHOOD_RECOVERY_H

#include <stdbool.h>
#include <stdint.h>

#include "file_system.h"

#define RECOVERY_PATH_BYTES 512
#define RECOVERY_NAME_BYTES 96
#define RECOVERY_UUID_BYTES 37
#define RECOVERY_HASH_BYTES 65
#define RECOVERY_RECORD_LIMIT 8192
#define RECOVERY_IDENTITY_LIMIT 1024
#define RECOVERY_RECORD_NAME "neighborhood-recovery.properties"
#define RECOVERY_HASH_MISSING "missing"

enum recovery_status {
    RECOVERY_OK = 0,
    RECOVERY_MOVED_MARKER_KEPT, /* moved, but the record could not be removed */
    RECOVERY_BAD_ARGUMENT,
    RECOVERY_INVALID_PROFILE,
    RECOVERY_MISSING_IDENTITY,  /* NULL or over 1024 bytes */
    RECOVERY_AMBIGUOUS_IDENTITY,
    RECOVERY_AMBIGUOUS_PATH,    /* two directory entries differ only by case */
    RECOVERY_NOT_IDENTIFIED,
    RECOVERY_NO_RECORD,
    RECOVERY_INVALID_RECORD,
    RECOVERY_CHANGED,           /* record, path or hash differs from what the player was shown */
    RECOVERY_ALREADY_MISSING,   /* moving only the package, which is gone */
    RECOVERY_INVALID_DESTINATION,
    RECOVERY_PATH_TOO_LONG,
    RECOVERY_IO_ERROR
};

struct recovery_environment {
    const struct file_system *files;
    void *user;
    bool (*hash_file)(void *user, const char *path, char hex[RECOVERY_HASH_BYTES]); /* false on read failure */
    void (*make_uuid)(void *user, char out[RECOVERY_UUID_BYTES]);                   /* lowercase 8-4-4-4-12 */
    uint64_t (*now_millis)(void *user);
};

struct recovery_entry {
    char profile[RECOVERY_NAME_BYTES], folder[RECOVERY_NAME_BYTES], package[RECOVERY_NAME_BYTES];
    char token[RECOVERY_UUID_BYTES], hash[RECOVERY_HASH_BYTES];
    char profile_path[RECOVERY_PATH_BYTES], folder_path[RECOVERY_PATH_BYTES], package_path[RECOVERY_PATH_BYTES];
};

struct recovery_destination {
    char batch_name[RECOVERY_NAME_BYTES]; /* <ID>-<millis>-<uuid8> */
    char leaf_name[RECOVERY_NAME_BYTES];  /* the folder name or the package name */
    char batch_path[RECOVERY_PATH_BYTES], path[RECOVERY_PATH_BYTES];
};

/* Identify the package named by `info`, hash it and write the record. Existing record is replaced. */
enum recovery_status recovery_record(const struct recovery_environment *env, const char *state_dir, const char *base_dir,
                                     const char *profile_name, const char *info);

/* Read and fully validate the record. RECOVERY_NO_RECORD when there is none. */
enum recovery_status recovery_load(const struct recovery_environment *env, const char *state_dir, const char *base_dir,
                                   struct recovery_entry *entry);

/* Plan the destination (whole town folder or only the package). Moves nothing. */
enum recovery_status recovery_plan(const struct recovery_environment *env, const struct recovery_entry *entry,
                                   bool whole, struct recovery_destination *destination);

/* Move after re-checking the record, token, path and hash. Removes the record on success. */
enum recovery_status recovery_move(const struct recovery_environment *env, const char *state_dir, const char *base_dir,
                                   const struct recovery_entry *entry, bool whole,
                                   const struct recovery_destination *destination);

/* Remove the record. Absent is fine. */
enum recovery_status recovery_clear(const struct recovery_environment *env, const char *state_dir);

#endif
