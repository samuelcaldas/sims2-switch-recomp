#ifndef SWITCH_LAUNCHER_STATUS_REPORT_H
#define SWITCH_LAUNCHER_STATUS_REPORT_H
#include "preflight.h"

/* Render bilingual diagnostic text. Zero means the buffer was too small. */
size_t launcher_status_report(const struct launcher_preflight *result, char *text, size_t capacity);

#endif
