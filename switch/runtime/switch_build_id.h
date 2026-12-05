#ifndef SWITCH_RUNTIME_BUILD_ID_H
#define SWITCH_RUNTIME_BUILD_ID_H

#include <stddef.h>

enum switch_env_kind {
    SWITCH_ENV_UNKNOWN = 0,
    SWITCH_ENV_EMULATOR = 1,
    SWITCH_ENV_CONSOLE = 2
};

void switch_build_id_format(char *out, size_t cap, const char *sha, int dirty,
                            const char *built_utc, const char *kind);
const char *switch_env_name(int env);
int switch_env_detect(const char *serial);
void switch_mem_info_format(char *out, size_t cap, unsigned long long total,
                            unsigned long long used, unsigned long long limit,
                            unsigned long long cur);

#endif
