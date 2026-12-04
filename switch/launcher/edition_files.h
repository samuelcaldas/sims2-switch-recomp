#ifndef SWITCH_LAUNCHER_EDITION_FILES_H
#define SWITCH_LAUNCHER_EDITION_FILES_H

#include <stdbool.h>
#include "files_check.h"

/* The caller supplies a complete ZMI1 index for an optional stored ZIP. Pass
 * NULL for both archive and index to validate a directory. */
bool launcher_validate_legacy(const char *root, const char *archive, const char *index,
                              enum launcher_file_status results[LEGACY_FILE_COUNT]);
#endif
