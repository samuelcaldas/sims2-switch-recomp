#ifndef SWITCH_LAUNCHER_PREFLIGHT_H
#define SWITCH_LAUNCHER_PREFLIGHT_H

#include "edition_files.h"
#include "file_system.h"
#include "ini_parse.h"

#define LAUNCHER_STATUS_FILE "sims2-status.txt"
#define LAUNCHER_STATUS_CAPACITY 1024u

struct launcher_preflight {
    struct launcher_config config;
    struct ini_diagnostics diagnostics;
    enum launcher_file_status files[LEGACY_FILE_COUNT];
    enum file_status ini_file, default_write;
    enum ini_status ini_content;
    bool defaults_written, unsupported_edition;
};

bool launcher_prepare(const struct file_system *files, const char *game_root,
                      const char *archive, const char *index, struct launcher_preflight *result);
enum file_status launcher_write_status(const struct file_system *files, const char *text, size_t size);

#endif
