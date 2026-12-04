#ifndef SWITCH_LAUNCHER_INI_VALUES_H
#define SWITCH_LAUNCHER_INI_VALUES_H

#include "ini_parse.h"

enum ini_section { INI_OTHER, INI_GAME, INI_HANDHELD, INI_DOCKED, INI_DEBUG };
enum ini_value_result { INI_VALUE_OK, INI_VALUE_CLAMPED, INI_VALUE_INVALID, INI_VALUE_UNKNOWN };
struct ini_assignment {
    unsigned id;
    enum ini_value_result result;
};
struct ini_assignment ini_apply_value(struct launcher_config *config, enum ini_section section,
                                      const char *key, const char *value);

#endif
