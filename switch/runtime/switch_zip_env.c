/* See switch_zip_env.h. zipmount.c's zm_from_env("game") reads these two variables. */
#include <stdio.h>
#include <stdlib.h>
#include "switch_zip_env.h"

int switch_zip_env_prepare(int fd, const char *index, void (*emit_line)(const char *line))
{
    char text[160];
    if (fd < 0 || index == NULL) {
        emit_line("SIMS2_SWITCH_ZIP absent (plain game folder)");
        return 0;
    }
    snprintf(text, sizeof text, "%d", fd);
    setenv("PORT_MOUNT_FD_GAME", text, 1);
    setenv("PORT_MOUNT_GAME", index, 1);
    snprintf(text, sizeof text, "SIMS2_SWITCH_ZIP fd=%d index=%s", fd, index);
    emit_line(text);
    return 1;
}
