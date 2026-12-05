#include "switch_build_id.h"
#include <stdio.h>
#include <string.h>

void switch_build_id_format(char *out, size_t cap, const char *sha, int dirty,
                            const char *built_utc, const char *kind)
{
    snprintf(out, cap, "SIMS2_SWITCH_BUILD sha=%s dirty=%d built=%s kind=%s",
             sha ? sha : "unknown", dirty ? 1 : 0,
             built_utc ? built_utc : "unknown", kind ? kind : "unknown");
}

const char *switch_env_name(int env)
{
    if (env == SWITCH_ENV_EMULATOR)
        return "emulator-or-blanked";
    if (env == SWITCH_ENV_CONSOLE)
        return "console";
    return "unknown";
}

int switch_env_detect(const char *serial)
{
    if (!serial || !serial[0])
        return SWITCH_ENV_UNKNOWN;
    if (strncmp(serial, "RYU", 3) == 0 ||
        strcmp(serial, "XAW00000000000") == 0 ||
        strcmp(serial, "XAJ00000000000") == 0)
        return SWITCH_ENV_EMULATOR;
    return SWITCH_ENV_CONSOLE;
}

void switch_mem_info_format(char *out, size_t cap, unsigned long long total,
                            unsigned long long used, unsigned long long limit,
                            unsigned long long cur)
{
    snprintf(out, cap, "SIMS2_SWITCH_MEM total=%llu used=%llu limit=%llu cur=%llu",
             total, used, limit, cur);
}
