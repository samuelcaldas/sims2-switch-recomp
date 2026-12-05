#include "switch_build_id.h"
#include <stdio.h>

void switch_build_id_format(char *out, size_t cap, const char *sha, int dirty,
                            const char *built_utc, const char *kind)
{
    snprintf(out, cap, "SIMS2_SWITCH_BUILD sha=%s dirty=%d built=%s kind=%s",
             sha ? sha : "unknown", dirty ? 1 : 0,
             built_utc ? built_utc : "unknown", kind ? kind : "unknown");
}

void switch_mem_info_format(char *out, size_t cap, unsigned long long total,
                            unsigned long long used, unsigned long long limit,
                            unsigned long long cur)
{
    snprintf(out, cap, "SIMS2_SWITCH_MEM total=%llu used=%llu limit=%llu cur=%llu",
             total, used, limit, cur);
}
