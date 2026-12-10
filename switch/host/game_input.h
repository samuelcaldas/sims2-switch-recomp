#ifndef SWITCH_HOST_GAME_INPUT_H
#define SWITCH_HOST_GAME_INPUT_H

#include "ini_parse.h"

bool switch_game_input_start(const struct launcher_config *config);
void switch_game_input_frame(void);
void switch_game_input_stop(void);

/* libnx calls userAppExit first in __appExit, before it closes the HID service (hidExit). It stops the input
 * pump, so a game exit (ExitProcess on the game thread, or any thread that leaves the process) no longer
 * leaves a tick reading the pad while HID closes: the console crash report 0x1159 (libnx NotInitialized,
 * 2026-12-09, "Sair" in the game UI). Idempotent together with switch_game_input_stop. It then calls
 * exit_route_after_game (E19): once the game stopped, the process ends with svcExitProcess instead of
 * returning to the loader while other threads are alive. */
void userAppExit(void);

/* True when the original cursor should be drawn: the pad or a USB mouse was used last, not the touch screen.
 * Thread-safe (an atomic written by the input pump, read by the render thread). */
bool switch_game_input_cursor_shown(void);

#endif
