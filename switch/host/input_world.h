#ifndef SWITCH_HOST_INPUT_WORLD_H
#define SWITCH_HOST_INPUT_WORLD_H

#include "ini_parse.h"
#include "touch_world.h"

struct input_world_context {
    const struct launcher_config *config;
    enum input_mode mode;
};

struct touch_world input_world_runtime(struct input_world_context *context);

#endif
