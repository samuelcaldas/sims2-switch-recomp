#ifndef SWITCH_LAUNCHER_STARTUP_LIBNX_H
#define SWITCH_LAUNCHER_STARTUP_LIBNX_H

#include "ini_parse.h"
#include "files_check.h"

#define LAUNCHER_GAME_ROOT LAUNCHER_ROOT "game"
#define LAUNCHER_GAME_ARCHIVE LAUNCHER_ROOT "game.zip"
#define LAUNCHER_GAME_INDEX LAUNCHER_GAME_ROOT "/game.zmi"

/* Validate before opening the renderer. Return false after publishing the
 * diagnostic and releasing the console, or return the validated config. */
bool launcher_startup(struct launcher_config *config);
void launcher_open_file_log(bool enabled);
void launcher_log_line(const char *line);
/* The line every rolled segment of the file log starts with: the build id, so a segment still says which build
 * wrote it (file_log_set_segment_header). No effect while the file log is closed. */
void launcher_log_set_segment_header(const char *line);
void launcher_close_file_log(void);
void launcher_apply_initial_settings(const struct launcher_config *config);
void launcher_start_modes(const struct launcher_config *config);

#endif
