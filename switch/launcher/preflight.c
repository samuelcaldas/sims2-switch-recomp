#include "preflight.h"
#include <string.h>

static void read_configuration(const struct file_system *files, struct launcher_preflight *result)
{
    char text[INI_FILE_LIMIT + 1];
    size_t size = 0;
    launcher_config_defaults(&result->config);
    result->ini_file = files->read_file(files->user, LAUNCHER_INI_FILE, text, sizeof text, &size);
    if (result->ini_file == FILE_OK)
        result->ini_content = ini_parse(&result->config, &result->diagnostics, text, size);
    if (result->ini_file != FILE_NOT_FOUND)
        return;
    result->default_write = files->write_atomic(files->user, LAUNCHER_INI_FILE, launcher_default_ini,
                                               strlen(launcher_default_ini));
    result->defaults_written = result->default_write == FILE_OK;
}

bool launcher_prepare(const struct file_system *files, const char *game_root,
                      const char *archive, const char *index, struct launcher_preflight *result)
{
    *result = (struct launcher_preflight){0};
    read_configuration(files, result);
    if (result->config.data == LAUNCHER_FOLDER) {
        archive = NULL;
        index = NULL;
    }
    result->unsupported_edition = strcmp(result->config.edition, "EP9") != 0;
    bool valid_files = launcher_validate_legacy(game_root, archive, index, result->files);
    return valid_files && !result->unsupported_edition;
}

enum file_status launcher_write_status(const struct file_system *files, const char *text, size_t size)
{
    if (!size)
        return FILE_BAD_ARGUMENT;
    return files->write_atomic(files->user, LAUNCHER_STATUS_FILE, text, size);
}
