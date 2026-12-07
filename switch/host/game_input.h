#ifndef SWITCH_HOST_GAME_INPUT_H
#define SWITCH_HOST_GAME_INPUT_H

#include "ini_parse.h"

bool switch_game_input_start(const struct launcher_config *config);
void switch_game_input_frame(void);
void switch_game_input_stop(void);

/* True when the original cursor should be drawn: the pad or a USB mouse was used last, not the touch screen.
 * Thread-safe (an atomic written by the input pump, read by the render thread). */
bool switch_game_input_cursor_shown(void);

#endif
