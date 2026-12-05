#ifndef SWITCH_RUNTIME_BUILD_ID_H
#define SWITCH_RUNTIME_BUILD_ID_H

#include <stddef.h>

void switch_build_id_format(char *out, size_t cap, const char *sha, int dirty,
                            const char *built_utc, const char *kind);
void switch_mem_info_format(char *out, size_t cap, unsigned long long total,
                            unsigned long long used, unsigned long long limit,
                            unsigned long long cur);

#endif
