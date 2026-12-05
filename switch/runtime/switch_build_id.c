#include "switch_build_id.h"
#include <stdio.h>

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
        return "emulator";
    if (env == SWITCH_ENV_CONSOLE)
        return "console";
    return "unknown";
}
