#ifndef SWITCH_HOST_GAME_INPUT_H
#define SWITCH_HOST_GAME_INPUT_H

#include "ini_parse.h"

bool switch_game_input_start(const struct launcher_config *config);
void switch_game_input_frame(void);
void switch_game_input_stop(void);

#endif
