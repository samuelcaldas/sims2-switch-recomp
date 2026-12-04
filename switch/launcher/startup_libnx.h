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
void launcher_apply_initial_settings(const struct launcher_config *config);
void launcher_start_modes(const struct launcher_config *config);

#endif
