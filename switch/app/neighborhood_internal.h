/* neighborhood_internal: name matchers and the identity resolver shared by the recovery sources. */
#ifndef SWITCH_APP_NEIGHBORHOOD_INTERNAL_H
#define SWITCH_APP_NEIGHBORHOOD_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include "neighborhood_recovery.h"

bool recovery_environment_valid(const struct recovery_environment *env);
bool recovery_record_path(char out[RECOVERY_PATH_BYTES], const char *state_dir);
bool recovery_is_profile_name(const char *text);
bool recovery_is_id(const char *text);
bool recovery_is_package(const char *text);
bool recovery_is_uuid(const char *text);
bool recovery_is_hash(const char *text);
bool recovery_equal_fold(const char *a, const char *b);
bool recovery_starts_with_fold(const char *text, const char *prefix);

/* Build "<format>" into out; false when it does not fit RECOVERY_PATH_BYTES. */
bool recovery_format_path(char out[RECOVERY_PATH_BYTES], const char *format, ...);

/* <base>/<profile>/Documents/EA Games/The Sims 2 Legacy/Neighborhoods */
bool recovery_neighborhoods_path(char out[RECOVERY_PATH_BYTES], const char *profile_path);

/* out = the real name of the entry matching `name` ignoring case, or `name` itself when none exists.
 * RECOVERY_AMBIGUOUS_PATH when two entries match. */
enum recovery_status recovery_existing_child(const struct file_system *files, const char *parent, const char *name,
                                             char out[RECOVERY_NAME_BYTES]);

enum recovery_status recovery_resolve(const struct recovery_environment *env, const char *base_dir,
                                      const char *profile_name, const char *info, struct recovery_entry *entry);

#endif
